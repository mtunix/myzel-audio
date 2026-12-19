// Zone per note (src/dsp/analysis/NOTES.md, Zone per note): a sequence of known notes split into a zone
// per note with its root, same-root notes stacked by loudness or as round-robin members, key ranges as
// Chromatic; the pitch splits of a legato line.

#include "AnalysisKit.h"

#include "dsp/analysis/ZonePerNote.h"

#include <catch2/catch_test_macros.hpp>

using namespace agate::analysis;

namespace
{
    double hz (int key) { return 440.0 * std::exp2 ((key - 69) / 12.0); }
}

TEST_CASE ("Zone per note: one zone per note, roots, layers and round robin", "[analysis][zonepernote]")
{
    // Five harmonic notes of 1 s, 30 ms apart: 48, 55, 60 loud, 60 quiet (−12 dB), 60 quiet again (−12.3 dB).
    const double fs = 44100.0;
    myzel::testing::PortableRandom rng (7);
    struct Note
    {
        int key;
        double gainDb;
    };
    const Note notes[] { { 48, 0.0 }, { 55, 0.0 }, { 60, 0.0 }, { 60, -12.0 }, { 60, -12.3 } };
    Audio audio;
    audio.rate = fs;
    std::vector<std::int64_t> joins;
    for (const auto& n : notes)
    {
        auto tone = kit::tone (kit::ToneKind::harmonic, hz (n.key), fs, rng);
        tone.resize ((size_t) fs);
        // A 100 ms raised-cosine release: a cut note clicks, and a click is an onset.
        for (size_t i = 0; i < 4410; ++i)
            tone[tone.size() - 1 - i] *= (float) (0.5 - 0.5 * std::cos (std::numbers::pi * (double) i / 4410.0));
        joins.push_back ((std::int64_t) audio.mono.size());
        for (const auto v : tone)
            audio.mono.push_back (v * (float) std::pow (10.0, n.gainDb / 20.0));
        audio.mono.insert (audio.mono.end(), (size_t) (0.03 * fs), 0.0f);
    }
    audio.channels = { audio.mono };
    audio.offset = 1000;

    const auto zones = zonePerNote (audio);
    for (const auto& z : zones)
        UNSCOPED_INFO (z.sliceStart << " … " << z.sliceEnd << " root " << z.rootKey << (z.pitched ? "" : "?") << " attack " << z.attackLufs);
    REQUIRE (zones.size() == 5);
    for (size_t i = 0; i < 5; ++i)
    {
        INFO ("note " << i);
        CHECK (zones[i].pitched);
        CHECK (zones[i].rootKey == notes[i].key);
        CHECK (std::abs (zones[i].sliceStart - (joins[i] + 1000)) <= (std::int64_t) (0.03 * fs));
        CHECK (zones[i].start >= zones[i].sliceStart);
        CHECK (zones[i].end <= zones[i].sliceEnd);
    }

    CHECK (zones[0].keys.lo == 0);
    CHECK (zones[0].keys.hi == 51);
    CHECK (zones[1].keys.lo == 52);
    CHECK (zones[2].keys.hi == 127);

    // On 60: the loud note is the upper layer; the two quiet ones within 1 LU are round-robin members of the lower.
    CHECK (zones[2].layer == 1);
    CHECK (zones[3].layer == 0);
    CHECK (zones[4].layer == 0);
    CHECK (zones[3].roundRobinCount == 2);
    CHECK (zones[3].roundRobin != zones[4].roundRobin);
    CHECK (zones[2].velocities.lo == 65);
    CHECK (zones[3].velocities.hi == 64);
    CHECK (zones[0].velocities.lo == 1);
    CHECK (zones[0].velocities.hi == 127);
}

TEST_CASE ("Zone per note: a legato line splits where its pitch moves and stays", "[analysis][zonepernote]")
{
    // A track at 100 frames a second: 220 Hz, a 40-cent wobble for 50 ms, then 330 Hz held for 0.5 s, then a 60 ms blip.
    std::vector<double> f0;
    for (int i = 0; i < 100; ++i)
        f0.push_back (220.0);
    for (int i = 0; i < 5; ++i)
        f0.push_back (220.0 * std::exp2 (40.0 / 1200.0));
    for (int i = 0; i < 50; ++i)
        f0.push_back (330.0);
    for (int i = 0; i < 6; ++i)
        f0.push_back (440.0);
    for (int i = 0; i < 50; ++i)
        f0.push_back (330.0);
    const auto splits = pitchSplits (f0, 0.01, 48000.0);
    REQUIRE (splits.size() == 1);
    CHECK (std::abs (splits[0] - 105 * 480) <= 3 * 480);
}

TEST_CASE ("Zone per note: a soft note out of silence is a note; a click after a note is not", "[analysis][zonepernote]")
{
    // A loud 55, silence, a 55 at −40 dB with a 150 ms attack (too soft for the flux), silence, then a 5 ms click
    // 200 ms after a loud 60: three zones, the click inside the last.
    const double fs = 44100.0;
    myzel::testing::PortableRandom rng (11);
    Audio audio;
    audio.rate = fs;
    const auto add = [&] (int key, double gainDb, double attack)
    {
        auto tone = kit::tone (kit::ToneKind::harmonic, hz (key), fs, rng);
        tone.resize ((size_t) (1.5 * fs));
        for (size_t i = 0; i < tone.size(); ++i)
        {
            const auto t = (double) i / fs;
            tone[i] *= (float) (std::min (1.0, t / attack) * std::min (1.0, (1.5 - t) / 0.1) * std::pow (10.0, gainDb / 20.0));
        }
        const auto at = (std::int64_t) audio.mono.size();
        audio.mono.insert (audio.mono.end(), tone.begin(), tone.end());
        audio.mono.insert (audio.mono.end(), (size_t) (0.04 * fs), 0.0f);
        return at;
    };
    const auto loud = add (55, 0.0, 0.01);
    const auto soft = add (55, -40.0, 0.15);
    const auto last = add (60, 0.0, 0.01);
    for (size_t i = 0; i < 220; ++i)
        audio.mono[(size_t) last + (size_t) (0.2 * fs) + i] += (float) (0.5 * std::sin (0.9 * (double) i)) * (i < 110 ? 1.0f : -1.0f);
    audio.channels = { audio.mono };

    const auto zones = zonePerNote (audio);
    for (const auto& z : zones)
        UNSCOPED_INFO (z.sliceStart << " … " << z.sliceEnd << " root " << z.rootKey << (z.pitched ? "" : "?"));
    REQUIRE (zones.size() == 3);
    CHECK (std::abs (zones[0].sliceStart - loud) <= 441);
    CHECK (std::abs (zones[1].sliceStart - soft) <= 441 * 3);
    CHECK (zones[1].rootKey == 55);
    CHECK (std::abs (zones[2].sliceStart - last) <= 441);
    CHECK (zones[2].rootKey == 60);
}
