#include "ui/views/sidebar/SidebarView.h"

#include "ui/AgateEditor.h"
#include "ui/Help.h"
#include "ui/Theme.h"
#include "ui/UiState.h"

namespace agate::ui
{

/** The left edge in Groups: drag to set the sidebar's width (240 … 480, `sidebarWidth`, session UI state). */
class SidebarView::Grip final : public juce::Component
{
public:
    explicit Grip (EditorModel& m) : model (m)
    {
        setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
        setTitle ("Sidebar width");
    }

    void mouseEnter (const juce::MouseEvent&) override { reportHelp (*this, helpFor ("sidebarResize"), true, false); }
    void mouseExit (const juce::MouseEvent&) override { reportHelp (*this, helpFor ("sidebarResize"), false, false); }

    void mouseDown (const juce::MouseEvent&) override
    {
        start = juce::jlimit (uistate::minSidebarWidth, uistate::maxSidebarWidth,
                              (int) model.uiValue (uistate::sidebarWidth, uistate::defaultSidebarWidth));
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        model.setUiValue (uistate::sidebarWidth,
                          juce::jlimit (uistate::minSidebarWidth, uistate::maxSidebarWidth, start - e.getDistanceFromDragStartX()));
    }

    void mouseDoubleClick (const juce::MouseEvent&) override { model.setUiValue (uistate::sidebarWidth, uistate::defaultSidebarWidth); }

private:
    EditorModel& model;
    int start = uistate::defaultSidebarWidth;
};

SidebarView::SidebarView (EditorModel& m) : View (m), groups (m), grip (std::make_unique<Grip> (m))
{
    setOpaque (true);
    setTitle ("Sidebar");

    mode.setHelp (helpFor ("sidebarMode"));
    mode.getIndex = [this] { return showsBrowser() ? 1 : 0; };
    mode.setIndex = [this] (int i) { model.setUiValue (uistate::sidebarMode, i == 1 ? "browser" : "groups"); };
    addAndMakeVisible (mode);

    add.onClick = [this]
    {
        if (showsBrowser())
        {
            if (browser != nullptr)
                browser->addPlace();
        }
        else
            groups.addGroup();
    };
    addAndMakeVisible (add);

    const auto menus = [this] (juce::Component& target, juce::PopupMenu menu, std::function<void (int)> chosen)
    {
        openMenu (target, std::move (menu), std::move (chosen));
    };
    const auto dialogs = [this] (myzel::workbench::Dialog::Options o) { openDialog (std::move (o)); };
    groups.showMenu = menus;
    groups.openDialog = dialogs;
    addChildComponent (groups);
    addChildComponent (*grip);

    mode.setExplicitFocusOrder (1);
    add.setExplicitFocusOrder (2);
    groups.setExplicitFocusOrder (3);

    updateMode();
}

SidebarView::~SidebarView() = default;

bool SidebarView::showsBrowser() const
{
    return model.uiValue (uistate::sidebarMode, "groups").toString() == "browser";
}

void SidebarView::updateMode()
{
    const auto b = showsBrowser() ? 1 : 0;
    if (b == shownMode)
        return;
    shownMode = b;

    if (b == 1 && browser == nullptr)
    {
        browser = std::make_unique<BrowserPanel> (model);
        browser->showMenu = groups.showMenu;
        browser->openDialog = groups.openDialog;
        browser->setExplicitFocusOrder (3);
        addChildComponent (*browser);
    }

    groups.setVisible (b == 0);
    if (browser != nullptr)
        browser->setVisible (b == 1);
    grip->setVisible (b == 0);

    add.setText (b == 1 ? "+ Place" : "+");
    add.setButtonText (b == 1 ? "+ Place" : "+");
    add.setTitle (b == 1 ? "Add place" : "Add group");
    add.setHelp (helpFor (b == 1 ? "sidebarAddPlace" : "sidebarAddGroup"));
    mode.update();
    resized();
}

void SidebarView::modelChanged (unsigned changes)
{
    if ((changes & EditorModel::uiStateChanged) != 0)
        updateMode();
    groups.modelChanged (changes);
    if (browser != nullptr)
        browser->modelChanged (changes);
}

void SidebarView::frame (double)
{
    if (groups.isVisible())
        groups.frame();
    if (browser != nullptr)
        browser->frame();
}

juce::String SidebarView::modeSummary() const
{
    return browser != nullptr ? browser->summary() : juce::String();
}

void SidebarView::openMenu (juce::Component& target, juce::PopupMenu menu, std::function<void (int)> chosen)
{
    if (auto* shell = findParentComponentOfClass<myzel::workbench::EditorShell>())
        shell->showMenu (target, std::move (menu), std::move (chosen));
    else
        myzel::workbench::openMenu (std::move (menu), juce::PopupMenu::Options().withTargetComponent (&target), std::move (chosen));
}

void SidebarView::openDialog (myzel::workbench::Dialog::Options o)
{
    if (auto* editor = findParentComponentOfClass<AgateEditor>())
        editor->getDialog().open (std::move (o));
}

void SidebarView::resized()
{
    auto area = getLocalBounds();
    auto top = area.removeFromTop (topHeight).reduced (12, 0);
    const auto modeWidth = (int) std::ceil (mode.wellWidth());
    mode.setBounds (top.removeFromLeft (modeWidth).withSizeKeepingCentre (modeWidth, (int) Segmented::wellHeight));
    const auto addWidth = std::max (24, (int) std::ceil (add.idealWidth()));
    add.setBounds (top.removeFromRight (addWidth).withSizeKeepingCentre (addWidth, 22));

    area.removeFromTop (1);
    groups.setBounds (area);
    if (browser != nullptr)
        browser->setBounds (area);
    grip->setBounds (0, 0, 5, getHeight());
    grip->toFront (false);
}

void SidebarView::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.panel);
    g.setColour (t.lineSoft);
    g.fillRect (0, topHeight, getWidth(), 1);
}

} // namespace agate::ui
