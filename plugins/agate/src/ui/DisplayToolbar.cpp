#include "ui/DisplayToolbar.h"

#include "ui/Help.h"
#include "ui/Theme.h"
#include "ui/UiState.h"
#include "ui/View.h"

namespace agate::ui
{

namespace
{
    constexpr engine::UiView tabViews[] { engine::UiView::quick, engine::UiView::map, engine::UiView::wave, engine::UiView::mod };
    const auto separator = juce::String::fromUTF8 ("\xe2\x80\xba");
}

DisplayToolbar::DisplayToolbar (EditorModel& m) : model (m)
{
    setOpaque (true);

    tabs.setHelp (helpFor ("viewTabs"));
    tabs.getIndex = [this]
    {
        const auto v = model.view();
        for (int i = 0; i < 4; ++i)
            if (tabViews[i] == v)
                return i;
        return 1;
    };
    tabs.setIndex = [this] (int i) { model.setView (tabViews[juce::jlimit (0, 3, i)]); };
    addAndMakeVisible (tabs);

    const char* crumbIds[] { "crumbInstrument", "crumbGroup", "crumbZone" };
    const char* crumbNames[] { "Instrument", "Group", "Zone" };
    const engine::UiScope crumbScopes[] { engine::UiScope::instrument, engine::UiScope::group, engine::UiScope::zone };
    for (size_t i = 0; i < crumbs.size(); ++i)
    {
        auto& c = crumbs[i];
        c = std::make_unique<ToolButton> (crumbNames[i], Icon::none, crumbNames[i]);
        c->setBorderless (true);
        c->setMonoText (true);
        c->setHelp (helpFor (crumbIds[i]));
        c->onClick = [this, s = crumbScopes[i]] { model.setScope (s); };
        addAndMakeVisible (*c);
    }

    zoom.setHelp (helpFor ("zoom"));
    zoom.setMonoText (true);
    zoom.onClick = [this]
    {
        if (view == nullptr || showMenu == nullptr)
            return;
        showMenu (zoom, view->zoomMenu(), [this] (int item)
        {
            if (view != nullptr && item > 0)
                view->zoomChosen (item);
            update();
        });
    };
    addChildComponent (zoom);

    snap.setHelp (helpFor ("snap"));
    snap.onClick = [this] { model.setUiValue (uistate::snap, ! (bool) model.uiValue (uistate::snap, true)); };
    addAndMakeVisible (snap);

    sidebar.setHelp (helpFor ("sidebar"));
    sidebar.onClick = [this] { model.setUiValue (uistate::sidebarOpen, ! (bool) model.uiValue (uistate::sidebarOpen, true)); };
    addAndMakeVisible (sidebar);

    update();
}

void DisplayToolbar::setView (View* v)
{
    view = v;
    zoom.setHelp (helpFor (view != nullptr ? view->zoomHelpId() : juce::String ("zoom")));
    update();
    resized();
}

juce::StringArray DisplayToolbar::crumbTexts() const
{
    const auto* g = model.focusGroup();
    const auto* z = model.focusZone();
    const auto groupText = g == nullptr ? juce::String ("No group") : g->name.isNotEmpty() ? g->name : juce::String ("Group");
    const auto zoneText = z == nullptr ? juce::String ("No zone") : z->name.isNotEmpty() ? z->name : juce::String ("Zone");
    return { "Instrument", groupText, zoneText };
}

void DisplayToolbar::update()
{
    tabs.update();

    const auto texts = crumbTexts();
    const auto scope = model.scope();
    const engine::UiScope crumbScopes[] { engine::UiScope::instrument, engine::UiScope::group, engine::UiScope::zone };
    auto relayout = false;
    for (size_t i = 0; i < crumbs.size(); ++i)
    {
        auto& c = *crumbs[i];
        if (c.getButtonText() != texts[(int) i])
        {
            c.setButtonText (texts[(int) i]);
            c.setText (texts[(int) i]);
            relayout = true;
        }
        c.setOn (crumbScopes[i] == scope);
        c.setEnabled (i == 0 || (i == 1 ? model.focusGroup() != nullptr : model.focusZone() != nullptr));
    }

    const auto zoomText = view != nullptr ? view->zoomText() : juce::String();
    if (zoomText != shownZoom)
    {
        shownZoom = zoomText;
        zoom.setText (zoomText);
        zoom.setVisible (zoomText.isNotEmpty());
        relayout = true;
    }

    snap.setOn ((bool) model.uiValue (uistate::snap, true));
    snap.setAlpha (view != nullptr && view->usesSnap() ? 1.0f : 0.5f);
    sidebar.setOn ((bool) model.uiValue (uistate::sidebarOpen, true));

    if (relayout)
        resized();
}

void DisplayToolbar::resized()
{
    auto area = getLocalBounds();
    const auto h = getHeight();

    const auto tabsWidth = (int) std::ceil (tabs.wellWidth());
    tabs.setBounds (area.removeFromLeft (tabsWidth).withSizeKeepingCentre (tabsWidth, (int) Segmented::wellHeight));
    area.removeFromLeft (16);

    sidebar.setBounds (area.removeFromRight (28).withSizeKeepingCentre (28, 24));
    area.removeFromRight (6);
    const auto snapWidth = (int) std::ceil (snap.idealWidth());
    snap.setBounds (area.removeFromRight (snapWidth).withSizeKeepingCentre (snapWidth, 24));
    area.removeFromRight (6);
    if (zoom.isVisible())
    {
        const auto zoomWidth = std::max (72, (int) std::ceil (zoom.idealWidth()));
        zoom.setBounds (area.removeFromRight (zoomWidth).withSizeKeepingCentre (zoomWidth, 24));
        area.removeFromRight (10);
    }

    // The breadcrumb: as much of each name as fits, the zone's giving way first.
    separators.clear();
    const auto sepWidth = 14;
    auto remaining = area.getWidth();
    for (size_t i = 0; i < crumbs.size(); ++i)
    {
        auto& c = *crumbs[i];
        const auto ideal = (int) std::ceil (c.idealWidth());
        const auto w = std::max (0, std::min (ideal, remaining - (i + 1 < crumbs.size() ? sepWidth + 40 : 0)));
        c.setBounds (area.removeFromLeft (w).withSizeKeepingCentre (w, 24));
        remaining = area.getWidth();
        if (i + 1 < crumbs.size())
        {
            separators.push_back (area.removeFromLeft (sepWidth).withHeight (h));
            remaining = area.getWidth();
        }
    }
}

void DisplayToolbar::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.background);
    g.setColour (t.faint);
    g.setFont (fonts->mono (type::control));
    for (const auto& r : separators)
        g.drawText (separator, r, juce::Justification::centred, false);
}

} // namespace agate::ui
