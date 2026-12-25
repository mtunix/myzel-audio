// Tap → Switch: pairing, reference fidelity, the handover by timeline position and in stream order,
// status, render safety (PLAN.md, The handover; Gates: Reference fidelity, Handover, Pairing,
// Render safety).

#include "dsp/link/LinkId.h"
#include "dsp/link/Segment.h"
#include "support/Rig.h"

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <random>
#include <set>
#include <unordered_set>

using namespace calcite;
using namespace calcite::testing;
using Set = juce::AudioChannelSet;

TEST_CASE ("Pairing: a Tap is listed under its name until it goes", "[pairing]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SwitchProcessor sw;
    CHECK (sw.getTaps().empty());

    auto tap = std::make_unique<TapProcessor>();
    tap->setTapName ("Album master");
    auto taps = sw.getTaps();
    REQUIRE (taps.size() == 1);
    CHECK (taps[0].name == "Album master");
    CHECK (link::formatLinkId (taps[0].linkId) == tap->getLinkId().toStdString());
    CHECK (taps[0].sameProcess);

    tap->setTapName ("Single edit");
    CHECK (sw.getTaps()[0].name == "Single edit");

    tap.reset();
    CHECK (sw.getTaps().empty());
}

TEST_CASE ("Pairing: Taps fill the empty slots in order, and a slot keeps its Tap until changed", "[pairing]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    auto first = std::make_unique<TapProcessor>();
    SwitchProcessor sw;
    sw.refreshLink();
    CHECK (sw.getReferenceId (0) == first->getLinkId());
    CHECK (sw.getReferenceId (1).isEmpty());
    CHECK (sw.getShownReferences() == 3);

    TapProcessor second, third;
    sw.refreshLink();
    CHECK (sw.getReferenceId (0) == first->getLinkId());
    CHECK (sw.getReferenceId (1) == second.getLinkId());
    CHECK (sw.getReferenceId (2) == third.getLinkId());
    CHECK (sw.getShownReferences() == 3);

    // A fourth Tap takes a fourth slot, which the editor shows beside the three.
    auto fourth = std::make_unique<TapProcessor>();
    sw.refreshLink();
    CHECK (sw.getReferenceId (3) == fourth->getLinkId());
    CHECK (sw.getShownReferences() == 4);
    sw.setReferenceId (3, {});
    CHECK (sw.getShownReferences() == 3);
    fourth.reset();

    // A Tap that goes keeps its slot: a session reloading builds its Taps after Switch.
    first.reset();
    sw.refreshLink();
    CHECK (sw.getReferenceId (0).isNotEmpty());
    CHECK (sw.getStatus (0) == SwitchProcessor::Status::noTap);

    // Choosing a Tap held by another slot moves it; the emptied slot stays empty: only a Tap seen for the
    // first time fills a slot by itself, the first empty one.
    sw.setReferenceId (0, third.getLinkId());
    CHECK (sw.getReferenceId (2).isEmpty());
    sw.refreshLink();
    CHECK (sw.getReferenceId (0) == third.getLinkId());
    CHECK (sw.getReferenceId (2).isEmpty());

    TapProcessor fourth2, fifth;
    sw.refreshLink();
    CHECK (sw.getReferenceId (2) == fourth2.getLinkId());
    CHECK (sw.getReferenceId (3) == fifth.getLinkId());

    // A Switch built later fills its slots in the segment's order.
    SwitchProcessor late;
    late.refreshLink();
    const auto live = link::listTaps();
    REQUIRE (live.size() == 4);
    for (int k = 0; k < (int) live.size(); ++k)
        CHECK (late.getReferenceId (k) == juce::String (link::formatLinkId (live[(size_t) k].linkId)));
    CHECK (late.getShownReferences() == 4);
}

