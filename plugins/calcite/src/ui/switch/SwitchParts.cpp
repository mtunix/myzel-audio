#include "ui/switch/SwitchParts.h"

namespace calcite::ui
{

namespace
{
    constexpr float panelCorner = 8.0f, panelEdge = 1.5f, panelPadX = 12.0f, panelPadY = 8.0f;
}

ListenPanel::ListenPanel (const juce::String& name, const juce::String& s)
    : HelpedButton (name), title (name.toUpperCase()), subtitle (s)
{
    setTitle ("Listen: " + name);
    setToggleable (true);
}

void ListenPanel::show (bool shouldBeActive, const juce::String& newLoudness)
{
    if (shouldBeActive == active && newLoudness == loudness)
        return;

    active = shouldBeActive;
    loudness = newLoudness;
    setToggleState (active, juce::dontSendNotification);
    repaint();
}

float ListenPanel::numberSize() const
{
    // As tall as the panel allows, as long as the widest figure and its unit still fit across it.
    const auto room = (float) getWidth() - 2.0f * panelPadX - 2.0f * panelEdge - 5.0f
                    - wb::textWidth (fonts->mono (wb::type::control), "LUFS");
    const auto perPixel = wb::textWidth (fonts->mono (100.0f), wb::withMinus ("-99.9")) / 100.0f;
    return juce::jlimit (26.0f, 48.0f, std::floor (std::min ((float) getHeight() * 0.27f, room / perPixel)));
}

void ListenPanel::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto& t = wb::theme::current();
    const auto box = getLocalBounds().toFloat().reduced (panelEdge * 0.5f);

    g.setColour (active ? t.selectedTint : (down ? t.hover : t.raised));
    g.fillRoundedRectangle (box, panelCorner);
    g.setColour (active ? t.accentText : (highlighted ? t.zeroLine : t.line));
    g.drawRoundedRectangle (box, panelCorner, panelEdge);

    auto inner = box.reduced (panelPadX, panelPadY);

    auto titleFont = fonts->sansSemiBold (12.0f);
    titleFont.setExtraKerningFactor (0.14f);
    g.setFont (titleFont);
    g.setColour (active ? t.accentText : t.secondary);
    g.drawText (title, inner.removeFromTop (16.0f), juce::Justification::centredLeft, false);

    g.setFont (fonts->sans (wb::type::label));
    g.setColour (t.secondary);
    g.drawText (wb::fitted (subtitle, g.getCurrentFont(), inner.getWidth()), inner.removeFromBottom (14.0f),
                juce::Justification::centredLeft, false);

    // The figure and its unit share a baseline, centred in what is left.
    const auto numberFont = fonts->mono (numberSize());
    const auto unitFont = fonts->mono (wb::type::control);
    const auto number = loudness.isEmpty() ? juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x94")) : loudness;
    const auto numberWidth = wb::textWidth (numberFont, number) + 1.0f;
    const auto baseline = inner.getCentreY() + numberFont.getAscent() * 0.5f - 1.0f;

    g.setFont (numberFont);
    g.setColour (loudness.isEmpty() ? t.secondary : t.text);
    g.drawSingleLineText (number, juce::roundToInt (inner.getX()), juce::roundToInt (baseline));

    g.setFont (unitFont);
    g.setColour (t.secondary);
    g.drawSingleLineText ("LUFS", juce::roundToInt (inner.getX() + numberWidth + 5.0f), juce::roundToInt (baseline));

    if (hasKeyboardFocus (false))
        wb::draw::focusRing (g, box, panelCorner);
}

//==============================================================================
ReferenceButton::ReferenceButton()
    : HelpedButton ("Reference")
{
    setTitle ("Reference");
}

void ReferenceButton::show (const juce::String& newText, bool shouldLight, bool isChosen)
{
    if (newText == text && shouldLight == lit && isChosen == chosen)
        return;

    text = newText;
    lit = shouldLight;
    chosen = isChosen;
    setTitle ("Reference: " + text);
    repaint();
}

void ReferenceButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto& t = wb::theme::current();
    const auto box = getLocalBounds().toFloat().reduced (0.5f);

    g.setColour (down ? t.hover : t.raised);
    g.fillRoundedRectangle (box, wb::draw::buttonCorner);
    g.setColour (highlighted ? t.zeroLine : t.line);
    g.drawRoundedRectangle (box, wb::draw::buttonCorner, 1.0f);

    auto inner = box.reduced (8.0f, 0.0f);
    drawLamp (g, { inner.getX() + 3.0f, box.getCentreY() }, 6.0f, lit);
    inner.removeFromLeft (13.0f);

    const auto caret = inner.removeFromRight (10.0f);
    wb::draw::icon (g, wb::Icon::caretDown, caret.withSizeKeepingCentre (10.0f, 10.0f), t.secondary);
    inner.removeFromRight (4.0f);

    g.setFont (fonts->sans (wb::type::control));
    g.setColour (chosen ? t.text : t.secondary);
    g.drawText (wb::fitted (text, g.getCurrentFont(), inner.getWidth()), inner, juce::Justification::centredLeft, false);

    if (hasKeyboardFocus (false))
        wb::draw::focusRing (g, box, wb::draw::buttonCorner);
}

