// Gate 6 through the real engine (src/dsp/stream/NOTES.md, Gates): 16-bit stereo files of 20 s in
// memory behind the fault-injecting reader (2 ± 2 ms a read), a threaded loader, H = 32 768,
// rendered in 256-sample blocks paced by the clock as a host's audio thread would be. Voices play
// in lanes: each lane plays 4 s notes back to back on random keys (±12 st, ratios 0.5…2), the lane's
// file chosen by velocity. Underruns are the engine's telemetry and the observer's kills, which
// name the zone, so each is attributed to its file.

#include "support/EngineRig.h"
#include "support/MeasureKit.h"

#include "dsp/stream/FrameReader.h"

#if defined(__linux__)
    #include <fcntl.h>
    #include <unistd.h>
#endif

#include <map>
#include <numbers>
#include <random>
#include <set>

namespace agate::measure
{

namespace
{
    constexpr const char* gate = "stream";
    constexpr int numFiles = 8, block = 256, isolatedKey = 100;
    constexpr double rate = 48000.0, noteSeconds = 4.0, fileSeconds = 20.0;

    using Reason = engine::VoiceEvent::Reason;
    using Kind = engine::VoiceEvent::Kind;

    struct Files
    {
        MemoryFiles memory;
        std::array<juce::File, numFiles> paths;     // file 0: a 220 Hz sine at 0.5, whose fades are measured
        std::shared_ptr<stream::ReaderSource> readers;
    };

    juce::AudioBuffer<float> laneAudio (int i)
    {
        juce::Random noise (17 + i);
        auto audio = sineBuffer (i == 0 ? 220.0 : 110.0 * (i + 1), rate, (std::int64_t) (fileSeconds * rate), 2, i == 0 ? 0.5 : 0.3);
        if (i > 0)
            for (int ch = 0; ch < 2; ++ch)
                for (int n = 0; n < audio.getNumSamples(); ++n)
                    audio.addSample (ch, n, 0.05f * (noise.nextFloat() - 0.5f));
        return audio;
    }

    std::unique_ptr<Files> makeFiles()
    {
        auto f = std::make_unique<Files>();
        for (int i = 0; i < numFiles; ++i)
        {
            f->paths[(size_t) i] = f->memory.add (kit::format ("stream%d", i), laneAudio (i), rate, 16);
            f->memory.faults (f->paths[(size_t) i])->jitterMs = 4.0;
        }
        f->readers = f->memory.source();
        return f;
    }

    /**
        Zone f plays file f at velocities 16f + 1 … 16f + 16 over keys 36…84: files 1…7 on Main, file 0
        on Out 2, so Main shows whether the instrument plays on while file 0 fails; with `isolated`,
        key 100 plays file 0 at its root (220 Hz) alone on Out 3, the voice whose fade is measured.
        ENV 1 ignores velocity, so every lane plays at full level.
    */
    engine::Instrument laneInstrument (const Files& f, bool isolated)
    {
        auto in = bareInstrument();
        in.voice.polyphony = 256;
        in.voice.env[0].velocity = 0.0f;
        engine::Group zero;
        zero.id = "g000000f0";
        zero.output = 1;
        for (int i = 0; i < numFiles; ++i)
        {
            const auto sid = kit::format ("s%08x", i + 1);
            in.samples.push_back (sampleOf (sid, f.paths[(size_t) i]));
            auto z = wholeZone (kit::format ("z%08x", i + 1), sid, 60);
            z.keyLo = 36;
            z.keyHi = 84;
            z.velLo = 16 * i + 1;
            z.velHi = 16 * i + 16;
            (i == 0 ? zero : in.groups[0]).zones.push_back (z);
        }
        in.groups.push_back (zero);
        if (isolated)
        {
            engine::Group g;
            g.id = "g000000ff";
            g.output = 2;
            auto z = wholeZone ("z000000ff", "s00000001", isolatedKey);
            z.keyLo = z.keyHi = isolatedKey;
            g.zones.push_back (z);
            in.groups.push_back (g);
        }
        return in;
    }