TEST_CASE ("Pairing: a reopened session pairs again by link ID, whichever plugin loads first", "[pairing][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    juce::MemoryBlock tapState, switchState;
    juce::String id;

    {
        TapProcessor tap, other;
        SwitchProcessor sw;
        sw.setReferenceId (0, tap.getLinkId());
        sw.refreshLink();
        id = tap.getLinkId();
        tapState = stateOf (tap);
        switchState = stateOf (sw);
    }

    for (const auto switchFirst : { true, false })
    {
        INFO ((switchFirst ? "Switch" : "Tap") << " loads first");
        std::unique_ptr<TapProcessor> decoy, tap;
        std::unique_ptr<SwitchProcessor> sw;

        decoy = std::make_unique<TapProcessor>();
        if (switchFirst)
        {
            sw = std::make_unique<SwitchProcessor>();
            restore (*sw, switchState);
            CHECK (sw->getStatus() == SwitchProcessor::Status::noTap);
        }

        tap = std::make_unique<TapProcessor>();
        restore (*tap, tapState);
        REQUIRE (tap->getLinkId() == id);

        if (! switchFirst)
        {
            sw = std::make_unique<SwitchProcessor>();
            restore (*sw, switchState);
        }

        sw->refreshLink();
        CHECK (sw->getReferenceId (0) == id);
        CHECK (sw->getStatus() == SwitchProcessor::Status::noSignal);
    }
}

TEST_CASE ("Pairing: a session saved without a Tap takes the live one, whichever plugin loads first", "[pairing][state][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto empty = [] { SwitchProcessor sw; return stateOf (sw); }();

    for (const auto switchFirst : { true, false })
    {
        INFO ((switchFirst ? "Switch" : "Tap") << " first");
        std::unique_ptr<TapProcessor> tap;
        if (! switchFirst)
            tap = std::make_unique<TapProcessor>();
        SwitchProcessor sw;
        restore (sw, empty);
        if (switchFirst)
            tap = std::make_unique<TapProcessor>();
        sw.refreshLink();
        CHECK (sw.getReferenceId (0) == tap->getLinkId());
    }

    // Also a Switch that has run for a while, its Tap placed already (a preset loaded over it).
    TapProcessor tap;
    SwitchProcessor sw;
    REQUIRE (sw.getReferenceId (0) == tap.getLinkId());
    restore (sw, empty);
    CHECK (sw.getReferenceId (0) == tap.getLinkId());
    CHECK (sw.getReferenceId (1).isEmpty());
}

TEST_CASE ("Pairing: a slot emptied by hand stays empty after a reload, whichever plugin loads first", "[pairing][state][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    juce::MemoryBlock keptState, removedState, switchState;
    juce::String kept, removed;
    {
        TapProcessor a, b;
        SwitchProcessor sw;
        REQUIRE (sw.getReferenceId (1) == b.getLinkId());
        sw.setReferenceId (1, {});
        sw.refreshLink();
        kept = a.getLinkId();
        removed = b.getLinkId();
        keptState = stateOf (a);
        removedState = stateOf (b);
        switchState = stateOf (sw);
    }

    for (const auto switchFirst : { true, false })
    {
        INFO ((switchFirst ? "Switch" : "Tap") << " first");
        std::unique_ptr<SwitchProcessor> sw;
        const auto open = [&]
        {
            sw = std::make_unique<SwitchProcessor>();
            restore (*sw, switchState);
        };
        if (switchFirst)
            open();
        TapProcessor a, b;
        restore (a, keptState);
        restore (b, removedState);
        if (! switchFirst)
            open();

        sw->refreshLink();
        CHECK (sw->getReferenceId (0) == kept);
        CHECK (sw->getReferenceId (1).isEmpty());
        CHECK ((stateOf (*sw) == switchState));

        // A Tap it has not met still fills the slot, and the menu still brings the removed one back.
        TapProcessor fresh;
        sw->refreshLink();
        CHECK (sw->getReferenceId (1) == fresh.getLinkId());
        sw->setReferenceId (1, removed);
        sw->refreshLink();
        CHECK (sw->getReferenceId (1) == removed);
        CHECK (sw->getReferenceId (2).isEmpty());
    }
}

TEST_CASE ("Pairing: Switch saves 0.2.0's bytes until a Tap is taken out of its slot, and again once it is back", "[pairing][state][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    TapProcessor a, b;
    SwitchProcessor sw;
    const auto before = stateOf (sw);
    auto properties = treeOf (before);
    CHECK (properties.getNumProperties() == SwitchProcessor::numReferences + 2);   // the slots, Placement, the version

    sw.setReferenceId (1, {});
    sw.refreshLink();
    const auto removed = stateOf (sw);
    CHECK ((removed != before));
    SwitchProcessor c;
    restore (c, removed);
    CHECK ((stateOf (c) == removed));
    sw.setReferenceId (1, b.getLinkId());
    sw.refreshLink();
    CHECK ((stateOf (sw) == before));
}

