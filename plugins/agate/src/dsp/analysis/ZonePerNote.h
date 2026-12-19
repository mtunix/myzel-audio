#pragma once

#include "dsp/analysis/AnalysisJobs.h"

#include <cstdint>
#include <functional>
#include <vector>

// Zone per note (NOTES.md, Zone per note): one long recording split into a zone per played note at
// its onsets (and where a legato line's pitch moves), each segment cropped and given its root key by
// the pitch job, same-root segments stacked as velocity layers or round-robin members, key ranges
// as Chromatic. Worker thread.

namespace agate::analysis
{

/** One note's zone. Frames are file frames. */
struct NoteZone
{
    std::int64_t start = 0, end = 0;                    // after crop
    std::int64_t fadeIn = 0, fadeOut = 0;
    std::int64_t sliceStart = 0, sliceEnd = 0;          // the segment before crop
    bool pitched = false;                               // a confident root; otherwise the drop key
    int rootKey = 60;
    float fineTune = 0.0f;
    double attackLufs = 0.0;
    engine::IntRange keys { 0, 127 };
    engine::IntRange velocities { 1, 127 };
    int layer = 0;                                      // 0 the quietest layer of its root
    int roundRobin = 0;                                 // position among the members of one layer, 0 when alone
    int roundRobinCount = 1;
};

/** A pitch track, one f0 per frame (≤ 0 unvoiced) every `hopSeconds`: the splits inside a legato line. */
using PitchTrack = std::function<std::vector<double> (const std::vector<float>& mono, double rate, double& hopSeconds)>;

struct ZonePerNoteOptions
{
    float sensitivity = 40.0f;                          // fewer splits inside a note than Slice's 50 %
    int dropKey = 60;                                   // where unpitched segments go
    float cropThresholdDb = -60.0f;
    double minRiseDb = 6.0;                             // an onset splits only where the 50 ms after it is this much louder than the 50 ms before
    double minNoteSeconds = 0.1;                        // a boundary closer than this to the previous one is dropped
    double minSilenceSeconds = 0.02;                    // a note rising out of at least this much silence (below the crop threshold) starts a segment
};

/**
    The pitch splits of a track (NOTES.md, Zone per note, step 1): where its 50 ms median moves by more
    than 80 cents and stays there for at least 80 ms. Frames of the track's signal.
*/
std::vector<std::int64_t> pitchSplits (const std::vector<double>& f0, double hopSeconds, double rate);

/** Every note of `audio` (a whole file or a region; its offset applied). Empty if cancelled. */
std::vector<NoteZone> zonePerNote (const Audio& audio, const ZonePerNoteOptions& = {}, const PitchTrack& = {}, const CancelToken& = {});

} // namespace agate::analysis
