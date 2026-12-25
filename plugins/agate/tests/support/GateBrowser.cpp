#include "support/GateBrowser.h"

#include "support/ProcessorRig.h"

#include "common/plugin/SettingsFile.h"
#include "common/testing/Allocations.h"
#include "dsp/engine/InstrumentModel.h"
#include "formats/BrowserInfo.h"
#include "formats/BrowserListing.h"
#include "plugin/Browser.h"
#include "plugin/BrowserPreview.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <thread>

#if JUCE_LINUX
    #include <fcntl.h>
    #include <linux/magic.h>
    #include <sys/mman.h>
    #include <sys/vfs.h>
    #include <unistd.h>
#endif

namespace agate::measure
{

namespace
{
    namespace gates = myzel::testing::gates;
    using Clock = std::chrono::steady_clock;
    using testing::TempFolder;

    constexpr double hostRate = 48000.0;
    constexpr int blockSize = 512;
    const std::string gateName = "13 browser";

    juce::AudioBuffer<float> noise (int channels, int frames, unsigned seed)
    {
        juce::Random r ((juce::int64) seed);
        juce::AudioBuffer<float> b (channels, frames);
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < frames; ++i)
                b.setSample (c, i, r.nextFloat() * 2.0f - 1.0f);
        return b;
    }

    double msBetween (Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double, std::milli> (b - a).count(); }

    /** The host's audio thread: processBlock every block's duration of wall time, allocations counted on it. */
    class AudioThread
    {
    public:
        using OnBlock = std::function<void (const juce::AudioBuffer<float>&, Clock::time_point)>;

        AudioThread (AgateProcessor& p, OnBlock f) : processor (p), onBlock (std::move (f))
        {
            const auto channels = std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
            buffer.setSize (channels, blockSize);
            thread = std::thread ([this] { run(); });
        }

        ~AudioThread() { stop(); }

        void stop()
        {
            running.store (false);
            if (thread.joinable())
                thread.join();
        }

        long allocations() const { return allocs.load(); }
        long blocks() const { return numBlocks.load(); }

    private:
        void run()
        {
            const auto period = std::chrono::duration_cast<Clock::duration> (std::chrono::duration<double> (blockSize / hostRate));
            juce::MidiBuffer midi;
            midi.ensureSize (4096);
            myzel::testing::CountAllocations count;
            auto next = Clock::now();
            while (running.load())
            {
                buffer.clear();
                const auto t = Clock::now();
                processor.processBlock (buffer, midi);
                if (onBlock)
                    onBlock (buffer, t);
                numBlocks.fetch_add (1);
                allocs.store (count.count());
                next += period;
                std::this_thread::sleep_until (next);
            }
        }

        AgateProcessor& processor;
        OnBlock onBlock;
        juce::AudioBuffer<float> buffer;
        std::atomic<bool> running { true };
        std::atomic<long> allocs { 0 }, numBlocks { 0 };
        std::thread thread;
    };

    /** A WAV small enough to write 10,000 times, valid for the header reads. */
    juce::MemoryBlock tinyWav()
    {
        const TempFolder t;
        const auto f = t.dir.getChildFile ("t.wav");
        juce::AudioBuffer<float> audio (1, 32);
        for (int i = 0; i < 32; ++i)
            audio.setSample (0, i, (float) i / 64.0f);
        testing::writeWav (f, audio, hostRate, 16);
        juce::MemoryBlock bytes;
        f.loadFileAsData (bytes);
        return bytes;
    }

    /** Why the page cache can't be dropped for files in this folder; empty where it can. */
    std::string whyCacheStays (const juce::File& folder)
    {
#if JUCE_LINUX
        // The pages are the only copy there, so the kernel keeps them.
        struct statfs fs {};
        if (::statfs (folder.getFullPathName().toRawUTF8(), &fs) == 0 && (fs.f_type == TMPFS_MAGIC || fs.f_type == RAMFS_MAGIC))
            return "the temporary folder is held in memory (tmpfs); set TMPDIR to a folder on a disk";
        return {};
#else
        juce::ignoreUnused (folder);
        return "no posix_fadvise and mincore here";
#endif
    }

