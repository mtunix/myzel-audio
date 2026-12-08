#include "ui/AdvancedDrawer.h"

#include "plugin/PluginProcessor.h"
#include "common/ui/PanelArtwork.h"
#include "ui/PanelController.h"
#include "ui/Texts.h"
#include "ui/Theme.h"

namespace mulberry::ui
{

namespace
{
    // Deck-local geometry (base units). One row of fifteen cells in labelled groups: group
    // label, titles, knobs, values; the ADVANCED tab sits under it (owned by the panel).
    constexpr float cellWidth = 66.0f, groupGap = 10.0f;
    constexpr float knobDiameter = 36.0f;
    constexpr float rowTop = 0.0f;
    constexpr float groupLabelDy = 12.0f, titleDy = 31.0f, knobDy = 62.0f, valueDy = 94.0f;
    constexpr float keyWidth = 56.0f, keyHeight = 28.0f;
    constexpr int numCells = 15, numGroups = 7;

    /** Centre x of a cell, given its index and the index of its group (groups are separated by a gap). */
    float cellX (int cell, int group) noexcept
    {
        const auto total = (float) numCells * cellWidth + (float) (numGroups - 1) * groupGap;
        const auto x0 = ((float) metrics::baseWidth - total) * 0.5f;
        return x0 + cellWidth * ((float) cell + 0.5f) + groupGap * (float) group;
    }

    juce::RangedAudioParameter& parameter (MulberryProcessor& p, const char* id)
    {
        auto* param = p.getState().getParameter (id);
        jassert (param != nullptr);
        return *param;
    }
}

//==============================================================================
struct AdvancedDrawer::Cell
{
    juce::String id, title;
    juce::Point<float> centre;
    std::unique_ptr<Knob> knob;
    std::unique_ptr<LampButton> key;
    std::unique_ptr<juce::ButtonParameterAttachment> keyAttachment;
    juce::String shownValue;
    bool dimmed = false, valueDimmed = false, shownDimmed = false, shownValueDimmed = false;

    // Wider than the cell, so a long title or value (THRESHOLD, Feel's "Drag +30.0 ms") reaches
    // into the space beside it instead of being cut; the self-test keeps neighbours apart.
    juce::Rectangle<float> titleArea() const
    {
        return juce::Rectangle<float> (cellWidth + groupGap, 14.0f).withCentre ({ centre.x, centre.y - knobDy + titleDy });
    }

    juce::Rectangle<float> valueArea() const
    {
        return juce::Rectangle<float> (cellWidth + groupGap, 16.0f).withCentre ({ centre.x, centre.y - knobDy + valueDy });
    }
};

class AdvancedDrawer::Tray final : public juce::Component
{
public:
    struct Group
    {
        juce::String title;
        float x0, x1, y;
    };

    std::vector<std::unique_ptr<Cell>> cells;
    std::vector<Group> groups;
    drawing::CachedLayer background;
    juce::SharedResourcePointer<Fonts> fonts;

    void resized() override { background.invalidate(); }

