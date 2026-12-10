#include "common/ui/workbench/UserSettings.h"

#include "common/ui/ViewMode.h"

namespace myzel::workbench::userSettings
{

namespace
{
    // Keys in the settings file: never rename them (a user's choice would be forgotten).
    const juce::String themeKey { "theme" };
    const juce::String widthKey { "windowWidth" };
    const juce::String heightKey { "windowHeight" };

    // "windowWidth", or "<editor>WindowWidth" for a named editor.
    juce::String sizeKey (const juce::String& editor, const juce::String& key)
    {
        return editor.isEmpty() ? key : editor + key.substring (0, 1).toUpperCase() + key.substring (1);
    }

    juce::PropertiesFile::Options options()
    {
        juce::PropertiesFile::Options o;
        o.storageFormat = juce::PropertiesFile::storeAsXML;
        o.millisecondsBeforeSaving = -1;     // saved explicitly
        return o;
    }

    juce::File file() { return myzel::ui::viewPreference::getSettingsFile (brand().name); }

    template <typename Fn>
    void write (Fn&& change)
    {
        const auto f = file();
        f.getParentDirectory().createDirectory();
        juce::PropertiesFile props (f, options());
        change (props);
        props.saveIfNeeded();
    }
}

ThemeChoice theme()
{
    const auto f = file();
    if (! f.existsAsFile())
        return ThemeChoice::dark;

    juce::PropertiesFile props (f, options());
    return theme::choiceFromString (props.getValue (themeKey), ThemeChoice::dark);
}

void setTheme (ThemeChoice choice)
{
    write ([choice] (juce::PropertiesFile& p) { p.setValue (themeKey, theme::toString (choice)); });
}

juce::Rectangle<int> windowSize (const juce::String& editor)
{
    const auto f = file();
    if (! f.existsAsFile())
        return {};

    juce::PropertiesFile props (f, options());
    return { props.getIntValue (sizeKey (editor, widthKey), 0), props.getIntValue (sizeKey (editor, heightKey), 0) };
}

void setWindowSize (juce::Rectangle<int> size, const juce::String& editor)
{
    const auto stored = windowSize (editor);
    if (stored.getWidth() == size.getWidth() && stored.getHeight() == size.getHeight())
        return;

    write ([size, &editor] (juce::PropertiesFile& p)
    {
        p.setValue (sizeKey (editor, widthKey), size.getWidth());
        p.setValue (sizeKey (editor, heightKey), size.getHeight());
    });
}

} // namespace myzel::workbench::userSettings
