#pragma once

#include "common/testing/Allocations.h"
#include "dsp/stream/FaultReader.h"
#include "dsp/stream/HalfBand.h"
#include "dsp/stream/Loader.h"
#include "dsp/stream/Store.h"
#include "dsp/stream/VoiceSource.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <deque>
#include <functional>
#include <memory>
#include <thread>
#include <vector>

// The stream area's test rig (../../src/dsp/stream/NOTES.md, M1 test plan): in-memory files behind
// the fault-injecting reader, their decoded reference, a store and a port on a loader of their own,
// and TestVoice, which reads a SampleView as the player does (its trailing edge, its rate, its kernel
// window) and fades on the engine's underrun margin, checking every frame it passes against the file.

namespace agate::stream::testing
{

inline void sleepMs (double ms) { std::this_thread::sleep_for (std::chrono::microseconds ((std::int64_t) (ms * 1000.0))); }

/** A deterministic signal, a different one per seed and channel, in −1…1. */
inline juce::AudioBuffer<float> testSignal (int channels, int frames, std::uint32_t seed)
{
    juce::AudioBuffer<float> b (channels, frames);
    for (int c = 0; c < channels; ++c)
    {
        auto h = seed * 2654435761u + (std::uint32_t) c * 40503u + 1u;
        for (int i = 0; i < frames; ++i)
        {
            h ^= h << 13;
            h ^= h >> 17;
            h ^= h << 5;
            // Noise under a slow sine, so a frame from the wrong place never matches by chance.
            b.setSample (c, i, 0.45f * std::sin (0.0007f * (float) i + (float) c) + 0.5f * ((float) (h & 0xffffu) / 65536.0f - 0.5f));
        }
    }
    return b;
}

/** The file as the same JUCE reader decodes it to float, its first two channels: what plane E must hold. */
inline juce::AudioBuffer<float> decodeAll (const juce::MemoryBlock& encoded)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (std::make_unique<juce::MemoryInputStream> (encoded, false)));
    jassert (reader != nullptr);
    const auto channels = storedChannels ((int) reader->numChannels);
    juce::AudioBuffer<float> b (channels, (int) reader->lengthInSamples);
    reader->read (b.getArrayOfWritePointers(), channels, 0, b.getNumSamples());
    return b;
}

/** Plane O at i + ½ from the reference, summed as halfBand::computeOdd() sums it (zeros beyond the file). */
inline float referenceOdd (const juce::AudioBuffer<float>& e, int channel, std::int64_t i)
{
    auto at = [&] (std::int64_t f) { return f >= 0 && f < e.getNumSamples() ? (double) e.getSample (channel, (int) f) : 0.0; };
    double acc = 0.0;
    for (int k = 0; k < halfBand::margin; ++k)
        acc += halfBand::tap (k) * (at (i - k) + at (i + 1 + k));
    return (float) acc;
}

inline float referenceEven (const juce::AudioBuffer<float>& e, int channel, std::int64_t f)
{
    return f >= 0 && f < e.getNumSamples() ? e.getSample (channel, (int) f) : 0.0f;
}

struct TestFile
{
    SampleSource source;
    std::shared_ptr<FaultFile> faults;
    juce::AudioBuffer<float> reference;
    double rate = 48000.0;

    std::int64_t frames() const noexcept { return reference.getNumSamples(); }
};

inline TestFile makeTestFile (const juce::String& name, int frames, int channels, std::uint32_t seed, double rate = 48000.0, int bits = 16)
{
    TestFile f;
    f.rate = rate;
    f.source.file = juce::File ("/agate-stream-test/" + name + ".wav");
    juce::WavAudioFormat wav;
    f.faults = std::make_shared<FaultFile> (encodeAudio (wav, testSignal (channels, frames, seed), rate, bits), seed);
    f.reference = decodeAll (f.faults->encoded());
    return f;
}

