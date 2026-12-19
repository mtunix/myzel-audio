#pragma once

#include "dsp/engine/Instrument.h"

#include <juce_core/juce_core.h>

#include <cstdint>
#include <optional>
#include <vector>

// Quick's four modes as views of a one-group instrument (NOTES.md, Quick; PLAN.md, Two depths;
// Settled 2): which instruments read as Quick and in which mode, mode switches that never lose a
// mode's zones, the slice set, and *More*. Pure functions on the message thread's instrument data.

namespace agate::build
{

/** What the Quick page shows of an instrument that reads as Quick. */
struct QuickView
{
    engine::QuickMode mode = engine::QuickMode::classic;
    size_t group = 0;
    juce::String sampleId;                  // the sound; empty before one is loaded
    std::optional<size_t> zone;             // Classic and One Shot: the sound's zone
    std::vector<size_t> slices;             // Slice: the slice zones in slice order
};

/**
    An instrument reads as Quick when it has one group whose zones all play one sample and are either
    at most one plain zone or all slices. The zones decide the mode (slices: Slice; a one-shot zone:
    One Shot; else Classic) unless `quick.mode` is Record.
*/
std::optional<QuickView> quickView (const engine::Instrument&);

/** The Quick settings, made with their defaults when the instrument has none. */
engine::QuickSettings& quickSettings (engine::Instrument&);

struct ModeSwitch
{
    engine::Instrument instrument;
    bool needsSlicing = false;              // Slice with no slice set to restore: run startSlicing, which switches
    juce::String refused;                   // not Quick: unchanged
};

/**
    Switches mode without converting destructively: Classic and One Shot share the sound's zone (its
    oneShot flag); leaving Slice keeps the slice zones in `quick.slice.zones` and entering it keeps
    the sound's zone in `quick.classic.zones` (the `.agate` zone spelling), each restored on the way
    back. Record changes no zone. Classic or One Shot from slices with nothing kept starts a plain zone
    over the whole sample, root 60.
*/
ModeSwitch switchMode (engine::Instrument, engine::QuickMode, juce::Random&);

/** *More*: the full instrument on the same data; only the view changes. */
engine::Instrument openAsInstrument (engine::Instrument);

//==============================================================================
/** Classic: the sound's root, fine tune and loop (validated: a loop inside the zone, a crossfade that fits). */
engine::Instrument setClassic (engine::Instrument, int rootKey, float fineTune, const engine::LoopSettings&, juce::Random&);

/** One Shot: fades in frames and direction. */
engine::Instrument setOneShot (engine::Instrument, std::int64_t fadeIn, std::int64_t fadeOut, bool reverse, juce::Random&);

//==============================================================================
/** The sound's sample rate from the table (its cached info), 0 when unknown. */
double sampleRateOf (const engine::Instrument&, const juce::String& sampleId);

/**
    The slice set for markers on one sample: one zone per marker up to the next (the last to `end`),
    keyed from the settings' start key, gate or to end, the settings' fades. Slice i takes the shared
    fields (level, pan, output, offsets, fine tune, Flex) from templates[i] when there is one, else from
    the last template. Slices beyond key 127 are left out; `unmapped` counts them.
*/
std::vector<engine::Zone> makeSlices (const juce::String& sampleId, const std::vector<std::int64_t>& markers, std::int64_t end,
                                      double rate, const engine::QuickSettings::Slice&, const std::vector<engine::Zone>& templates,
                                      const std::optional<engine::FlexSettings>& flex, juce::Random&, int* unmapped = nullptr);

/**
    Replaces the Quick sound's zones by a slice set (Slice mode): a plain zone is kept in
    `quick.classic.zones` first; existing slices are the templates. The instrument must read as Quick.
*/
engine::Instrument applySlices (engine::Instrument, const std::vector<std::int64_t>& markers, std::int64_t end, double rate,
                                const engine::QuickSettings::Slice&, const std::optional<engine::FlexSettings>& flex,
                                juce::Random&, int* unmapped = nullptr);

/** The slice markers as the zones hold them: each slice's start, by slice index, then the last end. */
std::vector<std::int64_t> sliceMarkers (const engine::Instrument&);

/** Keys, play mode and fades of the slices from new settings; the markers and per-slice edits stay. */
engine::Instrument applySliceSettings (engine::Instrument, const engine::QuickSettings::Slice&, juce::Random&, int* unmapped = nullptr);

/** Flex on every slice: on or off, type, Follow tempo or Keep speed, Speed; the set's tempo stays unless given. */
engine::Instrument setSliceFlex (engine::Instrument, bool enabled, engine::FlexType, engine::FlexMode, float speed,
                                 std::optional<double> tempo = std::nullopt);

//==============================================================================
/** Writes zones as their `.agate` spelling, compact (a stash in the Quick settings' preserved members). */
juce::String stashZones (const std::vector<engine::Zone>&);

/** Reads a stash back; zones get handles, out-of-range fields clamp as a document's would. */
std::vector<engine::Zone> unstashZones (const juce::String& json);

} // namespace agate::build
