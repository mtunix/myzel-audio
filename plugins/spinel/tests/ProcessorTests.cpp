// The processor as a host drives it: roles, latency, Learn, playing what was learned, sessions (PLAN.md).

#include "common/testing/Allocations.h"
#include "support/Rig.h"

using namespace spinel;
using namespace spinel::testing;
using learn::Status;

namespace
{
    std::vector<float> delayed (const std::vector<float>& audio, int latency, std::size_t count)
    {
        std::vector<float> out (count, 0.0f);
        for (std::size_t i = static_cast<std::size_t> (latency); i < count; ++i)
            out[i] = audio[i - static_cast<std::size_t> (latency)];
        return out;
    }

    struct Pair
    {
        explicit Pair (const Song& song)
        {
            prepare (lead, song.rate);
            prepare (dbl, song.rate);
        }
        juce::ScopedJuceInitialiser_GUI juce;
        SpinelProcessor lead, dbl;
    };
}

TEST_CASE ("Roles: the first instance leads, the next one follows it", "[roles]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SpinelProcessor first, second;
    CHECK (first.getRole() == Role::lead);
    CHECK (second.getRole() == Role::dbl);
    CHECK (waitUntil ([&] { return second.getEngine().followedLead() == first.getLinkId(); }));
    CHECK (waitUntil ([&] { return link::listDoubles (first.getLinkId()).size() == 1; }));

    first.setUserName ("Main vocal");
    REQUIRE (link::listLeads().size() == 1);
    CHECK (link::listLeads()[0].name == "Main vocal");

    // With two leads none is picked by itself; the one chosen is.
    second.setRole (Role::lead);
    SpinelProcessor third;
    CHECK (third.getRole() == Role::dbl);
    juce::Thread::sleep (200);
    CHECK (third.getEngine().followedLead() == 0);
    CHECK (third.getEngine().status() == Status::noLead);
    third.setChosenLead (second.getLinkId());
    CHECK (waitUntil ([&] { return third.getEngine().followedLead() == second.getLinkId(); }));
}

TEST_CASE ("Roles: a duplicated lead takes an identity of its own", "[roles]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SpinelProcessor first, second;
    restore (second, stateOf (first));
    CHECK (second.getRole() == Role::lead);
    CHECK (second.getLinkId() != first.getLinkId());
}

TEST_CASE ("Lead: bit-identical, without latency", "[identity]")
{
    const Song song (3.0);
    const Pair rig (song);
    Transport transport;
    auto& lead = const_cast<SpinelProcessor&> (rig.lead);
    CHECK (lead.getLatencySamples() == 0);
    CHECK (playSong (lead, transport, song.leadAudio, 0, song.samples(), { 512, 64, 333 }) == song.leadAudio);
}

TEST_CASE ("Double: nothing learned is a plain delay at every range, playing or stopped", "[identity]")
{
    const Song song (3.0);
    Pair rig (song);
    for (int range = 0; range < 3; ++range)
    {
        setParam (rig.dbl, params::range, static_cast<float> (range));
        prepare (rig.dbl, song.rate);
        const auto latency = params::latencySamples (range, song.rate);
        CHECK (rig.dbl.getLatencySamples() == latency);
        for (const auto playing : { true, false })
        {
            Transport transport;
            rig.dbl.prepareToPlay (song.rate, 512);
            CHECK (playSong (rig.dbl, transport, song.dblAudio, 0, song.samples(), { 512, 1, 77, 4000 }, playing) == delayed (song.dblAudio, latency, song.dblAudio.size()));
        }
    }
}

TEST_CASE ("Double: a reset forgets the audio still in the delay", "[identity]")
{
    const Song song (3.0);
    Pair rig (song);
    Transport transport;
    playSong (rig.dbl, transport, song.dblAudio, 0, song.samples(), { 512 }, true);
    rig.dbl.reset();
    CHECK (playSong (rig.dbl, transport, song.dblAudio, 0, song.samples(), { 512 }, true) == delayed (song.dblAudio, rig.dbl.getLatencySamples(), song.dblAudio.size()));
}

