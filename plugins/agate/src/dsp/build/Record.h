#pragma once

#include "dsp/build/Operation.h"
#include "dsp/build/RecordBuffer.h"
#include "dsp/build/Samples.h"

#include <memory>
#include <optional>

// Quick's Record mode as an operation (NOTES.md, Record): it arms the recorder, follows the take,
// writes it as a WAV file off the message thread, finds its root and loads it into Classic as one
// edit. Message thread.

namespace agate::build
{

/** Writes a take as a 32-bit float stereo WAV through a temporary file. Background thread. */
juce::Result writeTake (const RecordBuffer::Take&, const juce::File&);

/** A new, unused file name for a take in `folder`: "Recording <date> <time>.wav". */
juce::File takeFile (const juce::File& folder);

/**
    The recording as the Quick sound in Classic: an instrument that reads as Quick has its zones
    replaced (its mode stashes cleared, unused samples dropped); any other gets a new group
    "Recording". One zone over the whole file and the keyboard, its root from a confident pitch,
    else 60.
*/
engine::Instrument loadRecording (engine::Instrument, const ProbedFile&, const std::optional<analysis::PitchResult>&,
                                  const juce::File& documentFile, juce::Random&);

class RecordOperation final : public Operation
{
public:
    enum class Stage { waiting, recording, writing, analysing };

    /**
        Arms `recorder` with the settings (the length limit, now or on a threshold); fails when the
        Record input is off (`inputOn`) or the recorder is busy. poll() follows the take.
    */
    static std::shared_ptr<RecordOperation> start (Context&, RecordBuffer&, const engine::QuickSettings::Record&, bool inputOn);

    RecordOperation (Context&, RecordBuffer&);

    /** Message thread, on a timer: takes the finished take and starts writing it. */
    void poll();

    /** Ends the take; writing and loading follow. */
    void stopRecording();

    Stage stage() const noexcept { return now; }
    std::int64_t framesRecorded() const noexcept { return recorder.framesRecorded(); }

private:
    float workProgress() const override;
    void stopWork() override;

    void written (const juce::Result&, const juce::File&, ProbedFile);
    void measured (const analysis::JobResult&);

    RecordBuffer& recorder;
    Stage now = Stage::waiting;
    ProbedFile probed;
    analysis::JobId job = 0;
    RecordBuffer::End ended = RecordBuffer::End::none;
    bool armed = false;                     // this operation armed the recorder: only then does a cancel stop it
};

} // namespace agate::build
