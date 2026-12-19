#pragma once

#include "dsp/engine/Modulation.h"
#include "dsp/player/PlayRegion.h"

#include <juce_core/juce_core.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <map>
#include <optional>
#include <utility>
#include <vector>

// The instrument as the message thread edits it: plain value types with the semantics, units,
// ranges and defaults of NOTES.md (Data model, the authority, PLAN.md Settled 13); src/formats
// spells them as `.agate` JSON. The audio thread never sees these types: the engine flattens them
// into an EngineSnapshot. Header-only, so every area can use it without linking another: the
// instrument area's out-of-line helpers (IDs, merge, validation) are for the message thread and
// src/formats only (INTERFACES.md).

namespace agate::engine
{

/** A run-time handle: unique in the process, never reused, never saved; 0 is none (NOTES.md, Identifiers). */
using Handle = std::uint32_t;
inline constexpr Handle noHandle = 0;

/** The next handle from the process-wide counter. */
inline Handle newHandle() noexcept
{
    static std::atomic<Handle> counter { 0 };
    return counter.fetch_add (1, std::memory_order_relaxed) + 1;
}

inline constexpr int numKeys = 128;
inline constexpr int numOutputBuses = 9;            // Main, Out 2 … Out 9
inline constexpr int maxGroups = 512;
inline constexpr int maxCcRules = 4;
inline constexpr int maxPolyphony = 256;
inline constexpr int overflowVoices = 32;           // the pool holds polyphony + 32 (NOTES.md, Voices)
inline constexpr int maxPoolVoices = maxPolyphony + overflowVoices;
inline constexpr int maxChokeClasses = 32;
inline constexpr int maxRoundRobinLength = 16;
inline constexpr float silenceDb = -96.0f;          // a level at or below this is −∞

/** A zone's `end` that means the end of the audio. */
inline constexpr std::int64_t endOfSample = -1;

using LoopMode = player::LoopMode;
using LoopCrossfadeShape = player::LoopCrossfadeShape;

//==============================================================================
enum class VoiceMode { poly, mono, legato };           // the Poly Mode parameter
enum class GlideMode { time, rate };
enum class MpeMode { off, lower, upper, both };
enum class FilterMode { off, lowpass, bandpass, highpass, notch, peak, ladder };
enum class FilterRouting { serial, parallel };
enum class LfoShape { sine, triangle, sawUp, sawDown, square, sampleHold, smoothRandom };
enum class SyncDivision { bars8, bars4, bars2, bar1, half, quarter, eighth, sixteenth, thirtySecond, sixtyFourth };
enum class SyncFeel { straight, dotted, triplet };
enum class VelocityPreset { square, linear, sf2Concave };
enum class CrossfadeCurve { linearDb, linearGain, equalPower };
enum class CrossfadeSource { velocity, cc, macro };
enum class KeySwitchMode { last, down, up, previous };
enum class RoundRobinMode { cycle, random };
enum class ReleaseVelocity { noteOn, release };

/** When a group plays: at the note-on (`first` and `legato` add the note-context rule), or at its release. */
enum class Trigger { attack, release, first, legato };

enum class FlexType { rhythmic, tonal };
enum class FlexMode { keepSpeed, followTempo };
enum class TempoSource { acid, grid, loopLength, manual };

/**
    What a reader did not recognise, kept and written back verbatim (../../formats/NOTES.md,
    Compatibility): unknown keys, and known keys whose value was of the wrong type or an unknown
    enumeration value. `within` is the path of the sub-object, relative to the struct that owns the
    bag ("" the object itself, "loop", "offsets.env1", "rules.cc.0"); `json` is the value as compact
    JSON text, its numbers as written. A known key's entry stands in for its field while the field
    keeps its default.
*/
struct UnknownProperty
{
    juce::String within, key, json;

    bool operator== (const UnknownProperty&) const = default;
};

struct UnknownProperties
{
    /** In document order. Change it through set and erase: the lookup index notices a different count or a moved entry, not a renamed one. */
    std::vector<UnknownProperty> items;

    bool isEmpty() const noexcept { return items.empty(); }

    const UnknownProperty* find (const juce::String& within, const juce::String& key) const
    {
        const auto at = position (within, key);
        return at < items.size() ? &items[at] : nullptr;
    }

