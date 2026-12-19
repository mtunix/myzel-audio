#include "plugin/InstrumentBuilder.h"

#include "dsp/build/FlexRender.h"
#include "dsp/build/Quick.h"
#include "dsp/build/QuickSlicing.h"
#include "dsp/build/SliceMidi.h"
#include "formats/Import.h"
#include "formats/Multisample.h"
#include "formats/Relink.h"
#include "plugin/PluginProcessor.h"

#include <algorithm>
#include <utility>

namespace agate
{

namespace
{
    /** One undo step: the whole instrument before and after, each applied through the processor. */
    class InstrumentEditAction final : public juce::UndoableAction
    {
    public:
        InstrumentEditAction (AgateProcessor& p, build::InstrumentEdit e, juce::File doc, bool appliedAlready = false)
            : processor (p), edit (std::move (e)), documentFile (std::move (doc)),
              generation (p.getInstrumentHost().loadGeneration()), skipFirstPerform (appliedAlready)
        {
        }

        bool perform() override
        {
            if (std::exchange (skipFirstPerform, false))
                return true;
            return apply (edit.after);
        }
        bool undo() override { return apply (edit.before); }

        int getSizeInUnits() override { return 1 + (int) (edit.before.groups.size() + edit.after.groups.size()); }

    private:
        // A whole-instrument step posted over a document that is loading, or one that replaced it, would bring the old instrument back.
        bool apply (const engine::Instrument& instrument)
        {
            const auto& host = processor.getInstrumentHost();
            if (host.isLoading() || host.loadGeneration() != generation)
                return false;
            processor.setInstrumentData (instrument, documentFile);
            return true;
        }

        AgateProcessor& processor;
        build::InstrumentEdit edit;
        juce::File documentFile;
        std::uint64_t generation = 0;
        bool skipFirstPerform = false;
    };

    bool sameReference (const engine::SampleRef& a, const engine::SampleRef& b)
    {
        return a.path == b.path && a.absolutePath == b.absolutePath && a.fingerprint == b.fingerprint && a.container == b.container;
    }

    /** The edit a relink makes: each sample found gets the file's paths and fingerprint, unless the user changed its reference meanwhile. */
    engine::Instrument relinked (engine::Instrument current, const engine::Instrument& searched, const std::vector<formats::SampleLocation>& found,
                                 const juce::File& documentFile)
    {
        std::vector<formats::SampleLocation> fixed;
        for (const auto& l : found)
        {
            const auto* now = current.findSample (l.sampleId);
            const auto* then = searched.findSample (l.sampleId);
            if (l.status == formats::SampleStatus::found && now != nullptr && then != nullptr && sameReference (*now, *then))
                fixed.push_back (l);
        }
        formats::rebaseSamplePaths (current, fixed, documentFile);
        return current;
    }

    /** Relink steps 2 to 5 (../formats/NOTES.md, Relink) on the relink job's thread; one undo step for every sample found. */
    class RelinkOperation final : public build::Operation
    {
    public:
        RelinkOperation (build::Context& c, AgateProcessor& p) : Operation (c, "Relink samples"), processor (p) {}

        ~RelinkOperation() override { job.stop(); }

        void start (const juce::Array<juce::File>& folders, std::shared_ptr<formats::relink::Progress> searchProgress)
        {
            progress = std::move (searchProgress);
            auto& host = processor.getInstrumentHost();
            if (host.isLoading() || host.pendingEdit().has_value())
            {
                fail ("An instrument is loading: relink once it has loaded");
                return;
            }

            searched = host.instrument();
            documentFile = host.documentFile();
            const auto locations = host.sampleLocations();
            before = locations;

            auto post = poster<RelinkOperation>();
            job.start (searched, locations, folders, formats::relink::loadMemory(), [post, folders] (formats::relink::Outcome o)
            {
                // Remembered on the job's thread: the memory file is the user's settings, never the message thread's work.
                if (! o.cancelled)
                    formats::relink::remember (o.learnt, folders);
                auto shared = std::make_shared<formats::relink::Outcome> (std::move (o));
                post ([shared] (RelinkOperation& self) { self.finishWith (*shared); });
            }, progress);
        }

