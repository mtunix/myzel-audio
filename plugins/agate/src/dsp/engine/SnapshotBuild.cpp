#include "dsp/engine/SnapshotBuild.h"

#include "dsp/engine/Selection.h"
#include "dsp/flex/Flex.h"

#include <algorithm>
#include <unordered_map>
#include <unordered_set>

namespace agate::engine
{

namespace
{
    Offsets operator+ (const Offsets& a, const Offsets& b) noexcept
    {
        Offsets o;
        for (size_t f = 0; f < (size_t) numFilters; ++f)
        {
            o.cutoff[f] = a.cutoff[f] + b.cutoff[f];
            o.resonance[f] = a.resonance[f] + b.resonance[f];
        }

        o.drive = a.drive + b.drive;

        for (size_t e = 0; e < (size_t) numEnvelopes; ++e)
        {
            for (size_t s = 0; s < 5; ++s)
                o.envTime[e][s] = a.envTime[e][s] + b.envTime[e][s];

            o.envSustain[e] = a.envSustain[e] + b.envSustain[e];
        }

        return o;
    }

    int outputBus (int output) noexcept { return std::clamp (output, 0, numOutputBuses - 1); }

    /** The zone's frames against its file; false when nothing is left to play. */
    bool resolveRegion (const Zone& z, const stream::SampleData& data, player::PlayRegion& r) noexcept
    {
        const auto frames = data.frames;
        r.end = z.end < 0 ? frames : std::min (z.end, frames);
        r.start = std::clamp<std::int64_t> (z.start, 0, std::max<std::int64_t> (r.end, 0));

        if (r.start >= r.end)
            return false;

        const auto length = r.end - r.start;
        r.fadeIn = std::clamp<std::int64_t> (z.fadeIn, 0, length);
        r.fadeOut = std::clamp<std::int64_t> (z.fadeOut, 0, length);
        r.reverse = z.reverse;
        r.playToEnd = z.loop.playToEndOnRelease;

        auto& loop = r.loop;
        loop.mode = z.oneShot ? LoopMode::off : z.loop.mode;

        if (loop.mode != LoopMode::off)
        {
            loop.start = std::clamp (z.loop.start, r.start, r.end - 1);
            loop.end = z.loop.end < 0 ? r.end : std::clamp (z.loop.end, loop.start + 1, r.end);
            loop.crossfade = std::clamp<std::int64_t> (z.loop.crossfade, 0, std::min (loop.end - loop.start, loop.start - r.start));
            loop.shape = z.loop.crossfadeShape;
            loop.correlation = std::clamp (z.loop.crossfadeR, -0.5f, 1.0f);
        }
        else
        {
            loop = {};
        }

        return true;
    }

    double zoneTempo (const FlexSettings& f, const player::PlayRegion& r, double fileRate) noexcept
    {
        return flexZoneTempo (f, r.loop.mode != LoopMode::off ? r.loop.end - r.loop.start : r.end - r.start, fileRate);
    }

    /**
        A rendered Flex zone plays its rendered file as plain audio (../flex/NOTES.md, Render Flex): the
        file is the zone's [start, end) stretched, so its points scale by the files' length ratio.
    */
    bool resolveRendered (const Zone& z, const stream::SampleData& rendered, const stream::SampleData* original, player::PlayRegion& r) noexcept
    {
        const auto end = original != nullptr ? (z.end < 0 ? original->frames : std::min (z.end, original->frames)) : z.end;
        const auto start = std::max<std::int64_t> (0, z.start);
        if (rendered.frames <= 0 || end <= start)
            return false;

        // The file is the stretched zone and then the stretcher's tail: points scale by the zone's own part
        // (flex NOTES, Render Flex). A fade-out or a reverse zone ends where the zone ended; otherwise the tail plays, as live.
        const auto stretched = z.flex->renderedLength > 0 ? std::min (z.flex->renderedLength, rendered.frames) : rendered.frames;
        const auto k = (double) stretched / (double) (end - start);
        auto scaled = [k, start] (std::int64_t frame) { return (std::int64_t) std::llround ((double) (frame - start) * k); };

        r = {};
        r.start = 0;
        r.end = z.fadeOut > 0 || z.reverse ? stretched : rendered.frames;
        r.fadeIn = std::clamp<std::int64_t> (std::llround ((double) z.fadeIn * k), 0, r.end);
        r.fadeOut = std::clamp<std::int64_t> (std::llround ((double) z.fadeOut * k), 0, r.end);
        r.reverse = z.reverse;
        r.playToEnd = z.loop.playToEndOnRelease;

        if (! z.oneShot && z.loop.mode != LoopMode::off)
        {
            auto& loop = r.loop;
            loop.mode = z.loop.mode;
            loop.start = std::clamp<std::int64_t> (scaled (z.loop.start), 0, r.end - 1);
            loop.end = z.loop.end < 0 ? stretched : std::clamp<std::int64_t> (scaled (z.loop.end), loop.start + 1, r.end);
            loop.crossfade = std::clamp<std::int64_t> (std::llround ((double) z.loop.crossfade * k), 0, std::min (loop.end - loop.start, loop.start));
            loop.shape = z.loop.crossfadeShape;
            loop.correlation = std::clamp (z.loop.crossfadeR, -0.5f, 1.0f);
        }
        return true;
    }