    /** Adds the property, or replaces the value of one with the same path and key (a later duplicate key wins). */
    void set (const juce::String& within, const juce::String& key, const juce::String& json)
    {
        if (const auto at = position (within, key); at < items.size())
        {
            items[at].json = json;
            return;
        }

        index.emplace (std::make_pair (within, key), items.size());
        items.push_back ({ within, key, json });
    }

    /** Drops the property: a later valid value of a known key replaces the one that stood in for it. */
    void erase (const juce::String& within, const juce::String& key)
    {
        const auto at = position (within, key);
        if (at >= items.size())
            return;

        // A stand-in is usually the last entry: only the entries after it move.
        index.erase (std::make_pair (within, key));
        items.erase (items.begin() + (std::ptrdiff_t) at);

        for (auto i = at; i < items.size(); ++i)
            index[std::make_pair (items[i].within, items[i].key)] = i;
    }

    bool operator== (const UnknownProperties& other) const { return items == other.items; }

private:
    // Without it a hostile document of 100,000 unknown keys takes 20 s to read (../../formats/NOTES.md, Implementation (M1)).
    mutable std::map<std::pair<juce::String, juce::String>, size_t> index;

    size_t position (const juce::String& within, const juce::String& key) const
    {
        for (int attempt = 0; attempt < 2; ++attempt)
        {
            if (index.size() != items.size())
                reindex();

            const auto it = index.find (std::make_pair (within, key));
            if (it == index.end())
                return items.size();

            if (it->second < items.size() && items[it->second].within == within && items[it->second].key == key)
                return it->second;

            index.clear();
        }

        return items.size();
    }

    void reindex() const
    {
        index.clear();
        for (size_t i = 0; i < items.size(); ++i)
            index.emplace (std::make_pair (items[i].within, items[i].key), i);
    }
};

//==============================================================================
/** A note value for synced rates: `"1/8T"` is {eighth, triplet}. */
struct NoteValue
{
    SyncDivision division = SyncDivision::quarter;
    SyncFeel feel = SyncFeel::straight;

    /** Its length in quarter notes. */
    double beats() const noexcept
    {
        static constexpr double straight[] { 32.0, 16.0, 8.0, 4.0, 2.0, 1.0, 0.5, 0.25, 0.125, 0.0625 };
        const auto b = straight[(int) division];
        return feel == SyncFeel::dotted ? b * 1.5 : feel == SyncFeel::triplet ? b * 2.0 / 3.0 : b;
    }

    bool operator== (const NoteValue&) const = default;
};

/** Breakpoints (x, y), linear between points; empty means the preset. */
using Breakpoints = std::vector<std::pair<float, float>>;

/** Additive offsets of a group or a zone, in each value's own unit (NOTES.md, Offsets). */
struct Offsets
{
    std::array<float, numFilters> cutoff {};                        // semitones, ±120
    std::array<float, numFilters> resonance {};                     // ±1
    float drive = 0.0f;                                             // ±1
    std::array<std::array<float, 5>, numEnvelopes> envTime {};      // s, ±20: delay, attack, hold, decay, release
    std::array<float, numEnvelopes> envSustain {};                  // ±1

    bool isZero() const noexcept
    {
        auto zero = [] (const auto& values)
        {
            for (auto x : values)
                if (! juce::exactlyEqual (x, 0.0f))
                    return false;

            return true;
        };

        if (! zero (cutoff) || ! zero (resonance) || ! juce::exactlyEqual (drive, 0.0f) || ! zero (envSustain))
            return false;

        for (const auto& e : envTime)
            if (! zero (e))
                return false;

        return true;
    }