        const formats::relink::Outcome& outcome() const noexcept { return result; }

    private:
        float workProgress() const override { return progress != nullptr ? progress->fraction() : 0.0f; }
        void stopWork() override { job.cancel(); }

        void finishWith (const formats::relink::Outcome& o)
        {
            result = o;
            if (o.cancelled)
                return;

            for (const auto& item : o.report.items)
                note (item.message.isNotEmpty() ? item.what + " " + item.where + ": " + item.message : item.code);

            // Only what the search found: a sample found before keeps its reference as it is.
            std::vector<formats::SampleLocation> found;
            for (const auto& l : o.locations)
            {
                const auto was = std::find_if (before.begin(), before.end(), [&] (const formats::SampleLocation& b) { return b.sampleId == l.sampleId; });
                if (l.status == formats::SampleStatus::found && (was == before.end() || was->status != formats::SampleStatus::found))
                    found.push_back (l);
            }

            if (found.empty())
            {
                finishUnchanged();
                return;
            }

            commit ([this, found] (engine::Instrument current) { return relinked (std::move (current), searched, found, documentFile); });
        }

        AgateProcessor& processor;
        formats::relink::Job job;
        std::shared_ptr<formats::relink::Progress> progress;
        engine::Instrument searched;
        juce::File documentFile;
        std::vector<formats::SampleLocation> before;
        formats::relink::Outcome result;
    };