    /** Drops a file from the page cache, so the run reads the disk (Linux; elsewhere the cache stays warm). */
    void evictFromPageCache (const juce::File& file)
    {
#if defined(__linux__)
        const auto fd = ::open (file.getFullPathName().toRawUTF8(), O_RDONLY);
        if (fd >= 0)
        {
            ::fdatasync (fd);
            ::posix_fadvise (fd, 0, 0, POSIX_FADV_DONTNEED);
            ::close (fd);
        }
#else
        juce::ignoreUnused (file);
#endif
    }

    struct Lanes
    {
        std::vector<engine::Event> events;
        int notes = 0;
    };

    /** `voices` lanes of 4 s notes, staggered evenly, each on file fileOf (lane), keys 60 ± semis, released 150 ms before the next. */
    Lanes lanes (int voices, double seconds, int semis, const std::function<int (int)>& fileOf, std::uint32_t seed)
    {
        Lanes out;
        std::mt19937 rng (seed);
        std::uniform_int_distribution<int> keys (-semis, semis);
        std::map<std::pair<int, int>, std::int64_t> heldUntil;     // (channel, key) → its note-off
        const auto noteFrames = (std::int64_t) (noteSeconds * rate), gap = (std::int64_t) (0.15 * rate);
        const auto total = (std::int64_t) (seconds * rate);

        // In time order, so a key's last note-off is the one sounding now.
        std::vector<std::pair<std::int64_t, int>> starts;
        for (int lane = 0; lane < voices; ++lane)
            for (auto t = (std::int64_t) ((double) lane * (double) noteFrames / voices); t < total; t += noteFrames)
                starts.emplace_back (t, lane);
        std::stable_sort (starts.begin(), starts.end());

        for (const auto& [t, lane] : starts)
        {
            const auto channel = lane % 16;
            const auto velocity = (float) (16 * fileOf (lane) + 8) / 127.0f;
            int key = 0;
            do
                key = 60 + keys (rng);
            while (heldUntil.contains ({ channel, key }) && heldUntil[{ channel, key }] > t);
            heldUntil[{ channel, key }] = t + noteFrames - gap;
            out.events.push_back (events::on (t, key, velocity, channel));
            out.events.push_back (events::off (t + noteFrames - gap, key, channel));
            ++out.notes;
        }
        return out;
    }

    struct Run
    {
        Rendered rendered;
        std::uint32_t underruns = 0, hardUnderruns = 0;
        double loaderCpu = 0.0, busy = 0.0, seconds = 0.0, worstToEmpty = 0.0;
        kit::OtherThreadCounters::Totals loaderWork;
        std::map<engine::Handle, int> fileOfZone;
        std::vector<engine::VoiceEvent> underrunKills;
        long allocations = 0;
    };

