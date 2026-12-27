#include "ui/BlocksSidebar.h"

#include "common/ui/workbench/Widgets.h"
#include "dsp/detector/Learn.h"
#include "plugin/Parameters.h"
#include "ui/DisplayParts.h"
#include "ui/SidebarParts.h"

namespace halite::ui
{

using parts::inset;

namespace
{
    bool isTrimmed (const BlocksModel::Block& b) { return ! b.off && std::abs (b.trimDb) >= 0.05f; }

    juce::String count (int n, const char* one, const char* many) { return juce::String (n) + " " + (n == 1 ? one : many); }
}

//==============================================================================
BlocksTotals::BlocksTotals (BlocksModel& m)
    : model (m)
{
    setTitle ("Totals");
    setDescription (helpFor ("blocksTotals").text);
    setOpaque (true);
}

std::array<juce::String, 3> BlocksTotals::texts() const
{
    const auto& t = model.totals();
    return { juce::String (t.cutting), t.cutting > 0 ? scales::signedDb (-t.averageCutDb) : parts::dash(), juce::String (t.trimmed + t.off) };
}

bool BlocksTotals::update()
{
    const auto now = texts();
    if (now == shown)
        return false;
    shown = now;
    repaint();
    return true;
}

void BlocksTotals::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.panel);
    auto area = getLocalBounds().toFloat().reduced (inset, 0.0f).withTrimmedTop (10.0f);
    const auto column = area.getWidth() / 3.0f;
    const auto values = texts();
    const char* captions[] { model.totals().cutting == 1 ? "block cuts" : "blocks cut", "avg dB", "by hand" };

    for (int i = 0; i < 3; ++i)
    {
        auto cell = area.removeFromLeft (column);
        g.setColour (i == 1 && model.totals().cutting > 0 ? t.accentText : t.text);
        g.setFont (fonts->mono (type::total));
        g.drawText (values[(size_t) i], cell.removeFromTop (22.0f), juce::Justification::centredLeft, false);
        g.setColour (t.secondary);
        g.setFont (fonts->sans (type::caps));
        g.drawText (captions[i], cell.removeFromTop (14.0f), juce::Justification::centredLeft, false);
    }
}

void BlocksTotals::mouseEnter (const juce::MouseEvent&) { reportHelp (*this, helpFor ("blocksTotals"), true, false); }
void BlocksTotals::mouseExit (const juce::MouseEvent&) { reportHelp (*this, {}, false, false); }

std::unique_ptr<juce::AccessibilityHandler> BlocksTotals::createAccessibilityHandler()
{
    return parts::textHandler (*this, juce::AccessibilityRole::staticText, [this]
    {
        const auto& t = model.totals();
        if (t.blocks == 0)
            return juce::String ("No blocks");
        auto text = juce::String (t.cutting) + " of " + count (t.blocks, "block", "blocks") + " cut";
        if (t.cutting > 0)
            text << ", " << juce::String (t.averageCutDb, 1) << " dB on average";
        return text + ", " + juce::String (t.trimmed) + " trimmed, " + juce::String (t.off) + " off";
    });
}

//==============================================================================
BlockList::BlockList (BlocksModel& m)
    : model (m)
{
    setTitle ("Block list");
    setDescription (helpFor ("blocksList").text);
    setOpaque (true);
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (false);
}

std::array<juce::Rectangle<float>, 4> BlockList::columns (float width, float y, float height)
{
    auto row = juce::Rectangle<float> (inset, y, width - 2.0f * inset, height);
    const auto time = row.removeFromLeft (row.getWidth() * 0.31f);
    const auto third = row.getWidth() / 3.0f;
    return { time, row.removeFromLeft (third), row.removeFromLeft (third), row };
}

std::array<juce::String, 4> BlockList::textsOf (const BlocksModel::Block& b) const
{
    const auto cut = model.cutOf (b);
    return { scales::clockText (b.start), BlocksModel::hasLevel (b) ? scales::signedDb (b.levelDb) : parts::dash(),
             b.off ? juce::String ("off") : BlocksModel::cuts (cut) ? scales::signedDb (-cut) : parts::dash(),
             isTrimmed (b) ? scales::signedDb (b.trimDb) : juce::String() };
}