    juce::File recordFolderFor (const juce::File& documentFile)
    {
        if (documentFile != juce::File())
            return documentFile.getParentDirectory().getChildFile ("Recordings");
        return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Agate").getChildFile ("Recordings");
    }
} // namespace

InstrumentBuilder::InstrumentBuilder (AgateProcessor& p) : processor (p)
{
    analysisPort = std::make_unique<build::ClientPort> (build::sharedAnalysisService());
    ctx.reset (new build::Context { *this, *analysisPort, mailbox, io, random, {}, {},
                                    juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Agate") });
}

InstrumentBuilder::~InstrumentBuilder()
{
    stopTimer();
    for (auto& op : operations)
        op->cancel();
    operations.clear();
    io.removeAllJobs (true, 10000);
}

// The newest posted data: an edit applies only once its new samples are located, and the next operation must build on it.
engine::Instrument InstrumentBuilder::current() const { return processor.getInstrumentData(); }

juce::File InstrumentBuilder::documentFile() const { return processor.getInstrumentHost().latestDocumentFile(); }

juce::File InstrumentBuilder::sampleFile (const juce::String& sampleId) const
{
    for (const auto& location : processor.getInstrumentHost().sampleLocations())
        if (location.sampleId == sampleId && location.status == formats::SampleStatus::found)
            return location.file;

    // A sample an edit added moments ago has no location yet: the path the operation gave it.
    if (const auto latest = current(); const auto* sample = latest.findSample (sampleId))
        if (const juce::File file (sample->absolutePath); juce::File::isAbsolutePath (sample->absolutePath) && file.existsAsFile())
            return file;
    return {};
}

juce::UndoManager& InstrumentBuilder::undoManager() noexcept { return processor.getUndoManager(); }

void InstrumentBuilder::commit (build::InstrumentEdit edit)
{
    const auto name = edit.name;
    auto& undo = undoManager();
    undo.beginNewTransaction (name);
    undo.perform (new InstrumentEditAction (processor, std::move (edit), documentFile()), name);
}

void InstrumentBuilder::aboutToCommit()
{
    if (beforeCommit != nullptr)
        beforeCommit();
}

bool InstrumentBuilder::commitEdit (const juce::String& name, engine::Instrument before, engine::Instrument after, bool applied)
{
    if (processor.getInstrumentHost().isLoading() || before == after)
        return false;

    build::InstrumentEdit edit;
    edit.name = name;
    edit.before = std::move (before);
    edit.after = std::move (after);

    auto& undo = undoManager();
    undo.beginNewTransaction (name);
    return undo.perform (new InstrumentEditAction (processor, std::move (edit), documentFile(), applied), name);
}

std::uint64_t InstrumentBuilder::loadGeneration() const { return processor.getInstrumentHost().loadGeneration(); }

bool InstrumentBuilder::loading() const { return processor.getInstrumentHost().isLoading(); }

void InstrumentBuilder::instrumentLoaded()
{
    undoManager().clearUndoHistory();
}

std::shared_ptr<build::Operation> InstrumentBuilder::keep (std::shared_ptr<build::Operation> op)
{
    if (op != nullptr && ! op->finished())
    {
        operations.push_back (op);
        startTimerHz (10);
    }
    return op;
}

void InstrumentBuilder::timerCallback()
{
    if (auto r = recording.lock())
        r->poll();

    operations.erase (std::remove_if (operations.begin(), operations.end(), [] (const auto& op) { return op->finished(); }),
                      operations.end());
    if (operations.empty())
        stopTimer();
}

int InstrumentBuilder::deliverPending()
{
    const auto ran = mailbox.deliver() + analysisPort->deliver();
    if (auto r = recording.lock())
        r->poll();
    return ran;
}

std::optional<double> InstrumentBuilder::hostTempo() const
{
    const auto bpm = processor.getHostTempo();
    return bpm > 0.0 ? std::optional<double> (bpm) : std::nullopt;
}

std::shared_ptr<build::Operation> InstrumentBuilder::drop (std::vector<juce::File> files, const build::DropSettings& settings)
{
    // One instrument file dropped alone opens as the instrument (PLAN.md, Two depths: drop a multisample format).
    // Told by its name, or a folder holding multisample.xml: the message thread opens no file.
    if (files.size() == 1)
    {
        const auto& f = files.front();
        const auto isInstrument = f.isDirectory() ? f.getChildFile (formats::multisample::xmlEntry).existsAsFile()
                                                  : formats::instrumentFormatOfName (f.getFileName()).has_value();
        if (isInstrument)
        {
            // Finished before the load is posted: a load pending refuses any commit, even an unchanged one.
            auto op = build::finishedOperation (*ctx, "Open " + f.getFileNameWithoutExtension(), [] (engine::Instrument i) { return i; });
            processor.openInstrument (f);
            return op;
        }
    }

    auto s = settings;
    if (! s.hostTempo.has_value())
        s.hostTempo = hostTempo();
    return keep (build::startDrop (*ctx, std::move (files), s));
}

std::shared_ptr<build::Operation> InstrumentBuilder::setQuickMode (engine::QuickMode mode)
{
    return keep (build::startModeSwitch (*ctx, mode, hostTempo()));
}

std::shared_ptr<build::Operation> InstrumentBuilder::slice (const engine::QuickSettings::Slice& settings)
{
    return keep (build::startSlicing (*ctx, settings, hostTempo()));
}

std::shared_ptr<build::Operation> InstrumentBuilder::setSliceSettings (const engine::QuickSettings::Slice& settings)
{
    int unmapped = 0;
    const auto after = build::applySliceSettings (current(), settings, random, &unmapped);
    if (unmapped > 0)
        return build::finishedOperation (*ctx, "Slice settings", nullptr,
                                         juce::String (unmapped) + " slices would fall beyond key 127: choose a lower start key");
    return build::finishedOperation (*ctx, "Slice settings", [&] (engine::Instrument) { return after; });
}

std::shared_ptr<build::Operation> InstrumentBuilder::analyseZones (const std::vector<juce::String>& zoneIds, build::ZoneJob job,
                                                                   const build::ZoneJobSettings& settings)
{
    zoneJobs.erase (std::remove_if (zoneJobs.begin(), zoneJobs.end(), [] (const ZoneJobRun& r)
                                    { const auto op = r.operation.lock(); return op == nullptr || op->finished(); }),
                    zoneJobs.end());

    std::shared_ptr<build::Operation> after;
    for (const auto& run : zoneJobs)
        if (std::any_of (zoneIds.begin(), zoneIds.end(), [&] (const juce::String& id)
                         { return std::find (run.zoneIds.begin(), run.zoneIds.end(), id) != run.zoneIds.end(); }))
            after = run.operation.lock();

    auto op = keep (build::startZoneAnalysis (*ctx, zoneIds, job, settings, after));
    if (op != nullptr && ! op->finished())
        zoneJobs.push_back ({ op, zoneIds });
    return op;
}

std::shared_ptr<build::Operation> InstrumentBuilder::cropToNewFile (const juce::String& zoneId)
{
    return keep (build::startCropToFile (*ctx, zoneId));
}

std::shared_ptr<build::Operation> InstrumentBuilder::renderFlex (const juce::String& zoneId)
{
    return keep (build::startRenderFlex (*ctx, zoneId, hostTempo()));
}

std::shared_ptr<build::Operation> InstrumentBuilder::liveFlex (const juce::String& zoneId)
{
    return build::liveFlex (*ctx, zoneId);
}

std::shared_ptr<build::Operation> InstrumentBuilder::openAsInstrument()
{
    return build::finishedOperation (*ctx, "Open as instrument", [] (engine::Instrument i) { return build::openAsInstrument (std::move (i)); });
}

std::shared_ptr<build::RecordOperation> InstrumentBuilder::record()
{
    if (auto r = recording.lock(); r != nullptr && ! r->finished())
        return r;

    const auto settings = [this]
    {
        const auto i = current();
        return i.quick.has_value() ? i.quick->record : engine::QuickSettings::Record {};
    }();

    ctx->recordFolder = recordFolderFor (documentFile());
    auto op = build::RecordOperation::start (*ctx, processor.getRecorder(), settings, processor.isRecordInputOn());
    recording = op;
    keep (op);
    return op;
}

void InstrumentBuilder::stopRecording()
{
    if (auto r = recording.lock())
        r->stopRecording();
}

std::shared_ptr<build::Operation> InstrumentBuilder::relink (const juce::Array<juce::File>& folders,
                                                             std::function<void (const formats::relink::Outcome&)> onOutcome,
                                                             std::shared_ptr<formats::relink::Progress> progress)
{
    auto op = std::make_shared<RelinkOperation> (*ctx, processor);
    if (onOutcome != nullptr)
        op->onFinished = [onOutcome] (const build::Operation& o) { onOutcome (static_cast<const RelinkOperation&> (o).outcome()); };
    op->start (folders, progress != nullptr ? std::move (progress) : std::make_shared<formats::relink::Progress>());
    return keep (op);
}

std::shared_ptr<build::Operation> InstrumentBuilder::acceptRelinkOffer (const formats::relink::Offer& offer)
{
    const auto searched = processor.getInstrumentHost().instrument();
    auto locations = processor.getInstrumentHost().sampleLocations();
    formats::relink::acceptChanged (locations, offer);
    std::vector<formats::SampleLocation> accepted;
    for (const auto& l : locations)
        if (l.sampleId == offer.sampleId && l.status == formats::SampleStatus::found)
            accepted.push_back (l);

    const auto documentFile = processor.getInstrumentHost().documentFile();
    return build::finishedOperation (*ctx, "Use changed sample", [&] (engine::Instrument current)
                                     { return relinked (std::move (current), searched, accepted, documentFile); });
}

juce::File InstrumentBuilder::dragMidi()
{
    const auto bpm = hostTempo();
    return build::writeSliceMidi (current(), bpm.value_or (0.0), ctx->tempFolder);
}

} // namespace agate
