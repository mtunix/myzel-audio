#include "ui/views/mod/ModView.h"

#include "ui/Help.h"
#include "ui/Theme.h"
#include "ui/UiState.h"

namespace agate::ui
{

using namespace myzel::workbench;

namespace
{
    constexpr int padX = 16, padTop = 10, headerHeight = 26, addHeight = 26, addGap = 10, scrollBarRoom = 12;
    const juce::String dot = juce::String::fromUTF8 (" \xc2\xb7 ");
}

/** The rows' ground inside the viewport, and the line shown with no slot yet. */
class ModView::Content final : public juce::Component
{
public:
    Content() { setOpaque (true); }

    bool empty = false;

    void paint (juce::Graphics& g) override
    {
        const auto& t = theme::current();
        g.fillAll (t.canvas);
        if (! empty)
            return;
        g.setColour (t.secondary);
        g.setFont (juce::SharedResourcePointer<Fonts>()->sans (type::control));
        g.drawText ("No modulation yet: add a slot, then choose what moves what.", getLocalBounds().withHeight (34).withTrimmedLeft (4),
                    juce::Justification::centredLeft, false);
    }
};

/** "+ Add slot": the dashed button under the rows (the mock). */
class ModView::AddButton final : public HelpedButton
{
public:
    AddButton() : HelpedButton ("Add slot") { setHelp (helpFor ("modAddSlot")); }

    void setText (const juce::String& t)
    {
        if (t != text)
        {
            text = t;
            repaint();
        }
    }

    float idealWidth() const { return textWidth (fonts->sans (type::button), text) + 26.0f; }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        const auto& t = theme::current();
        const auto area = getLocalBounds().toFloat().reduced (0.5f);
        if (down || highlighted)
        {
            g.setColour (t.hover);
            g.fillRoundedRectangle (area, draw::buttonCorner);
        }
        juce::Path outline;
        outline.addRoundedRectangle (area, draw::buttonCorner);
        juce::Path dashed;
        const float dashes[] { 4.0f, 3.0f };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, outline, dashes, 2);
        g.setColour (highlighted && isEnabled() ? t.zeroLine : t.line);
        g.fillPath (dashed);
        g.setColour (isEnabled() ? (highlighted ? t.text : t.secondary) : t.faint);
        g.setFont (fonts->sans (type::button));
        g.drawText (text, getLocalBounds(), juce::Justification::centred, false);
        if (hasKeyboardFocus (false))
            draw::focusRing (g, *this, getLocalBounds().toFloat(), draw::buttonCorner);
    }

private:
    juce::String text { "+ Add slot" };
};