    bool operator== (const Offsets&) const = default;
};

//==============================================================================
struct FilterSettings
{
    FilterMode mode = FilterMode::off;
    bool slope24 = false;           // ignored by the ladder, a 24 dB low-pass
    float keyTrack = 0.0f;          // 0…2: 1 follows the key 1:1 about keyCenter
    int keyCenter = 60;
    // cutoff (Hz) and resonance (0…1) are the host parameters: Globals and HostParameters
    bool operator== (const FilterSettings&) const = default;
};

/** A DAHDSR (NOTES.md, Envelopes): times in s, levels linear, curves −1…+1 (κ = c·ln 1001). */
struct EnvelopeSettings
{
    float delay = 0.0f, attack = 0.0f, hold = 0.0f, decay = 0.5f, sustain = 0.0f, release = 0.15f;
    float attackCurve = 0.0f, decayCurve = 1.0f, releaseCurve = 1.0f;
    float velocity = 0.0f;          // sensitivity 0…1
    bool operator== (const EnvelopeSettings&) const = default;
};

struct LfoSettings
{
    LfoShape shape = LfoShape::sine;
    float rateHz = 5.0f;            // 0.01…100, free running
    bool sync = false;
    NoteValue syncRate;
    bool poly = true;               // one per voice; false: one for the instrument
    float delay = 0.0f, fade = 0.0f;    // s, 0…10
    float phase = 0.0f;             // 0…1 of a cycle
    bool randomPhase = false;
    bool operator== (const LfoSettings&) const = default;
};

struct VelocityCurve
{
    VelocityPreset preset = VelocityPreset::square;
    Breakpoints points;             // velocity 1…127 → linear gain; non-empty overrides the preset
    bool operator== (const VelocityCurve&) const = default;
};

struct KeySwitchRange
{
    int lo = 0, hi = 0;
    int defaultKey = 0;             // the switch in force after loading when none was latched
    std::optional<int> latched;     // the switch latched when the instrument was saved (NOTES.md, Instrument)

    /** The switch in force after loading: the latched one, else the default. */
    int loadedKey() const noexcept { return latched.has_value() && *latched >= lo && *latched <= hi ? *latched : defaultKey; }

    /** The same keys and default; the latch aside. */
    bool sameKeys (const KeySwitchRange& o) const noexcept { return lo == o.lo && hi == o.hi && defaultKey == o.defaultKey; }

    bool operator== (const KeySwitchRange&) const = default;
};

/** The instrument-level voice: the `.agate` `voice` object (../../formats/NOTES.md, Voice). */
struct VoiceSettings
{
    std::array<FilterSettings, numFilters> filters {};
    FilterRouting routing = FilterRouting::serial;
    float blend = 1.0f;
    float drive = 0.0f;             // 0 skips the stage

    /** ENV 1 is the amplitude; its attack, decay, sustain and release are the host parameters, so those four fields of env[0] are not read. */
    std::array<EnvelopeSettings, numEnvelopes> env { ampEnvelopeDefaults(), {}, {} };
    std::array<LfoSettings, numLfos> lfo {};

    VelocityCurve velocityCurve;
    int polyphony = 64;             // 1…256
    int flexPolyphony = 16;         // 1…64 (M2)
    GlideMode glideMode = GlideMode::time;
    int bendUp = 2, bendDown = 2;   // semitones, 0…96
    MpeMode mpe = MpeMode::off;     // an incoming RPN 6 overrides it for the session
    int mpeBend = 48;               // semitones, 0…96
    int articulationCc = -1;        // −1 none, 0…127
    bool volumeCcs = true;          // CC 7, 10, 11
    std::uint32_t seed = 0x41474154u;   // ≠ 0
    std::optional<KeySwitchRange> keySwitch;

    UnknownProperties unknown;

    static EnvelopeSettings ampEnvelopeDefaults() noexcept
    {
        EnvelopeSettings e;
        e.sustain = 1.0f;
        e.velocity = 1.0f;
        return e;
    }

    bool operator== (const VoiceSettings&) const = default;
};

//==============================================================================
/** The host parameters that belong to the instrument (all but Quality), in the parameters' own units (../../plugin/NOTES.md, Parameters). */
struct Globals
{
    float volume = 0.0f;                    // dB, −60…+12
    float pan = 0.0f;                       // −100…+100
    float tune = 0.0f;                      // semitones, ±24
    float glide = 0.0f;                     // ms, 0…5000
    VoiceMode polyMode = VoiceMode::poly;
    std::array<float, numMacros> macros {}; // %, 0…100
    std::array<float, numFilters> filterCutoff { 20000.0f, 20000.0f };     // Hz
    std::array<float, numFilters> filterResonance {};                     // %
    float ampAttack = 0.0f, ampDecay = 500.0f, ampRelease = 150.0f;       // ms
    float ampSustain = 100.0f;              // %
    bool operator== (const Globals&) const = default;
};

//==============================================================================
struct Fingerprint
{
    std::int64_t size = -1;                 // bytes; −1 unknown
    std::uint64_t xxh64 = 0;                // over the first and the last 64 KiB, seed 0

