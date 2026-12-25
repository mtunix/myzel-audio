#pragma once

#include "common/ui/TipButton.h"
#include "ui/Theme.h"

#include <functional>

namespace viridian::ui
{

/**
    One model in the studio's list: its number and name over its tagline. The kit's SelectorRow
    prints both on one line, which PROPORTIONAL and these taglines do not fit.
*/
class ModelRow final : public TipButton
{
public:
    ModelRow (int index, const juce::String& name, const juce::String& tagline);

    /** Up and Down in keyboard focus. */
    std::function<void (int delta)> onStep;

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override;
    bool keyPressed (const juce::KeyPress& key) override;

private:
    juce::SharedResourcePointer<Fonts> fonts;
    int index;
    juce::String name, tagline;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModelRow)
};

} // namespace viridian::ui