TEST_CASE ("Pairing: a Tap listed before its session gave it its own link ID leaves no dead slot", "[pairing][state][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    juce::MemoryBlock tapState, switchState;
    juce::String id;
    {
        TapProcessor tap;
        SwitchProcessor sw;
        id = tap.getLinkId();
        tapState = stateOf (tap);
        switchState = stateOf (sw);
    }

    for (int reopened = 0; reopened < 3; ++reopened)
    {
        SwitchProcessor sw;
        restore (sw, switchState);
        TapProcessor tap;
        sw.refreshLink();   // Switch's timer, between the Tap's constructor and its restore
        restore (tap, tapState);
        tap.prepareToPlay (48000.0, 512);
        sw.refreshLink();
        CHECK (sw.getReferenceId (0) == id);
        for (int k = 1; k < SwitchProcessor::numReferences; ++k)
            CHECK (sw.getReferenceId (k).isEmpty());
        CHECK ((stateOf (sw) == switchState));
        switchState = stateOf (sw);
    }

    // The Tap of a session this Switch never saw follows its link ID into the one slot.
    SwitchProcessor sw;
    TapProcessor tap;
    sw.refreshLink();
    restore (tap, tapState);
    sw.refreshLink();
    CHECK (sw.getReferenceId (0) == id);
    CHECK (sw.getReferenceId (1).isEmpty());

    // One that has played is no newcomer: gone, it keeps its slot.
    auto played = std::make_unique<TapProcessor>();
    sw.refreshLink();
    const auto playedId = played->getLinkId();
    REQUIRE (sw.getReferenceId (1) == playedId);
    TestPlayHead head;
    played->setPlayHead (&head);
    played->prepareToPlay (48000.0, 512);
    auto block = sourceBlock (2, 0, 512);
    processAt (*played, head, block, 0);
    sw.refreshLink();
    played.reset();
    TapProcessor next;
    sw.refreshLink();
    CHECK (sw.getReferenceId (1) == playedId);
    CHECK (sw.getReferenceId (2) == next.getLinkId());
}

TEST_CASE ("Pairing: the Tap's lamp says Waiting until a Switch reads it", "[pairing]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Pair pair (Set::stereo(), Set::stereo(), 48000.0, 512);
    CHECK (pair.tap.getLinkState() == TapProcessor::LinkState::waiting);

    auto block = sourceBlock (2, 0, 512);
    processAt (pair.tap, pair.tapHead, block, 0);
    CHECK (pair.tap.getLinkState() == TapProcessor::LinkState::waiting);

    auto mix = noise (2, 512, 1u);
    processAt (pair.sw, pair.switchHead, mix, 0);
    CHECK (pair.tap.getLinkState() == TapProcessor::LinkState::linked);
}

TEST_CASE ("Pairing: sixteen Taps at most; another one stays silent and says so", "[pairing]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    std::vector<std::unique_ptr<TapProcessor>> taps;
    for (int i = 0; i < link::numSlots; ++i)
    {
        taps.push_back (std::make_unique<TapProcessor>());
        CHECK (taps.back()->getLinkState() == TapProcessor::LinkState::waiting);
    }

    TapProcessor extra;
    CHECK (extra.getLinkState() == TapProcessor::LinkState::unavailable);
    extra.prepareToPlay (48000.0, 256);
    auto block = noise (2, 256, 3u);
    juce::MidiBuffer midi;
    extra.processBlock (block, midi);
    CHECK (silent (block));

    SwitchProcessor sw;
    CHECK (sw.getTaps().size() == (size_t) link::numSlots);

    // A slot freed is taken by the next Tap.
    taps.pop_back();
    TapProcessor next;
    CHECK (next.getLinkState() == TapProcessor::LinkState::waiting);
}

