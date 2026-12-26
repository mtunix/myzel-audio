#include "dsp/build/Record.h"

#include "dsp/build/Quick.h"
#include "dsp/engine/InstrumentModel.h"
#include "dsp/stream/CleanSamples.h"

#include <juce_audio_formats/juce_audio_formats.h>

namespace agate::build
{

juce::Result writeTake (const RecordBuffer::Take& take, const juce::File& file)
{
    if (! file.getParentDirectory().createDirectory())
        return juce::Result::fail ("Cannot create " + file.getParentDirectory().getFullPathName());

    juce::TemporaryFile temp (file);
    {
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (temp.getFile());
        if (! static_cast<juce::FileOutputStream&> (*stream).openedOk())
            return juce::Result::fail ("Cannot write " + file.getFullPathName());

        const auto options = juce::AudioFormatWriterOptions()
                                 .withSampleRate (take.rate)
                                 .withNumChannels (2)
                                 .withBitsPerSample (32)
                                 .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);

        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor (stream, options);
        if (writer == nullptr)
            return juce::Result::fail ("Cannot write a WAV file at " + juce::String (take.rate) + " Hz");

        // The take as it is played: what the loader would silence goes into the file as 0.
        auto left = take.left, right = take.right;
        stream::cleanSamples (left.data(), (int) left.size());
        stream::cleanSamples (right.data(), (int) right.size());

        const float* channels[] { left.data(), right.data() };
        if (! writer->writeFromFloatArrays (channels, 2, (int) left.size()))
            return juce::Result::fail ("Writing " + file.getFileName() + " failed");
    }

    if (! temp.overwriteTargetFileWithTemporary())
        return juce::Result::fail ("Cannot write " + file.getFullPathName());
    return juce::Result::ok();
}

juce::File takeFile (const juce::File& folder)
{
    const auto now = juce::Time::getCurrentTime();
    return folder.getChildFile ("Recording " + now.formatted ("%Y-%m-%d %H-%M-%S") + ".wav").getNonexistentSibling (false);
}

engine::Instrument loadRecording (engine::Instrument instrument, const ProbedFile& probed, const std::optional<analysis::PitchResult>& pitch,
                                  const juce::File& documentFile, juce::Random& random)
{
    const auto quick = quickView (instrument).has_value();
    const auto sampleId = addSample (instrument, probed, documentFile, random);

    engine::Zone z;
    const auto taken = engine::idsOf (instrument, engine::IdKind::zone);
    z.id = engine::drawId (engine::IdKind::zone, random, [&] (const juce::String& id) { return taken.contains (id); });
    z.name = displayName (probed.file);
    z.sampleId = sampleId;
    if (pitch.has_value() && pitch->confident)
    {
        z.rootKey = pitch->rootKey;
        z.fineTune = pitch->fineTune;
    }
    z.handle = engine::newHandle();

    if (quick)
    {
        auto& group = instrument.groups.front();
        group.zones.clear();
        group.zones.push_back (std::move (z));

        auto& q = quickSettings (instrument);
        q.mode = engine::QuickMode::classic;
        q.unknown.erase ("classic", "zones");
        q.unknown.erase ("slice", "zones");
        dropUnusedSamples (instrument);
        return instrument;
    }

    const auto groupIds = engine::idsOf (instrument, engine::IdKind::group);
    engine::Group g;
    g.id = engine::drawId (engine::IdKind::group, random, [&] (const juce::String& id) { return groupIds.contains (id); });
    g.name = "Recording";
    g.tint = (int) instrument.groups.size();
    g.handle = engine::newHandle();
    g.zones.push_back (std::move (z));
    instrument.groups.push_back (std::move (g));
    return instrument;
}

//==============================================================================
RecordOperation::RecordOperation (Context& c, RecordBuffer& r) : Operation (c, "Record"), recorder (r) {}

