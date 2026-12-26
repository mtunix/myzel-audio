#include "BuildKit.h"

#include "common/testing/Allocations.h"
#include "dsp/build/Quick.h"
#include "dsp/build/Record.h"
#include "support/ScratchFolder.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <limits>

using namespace agate;
using namespace agate::build;

namespace
{
    constexpr double rate = 48000.0;
    constexpr int block = 256;

    /** Feeds `blocks` blocks of a constant level on both channels. */
    void feed (RecordBuffer& r, float level, int blocks)
    {
        std::vector<float> l ((size_t) block, level), rr ((size_t) block, -level);
        const float* channels[] { l.data(), rr.data() };
        for (int b = 0; b < blocks; ++b)
            r.process (channels, 2, block);
    }
} // namespace

TEST_CASE ("The recorder records at once, stops on request and hands the take over once", "[build][record]")
{
    RecordBuffer r;
    CHECK_FALSE (r.arm (2.0f, false, -40.0f));      // before prepare
    r.prepare (rate);
    REQUIRE (r.arm (2.0f, false, -40.0f));
    CHECK (r.state() == RecordBuffer::State::recording);
    CHECK (r.capacity() == 96000);
    CHECK_FALSE (r.arm (2.0f, false, -40.0f));      // busy

    feed (r, 0.25f, 10);
    CHECK (r.framesRecorded() == 10 * block);
    r.stop();
    CHECK (r.state() == RecordBuffer::State::finished);
    CHECK (r.end() == RecordBuffer::End::stopped);

    const auto take = r.takeFinished();
    REQUIRE (take.has_value());
    CHECK (take->left.size() == (size_t) (10 * block));
    CHECK (juce::exactlyEqual (take->left[5], 0.25f));
    CHECK (juce::exactlyEqual (take->right[5], -0.25f));
    CHECK (juce::exactlyEqual (take->rate, rate));
    CHECK (r.state() == RecordBuffer::State::idle);
    CHECK_FALSE (r.takeFinished().has_value());
}

TEST_CASE ("The recorder waits for the threshold and keeps 10 ms before it", "[build][record]")
{
    RecordBuffer r;
    r.prepare (rate);
    REQUIRE (r.arm (2.0f, true, -20.0f));           // 0.1
    feed (r, 0.05f, 8);
    CHECK (r.state() == RecordBuffer::State::waiting);
    CHECK (r.framesRecorded() == 0);

    // The threshold crossed mid-block: the 480 frames before it, then the rest of the block.
    std::vector<float> l ((size_t) block, 0.05f);
    std::fill (l.begin() + 100, l.end(), 0.5f);
    const float* channels[] { l.data(), l.data() };
    r.process (channels, 2, block);
    CHECK (r.state() == RecordBuffer::State::recording);
    CHECK (r.framesRecorded() == 480 + (block - 100));

    r.stop();
    const auto take = r.takeFinished();
    REQUIRE (take.has_value());
    CHECK (juce::exactlyEqual (take->left[479], 0.05f));
    CHECK (juce::exactlyEqual (take->left[480], 0.5f));
}

TEST_CASE ("The recorder stops itself when full", "[build][record]")
{
    RecordBuffer r;
    r.prepare (1000.0);
    REQUIRE (r.arm (0.5f, false, -40.0f));          // clamped to the 1 s minimum
    CHECK (r.capacity() == 1000);
    feed (r, 0.1f, 10);
    CHECK (r.state() == RecordBuffer::State::finished);
    CHECK (r.end() == RecordBuffer::End::full);
    CHECK (r.framesRecorded() == 1000);
    feed (r, 0.1f, 2);
    CHECK (r.framesRecorded() == 1000);
    CHECK (r.takeFinished()->left.size() == 1000);
}

