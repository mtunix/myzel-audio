// Slicing (src/dsp/analysis/NOTES.md, Slicing, Beat and equal divisions): selection by sensitivity,
// equal and beat grids snapped to onsets, manual markers kept, the tempo's sources in order.

#include "dsp/analysis/Slicing.h"

#include <catch2/catch_test_macros.hpp>

using namespace agate::analysis;

namespace
{
    constexpr double fs = 48000.0;

    std::vector<OnsetPeak> peaksAt (std::initializer_list<std::pair<std::int64_t, float>> list)
    {
        std::vector<OnsetPeak> p;
        for (const auto& [f, h] : list)
            p.push_back ({ f, h });
        return p;
    }
}

TEST_CASE ("Slicing: onsets by sensitivity, 30 ms apart", "[analysis][slicing]")
{
    const auto peaks = peaksAt ({ { 4800, 1.0f }, { 5800, 3.0f }, { 24000, 0.3f }, { 48000, 0.5f }, { 72000, 0.1f } });
    // 50 %: δ 0.4; 5800 is 1000 frames (21 ms) after 4800.
    CHECK (selectOnsets (peaks, 50.0f, fs) == std::vector<std::int64_t> { 4800, 48000 });
    // 100 %: δ 0.025.
    CHECK (selectOnsets (peaks, 100.0f, fs) == std::vector<std::int64_t> { 4800, 24000, 48000, 72000 });

    SliceOptions o;
    const auto starts = sliceStarts (peaks, 0, 96000, fs, o);
    CHECK (starts == std::vector<std::int64_t> { 0, 4800, 48000 });
}

TEST_CASE ("Slicing: equal divisions snap to an onset within 30 ms", "[analysis][slicing]")
{
    const auto peaks = peaksAt ({ { 24000 + 1000, 1.0f }, { 48000 + 2000, 1.0f } });
    SliceOptions o;
    o.mode = SliceMode::equal;
    o.divisions = 4;
    // 24000 snaps to 25000 (21 ms); 48000 stays (50000 is 42 ms away); 72000 stays.
    CHECK (sliceStarts (peaks, 0, 96000, fs, o) == std::vector<std::int64_t> { 0, 25000, 48000, 72000 });
    o.snap = false;
    CHECK (sliceStarts (peaks, 0, 96000, fs, o) == std::vector<std::int64_t> { 0, 24000, 48000, 72000 });
}

TEST_CASE ("Slicing: a beat grid from the first onset at the file's tempo", "[analysis][slicing]")
{
    // 120 BPM, 1/8 notes: 0.25 s = 12000 frames, anchored at the first onset 6000.
    const auto peaks = peaksAt ({ { 6000, 1.0f }, { 18500, 1.0f } });
    SliceOptions o;
    o.mode = SliceMode::beat;
    o.beatDivision = 8;
    const FileTempo tempo { 120.0, FileTempo::Source::header };
    CHECK (sliceStarts (peaks, 0, 48000, fs, o, tempo) == std::vector<std::int64_t> { 0, 6000, 18500, 30000, 42000 });
}

TEST_CASE ("Slicing: manual markers stay; an automatic boundary beside one is dropped", "[analysis][slicing]")
{
    const auto peaks = peaksAt ({ { 10000, 1.0f }, { 30000, 1.0f } });
    SliceOptions o;
    const std::vector<std::int64_t> manual { 10200, 20000 };
    CHECK (sliceStarts (peaks, 0, 48000, fs, o, {}, manual) == std::vector<std::int64_t> { 0, 10200, 20000, 30000 });
}

TEST_CASE ("Slicing: the tempo from the header, the name, the length, else the host", "[analysis][slicing]")
{
    HeaderData acid;
    acid.tempo = 97.0;
    CHECK (fileTempo (acid, "loop 140bpm.wav", 4.0, 110.0).source == FileTempo::Source::header);

    const auto named = fileTempo ({}, "/x/Break_92.5 BPM_dry.wav", 4.0, 110.0);
    CHECK (named.source == FileTempo::Source::name);
    CHECK (juce::exactlyEqual (named.bpm, 92.5));
    CHECK (fileTempo ({}, "kit 1234bpm.wav", 2.0, 110.0).source == FileTempo::Source::length);
    CHECK (fileTempo ({}, "kit 45bpm.wav", 2.0, 110.0).source == FileTempo::Source::length);

    // Two bars at 95 BPM is 5.0526 s: whole BPMs whose bars fit within 1 % are 95 (2 bars), 142 and 143 (3 bars,
    // 1.05 % and 0.35 % off… 142's 2.9895 bars is within 1 % of 3); 142 is the closest to 120.
    const auto bars = fileTempo ({}, "groove.wav", 2.0 * 240.0 / 95.0, 110.0);
    CHECK (bars.source == FileTempo::Source::length);
    CHECK (juce::exactlyEqual (bars.bpm, 142.0));
    // Four bars at 120: exactly 120.
    CHECK (juce::exactlyEqual (fileTempo ({}, "groove.wav", 8.0, 110.0).bpm, 120.0));

    CHECK (fileTempo ({}, "pad.wav", 0.0, 110.0).source == FileTempo::Source::host);
}
