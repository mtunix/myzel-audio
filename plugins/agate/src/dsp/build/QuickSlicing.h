#pragma once

#include "dsp/analysis/Slicing.h"
#include "dsp/build/Operation.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

// Slicing the Quick sound (NOTES.md, Slices): the onset job on the sound, then the slice set for the
// settings' method as one edit, switching to Slice mode. The slice starts and the tempo are the
// analysis area's (../analysis/Slicing.h). Message thread.

namespace agate::build
{

inline constexpr int maxSlices = 128;

/**
    The slice starts for the settings (`sensitivity` 0…1) in [start, end): the analysis area's
    sliceStarts, then a boundary within the 30 ms combination width after `start` merged into it and
    at most maxSlices. Manual keeps `manual` (one slice when it is empty).
*/
std::vector<std::int64_t> sliceMarkersFor (const engine::QuickSettings::Slice&, const analysis::OnsetResult&, std::int64_t start,
                                           std::int64_t end, double rate, const analysis::FileTempo&,
                                           const std::vector<std::int64_t>& manual = {});

/**
    A fresh slice set's Flex: off, Follow tempo at the file's tempo, the tempo's source in the document's
    terms. Never loopLength, which derives the tempo from each zone's length: a slice is not the sound.
*/
engine::FlexSettings sliceFlex (const analysis::FileTempo&, engine::SliceMethod);

/**
    Slices the Quick sound over its zone's span (the slices' span when it is already sliced): the
    settings' method on the onset job's peaks, the tempo from the file's header, name or length (else
    `hostTempo`). Fresh slices start with Flex off, Follow tempo at that tempo; a re-slice keeps each
    slice's Flex. Manual keeps the current markers and needs no job.
*/
std::shared_ptr<Operation> startSlicing (Context&, const engine::QuickSettings::Slice&, std::optional<double> hostTempo);

/** Switches Quick's mode (switchMode), starting the slicing when Slice has no slice set to restore. */
std::shared_ptr<Operation> startModeSwitch (Context&, engine::QuickMode, std::optional<double> hostTempo);

} // namespace agate::build