/** A plan of the head [0, head) and nothing else: a forward zone over the whole file without loops. */
inline SamplePlan headPlan (std::int64_t head)
{
    SamplePlan p;
    p.resident = { { 0, head } };
    p.wholeFileUpTo = 0;
    return p;
}

inline SamplePlan wholePlan()
{
    SamplePlan p;
    p.wholeFile = true;
    return p;
}

//==============================================================================
struct Rig
{
    explicit Rig (LoaderOptions options = {})
        : loader (std::make_shared<Loader> (options)),
          source (std::make_shared<FaultReaderSource>()),
          store (std::make_unique<Store> (loader, source, false)),
          port (makeStreamPort (loader))
    {
    }

    ~Rig()
    {
        // Pools first (they unregister from the loader), then the store; the loader joins its threads last.
        pools.clear();
        port.reset();
        store.reset();
    }

    TestFile& add (TestFile f)
    {
        files.push_back (std::make_unique<TestFile> (std::move (f)));
        source->add (files.back()->source.file, files.back()->faults);
        return *files.back();
    }

    /** Requests the plan and waits (or services the unthreaded loader) until the version is ready or failed. */
    std::shared_ptr<const SampleData> load (const TestFile& f, const SamplePlan& plan, double timeoutMs = 60000.0)
    {
        auto data = store->request (f.source, plan, {});
        const auto deadline = juce::Time::getMillisecondCounterHiRes() + timeoutMs;
        while (! data->isReady() && store->errorOf (*data).isEmpty() && juce::Time::getMillisecondCounterHiRes() < deadline)
        {
            if (loader->options().threaded)
                sleepMs (1.0);
            else
                loader->serviceUntilIdle();
            store->deliver();
        }
        return data;
    }

    RingPool& makePool (int rings, double rate = 48000.0)
    {
        pools.push_back (port->makeRingPool (rings, rate));
        return *pools.back();
    }

    std::shared_ptr<Loader> loader;
    std::shared_ptr<FaultReaderSource> source;
    std::unique_ptr<Store> store;
    std::unique_ptr<StreamPort> port;
    std::vector<std::unique_ptr<TestFile>> files;
    std::vector<std::shared_ptr<RingPool>> pools;
};

//==============================================================================
struct VoiceCounts
{
    long underruns = 0, hardUnderruns = 0, mismatches = 0, noRing = 0, offlineWaits = 0;
    std::int64_t framesChecked = 0, oddChecked = 0;

    void add (const VoiceCounts& o)
    {
        underruns += o.underruns;
        hardUnderruns += o.hardUnderruns;
        mismatches += o.mismatches;
        noRing += o.noRing;
        offlineWaits += o.offlineWaits;
        framesChecked += o.framesChecked;
        oddChecked += o.oddChecked;
    }
};

/**
    A player for the stream tests (the real one is the player area's): per tick it publishes its
    rate and keeps padFrames behind (SampleView::keep), as ZonePlayer does; its framesAhead() is the
    frames before a kernel of half-width `reach` would read outside the view; and its render moves
    the position and compares every frame it passes, and one plane-O value, with the file. A window
    that is not there sets starved().
*/
class CheckingPlayer final : public player::SamplePlayer
{
public:
    struct Params
    {
        const TestFile* file = nullptr;
        std::int64_t start = 0, end = 0;
        int direction = 1;
        double hostRate = 48000.0;
        int reach = 64;
    };

    void configure (const Params& params) noexcept { p = params; }

    void start (const player::StartParams& s) noexcept override
    {
        view = s.view;
        ratio = s.ratio;
        pos = (double) (p.direction > 0 ? p.start : p.end - 1);
        hungry = false;
        found = {};
    }

    void beginTick (double r) noexcept override
    {
        ratio = r;
        if (auto* ring = view.streamRing())
        {
            const auto x = (std::int64_t) std::floor (pos);
            ring->rate.store ((float) (ratio * p.hostRate), std::memory_order_relaxed);
            view.keep (x - padFrames, x + padFrames + 1);
        }
    }

    void setLoop (const player::LoopSpec&) noexcept override {}
    void release() noexcept override {}