TEST_CASE ("Learn: the double's syllables land on the lead's", "[learn]")
{
    for (const auto rate : { 44100.0, 48000.0, 96000.0 })
    {
        CAPTURE (rate);
        const Song song (12.0, rate);
        Pair rig (song);
        learnSong (rig.lead, rig.dbl, song);
        REQUIRE (rig.dbl.getEngine().status() == Status::learned);
        REQUIRE (rig.dbl.getEngine().learned()->regions.size() == 1);

        const auto latency = rig.dbl.getLatencySamples();
        const auto heard = [&] (float tightness)
        {
            setParam (rig.dbl, params::tightness, tightness);
            REQUIRE (rig.dbl.getEngine().waitForPlan (20000));
            Transport transport;
            rig.dbl.setNonRealtime (true);
            return lateness (playSong (rig.dbl, transport, song.dblAudio, 0, song.samples() + latency), latency, song);
        };
        const auto before = heard (0.0f), full = heard (100.0f), some = heard (80.0f);
        CAPTURE (shareWithin (before, 0.020), shareWithin (full, 0.020), shareWithin (some, 0.030));
        CHECK (shareWithin (before, 0.020) < 0.6);
        CHECK (shareWithin (full, 0.020) >= 0.9);
        CHECK (shareWithin (some, 0.030) >= 0.9);
    }
}

TEST_CASE ("Learned: Tightness 0 and Bypass are the plain delay again", "[identity]")
{
    const Song song (8.0);
    Pair rig (song);
    learnSong (rig.lead, rig.dbl, song);
    REQUIRE (rig.dbl.getEngine().status() == Status::learned);
    const auto expected = delayed (song.dblAudio, rig.dbl.getLatencySamples(), song.dblAudio.size());
    Transport transport;

    setParam (rig.dbl, params::bypass, 1.0f);
    prepare (rig.dbl, song.rate);
    CHECK (playSong (rig.dbl, transport, song.dblAudio, 0, song.samples()) == expected);
    setParam (rig.dbl, params::bypass, 0.0f);

    setParam (rig.dbl, params::tightness, 0.0f);
    prepare (rig.dbl, song.rate);
    REQUIRE (rig.dbl.getEngine().waitForPlan (20000));
    CHECK (playSong (rig.dbl, transport, song.dblAudio, 0, song.samples()) == expected);
}

TEST_CASE ("Learned: the lead's Bypass is the plain delay for its doubles, and gives way with the lead", "[identity][link]")
{
    const Song song (8.0);
    Pair rig (song);
    learnSong (rig.lead, rig.dbl, song);
    const auto expected = delayed (song.dblAudio, rig.dbl.getLatencySamples(), song.dblAudio.size());
    Transport transport;
    const auto play = [&] { prepare (rig.dbl, song.rate); rig.dbl.getEngine().waitForPlan (20000); return playSong (rig.dbl, transport, song.dblAudio, 0, song.samples()); };

    setParam (rig.lead, params::bypass, 1.0f);
    CHECK (playSong (rig.lead, transport, song.leadAudio, 0, 4096) == std::vector<float> (song.leadAudio.begin(), song.leadAudio.begin() + 4096));
    REQUIRE (waitUntil ([&] { return rig.dbl.getEngine().isBypassedByLead(); }));
    CHECK (play() == expected);
    CHECK (juce::exactlyEqual (plainValue (rig.dbl, params::bypass), 0.0f));
    CHECK (waitUntil ([&] { const auto all = link::listDoubles (rig.lead.getLinkId()); return all.size() == 1 && (all[0].flags & link::playsAsRecorded) != 0; }));

    setParam (rig.lead, params::bypass, 0.0f);
    playSong (rig.lead, transport, song.leadAudio, 0, 512);
    REQUIRE (waitUntil ([&] { return ! rig.dbl.getEngine().isBypassedByLead(); }));
    CHECK (play() != expected);

    setParam (rig.lead, params::bypass, 1.0f);
    playSong (rig.lead, transport, song.leadAudio, 0, 512);
    REQUIRE (waitUntil ([&] { return rig.dbl.getEngine().isBypassedByLead(); }));
    rig.lead.setRole (Role::dbl);
    CHECK (waitUntil ([&] { return ! rig.dbl.getEngine().isBypassedByLead(); }));
}

