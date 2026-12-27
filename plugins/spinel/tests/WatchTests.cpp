// A track against what was learned from it, and what a double tells about it (src/dsp/learn/NOTES.md, Watching).

#include "dsp/learn/Watch.h"
#include "support/Rig.h"

using namespace spinel;
using namespace spinel::testing;
using learn::Status;
using learn::Watch;

namespace
{
    constexpr double rate = 48000.0;

    std::vector<std::uint8_t> levelsOf (const std::vector<float>& audio)
    {
        analysis::TakeAnalysis take (rate, analysis::TakeAnalysis::Kind::lead);
        take.push (audio.data(), static_cast<int> (audio.size()));
        take.finish();
        return take.levels();
    }

    void hear (Watch& w, const std::vector<float>& audio, double from = 0.0, double to = 1.0e9, double songStart = 0.0, int block = 512)
    {
        const auto first = static_cast<std::int64_t> (from * rate);
        const auto last = std::min (static_cast<std::int64_t> (audio.size()), static_cast<std::int64_t> (std::min (to, 1.0e6) * rate));
        for (auto at = first; at < last; at += block)
            w.hear (rate, at + static_cast<std::int64_t> (songStart * rate), audio.data() + at, static_cast<int> (std::min<std::int64_t> (block, last - at)));
        w.endRun();
    }

    std::vector<float> withPart (std::vector<float> audio, const std::vector<float>& other, double from, double to)
    {
        std::copy (other.begin() + static_cast<std::ptrdiff_t> (from * rate), other.begin() + static_cast<std::ptrdiff_t> (to * rate), audio.begin() + static_cast<std::ptrdiff_t> (from * rate));
        return audio;
    }

    std::vector<float> later (const std::vector<float>& audio, double seconds)
    {
        std::vector<float> out (audio.size(), 0.0f);
        const auto shift = static_cast<std::ptrdiff_t> (seconds * rate);
        for (std::ptrdiff_t i = 0; i < std::ssize (audio); ++i)
            if (i - shift >= 0 && i - shift < std::ssize (audio))
                out[static_cast<std::size_t> (i)] = audio[static_cast<std::size_t> (i - shift)];
        return out;
    }

    /** The test singer is as loud on every syllable; people are not. */
    std::vector<float> withDynamics (std::vector<float> audio, unsigned seed)
    {
        myzel::testing::PortableRandom rng (seed);
        auto from = 1.0f, to = 1.0f;
        constexpr std::size_t word = 19200, fade = 1920;
        for (std::size_t i = 0; i < audio.size(); ++i)
        {
            if (i % word == 0)
                from = std::exchange (to, juce::Decibels::decibelsToGain (rng.uniformFloat (-9.0f, 9.0f)));
            audio[i] *= from + (to - from) * std::min (1.0f, static_cast<float> (i % word) / static_cast<float> (fade));
        }
        return audio;
    }

    const Song& song()
    {
        static const Song s (16.0);
        return s;
    }
}

TEST_CASE ("Watch: the learned take is no change, at any level or block size, or with an effect before it", "[watch]")
{
    const auto& lead = song().leadAudio;
    for (const auto start : { 0.0, 7.3 })
    {
        Watch w;
        w.setLearned ({ { start, levelsOf (lead) } });
        for (const auto block : { 512, 1, 4096 })
        {
            hear (w, lead, 0.0, 1.0e9, start, block);
            CHECK (w.changed().empty());
        }
        for (const auto gain : { 0.1f, 3.0f })
        {
            auto scaled = lead;
            for (auto& v : scaled)
                v *= gain;
            hear (w, scaled, 0.0, 1.0e9, start);
            CHECK (w.changed().empty());
        }
        auto squeezed = lead;
        for (auto& v : squeezed)
            v = std::tanh (4.0f * v);
        hear (w, squeezed, 0.0, 1.0e9, start);
        CHECK (w.changed().empty());
        // Muted, it says nothing.
        hear (w, std::vector<float> (lead.size(), 0.0f), 0.0, 1.0e9, start);
        CHECK (w.changed().empty());
    }
}

TEST_CASE ("Watch: a part sung again, or moved, is found where it is, and stays until it is heard as learned", "[watch]")
{
    const auto& lead = song().leadAudio;
    const auto other = sing (makeLine (0.8, 15.2, 91), 16.0, rate);
    for (const auto& [what, audio] : { std::pair ("sung again", withPart (lead, other, 6.0, 9.0)), std::pair ("moved 30 ms", withPart (lead, later (lead, 0.03), 6.0, 9.0)),
                                       std::pair ("moved 80 ms earlier", withPart (lead, later (lead, -0.08), 6.0, 9.0)) })
    {
        CAPTURE (what);
        Watch w;
        w.setLearned ({ { 0.0, levelsOf (lead) } });
        hear (w, audio);
        REQUIRE (w.changed().size() == 1);
        CAPTURE (w.changed()[0].from, w.changed()[0].to);
        CHECK (std::abs (w.changed()[0].from - 6.0) <= 0.8);
        CHECK (std::abs (w.changed()[0].to - 9.0) <= 0.8);

        hear (w, lead, 0.0, 4.0);
        CHECK (w.changed().size() == 1);
        hear (w, lead, 5.0, 10.0);
        CHECK (w.changed().empty());
    }
}

