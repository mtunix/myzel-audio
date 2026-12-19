#pragma once

#include "dsp/build/ClientPort.h"
#include "dsp/build/Drop.h"
#include "dsp/build/Record.h"
#include "dsp/build/ZoneAnalysis.h"

#include <juce_data_structures/juce_data_structures.h>
#include <juce_events/juce_events.h>

#include <memory>
#include <optional>
#include <vector>

namespace agate
{

class AgateProcessor;

/**
    The instrument-building operations for the editor and the browser (src/dsp/build/NOTES.md): drops,
    Quick's modes and slicing, Record and Drag MIDI, run against the processor's instrument, each
    ending in one undo step. Message thread; one per processor.
*/
class InstrumentBuilder final : private build::EditTarget,
                                private juce::Timer
{
public:
    explicit InstrumentBuilder (AgateProcessor&);
    ~InstrumentBuilder() override;

    std::shared_ptr<build::Operation> drop (std::vector<juce::File>, const build::DropSettings&);
    std::shared_ptr<build::Operation> setQuickMode (engine::QuickMode);
    std::shared_ptr<build::Operation> slice (const engine::QuickSettings::Slice&);

    /** Re-keys, fades or gates the slice set without new markers; refused when the slices no longer fit the keyboard. */
    std::shared_ptr<build::Operation> setSliceSettings (const engine::QuickSettings::Slice&);

    /** Find root key, Auto-loop (the next candidate on repeat), Crop or Normalise on existing zones. */
    std::shared_ptr<build::Operation> analyseZones (const std::vector<juce::String>& zoneIds, build::ZoneJob,
                                                    const build::ZoneJobSettings& = {});

    /** Crop to new file: the zone's region with its fades as a new file beside the instrument, which the zone then plays. */
    std::shared_ptr<build::Operation> cropToNewFile (const juce::String& zoneId);

    /** Render Flex: the zone stretched into a file it then plays as plain audio; liveFlex undoes that. */
    std::shared_ptr<build::Operation> renderFlex (const juce::String& zoneId);
    std::shared_ptr<build::Operation> liveFlex (const juce::String& zoneId);

    /** Quick's More: the same instrument in the full editor (the identity on the data). */
    std::shared_ptr<build::Operation> openAsInstrument();

    /** Arms the recorder with Quick's Record settings; the take loads into Classic when it ends. */
    std::shared_ptr<build::RecordOperation> record();
    void stopRecording();

    /** The slice pattern as a MIDI file to drag out; none without a slice set. */
    juce::File dragMidi();

    /** The operations' undo steps; cleared when a session or file document applies (OPERATIONS.md, Loads). */
    juce::UndoManager& undoManager() noexcept { return undo; }

    /** Message thread, from the processor: a document replaced the instrument, so no step before it can apply. */
    void instrumentLoaded();

    /** Runs what the operations and the analysis posted, where no message loop runs (tests, tools); how many ran. */
    int deliverPending();

    /** The operations still running, newest last. */
    const std::vector<std::shared_ptr<build::Operation>>& running() const noexcept { return operations; }

    build::Context& context() noexcept { return *ctx; }

private:
    engine::Instrument current() const override;
    juce::File documentFile() const override;
    juce::File sampleFile (const juce::String& sampleId) const override;
    void commit (build::InstrumentEdit) override;
    std::uint64_t loadGeneration() const override;
    bool loading() const override;

    void timerCallback() override;
    std::shared_ptr<build::Operation> keep (std::shared_ptr<build::Operation>);
    std::optional<double> hostTempo() const;

    AgateProcessor& processor;
    juce::UndoManager undo;
    build::Mailbox mailbox { true };
    juce::ThreadPool io { juce::ThreadPoolOptions {}.withThreadName ("Agate build").withNumberOfThreads (1) };
    juce::Random random;
    std::unique_ptr<build::ClientPort> analysisPort;
    std::unique_ptr<build::Context> ctx;
    std::vector<std::shared_ptr<build::Operation>> operations;
    std::weak_ptr<build::RecordOperation> recording;

    struct ZoneJobRun
    {
        std::weak_ptr<build::Operation> operation;
        std::vector<juce::String> zoneIds;
    };
    std::vector<ZoneJobRun> zoneJobs;           // zone jobs still running: a new one on the same zones waits for the newest

    JUCE_DECLARE_NON_COPYABLE (InstrumentBuilder)
};

} // namespace agate
