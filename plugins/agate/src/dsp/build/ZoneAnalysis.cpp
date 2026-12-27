#include "dsp/build/ZoneAnalysis.h"

#include "dsp/analysis/Crop.h"
#include "dsp/analysis/Drop.h"
#include "dsp/build/Drop.h"
#include "dsp/build/Mapping.h"
#include "dsp/build/Samples.h"

#include <atomic>
#include <map>
#include <tuple>

namespace agate::build
{

std::uint32_t editedGroups (const engine::Zone& a, const engine::Zone& b) noexcept
{
    std::uint32_t groups = 0;
    if (a.rootKey != b.rootKey || ! juce::exactlyEqual (a.fineTune, b.fineTune))
        groups |= analysis::FieldGroup::rootAndTune;
    if (! (a.loop == b.loop))
        groups |= analysis::FieldGroup::loopGroup;
    if (a.start != b.start || a.end != b.end || a.fadeIn != b.fadeIn || a.fadeOut != b.fadeOut)
        groups |= analysis::FieldGroup::region;
    if (! juce::exactlyEqual (a.levelDb, b.levelDb))
        groups |= analysis::FieldGroup::level;
    if (a.keyLo != b.keyLo || a.keyHi != b.keyHi || a.velLo != b.velLo || a.velHi != b.velHi)
        groups |= analysis::FieldGroup::ranges;
    return groups;
}

std::size_t nextLoopCandidate (const engine::Zone& zone, const analysis::LoopResult& loops) noexcept
{
    const auto n = loops.candidates.size();
    if (zone.loop.mode == engine::LoopMode::off)
        return 0;
    for (std::size_t i = 0; i < n; ++i)
        if (loops.candidates[i].start == zone.loop.start && loops.candidates[i].end == zone.loop.end)
            return (i + 1) % n;
    return 0;
}

namespace
{
    juce::String titleOf (ZoneJob job)
    {
        switch (job)
        {
            case ZoneJob::rootKey: return "Find root key";
            case ZoneJob::autoLoop: return "Auto-loop";
            case ZoneJob::crop: return "Crop";
            case ZoneJob::normalise: return "Normalise";
        }
        return {};
    }

    std::uint32_t kindsOf (ZoneJob job)
    {
        switch (job)
        {
            case ZoneJob::rootKey: return analysis::pitch;
            case ZoneJob::autoLoop: return analysis::pitch | analysis::loop;
            case ZoneJob::crop: return analysis::crop;
            case ZoneJob::normalise: return analysis::loudness;
        }
        return 0;
    }

    engine::Zone* findZone (engine::Instrument& instrument, const juce::String& id, size_t* groupIndex = nullptr)
    {
        for (size_t g = 0; g < instrument.groups.size(); ++g)
            for (auto& z : instrument.groups[g].zones)
                if (z.id == id)
                {
                    if (groupIndex != nullptr)
                        *groupIndex = g;
                    return &z;
                }
        return nullptr;
    }

    bool sharesSample (const engine::Instrument& instrument, const engine::Zone& zone)
    {
        for (const auto& g : instrument.groups)
            for (const auto& z : g.zones)
                if (z.id != zone.id && z.sampleId == zone.sampleId)
                    return true;
        return false;
    }

    class ZoneAnalysisOperation final : public Operation
    {
    public:
        ZoneAnalysisOperation (Context& c, ZoneJob j, ZoneJobSettings s) : Operation (c, titleOf (j)), job (j), settings (s) {}

        /** start() for an operation already returned to its caller: fails it when no zone can be measured. */
        void begin (const std::vector<juce::String>& ids)
        {
            if (! start (ids))
                fail ("None of the zones has a file to read");
        }

