#include "ui/ControlBar.h"

#include "plugin/Parameters.h"

namespace galena::ui
{

//==============================================================================
LampButton::LampButton (const juce::String& name)
    : HelpedButton (name)
{
    setToggleable (true);
}

int LampButton::idealWidth() const
{
    return (int) std::ceil (14.0f + lamp + 8.0f + textWidth (fonts->sansMedium (type::button), getName()) + 16.0f);
}

void LampButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto& t = theme::current();
    const auto area = getLocalBounds().toFloat().reduced (0.5f);
    const auto radius = area.getHeight() * 0.5f;
    const auto lit = isLit();

    g.setColour (down ? t.hover : t.raised);
    g.fillRoundedRectangle (area, radius);
    g.setColour (highlighted ? t.zeroLine : t.line);
    g.drawRoundedRectangle (area, radius, 1.0f);

    auto content = area.reduced (14.0f, 0.0f);
    const auto dot = content.removeFromLeft (lamp).withSizeKeepingCentre (lamp, lamp);
    g.setColour (lit ? t.accentText : t.zeroLine);
    g.fillEllipse (dot);
    content.removeFromLeft (8.0f);

    g.setColour (lit || highlighted ? t.text : t.secondary);
    g.setFont (fonts->sansMedium (type::button));
    g.drawText (getName(), content, juce::Justification::centredLeft, false);

    if (hasKeyboardFocus (false))
        draw::focusRing (g, area, radius);
}

//==============================================================================
ControlBar::ControlBar (GalenaController& c)
    : controller (c),
      ceilingBinding (c, params::ceiling),
      outputBinding (c, params::output),
      ceilingKnob (ceilingBinding, "Ceiling"),
      outputKnob (outputBinding, "Output"),
      mode ("Mode", params::modeNames())
{
    setTitle ("Controls");
    setFocusContainerType (FocusContainerType::focusContainer);

    ceilingKnob.setHelp (c.help (params::ceiling));
    outputKnob.setHelp (c.help (params::output));
    // Output is a gain around 0 dB: its arc grows from the top either way.
    outputKnob.setArcOrigin (0.5f);
    for (auto* knob : { &ceilingKnob, &outputKnob })
        knob->setOpenFocusRing (true);

    mode.setHelp (c.help (params::mode));
    mode.getIndex = [this] { return (int) controller.mode(); };
    mode.setIndex = [this] (int i) { controller.setNormalised (params::mode, controller.parameter (params::mode).convertTo0to1 ((float) i)); };

    autoGain.setHelp (c.help (params::autoGain));
    autoGain.onClick = [this] { controller.toggle (params::autoGain); };

    delta.setHelp (c.help (params::delta));
    delta.setLatched (Icon::none);
    delta.setToggleable (true);
    delta.onClick = [this] { controller.toggle (params::delta); };

    auto order = 1;
    for (auto* comp : controls())
    {
        addAndMakeVisible (comp);
        comp->setExplicitFocusOrder (order++);
    }

    setCompact (false);
    update();
}

std::vector<juce::Component*> ControlBar::controls()
{
    return { &ceilingKnob, &mode, &autoGain, &outputKnob, &delta };
}

void ControlBar::setCompact (bool c)
{
    compact = c;
    ceilingKnob.setDiameter (c ? 60.0f : 76.0f, c);
    outputKnob.setDiameter (c ? 46.0f : 56.0f, c);
    mode.setCompact (c);
    resized();
}

void ControlBar::update()
{
    ceilingKnob.update();
    outputKnob.update();
    mode.update();

    autoGain.setLit (controller.autoGainOn());

    const auto on = controller.deltaOn();
    delta.setOn (on);
    if (delta.getToggleState() != on)
        delta.setToggleState (on, juce::dontSendNotification);

    const auto ceiling = controller.plain (params::ceiling);
    if (! juce::exactlyEqual (ceiling, shownAutoGainFor) || controller.autoGainOn() != shownAutoGainOn)
    {
        shownAutoGainFor = ceiling;
        shownAutoGain = controller.autoGainText();
        shownAutoGainOn = controller.autoGainOn();
        repaint (autoGainReadout.getSmallestIntegerContainer().expanded (2));
    }
}

