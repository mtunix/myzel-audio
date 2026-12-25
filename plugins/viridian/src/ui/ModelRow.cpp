#include "ui/ModelRow.h"

#include "common/ui/Drawing.h"
#include "common/ui/StudioTheme.h"

namespace viridian::ui
{

ModelRow::ModelRow (int i, const juce::String& n, const juce::String& t)
    : TipButton (n),
      index (i),
      name (n),
      tagline (t)
{
    setTitle (n + " model");
    setDescription (t);
    setWantsKeyboardFocus (true);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

bool ModelRow::keyPressed (const juce::KeyPress& key)
{
    const auto up = key.isKeyCode (juce::KeyPress::upKey);
    if (onStep != nullptr && (up || key.isKeyCode (juce::KeyPress::downKey)))
    {
        onStep (up ? -1 : 1);
        return true;
    }
    return juce::Button::keyPressed (key);
}

void ModelRow::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto& p = Theme::studio();
    const auto on = getToggleState();
    const auto area = getLocalBounds().toFloat();

    if (on || highlighted || down)
    {
        g.setColour (on ? p.accentSoft : p.hover);
        g.fillRoundedRectangle (area, 4.0f);
    }
    if (on)
    {
        g.setColour (p.accent);
        g.fillRoundedRectangle (area.withWidth (3.0f).reduced (0.0f, 5.0f), 1.5f);
    }

    g.setFont (fonts->label (studio::smallSize));
    g.setColour (on ? p.accent : p.textFaint);
    g.drawText (juce::String (index + 1), area.withTrimmedLeft (8.0f).withWidth (14.0f), juce::Justification::centredRight, false);

    const auto text = area.withTrimmedLeft (32.0f).withTrimmedRight (6.0f);
    g.setFont (drawing::tracked (fonts->legend (11.0f), 0.08f));
    g.setColour (on ? p.text : p.text.withAlpha (0.86f));
    g.drawText (name.toUpperCase(), text.withHeight (13.0f).translated (0.0f, 3.0f), juce::Justification::centredLeft, false);
    g.setFont (fonts->label (studio::smallSize));
    g.setColour (p.textDim);
    g.drawText (tagline, text.withTop (area.getY() + 16.0f).withHeight (11.0f), juce::Justification::centredLeft, false);

    if (hasKeyboardFocus (false))
    {
        g.setColour (p.accent);
        g.drawRoundedRectangle (area.reduced (0.5f), 4.0f, 1.0f);
    }
}

} // namespace viridian::ui
