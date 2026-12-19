#pragma once

#include "dsp/build/Operation.h"

#include <memory>
#include <optional>

// Render Flex as an operation (NOTES.md, Render Flex; ../flex/NOTES.md, As built in M2): the zone's
// [start, end) stretched offline on the io thread at its fixed Speed (and, with Follow tempo, the host
// tempo of the moment), written beside the instrument, then the zone plays that file. Message thread.

namespace agate::build
{

/** The fixed Speed Render Flex uses: the zone's, times host / zone tempo with Follow tempo and a host tempo. */
double renderSpeed (const engine::Zone&, double fileRate, std::int64_t fileFrames, std::optional<double> hostTempo) noexcept;

/** Where the file goes: `<instrument name> Flex/<zone id>.wav` beside the document, else under ~/Music/Agate/Untitled Flex. */
juce::File renderedFlexFile (const juce::File& documentFile, const juce::String& zoneId);

/**
    Renders the zone and points its Flex at the file (`flex.renderedSampleId`); refused for a zone with
    Flex off or no file. Cancel abandons the result (a render in progress runs to its end on the io
    thread and its file stays). A zone whose Flex or region changed meanwhile fails: the render is stale.
*/
std::shared_ptr<Operation> startRenderFlex (Context&, const juce::String& zoneId, std::optional<double> hostTempo);

/** Live Flex again: clears the zone's rendered file (the file stays on disk), dropping its sample when unused. */
std::shared_ptr<Operation> liveFlex (Context&, const juce::String& zoneId);

} // namespace agate::build
