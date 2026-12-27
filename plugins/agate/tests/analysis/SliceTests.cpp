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

    CHECK (fileTempo ({}, "pad.wav", 0.0, 110.0).source == FileTempo::Source::host);
    CHECK (fileTempo ({}, "hit.wav", 0.4, 110.0).source == FileTempo::Source::host);
}

static double lengthOf (double bars, double bpm) { return bars * 240.0 / bpm; }

TEST_CASE ("Slicing: a loop's length gives the tempo it was cut at", "[analysis][slicing]")
{
    const auto tempoOf = [] (double seconds, const char* name = "groove.wav")
    {
        const auto t = fileTempo ({}, name, seconds, 110.0);
        INFO (seconds << " s");
        CHECK (t.source == FileTempo::Source::length);
        return t.bpm;
    };

    // 5 s holds two bars at 96 and three at 144 exactly, and 2.98 bars at 143, the nearest to 120.
    CHECK (juce::exactlyEqual (tempoOf (5.0), 96.0));
    CHECK (juce::exactlyEqual (tempoOf (lengthOf (4, 120)), 120.0));
    // Three bars that fit exactly come before four that nearly do.
    CHECK (juce::exactlyEqual (tempoOf (lengthOf (3, 100)), 100.0));
    // Half and double time both fit: the closer to 120, then the slower.
    CHECK (juce::exactlyEqual (tempoOf (lengthOf (2, 75)), 150.0));
    CHECK (juce::exactlyEqual (tempoOf (lengthOf (4, 160)), 80.0));
    CHECK (juce::exactlyEqual (tempoOf (lengthOf (4, 174)), 87.0));
    // The limit of a length: three bars at 120 are two at 80.
    CHECK (juce::exactlyEqual (tempoOf (lengthOf (3, 120)), 80.0));

    // Every whole tempo that has no half or double in 70 ... 180, cut to the sample or trimmed 0.3 % off.
    for (const auto rate : { 44100.0, 48000.0 })
        for (const auto bars : { 1, 2, 4, 8 })
            for (int bpm = 91; bpm < 140; ++bpm)
            {
                const auto frames = std::round (lengthOf (bars, bpm) * rate);
                INFO (bars << " bars at " << bpm << ", " << rate << " Hz");
                CHECK (juce::exactlyEqual (tempoOf (frames / rate), (double) bpm));
                CHECK (std::abs (tempoOf (frames / rate * 1.003) - bpm) <= 1.0);
            }
}

TEST_CASE ("Slicing: a number alone in the name is the tempo when the length agrees", "[analysis][slicing]")
{
    const auto check = [] (const char* name, double seconds, FileTempo::Source source, double bpm)
    {
        const auto t = fileTempo ({}, name, seconds, 110.0);
        INFO (name << ": " << t.bpm);
        CHECK (t.source == source);
        CHECK (juce::exactlyEqual (t.bpm, bpm));
    };
    check ("Kit Loop 96.flac", 5.0, FileTempo::Source::name, 96.0);
    check ("break_144_dry.wav", 5.0, FileTempo::Source::name, 144.0);
    check ("jungle 160.wav", 6.0, FileTempo::Source::name, 160.0);
    check ("slow_75.wav", 6.4, FileTempo::Source::name, 75.0);
    // A take, a key and part of a word say nothing the length confirms.
    // A sloppy trim, an MP3's padding and three bars: the number holds where the length alone would miss.
    check ("Loop_100.wav", 9.54, FileTempo::Source::name, 100.0);
    check ("Loop_96.mp3", 5.05, FileTempo::Source::name, 96.0);
    check ("Loop 174.wav", lengthOf (4, 174) * 1.004, FileTempo::Source::name, 174.0);
    check ("Loop 120.wav", 6.001, FileTempo::Source::name, 120.0);
    check ("Loop 90.wav", 8.001, FileTempo::Source::name, 90.0);
    check ("95 loop 100.wav", 9.61, FileTempo::Source::name, 100.0);
    // One that only comes close loses to a cut that fits to the sample.
    check ("take 119.wav", 8.0, FileTempo::Source::length, 120.0);
    check ("take 101.wav", 5.0, FileTempo::Source::length, 96.0);
    check ("loop_C144.wav", 5.0, FileTempo::Source::length, 96.0);
    check ("loop 0144.wav", 5.0, FileTempo::Source::length, 96.0);
    // The named tempo still comes first.
    check ("144 loop 90 bpm.wav", 5.0, FileTempo::Source::name, 90.0);
}