    /**
        Flushes the file and asks the kernel to drop its pages (posix_fadvise DONTNEED), then measures
        with mincore how much of it is still in the page cache: 0 when the drop worked; NaN if it can't tell.
    */
    double dropFromPageCache (const juce::File& file)
    {
#if JUCE_LINUX
        const auto fd = ::open (file.getFullPathName().toRawUTF8(), O_RDONLY);
        if (fd < 0)
            return NAN;
        ::fdatasync (fd);
        ::posix_fadvise (fd, 0, 0, POSIX_FADV_DONTNEED);

        double resident = NAN;
        const auto size = (std::size_t) file.getSize();
        const auto page = (std::size_t) ::sysconf (_SC_PAGESIZE);
        if (void* map = ::mmap (nullptr, size, PROT_READ, MAP_SHARED, fd, 0); map != MAP_FAILED)
        {
            std::vector<unsigned char> pages ((size + page - 1) / page);
            if (::mincore (map, size, pages.data()) == 0)
                resident = (double) std::count_if (pages.begin(), pages.end(), [] (unsigned char c) { return (c & 1) != 0; }) / (double) pages.size();
            ::munmap (map, size);
        }
        ::close (fd);
        return resident;
#else
        juce::ignoreUnused (file);
        return NAN;
#endif
    }

    template <typename Fn>
    bool pumpUntil (Fn&& done, double seconds, const std::function<void()>& service)
    {
        const auto until = Clock::now() + std::chrono::duration_cast<Clock::duration> (std::chrono::duration<double> (seconds));
        while (! done())
        {
            if (Clock::now() > until)
                return false;
            if (service)
                service();
            std::this_thread::sleep_for (std::chrono::microseconds (500));
        }
        return true;
    }
}

std::vector<Row> browserListing (const Options& o)
{
    std::vector<Row> rows;
    const auto files = 10000;
    const auto visible = 64;

    TempFolder folder;
    const auto bytes = tinyWav();
    for (int i = 0; i < files; ++i)
        folder.dir.getChildFile ("sample " + juce::String (i).paddedLeft ('0', 5) + ".wav").replaceWithData (bytes.getData(), bytes.getSize());

    TempFolder settingsFolder;
    myzel::plugin::settingsFile::setOverride (settingsFolder.dir.getChildFile ("Agate.settings"));

    AgateProcessor p;
    p.prepareToPlay (hostRate, blockSize);
    AudioThread audio (p, {});

    // The browser the editor drives: its service() on the 16 ms drain, a listener keeping the editor's own model.
    struct Model final : Browser::Listener
    {
        std::vector<formats::browser::Entry> entries;
        int batches = 0, largest = 0, infos = 0;

        void entriesAdded (const std::vector<formats::browser::Entry>& batch) override
        {
            ++batches;
            largest = std::max (largest, (int) batch.size());
            const auto mid = entries.insert (entries.end(), batch.begin(), batch.end());
            std::inplace_merge (entries.begin(), mid, entries.end(), formats::browser::Listing::listOrder);
        }

        void infoRead (const formats::browser::Info&) override { ++infos; }
    } model;
    model.entries.reserve ((size_t) files);

    auto browser = std::make_unique<Browser> (p);
    browser->setListener (&model);

    // The message thread: a 60 Hz frame timer and the 16 ms drain timer on one thread, as JUCE runs timers.
    const auto frame = std::chrono::duration_cast<Clock::duration> (std::chrono::duration<double, std::milli> (1000.0 / 60.0));
    const auto drain = std::chrono::milliseconds (16);
    const auto start = Clock::now();
    browser->open (folder.dir);
    browser->setVisibleRows (0, visible);

    auto nextFrame = start + frame, nextDrain = start + drain, lastFrame = start;
    double worstGap = 0.0, worstDrain = 0.0;
    int frames = 0;
    Clock::time_point listed {};

    const auto onScreenRead = [&]
    {
        const auto& entries = browser->entries();
        for (int i = 0; i < std::min (visible, (int) entries.size()); ++i)
            if (! browser->info (entries[(size_t) i].file).has_value())
                return false;
        return true;
    };

    const auto deadline = start + std::chrono::seconds (60);
    while (Clock::now() < deadline)
    {
        const auto now = Clock::now();
        if (now >= nextDrain)
        {
            const auto t0 = Clock::now();
            browser->service();
            worstDrain = std::max (worstDrain, msBetween (t0, Clock::now()));
            nextDrain += drain;
        }

        if (now >= nextFrame)
        {
            worstGap = std::max (worstGap, msBetween (lastFrame, now));
            lastFrame = now;
            ++frames;
            nextFrame += frame;
        }

        if (listed == Clock::time_point {} && browser->finished() && (int) browser->entries().size() == files)
            listed = Clock::now();
        if (listed != Clock::time_point {} && onScreenRead())
            break;

        std::this_thread::sleep_until (std::min (nextFrame, nextDrain));
    }

    const auto batches = model.batches, largest = model.largest, infos = model.infos;
    const auto modelSize = model.entries.size();
    browser.reset();
    myzel::plugin::settingsFile::setOverride (juce::File());
    audio.stop();

    const auto load = gates::loadAverage();
    const auto note = gates::format ("load average %.2f; %d frames", load, frames);
    rows.push_back (gates::atMost (gateName, "(a) listing", "longest gap between 60 Hz frames, 10,000 files", worstGap, 20.0, "ms", note));
    rows.push_back (gates::atMost (gateName, "(a) listing", "allocations in processBlock while the browser lists", (double) audio.allocations(), 0.0, "",
                                   gates::format ("%ld blocks; the listing runs on threads of its own", audio.blocks())));
    rows.push_back (gates::gated (gateName, "(a) listing", "entries listed", (double) modelSize, files, files, files, ""));
    rows.push_back (gates::atMost (gateName, "(a) listing", "largest batch", largest, formats::browser::Listing::maxBatch, "entries"));
    rows.push_back (gates::reported (gateName, "(a) listing", "time to list", listed != Clock::time_point {} ? msBetween (start, listed) : NAN, "ms",
                                     gates::format ("%d batches, drained every 16 ms, as many as fit in 1 ms", batches)));
    rows.push_back (gates::reported (gateName, "(a) listing", "longest Browser::service (take, sort, merge, the listener's model, info)", worstDrain, "ms"));
    rows.push_back (gates::reported (gateName, "(a) listing", "info lines read (the rows on screen)", infos, ""));
    juce::ignoreUnused (o);
    return rows;
}

