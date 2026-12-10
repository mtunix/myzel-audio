// Placement: Master bus (no latency) or Any track, where Switch may run before its Tap (PLAN.md, Placement).

#include "support/Rig.h"

#include <catch2/catch_test_macros.hpp>

#include <map>

using namespace calcite;
using namespace calcite::testing;
using Set = juce::AudioChannelSet;

TEST_CASE ("Placement: Master bus by default with no latency; Any track reports 20 ms or a block, and the session keeps it", "[placement][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SwitchProcessor sw;
    sw.prepareToPlay (48000.0, 512);
    CHECK_FALSE (sw.isAnyTrack());
    CHECK (sw.getLatencySamples() == 0);

    sw.setAnyTrack (true);
    CHECK (sw.getLatencySamples() == 960);
    sw.prepareToPlay (96000.0, 512);
    CHECK (sw.getLatencySamples() == 1920);
    sw.prepareToPlay (48000.0, 2048);
    CHECK (sw.getLatencySamples() == 2048);
    sw.prepareToPlay (44100.0, 512);
    CHECK (sw.getLatencySamples() == 882);

    const auto saved = stateOf (sw);
    CHECK (treeOf (saved).getProperty (params::anyTrack).toString() == "1");

    SwitchProcessor restored;
    restored.prepareToPlay (48000.0, 512);
    restore (restored, saved);
    CHECK (restored.isAnyTrack());
    CHECK (restored.getLatencySamples() == 960);
    CHECK (stateOf (restored) == saved);

    // A session saved before Placement existed opens on Master bus.
    auto tree = treeOf (saved);
    tree.removeProperty (params::anyTrack, nullptr);
    restore (restored, save (tree));
    CHECK_FALSE (restored.isAnyTrack());
    CHECK (restored.getLatencySamples() == 0);

    sw.setAnyTrack (false);
    CHECK (sw.getLatencySamples() == 0);
}

namespace
{
    /** Switch runs each block before its Tap writes it, as REAPER runs two plain tracks side by side. */
    struct SwitchFirst
    {
        explicit SwitchFirst (bool anyTrack, int block = 256)
            : pair (Set::stereo(), Set::stereo(), 48000.0, block), blockSize (block)
        {
            pair.sw.setAnyTrack (anyTrack);
            pair.listenUnmatched();
        }

        /** One block at pos: the mix is noise, kept by position; returns what Switch played. */
        juce::AudioBuffer<float> step (std::int64_t pos, bool tapRuns = true)
        {
            auto mix = noise (2, blockSize, (unsigned) (pos / blockSize) + 7u);
            for (int i = 0; i < blockSize; ++i)
                mixAt[pos + i] = { mix.getSample (0, i), mix.getSample (1, i) };
            processAt (pair.sw, pair.switchHead, mix, pos);
            if (tapRuns)
            {
                auto tapIn = sourceBlock (2, pos, blockSize);
                processAt (pair.tap, pair.tapHead, tapIn, pos);
            }
            return mix;
        }

        Pair pair;
        int blockSize;
        std::map<std::int64_t, std::array<float, 2>> mixAt;
    };
}

TEST_CASE ("Placement: with Switch running before its Tap, Master bus says Tap late and Any track plays the reference aligned", "[placement][handover][status]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    SECTION ("Master bus: nothing to read, and the status says why")
    {
        SwitchFirst host (false);
        long heard = 0;
        for (std::int64_t pos = 0; pos < 48000; pos += 256)
        {
            const auto out = host.step (pos);
            if (pos >= 4800) // past the crossfade from the mix
                for (int i = 0; i < 256; ++i)
                    heard += juce::exactlyEqual (out.getSample (0, i), 0.0f) ? 0 : 1;
        }
        CHECK (heard == 0);
        CHECK (host.pair.sw.getStatus() == SwitchProcessor::Status::tapLate);
    }

    SECTION ("Any track: Reference is the source D samples back, bit for bit, and Mix the input D samples back")
    {
        SwitchFirst host (true);
        const auto d = host.pair.sw.anyTrackDelay();
        REQUIRE (d == 960);
        long refMismatches = 0, mixMismatches = 0;

        for (std::int64_t pos = 0; pos < 48000; pos += 256)
        {
            const auto out = host.step (pos);
            if (pos >= 4800)
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < 256; ++i)
                        refMismatches += juce::exactlyEqual (out.getSample (ch, i), sourceAt (pos + i - d, ch)) ? 0 : 1;
        }
        CHECK (refMismatches == 0);
        CHECK (host.pair.sw.getStatus() == SwitchProcessor::Status::linked);

        setParam (host.pair.sw.getState(), params::listen, 0.0f);
        for (std::int64_t pos = 48000; pos < 96000; pos += 256)
        {
            const auto out = host.step (pos);
            if (pos >= 48000 + 4800)
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < 256; ++i)
                        mixMismatches += juce::exactlyEqual (out.getSample (ch, i), host.mixAt.at (pos + i - d)[(size_t) ch]) ? 0 : 1;
        }
        CHECK (mixMismatches == 0);
    }

    SECTION ("After a stop the ring holds stream-order frames: still Tap late")
    {
        SwitchFirst host (false);
        for (std::int64_t k = 0; k < 6 * 48000; k += 256)
        {
            auto tapIn = sourceBlock (2, k, 256);
            processAt (host.pair.tap, host.pair.tapHead, tapIn, std::nullopt);
            auto out = noise (2, 256, 3u);
            processAt (host.pair.sw, host.pair.switchHead, out, std::nullopt);
        }
        REQUIRE (host.pair.sw.getStatus() == SwitchProcessor::Status::linked);

        for (std::int64_t pos = 0; pos < 24000; pos += 256)
            host.step (pos);
        CHECK (host.pair.sw.getStatus() == SwitchProcessor::Status::tapLate);
    }

    SECTION ("A Tap that stopped running is No signal, not Tap late")
    {
        SwitchFirst host (false);
        for (std::int64_t pos = 0; pos < 24000; pos += 256)
            host.step (pos);
        REQUIRE (host.pair.sw.getStatus() == SwitchProcessor::Status::tapLate);

        juce::Thread::sleep (300);
        for (std::int64_t pos = 24000; pos < 48000; pos += 256)
            host.step (pos, false);
        juce::Thread::sleep (1100);
        CHECK (host.pair.sw.getStatus() == SwitchProcessor::Status::noSignal);
    }
}

TEST_CASE ("Placement: Any track on the master, after its Tap, plays the same reference, D samples later", "[placement][handover]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Pair pair (Set::stereo(), Set::stereo(), 48000.0, 512);
    pair.sw.setAnyTrack (true);
    pair.listenUnmatched();
    const auto d = pair.sw.anyTrackDelay();

    long mismatches = 0;
    for (std::int64_t pos = 0; pos < 48000; pos += 512)
    {
        auto tapIn = sourceBlock (2, pos, 512);
        processAt (pair.tap, pair.tapHead, tapIn, pos);
        auto out = noise (2, 512, (unsigned) pos);
        processAt (pair.sw, pair.switchHead, out, pos);
        if (pos >= 4800)
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 512; ++i)
                    mismatches += juce::exactlyEqual (out.getSample (ch, i), sourceAt (pos + i - d, ch)) ? 0 : 1;
    }
    CHECK (mismatches == 0);
    CHECK (pair.sw.getStatus() == SwitchProcessor::Status::linked);
}
