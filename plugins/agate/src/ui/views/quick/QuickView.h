#pragma once

#include "dsp/build/Quick.h"
#include "dsp/build/QuickSlicing.h"
#include "dsp/build/Record.h"
#include "ui/View.h"
#include "ui/views/quick/QuickParts.h"
#include "ui/views/quick/QuickWave.h"

namespace agate::ui
{

/**
    The Quick view (src/ui/DESIGN.md, Quick; PLAN.md, Two depths): one sound, played as Classic, One Shot, Slice or
    Record. The modes are the M2 operations on a one-group instrument (src/plugin/OPERATIONS.md): a switch is never
    destructive, *Open as instrument* shows the same sound in the Map. The waveform large, the mode's settings under it,
    Flex beside the modes, the two LFOs at the foot; the slices' keys on the keyboard strip under the view.
*/
class QuickView final : public View,
                        public juce::FileDragAndDropTarget,
                        public juce::DragAndDropTarget
{
public:
    explicit QuickView (EditorModel&);
    ~QuickView() override;

    ViewKind kind() const noexcept override { return ViewKind::quick; }

    void frame (double dt) override;
    void modelChanged (unsigned changes) override;

    juce::String zoomText() const override;
    juce::PopupMenu zoomMenu() override;
    void zoomChosen (int itemId) override;
    bool usesSnap() const override;
    juce::Range<int> keyboardKeys() const override;
    int keyboardInset() const override { return sideMargin; }
    juce::String modeSummary() const override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

    // The Browser's rows dragged here (filedrag): as files from the file manager.
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragEnter (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;

    //==============================================================================
    /** What the view shows now: the instrument read as Quick, or none (several groups, several sounds). */
    /** The model's instrument as Quick sees it, never older than that instrument: its zone indices are always good. */
    const std::optional<build::QuickView>& quick() const;

    /** Hand edits on the slice set, each one undo step (the wave's double-click, Alt-click, Delete and menu). */
    bool addMarker (std::int64_t frame);
    bool deleteMarker (int index);

    /** A marker drag as the wave reports it: begin, moves, end; one gesture, one undo step. */
    void markerEdit (quick::QuickWave::Marker, int index, std::int64_t frame, quick::QuickWave::Phase);

    /** Drag MIDI's file (InstrumentBuilder::dragMidi): the slice pattern, written for the drag out. */
    juce::File dragMidiFile();

    /** *Open as instrument*: the Map on the same sound (the view and the selection only; nothing converted). */
    void openAsInstrument();

    /** A drop of files on the view: the first audio file replaces the sound (filesDropped's work). */
    bool dropFiles (const juce::StringArray&);

    quick::QuickWave& getWave() noexcept { return wave; }
    myzel::workbench::Segmented& getModes() noexcept { return modes; }
    myzel::workbench::FilledButton& getOpenAsInstrument() noexcept { return openButton; }
    quick::DragOutButton& getDragMidi() noexcept { return dragMidi; }
    myzel::workbench::FilledButton& getRecordButton() noexcept { return recordButton; }
    myzel::workbench::MenuButton& getSliceBy() noexcept { return sliceBy; }
    myzel::workbench::Segmented& getKeyMode() noexcept { return keyMode; }
    myzel::workbench::Segmented& getPlayback() noexcept { return playback; }
    myzel::workbench::ValueField& getStartKey() noexcept { return *startKey; }
    quick::QuickSlider& getSensitivity() noexcept { return *sensitivity; }
    myzel::workbench::Switch& getFlexSwitch() noexcept;
    myzel::workbench::Segmented& getSpeed() noexcept;
    const QuickPeaks& getPeaks() const noexcept { return peaks; }

    /** The rows' controls in layout order (the self-test: help, titles, inside the view). */
    std::vector<juce::Component*> controls();

    static constexpr int sideMargin = 16;

private:
    std::shared_ptr<build::Operation> replacing;    // a drop over the old sound: its clearing step is undone if it fails

    class FlexPill;
    struct Item
    {
        juce::Component* component;
        int width;
        juce::String label;                     // over the control; empty: none
    };

    void refresh();
    void readSound();

    /** Every edit starts here: quick() from the host's newest instrument, with the sound and the wave brought up to it. */
    const std::optional<build::QuickView>& now();

    quick::QuickWave::Content makeContent() const;
    void makeBindings();
    void layoutRows (juce::Rectangle<int>& area);
    std::vector<Item> settingsItems();
    std::vector<Item> actionItems();
    std::vector<Item> lfoItems();
    int flow (const std::vector<Item>& items, juce::Rectangle<int> area, int rowHeight, bool labelled, bool place);

    void chooseMode (engine::QuickMode);
    void slice (const std::function<void (engine::QuickSettings::Slice&)>& change);
    bool sliceSettingsEdit (const juce::String& name, const std::function<void (engine::QuickSettings::Slice&)>& change);
    void flexEdit (const juce::String& name, const std::function<void (engine::FlexSettings&)>& change);
    void selectSlice (int slice);
    void audition (int slice);
    void endAudition();
    std::int64_t snapped (std::int64_t frame) const;
    void showMenu (juce::Component& target, juce::PopupMenu, std::function<void (int)>);
    void toggleRecording();
    std::shared_ptr<build::RecordOperation> recordingOperation() const;
    void showLfoShapeMenu (int lfo);
    void showLfoTargetMenu (int lfo);
    void updateTexts();

    mutable std::optional<build::QuickView> view;
    mutable std::uint64_t viewRevision = 0;     // the instrument's revision `view` was read at
    std::uint64_t shownRevision = 0;            // and the one refresh() showed
    juce::String soundName, soundInfo, recordText, captionText, operationText;
    std::int64_t soundFrames = 0;
    double soundRate = 0.0;
    std::vector<engine::Handle> sliceHandles;
    engine::Handle zoneHandle = engine::noHandle;

    /** The note the waveform holds: the key its press started, and the zone as it was then. */
    struct Audition
    {
        int key = -1;
        juce::String zoneId, sampleId;
        std::int64_t start = 0, end = 0;
    };
    std::optional<Audition> held;
    juce::Random random;

    QuickPeaks peaks;
    std::uint64_t peaksRevision = 0;
    bool dragOver = false;
    int nextFocus = 4;
    std::weak_ptr<build::RecordOperation> recording;
    float meterDb = -90.0f;

    std::vector<std::unique_ptr<myzel::workbench::ValueBinding>> bindings;
    std::vector<std::pair<juce::Rectangle<int>, juce::String>> labels;

    myzel::workbench::Segmented modes { "Mode", { "Classic", "One Shot", "Slice", "Record" } };
    std::unique_ptr<FlexPill> flexPill;
    quick::QuickWave wave;

    myzel::workbench::MenuButton sliceBy { "Slice by" };
    std::unique_ptr<quick::QuickSlider> sensitivity;
    myzel::workbench::MenuButton beatDivision { "Beat" };
    std::unique_ptr<myzel::workbench::ValueField> divisions, startKey, sliceFadeIn, sliceFadeOut;
    myzel::workbench::Segmented keyMode { "Keys", { "Chromatic", "White", "Black" } };
    myzel::workbench::Segmented playback { "Playback", { "Gate", "To end" } };
    quick::DragOutButton dragMidi { "Drag MIDI" };

    std::unique_ptr<myzel::workbench::ValueField> root, fine, crossfade, fadeIn, fadeOut;
    myzel::workbench::Segmented loopMode { "Loop", { "Off", "Forward", "Reverse", "Alternate" } };
    myzel::workbench::Segmented direction { "Direction", { "Forward", "Reverse" } };

    myzel::workbench::FilledButton recordButton { "Record" };
    myzel::workbench::Segmented recordStart { "Start", { "Now", "Threshold" } };
    std::unique_ptr<myzel::workbench::ValueField> threshold, maxLength;
    quick::LevelMeter meter;

    myzel::workbench::FilledButton openButton { "Open as instrument" };

    struct LfoControls
    {
        std::unique_ptr<myzel::workbench::MenuButton> shape, target;
        std::unique_ptr<myzel::workbench::ValueField> rate, amount;
    };
    std::array<LfoControls, 2> lfos;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (QuickView)
};

} // namespace agate::ui