TEST_CASE ("Learned: a render does not depend on block sizes or on where it starts", "[determinism]")
{
    const Song song (8.0);
    Pair rig (song);
    learnSong (rig.lead, rig.dbl, song);
    rig.dbl.setNonRealtime (true);
    const auto render = [&] (std::int64_t from, const std::vector<int>& blocks)
    {
        Transport transport;
        prepare (rig.dbl, song.rate);
        return playSong (rig.dbl, transport, song.dblAudio, from, song.samples() - static_cast<int> (from), blocks);
    };
    const auto whole = render (0, { 512 });
    CHECK (whole != delayed (song.dblAudio, rig.dbl.getLatencySamples(), whole.size()));
    CHECK (render (0, { 64, 1024, 37 }) == whole);

    // From 3 s in: once the latency, the largest shift and the comparison's start have passed, the same samples.
    const auto from = static_cast<std::int64_t> (3.0 * song.rate);
    const auto late = render (from, { 256 });
    const auto settled = static_cast<std::ptrdiff_t> (0.6 * song.rate);
    CHECK (std::equal (late.begin() + settled, late.end(), whole.begin() + from + settled));
}

TEST_CASE ("Learned: jumps, loops and starts mid-phrase never drop out or click", "[transport]")
{
    const Song song (8.0);
    Pair rig (song);
    learnSong (rig.lead, rig.dbl, song);
    Transport transport;
    prepare (rig.dbl, song.rate);
    REQUIRE (rig.dbl.getEngine().waitForPlan (20000));

    // The input is a steady tone, so only the plugin could make a step; it is unlike what was learned, so
    // tell the comparison nothing: the loop is shorter than it takes to notice.
    std::vector<float> tone (song.leadAudio.size());
    for (std::size_t i = 0; i < tone.size(); ++i)
        tone[i] = 0.5f * static_cast<float> (std::sin (2.0 * 3.141592653589793 * 100.0 * static_cast<double> (i) / song.rate));
    const auto loop = static_cast<int> (0.5 * song.rate);      // 50 whole periods
    std::vector<float> out;
    for (int pass = 0; pass < 12; ++pass)
    {
        const auto part = playSong (rig.dbl, transport, tone, static_cast<std::int64_t> (2.0 * song.rate) + (pass % 3) * loop, loop);
        out.insert (out.end(), part.begin(), part.end());
    }
    const auto begin = static_cast<std::size_t> (rig.dbl.getLatencySamples()) + 100;
    auto largest = 0.0f, quietest = 1.0f;
    for (std::size_t i = begin; i + 480 < out.size(); ++i)
        largest = std::max (largest, std::abs (out[i] - out[i - 1]));
    for (std::size_t i = begin; i + 480 < out.size(); i += 480)
        quietest = std::min (quietest, *std::max_element (out.begin() + static_cast<std::ptrdiff_t> (i), out.begin() + static_cast<std::ptrdiff_t> (i) + 480));
    CHECK (largest < 0.03f);        // the tone's own steps are 0.0065
    CHECK (quietest >= 0.0f);
}

