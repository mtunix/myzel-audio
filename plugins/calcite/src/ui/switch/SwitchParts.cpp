#include "ui/switch/SwitchParts.h"

#include "common/ui/workbench/StatusLine.h"

namespace calcite::ui
{

namespace
{
    constexpr float panelCorner = 8.0f, panelEdge = 1.5f, panelPadX = 12.0f, panelPadY = 8.0f;
}

SlotMenuButton::SlotMenuButton (const juce::String& slotName)
    : HelpedButton (slotName + " Tap")
{
    setTitle (slotName + ": choose its Tap");
}

void SlotMenuButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto& t = wb::theme::current();
    const auto box = getLocalBounds().toFloat().reduced (0.5f);

    if (highlighted || down)
    {
        g.setColour (down ? t.hover : t.raised);
        g.fillRoundedRectangle (box, wb::draw::buttonCorner);
        g.setColour (t.zeroLine);
        g.drawRoundedRectangle (box, wb::draw::buttonCorner, 1.0f);
    }
    wb::draw::icon (g, wb::Icon::caretDown, box.withSizeKeepingCentre (10.0f, 10.0f), highlighted ? t.text : t.secondary);

    if (hasKeyboardFocus (false))
        wb::draw::focusRing (g, *this, box, wb::draw::buttonCorner);
}

//==============================================================================
ListenPanel::ListenPanel (const juce::String& name, bool isSlot)
    : HelpedButton (name), title (name.toUpperCase())
{
    setTitle ("Listen: " + name);
    setToggleable (true);

    if (isSlot)
    {
        menu = std::make_unique<SlotMenuButton> (name);
        addAndMakeVisible (*menu);
    }
}

void ListenPanel::show (const Content& c)
{
    if (c == content)
        return;

    content = c;
    setToggleState (content.active, juce::dontSendNotification);
    repaint();
}

void ListenPanel::resized()
{
    if (menu != nullptr)
        menu->setBounds (getWidth() - 5 - 20, 5, 20, 18);
}

float ListenPanel::numberSize() const
{
    // As tall as the panel allows, as long as the widest figure still fits across it.
    const auto room = (float) getWidth() - 2.0f * (float) textInset - 2.0f * panelEdge;
    const auto perPixel = wb::textWidth (fonts->mono (100.0f), wb::withMinus ("-99.9")) / 100.0f;
    return juce::jlimit (20.0f, 48.0f, std::floor (std::min ((float) getHeight() * 0.27f, room / perPixel)));
}

void ListenPanel::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto& t = wb::theme::current();
    const auto box = getLocalBounds().toFloat().reduced (panelEdge * 0.5f);
    const auto active = content.active;

    g.setColour (active ? t.selectedTint : (down ? t.hover : t.raised));
    g.fillRoundedRectangle (box, panelCorner);
    g.setColour (active ? t.accentText : (highlighted ? t.zeroLine : t.line));
    g.drawRoundedRectangle (box, panelCorner, panelEdge);

    auto inner = box.reduced ((float) textInset - panelEdge * 0.5f, panelPadY);

    auto titleFont = fonts->sansSemiBold (12.0f);
    titleFont.setExtraKerningFactor (0.14f);
    g.setFont (titleFont);
    g.setColour (active ? t.accentText : t.secondary);
    g.drawText (title, inner.removeFromTop (16.0f), juce::Justification::centredLeft, false);

    auto noteRow = inner.removeFromBottom (14.0f);
    if (content.lamp)
    {
        drawLamp (g, { noteRow.getX() + 3.0f, noteRow.getCentreY() }, 6.0f, content.lit);
        noteRow.removeFromLeft (11.0f);
    }
    g.setFont (fonts->sans (wb::type::label));
    g.setColour (t.secondary);
    g.drawText (wb::fitted (content.note, g.getCurrentFont(), noteRow.getWidth()), noteRow, juce::Justification::centredLeft, false);

    // The figure, with its unit beside it where the panel has the room (the status line names it anyway).
    const auto numberFont = fonts->mono (numberSize());
    const auto unitFont = fonts->mono (wb::type::control);
    const auto number = content.loudness.isEmpty() ? juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x94")) : content.loudness;
    const auto numberWidth = wb::textWidth (numberFont, wb::withMinus ("-99.9")) + 1.0f;
    const auto baseline = inner.getCentreY() + numberFont.getAscent() * 0.5f - 1.0f;

    g.setFont (numberFont);
    g.setColour (content.loudness.isEmpty() ? t.secondary : t.text);
    g.drawSingleLineText (number, juce::roundToInt (inner.getX()), juce::roundToInt (baseline));

    if (numberWidth + 5.0f + wb::textWidth (unitFont, "LUFS") <= inner.getWidth())
    {
        g.setFont (unitFont);
        g.setColour (t.secondary);
        g.drawSingleLineText ("LUFS", juce::roundToInt (inner.getX() + wb::textWidth (numberFont, number) + 6.0f), juce::roundToInt (baseline));
    }

    if (hasKeyboardFocus (false))
        wb::draw::focusRing (g, *this, box, panelCorner);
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
        wb::draw::focusRing (g, *this, box, wb::draw::buttonCorner);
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

