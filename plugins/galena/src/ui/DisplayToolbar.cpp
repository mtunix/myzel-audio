#include "ui/DisplayToolbar.h"

#include "dsp/chain/EngineDesign.h"

namespace galena::ui
{

namespace
{
    juce::Font capsFont (const Fonts& fonts)
    {
        return fonts.sansMedium (type::caps).withExtraKerningFactor (0.1f);
    }

    juce::String rateText (double rate)
    {
        const auto khz = rate / 1000.0;
        return (std::abs (khz - std::round (khz)) < 0.05 ? juce::String (juce::roundToInt (khz)) : juce::String (khz, 1)) + " kHz";
    }

    constexpr int labelGap = 6;
}

//==============================================================================
FieldButton::FieldButton (const juce::String& l)
    : HelpedButton (l), label (l)
{
}

void FieldButton::setValue (const juce::String& v)
{
    if (value != v)
    {
        value = v;
        setTitle (label + ": " + v);
        repaint();
    }
}

int FieldButton::widthFor (const juce::StringArray& values) const
{
    auto widest = 0.0f;
    for (const auto& v : values)
        widest = std::max (widest, textWidth (fonts->mono (type::control), v));
    // 9 px each side, the caret and its gap, and 3 px the fitting keeps spare.
    return (int) std::ceil (9.0f + textWidth (fonts->sans (type::label), label) + 1.0f + (float) labelGap + widest + 3.0f + 4.0f + 10.0f + 9.0f);
}

void FieldButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto& t = theme::current();
    const auto area = getLocalBounds().toFloat().reduced (0.5f);
    const auto corner = draw::buttonCorner;

    g.setColour (draw::buttonFill (t, false, down));
    g.fillRoundedRectangle (area, corner);
    g.setColour (highlighted ? t.zeroLine : t.line);
    g.drawRoundedRectangle (area, corner, 1.0f);

    auto content = area.reduced (9.0f, 0.0f);
    draw::icon (g, Icon::caretDown, content.removeFromRight (10.0f).withSizeKeepingCentre (10.0f, 10.0f), highlighted ? t.text : t.secondary);
    content.removeFromRight (4.0f);

    const auto labelFont = fonts->sans (type::label);
    g.setFont (labelFont);
    g.setColour (t.secondary);
    const auto lw = textWidth (labelFont, label) + 1.0f;
    g.drawText (label, content.removeFromLeft (lw), juce::Justification::centredLeft, false);
    content.removeFromLeft ((float) labelGap);

    g.setFont (fonts->mono (type::control));
    g.setColour (t.text);
    g.drawText (fitted (value, g.getCurrentFont(), content.getWidth()), content, juce::Justification::centredLeft, false);

    if (hasKeyboardFocus (false))
        draw::focusRing (g, *this, area, corner);
}

//==============================================================================
DisplayToolbar::DisplayToolbar (GalenaController& c)
    : controller (c)
{
    setTitle ("Display toolbar");
    setFocusContainerType (FocusContainerType::focusContainer);

    auto order = 1;
    for (auto* comp : std::initializer_list<juce::Component*> { &window, &live, &render, &filter })
    {
        addAndMakeVisible (comp);
        comp->setExplicitFocusOrder (order++);
    }

    window.setSmall (true);
    window.setMonoText (true);
    window.setHelp (helpFor ("scopeWindow"));
    window.onClick = [this] { openMenu (window, windowMenu(), [this] (int r) { performWindowItem (r); }); };

    live.setHelp (helpFor ("osLive"));
    live.onClick = [this] { openMenu (live, factorMenu (false), [this] (int r) { performFactorItem (false, r); }); };
    render.setHelp (helpFor ("osRender"));
    render.onClick = [this] { openMenu (render, factorMenu (true), [this] (int r) { performFactorItem (true, r); }); };
    filter.setHelp (helpFor ("osFilter"));
    filter.onClick = [this] { openMenu (filter, filterMenu(), [this] (int r) { performFilterItem (r); }); };

    update();
}

void DisplayToolbar::openMenu (juce::Component& target, juce::PopupMenu menu, std::function<void (int)> chosen)
{
    if (showMenu != nullptr)
        showMenu (target, std::move (menu), std::move (chosen));
}

juce::String DisplayToolbar::windowText (float seconds)
{
    return juce::String (juce::roundToInt (seconds)) + " s";
}

juce::String DisplayToolbar::filterText (OversamplingFilter f)
{
    return f == OversamplingFilter::minimum ? "Minimum" : "Linear";
}

void DisplayToolbar::update()
{
    const auto os = controller.oversampling();
    window.setText (windowText (controller.getScopeWindow()));
    live.setValue (GalenaController::factorText (controller.inEffect (os.live)));
    render.setValue (GalenaController::factorText (controller.inEffect (os.render)));
    filter.setValue (filterText (os.filter));

    if (os.filter != shownFilter || ! juce::exactlyEqual (controller.sampleRate(), shownRate) || shownLatency.isEmpty())
    {
        shownFilter = os.filter;
        shownRate = controller.sampleRate();
        shownLatency = controller.latencyText();
        repaint (latencyBox);
    }
}