juce::Rectangle<int> BlockList::rowArea (int index) const
{
    if (index < first || index >= std::min ((int) model.blocks().size(), first + visibleRows()))
        return {};
    return { 0, (index - first) * rowHeight, getWidth(), rowHeight };
}

int BlockList::rowAt (juce::Point<int> p) const noexcept
{
    if (p.y < 0 || p.x < 0 || p.x >= getWidth() || p.y / rowHeight >= visibleRows())
        return -1;
    const auto index = first + p.y / rowHeight;
    return index < (int) model.blocks().size() ? index : -1;
}

void BlockList::setFirst (int index)
{
    index = juce::jlimit (0, std::max (0, (int) model.blocks().size() - visibleRows()), index);
    if (index == first)
        return;
    first = index;
    repaint();
}

void BlockList::bringIntoView (int index)
{
    // With a row to spare either side, so the next step's row is already there.
    const auto spare = visibleRows() >= 4 ? 1 : 0;
    if (index - spare < first)
        setFirst (index - spare);
    else if (index + spare >= first + visibleRows())
        setFirst (index + spare + 1 - visibleRows());
}

bool BlockList::update()
{
    const auto selectionMoved = model.selectionGeneration() != shownSelection;
    if (model.generation() == shownGeneration && ! selectionMoved)
        return false;
    shownGeneration = model.generation();
    shownSelection = model.selectionGeneration();
    setFirst (first);

    if (const auto* b = model.primary(); b != nullptr && selectionMoved)
        bringIntoView (model.indexOf (b->id));
    else if (model.scan().state() == ScanState::scanning && model.selection().empty())
    {
        const auto& all = model.blocks();
        const auto newest = std::partition_point (all.begin(), all.end(), [&] (const auto& x) { return x.start < model.playhead().seconds; });
        bringIntoView (std::max (0, (int) (newest - all.begin()) - 1));
    }

    if (selectionMoved)
        if (auto* handler = getAccessibilityHandler())
            handler->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
    repaint();
    return true;
}

void BlockList::resized()
{
    first = juce::jlimit (0, std::max (0, (int) model.blocks().size() - visibleRows()), first);
}

void BlockList::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto& all = model.blocks();
    g.fillAll (t.panel);
    g.setFont (fonts->mono (type::label));

    const auto last = std::min ((int) all.size(), first + visibleRows());
    for (int i = first; i < last; ++i)
    {
        const auto& b = all[(size_t) i];
        const auto area = rowArea (i).toFloat();
        const auto chosen = model.isSelected (b.id);
        if (chosen || i == hovered)
        {
            g.setColour (chosen ? t.selectedTint : t.hover);
            g.fillRect (area);
        }
        g.setColour (t.lineSoft);
        g.fillRect (area.withTop (area.getBottom() - 1.0f));

        const auto texts = textsOf (b);
        const auto cells = columns ((float) getWidth(), area.getY(), (float) rowHeight - 1.0f);
        const auto cutting = BlocksModel::cuts (model.cutOf (b));
        const juce::Colour inks[] { t.text, t.text, cutting ? t.accentText : t.secondary, t.text };
        for (size_t c = 0; c < cells.size(); ++c)
        {
            g.setColour (inks[c]);
            g.drawText (texts[c], cells[c], c == 0 ? juce::Justification::centredLeft : juce::Justification::centredRight, false);
        }
    }

    if (all.empty() && getHeight() >= 30)
    {
        g.setColour (t.secondary);
        g.setFont (fonts->sans (type::label));
        g.drawText (model.song().empty() ? "Nothing scanned yet" : "No esses found", getLocalBounds(), juce::Justification::centred, false);
    }

    if ((int) all.size() > visibleRows() && visibleRows() > 0)
    {
        const auto h = (float) getHeight();
        const auto share = (float) visibleRows() / (float) all.size();
        g.setColour (t.line);
        const auto bar = std::max (8.0f, share * h - 4.0f);
        const auto top = (float) first / (float) ((int) all.size() - visibleRows()) * (h - 4.0f - bar);
        g.fillRoundedRectangle ((float) getWidth() - 5.0f, top + 2.0f, 3.0f, bar, 1.5f);
    }

    if (hasKeyboardFocus (false))
        draw::focusRing (g, *this, getLocalBounds().toFloat().reduced (3.0f), 4.0f);
}