TEST_CASE ("Reference fidelity: on Reference with Match off and Trim 0, Switch plays Tap's input bit for bit", "[fidelity]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    struct Case { Set tap, sw; };
    for (const auto& c : { Case { Set::mono(), Set::mono() }, Case { Set::stereo(), Set::stereo() }, Case { Set::mono(), Set::stereo() } })
        for (const auto rate : { 44100.0, 48000.0, 96000.0 })
            for (const auto blockSize : { 1, 64, 441, 4096 })
            {
                INFO (c.tap.getDescription() << " Tap, " << c.sw.getDescription() << " Switch, " << rate << " Hz, blocks of " << blockSize);
                Pair pair (c.tap, c.sw, rate, 4096);
                pair.listenUnmatched();

                const auto settle = (std::int64_t) (0.05 * rate);
                const auto length = (std::int64_t) (0.3 * rate);
                long mismatches = 0;

                for (std::int64_t pos = 0; pos < length; pos += blockSize)
                {
                    const auto n = (int) std::min<std::int64_t> (blockSize, length - pos);
                    auto tapIn = sourceBlock (c.tap.size(), pos, n);
                    const auto heard = tapIn;
                    processAt (pair.tap, pair.tapHead, tapIn, pos);

                    auto out = noise (c.sw.size(), n, (unsigned) pos);
                    processAt (pair.sw, pair.switchHead, out, pos);

                    if (pos >= settle)
                        for (int ch = 0; ch < c.sw.size(); ++ch)
                            for (int i = 0; i < n; ++i)
                                mismatches += juce::exactlyEqual (out.getSample (ch, i), heard.getSample (std::min (ch, c.tap.size() - 1), i)) ? 0 : 1;
                }

                CHECK (mismatches == 0);
            }
}

namespace
{
    /** One stretch of playback; a seek (or the start) before it, or a loop's return into it. */
    struct Segment
    {
        std::int64_t start, length;
        bool seek;
    };

    /**
        A host that renders the Tap's track up to `lead` samples ahead of the master, in its own
        block sizes, through seeks (where what it rendered ahead of the seek is thrown away) and loops
        (where it renders ahead into the loop's start). Every Switch output sample must be the
        source at its position, or silence where the Tap skipped that position.
    */
    long runHandover (unsigned seed, const std::vector<Segment>& segments, std::int64_t maxLead, double tapSkipChance, double switchSkipChance)
    {
        std::mt19937 rng (seed);
        std::uniform_int_distribution<int> blockSize (1, 4096);
        std::uniform_real_distribution<double> unit (0.0, 1.0);
        std::uniform_int_distribution<std::int64_t> leadOf (0, maxLead);

        Pair pair (Set::stereo(), Set::stereo(), 48000.0, 4096);
        pair.listenUnmatched();

        // Settle the crossfade far away from the timeline under test.
        for (std::int64_t pos = 50'000'000; pos < 50'000'000 + 9600; pos += 960)
        {
            auto tapIn = sourceBlock (2, pos, 960);
            processAt (pair.tap, pair.tapHead, tapIn, pos);
            auto out = noise (2, 960, 9u);
            processAt (pair.sw, pair.switchHead, out, pos);
        }

        std::vector<std::int64_t> segmentStart;
        std::int64_t total = 0;
        for (const auto& s : segments)
        {
            segmentStart.push_back (total);
            total += s.length;
        }

        const auto segmentOf = [&] (std::int64_t k)
        {
            return (int) (std::upper_bound (segmentStart.begin(), segmentStart.end(), k) - segmentStart.begin()) - 1;
        };
        const auto positionOf = [&] (std::int64_t k)
        {
            const auto s = segmentOf (k);
            return segments[(size_t) s].start + (k - segmentStart[(size_t) s]);
        };
        const auto segmentEnd = [&] (std::int64_t k)
        {
            const auto s = segmentOf (k);
            return segmentStart[(size_t) s] + segments[(size_t) s].length;
        };

        std::unordered_set<std::int64_t> skipped;
        std::int64_t tk = 0, sk = 0;
        long bad = 0;

        while (sk < total)
        {
            const auto segment = segmentOf (sk);
            if (segments[(size_t) segment].seek && sk == segmentStart[(size_t) segment])
                tk = sk; // the host throws away what it rendered ahead of the seek

            const auto n = (int) std::min<std::int64_t> (blockSize (rng), segmentEnd (sk) - sk);
            const auto aheadTo = std::min (total, sk + n + leadOf (rng));

            while (tk < aheadTo)
            {
                const auto ts = segmentOf (tk);
                const auto pastSeek = ts > segment && std::any_of (segments.begin() + segment + 1, segments.begin() + ts + 1, [] (const auto& s) { return s.seek; });
                const auto m = (int) std::min<std::int64_t> ({ (std::int64_t) blockSize (rng), aheadTo - tk, segmentEnd (tk) - tk });

                // Past a seek the master has not reached yet, the host renders on from where it was.
                const auto pos = pastSeek ? positionOf (segmentStart[(size_t) ts] - 1) + 1 + (tk - segmentStart[(size_t) ts]) : positionOf (tk);

                if (! pastSeek && unit (rng) < tapSkipChance)
                {
                    for (int i = 0; i < m; ++i)
                        skipped.insert (pos + i);
                }
                else
                {
                    auto tapIn = sourceBlock (2, pos, m);
                    processAt (pair.tap, pair.tapHead, tapIn, pos);
                }
                tk += m;
            }

            const auto pos = positionOf (sk);
            if (unit (rng) >= switchSkipChance)
            {
                auto out = noise (2, n, (unsigned) sk);
                processAt (pair.sw, pair.switchHead, out, pos);

                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < n; ++i)
                    {
                        const auto v = out.getSample (ch, i);
                        const auto ok = juce::exactlyEqual (v, sourceAt (pos + i, ch)) || (juce::exactlyEqual (v, 0.0f) && skipped.count (pos + i) > 0);
                        bad += ok ? 0 : 1;
                    }
            }
            sk += n;
        }
        return bad;
    }
}