    void paint (juce::Graphics& g) override
    {
        const auto& ext = Theme::extras();

        background.draw (g, getLocalBounds().toFloat(), [this] (juce::Graphics& lg, juce::Rectangle<float> a, float scale)
        {
            renderTray (lg, a, scale);
        });

        const auto font = drawing::tracked (fonts->label (metrics::drawerValueSize), 0.02f);
        g.setFont (font);

        for (const auto& c : cells)
        {
            g.setColour (ext.drawerValue.withMultipliedAlpha (c->valueDimmed ? 0.45f : 1.0f));
            g.drawText (c->shownValue, c->valueArea(), juce::Justification::centred, false);
        }
    }

private:
    void renderTray (juce::Graphics& g, juce::Rectangle<float> a, float scale)
    {
        const auto& pal = Theme::palette();

        // Ground: the panel's own powder coat, continuing below it, with its grain.
        {
            juce::Image ground (juce::Image::ARGB, juce::jmax (1, (int) std::ceil (a.getWidth() * scale)),
                                juce::jmax (1, (int) std::ceil (a.getHeight() * scale)), true);
            {
                juce::Graphics sg (ground);
                sg.addTransform (juce::AffineTransform::scale (scale));
                sg.setGradientFill (juce::ColourGradient (pal.panelBottom, 0.0f, 0.0f, pal.panelBottom.darker (0.07f), 0.0f, a.getHeight(), false));
                sg.fillRect (a);
            }
            drawing::addGrain (ground, 0.024f, 0.0f, 0xad7);
            g.drawImageTransformed (ground, juce::AffineTransform::scale (1.0f / scale));
        }

        // The seam to the panel above: an engraved line with a soft shadow under the panel's edge.
        g.setGradientFill (juce::ColourGradient (juce::Colour (0x30000000), 0.0f, 0.0f, juce::Colour (0x00000000), 0.0f, 7.0f, false));
        g.fillRect (a.withHeight (7.0f));
        g.setColour (pal.grooveDark);
        g.drawHorizontalLine (0, a.getX(), a.getRight());
        g.setColour (pal.panelEdgeLight);
        g.drawHorizontalLine (1, a.getX(), a.getRight());

        // The instrument's lower corners move down to the deck.
        const auto inset = 15.0f;
        drawing::drawScrew (g, { a.getX() + inset, a.getBottom() - inset }, 5.0f, 1.3f);
        drawing::drawScrew (g, { a.getRight() - inset, a.getBottom() - inset }, 5.0f, -0.4f);

        // Group legends with engraved rules out to the group's edges.
        const auto groupFont = drawing::tracked (fonts->legend (10.0f), 0.30f);

        for (const auto& grp : groups)
        {
            const auto cx = 0.5f * (grp.x0 + grp.x1);
            const auto half = juce::GlyphArrangement::getStringWidth (groupFont, grp.title) * 0.5f + 8.0f;
            const auto area = juce::Rectangle<float> (half * 2.0f + 20.0f, 12.0f).withCentre ({ cx, grp.y });
            drawing::drawLegend (g, grp.title, groupFont, area, juce::Justification::centred, pal.legendDim);

            if (cx - half - (grp.x0 + 10.0f) > 6.0f)
            {
                drawing::drawGroove (g, { grp.x0 + 10.0f, grp.y, cx - half, grp.y });
                drawing::drawGroove (g, { cx + half, grp.y, grp.x1 - 10.0f, grp.y });
            }
        }

        // Cell titles and the knobs' tick marks.
        const auto titleFont = drawing::tracked (fonts->legend (metrics::drawerLegendSize), 0.12f);

        for (const auto& c : cells)
        {
            if (c->knob != nullptr)
            {
                auto style = c->knob->getStyle();
                style.title = {};
                style.marks.clear();
                renderKnobScale (g, c->centre, style, *fonts);
            }

            if (c->title.isNotEmpty())
                drawing::drawLegend (g, c->title, titleFont, c->titleArea(), juce::Justification::centred, pal.legend);
        }
    }
};

//==============================================================================
AdvancedDrawer::AdvancedDrawer (PanelController& c, ValueBubble& bubble)
    : controller (c),
      processor (c.getProcessor()),
      tray (std::make_unique<Tray>())
{
    setInterceptsMouseClicks (false, true);
    setVisible (false);
    setOpaque (true);
    addAndMakeVisible (*tray);

    auto* um = &processor.getUndoManager();
    auto& t = *tray;

    auto smallStyle = [] (const juce::String& title, int steps = 0, bool detent = false)
    {
        KnobStyle s;
        s.title = title;
        s.diameter = knobDiameter;
        s.ticks = steps > 1 ? steps : 2;
        s.steps = steps;
        s.centreDetent = detent;
        s.dragPixelsForFullRange = steps > 1 ? 16.0f * (float) steps : 200.0f;
        s.legendOffset = valueDy - knobDy;
        return s;
    };

    auto addKnob = [&] (float x, const char* id, const juce::String& title, const Tip& tip, int steps = 0, bool detent = false)
    {
        auto cell = std::make_unique<Cell>();
        cell->id = id;
        cell->title = title;
        cell->centre = { x, rowTop + knobDy };
        cell->knob = std::make_unique<Knob> (parameter (processor, id), um, smallStyle (title, steps, detent));
        cell->knob->setValueBubble (&bubble);
        setTip (*cell->knob, tip);
        cell->knob->setBounds (layout::knobBounds (cell->centre, knobDiameter).toNearestInt());
        t.addAndMakeVisible (*cell->knob);
        t.cells.push_back (std::move (cell));
    };

    auto addKey = [&] (float x, const char* id, const juce::String& label, const Tip& tip)
    {
        auto cell = std::make_unique<Cell>();
        cell->id = id;
        cell->centre = { x, rowTop + knobDy };
        cell->key = std::make_unique<LampButton> (label, LampButton::Shape::square, LampButton::Role::toggle);
        cell->key->setKeyBounds (juce::Rectangle<float> (keyWidth, keyHeight).withCentre (cell->centre));
        cell->key->setClickingTogglesState (true);
        setTip (*cell->key, tip);
        t.addAndMakeVisible (*cell->key);
        cell->keyAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (processor, id), *cell->key, um);
        cell->key->snapLamp();
        t.cells.push_back (std::move (cell));
    };

