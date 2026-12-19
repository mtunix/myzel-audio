#pragma once

#include "common/ui/workbench/Widgets.h"

#include <functional>

namespace agate::ui
{

/**
    The kit's FilledButton and MenuButton draw no disabled look (src/ui/DESIGN.md, Controls): while its button is
    disabled, this sibling covers it with one, the outline in the line colour and the label in faint over the panel.
    Made after the button has its parent; it follows the button's bounds, visibility and enablement.
*/
class DisabledCover final : public juce::Component,
                            private juce::ComponentListener
{
public:
    DisabledCover (juce::Button&, std::function<juce::String()> label);
    ~DisabledCover() override;

    void paint (juce::Graphics&) override;

private:
    void componentMovedOrResized (juce::Component&, bool, bool) override { follow(); }
    void componentVisibilityChanged (juce::Component&) override { follow(); }
    void componentEnablementChanged (juce::Component&) override { follow(); }
    void follow();

    juce::Button& button;
    std::function<juce::String()> label;
    juce::SharedResourcePointer<myzel::workbench::Fonts> fonts;
};

} // namespace agate::ui