std::vector<Row> browserLatency (const Options& o)
{
    std::vector<Row> rows;
    const auto trials = o.quick ? 3 : 8;
    constexpr double limitMs = 50.0, maxLoad = 2.0;
    constexpr int readings = 4;

    AgateProcessor p;
    p.prepareToPlay (hostRate, blockSize);
    auto& preview = p.getPreview();

    std::atomic<bool> armed { false };
    std::atomic<std::int64_t> soundedAt { 0 };
    AudioThread audio (p, [&] (const juce::AudioBuffer<float>& b, Clock::time_point t)
                       {
                           if (! armed.load() || soundedAt.load() != 0)
                               return;
                           // The preview starts at a block start; a later sample would add its offset within the block.
                           for (int i = 0; i < b.getNumSamples(); ++i)
                               if (! juce::exactlyEqual (b.getSample (0, i), 0.0f) || ! juce::exactlyEqual (b.getSample (1, i), 0.0f))
                               {
                                   const auto at = t + std::chrono::duration_cast<Clock::duration> (std::chrono::duration<double> (i / hostRate));
                                   soundedAt.store (at.time_since_epoch().count());
                                   return;
                               }
                       });

    TempFolder folder;
    const auto cacheStays = whyCacheStays (folder.dir);

    struct Reading
    {
        std::vector<double> latencies;
        double worst = NAN, load = NAN;
    };

    for (const auto headerKnown : { false, true })
    {
        double worstResident = 0.0;
        int failed = 0;

        const auto read = [&] (int reading)
        {
            Reading r;
            const auto loadBefore = gates::loadAverage();
            std::vector<juce::File> files;

            for (int t = 0; t < trials; ++t)
            {
                // A name of its own per reading: no file is ever previewed twice.
                const auto seed = reading * trials + t;
                const auto file = files.emplace_back (folder.dir.getChildFile ("cold " + juce::String (headerKnown ? "h" : "n") + juce::String (seed) + ".wav"));
                auto signal = noise (2, (int) (10 * hostRate), 1000u + (unsigned) seed + (headerKnown ? 100u : 0u));
                signal.applyGain (0.25f);
                testing::writeWav (file, signal, hostRate, 24);

                PreviewOptions options;
                if (headerKnown)
                {
                    const auto header = formats::browser::readInfo (file);
                    engine::SampleInfo i;
                    i.frames = header.frames;
                    i.rate = header.rate;
                    i.channels = header.channels;
                    i.bits = header.bits;
                    options.info = i;
                }

                // A NaN sticks and fails the row.
                if (const auto resident = dropFromPageCache (file); std::isnan (resident) || resident > worstResident)
                    worstResident = resident;

                preview.stop();
                pumpUntil ([&] { return preview.sounding() == 0; }, 2.0, [&] { preview.service(); });
                std::this_thread::sleep_for (std::chrono::milliseconds (30));
                soundedAt.store (0);
                armed.store (true);

                const auto clicked = Clock::now();
                preview.previewFile (file, options);
                const auto ok = pumpUntil ([&] { return soundedAt.load() != 0; }, 3.0, [&] { preview.service(); });
                armed.store (false);

                if (! ok)
                {
                    ++failed;
                    continue;
                }
                r.latencies.push_back (msBetween (clicked, Clock::time_point (Clock::duration (soundedAt.load()))));
            }

            preview.stop();
            pumpUntil ([&] { return preview.sounding() == 0; }, 2.0, [&] { preview.service(); });
            for (const auto& f : files)
                f.deleteFile();

            if (! r.latencies.empty())
                r.worst = *std::max_element (r.latencies.begin(), r.latencies.end());
            r.load = std::max (loadBefore, gates::loadAverage());
            return r;
        };

        // Load only makes a preview later, so a reading within the limit counts at any load and one over it only on a quiet machine.
        auto r = read (0);
        auto taken = 1;
        const auto isVoid = [&] { return r.worst > limitMs && r.load > maxLoad; };
        for (; isVoid() && taken < readings; ++taken)
        {
            std::this_thread::sleep_for (std::chrono::seconds (2));
            r = read (taken);
        }

        const auto group = headerKnown ? std::string ("(b) latency, header read for the info line") : std::string ("(b) latency, header unread");
        const auto cache = cacheStays.empty() ? gates::format ("page cache left %.0f %% at worst", 100.0 * worstResident) : std::string ("page cache not dropped");
        const auto note = gates::format ("reading %d of at most %d, %d trials, median %.1f ms, %s, load average %.2f", taken, readings, (int) r.latencies.size(),
                                         r.latencies.empty() ? NAN : gates::percentile (r.latencies, 50.0), cache.c_str(), r.load);
        auto latency = gates::atMost (gateName, group, "click to the first non-zero sample, worst", r.worst, limitMs, "ms", note);
        if (isVoid())
        {
            latency.verdict = gates::Verdict::notGated;
            latency.note = "VOID, load average above 2; " + note;
        }
        rows.push_back (latency);
        rows.push_back (gates::atMost (gateName, group, "previews that never sounded", failed, 0.0, ""));
        if (cacheStays.empty())
            rows.push_back (gates::atMost (gateName, group, "file pages still cached after the drop", 100.0 * worstResident, 1.0, "%"));
        else
            rows.push_back (gates::notGated (gateName, group, "file pages still cached after the drop", cacheStays));
    }

    audio.stop();
    rows.push_back (gates::atMost (gateName, "(b) latency", "allocations on the audio thread", (double) audio.allocations(), 0.0, ""));
    preview.service();
    return rows;
}