TEST_CASE ("Handover: aligned with the playhead through render-ahead up to 1 s, seeks, loops and skipped blocks", "[handover]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto s = [] (double seconds) { return (std::int64_t) (seconds * 48000.0); };

    const std::vector<Segment> timeline {
        { 0, s (3.0), true },
        { s (5.0), s (2.0), true },        // seek forward
        { s (8.0), s (1.5), true },        // a loop: three passes
        { s (8.0), s (1.5), false },
        { s (8.0), s (1.5), false },
        { s (1.0), s (2.0), true },        // seek back over ground the ring has seen
        { -s (0.5), s (1.0), true },       // a pre-roll before zero
    };

    for (const unsigned seed : { 1u, 2u, 3u })
    {
        INFO ("seed " << seed);
        CHECK (runHandover (seed, timeline, s (1.0), 0.0, 0.0) == 0);
        CHECK (runHandover (seed + 10, timeline, s (1.0), 0.03, 0.03) == 0);
        CHECK (runHandover (seed + 20, timeline, 0, 0.03, 0.0) == 0);
    }
}

TEST_CASE ("Handover: a replaced Tap's samples are never played", "[handover][pairing]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    TestPlayHead tapHead, switchHead;
    SwitchProcessor sw;
    sw.setPlayHead (&switchHead);
    sw.prepareToPlay (48000.0, 512);
    setParam (sw.getState(), params::listen, 1.0f);
    setParam (sw.getState(), params::match, 0.0f);

    juce::MemoryBlock saved;
    {
        TapProcessor first;
        first.setPlayHead (&tapHead);
        first.prepareToPlay (48000.0, 512);
        sw.refreshLink();
        for (std::int64_t pos = 0; pos < 48000; pos += 512)
        {
            auto in = sourceBlock (2, pos, 512);
            processAt (first, tapHead, in, pos);
        }
        saved = stateOf (first);
    }

    // The same Tap reloaded (same link ID) sends only the first half of the second again.
    TapProcessor second;
    restore (second, saved);
    second.setPlayHead (&tapHead);
    second.prepareToPlay (48000.0, 512);
    sw.refreshLink();
    REQUIRE (sw.getReferenceId (0) == second.getLinkId());

    long stale = 0;
    for (std::int64_t pos = 0; pos < 48000; pos += 512)
    {
        if (pos < 24000)
        {
            auto in = sourceBlock (2, pos, 512);
            in.applyGain (-1.0f);
            processAt (second, tapHead, in, pos);
        }
        auto out = noise (2, 512, 4u);
        processAt (sw, switchHead, out, pos);

        if (pos >= 24000)
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 512; ++i)
                    stale += juce::exactlyEqual (out.getSample (ch, i), 0.0f) ? 0 : 1;
    }
    CHECK (stale == 0);
}