        /** Submits a job per zone; false when no zone could be measured. */
        bool start (const std::vector<juce::String>& ids)
        {
            auto current = context.target.current();
            int skipped = 0;
            for (const auto& id : ids)
            {
                size_t group = 0;
                const auto* zone = findZone (current, id, &group);
                const auto* sample = zone != nullptr ? current.findSample (zone->sampleId) : nullptr;
                const auto file = sample != nullptr ? context.target.sampleFile (sample->id) : juce::File();
                if (file == juce::File() || ! file.existsAsFile())
                {
                    ++skipped;
                    continue;
                }

                analysis::JobRequest request;
                request.sample = *sample;
                request.sample.absolutePath = file.getFullPathName();
                request.kinds = kindsOf (job);
                request.options = context.options;
                // Crop looks at the whole file, so a zone cut too tight can grow back to its audible part; a slice,
                // or any zone sharing its file with another, is cropped within its own region (NOTES.md, Zone analysis).
                if (job != ZoneJob::crop || zone->slice.has_value() || sharesSample (current, *zone))
                {
                    request.start = zone->start;
                    request.end = zone->end;
                }

                Pending p;
                p.zone = *zone;
                p.group = group;
                p.fileName = audioName (*sample, file);
                pending.push_back (std::move (p));
                pending.back().id = submit<ZoneAnalysisOperation> (std::move (request), [index = pending.size() - 1] (ZoneAnalysisOperation& op, const analysis::JobResult& r)
                                                                  { op.measured (index, r); });
            }
            if (skipped > 0)
                note (countOf (skipped, "zone", "zones") + " without a file to read, left out");
            return ! pending.empty();
        }

    private:
        struct Pending
        {
            analysis::JobId id = 0;
            engine::Zone zone;                      // as it was at submission
            size_t group = 0;
            juce::String fileName;
            std::optional<analysis::JobResult> result;
        };

        float workProgress() const override
        {
            if (pending.empty())
                return 0.0f;
            float sum = 0.0f;
            for (const auto& p : pending)
                sum += p.result.has_value() ? 1.0f : context.analysis.progress (p.id);
            return sum / (float) pending.size();
        }

        void stopWork() override
        {
            for (const auto& p : pending)
                if (! p.result.has_value())
                    context.analysis.cancel (p.id);
        }

        void measured (size_t index, const analysis::JobResult& r)
        {
            if (r.status == analysis::JobResult::Status::cancelled)
                return;
            pending[index].result = r;
            if (r.status != analysis::JobResult::Status::done)
                note (pending[index].fileName + ": " + (r.why.isNotEmpty() ? r.why : juce::String ("not analysed")));
            if (++reported == pending.size())
                apply();
        }

        bool usable (const Pending& p) const
        {
            return p.result.has_value() && p.result->status == analysis::JobResult::Status::done;
        }

