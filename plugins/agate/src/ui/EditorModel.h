#pragma once

#include "dsp/build/Operation.h"
#include "dsp/engine/Instrument.h"
#include "formats/SampleFiles.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace agate
{
class AgateProcessor;
class Browser;
class InstrumentBuilder;
}

namespace agate::ui
{

class AgateController;

/**
    What the editor's parts and views share (src/ui/DESIGN.md, The editor model): the instrument as the message thread
    sees it, the selection and the scope, the engine's telemetry read once per frame, the instrument edits as undo steps,
    and the operations (src/plugin/OPERATIONS.md). Listeners hear of changes once per frame at most, coalesced.
    Message thread only; owned by the editor, which ticks it first in every frame.
*/
class EditorModel : private juce::ChangeListener
{
public:
    EditorModel (AgateProcessor&, AgateController&);
    ~EditorModel() override;

    AgateProcessor& processor() noexcept { return proc; }
    AgateController& controller() noexcept { return ctrl; }

    //==============================================================================
    /** What changed since the listeners last heard, as bits. */
    enum Change : unsigned
    {
        instrumentChanged = 1u << 0,    // the data: an edit, an operation's commit, an undo, a load
        selectionChanged  = 1u << 1,    // the selected groups or zones
        scopeChanged      = 1u << 2,    // Edit at: Instrument, Group, Zone
        uiStateChanged    = 1u << 3,    // the view, the sidebar, a zoom, Snap, Advanced (session UI state)
        loadChanged       = 1u << 4,    // a document load began or applied; the samples' locations
        allChanged        = 0xffu
    };

    struct Listener
    {
        virtual ~Listener() = default;
        virtual void modelChanged (unsigned changes) = 0;
    };

    void addListener (Listener* l) { listeners.add (l); }
    void removeListener (Listener* l) { listeners.remove (l); }

    /** The frame clock (the editor calls it first in each frame): reads the host and the telemetry, sends a drag's edit
        on, then tells the listeners what changed since the last frame. */
    void tick (double dt);

    /** Reads the host now instead of in the next frame, for an edit between two frames: an undo or an operation may
        have moved the instrument since the last one. A drag keeps its own; the listeners hear of it in the next frame. */
    void catchUp();

    /** Marks a change for this frame's notification (a part's own UI state). */
    void changed (unsigned changes) noexcept { pending |= changes; }

    //==============================================================================
    /** The instrument as last posted (an edit whose samples are still being located included), copied when it changes. */
    const engine::Instrument& instrument() const noexcept { return data; }
    const juce::File& documentFile() const noexcept { return docFile; }

    /** Bumped on every change of instrument(); a part compares it to know whether to rebuild what it caches. */
    std::uint64_t instrumentRevision() const noexcept { return revision; }

    /** A document is posted and has not applied: edits are refused meanwhile (Settled 34). */
    bool isLoading() const noexcept { return loading; }

    /** Each sample's status as last located (found, changed, missing), and the number not found. */
    const std::vector<formats::SampleLocation>& sampleLocations() const noexcept { return locations; }
    int missingSamples() const noexcept { return missing; }

    /** The sample's status as last located; found when it is not in the table. */
    formats::SampleStatus sampleStatus (const juce::String& sampleId) const noexcept;

    /** Opens the relink dialog (the editor sets it): every place a missing sample shows offers it. */
    std::function<void()> onRelink;
    void requestRelink() const { if (onRelink != nullptr) onRelink(); }

    /** A warning the user should not miss (a host's save that left samples out, Settled 56): the editor shows it in
        its dialog; the status line says it too. */
    std::function<void (const juce::String& title, const juce::String& message)> onWarning;

    /** The words a menu item for relink takes where missing samples show ("Relink 3 missing samples..."); empty with none. */
    juce::String relinkItemText() const;

    const engine::Group* findGroup (const juce::String& id) const noexcept { return data.findGroup (id); }

    /** The zone with this ID and its group, or nullptrs. */
    std::pair<const engine::Group*, const engine::Zone*> findZone (const juce::String& id) const noexcept;

    //==============================================================================
    /** Edit at: what the control bar edits (src/ui/DESIGN.md, Control bar). Session UI state, never an undo step. */
    engine::UiScope scope() const noexcept { return currentScope; }
    void setScope (engine::UiScope);

    /** The selection, the focus first: the group the Group scope edits and the zone the Zone scope edits. */
    const std::vector<juce::String>& selectedGroups() const noexcept { return groups; }
    const std::vector<juce::String>& selectedZones() const noexcept { return zones; }

    /** Selects these groups (the focus first); the zones stay selected only where they are in one of them. */
    void selectGroups (std::vector<juce::String>);

    /** Selects these zones (the focus first); the focus zone's group becomes the focus group. */
    void selectZones (std::vector<juce::String>);

    /** The focus: the first selected group (else the focus zone's, else the first group) and the first selected zone. */
    const engine::Group* focusGroup() const noexcept;
    const engine::Zone* focusZone() const noexcept;

    //==============================================================================
    /** The engine's telemetry as read at this frame's start (src/dsp/engine/Telemetry.h): lock-free reads of the atomics. */
    struct Telemetry
    {
        struct Voice
        {
            engine::Handle zone = engine::noHandle;
            std::int64_t frame = 0;                 // the play position in file frames
            float level = 0.0f;                     // ENV 1 × static gain
        };