    bool known() const noexcept { return size >= 0; }
    bool operator== (const Fingerprint&) const = default;
};

/** Where the audio sits when it is not a plain file (`path` then names the container). */
struct SampleContainer
{
    enum class Type { none, zip, sf2 };

    Type type = Type::none;
    juce::String entry;                     // zip
    int index = -1, pair = -1;              // sf2: the sample header, and the right side of a stereo pair
    juce::String sampleName;                // sf2
    bool operator== (const SampleContainer&) const = default;
};

/** The file information cached in the document, shown while the file is missing. */
struct SampleInfo
{
    std::int64_t frames = 0;
    double rate = 0.0;
    int channels = 0;
    int bits = 0;
    juce::String format;
    bool operator== (const SampleInfo&) const = default;
};

/** One entry of the sample table: every audio source the zones use, once. */
struct SampleRef
{
    juce::String id;                        // "s" + 8 hex digits
    juce::String name;
    juce::String path;                      // relative, `/`-separated, from the document's folder
    juce::String absolutePath;              // native, at the last save
    Fingerprint fingerprint;
    SampleContainer container;
    std::optional<SampleInfo> info;

    Handle handle = noHandle;               // run time
    UnknownProperties unknown;
    bool operator== (const SampleRef&) const = default;
};

//==============================================================================
struct RoundRobinRule
{
    juce::String chain;                     // shared by the chain's groups
    int position = 1;                       // 1…length; several groups may share one
    int length = 1;
    RoundRobinMode mode = RoundRobinMode::cycle;
    bool operator== (const RoundRobinRule&) const = default;
};

struct KeySwitchRule { int lo = 0, hi = 0; KeySwitchMode mode = KeySwitchMode::last; bool operator== (const KeySwitchRule&) const = default; };
struct CcRule { int cc = 0, lo = 0, hi = 127; bool operator== (const CcRule&) const = default; };
struct IntRange { int lo = 0, hi = 127; bool operator== (const IntRange&) const = default; };
struct FloatRange { float lo = 0.0f, hi = 1.0f; bool operator== (const FloatRange&) const = default; };

/** A group's selection rules, all optional, combined with AND (NOTES.md, Selection rules). */
struct Rules
{
    std::optional<KeySwitchRule> keySwitch;
    std::vector<CcRule> cc;                 // up to maxCcRules
    std::optional<IntRange> articulation;   // 0…127
    std::optional<IntRange> channel;        // 1…16
    std::optional<FloatRange> bend;         // −1…+1, normalised
    std::optional<FloatRange> tempo;        // BPM
    std::optional<RoundRobinRule> roundRobin;
    Trigger trigger = Trigger::attack;
    bool releaseIgnoresSustain = false;
    float releaseDecay = 0.0f;              // dB per second held, 0…96
    ReleaseVelocity releaseVelocity = ReleaseVelocity::noteOn;
    bool operator== (const Rules&) const = default;
};

struct Choke
{
    int chokeClass = 0;                     // 0 none, 1…32
    std::uint32_t chokedBy = 0;             // bit c − 1 set: class c stops this group's voices
    float fade = 0.006f;                    // s, 0.002…0.5
    bool fadeIsRelease = false;             // the stopped voice enters its release instead

    bool isChokedBy (int c) const noexcept { return c >= 1 && c <= maxChokeClasses && ((chokedBy >> (c - 1)) & 1u) != 0; }
    bool operator== (const Choke&) const = default;
};

//==============================================================================
struct LoopSettings
{
    LoopMode mode = LoopMode::off;
    std::int64_t start = 0, end = endOfSample;     // [start, end), file frames
    std::int64_t crossfade = 0;                     // frames
    LoopCrossfadeShape crossfadeShape = LoopCrossfadeShape::equalGain;
    float crossfadeR = 1.0f;                        // −0.5…1, for correlated
    bool playToEndOnRelease = false;
    bool operator== (const LoopSettings&) const = default;
};

struct FlexSettings
{
    bool enabled = false;
    FlexType type = FlexType::rhythmic;
    FlexMode mode = FlexMode::keepSpeed;
    float speed = 1.0f;                     // ½×, 1×, 2×
    double tempo = 120.0;                   // the recorded BPM
    TempoSource tempoSource = TempoSource::manual;
    double beats = 0.0;                     // for loopLength
    juce::String renderedSampleId;          // written by Render Flex; empty: none
    std::int64_t renderedLength = 0;        // the rendered file's frames up to the zone's end, before the stretcher's tail

