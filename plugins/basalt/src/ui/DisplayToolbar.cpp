#include "ui/DisplayToolbar.h"

namespace basalt::ui
{

DisplayToolbar::DisplayToolbar (BasaltController& c)
    : controller (c),
      tabs ("Curve or Key EQ", { "Curve", "Key EQ" })
{
    setTitle ("Display toolbar");
    setFocusContainerType (FocusContainerType::focusContainer);

    auto order = 1;
    for (auto* comp : std::initializer_list<juce::Component*> { &sidebar, &zoom, &freeze, &tabs })
    {
        addAndMakeVisible (comp);
        comp->setExplicitFocusOrder (order++);
    }

    sidebar.setHelp (helpFor ("sidebar"));
    sidebar.setToggleable (true);
    sidebar.onClick = [this] { controller.setLevelsShown (! controller.isLevelsShown()); };

    zoom.setHelp (helpFor ("zoom"));
    zoom.setSmall (true);
    zoom.setMonoText (true);
    zoom.onClick = [this] { if (onZoomMenu != nullptr) onZoomMenu(); };

    freeze.setHelp (helpFor ("freeze"));
    freeze.setLatched (Icon::play);
    freeze.setToggleable (true);
    freeze.onClick = [this] { if (onFreeze != nullptr) onFreeze(); };

    tabs.setHelp (helpFor ("displayTabs"));
    tabs.getIndex = [this] { return controller.isKeyEqShown() ? 1 : 0; };
    tabs.setIndex = [this] (int i) { controller.setKeyEqShown (i == 1); };

    update();
}

void DisplayToolbar::setFrozen (bool frozen)
{
    freeze.setOn (frozen);
    if (freeze.getToggleState() != frozen)
        freeze.setToggleState (frozen, juce::dontSendNotification);
}

void DisplayToolbar::update()
{
    const auto shown = controller.isLevelsShown();
    sidebar.setOn (shown);
    if (sidebar.getToggleState() != shown)
        sidebar.setToggleState (shown, juce::dontSendNotification);
    zoom.setText (zoomText (controller.getZoom()));
    tabs.update();

    if (const auto lifts = controller.lifts(), key = controller.keyDiffers(); lifts != shownLifts || key != shownKey)
    {
        shownLifts = lifts;
        shownKey = key;
        layOutLegend();
        repaint();
    }
}

void DisplayToolbar::layOutLegend()
{
    items.clear();
    const auto font = fonts->sans (type::label);
    auto x = (float) legendArea.getX();
    juce::StringArray names { "Input", "Output", shownLifts ? "Lift" : "Reduction" };
    if (shownKey)
        names.add ("Key");
    for (const auto& name : names)
    {
        const auto w = 14.0f + textWidth (font, name) + 2.0f;
        if (x + w > (float) legendArea.getRight())
            break;
        items.push_back ({ name, { x, 0.0f, w, (float) getHeight() } });
        x += w + 14.0f;
    }
}

void DisplayToolbar::resized()
{
    const auto centred = [this] (int x, int w, int h) { return juce::Rectangle<int> (x, (getHeight() - h) / 2, w, h); };
    sidebar.setBounds (centred (6, 28, 24));

    const auto tabWidth = (int) std::ceil (tabs.wellWidth());
    tabs.setBounds (centred (std::min (curveLeft + 12, getWidth() - tabWidth - 6), tabWidth, (int) Segmented::wellHeight));

    auto right = curveLeft - 8;
    freeze.setBounds (centred (right - 28, 28, 24));
    right -= 28 + 6;
    const auto zoomWidth = (int) std::ceil (textWidth (fonts->mono (type::label), "10 s")) + 32;
    zoom.setBounds (centred (right - zoomWidth, zoomWidth, 24));
    right -= zoomWidth + 12;

    legendArea = juce::Rectangle<int>::leftTopRightBottom (46, 0, std::max (46, right), getHeight());
    layOutLegend();
}

void DisplayToolbar::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.background);
    g.setFont (fonts->sans (type::label));

    for (const auto& item : items)
    {
        // Each entry's mark is drawn as the timeline draws it: a fill for a level, a line for a line.
        const auto mark = juce::Rectangle<float> (item.area.getX(), item.area.getCentreY() - 4.0f, 9.0f, 8.0f);
        if (item.name == "Input")
        {
            g.setColour (t.signal.withMultipliedAlpha (theme::peakAlpha));
            g.fillRect (mark);
            g.setColour (t.signal);
            g.fillRect (mark.withTrimmedTop (4.0f));
        }
        else if (item.name == "Output" || item.name == "Key")
        {
            g.setColour (item.name == "Key" ? t.category (0).text : t.text);
            g.fillRect (mark.withSizeKeepingCentre (9.0f, 2.0f));
        }
        else
        {
            g.setColour (shownLifts ? t.secondText : t.accentText);
            g.fillRect (mark);
        }
        g.setColour (t.secondary);
        g.drawText (item.name, item.area.withTrimmedLeft (14.0f), juce::Justification::centredLeft, false);
    }
}

} // namespace basalt::ui