        int activeVoices = 0, polyphony = 64;
        std::int64_t memoryBytes = 0;
        std::uint32_t underruns = 0, hardUnderruns = 0;
        std::array<std::uint64_t, 2> heldKeys {};   // keys held now (MIDI, CLAP, the on-screen keyboard)
        int keySwitch = -1;                         // the latched key switch, −1 none
        std::vector<Voice> voices;                  // the playing voices this frame, capacity engine::maxPoolVoices

        bool keyHeld (int key) const noexcept
        {
            return key >= 0 && key < 128 && ((heldKeys[(size_t) (key >> 6)] >> (key & 63)) & 1u) != 0;
        }

        /** Voices on a zone now (the Map lights it, the Wave view draws their playheads). */
        int voicesOn (engine::Handle zone) const noexcept;
    };

    const Telemetry& telemetry() const noexcept { return tele; }

    /** The on-screen keyboard: a note on or off, channel 1, into the next block. Every key the editor's parts hold is
        let go when the model goes (the editor closes), so none is left sounding. */
    void playKey (int key, float velocity, bool on);
    bool editorHolds (int key) const noexcept { return key >= 0 && key < 128 && sounding[(size_t) key] > 0; }

    //==============================================================================
    /**
        One instrument edit as one undo step, named for the history ("Set zone root"). `mutate` changes a copy of the
        instrument; the result is posted and recorded, unless it changes nothing. Refused (false, with a message in
        the status line) while a document loads.
    */
    bool edit (const juce::String& name, const std::function<void (engine::Instrument&)>& mutate);

    /**
        A drag or a burst of wheel steps on instrument data: one gesture, one undo step from begin to end. Each
        gestureEdit() changes the instrument as it stood when the gesture began; the latest is posted once per frame,
        so the sound follows the hand. A gesture still open when an undo, a redo or another gesture comes is ended first;
        one open when an operation commits is ended before the operation's step, and the rest of the drag changes
        nothing (src/ui/DESIGN.md, The editor model). A session or file that comes during a gesture drops it.
    */
    bool beginGesture (const juce::String& name);
    void gestureEdit (const std::function<void (engine::Instrument&)>& mutate);
    void endGesture();
    bool inGesture() const noexcept { return gesture.has_value() || gestureCut; }

    //==============================================================================
    /** The operations (src/plugin/OPERATIONS.md): call them through these, never around them. */
    InstrumentBuilder& builder();

    /** The browser's back end (src/plugin/Browser.h), made on first use; the sidebar sets its one listener. */
    Browser& browser();

    /**
        Follows an operation to its end: its progress while it runs (operationProgress), and its error or notes in the
        status line when it ends. Returns the operation.
    */
    std::shared_ptr<build::Operation> follow (std::shared_ptr<build::Operation>);

    /** The newest followed operation still running, and its progress 0 … 1; none: −1. */
    float operationProgress() const;
    juce::String operationName() const;

    //==============================================================================
    /** The session's UI child (Presets::getUiState()): the view, the sidebar, zooms, Snap (UiState.h). Never an undo step. */
    juce::ValueTree uiState() const;
    juce::var uiValue (const juce::Identifier&, const juce::var& fallback) const;
    void setUiValue (const juce::Identifier&, const juce::var&);

    engine::UiView view() const;
    void setView (engine::UiView);

    /** The host restored a session: its UI keys are the truth again, and its document does not bring its own (readFrom). */
    void sessionRestored();

    /** Undo or redo was asked: the instrument it brings back keeps the view (an edit that fills an empty instrument
        with one sound opens Quick, src/ui/DESIGN.md, The editor model). */
    void historyStepped() noexcept { steppedHistory = true; }

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { ++historyCount; }
    bool refuseWhileLoading();
    void readInstrument();
    static bool hasNoZones (const engine::Instrument&);
    void showQuickIfOneSound();
    void readTelemetry();
    void validateSelection();
    void storeSelection();
    void flushGesture();
    void checkSaveReport();

    AgateProcessor& proc;
    AgateController& ctrl;
    juce::ListenerList<Listener> listeners;
    unsigned pending = allChanged;

    engine::Instrument data;
    juce::File docFile;
    std::uint64_t revision = 1, hostRevision = 0, loadGeneration = 0, historyCount = 0, historySeen = 0;
    bool loading = false, sessionLoadPending = false, steppedHistory = false;
    std::vector<formats::SampleLocation> locations;
    int missing = 0;

    engine::UiScope currentScope = engine::UiScope::instrument;
    std::vector<juce::String> groups, zones;

    Telemetry tele;

    struct Gesture
    {
        juce::String name;
        engine::Instrument before, latest;
        std::uint64_t loadGeneration = 0;   // the host's when it began
        bool posted = true;         // latest has been sent to the host
    };
    std::optional<Gesture> gesture;

    bool gestureReplaced() const;
    void dropGesture();
    void operationCommitting();

    std::vector<std::weak_ptr<build::Operation>> followed;
    std::shared_ptr<EditorModel*> alive;       // the followed operations' closures hold it weakly: they outlive the editor
    std::array<std::uint8_t, 128> sounding {}; // notes on from the editor's parts, not yet off
    bool gestureCut = false;                    // an operation or a load ended the open gesture: its edits do nothing until it ends
    std::unique_ptr<Browser> browserOwner;
    std::size_t saveReportSeen = 0;
    int saveReportCountdown = 0;

    JUCE_DECLARE_NON_COPYABLE (EditorModel)
};

} // namespace agate::ui
