#pragma once

#include "dsp/blocks/Blocks.h"

#include <cstdint>
#include <span>
#include <vector>

namespace halite::dsp::blocks
{

/** What the scan collected in one go: the display feed's history records of an unbroken stretch of the song. */
struct Recording
{
    double sampleRate = 48000.0;
    int samplesPerRecord = 32;
    std::int64_t firstSample = 0;               // song position of the first record's first sample
    std::vector<float> sibilanceDb, inputPeak;  // HistoryRecord's, one each per record

    double start() const noexcept { return (double) firstSample / sampleRate; }
    double end() const noexcept { return start() + (double) sibilanceDb.size() * samplesPerRecord / sampleRate; }
};

/** The finder's constants, chosen on labelled speech (NOTES.md, Finding the edges). The plugin runs the defaults. */
struct FinderTuning
{
    double medianMs = 5.0;                          // S is read through a running median this long: a spike is no ess and sets no level
    float floorDb = -27.0f, floorAbsDb = -60.0f;    // a candidate is a run of S over it (Learn's rule; in Voice 3 dB under Learn's floor)
    float edgeUnderPeakDb = 12.0f;                  // its edges: where S passes this far under the run's peak
    double hangoverMs = 20.0, minLengthMs = 25.0;
    double padStartMs = 20.0, padEndMs = -4.0;      // the edges moved outwards: S rises late, by its cues, and falls with its release
};

/** The columns whose centres lie in [start, end), seconds of song position; none outside the stretch. */
std::span<const Column> columnsIn (const Stretch&, double start, double end) noexcept;

/**
    A block's level from its columns: the S it holds for `guardMs` in all (Options), read as its 6th largest column at 20 ms (the lowest
    of fewer; −96 dB of none). The one rule for every block, found or drawn. Any thread.
*/
float levelOf (std::span<const Column>, int guardMs = Options{}.guardMs) noexcept;

/**
    The blocks of one recording, sorted, not overlapping (two may touch), at least minBlockSeconds long and inside the
    stretch, ids 0, their levels by the default Options; and the columns the recording fills whole. Message thread.
*/
struct Found
{
    std::vector<Block> blocks;
    Stretch stretch;
};

Found findBlocks (const Recording&, Detection, const FinderTuning& = {});

} // namespace halite::dsp::blocks
