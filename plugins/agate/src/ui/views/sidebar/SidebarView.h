#pragma once

#include "ui/View.h"
#include "ui/views/sidebar/BrowserPanel.h"
#include "ui/views/sidebar/GroupsPanel.h"

namespace agate::ui
{

/**
    The right column (src/ui/DESIGN.md, Sidebar): Groups (groups, their rules, their zones) or the Browser, switched at
    its top (`sidebarMode`); the editor gives it 280 px for Groups (the user's width, `sidebarWidth`, dragged at its left
    edge) and 360 px for the Browser. The browser's panel, and with it the back end's threads, is made the first time
    it shows.
*/
class SidebarView final : public View
{
public:
    explicit SidebarView (EditorModel&);
    ~SidebarView() override;

    ViewKind kind() const noexcept override { return ViewKind::sidebar; }
    void frame (double dt) override;
    void modelChanged (unsigned changes) override;

    /** While a preview sounds: what plays, its level, and that it is outside the polyphony. */
    juce::String modeSummary() const override;

    bool showsBrowser() const;

    GroupsPanel& getGroups() noexcept { return groups; }
    BrowserPanel* getBrowser() noexcept { return browser.get(); }
    Segmented& getMode() noexcept { return mode; }
    ToolButton& getAddButton() noexcept { return add; }

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int topHeight = 34;

private:
    class Grip;

    void updateMode();
    void openMenu (juce::Component&, juce::PopupMenu, std::function<void (int)>);
    void openDialog (myzel::workbench::Dialog::Options);

    Segmented mode { "Sidebar", { "Groups", "Browser" } };
    ToolButton add { "Add group", Icon::none, "+" };
    GroupsPanel groups;
    std::unique_ptr<BrowserPanel> browser;
    std::unique_ptr<Grip> grip;
    int shownMode = -1;
};

} // namespace agate::ui
