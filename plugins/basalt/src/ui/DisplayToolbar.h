#pragma once

#include "common/ui/workbench/Widgets.h"
#include "ui/BasaltController.h"

namespace basalt::ui
{

/**
    The row over the timeline and the curve (PLAN.md, UI): the sidebar's toggle, the timeline's
    legend, its zoom and freeze; over the curve, Curve or Key EQ. The legend drops its entries from
    the right on a narrow window.
*/
class DisplayToolbar final : public juce::Component
{
public:
    explicit DisplayToolbar (BasaltController&);

    std::function<void()> onZoomMenu, onFreeze;

    void update();
    void setFrozen (bool);

    /** Where the curve begins, in this component's x: the tabs stand over it. */
    void setCurveLeft (int x) { curveLeft = x; }

    void paint (juce::Graphics&) override;
    void resized() override;

    ToolButton& getSidebar() noexcept { return sidebar; }
    MenuButton& getZoom() noexcept { return zoom; }
    ToolButton& getFreeze() noexcept { return freeze; }
    Segmented& getTabs() noexcept { return tabs; }

    struct LegendItem
    {
        juce::String name;
        juce::Rectangle<float> area;
    };
    const std::vector<LegendItem>& legend() const noexcept { return items; }

    static juce::String zoomText (float seconds) { return juce::String (juce::roundToInt (seconds)) + " s"; }

private:
    void layOutLegend();

    BasaltController& controller;
    juce::SharedResourcePointer<Fonts> fonts;

    ToolButton sidebar { "Levels panel", Icon::sidebarLeft };
    MenuButton zoom { "Zoom" };
    ToolButton freeze { "Freeze", Icon::freeze };
    Segmented tabs;

    std::vector<LegendItem> items;
    juce::Rectangle<int> legendArea;
    int curveLeft = 0;
    bool shownLifts = false, shownKey = false;
};

} // namespace basalt::ui
