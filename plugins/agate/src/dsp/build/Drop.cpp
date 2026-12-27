#include "dsp/build/Drop.h"

#include "dsp/analysis/AudioFile.h"
#include "dsp/analysis/Drop.h"
#include "dsp/analysis/ZonePerNote.h"
#include "dsp/build/Mapping.h"
#include "dsp/build/Quick.h"
#include "dsp/build/QuickSlicing.h"
#include "dsp/engine/InstrumentModel.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace agate::build
{

namespace
{
    constexpr int fullKeyLo = 0, fullKeyHi = engine::numKeys - 1;

    juce::String dropName (const std::vector<const DroppedFile*>& files)
    {
        if (files.empty())
            return "Drop";
        if (files.size() == 1)
            return displayName (files.front()->probe.file);

        const auto folder = files.front()->probe.file.getParentDirectory();
        for (const auto* f : files)
            if (f->probe.file.getParentDirectory() != folder)
                return displayName (files.front()->probe.file);
        return folder.getFileName();
    }

    /** The group a drop fills: an empty instrument's only group, else a new one at the end. */
    size_t landGroup (engine::Instrument& instrument, const juce::String& name, juce::Random& random)
    {
        const auto empty = instrument.groups.size() == 1 && instrument.groups.front().zones.empty();
        if (empty)
        {
            instrument.groups.front().name = name;
            return 0;
        }

        const auto taken = engine::idsOf (instrument, engine::IdKind::group);
        engine::Group g;
        g.id = engine::drawId (engine::IdKind::group, random, [&] (const juce::String& id) { return taken.contains (id); });
        g.name = name;
        g.tint = (int) instrument.groups.size();
        g.handle = engine::newHandle();
        instrument.groups.push_back (std::move (g));
        return instrument.groups.size() - 1;
    }

    engine::Zone newZone (const engine::Instrument& instrument, const juce::StringArray& added, const juce::String& sampleId,
                          const juce::String& name, juce::Random& random)
    {
        const auto taken = engine::idsOf (instrument, engine::IdKind::zone);
        engine::Zone z;
        z.id = engine::drawId (engine::IdKind::zone, random,
                               [&] (const juce::String& id) { return taken.contains (id) || added.contains (id); });
        z.sampleId = sampleId;
        z.name = name;
        z.handle = engine::newHandle();
        return z;
    }

    /** The files a job measured, with notes for the rest. */
    std::vector<const DroppedFile*> measured (const std::vector<DroppedFile>& files, bool needResult, juce::StringArray& notes)
    {
        std::vector<const DroppedFile*> out;
        for (const auto& f : files)
        {
            if (! f.probe.ok)
            {
                notes.add (f.probe.why);
                continue;
            }
            if (needResult && (! f.result.has_value() || f.result->status != analysis::JobResult::Status::done))
            {
                notes.add (f.probe.file.getFileName() + ": " + (f.result.has_value() && f.result->why.isNotEmpty() ? f.result->why : juce::String ("not analysed")));
                continue;
            }
            out.push_back (&f);
        }
        return out;
    }

    const analysis::HeaderData& headerOf (const DroppedFile& f)
    {
        return f.result.has_value() && f.result->status == analysis::JobResult::Status::done ? f.result->header : f.header;
    }

    analysis::DropFile dropFileOf (const DroppedFile& f)
    {
        analysis::DropFile d;
        d.name = f.probe.file.getFileName();
        d.header = headerOf (f);
        if (f.result.has_value())
        {
            d.pitch = f.result->pitch;
            d.loudness = f.result->loudness;
        }
        return d;
    }

    void ignoreIssues (const engine::ValidationIssue&) {}

    engine::Instrument finish (engine::Instrument instrument, juce::Random& random)
    {
        engine::validate (instrument, ignoreIssues, random);
        return instrument;
    }
} // namespace

engine::LoopSettings autoLoopOf (const analysis::LoopCandidate& c)
{
    engine::LoopSettings l;
    l.mode = engine::LoopMode::forward;
    l.start = c.start;
    l.end = c.end;
    l.crossfade = c.crossfade;
    l.crossfadeShape = engine::LoopCrossfadeShape::correlated;
    l.crossfadeR = c.r;
    return l;
}

int defaultDropKey (DropTarget target, const engine::Instrument& instrument) noexcept
{
    switch (target)
    {
        case DropTarget::chromatic: return 36;
        case DropTarget::slice: return instrument.quick.has_value() ? instrument.quick->slice.startKey : engine::QuickSettings::Slice {}.startKey;
        case DropTarget::optimized:
        case DropTarget::velocityStack:
        case DropTarget::zonePerNote: break;
    }
    return 60;
}

std::vector<float> levelEnvelope (const analysis::Audio& audio)
{
    const auto hop = std::max<std::int64_t> (1, (std::int64_t) std::llround (envelopeHop * audio.rate));
    std::vector<float> out;
    for (std::int64_t at = 0; at < audio.frames(); at += hop)
    {
        const auto end = std::min (audio.frames(), at + hop);
        double sum = 0.0;
        for (const auto& ch : audio.channels)
            for (auto i = at; i < end; ++i)
                sum += (double) ch[(size_t) i] * ch[(size_t) i];
        const auto mean = sum / (double) std::max<std::int64_t> (1, (end - at) * (std::int64_t) std::max<size_t> (1, audio.channels.size()));
        out.push_back ((float) (10.0 * std::log10 (std::max (mean, 1.0e-12))));
    }
    return out;
}

float decayDb (const std::vector<float>& levelDb, std::int64_t start, std::int64_t end, double rate)
{
    if (rate <= 0.0 || levelDb.empty())
        return 0.0f;

    const auto hop = envelopeHop * rate;
    const auto first = (size_t) std::max<std::int64_t> (0, (std::int64_t) ((double) start / hop));
    const auto last = std::min (levelDb.size(), (size_t) ((double) end / hop));
    if (last <= first + 4)
        return 0.0f;

    // Power means over each quarter, so a vibrato's dips do not read as decay.
    const auto quarter = (last - first) / 4;
    const auto meanDb = [&] (size_t from, size_t to)
    {
        double p = 0.0;
        for (auto i = from; i < to; ++i)
            p += std::pow (10.0, levelDb[i] / 10.0);
        return 10.0 * std::log10 (std::max (p / (double) (to - from), 1.0e-12));
    };
    return (float) (meanDb (first, first + quarter) - meanDb (last - quarter, last));
}

bool sustains (const analysis::JobResult& r, const std::vector<float>& levelDb)
{
    if (! r.pitch.has_value() || ! r.pitch->voiced || r.rate <= 0.0 || ! r.loop.has_value() || r.loop->candidates.empty())
        return false;

    const auto stable = (double) (r.pitch->stableEnd - r.pitch->stableStart) / r.rate;
    if (stable < 0.3)
        return false;

    const auto soundEnd = r.crop.has_value() && ! r.crop->silent ? r.crop->end : r.frames;
    const auto tail = (double) std::max<std::int64_t> (0, soundEnd - r.pitch->stableEnd) / r.rate;
    return tail <= stable && decayDb (levelDb, r.pitch->stableStart, r.pitch->stableEnd, r.rate) <= maxSustainDecayDb;
}

//==============================================================================
engine::Instrument assembleChromatic (engine::Instrument instrument, const std::vector<DroppedFile>& files, int startKey,
                                      const juce::File& documentFile, juce::Random& random, juce::StringArray& notes)
{
    auto usable = measured (files, false, notes);
    std::stable_sort (usable.begin(), usable.end(), [] (const DroppedFile* a, const DroppedFile* b)
                      { return naturalLess (a->probe.file.getFileName(), b->probe.file.getFileName()); });

    const auto g = landGroup (instrument, dropName (usable), random);
    juce::StringArray added;
    std::vector<engine::Zone> zones;

    for (size_t i = 0; i < usable.size(); ++i)
    {
        const auto key = startKey + (int) i;
        if (key > fullKeyHi)
        {
            notes.add (countOf ((int) (usable.size() - i), "file", "files") + " did not fit below key 127");
            break;
        }

        const auto& f = *usable[i];
        const auto sampleId = addSample (instrument, f.probe, documentFile, random);
        auto z = newZone (instrument, added, sampleId, displayName (f.probe.file), random);
        z.rootKey = z.keyLo = z.keyHi = key;
        analysis::applyHeaderLoop (z, headerOf (f), 0);
        z.oneShot = headerOf (f).oneShot;
        added.add (z.id);
        zones.push_back (std::move (z));
    }

    auto& group = instrument.groups[g];
    group.zones.insert (group.zones.end(), zones.begin(), zones.end());
    return finish (std::move (instrument), random);
}

juce::String nameShiftNote (const std::vector<analysis::DropFile>& files, const std::vector<analysis::RootChoice>& roots, analysis::MiddleC setting)
{
    const auto shift = analysis::voteNameShift (files, setting);
    const auto named = std::any_of (roots.begin(), roots.end(), [] (const auto& r) { return r.source == analysis::RootSource::name; });
    if (! named || shift == analysis::shiftOf (analysis::MiddleC::c3) || shift == analysis::shiftOf (analysis::MiddleC::c4))
        return {};

    const auto octaves = (shift - analysis::shiftOf (setting)) / 12;
    return "The names are " + countOf (std::abs (octaves), "octave", "octaves") + (octaves < 0 ? " above" : " below")
         + " the measured pitch: the roots follow the pitch";
}

engine::Instrument assembleOptimized (engine::Instrument instrument, const std::vector<DroppedFile>& files, const DropSettings& settings,
                                      const analysis::Options& options, const juce::File& documentFile, juce::Random& random,
                                      juce::StringArray& notes)
{
    const auto usable = measured (files, true, notes);

    std::vector<analysis::DropFile> dropFiles;
    for (const auto* f : usable)
        dropFiles.push_back (dropFileOf (*f));

    const auto roots = analysis::chooseRoots (dropFiles, options);

    std::map<int, std::vector<size_t>> stacks;
    for (size_t i = 0; i < roots.size(); ++i)
        stacks[roots[i].rootKey].push_back (i);

    std::vector<int> distinct;
    for (const auto& [root, members] : stacks)
        distinct.push_back (root);
    const auto keyRanges = analysis::chromaticKeyRanges (distinct);

    size_t g = 0;
    const auto into = std::find_if (instrument.groups.begin(), instrument.groups.end(),
                                    [&] (const engine::Group& group) { return settings.intoGroup.isNotEmpty() && group.id == settings.intoGroup; });
    const auto atRoots = into != instrument.groups.end();
    if (atRoots)
        g = (size_t) std::distance (instrument.groups.begin(), into);
    else
    {
        if (settings.intoGroup.isNotEmpty())
            notes.add ("The group to add to is gone: the files went into a new group");
        g = landGroup (instrument, dropName (usable), random);
    }

    juce::StringArray added;
    std::vector<engine::Zone> zones;
    int unconfident = 0, disagree = 0, uncertainStacks = 0, looped = 0;

    for (size_t s = 0; s < distinct.size(); ++s)
    {
        const auto& members = stacks[distinct[s]];

        std::vector<engine::IntRange> velocity (members.size(), engine::IntRange { 1, 127 });
        if (members.size() > 1)
        {
            std::vector<analysis::DropFile> stack;
            for (auto m : members)
                stack.push_back (dropFiles[m]);
            const auto layering = analysis::layerStack (stack, options);
            if (layering.ranges.size() == members.size())
                velocity = layering.ranges;
            uncertainStacks += layering.orderUncertain ? 1 : 0;
        }

        std::vector<float> levels (members.size(), 0.0f);
        if (settings.normalise)
        {
            std::vector<analysis::LoudnessResult> layers;
            for (auto m : members)
                layers.push_back (dropFiles[m].loudness.value_or (analysis::LoudnessResult {}));
            const auto normalised = analysis::normaliseLevels (layers, options.targetLufs, true);
            if (normalised.size() == members.size())
                levels = normalised;
        }

        for (size_t k = 0; k < members.size(); ++k)
        {
            const auto m = members[k];
            const auto& f = *usable[m];
            const auto& r = *f.result;

            const auto sampleId = addSample (instrument, f.probe, documentFile, random);
            auto z = newZone (instrument, added, sampleId, displayName (f.probe.file), random);
            analysis::applyRoot (z, roots[m], 0);
            z.keyLo = atRoots ? distinct[s] : keyRanges[s].lo;
            z.keyHi = atRoots ? distinct[s] : keyRanges[s].hi;
            z.velLo = velocity[k].lo;
            z.velHi = velocity[k].hi;
            z.levelDb = levels[k];

            if (settings.crop && r.crop.has_value() && ! r.crop->silent)
                analysis::applyCrop (z, *r.crop, 0);

            if (r.header.loop.has_value())
                analysis::applyHeaderLoop (z, r.header, 0);
            else if (settings.autoLoop && sustains (r, f.levelDb))
            {
                z.loop = autoLoopOf (r.loop->candidates.front());
                ++looped;
            }

            unconfident += roots[m].unconfident ? 1 : 0;
            disagree += roots[m].disagree ? 1 : 0;
            added.add (z.id);
            zones.push_back (std::move (z));
        }
    }

    if (unconfident > 0)
        notes.add (countOf (unconfident, "file", "files") + " without a confident pitch");
    if (const auto note = nameShiftNote (dropFiles, roots, options.middleC); note.isNotEmpty())
        notes.add (note);
    if (disagree > 0)
        notes.add (countOf (disagree, "root disagrees", "roots disagree") + " with the analysis by more than a semitone");
    if (uncertainStacks > 0)
        notes.add (countOf (uncertainStacks, "velocity stack", "velocity stacks") + " ordered by brightness: their loudness is too even to tell");
    if (looped > 0)
        notes.add (countOf (looped, "sustaining file", "sustaining files") + " looped");

    auto& group = instrument.groups[g];
    group.zones.insert (group.zones.end(), zones.begin(), zones.end());
    return finish (std::move (instrument), random);
}

engine::Instrument assembleVelocityStack (engine::Instrument instrument, const std::vector<DroppedFile>& files, int key,
                                          const analysis::Options& options, const juce::File& documentFile, juce::Random& random,
                                          juce::StringArray& notes)
{
    const auto usable = measured (files, true, notes);

    std::vector<analysis::DropFile> stack;
    for (const auto* f : usable)
        stack.push_back (dropFileOf (*f));

    std::vector<engine::IntRange> velocity (usable.size(), engine::IntRange { 1, 127 });
    if (usable.size() > 1)
    {
        const auto layering = analysis::layerStack (stack, options);
        if (layering.ranges.size() == usable.size())
            velocity = layering.ranges;
        if (layering.orderUncertain)
            notes.add ("Layers ordered by brightness: their loudness is too even to tell");
    }

    const auto g = landGroup (instrument, dropName (usable), random);
    juce::StringArray added;
    std::vector<engine::Zone> zones;

    for (size_t i = 0; i < usable.size(); ++i)
    {
        const auto& f = *usable[i];
        const auto sampleId = addSample (instrument, f.probe, documentFile, random);
        auto z = newZone (instrument, added, sampleId, displayName (f.probe.file), random);
        z.rootKey = z.keyLo = z.keyHi = juce::jlimit (fullKeyLo, fullKeyHi, key);
        z.velLo = velocity[i].lo;
        z.velHi = velocity[i].hi;
        analysis::applyHeaderLoop (z, headerOf (f), 0);
        added.add (z.id);
        zones.push_back (std::move (z));
    }

    auto& group = instrument.groups[g];
    group.zones.insert (group.zones.end(), zones.begin(), zones.end());
    return finish (std::move (instrument), random);
}

engine::Instrument assembleSlice (engine::Instrument instrument, const DroppedFile& file, const std::vector<std::int64_t>& markers,
                                  const engine::FlexSettings& flex, std::optional<int> startKey, const juce::File& documentFile,
                                  juce::Random& random, juce::StringArray& notes)
{
    const auto wasEmpty = instrument.groups.size() == 1 && instrument.groups.front().zones.empty();

    auto settings = instrument.quick.has_value() ? instrument.quick->slice : engine::QuickSettings::Slice {};
    if (startKey.has_value())
        settings.startKey = juce::jlimit (fullKeyLo, fullKeyHi, *startKey);

    const auto g = landGroup (instrument, displayName (file.probe.file), random);
    const auto sampleId = addSample (instrument, file.probe, documentFile, random);

    int unmapped = 0;
    auto slices = makeSlices (sampleId, markers, file.probe.info.frames, file.probe.info.rate, settings, {}, flex, random, &unmapped);
    if (unmapped > 0)
        notes.add (countOf (unmapped, "slice", "slices") + " beyond key 127 left out");

    // A new group's zone IDs may collide with the other groups'.
    auto taken = engine::idsOf (instrument, engine::IdKind::zone);
    for (auto& z : slices)
    {
        if (taken.contains (z.id))
            z.id = engine::drawId (engine::IdKind::zone, random, [&] (const juce::String& id) { return taken.contains (id); });
        taken.add (z.id);
    }

    auto& group = instrument.groups[g];
    group.zones.insert (group.zones.end(), slices.begin(), slices.end());

    if (wasEmpty)
    {
        auto& q = quickSettings (instrument);
        q.mode = engine::QuickMode::slice;
        q.slice = settings;
    }

    return finish (std::move (instrument), random);
}

engine::Instrument assembleZonePerNote (engine::Instrument instrument, const DroppedFile& file, const std::vector<analysis::NoteZone>& notesFound,
                                        int unpitchedKey, const juce::File& documentFile, juce::Random& random, juce::StringArray& notes)
{
    const auto g = landGroup (instrument, displayName (file.probe.file), random);
    const auto sampleId = addSample (instrument, file.probe, documentFile, random);
    juce::StringArray added;
    std::vector<engine::Zone> zones;
    int unpitched = 0, roundRobins = 0;

    for (const auto& n : notesFound)
    {
        auto z = newZone (instrument, added, sampleId, displayName (file.probe.file) + " " + juce::String ((int) zones.size() + 1), random);
        z.rootKey = n.pitched ? n.rootKey : juce::jlimit (fullKeyLo, fullKeyHi, unpitchedKey);
        z.fineTune = n.pitched ? n.fineTune : 0.0f;
        z.keyLo = n.keys.lo;
        z.keyHi = n.keys.hi;
        z.velLo = n.velocities.lo;
        z.velHi = n.velocities.hi;
        z.start = n.start;
        z.end = n.end;
        z.fadeIn = n.fadeIn;
        z.fadeOut = n.fadeOut;
        if (n.roundRobinCount > 1)
        {
            z.rrPosition = juce::jlimit (1, engine::maxRoundRobinLength, n.roundRobin + 1);
            z.rrLength = juce::jmin (engine::maxRoundRobinLength, n.roundRobinCount);
            roundRobins += n.roundRobin == 0 ? 1 : 0;
        }
        unpitched += n.pitched ? 0 : 1;
        added.add (z.id);
        zones.push_back (std::move (z));
    }

    if (unpitched > 0)
        notes.add (countOf (unpitched, "note", "notes") + " without a confident pitch, on key " + juce::String (unpitchedKey));
    if (roundRobins > 0)
        notes.add (countOf (roundRobins, "set", "sets") + " of equally loud notes became round robins");

    auto& group = instrument.groups[g];
    group.zones.insert (group.zones.end(), zones.begin(), zones.end());
    return finish (std::move (instrument), random);
}

//==============================================================================
namespace
{
    std::uint32_t kindsFor (DropTarget target, const DropSettings& s)
    {
        switch (target)
        {
            case DropTarget::chromatic: return 0;
            case DropTarget::optimized:
                return analysis::pitch | analysis::loudness | (s.crop ? analysis::crop : 0u) | (s.autoLoop ? analysis::loop | analysis::crop : 0u);
            case DropTarget::velocityStack: return analysis::loudness;
            case DropTarget::slice: return analysis::onsets;
            case DropTarget::zonePerNote: return 0;     // the analysis area's zonePerNote, on the io pool
        }
        return 0;
    }

    juce::String titleOf (DropTarget target, const std::vector<juce::File>& dropped)
    {
        const auto files = dropped.size();
        auto n = juce::String ((int) files) + (files == 1 ? " file" : " files");
        if (files == 1 && dropped.front().isDirectory())
            n = dropped.front().getFileName();
        switch (target)
        {
            case DropTarget::chromatic: return "Chromatic: " + n;
            case DropTarget::optimized: return "Optimized: " + n;
            case DropTarget::velocityStack: return "Velocity stack: " + n;
            case DropTarget::slice: return "Slice " + n;
            case DropTarget::zonePerNote: return "Zone per note: " + n;
        }
        return n;
    }

    class DropOperation final : public Operation
    {
    public:
        DropOperation (Context& c, std::vector<juce::File> f, const DropSettings& s)
            : Operation (c, titleOf (s.target, f)), settings (s)
        {
            for (auto& file : f)
                files.push_back ({ { file, false, {}, {}, {} }, {}, std::nullopt, {} });
        }

        /** Folders become their audio files first (on the io thread), then every file is probed. */
        void start()
        {
            if (std::none_of (files.begin(), files.end(), [] (const DroppedFile& f) { return f.probe.file.isDirectory(); }))
            {
                probeAll();
                return;
            }

            std::vector<juce::File> dropped;
            for (const auto& f : files)
                dropped.push_back (f.probe.file);
            auto post = poster<DropOperation>();
            context.io.addJob ([post, dropped]
            {
                std::vector<juce::File> expanded;
                bool truncated = false;
                for (const auto& d : dropped)
                {
                    if (! d.isDirectory())
                    {
                        expanded.push_back (d);
                        continue;
                    }
                    bool cut = false;
                    for (auto& file : audioFilesIn (d, &cut))
                        expanded.push_back (std::move (file));
                    truncated = truncated || cut;
                }
                post ([expanded = std::move (expanded), truncated] (DropOperation& op) { op.listed (expanded, truncated); });
            });
        }

    private:
        void listed (const std::vector<juce::File>& expanded, bool truncated)
        {
            if (truncated)
                note ("Only the first " + juce::String (maxFolderFiles) + " files of a folder are dropped");
            if (expanded.empty())
            {
                fail ("The folder holds no audio file Agate reads");
                return;
            }
            files.clear();
            for (const auto& file : expanded)
                files.push_back ({ { file, false, {}, {}, {} }, {}, std::nullopt, {} });
            probeAll();
        }

        void probeAll()
        {
            probesLeft = (int) files.size();
            auto post = poster<DropOperation>();

            // Auto-loop's decay check needs the level over time, which no job reports: one read here.
            const auto envelope = settings.target == DropTarget::optimized && settings.autoLoop;

            for (size_t i = 0; i < files.size(); ++i)
            {
                context.io.addJob ([post, i, envelope, file = files[i].probe.file, flag = stopFlag]
                {
                    auto probe = probeFile (file);
                    auto header = probe.ok ? analysis::readHeader (file, probe.info.frames) : analysis::HeaderData {};
                    std::vector<float> level;
                    if (probe.ok && envelope && ! flag->load())
                    {
                        analysis::FileInfo info;
                        juce::String unread;
                        if (const auto audio = analysis::readAudio (file, 0, probe.info.frames, info, unread))
                            level = levelEnvelope (*audio);
                    }
                    post ([i, probe = std::move (probe), header = std::move (header), level = std::move (level)] (DropOperation& op) mutable
                          { op.probed (i, std::move (probe), std::move (header), std::move (level)); });
                });
            }
        }

        float workProgress() const override
        {
            const auto probing = files.empty() ? 1.0f : 1.0f - (float) probesLeft / (float) files.size();
            if (jobs.empty())
                return 0.1f * probing;

            float sum = 0.0f;
            for (const auto& [id, done] : jobs)
                sum += done ? 1.0f : context.analysis.progress (id);
            const auto jobShare = sum / (float) jobs.size();

            return 0.1f + 0.9f * jobShare;
        }

        void stopWork() override
        {
            stopFlag->store (true);
            for (const auto& [id, done] : jobs)
                if (! done)
                    context.analysis.cancel (id);
        }

        void probed (size_t i, ProbedFile probe, analysis::HeaderData header, std::vector<float> level)
        {
            files[i].probe = std::move (probe);
            files[i].header = std::move (header);
            files[i].levelDb = std::move (level);
            if (--probesLeft == 0)
                allProbed();
        }

        void allProbed()
        {
            std::vector<size_t> ok;
            for (size_t i = 0; i < files.size(); ++i)
                if (files[i].probe.ok)
                    ok.push_back (i);

            if (ok.empty())
            {
                for (const auto& f : files)
                    note (f.probe.why);
                fail ("None of the files is audio Agate reads");
                return;
            }

            const auto single = settings.target == DropTarget::slice || settings.target == DropTarget::zonePerNote;
            if (single && ok.size() > 1)
            {
                note (countOf ((int) ok.size() - 1, "more file", "more files") + " left out: this target takes one file");
                ok.resize (1);
            }
            chosen = ok;

            if (settings.target == DropTarget::zonePerNote)
            {
                splitNotes();
                return;
            }

            const auto kinds = kindsFor (settings.target, settings);
            if (kinds == 0)
            {
                assemble();
                return;
            }

            for (auto i : chosen)
            {
                analysis::JobRequest request;
                request.sample = requestSample (files[i].probe);
                request.kinds = kinds;
                request.options = context.options;
                const auto id = submit<DropOperation> (std::move (request), [i] (DropOperation& op, const analysis::JobResult& r) { op.measuredFile (i, r); });
                jobs.emplace_back (id, false);
                jobOfFile[i] = jobs.size() - 1;
            }
        }

        void measuredFile (size_t i, const analysis::JobResult& r)
        {
            if (r.status == analysis::JobResult::Status::cancelled)
                return;

            files[i].result = r;
            jobs[jobOfFile[i]].second = true;

            if (std::any_of (jobs.begin(), jobs.end(), [] (const auto& j) { return ! j.second; }))
                return;

            assemble();
        }

        void splitNotes()
        {
            const auto& f = files[chosen.front()];
            analysis::ZonePerNoteOptions o;
            o.dropKey = settings.key.value_or (defaultDropKey (settings.target, context.target.current()));
            o.cropThresholdDb = context.options.cropThresholdDb;

            auto post = poster<DropOperation>();
            context.io.addJob ([post, o, file = f.probe.file, frames = f.probe.info.frames, flag = stopFlag]
            {
                analysis::FileInfo info;
                juce::String unread;
                std::vector<analysis::NoteZone> found;
                if (auto audio = analysis::readAudio (file, 0, frames, info, unread))
                    found = analysis::zonePerNote (*audio, o, {}, analysis::CancelToken { flag.get() });
                else if (unread.isEmpty())
                    unread = "cannot be read";
                post ([found = std::move (found), unread] (DropOperation& op) mutable { op.split (std::move (found), unread); });
            });
        }

        void split (std::vector<analysis::NoteZone> found, const juce::String& unread)
        {
            if (stopFlag->load())
                return;
            if (found.empty())
            {
                fail (files[chosen.front()].probe.file.getFileName() + ": " + (unread.isNotEmpty() ? unread : juce::String ("no notes found")));
                return;
            }
            noteZones = std::move (found);
            assemble();
        }

        void assemble()
        {
            std::vector<DroppedFile> used;
            for (auto i : chosen)
                used.push_back (files[i]);
            for (const auto& f : files)
                if (! f.probe.ok)
                    note (f.probe.why);

            const auto doc = context.target.documentFile();
            const auto key = settings.key.value_or (defaultDropKey (settings.target, context.target.current()));
            juce::StringArray found;

            if (settings.target == DropTarget::slice)
            {
                const auto& f = used.front();
                if (! f.result.has_value() || f.result->status != analysis::JobResult::Status::done || ! f.result->onsets.has_value())
                {
                    fail (f.probe.file.getFileName() + ": " + (f.result.has_value() ? f.result->why : juce::String ("not analysed")));
                    return;
                }
            }

            if (settings.target == DropTarget::optimized || settings.target == DropTarget::velocityStack)
            {
                const auto any = std::any_of (used.begin(), used.end(), [] (const DroppedFile& f)
                                              { return f.result.has_value() && f.result->status == analysis::JobResult::Status::done; });
                if (! any)
                {
                    const auto& f = used.front();
                    const auto reason = f.result.has_value() ? f.result->why : juce::String();
                    fail (reason.isEmpty() ? juce::String ("No file could be analysed")
                                           : "No file could be analysed: " + f.probe.file.getFileName() + ", " + reason);
                    return;
                }
            }

            commit ([&] (engine::Instrument current)
            {
                auto after = build (std::move (current), used, key, doc, found);
                for (const auto& r : found)
                    note (r);
                return after;
            });
        }

        engine::Instrument build (engine::Instrument current, const std::vector<DroppedFile>& used, int key, const juce::File& doc,
                                  juce::StringArray& found)
        {
            auto& random = context.random;
            const auto& options = context.options;

            switch (settings.target)
            {
                case DropTarget::chromatic:
                    return assembleChromatic (std::move (current), used, key, doc, random, found);
                case DropTarget::optimized:
                    return assembleOptimized (std::move (current), used, settings, options, doc, random, found);
                case DropTarget::velocityStack:
                    return assembleVelocityStack (std::move (current), used, key, options, doc, random, found);
                case DropTarget::slice:
                {
                    const auto& f = used.front();
                    const auto& r = *f.result;
                    const auto sliceSettings = current.quick.has_value() ? current.quick->slice : engine::QuickSettings::Slice {};
                    const auto seconds = (double) f.probe.info.frames / std::max (1.0, f.probe.info.rate);
                    const auto tempo = analysis::fileTempo (r.header, f.probe.file.getFileName(), seconds, settings.hostTempo.value_or (120.0));
                    const auto markers = sliceMarkersFor (sliceSettings, *r.onsets, 0, f.probe.info.frames, f.probe.info.rate, tempo);
                    return assembleSlice (std::move (current), f, markers, sliceFlex (tempo, sliceSettings.method), settings.key, doc,
                                          random, found);
                }
                case DropTarget::zonePerNote:
                    return assembleZonePerNote (std::move (current), used.front(), noteZones, key, doc, random, found);
            }
            return current;
        }

        DropSettings settings;
        std::vector<DroppedFile> files;
        std::vector<size_t> chosen;
        std::vector<std::pair<analysis::JobId, bool>> jobs;
        std::map<size_t, size_t> jobOfFile;
        std::vector<analysis::NoteZone> noteZones;
        std::shared_ptr<std::atomic<bool>> stopFlag = std::make_shared<std::atomic<bool>> (false);
        int probesLeft = 0;
    };
} // namespace

std::shared_ptr<Operation> startDrop (Context& context, std::vector<juce::File> files, const DropSettings& settings)
{
    if (files.empty())
        return finishedOperation (context, "Drop", nullptr, "Nothing was dropped");

    auto op = std::make_shared<DropOperation> (context, std::move (files), settings);
    op->start();
    return op;
}

} // namespace agate::build
