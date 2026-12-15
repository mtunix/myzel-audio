#pragma once

#include "common/dsp/RecordRing.h"
#include "dsp/detector/Levels.h"

namespace halite::dsp
{

/**
    One record of the Timeline's history (src/dsp/feed/NOTES.md): DisplayFeed::recordSamples() of
    audio as it leaves the plugin, the detector's values for the same audio beside it. Where two
    reductions run (Unlinked) each value is the larger; the peaks and the RMS are the largest over the channels.
*/
struct HistoryRecord
{
    float sibilanceDb = silentDb;   // S as the reduction saw it: Voice, dB over the voice; Allround, B in dBFS RMS
    float essDb = 0.0f;             // Ess reduction, dB ≥ 0
    float harshDb = 0.0f;           // Harsh reduction, dB ≥ 0
    float inputPeak = 0.0f;         // linear sample peak of the latency-aligned input
    float outputPeak = 0.0f;        // of the de-essed signal (input − removed), before Listen, Output and Bypass
    float removedPeak = 0.0f;       // of what both bands remove (Listen Removed's signal)
    float outputRms = 0.0f;         // linear RMS of the de-essed signal over the record: the Timeline's core
};

/**
    The history ring (common/dsp/RecordRing.h): 84 s or more at any rate, DisplayFeed keeping a record
    under 1563 per second. Record numbers count from the feed's start (DisplayFeed::recordOf) and go
    back to 0 only when the feed restarts at a new sample rate (DisplayFeed::epoch).
*/
using HopHistory = myzel::dsp::RecordRing<HistoryRecord, 1 << 17, 4096>;

} // namespace halite::dsp