TEST_CASE ("A rate change ends a take at its old rate and disarms a waiting one", "[build][record]")
{
    RecordBuffer r;
    r.prepare (rate);
    REQUIRE (r.arm (2.0f, false, -40.0f));
    feed (r, 0.1f, 4);
    r.prepare (44100.0);
    CHECK (r.state() == RecordBuffer::State::finished);
    CHECK (r.end() == RecordBuffer::End::rateChanged);
    const auto take = r.takeFinished();
    REQUIRE (take.has_value());
    CHECK (juce::exactlyEqual (take->rate, rate));
    CHECK (take->left.size() == (size_t) (4 * block));

    REQUIRE (r.arm (2.0f, true, -20.0f));
    CHECK (juce::exactlyEqual (r.rate(), 44100.0));
    r.prepare (rate);
    CHECK (r.end() == RecordBuffer::End::rateChanged);
    CHECK_FALSE (r.takeFinished().has_value());
    CHECK (r.state() == RecordBuffer::State::idle);

    // The same rate again leaves a take running.
    REQUIRE (r.arm (2.0f, false, -40.0f));
    r.prepare (rate);
    CHECK (r.state() == RecordBuffer::State::recording);
}

TEST_CASE ("The recorder's audio side never allocates", "[build][record][realtime]")
{
    RecordBuffer r;
    r.prepare (rate);
    REQUIRE (r.arm (1.0f, true, -20.0f));

    std::vector<float> quiet ((size_t) block, 0.01f), loud ((size_t) block, 0.9f);
    const float* q[] { quiet.data(), quiet.data() };
    const float* l[] { loud.data(), loud.data() };

    myzel::testing::CountAllocations count;
    for (int b = 0; b < 4; ++b)
        r.process (q, 2, block);
    for (int b = 0; b < 400; ++b)
        r.process (l, 2, block);
    r.process (nullptr, 0, block);
    count.stop();

    CHECK (count.count() == 0);
    CHECK (r.end() == RecordBuffer::End::full);
}

TEST_CASE ("A take is written as a float WAV and loads into Classic", "[build][record]")
{
    const agate::testing::ScratchFolder scratch ("agate-record");
    const auto& dir = scratch.getFolder();
    RecordBuffer::Take take;
    take.rate = rate;
    take.left.assign (4800, 0.0f);
    take.right.assign (4800, 0.0f);
    for (size_t i = 0; i < take.left.size(); ++i)
        take.left[i] = take.right[i] = 0.5f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * (double) i / rate);

    const auto file = takeFile (dir);
    CHECK (file.getFileName().startsWith ("Recording "));
    REQUIRE (writeTake (take, file).wasOk());

    const auto probe = probeFile (file);
    REQUIRE (probe.ok);
    CHECK (probe.info.frames == 4800);
    CHECK (juce::exactlyEqual (probe.info.rate, rate));
    CHECK (probe.info.bits == 32);

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    REQUIRE (reader != nullptr);
    juce::AudioBuffer<float> back (2, 4800);
    reader->read (&back, 0, 4800, 0, true, true);
    CHECK (juce::exactlyEqual (back.getSample (0, 1000), take.left[1000]));

    juce::Random random (1);
    analysis::PitchResult pitch;
    pitch.confident = true;
    pitch.rootKey = 57;
    pitch.fineTune = -3.0f;

    // A Quick instrument has its sound replaced; a mapped one gets a group.
    auto empty = engine::newInstrument (random);
    const auto quick = loadRecording (empty, probe, pitch, {}, random);
    REQUIRE (quick.groups.size() == 1);
    REQUIRE (quick.groups.front().zones.size() == 1);
    CHECK (quick.groups.front().zones.front().rootKey == 57);
    CHECK (quick.quick->mode == engine::QuickMode::classic);
    CHECK (quickView (quick)->mode == engine::QuickMode::classic);

    const auto again = loadRecording (quick, probe, std::nullopt, {}, random);
    CHECK (again.groups.front().zones.front().rootKey == 60);
    CHECK (again.samples.size() == 1);

    auto mapped = quick;
    mapped.groups.front().zones.push_back (mapped.groups.front().zones.front());
    mapped.groups.front().zones.back().id = "z00000098";
    const auto added = loadRecording (mapped, probe, pitch, {}, random);
    CHECK (added.groups.size() == 2);
    CHECK (added.groups.back().name == "Recording");
}