    auto group = [&t] (const char* title, int first, int last, int groupIndex)
    {
        t.groups.push_back ({ title, cellX (first, groupIndex) - cellWidth * 0.5f, cellX (last, groupIndex) + cellWidth * 0.5f, rowTop + groupLabelDy });
    };

    // TIME
    addKnob (cellX (0, 0), params::groove, "GROOVE", tips::groove());
    addKnob (cellX (1, 0), params::feel, "FEEL", tips::catchesAt (tips::feel(), tips::catchesAtBeat), 0, true);
    group ("TIME", 0, 1, 0);

    // STEREO
    addKnob (cellX (2, 1), params::width, "WIDTH", PanelController::modeAmountTip (Mode::single));
    addKnob (cellX (3, 1), params::crossFeed, "X-FEED", tips::crossFeed());
    addKnob (cellX (4, 1), params::panRule, "STEP PAN", tips::stepPan(), numPanRules);
    group ("STEREO", 2, 4, 1);

    // MOTION
    addKnob (cellX (5, 2), params::wobbleRate, "RATE", tips::catchesAt (tips::wobbleRate(), tips::catchesAt1x), 0, true);
    addKnob (cellX (6, 2), params::wobbleShape, "SHAPE", tips::wobbleShape(), 0, true);
    group ("MOTION", 5, 6, 2);

    // MACHINE; Circuit's tip follows the machine (the panel's updateMeanings).
    addKnob (cellX (7, 3), params::noise, "NOISE", tips::noise());
    addKnob (cellX (8, 3), params::driveCircuit, "CIRCUIT", PanelController::circuitTip (controller.readMeanings().machine),
             dsp::drive::numCircuits + 1);
    addKey (cellX (9, 3), params::trails, "TRAILS", tips::trails());
    group ("MACHINE", 7, 9, 3);

    // DUCK
    addKnob (cellX (10, 4), params::duckAmount, "AMOUNT", tips::duckAmount());
    addKnob (cellX (11, 4), params::duckThreshold, "THRESHOLD", tips::duckThreshold());
    addKnob (cellX (12, 4), params::duckRelease, "RELEASE", tips::duckRelease());
    group ("DUCK", 10, 12, 4);

    // TEMPO, HOLD
    addKnob (cellX (13, 5), params::bpm, "BPM", tips::bpm());
    group ("TEMPO", 13, 13, 5);
    addKnob (cellX (14, 6), params::holdMode, "MODE", tips::holdMode(), 2);
    group ("HOLD", 14, 14, 6);

    refreshValues (true);
}

AdvancedDrawer::~AdvancedDrawer() = default;

Knob* AdvancedDrawer::findKnob (const juce::String& id) const
{
    for (const auto& c : tray->cells)
        if (c->id == id && c->knob != nullptr)
            return c->knob.get();

    return nullptr;
}