TEST_CASE ("Handover: stopped, stream order is a gapless copy after recovery, and a stale reader skips ahead", "[handover]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    std::mt19937 rng (7u);
    std::uniform_int_distribution<int> cycleLength (64, 2048);

    Pair pair (Set::stereo(), Set::stereo(), 48000.0, 4096);
    pair.listenUnmatched();

    std::vector<float> heard;
    std::int64_t written = 0;

    const auto splits = [&rng] (int length)
    {
        std::vector<int> parts;
        while (length > 0)
        {
            const auto part = std::min (length, std::uniform_int_distribution<int> (1, 1024) (rng));
            parts.push_back (part);
            length -= part;
        }
        return parts;
    };

    const auto cycle = [&] (bool runSwitch)
    {
        const auto c = cycleLength (rng);
        for (const auto m : splits (c))
        {
            auto in = sourceBlock (2, written, m);
            processAt (pair.tap, pair.tapHead, in, std::nullopt);
            written += m;
        }
        if (! runSwitch)
            return;
        for (const auto m : splits (c))
        {
            auto out = noise (2, m, 5u);
            processAt (pair.sw, pair.switchHead, out, std::nullopt);
            for (int i = 0; i < m; ++i)
                heard.push_back (out.getSample (0, i));
        }
    };

    /** From `from` on, heard[j] is the source at j + offset for one constant offset in [low, high]. */
    const auto offsetFrom = [&] (size_t from, long low, long high) -> std::optional<long>
    {
        for (auto o = high; o >= low; --o)
        {
            auto ok = from < heard.size();
            for (size_t j = from; ok && j < heard.size(); ++j)
                ok = (long) j + o >= 0 && juce::exactlyEqual (heard[j], sourceAt ((std::int64_t) j + o, 0));
            if (ok)
                return o;
        }
        return std::nullopt;
    };

    for (int i = 0; i < 200; ++i)
        cycle (true);
    const auto settled = offsetFrom (8192, -8192, 0);
    CHECK (settled.has_value());

    // The Switch stops reading for longer than the ring's half (bypassed, removed and re-added).
    const auto mark = heard.size();
    while (written < (std::int64_t) mark + link::ringFrames)
        cycle (false);
    const auto away = (long) (written - (std::int64_t) mark);
    for (int i = 0; i < 200; ++i)
        cycle (true);

    // It skipped to the newest fill: behind the Tap by about a block again, not by the time away.
    const auto skipped = offsetFrom (mark + 8192, away - 8192, away);
    CHECK (skipped.has_value());
}

TEST_CASE ("Status: No Tap, No signal, Linked, rate mismatch, rendering", "[status]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    TestPlayHead tapHead, switchHead;
    SwitchProcessor sw;
    sw.setPlayHead (&switchHead);
    sw.prepareToPlay (48000.0, 512);
    CHECK (sw.getStatus() == SwitchProcessor::Status::noTap);

    auto tap = std::make_unique<TapProcessor>();
    tap->setPlayHead (&tapHead);
    tap->prepareToPlay (48000.0, 512);
    sw.refreshLink();
    CHECK (sw.getStatus() == SwitchProcessor::Status::noSignal);

    auto in = sourceBlock (2, 0, 512);
    processAt (*tap, tapHead, in, 0);
    auto out = noise (2, 512, 1u);
    processAt (sw, switchHead, out, 0);
    CHECK (sw.getStatus() == SwitchProcessor::Status::linked);

    sw.setNonRealtime (true);
    setParam (sw.getState(), params::listen, 1.0f);
    processAt (*tap, tapHead, in, 512);
    processAt (sw, switchHead, out, 512);
    CHECK (sw.getStatus() == SwitchProcessor::Status::rendering);
    sw.setNonRealtime (false);
    processAt (*tap, tapHead, in, 1024);
    processAt (sw, switchHead, out, 1024);
    CHECK (sw.getStatus() == SwitchProcessor::Status::linked);

    tap->prepareToPlay (44100.0, 512);
    processAt (*tap, tapHead, in, 1536);
    processAt (sw, switchHead, out, 1536);
    CHECK (sw.getStatus() == SwitchProcessor::Status::rateMismatch);

    tap.reset();
    sw.refreshLink();
    CHECK (sw.getStatus() == SwitchProcessor::Status::noTap);
}