        void apply()
        {
            auto after = context.target.current();
            const auto before = after;
            int locked = 0;

            // The decisions per zone, from the results; each written below unless the user edited its group since.
            std::vector<analysis::RootChoice> roots;
            if (job == ZoneJob::rootKey)
            {
                std::vector<analysis::DropFile> files;
                for (const auto& p : pending)
                {
                    analysis::DropFile f;
                    f.name = p.fileName;
                    if (usable (p))
                    {
                        f.header = p.result->header;
                        f.pitch = p.result->pitch;
                    }
                    files.push_back (std::move (f));
                }
                roots = analysis::chooseRoots (files, context.options);
                if (const auto shifted = nameShiftNote (files, roots, context.options.middleC); shifted.isNotEmpty())
                    note (shifted);
            }

            std::vector<float> levels (pending.size(), 0.0f);
            std::vector<bool> levelKnown (pending.size(), false);
            if (job == ZoneJob::normalise)
            {
                // A stack: one key range in one group (a velocity stack); every zone alone without keepStackBalance.
                std::map<std::tuple<size_t, int, int>, std::vector<size_t>> stacks;
                for (size_t i = 0; i < pending.size(); ++i)
                    if (usable (pending[i]) && pending[i].result->loudness.has_value())
                    {
                        const auto& z = pending[i].zone;
                        const auto key = settings.keepStackBalance ? std::make_tuple (pending[i].group, z.keyLo, z.keyHi)
                                                                   : std::make_tuple (i, -1, -1);
                        stacks[key].push_back (i);
                    }
                for (const auto& [key, members] : stacks)
                {
                    std::vector<analysis::LoudnessResult> layers;
                    for (auto m : members)
                        layers.push_back (*pending[m].result->loudness);
                    const auto gains = analysis::normaliseLevels (layers, context.options.targetLufs, settings.keepStackBalance);
                    for (size_t k = 0; k < members.size() && k < gains.size(); ++k)
                    {
                        levels[members[k]] = gains[k];
                        levelKnown[members[k]] = std::isfinite (layers[k].integrated);
                    }
                }
            }

            int unconfident = 0, kept = 0, noLoop = 0, droppedLoops = 0, silent = 0;
            for (size_t i = 0; i < pending.size(); ++i)
            {
                const auto& p = pending[i];
                auto* zone = findZone (after, p.zone.id);
                if (zone == nullptr || ! usable (p))
                    continue;

                const auto edited = editedGroups (p.zone, *zone);
                const auto& r = *p.result;
                switch (job)
                {
                    case ZoneJob::rootKey:
                        // No source answered: the zone keeps the root it has (applyRoot writes none).
                        analysis::applyRoot (*zone, roots[i], edited);
                        unconfident += roots[i].unconfident && roots[i].source.has_value() ? 1 : 0;
                        kept += roots[i].source.has_value() ? 0 : 1;
                        locked += (edited & analysis::FieldGroup::rootAndTune) != 0 ? 1 : 0;
                        break;

                    case ZoneJob::autoLoop:
                        if (! r.loop.has_value() || r.loop->candidates.empty())
                            ++noLoop;
                        else if ((edited & analysis::FieldGroup::loopGroup) != 0)
                            ++locked;
                        else
                        {
                            // What the loop does on release is the user's, not the candidate's.
                            const auto toEnd = zone->loop.playToEndOnRelease;
                            zone->loop = autoLoopOf (r.loop->candidates[nextLoopCandidate (*zone, *r.loop)]);
                            zone->loop.playToEndOnRelease = toEnd;
                        }
                        break;

                    case ZoneJob::crop:
                        if (! r.crop.has_value() || r.crop->silent)
                            ++silent;
                        else if ((edited & analysis::FieldGroup::region) != 0)
                            ++locked;
                        else
                            droppedLoops += analysis::applyCrop (*zone, *r.crop, edited) ? 1 : 0;
                        break;

                    case ZoneJob::normalise:
                        if (! levelKnown[i])
                            ++silent;
                        else if ((edited & analysis::FieldGroup::level) != 0)
                            ++locked;
                        else
                            zone->levelDb = levels[i];
                        break;
                }
            }

            if (unconfident > 0)
                note (countOf (unconfident, "zone", "zones") + " without a confident pitch");
            if (kept > 0)
                note (countOf (kept, "zone", "zones") + " without a root from any source, root kept");
            if (noLoop > 0)
                note (countOf (noLoop, "zone", "zones") + " without a loop candidate");
            if (droppedLoops > 0)
                note (countOf (droppedLoops, "loop", "loops") + " outside the cropped range removed");
            if (silent > 0)
                note (countOf (silent, "zone", "zones") + " silent, left as they were");
            if (locked > 0)
                note (countOf (locked, "zone", "zones") + " edited meanwhile, left as you set them");

            if (after == before)
            {
                finishUnchanged();
                return;
            }
            commit ([&] (engine::Instrument) { return after; });
        }

        ZoneJob job;
        ZoneJobSettings settings;
        std::vector<Pending> pending;
        size_t reported = 0;
    };

    class CropToFileOperation final : public Operation
    {
    public:
        CropToFileOperation (Context& c, engine::Zone z) : Operation (c, "Crop to new file"), zone (std::move (z)) {}

        void start (analysis::CropFileRequest request)
        {
            auto post = poster<CropToFileOperation>();
            context.io.addJob ([request, post, alive = abandoned]
            {
                if (alive->load())
                    return;
                juce::String error;
                if (const auto made = request.destination.getParentDirectory().createDirectory(); made.failed())
                    error = made.getErrorMessage();
                else
                    error = analysis::writeCroppedFile (request);
                if (error.isNotEmpty())
                {
                    post ([error] (CropToFileOperation& op) { op.fail ("Crop to new file: " + error); });
                    return;
                }
                auto probe = probeFile (request.destination);
                post ([probe = std::move (probe)] (CropToFileOperation& op) { op.written (probe); });
            });
        }

    private:
        float workProgress() const override { return 0.0f; }
        void stopWork() override { abandoned->store (true); }