    Run runLanes (const Files& files, int voices, double seconds, std::int64_t head, int workers, int semis, const std::function<int (int)>& fileOf,
                  bool isolated, const std::function<void (EngineRig&, std::int64_t)>& atBlock, bool keepAudio)
    {
        RigSetup setup;
        setup.hostRate = rate;
        setup.maxBlock = block;
        setup.threaded = true;
        setup.workers = workers;
        setup.readers = files.readers;
        setup.streaming.loadIntoRam = false;
        setup.streaming.preloadFrames = head;
        EngineRig rig (setup);

        Run run;
        std::string error;
        if (! rig.load (laneInstrument (files, isolated), &error))
        {
            run.underruns = ~0u;
            return run;
        }
        for (const auto& g : rig.instrument().groups)
            for (const auto& z : g.zones)
                run.fileOfZone[z.handle] = z.id == "z000000ff" ? -1 : z.sampleId.getHexValue32() - 1;

        auto script = lanes (voices, seconds, semis, fileOf, 0x5eedu + (std::uint32_t) voices);
        if (isolated)
        {
            script.events.push_back (events::on ((std::int64_t) (1.0 * rate), isolatedKey, 1.0f, 15));
            script.events.push_back (events::off ((std::int64_t) ((seconds - 0.5) * rate), isolatedKey, 15));
        }

        rig.loader().stats().resetWorst();
        const auto busy0 = rig.loader().stats().busyMs.load();
        const auto process0 = kit::processCpuSeconds();
        const kit::OtherThreadCounters loaderCounters;
        const auto total = (std::int64_t) (seconds * rate);
        run.rendered = rig.render (script.events, total, { block, 0u, true, keepAudio }, [&] (std::int64_t pos)
                                   {
                                       if (atBlock)
                                           atBlock (rig, pos);
                                   });
        run.loaderCpu = (kit::processCpuSeconds() - process0 - run.rendered.audioCpuSeconds) / seconds;
        run.busy = (rig.loader().stats().busyMs.load() - busy0) / 1000.0 / seconds;
        run.loaderWork = loaderCounters.read();
        run.worstToEmpty = rig.loader().stats().worstSecondsToEmpty.load();
        run.underruns = rig.telemetry().underruns.load();
        run.hardUnderruns = rig.telemetry().hardUnderruns.load();
        run.allocations = run.rendered.allocations;
        run.seconds = seconds;
        for (const auto& e : run.rendered.voiceEvents)
            if (e.kind == Kind::kill && e.reason == Reason::underrun)
                run.underrunKills.push_back (e);
        return run;
    }

    std::string describeRun (const Run& r)
    {
        return kit::format ("paced in real time, %d-sample blocks, worst block %.2f ms late; loader CPU %.0f %% of a core (busy %.0f %%), worst time to empty %.3f s",
                            block, r.rendered.worstLateMs, 100.0 * r.loaderCpu, 100.0 * r.busy, r.worstToEmpty > 1.0e8 ? 0.0 : r.worstToEmpty);
    }

    // The loader CPU row's note: its threads' work in instructions, which the clock does not scale (src/dsp/stream/NOTES.md, The loader's CPU figure).
    std::string describeLoaderWork (const Run& r)
    {
        const auto& w = r.loaderWork;
        if (w.threads == 0)
            return kit::format ("busy %.0f %%", 100.0 * r.busy);
        return kit::format ("busy %.0f %%; %d threads but the audio one, in user space: %.0f M instructions per second, %.2f per cycle, at %.2f GHz, "
                            "%.0f %% of the cycles on efficiency cores",
                            100.0 * r.busy, w.threads, w.instructions / r.seconds * 1.0e-6, w.cycles > 0.0 ? w.instructions / w.cycles : 0.0,
                            w.userSeconds > 0.0 ? w.cycles / w.userSeconds * 1.0e-9 : 0.0, w.cycles > 0.0 ? 100.0 * w.efficiencyCycles / w.cycles : 0.0);
    }

