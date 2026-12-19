#pragma once

#include "dsp/engine/Instrument.h"
#include "dsp/player/PlayRegion.h"
#include "dsp/stream/SampleData.h"

#include <juce_core/juce_core.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace agate::stream { class RingPool; }
namespace agate::voice { class CompiledMatrix; }
namespace agate::flex { class Pool; }

// The instrument as the audio thread sees it (NOTES.md, Snapshots): built on the message thread
// from the Instrument and the resolved samples, published atomically, never changed after, and
// deleted on the message thread once no voice refers to it. The engine area owns this layout and
// may add derived tables; the other areas read only `voice`, `matrix`, `samples`, `rings` and a
// zone's `region` (INTERFACES.md).

namespace agate::engine
{

/** A sample of the document resolved by the store; data null when it did not resolve (its zones are silent and marked). */
struct ResolvedSample
{
    juce::String id;
    std::shared_ptr<const stream::SampleData> data;
};

/** A zone's Flex, resolved (../flex/NOTES.md, Speed, Follow tempo). */
struct SnapshotFlex
{
    bool on = false;                        // enabled, its sample resolved, not rendered
    FlexType type = FlexType::rhythmic;
    bool followTempo = false;
    float speed = 1.0f;                     // the Speed control, ¼…4
    double tempo = 120.0;                   // the zone's own tempo, BPM, from its tempo source
};

struct SnapshotZone
{
    Handle handle = noHandle;
    int group = 0;                          // index into groups
    int sample = -1;                        // index into samples; −1: silent
    std::uint64_t fileId = 0;               // the SampleData's, for Edits during playback

    int rootKey = 60;
    float fineTune = 0.0f;                  // cents
    int keyLo = 0, keyHi = 127, velLo = 1, velHi = 127;
    int keyFadeIn = 0, keyFadeOut = 0, velFadeIn = 0, velFadeOut = 0;
    float gain = 1.0f;                      // the zone's level, linear (0 at −96 dB)
    float pan = 0.0f;
    float keyScaleDbPerOct = 0.0f;
    float pitchTracking = 1.0f;
    bool oneShot = false;
    player::PlayRegion region;              // resolved against the file: end never −1
    int output = 0;                         // 0…8: the zone's, else its group's
    int rrPosition = 0, rrLength = 0;
    float randomLo = 0.0f, randomHi = 1.0f;
    Offsets offsets;                        // the group's plus the zone's
    SnapshotFlex flex;
};

struct SnapshotGroup
{
    Handle handle = noHandle;
    float gain = 1.0f;                      // linear
    float pan = 0.0f;
    int output = 0;
    bool audible = true;                    // not muted, and soloed when any group is
    CrossfadeCurve crossfadeCurve = CrossfadeCurve::equalPower;
    CrossfadeSource crossfadeSource = CrossfadeSource::velocity;
    int crossfadeNumber = 0;
    Rules rules;
    int roundRobinChain = -1;               // index of the chain, −1 none
    int voiceLimit = 0, notePolyphony = 0;
    bool noteSelfMask = true;
    Choke choke;
    int firstZone = 0, numZones = 0;        // its zones in zones[]
};

/** A round-robin chain: the groups whose rule names it (NOTES.md, Round robin). */
struct RoundRobinChain
{
    int length = 1;                         // the longest length its groups give, 1…16
    RoundRobinMode mode = RoundRobinMode::cycle;    // its first group's
};

/** The zones whose key range holds one key: keyZoneIndices[first … first + count), in group order. */
struct KeyZones
{
    std::uint32_t first = 0, count = 0;
};

struct EngineSnapshot
{
    std::vector<SnapshotGroup> groups;
    std::vector<SnapshotZone> zones;        // by group, then the group's zone order
    std::array<KeyZones, numKeys> keyZones {};
    std::vector<std::uint32_t> keyZoneIndices;
    std::vector<std::pair<Handle, int>> zoneByHandle, groupByHandle;    // sorted by handle
    int numRoundRobinChains = 0;
    std::vector<RoundRobinChain> chains;
    std::uint64_t chainSignature = 0;       // the chains' names in order, lengths and modes: counters reset at a swap when it changes
    bool hasReleaseGroups = false;

    /** Set by the publisher: a swap to a new epoch latches the instrument's loaded key switch (NOTES.md, The latch across loads). */
    std::uint32_t keySwitchEpoch = 0;

    /**
        Set by the publisher: the CC values (0…127) a load starts from, as a CC message at the swap
        to a new loadEpoch (SFZ `set_ccN`; NOTES.md, The latch across loads). An edit never re-sends them.
    */
    std::uint32_t loadEpoch = 0;
    std::vector<std::pair<std::uint8_t, std::uint8_t>> initialCcs;

    VoiceSettings voice;
    std::array<float, numKeys> velocityCurve {};    // the instrument's amplitude curve per MIDI velocity, before ENV 1's sensitivity
    std::shared_ptr<const voice::CompiledMatrix> matrix;

    std::vector<std::shared_ptr<const stream::SampleData>> samples;     // owning; the audio thread reads the raw pointers
    std::shared_ptr<stream::RingPool> rings;                            // null when nothing streams
    std::shared_ptr<flex::Pool> flexPool;                               // null when no zone plays Flex
    std::int64_t memoryBytes = 0;

    /** Index of a zone or group by handle, −1 when absent; binary search, at a swap only. */
    int zoneIndex (Handle h) const noexcept { return find (zoneByHandle, h); }
    int groupIndex (Handle h) const noexcept { return find (groupByHandle, h); }

private:
    static int find (const std::vector<std::pair<Handle, int>>& map, Handle h) noexcept
    {
        auto it = std::lower_bound (map.begin(), map.end(), h, [] (const auto& e, Handle x) { return e.first < x; });
        return it != map.end() && it->first == h ? it->second : -1;
    }
};

} // namespace agate::engine
