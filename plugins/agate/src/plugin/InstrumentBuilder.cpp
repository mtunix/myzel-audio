#include "plugin/InstrumentBuilder.h"

#include "dsp/build/FlexRender.h"
#include "dsp/build/Quick.h"
#include "dsp/build/QuickSlicing.h"
#include "dsp/build/SliceMidi.h"
#include "plugin/PluginProcessor.h"

#include <algorithm>

namespace agate
{

namespace
{
    /** One undo step: the whole instrument before and after, each applied through the processor. */
    class InstrumentEditAction final : public juce::UndoableAction
    {
    public:
        InstrumentEditAction (AgateProcessor& p, build::InstrumentEdit e, juce::File doc)
            : processor (p), edit (std::move (e)), documentFile (std::move (doc)),
              generation (p.getInstrumentHost().loadGeneration())
        {
        }

        bool perform() override { return apply (edit.after); }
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

void InstrumentBuilder::commit (build::InstrumentEdit edit)
{
    const auto name = edit.name;
    undo.beginNewTransaction (name);
    undo.perform (new InstrumentEditAction (processor, std::move (edit), documentFile()), name);
}

std::uint64_t InstrumentBuilder::loadGeneration() const { return processor.getInstrumentHost().loadGeneration(); }

bool InstrumentBuilder::loading() const { return processor.getInstrumentHost().isLoading(); }

void InstrumentBuilder::instrumentLoaded()
{
    undo.clearUndoHistory();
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

juce::File InstrumentBuilder::dragMidi()
{
    const auto bpm = hostTempo();
    return build::writeSliceMidi (current(), bpm.value_or (0.0), ctx->tempFolder);
}

} // namespace agate