    //==========================================================================
    std::vector<Row> nominalRows (const Files& files, const std::string& name, int voices, double seconds, std::int64_t head, int workers, int semis, bool gated)
    {
        const auto r = runLanes (files, voices, seconds, head, workers, semis, [] (int lane) { return lane % numFiles; }, false, {}, false);
        const auto group = kit::format ("nominal: %s", name.c_str());
        std::vector<Row> rows;
        if (r.underruns == ~0u)
            return { kit::gated (gate, group, "load", 1.0, 0.0, 0.0, 0.0, "") };
        const auto notes = lanes (voices, seconds, semis, [] (int lane) { return lane % numFiles; }, 0).notes;
        if (gated)
        {
            rows.push_back (kit::gated (gate, group, "underruns", (double) r.underruns, 0.0, 0.0, 0.0, "", kit::format ("%d notes; ", notes) + describeRun (r)));
            rows.push_back (kit::gated (gate, group, "hard underruns", (double) r.hardUnderruns, 0.0, 0.0, 0.0, ""));
            rows.push_back (kit::gated (gate, group, "allocations in process()", (double) r.allocations, 0.0, 0.0, 0.0, ""));
            rows.push_back (kit::reported (gate, group, "loader CPU", 100.0 * r.loaderCpu, "% of a core", describeLoaderWork (r)));
            rows.push_back (kit::reported (gate, group, "worst time to empty", r.worstToEmpty > 1.0e8 ? 0.0 : r.worstToEmpty, "s"));
            rows.push_back (kit::reported (gate, group, "worst block lateness", r.rendered.worstLateMs, "ms", "the audio thread's pacing, not the loader"));
        }
        else
        {
            rows.push_back (kit::reported (gate, group, "underruns", (double) r.underruns,
                                           "", kit::format ("of %d notes; hard %u; ", notes, r.hardUnderruns) + describeRun (r)));
        }
        return rows;
    }

    /** Stall: file 0 held for stallMs from 3 s, under lanes 0…15, with the isolated sine (Out 2) held with it. */
    std::vector<Row> stallRows (const Files& files, int voices, double stallMs)
    {
        const auto fileOf = [] (int lane) { return lane < 16 ? 0 : 1 + (lane - 16) % (numFiles - 1); };
        const auto from = (std::int64_t) (3.0 * rate), until = from + (std::int64_t) (stallMs / 1000.0 * rate);
        const auto seconds = 3.0 + stallMs / 1000.0 + 4.5;
        auto stalled = files.memory.faults (files.paths[0]);
        auto holding = false;
        const auto r = runLanes (files, voices, seconds, 32768, 2, 12, fileOf, true, [&] (EngineRig&, std::int64_t pos)
                                 {
                                     if (pos >= from && pos < until && ! holding)
                                     {
                                         stalled->hold();
                                         holding = true;
                                     }
                                     if (pos >= until && holding)
                                     {
                                         stalled->release();
                                         holding = false;
                                     }
                                 }, true);
        stalled->release();

        const auto group = kit::format ("stall: file 0 held %.0f ms under 16 lanes", stallMs);
        if (r.underruns == ~0u)
            return { kit::gated (gate, group, "load", 1.0, 0.0, 0.0, 0.0, "") };

        // Attribute each underrun kill to its file; a voice is killed once, so kills are voices.
        int onStalled = 0, onOthers = 0, onSine = 0, afterStall = 0;
        std::set<int> slots;
        for (const auto& k : r.underrunKills)
        {
            const auto it = r.fileOfZone.find (k.zone);
            const auto file = it != r.fileOfZone.end() ? it->second : -2;
            onStalled += file == 0 ? 1 : 0;
            onSine += file == -1 ? 1 : 0;
            onOthers += file > 0 ? 1 : 0;
            afterStall += k.time > until + (std::int64_t) (1.0 * rate) ? 1 : 0;
        }

        // The voices that were streaming file 0 when the hold began: their starts before it, not ended before it.
        std::map<int, bool> soundingAtStall;
        int startedDuring = 0;
        for (const auto& e : r.rendered.voiceEvents)
        {
            const auto it = r.fileOfZone.find (e.zone);
            if (it == r.fileOfZone.end() || it->second != 0)
                continue;
            if (e.kind == Kind::start && e.time < from)
                soundingAtStall[e.slot] = true;
            if (e.kind == Kind::end && e.time < from)
                soundingAtStall.erase (e.slot);
            startedDuring += e.kind == Kind::start && e.time >= from && e.time < until ? 1 : 0;
        }

        std::vector<Row> rows;
        rows.push_back (kit::gated (gate, group, "underruns on file 0, voices sounding when the hold began", (double) onStalled, (double) soundingAtStall.size(),
                                    (double) soundingAtStall.size(), (double) (soundingAtStall.size() + (size_t) startedDuring), "",
                                    kit::format ("one per voice: %zu sounding, plus at most the %d notes started on it during the hold", soundingAtStall.size(), startedDuring)));
        rows.push_back (kit::gated (gate, group, "telemetry count = kills (one count per voice)", (double) r.underruns,
                                    (double) r.underrunKills.size(), (double) r.underrunKills.size(), (double) r.underrunKills.size(), ""));
        rows.push_back (kit::gated (gate, group, "underruns on the other seven files", (double) onOthers, 0.0, 0.0, 0.0, ""));
        rows.push_back (kit::gated (gate, group, "hard underruns", (double) r.hardUnderruns, 0.0, 0.0, 0.0, ""));
        rows.push_back (kit::gated (gate, group, "underruns later than 1 s after the hold (new notes on file 0 stream)", (double) afterStall, 0.0, 0.0, 0.0, ""));
        rows.push_back (kit::gated (gate, group, "allocations in process()", (double) r.allocations, 0.0, 0.0, 0.0, "", describeRun (r)));

        // The isolated voice's fade on Out 3: file 0 at its root, 220 Hz at 0.5, the family's click crest.
        const auto sineKill = std::find_if (r.underrunKills.begin(), r.underrunKills.end(), [&] (const engine::VoiceEvent& k)
                                            { const auto it = r.fileOfZone.find (k.zone); return it != r.fileOfZone.end() && it->second == -1; });
        if (sineKill == r.underrunKills.end())
        {
            rows.push_back (kit::gated (gate, group, "the isolated 220 Hz voice on file 0 underran", (double) onSine, 1.0, 1.0, 1.0, ""));
        }
        else
        {
            const auto crest = clickCrestDb (r.rendered.channels[4], sineKill->time - (std::int64_t) (0.005 * rate),
                                             sineKill->time + sineKill->fadeSamples + (std::int64_t) (0.05 * rate), 0.5 / std::sqrt (2.0));
            const auto crestR = clickCrestDb (r.rendered.channels[5], sineKill->time - (std::int64_t) (0.005 * rate),
                                              sineKill->time + sineKill->fadeSamples + (std::int64_t) (0.05 * rate), 0.5 / std::sqrt (2.0));
            rows.push_back (kit::gated (gate, group, "the fade's click crest (the isolated 220 Hz voice on file 0)", std::max (crest, crestR), -60.0,
                                        -std::numeric_limits<double>::infinity(), -60.0, "dB",
                                        kit::format ("fade %d samples, %.1f ms after the hold", sineKill->fadeSamples, 1000.0 * (double) (sineKill->time - from) / rate)));
        }
        return rows;
    }

