#pragma once

#include "dsp/engine/Instrument.h"
#include "dsp/player/PlayRegion.h"

#include <array>
#include <cstdint>
#include <span>

// What reaches the engine from the processor, whatever the format sent (../../plugin/NOTES.md, What
// each format delivers): one stream of timed events per block, the host parameters and the
// transport once per block. NOTES.md, Expression and Event timing, give the semantics.

namespace agate::engine
{

enum class EventType : std::uint8_t
{
    noteOn,             // key, channel, noteId; value = velocity 0…1 (> 0: the processor turns a MIDI velocity 0 into noteOff)
    noteOff,            // value = release velocity 0…1
    noteChoke,          // CLAP NOTE_CHOKE: kills over 6 ms; −1 key, channel or noteId is a wildcard
    controlChange,      // channel; number = CC 0…127; value = 0…127, 7-bit as is (the engine pairs CC 1 with 33)
    pitchBend,          // channel; value = −1…+1 (14-bit − 8192)/8192
    channelPressure,    // channel; value = 0…1
    polyPressure,       // key, channel; value = 0…1
    noteExpression,     // CLAP NOTE_EXPRESSION: key, channel, noteId (wildcards); number = Expression; value in CLAP's units
    noteMacro,          // CLAP per-note parameter modulation: key, channel, noteId; number = macro 0…7; value = offset, macro units 0…1
    mpeLayout           // RPN 6 seen by the processor: number = 0 lower zone, 1 upper; value = member channels, 0 turns the zone off
};

/** CLAP's note expression ids (CLAP 1.2.7 events.h), with its value ranges. */
enum class Expression : std::uint8_t
{
    volume,             // 0 < x ≤ 4, linear gain
    pan,                // 0…1, 0.5 centre
    tuning,             // −120…+120 semitones
    vibrato,            // 0…1
    expression,         // 0…1
    brightness,         // 0…1
    pressure            // 0…1
};

/** One timed event. Events of a block come sorted by time; equal times apply in list order. */
struct Event
{
    std::int32_t time = 0;                  // sample offset in the block
    EventType type = EventType::noteOn;
    std::int8_t channel = 0;                // 0…15 (MIDI channel − 1); −1 wildcard
    std::int16_t key = 0;                   // 0…127; −1 wildcard
    std::int32_t noteId = -1;               // the host's (CLAP), −1 none or wildcard
    std::int16_t number = 0;
    float value = 0.0f;
};

using EventList = std::span<const Event>;

/** The host parameters in the engine's units, read once per block (NOTES.md, Global parameters). */
struct HostParameters
{
    float volumeGain = 1.0f;                // linear, exactly 1 at 0 dB (the multiply is skipped), 0 at the bottom
    float pan = 0.0f;                       // −1…+1
    float tune = 0.0f;                      // semitones
    float glide = 0.0f;                     // s, 0…5
    VoiceMode voiceMode = VoiceMode::poly;
    std::array<float, numMacros> macros {};             // 0…1
    std::array<float, numFilters> filterCutoff { 20000.0f, 20000.0f };     // Hz
    std::array<float, numFilters> filterResonance {};                     // 0…1
    float ampAttack = 0.0f, ampDecay = 0.5f, ampSustain = 1.0f, ampRelease = 0.15f;    // s, s, level, s
    player::Tier quality = player::Tier::standard;      // Draft, Standard or High; the engine takes Render offline
};

/** The play head at the block's (or the CLAP sub-block's) start. */
struct Transport
{
    bool hasTempo = false;
    double tempoBpm = 120.0;                // 120 without one
    bool playing = false;
    bool hasPosition = false;
    double ppqPosition = 0.0;               // quarter notes
    int timeSigNumerator = 4, timeSigDenominator = 4;
};

struct BlockContext
{
    HostParameters parameters;
    Transport transport;
    bool offline = false;                   // isNonRealtime(): Render tier for new voices, streaming may wait
};

/** A note whose last voice ended (for CLAP NOTE_END). */
struct NoteEnd
{
    std::int32_t time = 0;                  // sample offset in the block
    std::int32_t noteId = -1;
    std::int16_t key = 0;
    std::int8_t channel = 0;
};

/**
    The nine stereo output buses: Main, then Out 2 … Out 9. A disabled bus is a null pair, and a voice
    routed to it plays through Main (NOTES.md, Outputs). Main is never null. The engine writes every
    sample of every bus it is given.
*/
struct OutputBuses
{
    std::array<std::array<float*, 2>, numOutputBuses> channels {};

    bool enabled (int bus) const noexcept { return channels[(size_t) bus][0] != nullptr; }
};

} // namespace agate::engine