    UnknownProperties unknown;
    bool operator== (const FlexSettings&) const = default;
};

/** One audio file region and how it maps (NOTES.md, Zone). */
struct Zone
{
    juce::String id;                        // "z" + 8 hex digits
    juce::String name;
    juce::String sampleId;                  // empty: the sample was removed

    int rootKey = 60;
    float fineTune = 0.0f;                  // cents, ±100
    int keyLo = 0, keyHi = 127;
    int velLo = 1, velHi = 127;
    int keyFadeIn = 0, keyFadeOut = 0;      // widths in keys inside the range (NOTES.md, Crossfades)
    int velFadeIn = 0, velFadeOut = 0;      // widths in velocity steps, or in the group's CC or macro steps
    float levelDb = 0.0f;                   // −96…+24
    float pan = 0.0f;                       // −1…+1
    float keyScaleDbPerOct = 0.0f;          // about rootKey
    float pitchTracking = 1.0f;             // 0…2
    bool reverse = false;
    bool oneShot = false;

    std::int64_t start = 0, end = endOfSample;     // [start, end), file frames
    std::int64_t fadeIn = 0, fadeOut = 0;           // frames
    std::int64_t anchor = 0;                        // in [start, end): the beat point under Follow tempo
    LoopSettings loop;

    int output = -1;                        // −1 the group's, else 0 Main, 1…8 Out 2…Out 9
    int rrPosition = 0, rrLength = 0;       // 0 none, else 1…16: round robin among the group's zones
    float randomLo = 0.0f, randomHi = 1.0f; // plays when the note's draw is in [lo, hi)
    Offsets offsets;

    std::optional<FlexSettings> flex;       // M2
    std::optional<int> slice;               // index in a Quick slice set

    Handle handle = noHandle;               // run time
    bool missing = false;                   // run time: its sample did not resolve; never written
    UnknownProperties unknown;
    bool operator== (const Zone&) const = default;
};

/** Zones and the rules that decide whether they play (NOTES.md, Group). */
struct Group
{
    juce::String id;                        // "g" + 8 hex digits
    juce::String name;
    int tint = 0;

    float levelDb = 0.0f;                   // −96…+12
    float pan = 0.0f;
    int output = 0;                         // 0 Main, 1…8 Out 2…Out 9
    bool mute = false, solo = false;

    CrossfadeCurve crossfadeCurve = CrossfadeCurve::equalPower;
    CrossfadeSource crossfadeSource = CrossfadeSource::velocity;
    int crossfadeNumber = 0;                // the CC 0…127, or the macro 1…8

    Rules rules;
    int voiceLimit = 0;                     // 0 none, 1…256
    int notePolyphony = 0;                  // 0 unlimited, 1…16
    bool noteSelfMask = true;
    Choke choke;
    Offsets offsets;

    std::vector<Zone> zones;

    Handle handle = noHandle;               // run time
    UnknownProperties unknown;
    bool operator== (const Group&) const = default;
};

//==============================================================================
/** One mod-matrix slot (NOTES.md, Mod matrix): m = (via ? lerp (amountAtViaMin, amount, v'') : amount)·s'. */
struct MatrixSlot
{
    struct Source
    {
        ModSource source = ModSource::none;
        int number = 0;                     // the CC 0…127, or the macro 1…8
        bool invert = false;
        CurvePreset curve = CurvePreset::linear;
        Breakpoints points;                 // non-empty overrides the preset; x on 0…127 (MIDI) or −1…+1 (bipolar)
        bool operator== (const Source&) const = default;
    };

    struct Via
    {
        ModSource source = ModSource::none;
        int number = 0;
        bool invert = false;
        bool operator== (const Via&) const = default;
    };

    juce::String id;                        // "m" + 8 hex digits
    bool bypass = false;
    juce::String scopeGroupId;              // empty: every voice
    Source source;
    Via via;
    ModTarget target = ModTarget::none;
    float amount = 0.0f;                    // in the target's unit at a source value of 1
    float amountAtViaMin = 0.0f;