    /** Failing: file 0 fails from frame 60 000 under lanes 0…15. */
    std::vector<Row> failingRows (const Files& files, int voices)
    {
        auto failing = files.memory.faults (files.paths[0]);
        failing->failFrom = 60000;
        const auto fileOf = [] (int lane) { return lane < 16 ? 0 : 1 + (lane - 16) % (numFiles - 1); };
        const auto seconds = 6.0;
        const auto r = runLanes (files, voices, seconds, 32768, 2, 12, fileOf, false, {}, true);
        failing->failFrom = -1;

        const auto group = std::string ("failing: file 0 fails from frame 60 000 under 16 lanes");
        if (r.underruns == ~0u)
            return { kit::gated (gate, group, "load", 1.0, 0.0, 0.0, 0.0, "") };

        int onFailing = 0, onOthers = 0;
        for (const auto& k : r.underrunKills)
        {
            const auto it = r.fileOfZone.find (k.zone);
            (it != r.fileOfZone.end() && it->second == 0 ? onFailing : onOthers)++;
        }

        // The instrument plays on: Main's level over the last second against the second before the failure.
        const auto level = [&] (double from, double to)
        {
            double e = 0.0;
            for (auto i = (std::int64_t) (from * rate); i < (std::int64_t) (to * rate); ++i)
                e += (double) r.rendered.main (0)[(size_t) i] * r.rendered.main (0)[(size_t) i];
            return std::sqrt (e / ((to - from) * rate));
        };
        const auto before = level (4.0, 4.5), after = level (seconds - 1.0, seconds);

        std::vector<Row> rows;
        rows.push_back (kit::gated (gate, group, "voices on file 0 that faded and counted", (double) onFailing, 16.0, 1.0,
                                    std::numeric_limits<double>::infinity(), "", "every note on it reaches frame 60 000"));
        rows.push_back (kit::gated (gate, group, "underruns on the other files", (double) onOthers, 0.0, 0.0, 0.0, ""));
        rows.push_back (kit::gated (gate, group, "hard underruns", (double) r.hardUnderruns, 0.0, 0.0, 0.0, ""));
        rows.push_back (kit::gated (gate, group, "Main (files 1…7) plays on: the last second against 4…4.5 s", kit::toDb (after / before), 0.0, -3.0, 3.0, "dB",
                                    "file 0 plays on Out 2"));
        return rows;
    }

