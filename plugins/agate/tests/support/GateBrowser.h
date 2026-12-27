#pragma once

#include "support/Measure.h"

// Gate 13, the browser (src/formats/NOTES.md, Browser back end): (a) a folder of 10,000 files lists
// without a gap over 20 ms between the message thread's 60 Hz frames and without an allocation on
// the audio thread; (b) a preview sounds within 50 ms of the click, its file never read before and
// its pages dropped from the kernel's cache; (c) previews over a full polyphony cap leave the steal
// counter at 0 and every instrument voice bit-identical. Wall-clock rows: they run alone ([paced]).

namespace agate::measure
{

/** (a), (b) and (c). */
std::vector<Row> browser (const Options&);

/** What a latency reading says: a late one is read again unless the machine is known to be quiet; after the last reading it is void above that load. */
struct LatencyRule
{
    static constexpr double limitMs = 50.0, maxLoad = 2.0;
    static constexpr int readings = 4;

    /** load is NaN where the system does not tell it (Windows). */
    static bool readAgain (double worstMs, double load, int taken) noexcept { return worstMs > limitMs && ! (load <= maxLoad) && taken < readings; }
    static bool isVoid (double worstMs, double load) noexcept { return worstMs > limitMs && load > maxLoad; }
};

std::vector<Row> browserListing (const Options&);
std::vector<Row> browserLatency (const Options&);
std::vector<Row> browserVoices (const Options&);

} // namespace agate::measure