LinkStatusLine::Areas LinkStatusLine::areas() const
{
    Areas a;
    auto area = getLocalBounds().toFloat().withTrimmedTop (1.0f).reduced (12.0f, 0.0f);
    area.removeFromRight ((float) reservedRight);

    if (content.manual)
    {
        // The sentence first: the words give way to the keycap alone where it needs the room.
        const auto titleWidth = wb::textWidth (fonts->sansSemiBold (wb::type::control), content.title) + 1.0f;
        const auto left = titleWidth + 6.0f + wb::textWidth (fonts->sans (wb::type::control), content.text);
        a.words = left + 12.0f + manualLinkWidth (true) <= area.getWidth();
        a.manual = area.removeFromRight (manualLinkWidth (a.words));
        area.removeFromRight (12.0f);
    }
    a.area = area;
    return a;
}

float LinkStatusLine::manualLinkWidth (bool withWords)
{
    juce::SharedResourcePointer<wb::Fonts> fonts;
    const auto key = wb::draw::keycapWidth ("F1");
    return withWords ? wb::textWidth (fonts->sansMedium (wb::type::control), wb::StatusLine::manualLabel) + 5.0f + key + 1.0f : key;
}

juce::Rectangle<float> LinkStatusLine::manualLinkArea() const
{
    return content.manual ? areas().manual : juce::Rectangle<float>();
}

bool LinkStatusLine::manualLinkHasWords() const
{
    return content.manual && areas().words;
}

bool LinkStatusLine::holdsPointer() const
{
    return isShowing() && getLocalBounds().contains (getMouseXYRelative());
}

void LinkStatusLine::mouseMove (const juce::MouseEvent& e)
{
    const auto over = manualLinkArea().contains (e.position);
    if (over != overLink)
    {
        overLink = over;
        setMouseCursor (over ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void LinkStatusLine::mouseExit (const juce::MouseEvent&)
{
    overLink = false;
    if (onPointerLeft != nullptr)
        onPointerLeft();
}

void LinkStatusLine::mouseUp (const juce::MouseEvent& e)
{
    // On release: the press closed an open card on its way through the editor; this opens the one asked for.
    if (e.mouseWasClicked() && manualLinkArea().contains (e.position) && onManual != nullptr)
        onManual();
}

void LinkStatusLine::paint (juce::Graphics& g)
{
    const auto& t = wb::theme::current();
    g.fillAll (t.canvas);
    g.setColour (t.lineSoft);
    g.fillRect (getLocalBounds().toFloat().removeFromTop (1.0f));

    const auto a = areas();
    auto area = a.area;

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

    if (content.manual)
    {
        auto link = a.manual;
        if (a.words)
        {
            const auto linkFont = fonts->sansMedium (wb::type::control);
            const auto w = wb::textWidth (linkFont, wb::StatusLine::manualLabel) + 1.0f;
            const auto label = link.removeFromLeft (w);
            g.setFont (linkFont);
            g.setColour (t.accentText);
            g.drawText (wb::StatusLine::manualLabel, label, juce::Justification::centredLeft, false);
            if (overLink)
                g.fillRect (label.getX(), std::round (label.getCentreY() + linkFont.getAscent() * 0.5f) + 1.0f, w - 1.0f, 1.0f);
            link.removeFromLeft (5.0f);
        }
        wb::draw::keycap (g, link.withWidth (wb::draw::keycapWidth ("F1")), "F1");
    }
}

} // namespace calcite::ui
