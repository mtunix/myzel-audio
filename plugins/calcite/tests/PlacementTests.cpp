// Placement: Master bus (no latency) or Any track, where Switch may run before its Tap (PLAN.md, Placement).

#include "support/Rig.h"

#include "common/testing/Signals.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <numbers>
#include <optional>
#include <vector>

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

namespace
{
    /** Blocks as a host with a loop sends them: cut at the loop's end, the rest of the cycle from its start. */
    struct Part
    {
        std::optional<std::int64_t> position;   // none while stopped
        int length;
    };

    struct Loop
    {
        std::int64_t start, end;
    };

    std::vector<Part> partsOf (std::int64_t& position, int cycle, const Loop& loop)
    {
        std::vector<Part> parts;
        while (cycle > 0)
        {
            const auto n = (int) std::min<std::int64_t> (cycle, loop.end - position);
            parts.push_back ({ position, n });
            position += n;
            cycle -= n;
            if (position == loop.end)
                position = loop.start;
        }
        return parts;
    }

    /** Runs cycles of parts through a pair on Any track, Switch before or after its Tap within the cycle, and
        keeps the reference expected at Switch's output: what the Tap heard `delay` samples earlier. */
    struct DelayedPair
    {
        DelayedPair (int cycleLength, bool switchRunsFirst)
            : pair (Set::stereo(), Set::stereo(), 48000.0, cycleLength), switchFirst (switchRunsFirst)
        {
            pair.sw.setAnyTrack (true);
            pair.listenUnmatched();
        }

        void cycle (const std::vector<Part>& parts)
        {
            const auto runTap = [&]
            {
                for (const auto& part : parts)
                {
                    auto in = part.position ? source (*part.position, part.length) : juce::AudioBuffer<float> (2, part.length);
                    if (! part.position)
                        in.clear();
                    processAt (pair.tap, pair.tapHead, in, part.position);
                }
            };
            if (! switchFirst)
                runTap();
            for (const auto& part : parts)
            {
                for (int i = 0; i < part.length; ++i)
                    positions.push_back (part.position ? std::optional<std::int64_t> (*part.position + i) : std::nullopt);
                auto block = noise (2, part.length, (unsigned) positions.size());
                processAt (pair.sw, pair.switchHead, block, part.position);
                for (int i = 0; i < part.length; ++i)
                    out.push_back (block.getSample (0, i));
            }
            if (switchFirst)
                runTap();
        }

        /** Samples from `from` on that are not what the Tap heard one delay earlier (silence while stopped). */
        long mismatches (size_t from) const
        {
            const auto d = (size_t) pair.sw.anyTrackDelay();
            long wrong = 0;
            for (auto i = std::max (from, d); i < out.size(); ++i)
                wrong += juce::exactlyEqual (out[i], positions[i - d] ? source (*positions[i - d], 1).getSample (0, 0) : 0.0f) ? 0 : 1;
            return wrong;
        }

        std::function<juce::AudioBuffer<float> (std::int64_t, int)> source = [] (std::int64_t p, int n) { return sourceBlock (2, p, n); };
        Pair pair;
        bool switchFirst;
        std::vector<std::optional<std::int64_t>> positions;
        std::vector<float> out;
    };
}