    void render (float* const*, int numSamples) noexcept override
    {
        const auto from = pos;
        pos += (double) p.direction * ratio * numSamples;
        check (from, pos);
    }

    bool finished() const noexcept override { return p.direction > 0 ? pos >= (double) p.end : pos < (double) p.start; }
    int channels() const noexcept override { return view.sample() != nullptr ? view.sample()->channels : 0; }
    player::Pos position() const noexcept override { return (player::Pos) ((std::int64_t) std::floor (pos) * player::posOne); }

    std::int64_t framesAhead() const noexcept override
    {
        const auto x = (std::int64_t) std::floor (pos);
        if (p.direction > 0)
        {
            const auto end = x - p.reach + view.availableFrom (x - p.reach, 1);
            return std::max<std::int64_t> (0, end - p.reach - 1 - x);
        }

        const auto first = x + p.reach + 1 - view.availableFrom (x + p.reach, -1);
        return std::max<std::int64_t> (0, x - (first + p.reach));
    }

    bool starved() const noexcept override { return hungry; }

    double where() const noexcept { return pos; }
    StreamRing* streamRing() const noexcept { return view.streamRing(); }
    void forget() noexcept { view = {}; }

    VoiceCounts found;

private:
    void check (double from, double to) noexcept
    {
        if (hungry || view.sample() == nullptr)
            return;

        const auto a = (std::int64_t) std::floor (std::min (from, to));
        const auto b = (std::int64_t) std::floor (std::max (from, to));
        const auto lo = std::max (a, p.start) - p.reach;
        const auto hi = std::min (b, p.end - 1) + p.reach + 1;

        FrameRun run;
        if (! view.findWindow (lo, hi, run))
        {
            hungry = true;
            return;
        }

        const auto& ref = p.file->reference;
        const auto channelCount = view.sample()->channels;
        for (auto f = std::max (a, p.start); f <= std::min (b, p.end - 1); ++f)
            for (int c = 0; c < channelCount; ++c)
            {
                ++found.framesChecked;
                if (! juce::exactlyEqual (*run.evenAt (c, f), referenceEven (ref, c, f)))
                    ++found.mismatches;
            }

        const auto o = std::clamp (b, p.start, p.end - 1);
        ++found.oddChecked;
        if (! juce::exactlyEqual (*run.oddAt (0, o), referenceOdd (ref, 0, o)))
            ++found.mismatches;
    }

    Params p;
    SampleView view;
    double pos = 0.0, ratio = 1.0;
    bool hungry = false;
};

/**
    One voice as the engine drives it, on the audio thread, through the real VoiceSource over a
    CheckingPlayer: per 16-sample tick the source's verdict on what is ahead (the engine's
    underrun margin; offline, the wait), a 2 ms fade on an underrun, and a hard underrun when a
    window the player reads is not there. Built off the audio thread; start() resets it.
*/
class TestVoice
{
public:
    static constexpr int tickSamples = player::tickSamples;

    struct Params
    {
        const TestFile* file = nullptr;
        const SampleData* data = nullptr;
        std::int64_t start = 0, end = 0;        // [start, end), file frames
        int direction = 1;
        double ratio = 1.0;
        double hostRate = 48000.0;
        int lengthSamples = 0;                  // the note; 0: to the zone's end
        int fadeSamples = 96;                   // 2 ms at 48 kHz
        int reach = 64;                         // the kernel's half-width in file frames
        bool offline = false;                   // waits for data instead of fading
    };

    TestVoice()
        : spare (std::make_unique<CheckingPlayer>()), checker (spare.get())
    {
    }

    bool active() const noexcept { return playing; }
    bool fading() const noexcept { return fadeLeft >= 0; }
    double position() const noexcept { return checker->where(); }
    StreamRing* streamRing() const noexcept { return playing ? checker->streamRing() : nullptr; }