TEST_CASE ("Record follows the take, writes it, finds its root and commits once", "[build][record]")
{
    build::testing::ValueTarget target;
    build::testing::FakeAnalysis analysis;
    analysis.answer = [] (const analysis::JobRequest& request)
    {
        analysis::JobResult r;
        r.status = analysis::JobResult::Status::done;
        r.frames = request.sample.info.has_value() ? request.sample.info->frames : 0;
        analysis::PitchResult p;
        p.voiced = p.confident = true;
        p.rootKey = 62;
        r.pitch = p;
        return r;
    };
    const agate::testing::ScratchFolder scratch ("agate-record");
    build::testing::Rig rig (analysis, target);
    rig.context.recordFolder = scratch.getFolder();

    RecordBuffer recorder;
    recorder.prepare (rate);

    engine::QuickSettings::Record settings;
    CHECK (RecordOperation::start (rig.context, recorder, settings, false)->status() == Operation::Status::failed);

    auto op = RecordOperation::start (rig.context, recorder, settings, true);
    REQUIRE_FALSE (op->finished());
    feed (recorder, 0.3f, 20);
    op->poll();
    CHECK (op->stage() == RecordOperation::Stage::recording);
    op->stopRecording();
    CHECK (op->stage() == RecordOperation::Stage::writing);

    REQUIRE (build::testing::pump (rig.mailbox, [&] { return analysis.deliver(); }, *op));
    CHECK (op->status() == Operation::Status::done);
    REQUIRE (target.edits.size() == 1);
    const auto& zone = target.instrument.groups.front().zones.front();
    CHECK (zone.rootKey == 62);
    CHECK (target.instrument.samples.front().info->frames == 20 * block);
    CHECK (rig.context.recordFolder.getNumberOfChildFiles (juce::File::findFiles) == 1);
    CHECK (analysis.requests.size() == 1);
    CHECK (analysis.requests.front().kinds == analysis::pitch);

    // Cancelled while waiting: nothing committed, the recorder free again.
    settings.start = engine::RecordStart::threshold;
    auto waiting = RecordOperation::start (rig.context, recorder, settings, true);
    feed (recorder, 0.001f, 4);
    waiting->cancel();
    CHECK (waiting->status() == Operation::Status::cancelled);
    CHECK (recorder.state() == RecordBuffer::State::idle);
    CHECK (target.edits.size() == 1);
}

TEST_CASE ("Stop ends a take from whichever state the audio thread left it in", "[build][record]")
{
    RecordBuffer waiting;
    waiting.prepare (48000.0);
    REQUIRE (waiting.arm (1.0f, true, -20.0f));
    waiting.stop();
    CHECK (waiting.state() == RecordBuffer::State::finished);
    CHECK (waiting.end() == RecordBuffer::End::cancelled);

    // The threshold crossed: the same stop ends a recording take.
    RecordBuffer crossed;
    crossed.prepare (48000.0);
    REQUIRE (crossed.arm (1.0f, true, -20.0f));
    std::vector<float> loud (64, 0.5f);
    const float* channels[] { loud.data(), loud.data() };
    crossed.process (channels, 2, 64);
    REQUIRE (crossed.state() == RecordBuffer::State::recording);
    crossed.stop();
    CHECK (crossed.state() == RecordBuffer::State::finished);
    CHECK (crossed.end() == RecordBuffer::End::stopped);
}

TEST_CASE ("A take's NaN, infinity and huge values are written as 0", "[build][record][badsamples]")
{
    const agate::testing::ScratchFolder scratch ("agate-record");
    RecordBuffer::Take take;
    take.rate = rate;
    take.left.assign (4800, 0.25f);
    take.right.assign (4800, -0.25f);
    take.left[100] = std::numeric_limits<float>::quiet_NaN();
    take.right[200] = std::numeric_limits<float>::infinity();
    take.left[300] = -3.0e38f;

    const auto file = takeFile (scratch.getFolder());
    REQUIRE (writeTake (take, file).wasOk());

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    REQUIRE (reader != nullptr);
    juce::AudioBuffer<float> back (2, 4800);
    reader->read (&back, 0, 4800, 0, true, true);
    for (int i = 0; i < 4800; ++i)
    {
        CHECK (juce::exactlyEqual (back.getSample (0, i), i == 100 || i == 300 ? 0.0f : 0.25f));
        CHECK (juce::exactlyEqual (back.getSample (1, i), i == 200 ? 0.0f : -0.25f));
    }
}