void DisplayToolbar::resized()
{
    auto area = getLocalBounds();
    const auto h = getHeight();
    const auto caps = capsFont (*fonts);

    const auto scopeWidth = (int) std::ceil (textWidth (caps, "SCOPE")) + 2;
    scopeTitle = area.removeFromLeft (scopeWidth);
    area.removeFromLeft (8);
    // Wide enough for "10 s", so the button never resizes.
    const auto windowWidth = (int) std::ceil (textWidth (fonts->mono (type::label), "10 s")) + 32;
    window.setBounds (area.removeFromLeft (windowWidth).withSizeKeepingCentre (windowWidth, FieldButton::height));
    area.removeFromLeft (16);

    // As wide as the longest the latency reads ("0.15 ms", seven mono figures), so a new latency never moves the fields.
    const auto latencyWidth = (int) std::ceil (textWidth (fonts->mono (type::control), "0.00 ms")) + 2;
    latencyBox = area.removeFromRight (latencyWidth).withSizeKeepingCentre (latencyWidth, h);
    area.removeFromRight (10);

    const juce::StringArray factors { "Off", juce::String (juce::CharPointer_UTF8 ("32\xc3\x97")) };
    const auto filterWidth = filter.widthFor ({ "Linear", "Minimum" });
    const auto liveWidth = live.widthFor (factors), renderWidth = render.widthFor (factors);
    filter.setBounds (area.removeFromRight (filterWidth).withSizeKeepingCentre (filterWidth, FieldButton::height));
    area.removeFromRight (6);
    render.setBounds (area.removeFromRight (renderWidth).withSizeKeepingCentre (renderWidth, FieldButton::height));
    area.removeFromRight (6);
    live.setBounds (area.removeFromRight (liveWidth).withSizeKeepingCentre (liveWidth, FieldButton::height));
    area.removeFromRight (10);

    const auto osWidth = (int) std::ceil (textWidth (caps, "OVERSAMPLING")) + 2;
    osTitle = osWidth <= area.getWidth() ? area.removeFromRight (osWidth) : juce::Rectangle<int>();
}

void DisplayToolbar::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.background);

    g.setFont (capsFont (*fonts));
    g.setColour (t.secondary);
    g.drawText ("SCOPE", scopeTitle, juce::Justification::centredLeft, false);
    if (! osTitle.isEmpty())
        g.drawText ("OVERSAMPLING", osTitle, juce::Justification::centredRight, false);

    g.setFont (fonts->mono (type::control));
    g.drawText (shownLatency, latencyBox, juce::Justification::centredRight, false);
}

void DisplayToolbar::mouseMove (const juce::MouseEvent& e)
{
    // The read-out and the titles are no controls, but say what they are.
    const auto p = e.getPosition();
    const auto id = latencyBox.contains (p) ? "latency" : scopeTitle.contains (p) ? "scopeWindow" : osTitle.contains (p) ? "oversampling" : "";
    if (*id != 0)
    {
        reportHelp (*this, controller.help (id), true, false);
        helpShown = true;
    }
    else if (helpShown)
    {
        reportHelp (*this, {}, false, false);
        helpShown = false;
    }
}

void DisplayToolbar::mouseExit (const juce::MouseEvent&)
{
    if (helpShown)
        reportHelp (*this, {}, false, false);
    helpShown = false;
}

//==============================================================================
juce::PopupMenu DisplayToolbar::windowMenu() const
{
    juce::PopupMenu m;
    const auto current = controller.getScopeWindow();
    for (int i = 0; i < (int) std::size (GalenaController::scopeWindows); ++i)
    {
        const auto s = GalenaController::scopeWindows[i];
        m.addItem (i + 1, windowText (s), true, juce::approximatelyEqual (s, current));
    }
    return m;
}

void DisplayToolbar::performWindowItem (int id)
{
    if (id >= 1 && id <= (int) std::size (GalenaController::scopeWindows))
        controller.setScopeWindow (GalenaController::scopeWindows[id - 1]);
}

juce::PopupMenu DisplayToolbar::factorMenu (bool forRender) const
{
    const auto os = controller.oversampling();
    const auto chosen = forRender ? os.render : os.live;
    const auto rate = controller.sampleRate();

    juce::PopupMenu m;
    for (int i = 0; i < numOversamplingFactors; ++i)
    {
        auto text = GalenaController::factorText (i);
        // A choice above the cap is kept for a lower rate; here it runs at the most the rate allows.
        if (const auto runs = controller.inEffect (i); runs != i)
            text << "  (" << GalenaController::factorText (runs) << " at " << rateText (rate) << ")";
        m.addItem (i + 1, text, true, i == chosen);
    }
    return m;
}

void DisplayToolbar::performFactorItem (bool forRender, int id)
{
    if (id < 1 || id > numOversamplingFactors)
        return;

    if (forRender)
        controller.setRender (id - 1);
    else
        controller.setLive (id - 1);
    update();
}

juce::PopupMenu DisplayToolbar::filterMenu() const
{
    const auto current = controller.oversampling().filter;
    const auto rate = controller.sampleRate();

    juce::PopupMenu m;
    m.addItem (1, "Linear phase  (" + GalenaController::latencyText (OversamplingFilter::linear, rate) + ")", true,
               current == OversamplingFilter::linear);
    m.addItem (2, "Minimum phase  (" + GalenaController::latencyText (OversamplingFilter::minimum, rate) + ")", true,
               current == OversamplingFilter::minimum);
    return m;
}

void DisplayToolbar::performFilterItem (int id)
{
    if (id == 1 || id == 2)
    {
        controller.setFilter (id == 1 ? OversamplingFilter::linear : OversamplingFilter::minimum);
        update();
    }
}

} // namespace galena::ui