void ControlBar::resized()
{
    const auto w = (float) getWidth(), h = (float) getHeight();
    const auto big = ceilingKnob.getDiameter(), small = outputKnob.getDiameter();
    const auto bigHeight = (float) RingKnob::heightFor (big, compact);
    const auto top = std::round ((h - bigHeight) * 0.5f);
    const auto cy = top + big * 0.5f;           // the line every control centres on

    const auto labelFont = fonts->sans (type::label);
    const auto ceilingWidth = std::max (big + 8.0f, ceilingKnob.labelWidth() + 8.0f);
    const auto outputWidth = std::max (small + 16.0f, 72.0f);
    const auto modeWidth = mode.wellWidth();
    const auto autoGainWidth = (float) autoGain.idealWidth();
    const auto deltaButtonWidth = std::ceil (textWidth (fonts->sans (type::button), "Delta")) + 36.0f;
    const auto deltaWidth = std::max (deltaButtonWidth, std::ceil (textWidth (labelFont, deltaCaptionText)) + 2.0f);
    const float widths[] { ceilingWidth, modeWidth, autoGainWidth, outputWidth, deltaWidth };

    auto total = 0.0f;
    for (const auto cw : widths)
        total += cw;

    // The mock's 40 px at each end, less on a narrow window; what is left spreads evenly between the cells.
    const auto edge = juce::jlimit (12.0f, 40.0f, (w - total) / 6.0f);
    const auto gap = std::max (8.0f, (w - 2.0f * edge - total) / 4.0f);
    auto x = edge;
    std::array<float, 5> left {};
    for (size_t i = 0; i < 5; ++i)
    {
        left[i] = std::round (x);
        x += widths[i] + gap;
    }

    ceilingKnob.setBounds (juce::Rectangle<float> (left[0], top, ceilingWidth, bigHeight).toNearestInt());

    const auto modeTop = std::round (cy - Segmented::wellHeight * 0.5f);
    mode.setBounds (juce::Rectangle<float> (left[1], modeTop, modeWidth, Segmented::wellHeight).toNearestInt());
    modeCaption = { left[1], modeTop + Segmented::wellHeight + 6.0f, modeWidth, 14.0f };

    const auto pillTop = std::round (cy - (float) LampButton::height * 0.5f);
    autoGain.setBounds (juce::Rectangle<float> (left[2], pillTop, autoGainWidth, (float) LampButton::height).toNearestInt());
    autoGainReadout = { left[2], pillTop + (float) LampButton::height + 5.0f, autoGainWidth, 15.0f };

    const auto smallHeight = (float) RingKnob::heightFor (small, compact);
    outputKnob.setBounds (juce::Rectangle<float> (left[3], std::round (cy - small * 0.5f), outputWidth, smallHeight).toNearestInt());

    delta.setBounds (juce::Rectangle<float> (left[4] + (deltaWidth - deltaButtonWidth) * 0.5f, pillTop, deltaButtonWidth, (float) LampButton::height)
                         .toNearestInt());
    deltaCaption = { left[4], pillTop + (float) LampButton::height + 5.0f, deltaWidth, 15.0f };
}

void ControlBar::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.surface);
    g.setColour (t.line);
    g.fillRect (0.0f, 0.0f, (float) getWidth(), 1.0f);

    g.setFont (fonts->sans (type::label));
    g.setColour (t.secondary);
    g.drawText ("Mode", modeCaption, juce::Justification::centredTop, false);
    g.drawText (deltaCaptionText, deltaCaption, juce::Justification::centredTop, false);

    // The gain Auto Gain adds for this Ceiling; secondary while it is off, still to be read as what it would add.
    g.setFont (fonts->mono (type::control));
    g.setColour (shownAutoGainOn ? t.text : t.secondary);
    g.drawText (shownAutoGain, autoGainReadout, juce::Justification::centredTop, false);
}

} // namespace galena::ui