void BlockList::mouseDown (const juce::MouseEvent& e)
{
    const auto index = rowAt (e.getPosition());
    if (index < 0)
    {
        model.clearSelection();
        return;
    }

    const auto b = model.blocks()[(size_t) index];
    if (e.mods.isPopupMenu() || (! e.mods.isCommandDown() && ! e.mods.isShiftDown()))
        model.select ({ b.id }, b.id);
    else if (e.mods.isCommandDown())
        model.toggle (b.id);
    else
        model.selectTo (b.id);
    model.reveal (b);
}

void BlockList::mouseMove (const juce::MouseEvent& e)
{
    if (const auto index = rowAt (e.getPosition()); index != hovered)
    {
        hovered = index;
        repaint();
    }
}

void BlockList::mouseEnter (const juce::MouseEvent& e)
{
    reportHelp (*this, helpFor ("blocksList"), true, false);
    mouseMove (e);
}

void BlockList::mouseExit (const juce::MouseEvent&)
{
    reportHelp (*this, {}, false, false);
    if (std::exchange (hovered, -1) >= 0)
        repaint();
}

void BlockList::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const auto rows = wheel.deltaY * 12.0f;
    setFirst (first - (rows > 0.0f ? std::max (1, juce::roundToInt (rows)) : std::min (-1, juce::roundToInt (rows))));
    mouseMove (e);
}

bool BlockList::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::upKey || key == juce::KeyPress::downKey)
        return model.step (key == juce::KeyPress::downKey ? 1 : -1);

    if (key == juce::KeyPress::pageUpKey || key == juce::KeyPress::pageDownKey)
    {
        const auto n = (int) model.blocks().size();
        if (n == 0)
            return false;
        const auto* b = model.primary();
        const auto page = std::max (1, visibleRows() - 1);
        const auto from = b != nullptr ? model.indexOf (b->id) : first;
        model.choose (juce::jlimit (0, n - 1, key == juce::KeyPress::pageDownKey ? from + page : from - page));
        return true;
    }
    return model.keyPressed (key);
}

void BlockList::focusGained (FocusChangeType)
{
    reportHelp (*this, helpFor ("blocksList"), true, true);
    repaint();
}

void BlockList::focusLost (FocusChangeType)
{
    reportHelp (*this, {}, false, true);
    repaint();
}

std::unique_ptr<juce::AccessibilityHandler> BlockList::createAccessibilityHandler()
{
    return parts::textHandler (*this, juce::AccessibilityRole::list, [this] { return model.describeSelection(); });
}

//==============================================================================
LevelsHistogram::LevelsHistogram (BlocksModel& m)
    : model (m)
{
    setTitle ("Levels of all blocks");
    setDescription (helpFor ("blocksLevels").text);
    setOpaque (true);
}

juce::Range<float> LevelsHistogram::axis() const
{
    const dsp::LearnTuning tuning;
    return model.detection() == Detection::voice ? juce::Range<float> (tuning.floorDb, params::thresholdMaxDb)
                                                 : juce::Range<float> (tuning.floorAbsDb, 0.0f);
}

bool LevelsHistogram::update()
{
    if (model.generation() == shownGeneration)
        return false;
    shownGeneration = model.generation();

    const auto range = axis();
    shownBars = {};
    for (const auto& b : model.blocks())
        if (BlocksModel::hasLevel (b))
            ++shownBars[(size_t) juce::jlimit (0, numBars - 1, (int) std::floor ((b.levelDb - range.getStart()) / range.getLength() * (float) numBars))];
    repaint();
    return true;
}

juce::String LevelsHistogram::readout() const
{
    const auto scanned = model.totals().scannedSeconds, whole = model.extent().getLength();
    if (scanned <= 0.0)
        return "nothing scanned";
    const auto text = scales::songTimeLabel (std::floor (scanned), 1.0);
    return whole - scanned >= 1.0 ? text + " of " + scales::songTimeLabel (std::floor (whole), 1.0) + " scanned" : text + " scanned";
}

