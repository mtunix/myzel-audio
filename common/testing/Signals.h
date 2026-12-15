#pragma once

// The gate kit's signal measures (common/DESIGN.md, Tests and tools): the click metric and the golden
// check every plugin's tests and measure tools share. JUCE-free and Catch-free, like Gates.h; the
// Catch side of the golden check is checkGolden in GateChecks.h.

#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace myzel::testing::gates
{

constexpr auto wholeSignal = std::numeric_limits<std::int64_t>::max();

/**
    The click metric: the largest third difference |x[i] − 3x[i−1] + 3x[i−2] − x[i−3]| over [from, to),
    in dB re the RMS of x over the same window, or re `referenceRms` when given (a steady state's, for
    a window that holds a fade to silence). In double; the window is clamped to the signal, the third
    difference starts at sample 3, and the peak and the RMS are floored at 1e-30, so silence reads
    0 dB against its own RMS and about −590 dB against a reference, never −inf or NaN. A window
    that holds no third difference reads +inf, so it fails every gate.
*/
double clickCrestDb (std::span<const float> x, std::int64_t from = 0, std::int64_t to = wholeSignal, std::optional<double> referenceRms = std::nullopt);
double clickCrestDb (std::span<const double> x, std::int64_t from = 0, std::int64_t to = wholeSignal, std::optional<double> referenceRms = std::nullopt);

/**
    The click metric for a switch from a steady a to a steady b (Galena's, for a clipper whose steady
    output has corners): over [from, to), the most |Δ³y| exceeds twice the largest |Δ³a| or |Δ³b|
    within two samples, in dB re y's RMS over the window. The window is clamped to the shortest of
    the three; a crossfade, or a corner moved by a smooth change, stays within the steady renders.
*/
double clickExcessDb (std::span<const float> y, std::span<const float> a, std::span<const float> b, std::int64_t from, std::int64_t to);

//==============================================================================
/** What a golden comparison's error is read against. */
enum class GoldenScale
{
    goldenEnergy,   // 10 log10 of the error's energy over the golden's, dB
    changedEnergy,  // over the energy of reference − golden, what the processing changed, dB
    worstSample     // the largest |out − golden|, in the signal's own units
};

struct GoldenResult
{
    enum class Status
    {
        compared,
        recorded,
        missing,
        wrongLength,
        unscaled,       // the reference has the wrong length, or the scale's energy is zero
        unwritten
    };

    Status status = Status::missing;
    bool passed = false;                    // compared within the limit, or recorded
    double measured = std::numeric_limits<double>::infinity();     // +inf when nothing was compared
    std::vector<float> golden;              // the file as read or as written
    std::string message;                    // the path, the reading against the limit, or why it failed
};

/** True when <PLUGIN>_UPDATE_GOLDEN is set and neither empty nor "0": the goldens are re-recorded. */
bool goldenRecording (const std::string& plugin);

/**
    Compares `out` with the golden file at `path` (raw float32, little-endian, no header), or with
    `record` writes it there. Passes when the reading on `scale` is at most `limit`; a missing file,
    one of another length, or a scale with no energy fails. `reference` is changedEnergy's
    unprocessed signal, aligned with `out`.
*/
GoldenResult compareGolden (std::span<const float> out, const std::string& path, double limit, bool record, GoldenScale scale = GoldenScale::goldenEnergy,
                            std::span<const float> reference = {});

} // namespace myzel::testing::gates
