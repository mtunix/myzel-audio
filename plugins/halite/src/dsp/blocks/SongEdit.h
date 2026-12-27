#pragma once

#include "dsp/blocks/BlockFinder.h"
#include "dsp/blocks/BlockPlayer.h"

#include <memory>

namespace halite::dsp::blocks
{

/** What adding a scan did to the blocks the user had touched. */
struct MergeReport
{
    int found = 0;      // blocks in the scanned stretch now
    int kept = 0;       // the user's changes carried over
    int lost = 0;       // the user's changes dropped: the audio there is another one now
};

/** What a scan merged in parts is compared by: the song's columns before it began, and everything it has heard so far. */
struct Comparison
{
    const std::vector<Stretch>& before;
    const Stretch& heard;
};

/**
    A newly scanned stretch replaces what was known there (NOTES.md, Behaviour). `settle`: seconds at the recording's
    start in which the detector had not settled; there an earlier scan's result stays.
*/
MergeReport merge (Song&, Found, const ScanConditions&, double settle, const Comparison* = nullptr);

/** The same settings, but for the rounding a session's text and the parameters' ranges bring. */
bool alike (const ScanConditions&, const ScanConditions&) noexcept;

/** Whether two scans of the same place hold the same audio, by their columns' peaks with the overall difference taken out. True where too little is known to tell. */
bool sameAudio (const Song&, const Stretch&, double from, double to);

Block* find (Song&, std::uint32_t id) noexcept;
const Block* find (const Song&, std::uint32_t id) noexcept;

/** Moves the edges, held apart from the neighbours, inside the scanned stretch and at least minBlockSeconds long, and measures the level again. */
bool setEdges (Song&, std::uint32_t id, double start, double end);

/** A block drawn by the user, fitted between its neighbours; its id, or 0 where there is no room or nothing is scanned. */
std::uint32_t add (Song&, double start, double end);

/** Deletes a hand-drawn block, turns a found one off. */
void remove (Song&, std::uint32_t id);

/** Back to what the scan found: no trim, on, the scan's edges where they are known. */
void resetToScan (Song&, std::uint32_t id);

/** Other options for every block; a new guard measures each level again. */
void setOptions (Song&, const Options&);

std::unique_ptr<Plan> makePlan (const Song&);

} // namespace halite::dsp::blocks