void LevelsHistogram::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto bounds = getLocalBounds().toFloat();
    const auto header = juce::Rectangle<float> (inset, 8.0f, bounds.getWidth() - 2.0f * inset, 14.0f);
    g.fillAll (t.panel);
    g.setColour (t.lineSoft);
    g.fillRect (0.0f, 0.0f, bounds.getWidth(), 1.0f);

    g.setColour (t.secondary);
    g.setFont (parts::caps (*fonts, type::caps));
    g.drawText ("ALL LEVELS", header, juce::Justification::centredLeft, false);
    g.setFont (fonts->sans (type::caps));
    g.drawText (readout(), header, juce::Justification::centredRight, false);

    const auto labels = bounds.getHeight() >= 80.0f;
    const auto area = juce::Rectangle<float> (inset, 30.0f, bounds.getWidth() - 2.0f * inset, std::max (8.0f, bounds.getHeight() - 30.0f - (labels ? 20.0f : 8.0f)));
    parts::drawPeakBars (g, area, shownBars.data(), numBars, axis(), model.thresholdDb());
    if (labels)
        parts::drawPeakAxis (g, *fonts, area, axis());
}

void LevelsHistogram::mouseEnter (const juce::MouseEvent&) { reportHelp (*this, helpFor ("blocksLevels"), true, false); }
void LevelsHistogram::mouseExit (const juce::MouseEvent&) { reportHelp (*this, {}, false, false); }

std::unique_ptr<juce::AccessibilityHandler> LevelsHistogram::createAccessibilityHandler()
{
    return parts::textHandler (*this, juce::AccessibilityRole::staticText, [this]
    {
        const auto over = std::count_if (model.blocks().begin(), model.blocks().end(), [this] (const auto& b) { return b.levelDb > model.thresholdDb(); });
        return juce::String ((int) over) + " of " + count ((int) model.blocks().size(), "ess", "esses") + " over the threshold at "
               + parts::levelText (model.thresholdDb(), model.detection()) + ", " + readout();
    });
}

//==============================================================================
BlocksSidebar::BlocksSidebar (BlocksModel& m)
    : totals (m), list (m), levels (m)
{
    setTitle ("Blocks sidebar");
    setOpaque (true);
    setFocusContainerType (FocusContainerType::focusContainer);
    for (auto* part : std::initializer_list<juce::Component*> { &totals, &list, &levels })
        addAndMakeVisible (part);
}

void BlocksSidebar::update()
{
    auto asked = totals.update();
    asked = list.update() || asked;
    asked = levels.update() || asked;
    if (asked)
        ++repaints;
}

void BlocksSidebar::resized()
{
    const auto h = getHeight();
    const auto header = EventsSidebar::headerHeight;
    const auto levelsHeight = juce::jlimit (56, 104, h - BlocksTotals::height - header - 3 * BlockList::rowHeight);
    totals.setBounds (1, 0, getWidth() - 1, BlocksTotals::height);
    list.setBounds (1, BlocksTotals::height + header + 1, getWidth() - 1, std::max (0, h - levelsHeight - BlocksTotals::height - header - 1));
    levels.setBounds (1, h - levelsHeight, getWidth() - 1, levelsHeight);
}

void BlocksSidebar::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto area = getLocalBounds().toFloat();
    const auto top = (float) BlocksTotals::height;
    g.fillAll (t.panel);
    g.setColour (t.line);
    g.fillRect (area.withWidth (1.0f));
    g.setColour (t.lineSoft);
    g.fillRect (1.0f, top, area.getWidth(), 1.0f);
    g.fillRect (1.0f, top + (float) EventsSidebar::headerHeight, area.getWidth(), 1.0f);

    const auto cells = BlockList::columns (area.getWidth() - 1.0f, top + 1.0f, (float) EventsSidebar::headerHeight - 1.0f);
    const char* titles[] { "TIME", "LEVEL", "CUT", "TRIM" };
    g.setColour (t.secondary);
    g.setFont (parts::caps (*fonts, type::axis));
    for (size_t i = 0; i < cells.size(); ++i)
        g.drawText (titles[i], cells[i].translated (1.0f, 0.0f), i == 0 ? juce::Justification::centredLeft : juce::Justification::centredRight, false);
}

} // namespace halite::ui
