#pragma once

#include "common/ui/PressOwner.h"
#include "common/ui/workbench/Widgets.h"
#include "ui/ImageCache.h"

#include <functional>
#include <vector>

namespace agate::ui
{

using namespace myzel::workbench;

/**
    The sidebar's lists (src/ui/DESIGN.md, Sidebar): the groups, the zones, the places and the browser's files. Only the
    rows on screen are drawn, into one cached opaque image re-rendered when the owner says its content changed
    (contentChanged), or the scroll, the size, the theme, the hover or the cursor did; a list of 10,000 files costs what
    its 20 visible rows cost. The owner keeps the selection and draws each row's cells; the list does the columns and
    their header, scrolling, the cursor and the keys (Up, Down, Page Up, Page Down, Home, End, Return), clicks with
    their modifiers, the right-click, and a vertical drag on an editable cell (one gesture, in whole steps).
*/
class RowList final : public Control
{
public:
    struct Column
    {
        juce::String title;
        int width = 0;              // 0: takes what the others leave
        bool rightAligned = false;
        bool sortable = false;
        HelpText help;              // the status line's text over this column's cells, else the list's
        int minListWidth = 0;       // hidden in a list narrower than this
    };

    explicit RowList (const juce::String& title);

    void setColumns (std::vector<Column>);
    const std::vector<Column>& getColumns() const noexcept { return columns; }
    void setRowHeight (int h) { rowHeight = h; contentChanged(); }
    int getRowHeight() const noexcept { return rowHeight; }
    void setShowsHeader (bool shows) { showsHeader = shows; contentChanged(); }
    void setEmptyText (const juce::String& text);
    const juce::String& getEmptyText() const noexcept { return emptyText; }

    /** The height the whole list needs to show its empty text in full at its width (the self-test). */
    int emptyTextNeeds() const;

    /** The sort the header shows (the owner sorts): a column and its direction; −1 none. */
    void setSort (int column, bool ascending);

    std::function<int()> numRows;
    std::function<void (juce::Graphics&, int row, juce::Rectangle<int> rowArea)> paintRow;
    std::function<bool (int row)> isSelected;

    std::function<void (int row, int column, const juce::ModifierKeys&)> onClick;
    std::function<void (int row)> onActivate;                       // a double-click or Return
    std::function<void (int row, int column)> onPopup;              // a right-click (row −1: below the rows)
    std::function<void (int row, bool extend)> onCursor;            // the keys moved the cursor (Shift extends)
    std::function<bool (int row, int column)> isEditableCell;       // a vertical drag on it edits
    std::function<void (int row, int column)> onEditBegin;
    std::function<void (int steps)> onEdit;                         // whole steps from where the drag began, up positive
    std::function<void()> onEditEnd;
    std::function<void (int row)> onDragOut;                        // a drag that is no edit: the row leaves the list
    std::function<bool (const juce::KeyPress&)> onKey;
    std::function<void (int column)> onSort;
    std::function<void (int first, int count)> onVisibleRows;       // after a scroll or a resize

    /** The owner's data changed: the image renders again at the next paint. */
    void contentChanged();

    int getCursor() const noexcept { return cursor; }
    void setCursor (int row, bool scrollIntoView);
    void scrollToRow (int row);
    int getScroll() const noexcept { return scroll; }
    void setScroll (int pixels);

    /** The rows on screen (the browser reads their info lines first). */
    juce::Range<int> visibleRows() const;

    /** A row's area in the list, and a cell's in a row's area; empty for a hidden column. */
    juce::Rectangle<int> rowArea (int row) const;
    juce::Rectangle<int> cellArea (juce::Rectangle<int> row, int column) const;
    bool columnShown (int column) const;

    int rowAt (juce::Point<int>) const;
    int columnAt (int x) const;

    /** Step size of a cell drag, in pixels. */
    static constexpr int pixelsPerStep = 6;
    static constexpr int headerHeight = 20;
    static constexpr int emptyTextHeight = 68;      // three lines and the padding

    /** How often the rows were drawn (the self-test: a frame that changed nothing draws none). */
    int renders() const noexcept { return cache.renderCount(); }
    bool isEditing() const noexcept { return editing; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override;
    void focusLost (FocusChangeType) override;

private:
    int rowCount() const { return numRows != nullptr ? std::max (0, numRows()) : 0; }
    juce::Rectangle<int> body() const;
    int contentHeight() const { return rowCount() * rowHeight; }
    int maxScroll() const { return std::max (0, contentHeight() - body().getHeight()); }
    juce::Rectangle<int> thumb() const;
    void layoutColumns();
    void render (juce::Graphics&);
    void reportVisible();
    void moveCursor (int row, bool extend);
    void showHelpFor (int column);
    void endPress();

    std::vector<Column> columns;
    std::vector<juce::Range<int>> columnX;      // empty range: hidden
    int rowHeight = 22;
    bool showsHeader = true;
    juce::String emptyText;
    int sortColumn = -1;
    bool sortAscending = true;

    int scroll = 0, cursor = -1, hoverRow = -1, helpColumn = -2;
    std::uint64_t stamp = 1;
    juce::Range<int> reportedVisible;

    int pressRow = -1, pressColumn = -1;
    bool deferredClick = false, editing = false, draggedOut = false, thumbDrag = false, headerPress = false, sized = false;
    int thumbStart = 0, editSteps = 0;
    float wheelPixels = 0.0f;
    juce::ModifierKeys pressMods;
    myzel::ui::PressOwner press;

    ImageCache cache;
};

} // namespace agate::ui