TEST_CASE ("Watch: another take altogether is changed from start to end, whoever sings it", "[watch]")
{
    const auto levels = levelsOf (song().leadAudio);
    const auto covered = [&levels] (const std::vector<float>& audio)
    {
        Watch w;
        w.setLearned ({ { 0.0, levels } });
        hear (w, audio);
        auto sum = 0.0;
        for (const auto& s : w.changed())
            sum += s.to - s.from;
        return sum;
    };
    // The line lasts from 0.8 to 15.2. The test singer is as loud on every syllable, so levels alone find little here.
    for (unsigned seed = 91; seed < 111; ++seed)
    {
        CAPTURE (seed);
        const auto other = sing (makeLine (0.8, 15.2, seed), 16.0, rate);
        CHECK (covered (other) > 12.0);
        CHECK (covered (withDynamics (other, seed)) > 12.0);
    }
}

TEST_CASE ("Watch: an effect that levels a voice out does not make it another take", "[watch]")
{
    const auto lead = withDynamics (song().leadAudio, 1);
    auto levelled = lead;
    auto envelope = 0.0f;
    for (auto& v : levelled)
    {
        const auto level = juce::Decibels::gainToDecibels (std::abs (v));
        const auto wanted = std::max (0.0f, level + 30.0f) * 0.75f;
        envelope += (wanted - envelope) * (wanted > envelope ? 0.007f : 0.00026f);      // 3 ms, 80 ms
        v *= juce::Decibels::decibelsToGain (15.0f - envelope);
    }
    Watch w;
    w.setLearned ({ { 0.0, levelsOf (lead) } });
    hear (w, levelled);
    auto sum = 0.0;
    for (const auto& s : w.changed())
        sum += s.to - s.from;
    CHECK (sum < 1.0);
}

TEST_CASE ("Watch: the learned take after another one clears it, once it is heard", "[watch]")
{
    const auto& lead = song().leadAudio;
    Watch w;
    w.setLearned ({ { 0.0, levelsOf (lead) } });
    hear (w, sing (makeLine (0.8, 15.2, 93), 16.0, rate));
    CHECK_FALSE (w.changed().empty());
    hear (w, lead);
    CHECK (w.changed().empty());
}

TEST_CASE ("Watch: learning one part again keeps what is known about the rest", "[watch]")
{
    const auto& lead = song().leadAudio;
    const auto other = sing (makeLine (0.8, 15.2, 91), 16.0, rate);
    const auto now = withPart (withPart (lead, other, 3.0, 6.0), other, 10.0, 13.0);
    Watch w;
    const auto levels = levelsOf (lead), fresh = levelsOf (now);
    w.setLearned ({ { 0.0, levels } });
    hear (w, now);
    REQUIRE (w.changed().size() == 2);

    // 2.33 s to 7 s learned again: three stretches, the last cut off the blocks' grid.
    const auto at = [] (const std::vector<std::uint8_t>& v, int from, int to) { return std::vector<std::uint8_t> (v.begin() + from, v.begin() + to); };
    w.setLearned ({ { 0.0, at (levels, 0, 466) }, { 2.33, at (fresh, 466, 1411) }, { 7.055, at (levels, 1411, static_cast<int> (levels.size())) } });
    REQUIRE (w.changed().size() == 1);
    CHECK (std::abs (w.changed()[0].from - 10.0) <= 1.0);
    hear (w, now);
    CHECK (w.changed().size() == 1);
    w.setLearned ({});
    CHECK (w.changed().empty());
}

namespace
{
    /** Plays both tracks slowly enough for the double's worker to follow. */
    void playBoth (SpinelProcessor& lead, SpinelProcessor& dbl, const std::vector<float>& leadAudio, const std::vector<float>& dblAudio, int leadLateMs = 0)
    {
        Transport transport;
        for (int s = 0; s * 48000 + 48000 <= std::ssize (leadAudio); ++s)
        {
            playSong (dbl, transport, dblAudio, s * 48000, 48000);
            juce::Thread::sleep (leadLateMs);
            playSong (lead, transport, leadAudio, s * 48000, 48000);
            juce::Thread::sleep (90);
        }
        playSong (dbl, transport, dblAudio, 0, 512, { 512 }, false);
        juce::Thread::sleep (200);
    }
}