//==============================================================================
PlacementButton::PlacementButton()
    : HelpedButton ("Placement")
{
    setTitle ("Placement");
}

void PlacementButton::show (const juce::String& newText, bool isAnyTrack)
{
    if (newText == text && isAnyTrack == anyTrack)
        return;

    text = newText;
    anyTrack = isAnyTrack;
    setTitle ("Placement: " + text);
    repaint();
}

int PlacementButton::idealWidth() const
{
    // Padding 8 and 7, the caret 10 after a 4 px gap, and 4 px so the text never meets the clip.
    return (int) std::ceil (wb::textWidth (fonts->sans (wb::type::control), text)) + 8 + 4 + 10 + 7 + 4;
}

void PlacementButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto& t = wb::theme::current();
    const auto box = getLocalBounds().toFloat().reduced (0.5f);

    g.setColour (down ? t.hover : t.raised);
    g.fillRoundedRectangle (box, wb::draw::buttonCorner);
    g.setColour (highlighted ? t.zeroLine : t.line);
    g.drawRoundedRectangle (box, wb::draw::buttonCorner, 1.0f);

    auto inner = box.withTrimmedLeft (8.0f).withTrimmedRight (7.0f);
    const auto caret = inner.removeFromRight (10.0f);
    wb::draw::icon (g, wb::Icon::caretDown, caret.withSizeKeepingCentre (10.0f, 10.0f), t.secondary);
    inner.removeFromRight (4.0f);

    // Any track is the exception, and costs latency: it reads in the text colour, Master bus recedes.
    g.setFont (fonts->sans (wb::type::control));
    g.setColour (anyTrack ? t.text : t.secondary);
    g.drawText (text, inner, juce::Justification::centredLeft, false);

    if (hasKeyboardFocus (false))
        wb::draw::focusRing (g, box, wb::draw::buttonCorner);
}

//==============================================================================
void LinkStatusLine::setReservedRight (int pixels)
{
    if (pixels == reservedRight)
        return;

    reservedRight = pixels;
    repaint();
}

void LinkStatusLine::show (const Content& c)
{
    if (c == content)
        return;

    content = c;
    repaint();
}

void LinkStatusLine::paint (juce::Graphics& g)
{
    const auto& t = wb::theme::current();
    auto area = getLocalBounds().toFloat();

    g.fillAll (t.canvas);
    g.setColour (t.lineSoft);
    g.fillRect (area.removeFromTop (1.0f));
    area = area.reduced (12.0f, 0.0f);
    area.removeFromRight ((float) reservedRight);

    const auto titleFont = fonts->sansSemiBold (wb::type::control);
    const auto textFont = fonts->sans (wb::type::control);
    const auto summaryFont = fonts->mono (wb::type::control);

    // The summary yields to the left side when the two do not fit.
    const auto titleWidth = wb::textWidth (titleFont, content.title) + 1.0f;
    const auto lampWidth = content.lamp ? 14.0f : 0.0f;
    const auto leftWidth = lampWidth + titleWidth + 6.0f + wb::textWidth (textFont, content.text);
    const auto summaryWidth = wb::textWidth (summaryFont, content.summary) + 1.0f;

    if (content.summary.isNotEmpty() && leftWidth + 16.0f + summaryWidth <= area.getWidth())
    {
        g.setFont (summaryFont);
        g.setColour (t.secondary);
        g.drawText (content.summary, area.removeFromRight (summaryWidth), juce::Justification::centredRight, false);
        area.removeFromRight (16.0f);
    }

    if (content.lamp)
    {
        drawLamp (g, { area.getX() + 3.5f, area.getCentreY() }, 7.0f, content.lit);
        area.removeFromLeft (lampWidth);
    }

    g.setFont (titleFont);
    g.setColour (t.text);
    g.drawText (wb::fitted (content.title, titleFont, area.getWidth()), area.removeFromLeft (std::min (titleWidth, area.getWidth())),
                juce::Justification::centredLeft, false);
    area.removeFromLeft (6.0f);

    g.setFont (textFont);
    g.setColour (t.secondary);
    g.drawText (wb::fitted (content.text, textFont, area.getWidth()), area, juce::Justification::centredLeft, false);
}

} // namespace calcite::ui