    VoiceCounts counts() const noexcept
    {
        auto c = tally;
        c.mismatches += checker->found.mismatches;
        c.framesChecked += checker->found.framesChecked;
        c.oddChecked += checker->found.oddChecked;
        return c;
    }

    void setRatio (double r) noexcept { p.ratio = r; }

    /** Audio thread (no allocation). Streams when the data are not whole and a pool is given; the port stays the first start's. */
    void start (const Params& params, StreamPort& port, RingPool* pool) noexcept
    {
        p = params;
        if (spare != nullptr)
            source = VoiceSource (std::move (spare), &port);

        tally = {};
        checker->found = {};
        checker->configure ({ p.file, p.start, p.end, p.direction, p.hostRate, p.reach });
        if (! source.open (*p.data, pool, p.direction > 0 ? p.start : p.end - 1, p.direction) && ! p.data->wholeFile)
            ++tally.noRing;

        player::StartParams s;
        s.region.start = p.start;
        s.region.end = p.end;
        s.region.reverse = p.direction < 0;
        s.ratio = p.ratio;
        source.start (s);

        playing = true;
        fadeLeft = -1;
        played = 0;
    }

    /** Audio thread: one tick. */
    void tick() noexcept
    {
        if (! playing)
            return;

        source.beginTick (p.ratio);
        if (fadeLeft < 0)
        {
            const auto ahead = source.ahead (p.ratio, p.fadeSamples, p.offline);
            if (ahead == VoiceSource::Ahead::waited)
                ++tally.offlineWaits;
            else if (ahead == VoiceSource::Ahead::fade)
            {
                ++tally.underruns;
                fadeLeft = p.fadeSamples;
            }
        }

        source.render (nullptr, tickSamples);
        played += tickSamples;
        if (source.newlyStarved())
        {
            ++tally.hardUnderruns;
            finish();
            return;
        }

        if (fadeLeft >= 0 && (fadeLeft -= tickSamples) <= 0)
            finish();
        else if (source.finished())
            finish();
        else if (p.lengthSamples > 0 && played >= p.lengthSamples)
            finish();
    }

    void finish() noexcept
    {
        source.stop();
        checker->forget();
        playing = false;
    }

private:
    Params p;
    std::unique_ptr<CheckingPlayer> spare;     // until the first start hands it to the source
    CheckingPlayer* checker = nullptr;
    VoiceSource source;
    bool playing = false;
    int fadeLeft = -1;
    int played = 0;
    VoiceCounts tally;
};

//==============================================================================
/**
    A real-time paced audio thread: calls block() every blockSamples / sampleRate seconds of wall
    time for `seconds`, counting allocations on itself. block (index, timeSeconds) runs the voices.
*/
struct PacedRun
{
    double sampleRate = 48000.0;
    int blockSamples = 256;
    double seconds = 10.0;

    long allocations = 0;
    double worstLateMs = 0.0;           // how far a block's end fell behind its wall-clock time
    double worstBlockMs = 0.0;

    void run (const std::function<void (int block, double time)>& block)
    {
        std::thread audio ([&]
                           {
                               const auto blockMs = 1000.0 * blockSamples / sampleRate;
                               const auto blocks = (int) std::ceil (seconds * sampleRate / blockSamples);
                               const auto t0 = juce::Time::getMillisecondCounterHiRes();
                               for (int i = 0; i < blocks; ++i)
                               {
                                   const auto began = juce::Time::getMillisecondCounterHiRes();
                                   {
                                       const myzel::testing::CountAllocations counter;
                                       block (i, (double) i * blockSamples / sampleRate);
                                       allocations += counter.count();
                                   }

                                   const auto ended = juce::Time::getMillisecondCounterHiRes();
                                   worstBlockMs = std::max (worstBlockMs, ended - began);
                                   const auto due = t0 + (i + 1) * blockMs;
                                   worstLateMs = std::max (worstLateMs, ended - due);
                                   if (ended < due)
                                       sleepMs (due - ended);
                               }
                           });
        audio.join();
    }
};

} // namespace agate::stream::testing