        void written (const ProbedFile& probe)
        {
            if (! probe.ok)
            {
                fail (probe.why);
                return;
            }
            auto current = context.target.current();
            const auto* now = findZone (current, zone.id);
            if (now == nullptr || now->sampleId != zone.sampleId || editedGroups (zone, *now) != 0)
            {
                fail ("The zone changed while its file was written: crop it again");
                return;
            }

            commit ([&] (engine::Instrument instrument)
            {
                const auto sampleId = addSample (instrument, probe, context.target.documentFile(), context.random);
                if (auto* z = findZone (instrument, zone.id))
                {
                    const auto start = z->start;
                    z->sampleId = sampleId;
                    z->start = 0;
                    z->end = engine::endOfSample;
                    z->fadeIn = z->fadeOut = 0;
                    z->anchor = std::max<std::int64_t> (0, z->anchor - start);
                    if (z->loop.mode != engine::LoopMode::off)
                    {
                        z->loop.start = std::max<std::int64_t> (0, z->loop.start - start);
                        if (z->loop.end != engine::endOfSample)
                            z->loop.end = std::min (z->loop.end - start, probe.info.frames);
                    }
                }
                dropUnusedSamples (instrument);
                return instrument;
            });
        }

        engine::Zone zone;
        std::shared_ptr<std::atomic<bool>> abandoned = std::make_shared<std::atomic<bool>> (false);
    };
} // namespace

juce::File croppedFileFor (const juce::File& documentFile, const engine::Zone& zone)
{
    const auto instrument = documentFile != juce::File()
                                ? documentFile
                                : juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Agate").getChildFile ("Untitled.agate");
    const auto name = juce::File::createLegalFileName (zone.name.isNotEmpty() ? zone.name : juce::String ("Zone"));
    return instrument.getSiblingFile (instrument.getFileNameWithoutExtension() + " Cropped").getChildFile (name + " " + zone.id + ".wav");
}

std::shared_ptr<Operation> startCropToFile (Context& context, const juce::String& zoneId)
{
    auto current = context.target.current();
    const auto* zone = findZone (current, zoneId);
    if (zone == nullptr)
        return finishedOperation (context, "Crop to new file", nullptr, "The zone is gone");
    const auto* sample = current.findSample (zone->sampleId);
    const auto source = sample != nullptr ? context.target.sampleFile (sample->id) : juce::File();
    if (source == juce::File() || ! source.existsAsFile() || ! sample->info.has_value())
        return finishedOperation (context, "Crop to new file", nullptr, "The zone's file is missing");
    if (sample->container.type != engine::SampleContainer::Type::none)
        return finishedOperation (context, "Crop to new file", nullptr,
                                  "This sample is inside " + source.getFileName() + ": crop the zone to its audible part instead");

    analysis::CropFileRequest request;
    request.source = source;
    // Never over an existing file: another zone, or another instance of the same document, may play it.
    request.destination = croppedFileFor (context.target.documentFile(), *zone).getNonexistentSibling (false);
    request.crop.start = zone->start;
    request.crop.end = zone->end == engine::endOfSample ? sample->info->frames : std::min (zone->end, sample->info->frames);
    request.crop.fadeIn = zone->fadeIn;
    request.crop.fadeOut = zone->fadeOut;
    request.rootKey = zone->rootKey;
    if (zone->loop.mode != engine::LoopMode::off)
    {
        request.loop = zone->loop;
        if (request.loop->end == engine::endOfSample)
            request.loop->end = request.crop.end;
    }
    if (request.crop.end <= request.crop.start)
        return finishedOperation (context, "Crop to new file", nullptr, "The zone is empty");
    if (request.destination == source)
        return finishedOperation (context, "Crop to new file", nullptr, "The new file would replace the zone's own");

    auto op = std::make_shared<CropToFileOperation> (context, *zone);
    op->start (std::move (request));
    return op;
}

std::shared_ptr<Operation> startZoneAnalysis (Context& context, const std::vector<juce::String>& zoneIds, ZoneJob job, const ZoneJobSettings& settings,
                                              std::shared_ptr<Operation> after)
{
    if (zoneIds.empty())
        return finishedOperation (context, titleOf (job), nullptr, "No zone is selected");

    auto op = std::make_shared<ZoneAnalysisOperation> (context, job, settings);
    if (after != nullptr && ! after->finished())
    {
        std::weak_ptr<ZoneAnalysisOperation> weak = op;
        after->afterFinish ([weak, zoneIds]
        {
            if (auto self = weak.lock(); self != nullptr && ! self->finished())
                self->begin (zoneIds);
        });
        return op;
    }

    if (! op->start (zoneIds))
        return finishedOperation (context, titleOf (job), nullptr, "None of the zones has a file to read");
    return op;
}

} // namespace agate::build
