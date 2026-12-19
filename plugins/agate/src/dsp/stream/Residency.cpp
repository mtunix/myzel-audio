#include "dsp/stream/Loader.h"
#include "dsp/stream/Stream.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace agate::stream
{

namespace
{
    using engine::ModTarget;

    constexpr double sampleStartReachSeconds = 20.0;
    constexpr double planRateWithoutInfo = 48000.0;

    /** The largest |amount| a slot on `target` can apply to a voice of `groupId` (NOTES.md, Resident regions). */
    float reachingAmount (const engine::Instrument& instrument, ModTarget target, const juce::String& groupId)
    {
        auto largest = 0.0f;
        for (const auto& slot : instrument.matrix)
        {
            if (slot.bypass || slot.target != target || slot.source.source == engine::ModSource::none)
                continue;

            // A scope whose group is gone bypasses the slot (../engine/NOTES.md, Mod matrix).
            if (slot.scopeGroupId.isNotEmpty() && (slot.scopeGroupId != groupId || instrument.findGroup (slot.scopeGroupId) == nullptr))
                continue;

            largest = std::max ({ largest, std::abs (slot.amount), std::abs (slot.amountAtViaMin) });
        }
        return largest;
    }

    /** Half of Bungee's largest input chunk at this rate (../flex/NOTES.md, Cost): 1 024 or 4 096 at 48 kHz, doubled per rate octave above. */
    std::int64_t flexHalfChunk (engine::FlexType type, double rate)
    {
        const auto base = type == engine::FlexType::tonal ? 4096 : 1024;
        return base * (ringFramesFor (rate) / ringFramesFor (48000.0));
    }

    std::int64_t storedBytes (const engine::SampleInfo& info)
    {
        return (info.frames + 2 * padFrames) * std::clamp (info.channels, 1, 2) * 2 * (std::int64_t) sizeof (float);
    }

    void addZone (std::vector<FrameRange>& out, const engine::Instrument& instrument, const engine::Group& group,
                  const engine::Zone& zone, std::int64_t frames, double rate, std::int64_t head)
    {
        const auto start = std::clamp<std::int64_t> (zone.start, 0, frames);
        const auto end = zone.end < 0 ? frames : std::clamp<std::int64_t> (zone.end, start, frames);
        if (end <= start)
            return;

        const auto first = out.size();
        auto add = [&] (std::int64_t a, std::int64_t b) { out.push_back ({ std::max (a, start), std::min (b, end) }); };

        const auto amount = std::min (1.0f, reachingAmount (instrument, ModTarget::sampleStart, group.id));
        const auto reach = (std::int64_t) std::ceil ((double) amount * (double) std::min<std::int64_t> (end - start, (std::int64_t) std::llround (sampleStartReachSeconds * rate)));

        if (zone.reverse)
            add (end - reach - head, end);
        else
            add (start, start + reach + head);

        if (zone.loop.mode != engine::LoopMode::off && ! zone.oneShot)
        {
            const auto ls = std::clamp<std::int64_t> (zone.loop.start, start, end);
            const auto le = zone.loop.end < 0 ? end : std::clamp<std::int64_t> (zone.loop.end, ls, end);
            const auto length = le - ls;
            if (length > 0)
            {
                const auto x = std::max<std::int64_t> (0, zone.loop.crossfade);
                const auto position = reachingAmount (instrument, ModTarget::loopPosition, group.id) > 0.0f;
                const auto stretch = reachingAmount (instrument, ModTarget::loopLength, group.id) > 0.0f;

                // Position moves the loop by up to one length; length scales it ×0.5…×2 about its start.
                auto lo = ls - x - (position ? length : 0);
                auto hi = position && stretch ? le + 2 * length : position ? le + length : stretch ? ls + 2 * length : le;

                // Play to end: the run-out after the release stays resident for one head, then streams.
                if (zone.loop.playToEndOnRelease)
                {
                    if (zone.reverse)
                        lo -= head;
                    else
                        hi += head;
                }

                add (lo, hi);
            }
        }

        if (zone.flex.has_value() && zone.flex->enabled)
        {
            const auto half = flexHalfChunk (zone.flex->type, rate);
            for (auto i = first; i < out.size(); ++i)
            {
                out[i].first = std::max (start, out[i].first - half);
                out[i].end = std::min (end, out[i].end + half);
            }
        }
    }

    /** The zone as it plays from its Render Flex file: points scaled as the snapshot scales them (../engine/SnapshotBuild.cpp). */
    std::optional<engine::Zone> renderedZone (const engine::Instrument& instrument, const engine::Zone& zone, std::int64_t renderedFrames)
    {
        const auto* original = instrument.findSample (zone.sampleId);
        if (original == nullptr || ! original->info.has_value() || original->info->frames <= 0 || renderedFrames <= 0)
            return std::nullopt;

        const auto start = std::max<std::int64_t> (0, zone.start);
        const auto end = zone.end < 0 ? original->info->frames : std::min (zone.end, original->info->frames);
        if (end <= start)
            return std::nullopt;

        const auto stretched = zone.flex->renderedLength > 0 ? std::min (zone.flex->renderedLength, renderedFrames) : renderedFrames;
        const auto k = (double) stretched / (double) (end - start);
        auto scaled = [k, start] (std::int64_t frame) { return (std::int64_t) std::llround ((double) (frame - start) * k); };

        auto r = zone;
        r.flex.reset();
        r.start = 0;
        r.end = -1;
        r.loop.start = scaled (zone.loop.start);
        r.loop.end = zone.loop.end < 0 ? stretched : scaled (zone.loop.end);
        r.loop.crossfade = std::llround ((double) zone.loop.crossfade * k);
        return r;
    }
} // namespace

std::vector<SamplePlan> planResidency (const engine::Instrument& instrument, const StreamSettings& settings)
{
    std::vector<SamplePlan> plans;
    const auto head = std::max<std::int64_t> (0, settings.preloadFrames);

    std::int64_t totalBytes = 0;

    for (const auto& sample : instrument.samples)
    {
        SamplePlan plan;
        plan.sampleId = sample.id;
        auto used = false;

        const auto known = sample.info.has_value() && sample.info->frames > 0 && sample.info->rate > 0.0;
        const auto frames = known ? sample.info->frames : 0;
        const auto rate = known ? sample.info->rate : planRateWithoutInfo;
        plan.wholeFileUpTo = head + chunkFramesFor (ringFramesFor (rate));

        for (const auto& group : instrument.groups)
            for (const auto& zone : group.zones)
            {
                if (zone.sampleId == sample.id)
                {
                    used = true;
                    if (known)
                        addZone (plan.resident, instrument, group, zone, frames, rate, head);
                }

                // A Render Flex file plays in the zone's place (../engine/NOTES.md): it loads beside the original, which plays live when the file is gone.
                if (zone.flex.has_value() && zone.flex->enabled && zone.flex->renderedSampleId == sample.id)
                {
                    used = true;
                    if (known)
                    {
                        if (const auto r = renderedZone (instrument, zone, frames))
                            addZone (plan.resident, instrument, group, *r, frames, rate, head);
                        else
                            plan.resident.push_back ({ 0, frames });
                    }
                }
            }

        if (! used)
            continue;

        // Without the file's length nothing can be placed from its end: it loads whole. The caller
        // fills SampleRef::info from the file's header before planning (NOTES.md, Resident regions).
        if (! known)
        {
            plan.wholeFile = true;
        }
        else
        {
            plan.wholeFile = frames <= plan.wholeFileUpTo;
            totalBytes += storedBytes (*sample.info);
        }

        plans.push_back (std::move (plan));
    }

    if (settings.loadIntoRam && totalBytes <= settings.ramLimitBytes)
        for (auto& plan : plans)
            plan.wholeFile = true;

    for (auto& plan : plans)
        if (plan.wholeFile)
            plan.resident.clear();

    return plans;
}

} // namespace agate::stream
