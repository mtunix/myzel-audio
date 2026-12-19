#pragma once

#include "dsp/build/RecordBuffer.h"
#include "dsp/engine/Engine.h"
#include "dsp/engine/MidiDecoder.h"
#include "plugin/InstrumentHost.h"
#include "plugin/Parameters.h"

#include <clap-juce-extensions/clap-juce-extensions.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <limits>
#include <memory>
#include <mutex>
#include <vector>

namespace agate
{

class InstrumentBuilder;

/**
    The sampler's processor (src/plugin/NOTES.md): the engine in processBlock, fed one stream of
    events from MIDI (every format) and CLAP's own note events; the 22 frozen parameters; the
    session state, whose Instrument child holds the .agate document and its path.
*/
class AgateProcessor final : public juce::AudioProcessor,
                             public clap_juce_extensions::clap_juce_audio_processor_capabilities,
                             private MacroModulationSink,
                             private InstrumentHost::Listener
{
public:
    AgateProcessor();
    ~AgateProcessor() override;

    /** The auxiliary stereo outputs beside Main ("Out 2" … "Out 9"). */
    static constexpr int numAuxOutputs = 8;

    //==============================================================================
    void prepareToPlay (double sampleRate, int maximumBlockSize) override;
    void releaseResources() override {}
    void reset() override;

    /** Main stereo; every aux output off or stereo; Record off or stereo (src/plugin/NOTES.md, Buses). */
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    //==============================================================================
    /** JUCE's generic editor until M4 (PLAN.md, Milestones). */
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    //==============================================================================
    const juce::String getName() const override { return "Agate"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    bool supportsMPE() const override { return true; }

    /** Amp Release plus the longest release the instrument's offsets add (src/plugin/NOTES.md, Tail and latency). */
    double getTailLengthSeconds() const override;

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getState() noexcept { return apvts; }

    /** The session's instrument document (stateKeys::instrument); message thread. */
    juce::ValueTree getInstrument() { return apvts.state.getChildWithName (stateKeys::instrument); }

    /** Bumped whenever the saved-state format changes, so old sessions can be migrated. */
    static constexpr int stateVersion = 1;

    //==============================================================================
    // The instrument, for the editor (message thread; src/plugin/NOTES.md, Instrument).

    /** Opens an .agate file in the background; its globals set the parameters once it is read. */
    void loadInstrumentFile (const juce::File& file) { host->loadFile (file); }

    /** An edit: the whole instrument, so an undo step is a value. The session's document follows it. */
    void setInstrumentData (engine::Instrument instrument, const juce::File& documentFile);

    /** Saves the instrument with the parameters as its globals; it then lives at that path. */
    juce::Result saveInstrumentFile (const juce::File& file);

    /** The data as last set: an edit whose new samples are still being located included (InstrumentHost::latestInstrument). */
    engine::Instrument getInstrumentData() const { return host->latestInstrument(); }
    InstrumentHost& getInstrumentHost() noexcept { return *host; }
    const engine::EngineTelemetry& getTelemetry() const noexcept { return engine->telemetry(); }

    /** Drops, Quick, Record and Drag MIDI on this instrument (src/dsp/build/NOTES.md); made on first use. Message thread. */
    InstrumentBuilder& getBuilder();

    /** Quick's recorder, fed from the Record input in processBlock. */
    build::RecordBuffer& getRecorder() noexcept { return recorder; }

    /** Whether the host feeds the Record input (enabled and stereo). Message thread. */
    bool isRecordInputOn() const;

    /** The host's tempo in the last block, 0 when it gives none. Any thread. */
    double getHostTempo() const noexcept { return hostTempo.load (std::memory_order_relaxed); }

    //==============================================================================
    /** Record is a side input: by default the CLAP wrapper marks the first input main (VST3: kMain, below). */
    bool isInputMain (int) override { return false; }

    // CLAP (src/plugin/NOTES.md, (a)): note IDs, expressions, chokes and note end in the CLAP dialect.
    bool supportsNoteExpressions() override { return true; }
    bool supportsDirectEvent (uint16_t spaceId, uint16_t type) override;
    void handleDirectEvent (const clap_event_header_t* event, int sampleOffset) override;
    bool supportsOutboundEvents() override { return true; }
    void addOutboundEventsToQueue (const clap_output_events* out, const juce::MidiBuffer&, int sampleOffset) override;
    bool supportsVoiceInfo() override { return true; }
    bool voiceInfoGet (clap_voice_info* info) override;

    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &vst3Extensions; }

    /** Events dropped because a block held more than the queues take (diagnostics; any thread). */
    std::uint32_t droppedEvents() const noexcept { return dropped.load (std::memory_order_relaxed); }

    static constexpr int maxEventsPerBlock = 8192;
    static constexpr int maxDirectEvents = 2048;

private:
    static BusesProperties createBuses();

    /** Record is a VST3 aux (side-chain) input. */
    struct Vst3Extensions final : public juce::VST3ClientExtensions
    {
        bool getPluginHasMainInput() const override { return false; }
    };

    void macroModulated (int macro, std::int32_t noteId, std::int16_t channel, std::int16_t key, double amount) noexcept override;
    void instrumentApplied (InstrumentHost::Source, const juce::Result&) override;

    engine::HostParameters readParameters() const noexcept;
    engine::Transport readTransport() noexcept;
    void pushDirect (const engine::Event&) noexcept;
    int mergeEvents (const juce::MidiBuffer&, int numSamples) noexcept;

    /** The instrument with the parameters as its globals and this build's generator stamp, as every save writes it. */
    engine::Instrument withGlobals (engine::Instrument) const;

    /** Message thread: the Instrument child's document and path from the current instrument and parameters. */
    void storeInstrumentInState (const engine::Instrument&, const juce::File& documentFile);

    /** Audio thread: the Record input into the recorder, before the engine writes the shared channels. */
    void captureRecordInput (const juce::AudioBuffer<float>&, int numSamples) noexcept;

    juce::AudioProcessorValueTreeState apvts;
    ParameterRefs params;
    Vst3Extensions vst3Extensions;

    std::mutex engineLock;
    std::unique_ptr<engine::Engine> engine;
    std::unique_ptr<InstrumentHost> host;
    std::unique_ptr<InstrumentBuilder> builder;
    build::RecordBuffer recorder;
    std::atomic<double> hostTempo { 0.0 };
    bool prepared = false;

    // The host's data revision the Instrument child's document was written from; changingDocument while it is rewritten.
    static constexpr std::uint64_t changingDocument = std::numeric_limits<std::uint64_t>::max();
    std::atomic<std::uint64_t> documentRevision { 0 };

    engine::MidiDecoder midiDecoder;
    std::vector<engine::Event> events;                          // the merged block, capacity maxEventsPerBlock
    std::array<engine::Event, maxDirectEvents> direct {};       // CLAP events of the coming sub-block (audio thread)
    int numDirect = 0;
    std::array<std::atomic<float>, params::numMacros> macroOffset {};   // monophonic CLAP modulation, macro units
    std::atomic<std::uint32_t> dropped { 0 };
    int lastBlockSize = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AgateProcessor)
};

} // namespace agate
