#include "ui/views/sidebar/SidebarList.h"

#include "ui/Theme.h"

#include <utility>

namespace agate::ui
{

namespace
{
    constexpr int sidePadding = 12;
    constexpr int columnGap = 6;
    constexpr int thumbWidth = 4;
    const auto arrowDown = juce::String::fromUTF8 ("\xe2\x96\xbe");
    const auto arrowUp = juce::String::fromUTF8 ("\xe2\x96\xb4");
}

RowList::RowList (const juce::String& title)
{
    setOpaque (true);
    setTitle (title);
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (false);
}

void RowList::setColumns (std::vector<Column> c)
{
    columns = std::move (c);
    layoutColumns();
    contentChanged();
}

void RowList::setEmptyText (const juce::String& text)
{
    if (text != emptyText)
    {
        emptyText = text;
        contentChanged();
    }
}

int RowList::emptyTextNeeds() const
{
    juce::AttributedString text;
    text.append (emptyText, fonts->sans (type::label));
    juce::TextLayout layout;
    layout.createLayout (text, (float) (body().getWidth() - 2 * sidePadding));
    return getHeight() - body().getHeight() + (int) std::ceil (layout.getHeight()) + 20;
}

void RowList::setSort (int column, bool ascending)
{
    if (column != sortColumn || ascending != sortAscending)
    {
        sortColumn = column;
        sortAscending = ascending;
        contentChanged();
    }
}

void RowList::contentChanged()
{
    ++stamp;
    scroll = juce::jlimit (0, maxScroll(), scroll);
    if (cursor >= rowCount())
        cursor = rowCount() - 1;
    repaint();
    reportVisible();
}

void RowList::setCursor (int row, bool scrollIntoView)
{
    row = juce::jlimit (-1, rowCount() - 1, row);
    if (row != cursor)
    {
        cursor = row;
        repaint();
    }
    if (scrollIntoView && row >= 0)
        scrollToRow (row);
}

void RowList::scrollToRow (int row)
{
    const auto top = row * rowHeight;
    const auto height = body().getHeight();
    if (top < scroll)
        setScroll (top);
    else if (top + rowHeight > scroll + height)
    {
        // Down to whole rows, so no sliver of a row sits under the header (the row itself stays whole below).
        const auto step = std::max (1, rowHeight);
        setScroll (std::min (top, (top + rowHeight - height + step - 1) / step * step));
    }
}

void RowList::setScroll (int pixels)
{
    // Whole rows only: with body() a whole number of rows, no row is ever cut at the header or the foot.
    const auto step = std::max (1, rowHeight);
    pixels = juce::jlimit (0, maxScroll(), (pixels + step / 2) / step * step);
    if (pixels != scroll)
    {
        scroll = pixels;
        repaint();
        reportVisible();
    }
}

juce::Range<int> RowList::visibleRows() const
{
    const auto first = scroll / std::max (1, rowHeight);
    const auto last = std::min (rowCount(), (scroll + body().getHeight() + rowHeight - 1) / std::max (1, rowHeight));
    return { first, std::max (first, last) };
}

void RowList::reportVisible()
{
    const auto v = visibleRows();
    if (v != reportedVisible)
    {
        reportedVisible = v;
        if (onVisibleRows != nullptr)
            onVisibleRows (v.getStart(), v.getLength());
    }
}

juce::Rectangle<int> RowList::body() const
{
    auto b = getLocalBounds();
    if (showsHeader)
        b.removeFromTop (headerHeight);
    // Rows that overflow show whole ones; the sliver left at the foot stays the panel's ground.
    if (rowCount() * rowHeight > b.getHeight() && rowHeight > 0)
        b.setHeight (b.getHeight() / rowHeight * rowHeight);
    return b;
}

juce::Rectangle<int> RowList::rowArea (int row) const
{
    const auto b = body();
    return { 0, b.getY() + row * rowHeight - scroll, getWidth(), rowHeight };
}

bool RowList::columnShown (int column) const
{
    return column >= 0 && column < (int) columnX.size() && ! columnX[(size_t) column].isEmpty();
}

juce::Rectangle<int> RowList::cellArea (juce::Rectangle<int> row, int column) const
{
    if (! columnShown (column))
        return {};
    const auto x = columnX[(size_t) column];
    return { x.getStart(), row.getY(), x.getLength(), row.getHeight() };
}

int RowList::rowAt (juce::Point<int> p) const
{
    const auto b = body();
    if (! b.contains (p))
        return -1;
    const auto row = (p.y - b.getY() + scroll) / std::max (1, rowHeight);
    return row < rowCount() ? row : -1;
}

int RowList::columnAt (int x) const
{
    for (size_t i = 0; i < columnX.size(); ++i)
        if (! columnX[i].isEmpty() && x >= columnX[i].getStart() - columnGap / 2 && x < columnX[i].getEnd() + columnGap / 2)
            return (int) i;
    return -1;
}

void RowList::layoutColumns()
{
    columnX.assign (columns.size(), {});
    const auto width = getWidth();
    auto fixed = 0, shown = 0, flex = -1;
    for (size_t i = 0; i < columns.size(); ++i)
    {
        if (width < columns[i].minListWidth)
            continue;
        ++shown;
        if (columns[i].width == 0 && flex < 0)
            flex = (int) i;
        else
            fixed += columns[i].width;
    }

    const auto inner = width - 2 * sidePadding - thumbWidth;
    const auto flexWidth = std::max (0, inner - fixed - columnGap * std::max (0, shown - 1));
    auto x = sidePadding;
    for (size_t i = 0; i < columns.size(); ++i)
    {
        if (width < columns[i].minListWidth)
            continue;
        const auto w = (int) i == flex ? flexWidth : columns[i].width;
        columnX[i] = { x, x + w };
        x += w + columnGap;
    }
}

void RowList::resized()
{
    layoutColumns();
    scroll = juce::jlimit (0, maxScroll(), scroll);
    // A cursor set before the list had a size (a session's selection) comes into view once it has one.
    if (! sized && body().getHeight() > 0)
    {
        sized = true;
        if (cursor >= 0)
            scrollToRow (cursor);
    }
    reportVisible();
}

juce::Rectangle<int> RowList::thumb() const
{
    const auto b = body();
    const auto total = contentHeight();
    if (total <= b.getHeight() || b.getHeight() <= 0)
        return {};
    const auto h = std::max (16, b.getHeight() * b.getHeight() / total);
    const auto y = b.getY() + (int) ((int64_t) (b.getHeight() - h) * scroll / std::max (1, maxScroll()));
    return { getWidth() - thumbWidth - 2, y, thumbWidth, h };
}

//==============================================================================
void RowList::paint (juce::Graphics& g)
{
    const auto scale = std::max (0.25f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const auto key = juce::String (getWidth()) + "x" + juce::String (getHeight()) + "@" + juce::String (scale) + "/"
                   + juce::String ((int) theme::currentName()) + "/" + juce::String ((juce::int64) stamp) + "/" + juce::String (scroll)
                   + "/" + juce::String (hoverRow) + "/" + juce::String (cursor) + (hasKeyboardFocus (false) ? "f" : "") + "/"
                   + juce::String (sortColumn) + (sortAscending ? "a" : "d") + "/" + juce::String (rowCount());
    cache.draw (g, key, getLocalBounds(), scale, [this] (juce::Graphics& ig) { render (ig); });
}

void RowList::render (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.panel);

    if (showsHeader)
    {
        const auto header = getLocalBounds().removeFromTop (headerHeight);
        g.setFont (fonts->sans (type::label));
        for (size_t i = 0; i < columns.size(); ++i)
        {
            if (! columnShown ((int) i))
                continue;
            auto text = columns[i].title;
            if ((int) i == sortColumn)
                text << " " << (sortAscending ? arrowDown : arrowUp);
            g.setColour (t.secondary);
            g.drawText (text, cellArea (header, (int) i), columns[i].rightAligned ? juce::Justification::centredRight
                                                                                  : juce::Justification::centredLeft, true);
        }
    }

    const auto b = body();
    g.saveState();
    g.reduceClipRegion (b);

    const auto count = rowCount();
    if (count == 0 && emptyText.isNotEmpty())
    {
        g.setColour (t.secondary);
        g.setFont (fonts->sans (type::label));
        g.drawFittedText (emptyText, b.reduced (sidePadding, 10), juce::Justification::centredTop, 6, 1.0f);
    }

    const auto v = visibleRows();
    for (int r = v.getStart(); r < v.getEnd(); ++r)
    {
        const auto area = rowArea (r);
        const auto selected = isSelected != nullptr && isSelected (r);
        if (selected)
        {
            g.setColour (t.selectedTint);
            g.fillRect (area);
        }
        else if (r == hoverRow)
        {
            g.setColour (t.hover);
            g.fillRect (area);
        }
        if (paintRow != nullptr)
            paintRow (g, r, area);
        if (r == cursor && hasKeyboardFocus (false))
            draw::focusRing (g, *this, area.toFloat().reduced (4.0f, 3.0f), 3.0f);
    }

    if (const auto th = thumb(); ! th.isEmpty())
    {
        g.setColour (t.zeroLine);
        g.fillRoundedRectangle (th.toFloat(), 2.0f);
    }
    g.restoreState();
}

//==============================================================================
void RowList::showHelpFor (int column)
{
    if (column == helpColumn)
        return;
    helpColumn = column;
    const auto& h = column >= 0 && column < (int) columns.size() && columns[(size_t) column].help.title.isNotEmpty()
                        ? columns[(size_t) column].help
                        : help;
    reportHelp (*this, h, true, false);
}

void RowList::mouseMove (const juce::MouseEvent& e)
{
    const auto row = rowAt (e.getPosition());
    if (row != hoverRow)
    {
        hoverRow = row;
        repaint();
    }
    showHelpFor (row >= 0 ? columnAt (e.x) : -1);
}

void RowList::mouseExit (const juce::MouseEvent& e)
{
    helpColumn = -2;
    if (hoverRow != -1)
    {
        hoverRow = -1;
        repaint();
    }
    Control::mouseExit (e);
}

void RowList::endPress()
{
    press.release();
    if (std::exchange (editing, false) && onEditEnd != nullptr)
        onEditEnd();
    deferredClick = thumbDrag = headerPress = false;
}

void RowList::mouseDown (const juce::MouseEvent& e)
{
    if (press.blocks (e))
        return;

    endPress();
    press.take (e);
    pressRow = -1;
    pressColumn = -1;
    draggedOut = false;
    editSteps = 0;
    pressMods = e.mods;

    if (const auto th = thumb(); ! th.isEmpty() && e.x >= th.getX() - 2)
    {
        thumbDrag = true;
        thumbStart = scroll;
        return;
    }

    if (showsHeader && e.y < headerHeight)
    {
        headerPress = ! e.mods.isPopupMenu();
        pressColumn = columnAt (e.x);
        return;
    }

    const auto row = rowAt (e.getPosition());
    const auto column = row >= 0 ? columnAt (e.x) : -1;

    if (e.mods.isPopupMenu())
    {
        press.release();
        if (onPopup != nullptr)
            onPopup (row, column);
        return;
    }
    if (row < 0)
        return;

    pressRow = row;
    pressColumn = column;
    cursor = row;

    // A click on a selected row keeps the selection until the button comes up: it may be the start of a drag of all of them.
    if (isSelected != nullptr && isSelected (row) && ! e.mods.isShiftDown() && ! e.mods.isCommandDown() && ! e.mods.isCtrlDown())
        deferredClick = true;
    else if (onClick != nullptr)
        onClick (row, column, e.mods);
    repaint();
}

void RowList::mouseDrag (const juce::MouseEvent& e)
{
    if (! press.owns (e))
        return;

    if (thumbDrag)
    {
        const auto b = body();
        const auto th = thumb();
        const auto travel = std::max (1, b.getHeight() - th.getHeight());
        setScroll (thumbStart + (int) ((int64_t) e.getDistanceFromDragStartY() * maxScroll() / travel));
        return;
    }
    if (pressRow < 0 || draggedOut)
        return;

    if (! editing && e.getDistanceFromDragStart() > 3 && isEditableCell != nullptr && isEditableCell (pressRow, pressColumn)
        && std::abs (e.getDistanceFromDragStartY()) >= std::abs (e.getDistanceFromDragStartX()))
    {
        editing = true;
        deferredClick = false;
        if (onEditBegin != nullptr)
            onEditBegin (pressRow, pressColumn);
    }

    if (editing)
    {
        const auto steps = -e.getDistanceFromDragStartY() / pixelsPerStep;
        if (steps != editSteps)
        {
            editSteps = steps;
            if (onEdit != nullptr)
                onEdit (steps);
        }
        return;
    }

    if (e.getDistanceFromDragStart() > 6 && onDragOut != nullptr)
    {
        draggedOut = true;
        deferredClick = false;
        onDragOut (pressRow);
    }
}

void RowList::mouseUp (const juce::MouseEvent& e)
{
    if (! press.owns (e))
        return;

    const auto header = headerPress, click = deferredClick;
    endPress();
    if (header)
    {
        if (pressColumn >= 0 && columns[(size_t) pressColumn].sortable && onSort != nullptr)
            onSort (pressColumn);
    }
    else if (click && onClick != nullptr && pressRow >= 0 && pressRow < rowCount())
        onClick (pressRow, pressColumn, pressMods);
}

void RowList::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (press.blocks (e) || (showsHeader && e.y < headerHeight))
        return;
    const auto row = rowAt (e.getPosition());
    if (row >= 0 && ! e.mods.isPopupMenu() && onActivate != nullptr)
        onActivate (row);
}