std::shared_ptr<RecordOperation> RecordOperation::start (Context& context, RecordBuffer& recorder,
                                                         const engine::QuickSettings::Record& settings, bool inputOn)
{
    auto op = std::make_shared<RecordOperation> (context, recorder);

    if (! inputOn)
        op->fail ("The Record input is off: switch it on in the host's routing");
    else if (! recorder.arm (settings.maxSeconds, settings.start == engine::RecordStart::threshold, settings.thresholdDb))
        op->fail ("The recorder is busy");
    else
    {
        op->armed = true;
        op->now = settings.start == engine::RecordStart::threshold ? Stage::waiting : Stage::recording;
    }

    return op;
}

float RecordOperation::workProgress() const
{
    switch (now)
    {
        case Stage::waiting: return 0.0f;
        case Stage::recording: return recorder.capacity() > 0 ? 0.5f * (float) recorder.framesRecorded() / (float) recorder.capacity() : 0.0f;
        case Stage::writing: return 0.5f;
        case Stage::analysing: return 0.6f + 0.4f * context.analysis.progress (job);
    }
    return 0.0f;
}

void RecordOperation::stopWork()
{
    if (armed && (now == Stage::waiting || now == Stage::recording))
        recorder.cancel();
    if (job != 0)
        context.analysis.cancel (job);
}

void RecordOperation::stopRecording()
{
    if (finished() || (now != Stage::waiting && now != Stage::recording))
        return;

    recorder.stop();
    poll();
}

void RecordOperation::poll()
{
    if (finished() || (now != Stage::waiting && now != Stage::recording))
        return;

    const auto recorderState = recorder.state();
    if (recorderState == RecordBuffer::State::recording)
        now = Stage::recording;
    if (recorderState != RecordBuffer::State::finished)
        return;

    ended = recorder.end();
    auto take = recorder.takeFinished();
    if (! take.has_value())
    {
        if (ended == RecordBuffer::End::rateChanged)
            fail ("The sample rate changed before the take started");
        else
            fail ("Nothing was recorded");
        return;
    }

    if (ended == RecordBuffer::End::full)
        note ("The take reached its length limit");
    else if (ended == RecordBuffer::End::rateChanged)
        note ("The sample rate changed: the take keeps what was recorded before");

    now = Stage::writing;
    auto shared = std::make_shared<RecordBuffer::Take> (std::move (*take));
    const auto file = takeFile (context.recordFolder);
    auto post = poster<RecordOperation>();

    context.io.addJob ([shared, file, post]
    {
        const auto result = writeTake (*shared, file);
        auto p = result.wasOk() ? probeFile (file) : ProbedFile {};
        post ([result, file, p = std::move (p)] (RecordOperation& op) mutable { op.written (result, file, std::move (p)); });
    });
}

void RecordOperation::written (const juce::Result& result, const juce::File& file, ProbedFile p)
{
    if (result.failed())
    {
        fail (result.getErrorMessage());
        return;
    }
    if (! p.ok)
    {
        fail (p.why.isNotEmpty() ? p.why : file.getFileName() + ": could not be read back");
        return;
    }

    probed = std::move (p);
    now = Stage::analysing;

    analysis::JobRequest request;
    request.sample = requestSample (probed);
    request.kinds = analysis::pitch;
    request.options = context.options;
    job = submit<RecordOperation> (std::move (request), [] (RecordOperation& op, const analysis::JobResult& r) { op.measured (r); });
}

void RecordOperation::measured (const analysis::JobResult& r)
{
    if (r.status == analysis::JobResult::Status::cancelled)
        return;

    std::optional<analysis::PitchResult> pitch;
    if (r.status == analysis::JobResult::Status::done)
        pitch = r.pitch;

    if (r.status != analysis::JobResult::Status::done)
        note ("The take's pitch could not be measured (" + r.why + "): root 60");
    else if (! pitch.has_value() || ! pitch->confident)
        note ("No confident pitch in the take: root 60");

    commit ([&] (engine::Instrument current)
            { return loadRecording (std::move (current), probed, pitch, context.target.documentFile(), context.random); });
}

} // namespace agate::build
