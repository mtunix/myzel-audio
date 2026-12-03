#pragma once

#include "dsp/stream/FaultReader.h"
#include "dsp/stream/HalfBand.h"
#include "dsp/stream/Loader.h"
#include "dsp/stream/Store.h"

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

/** Operator new on this thread is counted while counting (AllocationCounter.cpp). */
void setCountingAllocations (bool) noexcept;
long countedAllocations() noexcept;
long long countedBytes() noexcept;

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
    One voice as the engine and player drive it, on the audio thread: per 16-sample tick it publishes
    its rate and keeps padFrames behind (SampleView::keep), checks the engine's underrun margin
    (need = ⌈1.25·r·(16 + fade)⌉ against the frames ahead of its kernel), and reads the whole window
    its kernel would read, comparing every frame it passes, and one plane-O value, with the file.
    A window that is not there is a hard underrun.
*/
class TestVoice
{
public:
    static constexpr int tickSamples = 16;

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

    bool active() const noexcept { return playing; }
    const VoiceCounts& counts() const noexcept { return tally; }
    bool fading() const noexcept { return fadeLeft >= 0; }
    double position() const noexcept { return pos; }
    StreamRing* streamRing() const noexcept { return ring; }

    void setRatio (double r) noexcept { p.ratio = r; }

    /** Audio thread. Streams when the data are not whole and a pool is given. */
    void start (const Params& params, StreamPort& port, RingPool* pool) noexcept
    {
        p = params;
        streamPort = &port;
        pos = (double) (p.direction > 0 ? p.start : p.end - 1);
        ring = (! p.data->wholeFile && pool != nullptr) ? port.startStream (*pool, *p.data, (std::int64_t) pos, p.direction) : nullptr;
        if (! p.data->wholeFile && ring == nullptr)
            ++tally.noRing;
        view = SampleView (p.data, ring);
        playing = true;
        fadeLeft = -1;
        played = 0;
    }

    /** Audio thread: one tick. */
    void tick() noexcept
    {
        if (! playing)
            return;

        const auto x = (std::int64_t) std::floor (pos);
        if (ring != nullptr)
        {
            ring->rate.store ((float) (p.ratio * p.hostRate), std::memory_order_relaxed);
            view.keep (x - padFrames, x + padFrames + 1);
        }

        if (fadeLeft < 0)
        {
            const auto remaining = p.direction > 0 ? p.end - x : x - p.start + 1;
            const auto need = std::min<std::int64_t> ((std::int64_t) std::ceil (1.25 * p.ratio * (double) (tickSamples + p.fadeSamples)), std::max<std::int64_t> (0, remaining));
            if (ahead (x) < need)
            {
                if (p.offline && streamPort->waitForData (view, x, p.direction, need))
                    ++tally.offlineWaits;
                else
                {
                    ++tally.underruns;
                    fadeLeft = p.fadeSamples;
                }
            }
        }

        const auto from = pos;
        pos += (double) p.direction * p.ratio * tickSamples;
        played += tickSamples;
        check (from, pos);

        if (fadeLeft >= 0 && (fadeLeft -= tickSamples) <= 0)
            finish();
        else if (p.direction > 0 ? pos >= (double) p.end : pos < (double) p.start)
            finish();
        else if (p.lengthSamples > 0 && played >= p.lengthSamples)
            finish();
    }

    void finish() noexcept
    {
        if (ring != nullptr)
            streamPort->stopStream (*ring);
        ring = nullptr;
        view = {};
        playing = false;
    }

private:
    /** Frames the position can advance before the kernel reads outside what the view holds (the player's framesAhead()). */
    std::int64_t ahead (std::int64_t x) const noexcept
    {
        if (p.direction > 0)
        {
            const auto end = x - p.reach + view.availableFrom (x - p.reach, 1);
            return std::max<std::int64_t> (0, end - p.reach - 1 - x);
        }

        const auto first = x + p.reach + 1 - view.availableFrom (x + p.reach, -1);
        return std::max<std::int64_t> (0, x - (first + p.reach));
    }

    void check (double from, double to) noexcept
    {
        const auto a = (std::int64_t) std::floor (std::min (from, to));
        const auto b = (std::int64_t) std::floor (std::max (from, to));
        const auto lo = std::max (a, p.start) - p.reach;
        const auto hi = std::min (b, p.end - 1) + p.reach + 1;

        FrameRun run;
        if (! view.findWindow (lo, hi, run))
        {
            ++tally.hardUnderruns;
            finish();
            return;
        }

        const auto& ref = p.file->reference;
        const auto channels = p.data->channels;
        for (auto f = std::max (a, p.start); f <= std::min (b, p.end - 1); ++f)
            for (int c = 0; c < channels; ++c)
            {
                ++tally.framesChecked;
                if (! juce::exactlyEqual (*run.evenAt (c, f), referenceEven (ref, c, f)))
                    ++tally.mismatches;
            }

        const auto o = std::clamp (b, p.start, p.end - 1);
        ++tally.oddChecked;
        if (! juce::exactlyEqual (*run.oddAt (0, o), referenceOdd (ref, 0, o)))
            ++tally.mismatches;
    }

    Params p;
    StreamPort* streamPort = nullptr;
    StreamRing* ring = nullptr;
    SampleView view;
    double pos = 0.0;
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
                                   setCountingAllocations (true);
                                   block (i, (double) i * blockSamples / sampleRate);
                                   setCountingAllocations (false);
                                   allocations += countedAllocations();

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