TEST_CASE ("Changed: a lead sung again in one part is noticed, told to the lead, and gone once learned", "[watch][changed]")
{
    const Song s (12.0);
    const juce::ScopedJuceInitialiser_GUI juce;
    SpinelProcessor lead, dbl;
    prepare (lead, s.rate);
    prepare (dbl, s.rate);
    learnSong (lead, dbl, s);
    auto& engine = dbl.getEngine();
    playBoth (lead, dbl, s.leadAudio, s.dblAudio);
    CHECK (engine.status() == Status::learned);
    CHECK (engine.changes()->lead.empty());
    CHECK (engine.changes()->dbl.empty());

    const auto other = sing (makeLine (0.8, 11.2, 91), 12.0, rate);
    auto now = s;
    now.leadAudio = withPart (s.leadAudio, other, 5.0, 8.0);
    playBoth (lead, dbl, now.leadAudio, s.dblAudio);
    CHECK (engine.status() == Status::leadChanged);
    REQUIRE (engine.changes()->lead.size() == 1);
    CHECK (std::abs (engine.changes()->lead[0].from - 5.0) <= 0.8);
    CHECK (engine.changes()->dbl.empty());
    CHECK (waitUntil ([&]
    {
        const auto all = link::listDoubles (lead.getLinkId());
        return all.size() == 1 && all[0].status == static_cast<std::uint32_t> (Status::leadChanged) && all[0].changed.count == 1
            && std::abs (all[0].changed.to - engine.changes()->lead[0].to) < 0.06 && all[0].learned.count == 1 && all[0].learned.to > 11.0;
    }));

    learnSong (lead, dbl, now, 4 * 48000, 5 * 48000);
    CHECK (engine.status() == Status::learned);
    CHECK (waitUntil ([&] { return engine.changes()->lead.empty(); }));
    playBoth (lead, dbl, now.leadAudio, s.dblAudio);
    CHECK (engine.status() == Status::learned);
}

TEST_CASE ("Changed: a lead edited between two passes is never heard from the pass before", "[watch][changed][learn]")
{
    // Short enough for the ring to hold all of the first pass; the worker looks before each of the lead's blocks is there.
    const Song s (5.0);
    const juce::ScopedJuceInitialiser_GUI juce;
    SpinelProcessor lead, dbl;
    prepare (lead, s.rate);
    prepare (dbl, s.rate);
    learnSong (lead, dbl, s);
    auto& engine = dbl.getEngine();
    const auto pass = [&] (const std::vector<float>& leadAudio)
    {
        juce::Thread::sleep (2400);
        playBoth (lead, dbl, leadAudio, s.dblAudio, 150);
    };
    const auto now = later (s.leadAudio, 0.05);
    pass (now);
    CHECK (engine.status() == Status::leadChanged);
    pass (s.leadAudio);
    CHECK (engine.status() == Status::learned);

    engine.learn (true);
    REQUIRE (waitUntil ([&] { return engine.status() == Status::armed; }));
    pass (now);
    REQUIRE (waitUntil ([&] { return ! learn::isLearning (engine.status()); }));
    REQUIRE (engine.learned()->regions.size() == 1);
    const auto& got = engine.learned()->regions[0].leadLevels;
    const auto want = levelsOf (now);
    int wrong = 0;
    for (std::size_t i = 0; i < std::min (got.size(), want.size()); ++i)
        wrong += std::abs (got[i] - want[i]) > 1 ? 1 : 0;
    CHECK (got.size() > 900);
    CHECK (wrong == 0);
}

TEST_CASE ("Changed: a double sung again in one part stays marked after it has played", "[watch][changed]")
{
    const Song s (12.0);
    const juce::ScopedJuceInitialiser_GUI juce;
    SpinelProcessor lead, dbl;
    prepare (lead, s.rate);
    prepare (dbl, s.rate);
    learnSong (lead, dbl, s);
    const auto other = sing (makeLine (0.8, 11.2, 91), 12.0, rate, 0.35f);
    playBoth (lead, dbl, s.leadAudio, withPart (s.dblAudio, other, 4.0, 7.0));
    CHECK (dbl.getEngine().status() == Status::changed);
    REQUIRE (dbl.getEngine().changes()->dbl.size() == 1);
    CHECK (std::abs (dbl.getEngine().changes()->dbl[0].from - 4.0) <= 0.8);
    CHECK (dbl.getEngine().changes()->lead.empty());
    playBoth (lead, dbl, s.leadAudio, s.dblAudio);
    CHECK (dbl.getEngine().status() == Status::learned);
}