TEST_CASE ("Learned: a double that is another recording plays unshifted and says so", "[changed]")
{
    const Song song (10.0);
    const Song other (10.0, 48000.0, 41);
    Pair rig (song);
    learnSong (rig.lead, rig.dbl, song);
    rig.dbl.setNonRealtime (true);
    prepare (rig.dbl, song.rate);
    Transport transport;
    const auto latency = rig.dbl.getLatencySamples();

    // The learned take, quieter and louder: still the same take.
    for (const auto gain : { 0.25f, 2.0f })
    {
        auto scaled = song.dblAudio;
        for (auto& v : scaled)
            v *= gain;
        playSong (rig.dbl, transport, scaled, 0, song.samples());
        CHECK (rig.dbl.getEngine().status() == Status::learned);
    }

    // The first half as learned, then another take.
    auto mixed = song.dblAudio;
    const auto half = mixed.size() / 2;
    std::copy (other.dblAudio.begin() + static_cast<std::ptrdiff_t> (half), other.dblAudio.end(), mixed.begin() + static_cast<std::ptrdiff_t> (half));
    prepare (rig.dbl, song.rate);
    const auto out = playSong (rig.dbl, transport, mixed, 0, song.samples());
    const auto plain = delayed (mixed, latency, mixed.size());
    CHECK (rig.dbl.getEngine().status() == Status::changed);
    std::size_t same = 0, looked = 0;
    for (auto i = half + static_cast<std::size_t> (latency) + 48000; i < out.size(); ++i, ++looked)
        same += juce::exactlyEqual (out[i], plain[i]) ? 1u : 0u;
    CAPTURE (same, looked);
    CHECK (static_cast<double> (same) > 0.9 * static_cast<double> (looked));
}

TEST_CASE ("Learn: silence and short takes are refused, and keep what was known", "[learn]")
{
    Song song (6.0);
    Pair rig (song);
    learnSong (rig.lead, rig.dbl, song);
    const auto known = rig.dbl.getEngine().learned();

    auto quiet = song;
    std::fill (quiet.leadAudio.begin(), quiet.leadAudio.end(), 0.0f);
    learnSong (rig.lead, rig.dbl, quiet);
    CHECK (rig.dbl.getEngine().status() == Status::leadSilent);

    quiet = song;
    std::fill (quiet.dblAudio.begin(), quiet.dblAudio.end(), 0.0f);
    learnSong (rig.lead, rig.dbl, quiet);
    CHECK (rig.dbl.getEngine().status() == Status::doubleSilent);

    learnSong (rig.lead, rig.dbl, song, 48000, 24000);
    CHECK (rig.dbl.getEngine().status() == Status::tooShort);
    CHECK (rig.dbl.getEngine().learned() == known);
}

TEST_CASE ("Learn: a worker held up for over a second goes on with the take, a host that stopped ends it", "[learn]")
{
    const Song song (8.0);
    Pair rig (song);
    Transport transport;
    auto& engine = rig.dbl.getEngine();
    const auto half = song.samples() / 2;
    const auto play = [&] (int from)
    {
        playSong (rig.dbl, transport, song.dblAudio, from, half);
        playSong (rig.lead, transport, song.leadAudio, from, half);
        return waitUntil ([&] { return engine.secondsHeard() > (from + half) / song.rate - 0.1; }, 5000);
    };
    REQUIRE (waitUntil ([&] { return engine.followedLead() == rig.lead.getLinkId(); }));
    engine.learn (true);
    REQUIRE (waitUntil ([&] { return engine.status() == Status::armed; }));
    REQUIRE (play (0));

    std::atomic<bool> heldUp { false };
    engine.onTightnessAsked = [&, obey = engine.onTightnessAsked] (std::uint64_t asked)
    {
        juce::Thread::sleep (1500);
        obey (asked);
        heldUp = true;
    };
    REQUIRE (waitUntil ([&] { return ! link::listDoubles (rig.lead.getLinkId()).empty(); }));
    rig.lead.askTightness (link::listDoubles (rig.lead.getLinkId())[0].id, 90.0f, false);
    REQUIRE (waitUntil ([&] { return heldUp.load(); }));
    juce::Thread::sleep (200);
    CHECK (engine.status() == Status::listening);
    CHECK (play (half));

    REQUIRE (waitUntil ([&] { return ! learn::isLearning (engine.status()); }, 10000));
    REQUIRE (engine.learned()->regions.size() == 1);
    CHECK (engine.learned()->regions[0].endSeconds() > 7.9);
}

