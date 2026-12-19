#pragma once

#include "ui/Theme.h"

namespace agate::ui
{

/** A view not built yet: its name and what it will show, on the canvas. The view builders replace it with their own paint. */
inline void paintPlaceholder (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& name, const juce::String& line)
{
    const auto& t = theme::current();
    juce::SharedResourcePointer<Fonts> fonts;
    g.setColour (t.canvas);
    g.fillRect (area);
    g.setColour (t.lineSoft);
    g.drawRect (area, 1);

    auto text = area.withSizeKeepingCentre (std::min (area.getWidth() - 32, 420), 44);
    g.setColour (t.secondary);
    g.setFont (fonts->sansSemiBold (type::caps).withExtraKerningFactor (0.08f));
    g.drawText (name.toUpperCase(), text.removeFromTop (18), juce::Justification::centred, false);
    g.setColour (t.faint);
    g.setFont (fonts->sans (type::label));
    g.drawFittedText (line, text, juce::Justification::centredTop, 2, 1.0f);
}

} // namespace agate::ui
