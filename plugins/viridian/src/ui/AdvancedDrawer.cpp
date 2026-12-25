#include "ui/AdvancedDrawer.h"

#include "common/ui/PanelArtwork.h"
#include "ui/Texts.h"

namespace viridian::ui
{

namespace
{
    // Deck-local geometry (base units): group label, title, knob, value; the tab sits underneath.
    constexpr float groupLabelY = 12.0f, titleY = 27.0f, knobY = 54.0f, valueY = 81.0f;
    constexpr float knobDiameter = 34.0f, keyWidth = 86.0f, keyHeight = 32.0f, keyGap = 8.0f;

    struct Group
    {
        const char* title;
        float left, right;
    };

    constexpr std::array<Group, 3> groups { { { "CIRCUIT", 116.0f, 316.0f }, { "ANALYSER", 352.0f, 646.0f }, { "SPEED", 682.0f, 976.0f } } };

    juce::Rectangle<float> keyArea (const Group& g, int index)
    {
        const auto total = 3.0f * keyWidth + 2.0f * keyGap;
        return { 0.5f * (g.left + g.right - total) + (float) index * (keyWidth + keyGap), knobY - keyHeight * 0.5f, keyWidth, keyHeight };
    }
}

juce::Rectangle<float> AdvancedDrawer::Cell::valueArea() const
{
    return juce::Rectangle<float> (96.0f, 16.0f).withCentre ({ centre.x, valueY });
}

AdvancedDrawer::AdvancedDrawer (PanelController& c, ValueBubble& bubble) : controller (c)
{
    setInterceptsMouseClicks (false, true);
    setVisible (false);
    setOpaque (true);

    auto makeCell = [&] (Cell& cell, float x, const char* id, const char* title, const Tip& tip)
    {
        KnobStyle s;
        s.title = title;
        s.diameter = knobDiameter;
        s.ticks = 2;
        s.dragPixelsForFullRange = 200.0f;
        s.legendOffset = valueY - knobY;
        cell.title = title;
        cell.centre = { x, knobY };
        cell.knob = std::make_unique<Knob> (controller.parameter (id), &controller.getUndoManager(), s);
        cell.knob->setValueBubble (&bubble);
        setTip (*cell.knob, tips::panelDrag (tip));
        cell.knob->setBounds (layout::knobBounds (cell.centre, knobDiameter).toNearestInt());
        addAndMakeVisible (*cell.knob);
    };
    makeCell (cells[0], groups[0].left + 50.0f, params::tolerance, "TOLERANCE", tips::tolerance());
    makeCell (cells[1], groups[0].right - 50.0f, params::noise, "NOISE", tips::noise());

    auto addKeys = [this] (std::array<std::unique_ptr<LampButton>, 3>& keys, const Group& group, int radioGroup,
                           std::array<const char*, 3> labels, const juce::String& name, const Tip& tip, auto choose)
    {
        for (int i = 0; i < 3; ++i)
        {
            auto key = std::make_unique<LampButton> (labels[(size_t) i], LampButton::Shape::compact);
            key->setKeyBounds (keyArea (group, i));
            key->setTitle (name + " " + juce::String (labels[(size_t) i]).toLowerCase());
            key->setRadioGroupId (radioGroup, juce::dontSendNotification);
            key->setClickingTogglesState (false);
            key->onClick = [this, choose, i]
            {
                choose (i);
                refresh (false);
            };
            setTip (*key, tip);
            addAndMakeVisible (*key);
            keys[(size_t) i] = std::move (key);
        }
    };
    addKeys (modeKeys, groups[1], 21, { "OFF", "POST", "PRE + POST" }, "Analyser", tips::analyserMode(),
             [this] (int i) { controller.setAnalyserMode (static_cast<PanelController::AnalyserMode> (i)); });
    addKeys (speedKeys, groups[2], 22, { "SLOW", "MEDIUM", "FAST" }, "Analyser speed", tips::analyserSpeed(),
             [this] (int i) { controller.setAnalyserSpeed (static_cast<AnalyserSpeed> (i)); });

    refresh (true);
}

Knob* AdvancedDrawer::findKnob (const juce::String& id) const
{
    for (const auto& c : cells)
        if (c.knob->getParameter().getParameterID() == id)
            return c.knob.get();
    return nullptr;
}

void AdvancedDrawer::setOpen (bool shouldBeOpen)
{
    open = shouldBeOpen;
    setVisible (shouldBeOpen);
    if (shouldBeOpen)
        refresh (true);
}

void AdvancedDrawer::refresh (bool force)
{
    for (int i = 0; i < 3; ++i)
    {
        modeKeys[(size_t) i]->setToggleState (i == (int) controller.getAnalyserMode(), juce::dontSendNotification);
        speedKeys[(size_t) i]->setToggleState (i == (int) controller.getAnalyserSpeed(), juce::dontSendNotification);
        speedKeys[(size_t) i]->setDimmed (controller.getAnalyserMode() == PanelController::AnalyserMode::off);
        if (force)
        {
            modeKeys[(size_t) i]->snapLamp();
            speedKeys[(size_t) i]->snapLamp();
        }
    }

    for (auto& c : cells)
        if (const auto text = c.knob->getValueText(); force || text != c.shownValue)
        {
            c.shownValue = text;
            repaint (c.valueArea().getSmallestIntegerContainer());
        }
}

void AdvancedDrawer::tick (float dt)
{
    if (! open)
        return;

    refresh (false);
    for (auto* keys : { &modeKeys, &speedKeys })
        for (auto& k : *keys)
            k->tick (dt);
}

void AdvancedDrawer::resized() { background.invalidate(); }

void AdvancedDrawer::paint (juce::Graphics& g)
{
    background.draw (g, getLocalBounds().toFloat(), [this] (juce::Graphics& lg, juce::Rectangle<float> a, float scale) { renderDeck (lg, a, scale); });

    g.setFont (drawing::tracked (fonts->label (metrics::deckValueSize), 0.02f));
    g.setColour (Theme::extras().drawerValue);
    for (const auto& c : cells)
        g.drawText (c.shownValue, c.valueArea(), juce::Justification::centred, false);
}

void AdvancedDrawer::renderDeck (juce::Graphics& g, juce::Rectangle<float> a, float scale) const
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
        drawing::addGrain (ground, 0.024f, 0.0f, 0x2c4);
        g.drawImageTransformed (ground, juce::AffineTransform::scale (1.0f / scale));
    }

    // The seam to the panel above: an engraved line with a soft shadow under the panel's edge.
    g.setGradientFill (juce::ColourGradient (juce::Colour (0x30000000), 0.0f, 0.0f, juce::Colour (0x00000000), 0.0f, 7.0f, false));
    g.fillRect (a.withHeight (7.0f));
    g.setColour (pal.grooveDark);
    g.drawHorizontalLine (0, a.getX(), a.getRight());
    g.setColour (pal.panelEdgeLight);
    g.drawHorizontalLine (1, a.getX(), a.getRight());

    constexpr auto inset = 15.0f;
    drawing::drawScrew (g, { a.getX() + inset, a.getBottom() - inset }, 5.0f, 1.3f);
    drawing::drawScrew (g, { a.getRight() - inset, a.getBottom() - inset }, 5.0f, -0.4f);

    const auto groupFont = drawing::tracked (fonts->legend (10.0f), 0.30f);
    for (const auto& group : groups)
    {
        const auto cx = 0.5f * (group.left + group.right);
        const auto half = juce::GlyphArrangement::getStringWidth (groupFont, group.title) * 0.5f + 8.0f;
        drawing::drawLegend (g, group.title, groupFont, juce::Rectangle<float> (half * 2.0f + 20.0f, 12.0f).withCentre ({ cx, groupLabelY }),
                             juce::Justification::centred, pal.legendDim);
        drawing::drawGroove (g, { group.left, groupLabelY, cx - half, groupLabelY });
        drawing::drawGroove (g, { cx + half, groupLabelY, group.right, groupLabelY });
    }

    const auto titleFont = drawing::tracked (fonts->legend (metrics::deckLegendSize), 0.12f);
    for (const auto& c : cells)
    {
        auto style = c.knob->getStyle();
        style.title = {};
        renderKnobScale (g, c.centre, style, *fonts);
        drawing::drawLegend (g, c.title, titleFont, juce::Rectangle<float> (110.0f, 14.0f).withCentre ({ c.centre.x, titleY }),
                             juce::Justification::centred, pal.legend);
    }

    for (const auto* group : { &groups[1], &groups[2] })
        drawing::drawRecess (g, keyArea (*group, 0).getUnion (keyArea (*group, 2)).expanded (6.0f), 7.0f, 2.0f);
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

} // namespace viridian::ui