TEST_CASE ("Placement: on Any track the reference stays in step with the mix through loops, seeks and a stop", "[placement][handover][loop]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    constexpr size_t settled = 4800;   // past the crossfade from the mix

    for (const auto switchFirst : { true, false })
        for (const auto cycle : { 64, 256, 480, 777, 960 })
        {
            INFO ((switchFirst ? "Switch" : "Tap") << " first, " << cycle << " samples a cycle");

            // Playback starts at the loop's start; 48 000 samples are a whole number of 480s, not of the others.
            for (const auto length : { 48000, 1500, 700 })
            {
                INFO ("a loop of " << length << " samples");
                DelayedPair host (cycle, switchFirst);
                const Loop loop { 96000, 96000 + length };
                for (std::int64_t pos = loop.start; host.out.size() < 150000;)
                    host.cycle (partsOf (pos, cycle, loop));
                CHECK (host.mismatches (settled) == 0);
            }

            // Seeks forward and back, mid-song: the last 20 ms before the jump, as the mix's delay line plays them.
            DelayedPair host (cycle, switchFirst);
            for (const auto start : { 1'000'000, 5'000'000, 1'002'000, 400 })
            {
                std::int64_t pos = start;
                for (int k = 0; k < 20000 / cycle; ++k)
                    host.cycle (partsOf (pos, cycle, { 0, 1'000'000'000 }));
            }
            // A stop: what was still in the delay plays out, then what the Tap's track sends (nothing here).
            for (int k = 0; k < 9600 / cycle; ++k)
                host.cycle ({ { std::nullopt, cycle } });
            CHECK (host.mismatches (settled) == 0);
            CHECK (host.pair.sw.getStatus() == SwitchProcessor::Status::linked);
        }
}

namespace
{
    /** Samples of a loop slightly longer than the ring that Switch plays wrong, its Tap `lead` samples ahead and sending
        `burst` blocks at a time. */
    long lostAtWraps (bool anyTrack, std::int64_t length, int lead, int burst)
    {
        constexpr int block = 512;
        Pair pair (Set::stereo(), Set::stereo(), 48000.0, block);
        pair.sw.setAnyTrack (anyTrack);
        pair.listenUnmatched();
        const Loop loop { 96000, 96000 + length };
        const auto positionAt = [&] (std::int64_t k) { return loop.start + k % length; };
        const auto delay = anyTrack ? pair.sw.anyTrackDelay() : 0;

        long wrong = 0;
        auto tapPosition = loop.start, switchPosition = loop.start;
        std::int64_t sent = 0, played = 0;
        for (int k = 0; played < 2 * length + 48000; ++k)
        {
            if (k % burst == 0)
                while (sent < played + lead + burst * block)
                {
                    for (const auto& part : partsOf (tapPosition, block, loop))
                    {
                        auto in = sourceBlock (2, *part.position, part.length);
                        processAt (pair.tap, pair.tapHead, in, part.position);
                    }
                    sent += block;
                }
            for (const auto& part : partsOf (switchPosition, block, loop))
            {
                auto out = noise (2, part.length, (unsigned) k);
                processAt (pair.sw, pair.switchHead, out, part.position);
                for (int i = 0; i < part.length; ++i, ++played)
                    if (played >= 48000)
                        wrong += juce::exactlyEqual (out.getSample (0, i), sourceBlock (2, positionAt (played - delay), 1).getSample (0, 0)) ? 0 : 1;
            }
        }
        return wrong;
    }
}

TEST_CASE ("Handover: a loop slightly longer than the ring loses nothing at its wrap", "[placement][handover][loop]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    for (const auto anyTrack : { false, true })
        for (const auto lead : { 0, 2048, 10240, 29760 })
        {
            INFO ((anyTrack ? "Any track" : "Master bus") << ", Tap " << lead << " samples ahead");
            CHECK (lostAtWraps (anyTrack, link::ringFrames + 1024, lead, 1) == 0);
            CHECK (lostAtWraps (anyTrack, link::ringFrames + 5000, lead, 1) == 0);
            CHECK (lostAtWraps (anyTrack, link::ringFrames + 5000, lead, 4) == 0);
        }
    CHECK (lostAtWraps (false, link::ringFrames, 10240, 1) == 0);
    CHECK (lostAtWraps (true, 2 * link::ringFrames + 1024, 10240, 1) == 0);
}

TEST_CASE ("Clicks: on Any track a seamlessly looping sine stays under -60 dB, whether blocks divide the loop or not", "[placement][clicks][gates][loop]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    for (const auto switchFirst : { true, false })
        for (const auto cycle : { 256, 480, 512, 777 })
        {
            // 100 Hz is 480 samples a period: 100 of them fill the loop.
            DelayedPair host (cycle, switchFirst);
            host.source = [] (std::int64_t position, int samples)
            {
                juce::AudioBuffer<float> b (2, samples);
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < samples; ++i)
                        b.setSample (ch, i, 0.4f * (float) std::sin (2.0 * std::numbers::pi * 100.0 * (double) ((position + i) % 480) / 48000.0));
                return b;
            };
            const Loop loop { 96000, 144000 };
            for (std::int64_t pos = loop.start; host.out.size() < 160000;)
                host.cycle (partsOf (pos, cycle, loop));

            const auto crest = myzel::testing::gates::clickCrestDb (host.out, 24000, 150000);
            INFO ((switchFirst ? "Switch" : "Tap") << " first, " << cycle << " samples a cycle: " << crest << " dB");
            CHECK (crest < -60.0);
        }
}

namespace
{
    /** REAPER starts a track earlier by the latency its plugins report, rounded up to whole blocks. Runs both
        tracks that way, Switch's first in every cycle, and counts Switch's samples that are not the reference. */
    long mismatchesAhead (Pair& pair, int block)
    {
        const auto ahead = [block] (const juce::AudioProcessor& p) { return (p.getLatencySamples() + block - 1) / block * block; };
        const auto d = pair.sw.anyTrackDelay();
        long wrong = 0;
        for (std::int64_t at = 0; at < 48000; at += block)
        {
            const auto pos = at + ahead (pair.sw);
            auto out = noise (2, block, (unsigned) at);
            processAt (pair.sw, pair.switchHead, out, pos);
            const auto tapPos = at + ahead (pair.tap);
            auto in = sourceBlock (2, tapPos, block);
            processAt (pair.tap, pair.tapHead, in, tapPos);
            if (at >= 9600)
                for (int i = 0; i < block; ++i)
                    wrong += juce::exactlyEqual (out.getSample (0, i), sourceAt (pos + i - d, 0)) ? 0 : 1;
        }
        return wrong;
    }
}

TEST_CASE ("Placement: a host that runs a track ahead by its latency plays the whole reference on Any track", "[placement][handover][latency]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    for (const int block : { 64, 256, 480, 512, 1024, 2048 })
    {
        CAPTURE (block);
        Pair pair (Set::stereo(), Set::stereo(), 48000.0, block);
        pair.sw.setAnyTrack (true);
        pair.listenUnmatched();
        CHECK (mismatchesAhead (pair, block) > 0);   // the delay alone cancels itself

        pair.sw.refreshLink();
        pair.tap.refreshLatency();
        CHECK (pair.tap.getLatencySamples() == pair.sw.getLatencySamples());
        CHECK (mismatchesAhead (pair, block) == 0);
    }
}

TEST_CASE ("Placement: Tap reports a latency only while a Switch on Any track holds it in a slot", "[placement][latency]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Pair pair (Set::stereo(), Set::stereo(), 48000.0, 512);
    auto& tap = pair.tap;
    const auto tick = [&] (int times)
    {
        for (int i = 0; i < times; ++i)
        {
            juce::Thread::sleep (2);   // a request is told from the last one by its time in ms
            pair.sw.refreshLink();
            tap.refreshLatency();
        }
    };

    tick (3);
    CHECK (tap.getLatencySamples() == 0);

    pair.sw.setAnyTrack (true);
    tick (1);
    CHECK (tap.getLatencySamples() == 960);

    SECTION ("A stalled Switch does not make it drop the latency at once")
    {
        for (int i = 0; i < 4; ++i)
            tap.refreshLatency();
        CHECK (tap.getLatencySamples() == 960);
        tick (1);
        CHECK (tap.getLatencySamples() == 960);
    }

    SECTION ("Back on Master bus it lapses")
    {
        pair.sw.setAnyTrack (false);
        tick (10);
        CHECK (tap.getLatencySamples() == 0);
    }

    SECTION ("Out of its slot it lapses")
    {
        pair.sw.setReferenceId (0, {});
        tick (10);
        CHECK (tap.getLatencySamples() == 0);
    }

    SECTION ("Of two Switches the longer delay counts, whoever asks last")
    {
        SwitchProcessor other;
        other.prepareToPlay (48000.0, 2048);
        other.setAnyTrack (true);
        for (int i = 0; i < 3; ++i)
        {
            juce::Thread::sleep (2);
            other.refreshLink();
            tick (1);
            CHECK (tap.getLatencySamples() == 2048);
        }
    }
}