    /**
        A chord of 64 streaming voices replaced by 64 new notes at one sample: 32 old voices fade in the
        overflow, the other 32 are cut to make room, and every new voice must find a ring at once (the
        cut voices' rings are taken back before the loader frees them, src/dsp/stream/NOTES.md, Rings).
        Offline, voices wait for their data, so an underrun here can only be a voice left without a ring.
    */
    std::vector<Row> chordRows (bool paced)
    {
        MemoryFiles memory;
        const auto path = memory.add ("chord", sineBuffer (220.0, rate, (std::int64_t) (5.0 * rate), 2, 0.3), rate, 16);

        RigSetup setup;
        setup.threaded = true;
        setup.readers = memory.source();
        setup.streaming.loadIntoRam = false;
        setup.streaming.preloadFrames = 32768;
        EngineRig rig (setup);

        auto in = bareInstrument();
        in.voice.polyphony = 64;
        in.samples.push_back (sampleOf ("s00000001", path));
        auto z = wholeZone ("z00000001", "s00000001", 60);
        z.pitchTracking = 0.0f;
        in.groups[0].zones.push_back (z);

        const auto group = std::string (paced ? "a streaming chord of 64 replaced at one sample, paced" : "a streaming chord of 64 replaced at one sample, offline");
        if (! rig.load (in))
            return { kit::gated (gate, group, "load", 1.0, 0.0, 0.0, 0.0, "") };

        rig.context.offline = ! paced;
        std::vector<engine::Event> ev;
        for (int k = 0; k < 64; ++k)
            ev.push_back (events::on (0, k));
        for (int k = 0; k < 64; ++k)
            ev.push_back (events::on (24000, 64 + k));

        const auto r = rig.render (ev, (std::int64_t) (3.0 * rate), { 512, 0u, paced, false });
        const auto underruns = (double) rig.telemetry().underruns.load();
        const auto cuts = (double) rig.telemetry().forcedCuts.load();
        const auto detail = kit::format ("%.0f forced cuts", cuts);
        if (paced)
            return { kit::reported (gate, group, "underruns", underruns, "", detail + "; 64 heads of 0.68 s refill at once") };

        return { kit::gated (gate, group, "underruns", underruns, 0.0, 0.0, 0.0, "", detail),
                 kit::gated (gate, group, "hard underruns", (double) rig.telemetry().hardUnderruns.load(), 0.0, 0.0, 0.0, ""),
                 kit::gated (gate, group, "allocations in process()", (double) r.allocations, 0.0, 0.0, 0.0, "") };
    }
} // namespace

std::vector<Row> streaming (const Options& o)
{
    // Runs alone: the pacing and the loader's CPU are measured against the clock.
    const auto files = makeFiles();
    const auto voices = o.voices > 0 ? o.voices : 64;
    const auto seconds = o.seconds > 0.0 ? o.seconds : (o.quick ? 8.0 : 60.0);
    const auto head = o.head > 0 ? o.head : 32768;
    const auto workers = o.workers > 0 ? o.workers : 2;

    std::vector<Row> rows;
    auto add = [&] (std::vector<Row> more) { rows.insert (rows.end(), more.begin(), more.end()); };
    add (nominalRows (*files, kit::format ("%d voices, %.0f s, H %lld, %d workers, +-12 st", voices, seconds, (long long) head, workers), voices, seconds, head,
                      workers, 12, true));
    add (stallRows (*files, 64, o.stallMs > 0.0 ? o.stallMs : 3000.0));
    add (failingRows (*files, 64));
    add (chordRows (false));
    add (chordRows (true));
    if (! o.quick)
    {
        add (nominalRows (*files, "128 voices, 20 s", 128, 20.0, 32768, 2, 12, false));
        add (nominalRows (*files, "256 voices, 20 s, 4 workers", 256, 20.0, 32768, 4, 12, false));
        add (nominalRows (*files, "64 voices, 20 s, H 8 192", 64, 20.0, 8192, 2, 12, false));
        add (nominalRows (*files, "64 voices, 20 s, 1 worker", 64, 20.0, 32768, 1, 12, false));
        add (nominalRows (*files, "64 voices, 20 s, +-24 st (r up to 4)", 64, 20.0, 32768, 2, 24, false));
    }
    rows.push_back (kit::notBuilt (gate, "real time", "RealtimeSanitizer", "needs Clang >= 20 (AGATE_RTSAN); this build is GCC: the allocation counter stands in"));
    return rows;
}

/** Gate 12's streaming row: 64 voices on 16-bit stereo files on disk (.cache/agate/perf, written once, evicted from the page cache before the run). */
std::vector<Row> diskStreaming (const Options& o)
{
    const auto folder = juce::File (AGATE_TEST_DATA_DIR).getChildFile ("../../../.cache/agate/perf");
    folder.createDirectory();

    Files files;
    files.readers = stream::makeFileReaderSource();
    for (int i = 0; i < numFiles; ++i)
    {
        const auto path = folder.getChildFile (kit::format ("perf%d.wav", i));
        if (! path.existsAsFile())
        {
            juce::WavAudioFormat wav;
            const auto bytes = stream::encodeAudio (wav, laneAudio (i), rate, 16, false);
            path.replaceWithData (bytes.getData(), bytes.getSize());
        }
        files.paths[(size_t) i] = path;
        evictFromPageCache (path);
    }

    const auto seconds = o.seconds > 0.0 ? o.seconds : (o.quick ? 8.0 : 60.0);
    const auto r = runLanes (files, 64, seconds, 32768, o.workers > 0 ? o.workers : 2, 12, [] (int lane) { return lane % numFiles; }, false, {}, false);
    const auto group = kit::format ("64 voices streaming from disk, %.0f s, H 32768", seconds);
    if (r.underruns == ~0u)
        return { kit::gated ("perf", group, "load", 1.0, 0.0, 0.0, 0.0, "") };
    return {
        kit::gated ("perf", group, "underruns", (double) r.underruns, 0.0, 0.0, 0.0, "", describeRun (r) + "; " + folder.getFullPathName().toStdString()),
        kit::gated ("perf", group, "hard underruns", (double) r.hardUnderruns, 0.0, 0.0, 0.0, ""),
        kit::reported ("perf", group, "loader CPU", 100.0 * r.loaderCpu, "% of a core", describeLoaderWork (r)),
        kit::reported ("perf", group, "worst time to empty", r.worstToEmpty > 1.0e8 ? 0.0 : r.worstToEmpty, "s"),
    };
}

} // namespace agate::measure
