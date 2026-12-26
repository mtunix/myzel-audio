#include "ui/Parts.h"

#include "dsp/learn/Status.h"
#include "plugin/Parameters.h"

namespace spinel::ui
{

namespace
{
    constexpr int buttonHeight = 24;

    void drawLamp (juce::Graphics& g, juce::Point<float> centre, const StatusText& status)
    {
        const auto& t = wb::theme::current();
        const auto lamp = juce::Rectangle<float> (7.0f, 7.0f).withCentre (centre);
        g.setColour (status.lit ? t.accentText : status.warning ? t.text : t.secondary);
        if (status.lit)
            g.fillEllipse (lamp);
        else
            g.drawEllipse (lamp.reduced (0.75f), 1.5f);
    }
}

Header::Header (SpinelController& c)
    : controller (c)
{
    setTitle ("Header");
    setFocusContainerType (FocusContainerType::focusContainer);
    for (auto* b : { &undo, &redo, &bypass, &settings })
        addAndMakeVisible (b);
    undo.setHelp (controller.help ("undo"));
    redo.setHelp (controller.help ("redo"));
    bypass.setHelp (controller.help (params::bypass));
    settings.setHelp (controller.help ("settings"));
    bypass.setCaution (true);
    undo.onClick = [this] { controller.undo(); };
    redo.onClick = [this] { controller.redo(); };
    bypass.onClick = [this] { controller.toggle (params::bypass); };
}

void Header::update()
{
    undo.setEnabled (controller.canUndo());
    redo.setEnabled (controller.canRedo());
    bypass.setOn (controller.flag (params::bypass));
    bypass.setToggleState (controller.flag (params::bypass), juce::dontSendNotification);
}

void Header::paint (juce::Graphics& g)
{
    const auto& t = wb::theme::current();
    const auto bounds = getLocalBounds().toFloat();
    g.fillAll (t.surface);
    g.setColour (t.line);
    g.fillRect (bounds.withTop (bounds.getBottom() - 1.0f));

    // The lane's cube (common/DESIGN.md, Workbench, Header), at the kit's size.
    auto left = bounds.reduced (12.0f, 0.0f);
    const auto box = left.removeFromLeft (18.0f).withSizeKeepingCentre (18.0f, 20.0f);
    const auto at = juce::AffineTransform::translation (box.getX(), box.getY() - 0.5f);
    static const auto outline = juce::Drawable::parseSVGPath ("M9 1.5 16.5 5.5V14.5L9 18.5 1.5 14.5V5.5Z");
    static const auto edges = juce::Drawable::parseSVGPath ("M1.5 5.5 9 9.5 16.5 5.5M9 9.5V18.5");
    g.setColour (t.accentFill);
    g.fillPath (outline, at);
    g.setColour (t.removedEdge);
    g.strokePath (outline, juce::PathStrokeType (1.0f, juce::PathStrokeType::curved), at);
    g.setColour (t.background);
    g.strokePath (edges, juce::PathStrokeType (1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), at);
    left.removeFromLeft (8.0f);

    const auto& brand = wb::brand();
    const auto nameFont = fonts->sansSemiBold (wb::type::wordmark);
    g.setFont (nameFont);
    g.setColour (t.text);
    g.drawText (brand.name, left.removeFromLeft (wb::textWidth (nameFont, brand.name) + 1.0f), juce::Justification::centredLeft, false);
    left.removeFromLeft (6.0f);
    g.setFont (fonts->mono (wb::type::axis));
    g.setColour (t.secondary);
    g.drawText (brand.version, left, juce::Justification::centredLeft, false);
}

void Header::resized()
{
    auto area = getLocalBounds().reduced (10, 0);
    const auto place = [&] (wb::ToolButton& b, int width, int gapAfter)
    {
        b.setBounds (area.removeFromRight (width).withSizeKeepingCentre (width, buttonHeight));
        area.removeFromRight (gapAfter);
    };
    place (settings, buttonHeight, 6);
    place (bypass, static_cast<int> (std::ceil (bypass.idealWidth())), 14);
    place (redo, buttonHeight, 4);
    place (undo, buttonHeight, 0);
}

StatusLabel::StatusLabel() { setTitle ("Status"); }

void StatusLabel::show (const StatusText& s)
{
    if (s.title == status.title && s.detail == status.detail && s.lit == status.lit && s.warning == status.warning)
        return;
    status = s;
    setDescription (s.title + ": " + s.detail);
    repaint();
}

void StatusLabel::paint (juce::Graphics& g)
{
    const auto& t = wb::theme::current();
    auto area = getLocalBounds().toFloat();
    const auto titleFont = fonts->sansSemiBold (wb::type::button), detailFont = fonts->sans (wb::type::button);
    // Beside the title where there is room, else under it: what to do next must not be cut short.
    const auto titleWidth = wb::textWidth (titleFont, status.title) + 1.0f;
    if (14.0f + titleWidth + 7.0f + wb::textWidth (detailFont, status.detail) > area.getWidth() && area.getHeight() >= 48.0f)
    {
        auto block = area.withSizeKeepingCentre (area.getWidth(), 48.0f);
        auto top = block.removeFromTop (17.0f);
        drawLamp (g, { top.getX() + 3.5f, top.getCentreY() }, status);
        g.setFont (titleFont);
        g.setColour (t.text);
        g.drawText (status.title, top.withTrimmedLeft (14.0f), juce::Justification::centredLeft, false);
        g.setFont (detailFont);
        g.setColour (t.secondary);
        g.drawFittedText (status.detail, block.withTrimmedLeft (14.0f).toNearestInt(), juce::Justification::topLeft, 2, 1.0f);
        return;
    }
    drawLamp (g, { area.getX() + 3.5f, area.getCentreY() }, status);
    area.removeFromLeft (14.0f);
    g.setFont (titleFont);
    g.setColour (t.text);
    g.drawText (status.title, area.removeFromLeft (titleWidth), juce::Justification::centredLeft, false);
    area.removeFromLeft (7.0f);
    g.setFont (detailFont);
    g.setColour (t.secondary);
    g.drawText (wb::fitted (status.detail, detailFont, area.getWidth()), area, juce::Justification::centredLeft, false);
}

DoublesList::DoublesList (SpinelController& controller)
{
    setTitle ("Doubles");
    setHelp (controller.help ("doubles"));
}

void DoublesList::show (std::vector<Row> rows)
{
    if (rows == shown)
        return;
    shown = std::move (rows);
    juce::StringArray words;
    for (const auto& r : shown)
        words.add (r.name + ": " + describe (r.status).title);
    setDescription (words.isEmpty() ? juce::String ("No doubles follow this lead") : words.joinIntoString (", "));
    repaint();
}

void DoublesList::paint (juce::Graphics& g)
{
    const auto& t = wb::theme::current();
    g.fillAll (t.canvas);
    auto area = getLocalBounds().toFloat();
    if (shown.empty())
    {
        g.setFont (fonts->sans (wb::type::preset));
        g.setColour (t.text);
        g.drawFittedText ("Put Spinel on each double: it follows this lead and appears here", getLocalBounds().reduced (24), juce::Justification::centred, 2);
        return;
    }

    const auto nameFont = fonts->sansMedium (wb::type::preset), wordFont = fonts->sansSemiBold (wb::type::button), detailFont = fonts->sans (wb::type::button);
    const auto nameWidth = std::min (240.0f, area.getWidth() * 0.34f);
    for (const auto& row : shown)
    {
        auto line = area.removeFromTop (static_cast<float> (rowHeight));
        g.setColour (t.lineSoft);
        g.fillRect (line.withTop (line.getBottom() - 1.0f));
        line = line.reduced (14.0f, 0.0f);
        const auto status = describe (row.status);
        g.setFont (nameFont);
        g.setColour (t.text);
        g.drawText (wb::fitted (row.name, nameFont, nameWidth - 12.0f), line.removeFromLeft (nameWidth), juce::Justification::centredLeft, false);
        drawLamp (g, { line.getX() + 3.5f, line.getCentreY() }, status);
        line.removeFromLeft (14.0f);
        g.setFont (wordFont);
        g.setColour (t.text);
        g.drawText (status.title, line.removeFromLeft (wb::textWidth (wordFont, status.title) + 1.0f), juce::Justification::centredLeft, false);
        line.removeFromLeft (7.0f);
        g.setFont (detailFont);
        g.setColour (t.secondary);
        g.drawText (wb::fitted (status.detail, detailFont, line.getWidth()), line, juce::Justification::centredLeft, false);
    }
}

} // namespace spinel::ui