void RowList::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    // Kept between events, so a trackpad's small steps add up to whole rows.
    const auto delta = (w.isReversed ? -w.deltaY : w.deltaY);
    wheelPixels += delta * (float) rowHeight * 12.0f;
    const auto rows = (int) (wheelPixels / (float) std::max (1, rowHeight));
    if (rows == 0)
        return;
    wheelPixels -= (float) (rows * rowHeight);
    if ((rows > 0 && scroll == 0) || (rows < 0 && scroll == maxScroll()))
        wheelPixels = 0.0f;
    setScroll (scroll - rows * rowHeight);
}

void RowList::moveCursor (int row, bool extend)
{
    if (rowCount() == 0)
        return;
    row = juce::jlimit (0, rowCount() - 1, row);
    setCursor (row, true);
    if (onCursor != nullptr)
        onCursor (row, extend);
}

bool RowList::keyPressed (const juce::KeyPress& k)
{
    const auto shift = k.getModifiers().isShiftDown();
    const auto page = std::max (1, body().getHeight() / std::max (1, rowHeight) - 1);
    const auto code = k.getKeyCode();

    if (onKey != nullptr && onKey (k))
        return true;

    if (code == juce::KeyPress::upKey)              moveCursor (cursor < 0 ? 0 : cursor - 1, shift);
    else if (code == juce::KeyPress::downKey)       moveCursor (cursor + 1, shift);
    else if (code == juce::KeyPress::pageUpKey)     moveCursor (cursor - page, shift);
    else if (code == juce::KeyPress::pageDownKey)   moveCursor (cursor + page, shift);
    else if (code == juce::KeyPress::homeKey)       moveCursor (0, shift);
    else if (code == juce::KeyPress::endKey)        moveCursor (rowCount() - 1, shift);
    else if (code == juce::KeyPress::returnKey)
    {
        if (cursor >= 0 && onActivate != nullptr)
            onActivate (cursor);
    }
    else
        return false;
    return true;
}

void RowList::focusGained (FocusChangeType type)
{
    if (cursor < 0 && rowCount() > 0)
        cursor = 0;
    Control::focusGained (type);
}

void RowList::focusLost (FocusChangeType type)
{
    Control::focusLost (type);
}

} // namespace agate::ui