    Handle handle = noHandle;               // run time
    UnknownProperties unknown;
    bool operator== (const MatrixSlot&) const = default;
};

//==============================================================================
enum class QuickMode { classic, oneShot, slice, record };
enum class SliceMethod { transient, beat, equal, manual };
enum class SliceKeyMode { chromatic, white, black };
enum class SlicePlayMode { gate, toEnd };
enum class RecordStart { now, threshold };

/** The Quick page's own settings; its playback is the group's zones (../../formats/NOTES.md, Quick and slices). */
struct QuickSettings
{
    struct Slice
    {
        SliceMethod method = SliceMethod::transient;
        float sensitivity = 0.5f;
        int divisions = 16;
        NoteValue beatDivision { SyncDivision::sixteenth, SyncFeel::straight };
        int startKey = 36;
        SliceKeyMode keyMode = SliceKeyMode::chromatic;
        SlicePlayMode playMode = SlicePlayMode::gate;
        float fadeIn = 0.001f, fadeOut = 0.005f;    // s, written into each slice zone in frames
        bool operator== (const Slice&) const = default;
    };

    struct Record
    {
        RecordStart start = RecordStart::now;
        float thresholdDb = -40.0f;
        float maxSeconds = 60.0f;
        bool operator== (const Record&) const = default;
    };

    QuickMode mode = QuickMode::classic;
    Slice slice;
    Record record;
    UnknownProperties unknown;
    bool operator== (const QuickSettings&) const = default;
};

enum class UiView { quick, map, wave, mod };
enum class UiScope { instrument, group, zone };
enum class SidebarMode { groups, browser };

/** The UI state that belongs to the instrument (../../formats/NOTES.md, UI state). */
struct InstrumentUi
{
    UiView view = UiView::map;
    UiScope scope = UiScope::instrument;
    juce::String scopeId;
    std::vector<juce::String> selectedGroups, selectedZones;
    int mapKeyLo = 0, mapKeyHi = 127;
    float mapVelocityZoom = 1.0f;
    juce::String waveZoneId;
    std::int64_t waveStart = 0, waveEnd = 0;
    juce::String modSlotId;
    SidebarMode sidebar = SidebarMode::groups;
    bool sidebarOpen = true;
    UnknownProperties unknown;
    bool operator== (const InstrumentUi&) const = default;
};

struct Licence
{
    juce::String spdx, attribution, url;
    bool operator== (const Licence&) const = default;
};

struct ImportedFrom
{
    juce::String format, path, date;
    Fingerprint fingerprint;
    bool operator== (const ImportedFrom&) const = default;
};

struct Meta
{
    juce::String name { "Untitled" };
    juce::String author, description, category;
    std::vector<juce::String> keywords;
    std::optional<Licence> licence;
    juce::String generatorName, generatorVersion;
    std::optional<ImportedFrom> importedFrom;
    UnknownProperties unknown;
    bool operator== (const Meta&) const = default;
};

//==============================================================================
/**
    The whole instrument. A new one (one empty group, the three default slots of NOTES.md, Mod
    matrix) is made by the instrument area's factory, since it draws IDs; a default-constructed
    Instrument has no groups and no slots.
*/
struct Instrument
{
    Meta meta;
    bool embedSamplesInSession = false;
    Globals globals;                        // read by the engine only through the host parameters
    VoiceSettings voice;
    std::vector<SampleRef> samples;
    std::vector<Group> groups;              // display and selection order
    std::vector<MatrixSlot> matrix;         // ≤ 24, display order
    std::array<juce::String, numMacros> macroNames { "Macro 1", "Macro 2", "Macro 3", "Macro 4",
                                                     "Macro 5", "Macro 6", "Macro 7", "Macro 8" };
    std::optional<QuickSettings> quick;
    InstrumentUi ui;
    UnknownProperties extensions;           // the `extensions` object's members, preserved verbatim
    UnknownProperties unknown;

    const SampleRef* findSample (const juce::String& sampleId) const noexcept
    {
        for (const auto& s : samples)
            if (s.id == sampleId)
                return &s;
        return nullptr;
    }

    const Group* findGroup (const juce::String& groupId) const noexcept
    {
        for (const auto& g : groups)
            if (g.id == groupId)
                return &g;
        return nullptr;
    }

    int groupIndex (const juce::String& groupId) const noexcept
    {
        for (size_t i = 0; i < groups.size(); ++i)
            if (groups[i].id == groupId)
                return (int) i;
        return -1;
    }

    bool operator== (const Instrument&) const = default;
};

} // namespace agate::engine