TEST_CASE ("Roles: a learned double that was a lead for a while is learned again", "[roles]")
{
    const Song song (5.0);
    Pair rig (song);
    learnSong (rig.lead, rig.dbl, song);
    rig.dbl.setRole (Role::lead);
    rig.dbl.setRole (Role::dbl);
    CHECK (rig.dbl.getEngine().status() == Status::learned);
    CHECK (waitUntil ([&] { const auto all = link::listDoubles (rig.lead.getLinkId()); return all.size() == 1 && all[0].status == static_cast<std::uint32_t> (Status::learned); }));
}

TEST_CASE ("Learn: one part again leaves the rest and the user's edits", "[learn]")
{
    const Song song (12.0);
    Pair rig (song);
    learnSong (rig.lead, rig.dbl, song);
    learn::Edits edits;
    edits.points.push_back ({ 2.0, 2.05 });
    edits.leftAlone.push_back ({ 9.0, 10.0 });
    rig.dbl.getEngine().setEdits (edits);

    learnSong (rig.lead, rig.dbl, song, 4 * 48000, 3 * 48000);
    const auto known = rig.dbl.getEngine().learned();
    REQUIRE (known->regions.size() == 3);
    CHECK (juce::exactlyEqual (known->regions[1].startSeconds(), 4.0));
    CHECK (std::abs (known->regions[1].seconds() - 3.0) < 0.02);
    CHECK (known->regions[0].endSeconds() <= 4.0);
    CHECK (known->regions[2].startSeconds() >= 7.0 - 0.01);
    CHECK (known->edits.points.size() == 1);
    CHECK (known->edits.leftAlone.size() == 1);
}

TEST_CASE ("Learn all: the lead starts and stops every double", "[learn]")
{
    const Song song (5.0);
    Pair rig (song);
    REQUIRE (waitUntil ([&] { return rig.dbl.getEngine().followedLead() == rig.lead.getLinkId(); }));
    juce::Thread::sleep (150);
    rig.lead.learnAll (true);
    REQUIRE (waitUntil ([&] { return rig.dbl.getEngine().status() == Status::armed; }));
    rig.lead.learnAll (false);
    REQUIRE (waitUntil ([&] { return rig.dbl.getEngine().status() == Status::notLearned; }));
    rig.lead.learnAll (true);
    learnSong (rig.lead, rig.dbl, song, 0, -1, false);
    CHECK (rig.dbl.getEngine().status() == Status::learned);
    CHECK (waitUntil ([&]
    {
        const auto doubles = link::listDoubles (rig.lead.getLinkId());
        return doubles.size() == 1 && doubles[0].status == static_cast<std::uint32_t> (Status::learned);
    }));
}

TEST_CASE ("Edits: what is left alone plays as recorded, a moved point is followed", "[edits]")
{
    const Song song (10.0);
    Pair rig (song);
    learnSong (rig.lead, rig.dbl, song);
    setParam (rig.dbl, params::tightness, 100.0f);
    rig.dbl.setNonRealtime (true);
    const auto latency = rig.dbl.getLatencySamples();
    const auto render = [&]
    {
        Transport transport;
        prepare (rig.dbl, song.rate);
        return playSong (rig.dbl, transport, song.dblAudio, 0, song.samples() + latency);
    };

    learn::Edits edits;
    edits.leftAlone.push_back ({ 3.0, 6.0 });
    rig.dbl.getEngine().setEdits (edits);
    const auto out = render();
    const auto plain = delayed (song.dblAudio, latency, song.dblAudio.size());
    CHECK (std::equal (plain.begin() + latency + 3 * 48000, plain.begin() + latency + 6 * 48000 - 1, out.begin() + latency + 3 * 48000));
    CHECK (! std::equal (plain.begin(), plain.end(), out.begin()));

    // One syllable pushed 60 ms later than the lead's.
    const std::size_t which = song.line.size() / 2;
    edits = {};
    edits.points.push_back ({ song.line[which].start + 0.060, song.loose[which].start });
    rig.dbl.getEngine().setEdits (edits);
    const auto late = lateness (render(), latency, song);
    CAPTURE (late[which]);
    CHECK (std::abs (late[which] - 0.060) < 0.015);
}

