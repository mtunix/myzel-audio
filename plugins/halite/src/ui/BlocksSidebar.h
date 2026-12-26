#pragma once

#include "ui/BlocksModel.h"

#include <array>

namespace halite::ui
{

/** The blocks sidebar's totals: how many blocks cut, their average cut, how many the user trimmed or turned off. */
class BlocksTotals final : public juce::Component
{
public:
    explicit BlocksTotals (BlocksModel&);

    /** Repaints when the totals changed; true if it asked for one. */
    bool update();

    /** "38", "−5.3", "3" (an em dash where there is nothing to average). */
    std::array<juce::String, 3> texts() const;

    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

    static constexpr int height = 60;

private:
    BlocksModel& model;
    juce::SharedResourcePointer<Fonts> fonts;
    std::array<juce::String, 3> shown;
};

/**
    Every block of the song by time (src/ui/DESIGN.md, Blocks): TIME, LEVEL, CUT, TRIM. It shares the view's selection:
    a click selects a block and brings it into view, Ctrl adds, Shift takes all between; Up and Down step. While a scan
    runs it follows the newest block.
*/
class BlockList final : public juce::Component
{
public:
    explicit BlockList (BlocksModel&);

    bool update();

    static constexpr int rowHeight = 24;
    int visibleRows() const noexcept { return std::max (0, getHeight() / rowHeight); }
    int firstShown() const noexcept { return first; }
    juce::Rectangle<int> rowArea (int index) const;

    /** Where each column ends or, for TIME, begins; the sidebar's header sits over them. */
    static std::array<juce::Rectangle<float>, 4> columns (float width, float y, float height);

    /** A row's four read-outs. */
    std::array<juce::String, 4> textsOf (const BlocksModel::Block&) const;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override;
    void focusLost (FocusChangeType) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    int rowAt (juce::Point<int>) const noexcept;
    void setFirst (int);
    void bringIntoView (int index);

    BlocksModel& model;
    juce::SharedResourcePointer<Fonts> fonts;
    int first = 0, hovered = -1;
    std::uint32_t shownGeneration = 0, shownSelection = 0;
};

/** The levels of all blocks against the threshold, the whole song's, and how much of it is scanned. */
class LevelsHistogram final : public juce::Component
{
public:
    explicit LevelsHistogram (BlocksModel&);

    bool update();

    static constexpr int numBars = 24;
    const std::array<int, numBars>& bars() const noexcept { return shownBars; }
    juce::Range<float> axis() const;

    /** "3:42 scanned", with a gap "3:42 of 4:05 scanned". */
    juce::String readout() const;

    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    BlocksModel& model;
    juce::SharedResourcePointer<Fonts> fonts;
    std::array<int, numBars> shownBars {};
    std::uint32_t shownGeneration = 0;
};

/** The sidebar in Blocks, in the events sidebar's place and measures: totals, the list, the levels. */
class BlocksSidebar final : public juce::Component
{
public:
    explicit BlocksSidebar (BlocksModel&);

    void setOverlay (bool o) { overlay = o; }
    bool isOverlay() const noexcept { return overlay; }

    /** The frame clock (after the model's update): each part repaints only on a change. */
    void update();

    BlocksTotals& getTotals() noexcept { return totals; }
    BlockList& getList() noexcept { return list; }
    LevelsHistogram& getLevels() noexcept { return levels; }

    std::uint32_t frameRepaints() const noexcept { return repaints; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::SharedResourcePointer<Fonts> fonts;
    BlocksTotals totals;
    BlockList list;
    LevelsHistogram levels;
    bool overlay = false;
    std::uint32_t repaints = 0;
};

} // namespace halite::ui
