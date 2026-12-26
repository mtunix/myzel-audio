#pragma once

#include "common/ui/PressOwner.h"
#include "common/ui/workbench/DrawCache.h"
#include "ui/Help.h"
#include "ui/ImageCache.h"
#include "ui/View.h"
#include "ui/views/map/DropOverlay.h"
#include "ui/views/map/MapEdits.h"
#include "ui/views/map/MapGeometry.h"

namespace agate::ui
{

/**
    The Map (src/ui/DESIGN.md, Map; boards 01, 06, 08): zones as rectangles over keys and velocities in their group's
    tint with its number, the root keys marked, the zones lit while they play; the selection outlined in the accent,
    the focus zone with its handles and its chip. Drags on edges, moves, Alt-drag copies, a band to select, Stack and
    Spread, keyboard nudges, the zoom and Snap; each edit one undo step. Files dropped on it, from the file manager or
    the browser's list, map through the five drop targets (DropOverlay).
*/
class MapView final : public View,
                      public juce::FileDragAndDropTarget,
                      public juce::DragAndDropTarget,
                      private juce::Timer
{
public:
    explicit MapView (EditorModel&);
    ~MapView() override;

    ViewKind kind() const noexcept override { return ViewKind::map; }

    void frame (double dt) override;
    void modelChanged (unsigned changes) override;

    juce::Range<int> keyboardKeys() const override;
    int keyboardInset() const override { return axisWidth; }
    juce::String zoomText() const override;
    juce::PopupMenu zoomMenu() override;
    void zoomChosen (int itemId) override;
    bool usesSnap() const override { return true; }
    juce::String modeSummary() const override;

    static constexpr int axisWidth = 40;    // the velocity axis (the mock); the keyboard strip starts after it

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;
    void focusGained (FocusChangeType) override;
    void focusLost (FocusChangeType) override;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int x, int y) override;
    void fileDragMove (const juce::StringArray&, int x, int y) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int x, int y) override;

    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragEnter (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;

    /**
        The files an internal drag carries (the browser's list): its description is one absolute path, or an array
        of them, or paths one per line.
    */
    static juce::StringArray filesIn (const juce::var& description);

    /** One zone as drawn: its place in the instrument, its rectangle in the view, its state. */
    struct ZoneBox
    {
        juce::String id;
        engine::Handle handle = engine::noHandle;
        int group = 0, tint = 0;
        int root = 60, keyLo = 0, keyHi = 127, velLo = 1;
        juce::Rectangle<float> rect;
        bool selected = false;
        bool missing = false;               // its sample is not found: hatched, with a dashed edge
        juce::Rectangle<float> label;       // its group's number chip; empty where none is placed
    };

    const MapGeometry& geometry() const noexcept { return geo; }
    const std::vector<ZoneBox>& zoneBoxes() const noexcept { return boxes; }

    /** The zones drawn lit now, and the regions the last frame asked to repaint for them (the self-test). */
    std::vector<juce::String> litZones() const;
    const std::vector<juce::Rectangle<int>>& frameRepaints() const noexcept { return frameRects; }
    int baseRenders() const noexcept { return base.renderCount(); }
    int fullRepaints() const noexcept { return fullRepaintCount; }

    /** The pointer's press, drag and release, as the mouse gives them (the self-test drives them too). */
    void pointerDown (juce::Point<float>, juce::ModifierKeys);
    void pointerDrag (juce::Point<float>, juce::ModifierKeys);
    void pointerUp();

    /** The pointer over the map: the zone under it in the status line, the cursor for its edge. */
    void pointerMove (juce::Point<float>);

    /** The unlit zone's wash: its tint's fill at this alpha over the canvas (Light's paper needs more). A playing zone
        takes the lit wash and a 2 px edge in its ink: brighter, never a solid sheet over the zones under it. */
    static float washAlpha (bool light) noexcept { return light ? 0.34f : 0.16f; }
    static float litAlpha (bool light) noexcept { return light ? 0.52f : 0.30f; }

    /** Ends a burst of arrow-key nudges now (as 400 ms without one would). */
    void endNudge();

    DropOverlay& getDropOverlay() noexcept { return overlay; }
    DropProgress& getDropProgress() noexcept { return progress; }

    /** Runs a drop as a release over a point would (the self-test, and both kinds of drag). */
    void dropAt (const juce::StringArray& paths, juce::Point<float>);

private:
    enum class DragKind { none, band, edge, move, copy };

    struct Drag
    {
        DragKind kind = DragKind::none;
        mapedit::Edge edge = mapedit::Edge::none;
        juce::Point<float> from;
        bool started = false, additive = false;
        juce::String zone;
        engine::Zone origin;
        std::vector<juce::String> ids, initialSelection;
        std::vector<mapedit::Copy> copies;
        engine::Instrument before;
        juce::Rectangle<float> band;
    };

    void updateGeometry();
    void rebuildBoxes();
    void placeLabels();
    bool labelsAvoidProgress = false;
    void paintLabel (juce::Graphics&, const ZoneBox&) const;
    void updateLit (bool repaintChanges);
    void askRepaint (juce::Rectangle<float>);
    void repaintAll();
    void renderBase (juce::Graphics&);
    void paintZone (juce::Graphics&, const ZoneBox&, bool isLit);
    void paintSelection (juce::Graphics&);

    int boxAt (juce::Point<float>) const;
    mapedit::Edge edgeAt (const ZoneBox&, juce::Point<float>) const;
    int snappedVelocityEdge (juce::Point<float>, bool upper) const;
    void editDrag (juce::Point<float>, juce::ModifierKeys);
    void showContextMenu();
    void setKeys (int lo, int hi);
    void setVelocityZoom (float);
    void scrollKeys (int octaves);
    void zoomKeys (int octaves, float aroundX);
    bool nudge (juce::Point<int> moveBy, juce::Point<int> growBy);
    void focusNext (int step);
    void audition (const juce::String& zoneId);
    void timerCallback() override;

    void beginDrop (const juce::StringArray&);
    void moveDrop (juce::Point<float>);
    void endDrop();
    void runDrop (const juce::StringArray&, std::optional<build::DropTarget>);
    void selectDropped();

    juce::String zoneLine (const engine::Zone&) const;
    HelpText zoneHelp (int box) const;
    void showHover (int box);

    MapGeometry geo;
    float velocityZoom = 1.0f, velocityTop = 127.0f;
    std::vector<ZoneBox> boxes;
    std::vector<char> lit;
    std::vector<engine::Handle> playing;
    std::uint64_t revisionSeen = 0;

    ImageCache base;
    myzel::workbench::ChipCache chips;
    juce::SharedResourcePointer<myzel::workbench::Fonts> fonts;
    std::vector<juce::Rectangle<int>> frameRects;
    int fullRepaintCount = 0;

    Drag drag;
    myzel::ui::PressOwner press;
    int hovered = -2;
    bool keyboardFocus = false;
    float wheelKeys = 0.0f, wheelZoom = 0.0f, wheelVelocity = 0.0f;

    bool nudging = false;
    juce::Point<int> nudgeMove, nudgeGrow;
    std::vector<juce::String> nudgeIds;
    engine::Instrument nudgeBefore;
    double nudgeDeadline = 0.0;

    int auditionKey = -1;
    double auditionDeadline = 0.0;

    DropOverlay overlay;
    DropProgress progress;
    std::shared_ptr<build::Operation> dropOp;
    std::vector<std::pair<juce::String, size_t>> groupsBeforeDrop;
    bool selectAfterDrop = false;
    int selectWait = 0;

    JUCE_DECLARE_NON_COPYABLE (MapView)
};

} // namespace agate::ui