LampButton* AdvancedDrawer::findKey (const juce::String& id) const
{
    for (const auto& c : tray->cells)
        if (c->id == id && c->key != nullptr)
            return c->key.get();

    return nullptr;
}

juce::String AdvancedDrawer::getValueTextFor (const juce::String& id) const
{
    for (const auto& c : tray->cells)
        if (c->id == id)
            return c->shownValue;

    return {};
}

bool AdvancedDrawer::isValueDimmed (const juce::String& id) const
{
    for (const auto& c : tray->cells)
        if (c->id == id)
            return c->valueDimmed;

    return false;
}

juce::StringArray AdvancedDrawer::crowdedTexts (float minimumGap) const
{
    juce::StringArray crowded;
    const auto& cells = tray->cells;

    const auto checkRow = [&] (const juce::Font& font, auto textOf, auto areaOf)
    {
        const auto width = [&font] (const juce::String& t) { return juce::GlyphArrangement::getStringWidth (font, t); };

        for (size_t i = 0; i < cells.size(); ++i)
        {
            const auto text = textOf (*cells[i]);
            const auto w = width (text);

            if (const auto room = areaOf (*cells[i]).getWidth(); w > room)
                crowded.add (text + " (cut: " + juce::String (w, 1) + " px in " + juce::String (room, 0) + ")");

            if (i + 1 < cells.size())
            {
                const auto next = textOf (*cells[i + 1]);
                const auto gap = (cells[i + 1]->centre.x - width (next) * 0.5f) - (cells[i]->centre.x + w * 0.5f);

                if (text.isNotEmpty() && next.isNotEmpty() && gap < minimumGap)
                    crowded.add (text + " | " + next + " (" + juce::String (gap, 1) + " px apart)");
            }
        }
    };

    checkRow (drawing::tracked (tray->fonts->legend (metrics::drawerLegendSize), 0.12f),
              [] (const Cell& c) { return c.title; }, [] (const Cell& c) { return c.titleArea(); });
    checkRow (drawing::tracked (tray->fonts->label (metrics::drawerValueSize), 0.02f),
              [] (const Cell& c) { return c.shownValue; }, [] (const Cell& c) { return c.valueArea(); });

    return crowded;
}

void AdvancedDrawer::setOpen (bool shouldBeOpen)
{
    targetOpen = shouldBeOpen;
    setVisible (shouldBeOpen);

    if (shouldBeOpen)
        refreshValues (true);
}

bool AdvancedDrawer::tick (float dt)
{
    if (! targetOpen)
        return false;

    refreshValues (false);
    auto moving = false;

    for (auto& c : tray->cells)
        if (c->key != nullptr)
            moving = c->key->tick (dt) || moving;

    return moving;
}

void AdvancedDrawer::refreshValues (bool force)
{
    auto& meters = processor.getMeters();
    const auto hostTempo = meters.hostHasTempo.load (std::memory_order_relaxed);
    const auto mode = static_cast<Mode> (juce::roundToInt (processor.getState().getRawParameterValue (params::mode)->load()));

    const auto circuit = controller.circuitShown();

    for (auto& c : tray->cells)
    {
        juce::String text;
        auto dimmed = false, valueDimmed = false;

        if (c->key != nullptr)
        {
            text = c->key->getToggleState() ? "On" : "Off";
        }
        else if (c->knob != nullptr)
        {
            text = c->knob->getValueText();

            if (c->id == params::crossFeed)
                dimmed = mode != Mode::dual;
            else if (c->id == params::panRule)
                dimmed = mode != Mode::pattern;
            else if (c->id == params::bpm && hostTempo)
            {
                dimmed = true;
                text = "Host " + juce::String (meters.bpm.load (std::memory_order_relaxed), 1);
            }
            else if (c->id == params::driveCircuit)
            {
                text = circuit.text;
                dimmed = circuit.idle;
                valueDimmed = circuit.byMachine;
            }
        }

        c->dimmed = dimmed;
        c->valueDimmed = dimmed || valueDimmed;

        if (force || text != c->shownValue || dimmed != c->shownDimmed || c->valueDimmed != c->shownValueDimmed)
        {
            c->shownValue = text;
            c->shownDimmed = dimmed;
            c->shownValueDimmed = c->valueDimmed;

            if (c->knob != nullptr)
            {
                c->knob->setAlpha (dimmed ? 0.5f : 1.0f);

                // The host owns the tempo: BPM is read-only then.
                if (c->id == params::bpm)
                    c->knob->setEnabled (! hostTempo);
            }

            tray->repaint (c->valueArea().getSmallestIntegerContainer());
        }
    }
}

