#pragma once

#include "ui/BlocksModel.h"
#include "ui/MainView.h"
#include "ui/WaveColumns.h"

#include <optional>
#include <tuple>

namespace halite::ui
{

/**
    Blocks' main view (src/ui/DESIGN.md, Blocks): the scanned song in its own time. An overview strip of the whole song
    with the window on it, then the waveform with what the blocks remove, each block's cut hanging from the top, S and
    the threshold line as in the Timeline, the playhead. A block is dragged up and down for its trim and by an edge for
    its length; one pointer at a time, one gesture one undo step, Escape takes a drag back.
*/
class BlocksView final : public juce::Component
{
public:
    BlocksView (HaliteController&, BlocksModel&);
    ~BlocksView() override;

    /** The frame clock (after the model's update): repaints what changed, for a moving playhead two slim strips. */
    void update();

    scales::BlocksGeometry geometry() const;

    /** The plot's song time as last drawn. */
    const scales::SongMap& songMap() const noexcept { return map; }

    ThresholdLines& getThresholds() noexcept { return thresholds; }

    /** What a press at a point would take hold of, in the order it is tried. */
    enum class Grab
    {
        none,
        overview,
        threshold,
        body,           // the trim
        startEdge,
        endEdge
    };

    struct Target
    {
        Grab grab = Grab::none;
        std::uint32_t id = 0;
        bool operator== (const Target&) const = default;
    };
    Target targetAt (juce::Point<float>) const;

    static constexpr float edgeGrab = 5.0f;

    /** The y of a block's lower edge, the thing to grab; and the chips as last drawn. */
    float cutBottom (const dsp::blocks::Block&) const;

    struct Chip
    {
        std::uint32_t id = 0;
        juce::Rectangle<float> cut, trim;       // the trim's is empty without one
        juce::String cutText, trimText;
        bool off = false, quiet = false;

        juce::Rectangle<float> area() const { return trim.isEmpty() ? cut : cut.getUnion (trim); }
    };
    const std::vector<Chip>& shownChips() const noexcept { return chips; }

    /** The place in the overview strip a song time lies at. */
    float overviewX (double seconds) const;

    /** The sentence in the empty view; empty once something is scanned. */
    juce::String emptyText() const;
    static constexpr const char* noPosition = "No song position from the host yet: start its transport, or work in Auto.";

    /** The line across the plot when a scan dropped changes of the user's; empty after its 3 s. */
    void showWarning (const juce::String&);
    const juce::String& shownWarning() const noexcept { return warning; }
    void tick (double dt);

    /** The right-click menu for what is selected and the place it opened at, and what an item does. */
    juce::PopupMenu menuFor (Target, double seconds) const;
    void performMenuItem (int itemId, double seconds);
    enum MenuItem { offItem = 1, onItem, trimItem, resetItem, removeItem, addItem, selectAllItem, forgetItem };

    /** Typed entry of the selection's trim. */
    void openTrimEntry (const juce::String& initial = {});
    bool isEntryOpen() const noexcept { return entry != nullptr && entry->isVisible(); }
    void commitEntryForTest (const juce::String&);

    /** Escape in mid-drag: everything back as it was. False with no drag. */
    bool cancelDrag();
    bool isDragging() const noexcept { return drag != Drag::none; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float scaleFactor) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override;
    void focusLost (FocusChangeType) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

    // As HistoryView's, for the self-test and the timing.
    std::uint32_t frameRepaints() const noexcept { return repaintsAsked; }
    juce::RectangleList<int> takeAskedArea() { return std::exchange (askedArea, {}); }
    std::uint32_t paintsDone() const noexcept { return paints; }
    float paintedScale() const noexcept { return imageKey.scale; }
    int fullRedraws() const noexcept { return rebuilds; }

private:
    enum class Drag
    {
        none,
        pressed,        // on a block or an edge, not moved yet
        trim,
        edge,
        marquee,        // from a press on an empty place
        overview,
        dropped         // taken back or gone: nothing until the pointer lets go
    };

