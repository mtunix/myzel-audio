#include "ui/common/CalciteUi.h"

#include "common/ui/workbench/UserSettings.h"

#if defined(CALCITESWITCH_VERSION_STRING)
 #define CALCITE_VERSION_STRING CALCITESWITCH_VERSION_STRING
#else
 #define CALCITE_VERSION_STRING CALCITETAP_VERSION_STRING
#endif

// One brand for both plugins: one name, one settings file, one theme (src/ui/DESIGN.md, Identity).
// Pale amber, the faint yellow of Iceland spar (PLAN.md, Agreed 18).
const myzel::workbench::Brand& myzel::workbench::brand()
{
    using C = juce::Colour;
    static const Brand b { "Calcite", CALCITE_VERSION_STRING,
                           { C (0xffefd59c), C (0xffefd59c), C (0x00000000), C (0xff282620) },
                           { C (0xfff1d8a2), C (0xff6e5522), C (0xff6e5522), C (0xfffbf6ea) } };
    return b;
}

namespace calcite::ui
{

void setThemeChoice (wb::ThemeChoice choice)
{
    wb::userSettings::setTheme (choice);
    juce::SharedResourcePointer<ThemeEvents>()->sendSynchronousChangeMessage();
}

namespace
{
    myzel::plugin::PresetFormat emptyFormat()
    {
        myzel::plugin::PresetFormat f;
        f.pluginName = "Calcite";
        f.presetType = "CalcitePreset";
        return f;
    }
}

KitHost::KitHost (juce::AudioProcessorValueTreeState& s)
    : state (s),
      presets (*this, emptyFormat())
{
}

juce::PopupMenu settingsMenu (std::span<const WindowSize> sizes, juce::Rectangle<int> current, bool withHelp)
{
    using wb::ThemeChoice;
    juce::PopupMenu m;

    m.addSectionHeader ("Theme");
    const auto choice = wb::userSettings::theme();
    m.addItem (themeItem + (int) ThemeChoice::dark, "Dark", true, choice == ThemeChoice::dark);
    m.addItem (themeItem + (int) ThemeChoice::light, "Light", true, choice == ThemeChoice::light);
    m.addItem (themeItem + (int) ThemeChoice::system, "System", true, choice == ThemeChoice::system);

    m.addSectionHeader ("Window size");
    const juce::String times (juce::CharPointer_UTF8 (" \xc3\x97 "));
    for (int i = 0; i < (int) sizes.size(); ++i)
    {
        const auto& s = sizes[(size_t) i];
        m.addItem (sizeItem + i, juce::String (s.name) + "   " + juce::String (s.width) + times + juce::String (s.height), true,
                   current.getWidth() == s.width && current.getHeight() == s.height);
    }

    if (withHelp)
    {
        m.addSeparator();
        m.addItem (helpItem, "Help...");
    }
    return m;
}

//==============================================================================
MiniHeader::MiniHeader (const juce::String& r, bool withBypass)
    : role (r)
{
    setTitle ("Header");
    setFocusContainerType (FocusContainerType::focusContainer);
    addChildComponent (bypass);
    addAndMakeVisible (settings);
    bypass.setVisible (withBypass);
    bypass.setCaution (true);
}

void MiniHeader::paint (juce::Graphics& g)
{
    const auto& t = wb::theme::current();
    const auto bounds = getLocalBounds().toFloat();

    g.fillAll (t.surface);
    g.setColour (t.line);
    g.fillRect (bounds.withTop (bounds.getBottom() - 1.0f));

    // The lane's cube (common/DESIGN.md, Workbench, Header), at the kit's size.
    auto left = bounds.reduced (12.0f, 0.0f);
    {
        const auto box = left.removeFromLeft (18.0f).withSizeKeepingCentre (18.0f, 20.0f);
        const auto at = juce::AffineTransform::translation (box.getX(), box.getY() - 0.5f);
        static const auto outline = juce::Drawable::parseSVGPath ("M9 1.5 16.5 5.5V14.5L9 18.5 1.5 14.5V5.5Z");
        static const auto edges = juce::Drawable::parseSVGPath ("M1.5 5.5 9 9.5 16.5 5.5M9 9.5V18.5");

        g.setColour (t.accentFill);
        g.fillPath (outline, at);
        g.setColour (t.removedEdge);
        g.strokePath (outline, juce::PathStrokeType (1.0f, juce::PathStrokeType::curved), at);
        g.setColour (t.background);
        g.strokePath (edges, juce::PathStrokeType (1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), at);
    }
    left.removeFromLeft (8.0f);

    const auto nameFont = fonts->sansSemiBold (13.0f);
    const auto& name = wb::brand().name;
    const auto nameWidth = wb::textWidth (nameFont, name) + 1.0f;
    g.setFont (nameFont);
    g.setColour (t.text);
    g.drawText (name, left.removeFromLeft (nameWidth), juce::Justification::centredLeft, false);
    left.removeFromLeft (5.0f);

    g.setFont (fonts->sans (13.0f));
    g.setColour (t.secondary);
    g.drawText (role, left, juce::Justification::centredLeft, false);
}

void MiniHeader::resized()
{
    auto area = getLocalBounds().reduced (8, 0).withTrimmedRight (2);
    const auto y = (getHeight() - buttonHeight) / 2;

    settings.setBounds (area.removeFromRight (buttonHeight).withY (y).withHeight (buttonHeight));
    area.removeFromRight (6);
    if (bypass.isVisible())
        bypass.setBounds (area.removeFromRight ((int) bypass.idealWidth()).withY (y).withHeight (buttonHeight));
}

//==============================================================================
void drawLamp (juce::Graphics& g, juce::Point<float> centre, float diameter, bool lit)
{
    const auto& t = wb::theme::current();
    const auto r = juce::Rectangle<float> (diameter, diameter).withCentre (centre);

    if (lit)
    {
        g.setColour (t.accentText);
        g.fillEllipse (r);
        return;
    }

    g.setColour (t.secondary);
    g.drawEllipse (r.reduced (0.75f), 1.5f);
}

void drawCaps (juce::Graphics& g, const wb::Fonts& fonts, const juce::String& text, juce::Rectangle<float> area, juce::Colour colour)
{
    auto font = fonts.sansMedium (wb::type::caps);
    font.setExtraKerningFactor (0.1f);
    g.setFont (font);
    g.setColour (colour);
    g.drawText (text, area, juce::Justification::centredLeft, false);
}

} // namespace calcite::ui
