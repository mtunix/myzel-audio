#pragma once

#include "dsp/analysis/AnalysisJobs.h"

#include <juce_core/juce_core.h>

#include <cstdint>
#include <vector>

// Slices of one zone (NOTES.md, Slicing): at the onsets a sensitivity selects, at equal divisions or a
// beat grid snapped to them, with the user's manual markers kept where they are. Pure functions of
// the onset job's result; message thread or worker.

namespace agate::analysis
{

enum class SliceMode
{
    onsets,
    equal,
    beat
};

struct SliceOptions
{
    SliceMode mode = SliceMode::onsets;
    float sensitivity = 50.0f;                          // %, onsets and the snap's candidates
    int divisions = 16;                                 // equal: 2 … 128 slices
    int beatDivision = 16;                              // beat: a grid of 1/4, 1/8, 1/16 or 1/32 notes
    bool snap = true;                                   // equal and beat: boundaries to an onset within ±30 ms
};

/** Where the beat grid's tempo came from, in the user-set order header → name → length, else the host. */
struct FileTempo
{
    enum class Source { header, name, length, host };
    double bpm = 120.0;
    Source source = Source::host;
};

/**
    The tempo of a file (NOTES.md, Beat and equal divisions): the acid chunk's; the name's
    (tempoOfName); a number alone in the name that makes the length whole 4/4 bars; the likeliest
    whole BPM in 70…180 that does; else the host's.
*/
FileTempo fileTempo (const HeaderData&, const juce::String& fileName, double seconds, double hostBpm);

/** The onsets a sensitivity selects from the stored peaks: at least δ high and more than 30 ms after the previous one taken. */
std::vector<std::int64_t> selectOnsets (const std::vector<OnsetPeak>&, float sensitivity, double rate);

/**
    The slice starts in [start, end), file frames, ascending, the first at `start`. Manual markers
    are kept as they are; an automatic boundary within 10 ms of one is dropped.
*/
std::vector<std::int64_t> sliceStarts (const std::vector<OnsetPeak>&, std::int64_t start, std::int64_t end, double rate, const SliceOptions&,
                                       const FileTempo& = {}, const std::vector<std::int64_t>& manualMarkers = {});

} // namespace agate::analysis