    std::uint64_t fnv1a (std::uint64_t h, const juce::String& s) noexcept
    {
        for (auto p = s.toRawUTF8(); *p != 0; ++p)
            h = (h ^ (std::uint8_t) *p) * 0x100000001b3ull;

        return (h ^ 0xffu) * 0x100000001b3ull;
    }
} // namespace

double flexZoneTempo (const FlexSettings& f, std::int64_t frames, double fileRate) noexcept
{
    if (f.tempoSource == TempoSource::loopLength && f.beats > 0.0 && fileRate > 0.0 && frames > 0)
        return std::clamp (60.0 * f.beats * fileRate / (double) frames, 1.0, 999.0);
    return std::clamp (f.tempo, 1.0, 999.0);
}

std::unique_ptr<EngineSnapshot> buildEngineSnapshot (const Instrument& instrument, std::span<const ResolvedSample> samples,
                                                     const voice::VoiceFactory& voices, stream::StreamPort* stream,
                                                     flex::Factory* flex, std::shared_ptr<flex::Pool> previousFlex)
{
    auto s = std::make_unique<EngineSnapshot>();

    s->voice = instrument.voice;
    s->voice.polyphony = std::clamp (s->voice.polyphony, 1, maxPolyphony);
    s->voice.bendUp = std::clamp (s->voice.bendUp, 0, 96);
    s->voice.bendDown = std::clamp (s->voice.bendDown, 0, 96);
    s->voice.mpeBend = std::clamp (s->voice.mpeBend, 0, 96);
    s->voice.flexPolyphony = std::clamp (s->voice.flexPolyphony, 1, 64);
    if (s->voice.seed == 0)
        s->voice.seed = 0x41474154u;

    s->velocityCurve = velocityCurveTable (s->voice.velocityCurve);

    std::unordered_map<juce::String, int> sampleIndex;
    s->samples.reserve (samples.size());
    for (const auto& r : samples)
    {
        sampleIndex.emplace (r.id, (int) s->samples.size());
        s->samples.push_back (r.data);
    }

    const auto groupCount = std::min<size_t> (instrument.groups.size(), (size_t) maxGroups);
    const auto anySolo = std::any_of (instrument.groups.begin(), instrument.groups.begin() + (std::ptrdiff_t) groupCount,
                                      [] (const Group& g) { return g.solo; });

    std::unordered_map<juce::String, int> chainIndex;
    std::vector<juce::String> chainNames;
    bool streams = false;
    double highestStreamingRate = 0.0;
    std::vector<flex::Config> flexConfigs;
    std::vector<juce::String> groupIds;

    for (size_t gi = 0; gi < groupCount; ++gi)
    {
        const auto& g = instrument.groups[gi];
        SnapshotGroup sg;
        sg.handle = g.handle;
        sg.gain = gainOfDb (std::min (g.levelDb, 12.0f));
        sg.pan = std::clamp (g.pan, -1.0f, 1.0f);
        sg.output = outputBus (g.output);
        sg.audible = ! g.mute && (! anySolo || g.solo);
        sg.crossfadeCurve = g.crossfadeCurve;
        sg.crossfadeSource = g.crossfadeSource;
        sg.crossfadeNumber = g.crossfadeNumber;
        sg.rules = g.rules;
        if (sg.rules.cc.size() > (size_t) maxCcRules)
            sg.rules.cc.resize ((size_t) maxCcRules);
        sg.voiceLimit = std::clamp (g.voiceLimit, 0, maxPolyphony);
        sg.notePolyphony = std::clamp (g.notePolyphony, 0, 16);
        sg.noteSelfMask = g.noteSelfMask;
        sg.choke = g.choke;
        sg.choke.fade = std::clamp (sg.choke.fade, 0.002f, 0.5f);
        s->hasReleaseGroups = s->hasReleaseGroups || g.rules.trigger == Trigger::release;

        if (const auto& rr = g.rules.roundRobin)
        {
            auto [it, added] = chainIndex.emplace (rr->chain, (int) s->chains.size());
            if (added)
            {
                s->chains.push_back ({ 1, rr->mode });
                chainNames.push_back (rr->chain);
            }

            auto& chain = s->chains[(size_t) it->second];
            chain.length = std::clamp (std::max (chain.length, rr->length), 1, maxRoundRobinLength);
            sg.roundRobinChain = it->second;
            sg.rules.roundRobin->position = std::clamp (rr->position, 1, maxRoundRobinLength);
        }

        sg.firstZone = (int) s->zones.size();

        for (const auto& z : g.zones)
        {
            SnapshotZone sz;
            sz.handle = z.handle;
            sz.group = (int) gi;
            sz.rootKey = std::clamp (z.rootKey, 0, 127);
            sz.fineTune = std::clamp (z.fineTune, -100.0f, 100.0f);
            sz.keyLo = std::clamp (z.keyLo, 0, 127);
            sz.keyHi = std::clamp (z.keyHi, sz.keyLo, 127);
            sz.velLo = std::clamp (z.velLo, 1, 127);
            sz.velHi = std::clamp (z.velHi, sz.velLo, 127);
            sz.keyFadeIn = std::clamp (z.keyFadeIn, 0, 127);
            sz.keyFadeOut = std::clamp (z.keyFadeOut, 0, 127);
            sz.velFadeIn = std::clamp (z.velFadeIn, 0, 127);
            sz.velFadeOut = std::clamp (z.velFadeOut, 0, 127);
            sz.gain = gainOfDb (std::min (z.levelDb, 24.0f));
            sz.pan = std::clamp (z.pan, -1.0f, 1.0f);
            sz.keyScaleDbPerOct = std::clamp (z.keyScaleDbPerOct, -12.0f, 12.0f);
            sz.pitchTracking = std::clamp (z.pitchTracking, 0.0f, 2.0f);
            sz.oneShot = z.oneShot;
            sz.output = z.output < 0 ? sg.output : outputBus (z.output);
            sz.rrPosition = std::clamp (z.rrPosition, 0, maxRoundRobinLength);
            sz.rrLength = std::clamp (z.rrLength, 0, maxRoundRobinLength);
            if (sz.rrPosition > 0 && sz.rrLength < sz.rrPosition)
                sz.rrLength = sz.rrPosition;
            sz.randomLo = std::clamp (z.randomLo, 0.0f, 1.0f);
            sz.randomHi = std::clamp (z.randomHi, sz.randomLo, 1.0f);
            sz.offsets = g.offsets + z.offsets;

            if (auto it = sampleIndex.find (z.sampleId); it != sampleIndex.end())
                // A version still loading is silent here; the store's onReady rebuilds the snapshot (../stream/NOTES.md).
                if (const auto& data = s->samples[(size_t) it->second]; data != nullptr && data->isReady() && resolveRegion (z, *data, sz.region))
                {
                    sz.sample = it->second;
                    sz.fileId = data->fileId;

                    // At a rate the stretcher cannot work at, the zone plays without Flex; the editor says so.
                    if (z.flex.has_value() && z.flex->enabled && flex::acceptsFileRate (data->fileRate))
                    {
                        sz.flex.on = true;
                        sz.flex.type = z.flex->type;
                        sz.flex.followTempo = z.flex->mode == FlexMode::followTempo;
                        sz.flex.speed = std::clamp (z.flex->speed, 0.25f, 4.0f);
                        sz.flex.tempo = zoneTempo (*z.flex, sz.region, data->fileRate);
                    }
                }

            // Render Flex's file, when it resolved, replaces the zone's sample and its Flex.
            if (z.flex.has_value() && z.flex->enabled && z.flex->renderedSampleId.isNotEmpty())
                if (auto it = sampleIndex.find (z.flex->renderedSampleId); it != sampleIndex.end())
                    if (const auto& rendered = s->samples[(size_t) it->second]; rendered != nullptr && rendered->isReady())
                    {
                        const auto* original = sz.sample >= 0 ? s->samples[(size_t) sz.sample].get() : nullptr;
                        if (resolveRendered (z, *rendered, original, sz.region))
                        {
                            sz.sample = it->second;
                            sz.fileId = rendered->fileId;
                            sz.flex = {};
                        }
                    }

            if (sz.sample >= 0)
            {
                const auto& data = s->samples[(size_t) sz.sample];
                if (! data->wholeFile)
                {
                    streams = true;
                    highestStreamingRate = std::max (highestStreamingRate, data->fileRate);
                }

                if (sz.flex.on)
                {
                    const flex::Config c { sz.flex.type, std::clamp (data->channels, 1, 2), data->fileRate };
                    if (std::find (flexConfigs.begin(), flexConfigs.end(), c) == flexConfigs.end())
                        flexConfigs.push_back (c);
                }
            }

            s->zones.push_back (sz);
        }

        sg.numZones = (int) s->zones.size() - sg.firstZone;
        s->groups.push_back (sg);
        groupIds.push_back (g.id);
    }

    s->numRoundRobinChains = (int) s->chains.size();

    // Names in order, lengths and modes: a change to any resets the counters at the swap (NOTES.md, Implementation).
    std::uint64_t signature = 0xcbf29ce484222325ull;
    for (size_t c = 0; c < s->chains.size(); ++c)
        signature = fnv1a (signature, chainNames[c] + "|" + juce::String (s->chains[c].length) + "|" + juce::String ((int) s->chains[c].mode));
    s->chainSignature = signature;

    for (int key = 0; key < numKeys; ++key)
    {
        auto& kz = s->keyZones[(size_t) key];
        kz.first = (std::uint32_t) s->keyZoneIndices.size();
        for (size_t zi = 0; zi < s->zones.size(); ++zi)
            if (key >= s->zones[zi].keyLo && key <= s->zones[zi].keyHi)
                s->keyZoneIndices.push_back ((std::uint32_t) zi);
        kz.count = (std::uint32_t) s->keyZoneIndices.size() - kz.first;
    }

    for (size_t i = 0; i < s->zones.size(); ++i)
        s->zoneByHandle.emplace_back (s->zones[i].handle, (int) i);
    for (size_t i = 0; i < s->groups.size(); ++i)
        s->groupByHandle.emplace_back (s->groups[i].handle, (int) i);

    auto byHandle = [] (const auto& a, const auto& b) { return a.first < b.first; };
    std::sort (s->zoneByHandle.begin(), s->zoneByHandle.end(), byHandle);
    std::sort (s->groupByHandle.begin(), s->groupByHandle.end(), byHandle);

    s->matrix = voices.compileMatrix (instrument, groupIds);

    const auto numRings = s->voice.polyphony + overflowVoices + stream::spareRings;
    if (streams && stream != nullptr)
        s->rings = stream->makeRingPool (numRings, highestStreamingRate);

    std::unordered_set<const stream::SampleData*> counted;
    for (const auto& z : s->zones)
        if (z.sample >= 0)
            if (const auto* data = s->samples[(size_t) z.sample].get(); counted.insert (data).second)
                s->memoryBytes += data->residentBytes;

    if (s->rings != nullptr)
        s->memoryBytes += stream->memoryBytes (*s->rings);

    if (flex != nullptr && ! flexConfigs.empty())
        s->flexPool = flex->makePool (flexConfigs, s->voice.flexPolyphony + flex::overflowSlots, std::move (previousFlex));

    if (s->flexPool != nullptr)
        s->memoryBytes += s->flexPool->memoryBytes();

    return s;
}

} // namespace agate::engine