TEST_CASE ("Edits: a match added on the line keeps the timing, and what is shown is what plays", "[edits]")
{
    const Song song (10.0);
    Pair rig (song);
    learnSong (rig.lead, rig.dbl, song);
    setParam (rig.dbl, params::tightness, 100.0f);
    rig.dbl.setNonRealtime (true);
    const auto latency = rig.dbl.getLatencySamples();
    auto& engine = rig.dbl.getEngine();
    const auto render = [&]
    {
        Transport transport;
        prepare (rig.dbl, song.rate);
        auto out = playSong (rig.dbl, transport, song.dblAudio, 0, song.samples() + latency);
        // Between two joins every sample is the recording's, as far away as the shown plan says.
        const auto shown = engine.playing();
        REQUIRE (shown != nullptr);
        REQUIRE (shown->splices.size() > 5);
        std::size_t compared = 0;
        for (std::size_t n = 0; n + 1 < shown->splices.size(); ++n)
        {
            const auto& s = shown->splices[n];
            const auto& next = shown->splices[n + 1];
            for (auto t = std::max<std::int64_t> (s.at + s.fade, latency); t < next.at - next.fade; ++t, ++compared)
                if (const auto from = t + s.after; from >= 0 && from < std::ssize (song.dblAudio) && ! juce::exactlyEqual (out[static_cast<std::size_t> (t + latency)], song.dblAudio[static_cast<std::size_t> (from)]))
                    FAIL ("at sample " << t);
        }
        CHECK (compared > song.dblAudio.size() / 3);
        return lateness (out, latency, song);
    };

    const auto before = render();
    const auto points = engine.learned()->regions[0].points;
    std::size_t widest = 1;
    for (std::size_t n = 1; n < points.size(); ++n)
        widest = points[n].lead - points[n - 1].lead > points[widest].lead - points[widest - 1].lead ? n : widest;
    learn::Edits edits;
    edits.points.push_back ({ 0.5 * (points[widest - 1].lead + points[widest].lead), 0.5 * (points[widest - 1].dbl + points[widest].dbl) });
    engine.setEdits (edits);
    CHECK (learn::pointsWithEdits (engine.learned()->regions[0], edits).size() == points.size() + 1);
    const auto after = render();
    REQUIRE (after.size() == before.size());
    for (std::size_t n = 0; n < before.size(); ++n)
        CHECK (std::abs (after[n] - before[n]) < 0.012);
}

TEST_CASE ("Session: what was learned comes back and plays the same, without the lead", "[state]")
{
    const Song song (8.0);
    juce::MemoryBlock saved;
    std::vector<float> before;
    {
        Pair rig (song);
        learnSong (rig.lead, rig.dbl, song);
        rig.dbl.setUserName ("Double left");
        setParam (rig.dbl, params::tightness, 90.0f);
        rig.dbl.getEngine().setEdits ({ { { 2.0, 2.02 } }, { { 5.0, 5.5 } }, { { 1.2, 1.25 } }, { { 3.1, 3.15 } } });
        rig.dbl.setNonRealtime (true);
        prepare (rig.dbl, song.rate);
        Transport transport;
        before = playSong (rig.dbl, transport, song.dblAudio, 0, song.samples());
        saved = stateOf (rig.dbl);
        CHECK (saved.getSize() < 40000);
    }
    const juce::ScopedJuceInitialiser_GUI juce;
    SpinelProcessor again;
    CHECK (again.getRole() == Role::lead);
    restore (again, saved);
    CHECK (again.getRole() == Role::dbl);
    CHECK (again.getDisplayName() == "Double left");
    CHECK (juce::exactlyEqual (plainValue (again, params::tightness), 90.0f));
    const auto edits = again.getEngine().learned()->edits;
    CHECK (edits.leftAlone.size() == 1);
    REQUIRE (edits.kept.size() == 1);
    CHECK (juce::exactlyEqual (edits.kept[0].dbl, 1.25));
    REQUIRE (edits.removed.size() == 1);
    CHECK (juce::exactlyEqual (edits.removed[0].lead, 3.1));
    CHECK (again.getEngine().status() == Status::learned);
    again.setNonRealtime (true);
    prepare (again, song.rate);
    Transport transport;
    CHECK (playSong (again, transport, song.dblAudio, 0, song.samples()) == before);
    CHECK (stateOf (again) == saved);
}

