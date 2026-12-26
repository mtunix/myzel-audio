#pragma once

#include "common/ui/workbench/Widgets.h"
#include "ui/HaliteController.h"

namespace halite::ui
{

/** Follow (Blocks, in Freeze's place): the view turns the page with the playhead while it is lit. */
class FollowButton final : public HelpedButton
{
public:
    FollowButton();

    void setOn (bool o) { if (on != o) { on = o; repaint(); } }
    bool isOn() const noexcept { return on; }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    bool on = false;
};

/**
    The display's toolbar (PLAN.md, Parts; Blocks): the mode Live | Blocks, in Live the view tabs Timeline | Cloud, the
    legend, zoom, freeze (in Blocks follow), and the sidebar toggle at the right end. The legend gives way first
    when the toolbar is narrow.
*/
class DisplayToolbar final : public juce::Component
{
public:
    explicit DisplayToolbar (HaliteController&);

    std::function<void()> onZoomMenu, onToggleSidebar, onFreeze, onFollow;

    /** Freeze is the display's (DisplayModel), not the session's: it starts off in every editor. The button shows it. */
    bool isFrozen() const noexcept { return freeze.isOn(); }
    void setFrozen (bool f) { freeze.setOn (f); }

    /** Whether the sidebar is showing (docked or as an overlay), for the toggle's state. */
    void setSidebarShowing (bool showing) { events.setOn (showing); }

    /** Blocks' zoom read-out ("6 s", "Fit"), which its model knows. */
    void setBlocksZoomText (const juce::String& s) { blocksZoom = s; }

    void update();
    void paint (juce::Graphics&) override;
    void resized() override;

    Segmented& getMode() noexcept { return mode; }
    Segmented& getTabs() noexcept { return tabs; }
    MenuButton& getZoom() noexcept { return zoom; }
    ToolButton& getFreeze() noexcept { return freeze; }
    FollowButton& getFollow() noexcept { return follow; }
    ToolButton& getEvents() noexcept { return events; }

    /** Where the legend is drawn (empty when it gave way). */
    juce::Rectangle<int> legendArea() const noexcept { return legend; }

private:
    float legendWidth() const;

    HaliteController& controller;
    juce::SharedResourcePointer<Fonts> fonts;

    Segmented mode { "Mode", { "Live", "Blocks" } };
    Segmented tabs { "View", { "Timeline", "Cloud" } };
    MenuButton zoom { "Zoom" };
    ToolButton freeze { "Freeze", Icon::freeze }, events { "Events sidebar", Icon::sidebar };
    FollowButton follow;
    juce::Rectangle<int> legend;
    DisplayView shownView = DisplayView::timeline;
    bool shownBlocks = false;
    juce::String blocksZoom { "6 s" };
};

} // namespace halite::ui