//==============================================================================
ModView::ModView (EditorModel& m) : View (m), panel (m), content (std::make_unique<Content>()), addButton (std::make_unique<AddButton>())
{
    setOpaque (true);
    setTitle ("Mod");

    viewport.setViewedComponent (content.get(), false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (8);
    themeScrollBar();
    viewport.setTitle ("Matrix");
    addAndMakeVisible (viewport);

    content->addAndMakeVisible (*addButton);
    addButton->onClick = [this]
    {
        const auto id = mod::addSlot (model);
        if (id.isNotEmpty())
            selectSlot (id);
    };

    // The panel's place in Tab order is the right column's (the editor gives the sidebar 4).
    panel.setExplicitFocusOrder (4);
    viewport.setExplicitFocusOrder (1);
    // The rows are the stops; the viewport itself takes no focus (it would be a stop with no help).
    viewport.setWantsKeyboardFocus (false);
    viewport.setFocusContainerType (FocusContainerType::focusContainer);
}

ModView::~ModView() = default;

juce::Button& ModView::getAddButton() noexcept { return *addButton; }

mod::SlotRow* ModView::rowFor (const juce::String& slotId) noexcept
{
    for (auto& r : rows)
        if (r->slot() == slotId)
            return r.get();
    return nullptr;
}

juce::String ModView::selectedSlot() const
{
    const auto id = model.uiValue (uistate::modSlot, {}).toString();
    return mod::findSlot (model.instrument(), id) != nullptr ? id : juce::String();
}

void ModView::selectSlot (const juce::String& id)
{
    if (model.uiValue (uistate::modSlot, {}).toString() != id)
        model.setUiValue (uistate::modSlot, id);
}

void ModView::showActionMenu (juce::Component& target, std::shared_ptr<mod::ActionMenu> menu)
{
    mod::showActionMenu (target, std::move (menu));
}

//==============================================================================
void ModView::syncRows()
{
    const auto& matrix = model.instrument().matrix;
    auto same = matrix.size() == rows.size();
    for (size_t i = 0; same && i < matrix.size(); ++i)
        same = rows[i]->slot() == matrix[i].id;

    if (! same)
    {
        // Keep the rows whose slots stay (their focus and an open entry with them), in the matrix's order.
        std::vector<std::unique_ptr<mod::SlotRow>> next;
        for (const auto& slot : matrix)
        {
            std::unique_ptr<mod::SlotRow> r;
            for (auto& old : rows)
                if (old != nullptr && old->slot() == slot.id)
                    r = std::move (old);
            if (r == nullptr)
            {
                r = std::make_unique<mod::SlotRow> (model, static_cast<mod::SlotRow::Host&> (*this), slot.id);
                content->addAndMakeVisible (*r);
            }
            next.push_back (std::move (r));
        }
        rows = std::move (next);
        for (size_t i = 0; i < rows.size(); ++i)
            rows[i]->setExplicitFocusOrder ((int) i + 1);
        addButton->setExplicitFocusOrder ((int) rows.size() + 1);
        layoutContent();
    }

    const auto selected = selectedSlot();
    for (auto& r : rows)
        r->update (r->slot() == selected, columns);

    const auto full = (int) matrix.size() >= engine::numMatrixSlots;
    addButton->setEnabled (! full);
    addButton->setText (full ? juce::String ("The matrix is full: clear a slot to add another") : juce::String ("+ Add slot"));
    if (content->empty != matrix.empty())
    {
        content->empty = matrix.empty();
        layoutContent();
        content->repaint();
    }
}

void ModView::RowViewport::visibleAreaChanged (const juce::Rectangle<int>& area)
{
    // Snapped in the direction of travel, so a wheel's small steps still move a row.
    constexpr auto h = mod::SlotRow::height;
    const auto y = area.getY();
    const auto rows = y >= shownY ? (y + h - 1) / h : y / h;
    const auto most = getViewedComponent() != nullptr ? std::max (0, getViewedComponent()->getHeight() - getViewHeight()) : 0;
    shownY = juce::jlimit (0, most, rows * h);
    if (shownY != y)
        setViewPosition (area.getX(), shownY);
}

void ModView::layoutContent()
{
    constexpr auto h = mod::SlotRow::height;
    const auto rowsHeight = rows.empty() ? 34 : (int) rows.size() * h;
    auto height = rowsHeight + addGap + addHeight + addGap;
    // Scrolling, the viewport shows whole rows and the add button's room is whole rows too, so every scroll stop
    // (the last included) starts at a row's top.
    const auto scrolls = height > matrixArea.getHeight();
    viewport.setBounds (scrolls ? matrixArea.withHeight (matrixArea.getHeight() / h * h) : matrixArea);
    if (scrolls)
        height = rowsHeight + (addGap + addHeight + addGap + h - 1) / h * h;
    // The rows give the scroll bar its room when it shows, so it never covers the slot menus.
    const auto width = viewport.getWidth() - (scrolls ? scrollBarRoom : 0);
    columns = mod::Columns::forWidth (width);
    int y = 0;
    for (auto& r : rows)
    {
        r->setBounds (0, y, width, mod::SlotRow::height);
        y += mod::SlotRow::height;
    }
    addButton->setBounds (0, rowsHeight + addGap, juce::roundToInt (addButton->idealWidth()), addHeight);
    content->setSize (width, height);
    repaint (headerArea);
}

void ModView::themeScrollBar()
{
    auto& bar = viewport.getVerticalScrollBar();
    const auto thumb = theme::current().line;
    if (bar.findColour (juce::ScrollBar::thumbColourId) != thumb)
    {
        bar.setColour (juce::ScrollBar::thumbColourId, thumb);
        bar.setColour (juce::ScrollBar::trackColourId, juce::Colours::transparentBlack);
        bar.repaint();
    }
}

void ModView::scrollToSelected()
{
    if (auto* r = rowFor (selectedSlot()))
    {
        const auto top = viewport.getViewPositionY();
        const auto bottom = top + viewport.getViewHeight();
        if (r->getY() < top)
            viewport.setViewPosition (0, r->getY());
        else if (r->getBottom() > bottom)
            viewport.setViewPosition (0, r->getBottom() - viewport.getViewHeight());
    }
}

void ModView::frame (double)
{
    themeScrollBar();
    if (panel.isShowing())
        panel.update();
}

void ModView::modelChanged (unsigned changes)
{
    if ((changes & (EditorModel::instrumentChanged | EditorModel::loadChanged | EditorModel::uiStateChanged)) == 0)
        return;

    syncRows();

    const auto selected = selectedSlot();
    if (selected != shownSelection)
    {
        shownSelection = selected;
        if (const auto* slot = mod::findSlot (model.instrument(), selected))
            if (const auto p = mod::ModPanel::pageFor (*slot); p >= 0)
                panel.showPage (p);
        scrollToSelected();
    }
    panel.update();
}

//==============================================================================
juce::String ModView::summaryCounts() const
{
    return juce::String ((int) model.instrument().matrix.size()) + " of " + juce::String (engine::numMatrixSlots) + " slots";
}

juce::String ModView::zoomText() const
{
    return summaryCounts();
}

juce::PopupMenu ModView::zoomMenu()
{
    juce::PopupMenu m;
    const auto& instrument = model.instrument();
    const auto selected = selectedSlot();
    for (size_t i = 0; i < instrument.matrix.size(); ++i)
    {
        const auto& s = instrument.matrix[i];
        m.addItem ((int) i + 1,
                   juce::String ((int) i + 1) + "  " + mod::sourceName (s.source.source, s.source.number, instrument) + " "
                       + juce::String::fromUTF8 ("\xe2\x86\x92") + " " + mod::targetName (s.target) + (s.bypass ? " (bypassed)" : ""),
                   true, s.id == selected);
    }
    if (! instrument.matrix.empty())
        m.addSeparator();
    m.addItem (1000, "Add slot", (int) instrument.matrix.size() < engine::numMatrixSlots);
    return m;
}

void ModView::zoomChosen (int itemId)
{
    if (itemId == 1000)
    {
        const auto id = mod::addSlot (model);
        if (id.isNotEmpty())
            selectSlot (id);
        return;
    }
    const auto& matrix = model.instrument().matrix;
    if (itemId >= 1 && itemId <= (int) matrix.size())
        selectSlot (matrix[(size_t) itemId - 1].id);
}

juce::String ModView::modeSummary() const
{
    int bypassed = 0;
    for (const auto& s : model.instrument().matrix)
        if (s.bypass)
            ++bypassed;
    return "Matrix" + dot + summaryCounts() + (bypassed > 0 ? dot + juce::String (bypassed) + " bypassed" : juce::String());
}

//==============================================================================
void ModView::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.canvas);

    const auto c = columns;
    const auto x0 = (float) headerArea.getX();
    const auto font = juce::SharedResourcePointer<Fonts>()->sans (type::control);
    g.setFont (font);
    g.setColour (t.secondary);
    const std::pair<const char*, int> labels[] { { "Source", c.sourceX() }, { "Target", c.targetX() }, { "Amount", c.amountX() }, { "Via", c.viaX() } };
    for (const auto& [text, x] : labels)
        g.drawText (text, juce::Rectangle<float> (x0 + (float) x, (float) headerArea.getY(), 120.0f, (float) headerArea.getHeight()),
                    juce::Justification::centredLeft, false);
    g.setColour (t.lineSoft);
    g.fillRect (headerArea.getX(), headerArea.getBottom() - 1, headerArea.getWidth(), 1);
}

void ModView::resized()
{
    auto area = getLocalBounds().withTrimmedTop (padTop).reduced (padX, 0);
    headerArea = area.removeFromTop (headerHeight);
    matrixArea = area.withTrimmedBottom (4);
    layoutContent();
    syncRows();
}

} // namespace agate::ui