std::vector<Row> browserVoices (const Options& o)
{
    std::vector<Row> rows;
    TempFolder folder;

    // A whole-second loop of 220 Hz: 220 cycles, seamless, so 64 held notes sound for the whole render.
    const auto tone = folder.dir.getChildFile ("tone.wav");
    {
        juce::AudioBuffer<float> sine (1, (int) hostRate);
        for (int i = 0; i < sine.getNumSamples(); ++i)
            sine.setSample (0, i, 0.1f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * i / hostRate));
        testing::writeWav (tone, sine, hostRate, 32);
    }
    const auto clip = folder.dir.getChildFile ("clip.wav");
    testing::writeWav (clip, noise (2, 12000, 99u), hostRate, 16);

    juce::Random rng (7);
    auto instrument = engine::newInstrument (rng);
    instrument.samples.push_back (testing::sampleRef ("s00000001", tone));
    auto zone = testing::zoneOf ("z00000001", "s00000001", 60);
    zone.loop.mode = engine::LoopMode::forward;
    instrument.groups[0].zones.push_back (zone);
    instrument.groups[0].output = 1;
    engine::assignHandles (instrument);

    const auto seconds = o.quick ? 2.0 : 4.0;
    const auto total = (int) (seconds * hostRate) / blockSize;

    struct Run
    {
        juce::AudioBuffer<float> out2;
        std::uint32_t steals = 0;
        int voices = 0;
        int previewsSounded = 0;
        long allocations = 0;
        bool mainHeard = false;
        bool settled = false;
    };

    const auto run = [&] (bool withPreviews)
    {
        Run r;
        AgateProcessor p;
        p.setBusesLayout (testing::layout (juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo(), 1u));
        p.prepareToPlay (hostRate, blockSize);
        p.setInstrumentData (instrument, {});
        r.settled = testing::waitUntilSettled (p);
        auto* preview = withPreviews ? &p.getPreview() : nullptr;

        const auto channels = std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
        const auto left = p.getChannelIndexInProcessBlockBuffer (false, 1, 0);
        const auto main = p.getChannelIndexInProcessBlockBuffer (false, 0, 0);
        juce::AudioBuffer<float> block (channels, blockSize);
        r.out2.setSize (2, total * blockSize);

        PreviewOptions options;
        options.info = engine::SampleInfo { 12000, hostRate, 2, 16, "WAV" };
        std::uint64_t lastSounding = 0;

        for (int b = 0; b < total; ++b)
        {
            juce::MidiBuffer midi;
            if (b == 0)
                for (int k = 0; k < 64; ++k)
                    midi.addEvent (juce::MidiMessage::noteOn (1, 30 + k, (juce::uint8) 100), 0);

            if (preview != nullptr)
            {
                if (b % 9 == 2)
                    preview->previewFile (clip, options);
                if (b % 9 == 7)
                    preview->stop();
                preview->service();
            }

            block.clear();
            {
                myzel::testing::CountAllocations count;
                p.processBlock (block, midi);
                count.stop();
                r.allocations += count.count();
            }

            r.out2.copyFrom (0, b * blockSize, block, left, 0, blockSize);
            r.out2.copyFrom (1, b * blockSize, block, left + 1, 0, blockSize);
            if (block.getMagnitude (main, 0, blockSize) > 0.0f)
                r.mainHeard = true;
            if (preview != nullptr && preview->sounding() != 0 && preview->sounding() != lastSounding)
            {
                lastSounding = preview->sounding();
                ++r.previewsSounded;
            }

            // Give the loader time to bring each preview's head in, as a real-time host would.
            if (preview != nullptr)
                std::this_thread::sleep_for (std::chrono::milliseconds (2));
        }

        r.steals = p.getTelemetry().steals.load();
        r.voices = p.getTelemetry().activeVoices.load();
        return r;
    };

    const auto with = run (true);
    const auto without = run (false);

    const auto difference = testing::firstDifference (with.out2, without.out2);
    rows.push_back (gates::gated (gateName, "(c) voices", "instrument settled", with.settled && without.settled ? 1.0 : 0.0, 1.0, 1.0, 1.0, ""));
    rows.push_back (gates::atMost (gateName, "(c) voices", "steals with previews over a full cap of 64", with.steals, 0.0, ""));
    rows.push_back (gates::gated (gateName, "(c) voices", "voices sounding at the end", with.voices, 64.0, 64.0, 64.0, "",
                                  gates::format ("without previews %d", without.voices)));
    rows.push_back (gates::gated (gateName, "(c) voices", "Out 2 identical to the run without previews", difference < 0 ? 1.0 : 0.0, 1.0, 1.0, 1.0, "",
                                  difference < 0 ? std::string ("bit-identical") : gates::format ("first difference at sample %d", difference)));
    rows.push_back (gates::gated (gateName, "(c) voices", "previews that sounded", with.previewsSounded, 1.0, 1.0, INFINITY, ""));
    rows.push_back (gates::gated (gateName, "(c) voices", "Main carried the previews", with.mainHeard ? 1.0 : 0.0, 1.0, 1.0, 1.0, "",
                                  with.mainHeard ? "Main carried them" : "Main silent"));
    rows.push_back (gates::atMost (gateName, "(c) voices", "allocations in processBlock across the previews", (double) with.allocations, 0.0, ""));
    return rows;
}

std::vector<Row> browser (const Options& o)
{
    auto rows = browserListing (o);
    for (auto& r : browserLatency (o))
        rows.push_back (std::move (r));
    for (auto& r : browserVoices (o))
        rows.push_back (std::move (r));
    return rows;
}

} // namespace agate::measure