TEST_CASE ("Session: loading and saving again gives the same bytes, whatever was set first", "[state]")
{
    SpinelProcessor first, second;
    const auto save = [] (SpinelProcessor& p) { juce::MemoryBlock block; p.getStateInformation (block); return block; };
    const auto sameAgain = [&]
    {
        const auto saved = save (first);
        second.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
        return save (second) == saved;
    };
    first.setRole (Role::dbl);
    CHECK (sameAgain());
    first.setChosenLead (0x1234);
    first.setUserName ("Left");
    setParam (first, params::tightness, 33.0f);
    CHECK (sameAgain());
    first.setUserName ({});
    first.setChosenLead (0);
    CHECK (sameAgain());
}

TEST_CASE ("Session: damaged data restores what it can and never crashes", "[state]")
{
    const Song song (5.0);
    Pair rig (song);
    learnSong (rig.lead, rig.dbl, song);
    const auto bytes = learn::toBytes (rig.dbl.getEngine().learned()->regions[0]);
    REQUIRE (learn::fromBytes (bytes.data(), bytes.size()).has_value());
    PortableRandom rng (5);
    for (int k = 0; k < 3000; ++k)
    {
        auto damaged = bytes;
        if (k % 3 == 0)
            damaged.resize (static_cast<std::size_t> (rng.uniformFloat (0.0f, 1.0f) * static_cast<float> (bytes.size())));
        for (int n = 0; n < 4 && ! damaged.empty(); ++n)
            damaged[static_cast<std::size_t> (rng.uniformFloat (0.0f, 0.999f) * static_cast<float> (std::min<std::size_t> (damaged.size(), k % 2 == 0 ? 60 : damaged.size())))]
                = static_cast<std::uint8_t> (rng.uniformFloat (0.0f, 255.9f));
        if (const auto r = learn::fromBytes (damaged.data(), damaged.size()))
            edit::makePlan (r->points, r->room, r->frames, {}, r->sampleRate, {});
    }

    auto tree = treeOf (stateOf (rig.dbl));
    tree.getChildWithName (stateTags::learned).getChild (0).setProperty (stateTags::data, "not base64 at all!", nullptr);
    tree.setProperty (stateTags::linkId, "nonsense", nullptr);
    restore (rig.dbl, save (tree));
    CHECK (rig.dbl.getEngine().learned()->regions.empty());
    CHECK (rig.dbl.getLinkId() != 0);
}

TEST_CASE ("Audio thread: no allocation in either role, playing, jumping or taking a new plan", "[realtime]")
{
    const Song song (6.0);
    Pair rig (song);
    learnSong (rig.lead, rig.dbl, song);
    prepare (rig.dbl, song.rate);
    REQUIRE (rig.dbl.getEngine().waitForPlan (20000));

    Transport transport;
    transport.playing = true;
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer (2, 512);
    for (auto* p : { &rig.lead, &rig.dbl })
    {
        p->setPlayHead (&transport);
        for (int block = 0; block < 300; ++block)
        {
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 512; ++i)
                    buffer.setSample (c, i, song.dblAudio[static_cast<std::size_t> ((block * 512 + i) % song.samples())]);
            transport.position = block % 100 == 50 ? 0 : block * 512;
            if (block == 150)
            {
                setParam (*p, params::tightness, 100.0f);
                p->getEngine().waitForPlan (20000);
            }
            const CountAllocations counter;
            p->processBlock (buffer, midi);
            CHECK (counter.count() == 0);
        }
    }
}