void AdvancedDrawer::resized()
{
    tray->setBounds (getLocalBounds());
}

//==============================================================================
AdvancedTab::AdvancedTab()
    : juce::Button ("ADVANCED")
{
    setTitle ("Advanced parameters");
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (false);
    setTip (*this, tips::advanced());
}

void AdvancedTab::setOpenState (bool isOpen)
{
    if (open != isOpen)
    {
        open = isOpen;
        setDescription (open ? "Open" : "Closed");
        repaint();
    }
}

void AdvancedTab::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto& pal = Theme::palette();
    const auto area = getLocalBounds().toFloat();
    const auto font = drawing::tracked (fonts->legend (10.5f), 0.30f);
    const auto legend = juce::String ("ADVANCED");
    const auto textWidth = juce::GlyphArrangement::getStringWidth (font, legend);

    // LED, legend, chevron: one group, centred.
    const auto groupWidth = 12.0f + 10.0f + textWidth + 6.0f + 8.0f;
    auto x = area.getCentreX() - groupWidth * 0.5f;
    const auto cy = area.getCentreY() + (down ? 0.5f : 0.0f);
    const auto ink = highlighted || down ? pal.legend : pal.legend.withMultipliedAlpha (0.88f);

    const auto led = juce::Rectangle<float> (12.0f, 3.0f).withCentre ({ x + 6.0f, cy });
    g.setColour (pal.lensOffRim);
    g.fillRoundedRectangle (led.expanded (1.0f), 2.0f);

    if (open)
    {
        drawing::fillGlow (g, led.getCentre(), 9.0f, pal.accent, 0.5f);
        g.setColour (pal.accent);
    }
    else
    {
        g.setColour (pal.lensOff);
    }

    g.fillRoundedRectangle (led, 1.5f);
    x += 12.0f + 10.0f;

    const auto textArea = juce::Rectangle<float> (x, cy - 7.0f, textWidth + 2.0f, 14.0f);
    drawing::drawLegend (g, legend, font, textArea, juce::Justification::centredLeft, ink);
    x += textWidth + 6.0f;

    // Chevron: down while closed (the deck opens below), up while open.
    juce::Path chevron;
    const auto c = juce::Point<float> (x + 4.0f, cy);
    if (open)
        chevron.addTriangle (c.x - 3.5f, c.y + 2.0f, c.x + 3.5f, c.y + 2.0f, c.x, c.y - 2.5f);
    else
        chevron.addTriangle (c.x - 3.5f, c.y - 2.0f, c.x + 3.5f, c.y - 2.0f, c.x, c.y + 2.5f);
    g.setColour (ink);
    g.fillPath (chevron);

    // Engraved rules out to the edges.
    const auto left = area.getCentreX() - groupWidth * 0.5f - 12.0f, right = area.getCentreX() + groupWidth * 0.5f + 12.0f;
    drawing::drawGroove (g, { area.getX() + 4.0f, area.getCentreY(), left, area.getCentreY() });
    drawing::drawGroove (g, { right, area.getCentreY(), area.getRight() - 4.0f, area.getCentreY() });

    if (hasKeyboardFocus (false))
    {
        g.setColour (pal.focus);
        g.drawRoundedRectangle (juce::Rectangle<float> (groupWidth + 16.0f, area.getHeight() - 1.0f).withCentre (area.getCentre()), 4.0f, 1.4f);
    }
}

} // namespace mulberry::ui
