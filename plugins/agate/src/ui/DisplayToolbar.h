#pragma once

#include "common/ui/workbench/Widgets.h"
#include "ui/EditorModel.h"

namespace agate::ui
{

using namespace myzel::workbench;

class View;

/**
    The row over the display (src/ui/DESIGN.md, Display toolbar): the view tabs (Quick · Map · Wave · Mod), the
    breadcrumb Instrument › group › zone (a click sets Edit at), and on the right the active view's zoom, Snap and the
    sidebar toggle. Tabs, zoom, Snap and the sidebar are session UI state, never undo steps.
*/
class DisplayToolbar final : public juce::Component
{
public:
    explicit DisplayToolbar (EditorModel&);

    /** The editor: the view the tabs show now (its zoom and Snap), and how to open a menu in its look. */
    void setView (View* v);
    std::function<void (juce::Component&, juce::PopupMenu, std::function<void (int)>)> showMenu;

    void update();
    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int height = 32;

    Segmented& getTabs() noexcept { return tabs; }
    ToolButton& getCrumb (int i) noexcept { return *crumbs[(size_t) i]; }
    MenuButton& getZoom() noexcept { return zoom; }
    ToolButton& getSnap() noexcept { return snap; }
    ToolButton& getSidebar() noexcept { return sidebar; }

    /** The breadcrumb's texts as shown ("Instrument", the focus group's name, the focus zone's). */
    juce::StringArray crumbTexts() const;

private:
    EditorModel& model;
    View* view = nullptr;
    juce::SharedResourcePointer<Fonts> fonts;

    Segmented tabs { "View", { "Quick", "Map", "Wave", "Mod" } };
    std::array<std::unique_ptr<ToolButton>, 3> crumbs;
    MenuButton zoom { "Zoom" };
    ToolButton snap { "Snap", Icon::none, "Snap" };
    ToolButton sidebar { "Sidebar", Icon::sidebar };
    std::vector<juce::Rectangle<int>> separators;
    juce::String shownZoom;
};

} // namespace agate::ui