TEST_CASE ("Render safety: rendering, Switch passes the mix bit for bit whatever Listen says", "[render]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Pair pair (Set::stereo(), Set::stereo(), 48000.0, 4096);
    pair.listenUnmatched();

    // Already on the reference when the render starts.
    for (std::int64_t pos = 0; pos < 9600; pos += 480)
    {
        auto in = sourceBlock (2, pos, 480);
        processAt (pair.tap, pair.tapHead, in, pos);
        auto out = noise (2, 480, 2u);
        processAt (pair.sw, pair.switchHead, out, pos);
    }

    pair.tap.setNonRealtime (true);
    pair.sw.setNonRealtime (true);
    for (std::int64_t pos = 9600; pos < 96000; pos += 1024)
    {
        auto tapIn = sourceBlock (2, pos, 1024);
        processAt (pair.tap, pair.tapHead, tapIn, pos);
        CHECK (silent (tapIn));

        const auto mix = noise (2, 1024, (unsigned) pos);
        auto out = mix;
        processAt (pair.sw, pair.switchHead, out, pos);
        CHECK (identical (out, mix));
    }
}

TEST_CASE ("Pairing: two Switches read one Tap, each the whole reference", "[pairing]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    Pair pair (Set::stereo(), Set::stereo(), 48000.0, 512);
    pair.listenUnmatched();

    TestPlayHead head;
    SwitchProcessor second;
    second.setPlayHead (&head);
    second.prepareToPlay (48000.0, 512);
    second.refreshLink();
    setParam (second.getState(), params::listen, 1.0f);
    setParam (second.getState(), params::match, 0.0f);

    long mismatches = 0;
    for (std::int64_t pos = 0; pos < 48000; pos += 512)
    {
        auto in = sourceBlock (2, pos, 512);
        const auto heard = in;
        processAt (pair.tap, pair.tapHead, in, pos);

        auto a = noise (2, 512, 1u), b = noise (2, 512, 2u);
        processAt (pair.sw, pair.switchHead, a, pos);
        processAt (second, head, b, pos);
        if (pos >= 4800)
            mismatches += (identical (a, heard) ? 0 : 1) + (identical (b, heard) ? 0 : 1);
    }
    CHECK (mismatches == 0);
}

TEST_CASE ("Identity: on Mix the output is the input bit for bit while a Tap plays, Match on or off", "[identity][switch]")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    for (const auto match : { 0.0f, 1.0f })
    {
        Pair pair (Set::stereo(), Set::stereo(), 48000.0, 4096);
        setParam (pair.sw.getState(), params::match, match);
        const auto sizes = randomBlockSizes (21u);
        std::int64_t pos = 0;
        long changed = 0;

        for (size_t k = 0; k < 200; ++k)
        {
            const auto n = sizes[k % sizes.size()];
            auto ref = sourceBlock (2, pos, n);
            processAt (pair.tap, pair.tapHead, ref, k % 7 == 0 ? std::nullopt : std::optional<std::int64_t> (pos));

            const auto mix = noise (2, n, (unsigned) k);
            auto out = mix;
            processAt (pair.sw, pair.switchHead, out, k % 7 == 0 ? std::nullopt : std::optional<std::int64_t> (pos));
            changed += identical (out, mix) ? 0 : 1;
            pos += n;
        }

        INFO ("Match " << match);
        CHECK (changed == 0);
        CHECK (pair.sw.getStatus() == SwitchProcessor::Status::linked);
    }
}

namespace
{
    /** A process ID no process has (beyond every OS's default maximum). */
    constexpr std::uint64_t deadProcess = 0x3ffffff0;
}

