#pragma once

#include "dsp/build/RecordBuffer.h"
#include "dsp/engine/Engine.h"
#include "dsp/engine/MidiDecoder.h"
#include "formats/SessionDocument.h"
#include "plugin/InstrumentHost.h"
#include "plugin/Parameters.h"

#include "common/plugin/ParameterUndo.h"
#include "common/plugin/SessionSnapshot.h"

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
class BrowserPreview;
class Presets;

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
    /** The workbench editor (src/ui/DESIGN.md). */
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
    juce::ValueTree getInstrument() { return snapshot.tree().getChildWithName (stateKeys::instrument); }

    /** What saves and restores the session on any thread; its tree() is what every writer of the state gets. */
    myzel::plugin::SessionSnapshot& getSession() noexcept { return snapshot; }

    /** Bumped whenever the saved-state format changes, so old sessions can be migrated. */
    static constexpr int stateVersion = 1;

    /**
        What the last setStateInformation could not do (src/formats/NOTES.md, Host session state): a
        damaged state (`result` failed, nothing applied) or embedded samples not restored. Any thread.
    */
    struct StateReport
    {
        juce::Result result = juce::Result::ok();
        std::vector<formats::ReportItem> items;
    };
    StateReport lastStateReport() const;

    /** What the last getStateInformation left out with *Embed samples* on (missing, changed or unreadable samples): the M4 warning. Any thread. */
    StateReport lastSaveReport() const;

    /** The embedded samples' bytes held for the next save (*Embed samples in the session*); the UI warns above 512 MiB. Any thread. */
    std::int64_t embeddedSampleBytes() const { return embedder.heldBytes(); }

    //==============================================================================
    // The instrument, for the editor (message thread; src/plugin/NOTES.md, Instrument).

    /**
        Opens an instrument file of any format Agate reads in the background (formats::importInstrument);
        its globals set the parameters once it is read. `item` picks one of a bank's, a library's or a
        pack's instruments (formats::listInstruments).
    */
    void loadInstrumentFile (const juce::File& file, const juce::String& item = {}) { host->loadFile (file, item); }

    /**
        The editor's and the browser's open (OPERATIONS.md, Loads): a whole file through the presets,
        so its name, baseline and A/B follow; one instrument of several by `item`, directly, named
        `name` as the current preset (Save as gives it a file).
    */
    void openInstrument (const juce::File& file, const juce::String& item = {}, const juce::String& name = {});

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

    /**
        The one history of every user edit, in the order made (OPERATIONS.md, Undo): parameter gestures (recorded,
        never automation) and instrument edits (the operations', the editor's). Cleared when a document loads
        (Settled 34). Message thread.
    */
    juce::UndoManager& getUndoManager() noexcept { return history; }

    /** Advanced › Preload: the head each sample keeps in memory, in frames; the user's setting for every instance (never the session). Message thread. */
    std::int64_t preloadFrames() const noexcept { return preload; }
    void setPreloadFrames (std::int64_t frames);

    /** The on-screen keyboard (message thread): a note on or off for the next block, channel 1. False when the queue is
        full for a note on; a note off is never refused (past a full queue it waits in a bitmap for the next block). */
    bool playEditorNote (int key, float velocity, bool on);

    /** Keys held now, from the events of the last block (MIDI, CLAP and the on-screen keyboard); bit k of word k / 64. Any thread. */
    std::array<std::uint64_t, 2> heldKeys() const noexcept
    {
        return { heldKeyBits[0].load (std::memory_order_relaxed), heldKeyBits[1].load (std::memory_order_relaxed) };
    }

    /** The browser's preview voice (src/formats/NOTES.md, Browser back end): made on first use, then prepared with the processor. Message thread. */
    BrowserPreview& getPreview();

    /** Instruments as presets, and A/B (Presets.h, NOTES.md (i)); made on first use. Message thread. */
    Presets& getPresets();

    /** Presets: the Instrument child is about to be replaced; a state saved meanwhile writes it as it stands. */
    void beginInstrumentChildChange() noexcept { documentRevision.store (changingDocument); }

    /** Presets: the Instrument child was replaced; the host reads it as a session's document, the parameters keep their values. */
    void instrumentChildChanged();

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
    juce::UndoManager history;
    std::int64_t preload = 32768;
    myzel::plugin::ParameterUndoRecorder undoRecorder { *this, history };
    myzel::plugin::SessionSnapshot snapshot { apvts, &history };      // what getStateInformation reads
    Vst3Extensions vst3Extensions;

    std::mutex engineLock;
    std::unique_ptr<engine::Engine> engine;
    std::unique_ptr<InstrumentHost> host;
    std::unique_ptr<InstrumentBuilder> builder;
    std::mutex previewLock;                                 // prepareToPlay and the preview's first use
    std::unique_ptr<BrowserPreview> previewOwner;
    std::atomic<BrowserPreview*> preview { nullptr };       // published once prepared: from then on processBlock runs it
    double preparedRate = 0.0;
    int preparedBlock = 0;
    std::unique_ptr<Presets> presets;
    juce::String openingName;       // openInstrument's, until its load applies
    build::RecordBuffer recorder;
    std::atomic<double> hostTempo { 0.0 };
    bool prepared = false;

    // The host's data revision the Instrument child's document was written from; changingDocument while it is rewritten.
    static constexpr std::uint64_t changingDocument = std::numeric_limits<std::uint64_t>::max();
    std::atomic<std::uint64_t> documentRevision { 0 };

    formats::session::Embedder embedder;                        // the embedded samples' bytes between saves
    mutable std::mutex stateReportLock;
    StateReport stateReport, saveReport;

    engine::MidiDecoder midiDecoder;
    std::vector<engine::Event> events;                          // the merged block, capacity maxEventsPerBlock
    std::array<engine::Event, maxDirectEvents> direct {};       // CLAP events of the coming sub-block (audio thread)
    int numDirect = 0;
    std::array<std::atomic<float>, params::numMacros> macroOffset {};   // monophonic CLAP modulation, macro units
    std::atomic<std::uint32_t> dropped { 0 };
    int lastBlockSize = 0;

    struct EditorNote
    {
        std::int16_t key = 0;
        float velocity = 0.0f;      // 0: note off
    };
    static constexpr int editorNoteCapacity = 64;
    juce::AbstractFifo editorNoteFifo { editorNoteCapacity };
    std::array<EditorNote, editorNoteCapacity> editorNotes {};
    std::array<std::atomic<std::uint64_t>, 2> editorOffs {};    // note offs the full queue could not take
    std::array<std::uint8_t, 128> keyDownCount {};              // audio thread only
    std::array<std::atomic<std::uint64_t>, 2> heldKeyBits {};

    void setPreloadFrames (std::int64_t frames, bool store);

    /** Audio thread: the on-screen keyboard's notes into this block's events, at its start. */
    void drainEditorNotes() noexcept;
    /** Audio thread: the held keys after this block's events. */
    void trackHeldKeys (int numEvents) noexcept;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AgateProcessor)
};

} // namespace agate
