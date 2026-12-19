#pragma once

#include <array>
#include <cstdint>
#include <limits>
#include <string_view>

// The mod matrix's vocabulary (NOTES.md, Mod matrix): sources, targets, their units and limits, and
// the source values the engine hands the voice at every tick. Shared by the instrument data, the
// engine, the voice DSP (which compiles and evaluates the matrix) and src/formats (the ids are the
// frozen `.agate` names). Header-only: INTERFACES.md.

namespace agate::engine
{

inline constexpr int numMacros = 8;
inline constexpr int numCcs = 128;
inline constexpr int numEnvelopes = 3;
inline constexpr int numLfos = 4;
inline constexpr int numFilters = 2;
inline constexpr int numMatrixSlots = 24;

//==============================================================================
enum class ModSource : std::uint8_t
{
    none,
    velocity,
    releaseVelocity,
    key,
    random,
    env1,
    env2,
    env3,
    lfo1,
    lfo2,
    lfo3,
    lfo4,
    bend,
    modWheel,
    aftertouch,
    notePressure,
    noteSlide,
    noteExpression,
    noteVibrato,
    cc,             // with a CC number 0…127
    macro,          // with a macro number 1…8
    constant
};

inline constexpr int numModSources = 22;

/** Where a source's value lives: once per note, per voice, or once for the instrument per tick. */
enum class SourceScope : std::uint8_t
{
    none,
    note,
    voice,
    instrument,
    lfo             // voice for a poly LFO, instrument for a mono one (the LFO's mode decides)
};

struct ModSourceInfo
{
    ModSource source;
    std::string_view id;            // the `.agate` name, frozen
    bool bipolar;                   // −1…+1, else 0…1
    SourceScope scope;
};

inline constexpr std::array<ModSourceInfo, numModSources> modSources { {
    { ModSource::none, "none", false, SourceScope::none },
    { ModSource::velocity, "velocity", false, SourceScope::note },
    { ModSource::releaseVelocity, "releaseVelocity", false, SourceScope::note },
    { ModSource::key, "key", true, SourceScope::note },
    { ModSource::random, "random", false, SourceScope::note },
    { ModSource::env1, "env1", false, SourceScope::voice },
    { ModSource::env2, "env2", false, SourceScope::voice },
    { ModSource::env3, "env3", false, SourceScope::voice },
    { ModSource::lfo1, "lfo1", true, SourceScope::lfo },
    { ModSource::lfo2, "lfo2", true, SourceScope::lfo },
    { ModSource::lfo3, "lfo3", true, SourceScope::lfo },
    { ModSource::lfo4, "lfo4", true, SourceScope::lfo },
    { ModSource::bend, "bend", true, SourceScope::instrument },
    { ModSource::modWheel, "modWheel", false, SourceScope::instrument },
    { ModSource::aftertouch, "aftertouch", false, SourceScope::instrument },
    { ModSource::notePressure, "notePressure", false, SourceScope::note },
    { ModSource::noteSlide, "noteSlide", false, SourceScope::note },
    { ModSource::noteExpression, "noteExpression", false, SourceScope::note },
    { ModSource::noteVibrato, "noteVibrato", false, SourceScope::note },
    { ModSource::cc, "cc", false, SourceScope::instrument },
    { ModSource::macro, "macro", false, SourceScope::instrument },      // plus the note's CLAP offset
    { ModSource::constant, "constant", false, SourceScope::instrument },
} };

inline constexpr const ModSourceInfo& infoOf (ModSource s) noexcept { return modSources[(size_t) s]; }

//==============================================================================
enum class ModTarget : std::uint8_t
{
    none,
    pitch,
    sampleSelect,
    sampleStart,
    loopPosition,
    loopLength,
    filter1Cutoff,
    filter2Cutoff,
    filter1Resonance,
    filter2Resonance,
    drive,
    blend,
    level,
    volume,
    pan,
    lfo1Rate,
    lfo2Rate,
    lfo3Rate,
    lfo4Rate,
    lfo1Depth,
    lfo2Depth,
    lfo3Depth,
    lfo4Depth,
    env1Delay,
    env1Attack,
    env1Hold,
    env1Decay,
    env1Release,
    env2Delay,
    env2Attack,
    env2Hold,
    env2Decay,
    env2Release,
    env3Delay,
    env3Attack,
    env3Hold,
    env3Decay,
    env3Release,
    env1Sustain,
    env2Sustain,
    env3Sustain,
    glide,
    flexSpeed       // M2 (../flex/NOTES.md, Speed): octaves on a Flex voice's Speed, the sum clamped to ±2
};

inline constexpr int numModTargets = 43;

/** The unit of a target's amount (NOTES.md, Targets): what the UI prints and the matrix adds in. */
enum class TargetUnit : std::uint8_t
{
    none,
    semitones,
    velocitySteps,
    reachFraction,  // of min (end − start, 20 s)
    loopLengths,
    octaves,        // the base is multiplied by 2^Σm
    unit,           // resonance, drive, blend, LFO depth, sustain: added in their own 0…1 (or 0…2) units
    gainFactor,     // Level: 1 + Σm
    decibels,
    pan
};

/** When the target is read: at every tick, at the note-on only, or at the next loop pass. */
enum class TargetRate : std::uint8_t
{
    none,
    tick,
    noteOn,
    loopPass
};

struct ModTargetInfo
{
    ModTarget target;
    std::string_view id;            // the `.agate` name, frozen
    TargetUnit unit;
    float amountLimit;              // |amount| and |amountAtViaMin| are clamped to this on load and edit
    float minimum, maximum;         // the result's range; NaN where it depends on the zone, the field or fs
    TargetRate rate;
};

namespace detail
{
    inline constexpr float open = std::numeric_limits<float>::quiet_NaN();
}

inline constexpr std::array<ModTargetInfo, numModTargets> modTargets { {
    { ModTarget::none, "none", TargetUnit::none, 0.0f, detail::open, detail::open, TargetRate::none },
    { ModTarget::pitch, "pitch", TargetUnit::semitones, 96.0f, detail::open, detail::open, TargetRate::tick },
    { ModTarget::sampleSelect, "sampleSelect", TargetUnit::velocitySteps, 127.0f, 1.0f, 127.0f, TargetRate::noteOn },
    { ModTarget::sampleStart, "sampleStart", TargetUnit::reachFraction, 1.0f, 0.0f, 1.0f, TargetRate::noteOn },
    { ModTarget::loopPosition, "loopPosition", TargetUnit::loopLengths, 1.0f, detail::open, detail::open, TargetRate::loopPass },
    { ModTarget::loopLength, "loopLength", TargetUnit::octaves, 1.0f, detail::open, detail::open, TargetRate::loopPass },
    { ModTarget::filter1Cutoff, "filter1.cutoff", TargetUnit::semitones, 120.0f, detail::open, detail::open, TargetRate::tick },
    { ModTarget::filter2Cutoff, "filter2.cutoff", TargetUnit::semitones, 120.0f, detail::open, detail::open, TargetRate::tick },
    { ModTarget::filter1Resonance, "filter1.resonance", TargetUnit::unit, 1.0f, 0.0f, 1.0f, TargetRate::tick },
    { ModTarget::filter2Resonance, "filter2.resonance", TargetUnit::unit, 1.0f, 0.0f, 1.0f, TargetRate::tick },
    { ModTarget::drive, "drive", TargetUnit::unit, 1.0f, 0.0f, 1.0f, TargetRate::tick },
    { ModTarget::blend, "filterBlend", TargetUnit::unit, 1.0f, 0.0f, 1.0f, TargetRate::tick },
    { ModTarget::level, "amp.level", TargetUnit::gainFactor, 4.0f, 0.0f, 4.0f, TargetRate::tick },
    { ModTarget::volume, "amp.volume", TargetUnit::decibels, 96.0f, -96.0f, 24.0f, TargetRate::tick },
    { ModTarget::pan, "pan", TargetUnit::pan, 2.0f, -1.0f, 1.0f, TargetRate::tick },
    { ModTarget::lfo1Rate, "lfo1.rate", TargetUnit::octaves, 5.0f, 0.01f, 100.0f, TargetRate::tick },
    { ModTarget::lfo2Rate, "lfo2.rate", TargetUnit::octaves, 5.0f, 0.01f, 100.0f, TargetRate::tick },
    { ModTarget::lfo3Rate, "lfo3.rate", TargetUnit::octaves, 5.0f, 0.01f, 100.0f, TargetRate::tick },
    { ModTarget::lfo4Rate, "lfo4.rate", TargetUnit::octaves, 5.0f, 0.01f, 100.0f, TargetRate::tick },
    { ModTarget::lfo1Depth, "lfo1.depth", TargetUnit::unit, 2.0f, 0.0f, 2.0f, TargetRate::tick },
    { ModTarget::lfo2Depth, "lfo2.depth", TargetUnit::unit, 2.0f, 0.0f, 2.0f, TargetRate::tick },
    { ModTarget::lfo3Depth, "lfo3.depth", TargetUnit::unit, 2.0f, 0.0f, 2.0f, TargetRate::tick },
    { ModTarget::lfo4Depth, "lfo4.depth", TargetUnit::unit, 2.0f, 0.0f, 2.0f, TargetRate::tick },
    { ModTarget::env1Delay, "env1.delay", TargetUnit::octaves, 5.0f, 0.0f, 10.0f, TargetRate::tick },
    { ModTarget::env1Attack, "env1.attack", TargetUnit::octaves, 5.0f, 0.0f, 20.0f, TargetRate::tick },
    { ModTarget::env1Hold, "env1.hold", TargetUnit::octaves, 5.0f, 0.0f, 10.0f, TargetRate::tick },
    { ModTarget::env1Decay, "env1.decay", TargetUnit::octaves, 5.0f, 0.0f, 20.0f, TargetRate::tick },
    { ModTarget::env1Release, "env1.release", TargetUnit::octaves, 5.0f, 0.0f, 20.0f, TargetRate::tick },
    { ModTarget::env2Delay, "env2.delay", TargetUnit::octaves, 5.0f, 0.0f, 10.0f, TargetRate::tick },
    { ModTarget::env2Attack, "env2.attack", TargetUnit::octaves, 5.0f, 0.0f, 20.0f, TargetRate::tick },
    { ModTarget::env2Hold, "env2.hold", TargetUnit::octaves, 5.0f, 0.0f, 10.0f, TargetRate::tick },
    { ModTarget::env2Decay, "env2.decay", TargetUnit::octaves, 5.0f, 0.0f, 20.0f, TargetRate::tick },
    { ModTarget::env2Release, "env2.release", TargetUnit::octaves, 5.0f, 0.0f, 20.0f, TargetRate::tick },
    { ModTarget::env3Delay, "env3.delay", TargetUnit::octaves, 5.0f, 0.0f, 10.0f, TargetRate::tick },
    { ModTarget::env3Attack, "env3.attack", TargetUnit::octaves, 5.0f, 0.0f, 20.0f, TargetRate::tick },
    { ModTarget::env3Hold, "env3.hold", TargetUnit::octaves, 5.0f, 0.0f, 10.0f, TargetRate::tick },
    { ModTarget::env3Decay, "env3.decay", TargetUnit::octaves, 5.0f, 0.0f, 20.0f, TargetRate::tick },
    { ModTarget::env3Release, "env3.release", TargetUnit::octaves, 5.0f, 0.0f, 20.0f, TargetRate::tick },
    { ModTarget::env1Sustain, "env1.sustain", TargetUnit::unit, 1.0f, 0.0f, 1.0f, TargetRate::tick },
    { ModTarget::env2Sustain, "env2.sustain", TargetUnit::unit, 1.0f, 0.0f, 1.0f, TargetRate::tick },
    { ModTarget::env3Sustain, "env3.sustain", TargetUnit::unit, 1.0f, 0.0f, 1.0f, TargetRate::tick },
    { ModTarget::glide, "glide", TargetUnit::octaves, 5.0f, 0.0f, 5.0f, TargetRate::tick },
    { ModTarget::flexSpeed, "flex.speed", TargetUnit::octaves, 2.0f, detail::open, detail::open, TargetRate::tick },
} };

inline constexpr const ModTargetInfo& infoOf (ModTarget t) noexcept { return modTargets[(size_t) t]; }

/** M1's targets: every one but none and flexSpeed, which M2's Flex reads (NOTES.md: "41 targets in M1"). */
inline constexpr int numM1Targets = numModTargets - 2;

/** Target of a per-envelope time (0 delay … 4 release) or the LFO rate and depth, by index. */
inline constexpr ModTarget envTimeTarget (int env, int stage) noexcept
{
    return (ModTarget) ((int) ModTarget::env1Delay + 5 * env + stage);
}

inline constexpr ModTarget envSustainTarget (int env) noexcept { return (ModTarget) ((int) ModTarget::env1Sustain + env); }
inline constexpr ModTarget lfoRateTarget (int lfo) noexcept { return (ModTarget) ((int) ModTarget::lfo1Rate + lfo); }
inline constexpr ModTarget lfoDepthTarget (int lfo) noexcept { return (ModTarget) ((int) ModTarget::lfo1Depth + lfo); }

//==============================================================================
/** A slot's source curve preset; breakpoints are MatrixSlot::Source::points (Instrument.h). */
enum class CurvePreset : std::uint8_t
{
    linear,
    slowStart,
    fastStart,
    step            // `.agate` "switch": x ≥ 0.5 ? 1 : 0
};

//==============================================================================
/**
    The instrument-scope sources, smoothed, written once per tick before any voice ticks: the engine
    writes every field but monoLfo, which voice::InstrumentModulation writes (NOTES.md, Modulation
    sources; smoothing: CCs, mod wheel, aftertouch 5 ms, bend 2 ms, macros 10 ms).
*/
struct InstrumentSources
{
    float bend = 0.0f;                              // −1…+1, the channel's (MPE: the master channel's)
    float modWheel = 0.0f;                          // 0…1, CC 1 with CC 33 as its LSB
    float aftertouch = 0.0f;                        // 0…1, channel pressure (MPE: master)
    std::array<float, numLfos> monoLfo {};          // −1…+1 × depth × fade; 0 for a poly LFO
    std::array<float, numCcs> cc {};                // 0…1
    std::array<float, numMacros> macro {};          // 0…1: the parameter plus CLAP monophonic modulation
};

/** One note's sources, kept by the engine for each sounding note and smoothed per tick (expressions 2 ms). */
struct NoteSources
{
    float velocity = 0.0f;                          // 0…1, fixed at the note-on
    float releaseVelocity = 0.0f;                   // 0 until the note-off
    float key = 0.0f;                               // (key − 60)/60, clamped to −1…+1
    float random = 0.0f;                            // 0…1, the note's draw
    float pressure = 0.0f;                          // poly aftertouch, MPE member pressure, CLAP pressure
    float slide = 0.5f;                             // MPE member CC 74, CLAP brightness
    float expression = 0.0f;                        // CLAP
    float vibrato = 0.0f;                           // CLAP
    std::array<float, numMacros> macroOffset {};    // CLAP per-note modulation, added before clamping to 0…1
};

/** What a voice evaluates the matrix against; voice-scope sources (envelopes, poly LFOs) are its own. */
struct ModSources
{
    const InstrumentSources* instrument = nullptr;
    const NoteSources* note = nullptr;
};

/** Σm per target, in the target's unit, before the base is added and the result clamped. */
struct TargetSums
{
    std::array<float, numModTargets> values {};

    float operator[] (ModTarget t) const noexcept { return values[(size_t) t]; }
    float& operator[] (ModTarget t) noexcept { return values[(size_t) t]; }
    void clear() noexcept { values.fill (0.0f); }
};

} // namespace agate::engine