    /** What a pixel column of the plot stands on: Auto works where it is unknown or in the other Detection's unit. */
    enum class Ground : std::uint8_t
    {
        scanned,
        unknown,
        otherUnit
    };

    struct Item     // a block as it lies in the view
    {
        const dsp::blocks::Block* block;
        float x0, x1;
    };

    using Block = dsp::blocks::Block;

    scales::SongMap mapFor (float scale) const;
    template <typename Fn> void forEachVisible (Fn&&, double beyondSeconds = 0.0) const;
    std::optional<Item> itemAt (float x) const;

    void ask (juce::Rectangle<int> area = {});
    void askPlayhead (float x, float overview);
    void bringUpToDate (float scale);
    void drawPlot (bool sameView);
    void drawOverview (float scale);
    std::vector<WaveColumn> readColumns() const;
    std::vector<Ground> groundOf (const std::vector<WaveColumn>&) const;

    void layOutChips();
    void paintOverview (juce::Graphics&, float scale);
    void paintBlocks (juce::Graphics&);
    void paintChips (juce::Graphics&);
    void paintMarks (juce::Graphics&);
    void paintNotice (juce::Graphics&);
    void paintPlayhead (juce::Graphics&);

    void point (Target);
    void showTargetHelp (Target);
    void showDragValue (const juce::MouseEvent&);
    void report (const HelpText&);
    void hideHelp();
    void startDrag (const juce::MouseEvent&);
    void dragTo (const juce::MouseEvent&);
    void selectBetween (float xa, float xb);
    void scrollOverview (float x);
    void finishDrag();
    void finishEntry (bool commit);
    void selectionChanged();

    HaliteController& controller;
    BlocksModel& model;
    juce::SharedResourcePointer<Fonts> fonts;
    ThresholdLines thresholds;
    ChipCache chipImages;

    scales::SongMap map;
    struct ImageKey
    {
        int width = 0, height = 0;
        float scale = 0.0f;
        scales::SongMap map;
        ThemeName theme = ThemeName::dark;
        std::uint32_t generation = 0;
        bool operator== (const ImageKey&) const = default;
    };
    ImageKey imageKey;
    juce::Image plotImage;      // from under the overview down: plot and time axis
    std::vector<WaveColumn> drawnColumns;
    std::vector<Ground> drawnGround;
    ScanState drawnState = ScanState::ready;
    std::tuple<int, int, float, ThemeName, std::uint32_t> overviewKey {};
    juce::Image overviewImage;

    std::vector<Chip> chips;
    std::tuple<ImageKey, std::uint32_t, std::uint32_t, float> chipKey {};

    // What the last frame showed.
    std::uint32_t shownGeneration = 0, shownSelection = 0;
    scales::SongMap shownMap;
    std::array<float, 2> shownHead { -1.0f, -1.0f };    // in the plot, in the overview
    ScanState shownState = ScanState::ready;
    ThemeName shownTheme = ThemeName::dark;
    bool shownPlaying = false;

    Target hovered;
    bool helpShown = false, ringShown = false;

    Drag drag = Drag::none;
    myzel::ui::PressOwner press;
    Target held;
    juce::Point<float> pressedAt;
    float dragFrom = 0.0f, dragBase = 0.0f;     // the pointer and the value where the drag, or its fine part, began
    float dragValue = 0.0f;
    bool fine = false;
    double heldStart = 0.0, heldEnd = 0.0;
    float marqueeTo = 0.0f, overviewGrab = 0.0f;
    std::vector<std::uint32_t> selectionBefore;

    std::unique_ptr<juce::TextEditor> entry;
    juce::String warning;
    double warningLeft = 0.0;

    juce::RectangleList<int> askedArea;
    std::uint32_t repaintsAsked = 0, paints = 0;
    int rebuilds = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BlocksView)
};

} // namespace halite::ui
