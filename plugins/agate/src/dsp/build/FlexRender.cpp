#include "dsp/build/FlexRender.h"

#include "dsp/build/Samples.h"
#include "dsp/engine/SnapshotBuild.h"
#include "dsp/flex/RenderFlex.h"

#include <algorithm>
#include <atomic>
#include <utility>

namespace agate::build
{

namespace
{
    const engine::Zone* findZone (const engine::Instrument& instrument, const juce::String& id)
    {
        for (const auto& g : instrument.groups)
            for (const auto& z : g.zones)
                if (z.id == id)
                    return &z;
        return nullptr;
    }

    engine::Zone* findZone (engine::Instrument& instrument, const juce::String& id)
    {
        return const_cast<engine::Zone*> (findZone (std::as_const (instrument), id));
    }

    /** What the render depends on: a change to any of these while it runs makes it stale. */
    bool sameRender (const engine::Zone& a, const engine::Zone& b)
    {
        if (! a.flex.has_value() || ! b.flex.has_value())
            return false;
        auto fa = *a.flex, fb = *b.flex;
        fa.renderedSampleId = fb.renderedSampleId = {};
        fa.renderedLength = fb.renderedLength = 0;
        return a.sampleId == b.sampleId && a.start == b.start && a.end == b.end && fa == fb;
    }

    class RenderFlexOperation final : public Operation
    {
    public:
        RenderFlexOperation (Context& c, engine::Zone z) : Operation (c, "Render Flex"), zone (std::move (z)) {}

        void start (const juce::File& source, const juce::File& destination, const flex::RenderSettings& settings)
        {
            auto post = poster<RenderFlexOperation>();
            auto alive = abandoned;
            context.io.addJob ([source, destination, settings, post, alive]
            {
                if (alive->load())
                    return;
                juce::String error;
                std::int64_t stretched = 0;
                if (! flex::renderFlexFile (source, destination, settings, &error, &stretched))
                {
                    post ([error] (RenderFlexOperation& op) { op.fail ("Render Flex: " + error); });
                    return;
                }
                auto probe = probeFile (destination);
                post ([probe = std::move (probe), stretched] (RenderFlexOperation& op) { op.rendered (probe, stretched); });
            });
        }

    private:
        float workProgress() const override { return 0.0f; }
        void stopWork() override { abandoned->store (true); }

        void rendered (const ProbedFile& probe, std::int64_t stretched)
        {
            if (! probe.ok)
            {
                fail (probe.why);
                return;
            }

            const auto current = context.target.current();
            const auto* now = findZone (current, zone.id);
            if (now == nullptr || ! sameRender (zone, *now))
            {
                fail ("The zone changed while it rendered: render it again");
                return;
            }

            commit ([&] (engine::Instrument instrument)
            {
                const auto sampleId = addSample (instrument, probe, context.target.documentFile(), context.random);
                if (auto* z = findZone (instrument, zone.id))
                {
                    z->flex->renderedSampleId = sampleId;
                    z->flex->renderedLength = stretched;
                }
                dropUnusedSamples (instrument);
                return instrument;
            });
        }

        engine::Zone zone;
        std::shared_ptr<std::atomic<bool>> abandoned = std::make_shared<std::atomic<bool>> (false);
    };
} // namespace

double renderSpeed (const engine::Zone& zone, double fileRate, std::int64_t fileFrames, std::optional<double> hostTempo) noexcept
{
    if (! zone.flex.has_value())
        return 1.0;
    const auto& f = *zone.flex;
    auto speed = (double) std::clamp (f.speed, 0.25f, 4.0f);
    if (f.mode == engine::FlexMode::followTempo && hostTempo.has_value() && *hostTempo > 0.0)
    {
        const auto end = zone.end < 0 ? fileFrames : std::min (zone.end, fileFrames);
        const auto frames = zone.loop.mode != engine::LoopMode::off ? (zone.loop.end < 0 ? end : zone.loop.end) - zone.loop.start
                                                                    : end - zone.start;
        speed *= *hostTempo / engine::flexZoneTempo (f, frames, fileRate);
    }
    return std::clamp (speed, 1.0 / 32.0, 32.0);
}

juce::File renderedFlexFile (const juce::File& documentFile, const juce::String& zoneId)
{
    const auto instrument = documentFile != juce::File()
                                ? documentFile
                                : juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Agate").getChildFile ("Untitled.agate");
    return flex::renderedFileFor (instrument, zoneId);
}

std::shared_ptr<Operation> startRenderFlex (Context& context, const juce::String& zoneId, std::optional<double> hostTempo)
{
    const auto current = context.target.current();
    const auto* zone = findZone (current, zoneId);
    if (zone == nullptr)
        return finishedOperation (context, "Render Flex", nullptr, "The zone is gone");
    if (! zone->flex.has_value() || ! zone->flex->enabled)
        return finishedOperation (context, "Render Flex", nullptr, "Flex is off for this zone");

    const auto* sample = current.findSample (zone->sampleId);
    const auto source = sample != nullptr ? context.target.sampleFile (sample->id) : juce::File();
    if (source == juce::File() || ! source.existsAsFile() || ! sample->info.has_value() || sample->info->rate <= 0.0)
        return finishedOperation (context, "Render Flex", nullptr, "The zone's file is missing");
    if (sample->container.type != engine::SampleContainer::Type::none)
        return finishedOperation (context, "Render Flex", nullptr, "This sample is inside " + source.getFileName() + ": Flex renders files of their own only");

    flex::RenderSettings settings;
    settings.type = zone->flex->type;
    settings.speed = renderSpeed (*zone, sample->info->rate, sample->info->frames, hostTempo);
    settings.start = zone->start;
    settings.end = zone->end;

    auto op = std::make_shared<RenderFlexOperation> (context, *zone);
    // A new file each time: the one the zone plays now may be streaming, and another instance may share the folder.
    op->start (source, renderedFlexFile (context.target.documentFile(), zone->id).getNonexistentSibling (false), settings);
    return op;
}

std::shared_ptr<Operation> liveFlex (Context& context, const juce::String& zoneId)
{
    const auto current = context.target.current();
    const auto* zone = findZone (current, zoneId);
    if (zone == nullptr || ! zone->flex.has_value() || zone->flex->renderedSampleId.isEmpty())
        return finishedOperation (context, "Live Flex", nullptr, "The zone has no rendered Flex");

    return finishedOperation (context, "Live Flex", [&] (engine::Instrument instrument)
    {
        if (auto* z = findZone (instrument, zoneId))
        {
            z->flex->renderedSampleId = {};
            z->flex->renderedLength = 0;
        }
        dropUnusedSamples (instrument);
        return instrument;
    });
}

} // namespace agate::build