TEST_CASE ("Pairing: slots a crashed host left, active or half-claimed, are taken again", "[pairing][slots]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    std::vector<std::unique_ptr<TapProcessor>> taps;
    for (int i = 0; i < link::numSlots - 2; ++i)
        taps.push_back (std::make_unique<TapProcessor>());

    auto* seg = link::segment();
    REQUIRE (seg != nullptr);
    std::vector<link::Slot*> left;
    for (auto& s : seg->slots)
        if (link::stateOf (s.claim.load()) == link::SlotState::free)
            left.push_back (&s);
    REQUIRE (left.size() == 2);

    left[0]->linkId.store (0x1234);
    left[0]->claim.store (link::packClaim (link::SlotState::active, deadProcess));
    left[1]->claim.store (link::packClaim (link::SlotState::claiming, deadProcess));

    SwitchProcessor sw;
    CHECK (sw.getTaps().size() == (size_t) link::numSlots - 2);

    TapProcessor a, b;
    CHECK (a.getLinkState() == TapProcessor::LinkState::waiting);
    CHECK (b.getLinkState() == TapProcessor::LinkState::waiting);
    CHECK (sw.getTaps().size() == (size_t) link::numSlots);
}

#if defined(__linux__)
TEST_CASE ("Pairing: a slot whose process ID now belongs to another process is not listed", "[pairing][slots]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    TapProcessor tap;
    auto* seg = link::segment();
    REQUIRE (seg != nullptr);

    link::Slot* fake = nullptr;
    for (auto& s : seg->slots)
        if (link::stateOf (s.claim.load()) == link::SlotState::free)
        {
            fake = &s;
            break;
        }
    REQUIRE (fake != nullptr);

    // Process 1 runs, but it started at another time than the one the slot recorded.
    REQUIRE (link::processIsAlive (1));
    fake->linkId.store (0x5678);
    fake->ownerStart.store (link::processStartTime (1) + 1);
    fake->claim.store (link::packClaim (link::SlotState::active, 1));

    SwitchProcessor sw;
    const auto taps = sw.getTaps();
    REQUIRE (taps.size() == 1);
    CHECK (link::formatLinkId (taps[0].linkId) == tap.getLinkId().toStdString());
}
#endif

TEST_CASE ("Pairing: a name a crashed writer left half-written heals at the next rename", "[pairing][slots]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    TapProcessor tap;
    auto* seg = link::segment();
    REQUIRE (seg != nullptr);

    for (auto& s : seg->slots)
        if (link::stateOf (s.claim.load()) == link::SlotState::active)
            s.nameSeq.store (s.nameSeq.load() | 1u);

    SwitchProcessor sw;
    REQUIRE (sw.getTaps().size() == 1);
    CHECK (sw.getTaps()[0].name.empty());

    tap.setTapName ("Healed");
    CHECK (sw.getTaps()[0].name == "Healed");
}

TEST_CASE ("Handover: a frame tag tells 2^25 of Tap's blocks apart and keeps 40 bits of position", "[handover]")
{
    using namespace link;
    constexpr auto mask40 = (std::int64_t { 1 } << 40) - 1;
    const auto position = std::int64_t { 123456789 };
    const auto tag = makeTag (7, Clock::timeline, position, 5);

    // The 7-bit generation came round every 128 blocks: a stalled read took a torn frame (#61).
    CHECK (makeTag (7, Clock::timeline, position, 5 + 128) != tag);
    CHECK (makeTag (7, Clock::timeline, position, 5 + (1u << 25)) == tag);
    CHECK ((tag & ~tagGenerationMask) == makeTag (7, Clock::timeline, position));
    CHECK ((makeTag (7, Clock::stream, position, ~0u) & ~tagGenerationMask) == makeTag (7, Clock::stream, position));

    CHECK (makeTag (7, Clock::timeline, position + ringFrames) != makeTag (7, Clock::timeline, position));
    for (const auto p : { position, -position, std::int64_t { 0 }, mask40, mask40 + 1 + position })
        CHECK (tagPosition (makeTag (7, Clock::timeline, p, 5), ringIndex (p)) == (p & mask40));
}
