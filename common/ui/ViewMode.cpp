#include "common/ui/ViewMode.h"

#include "common/plugin/SettingsFile.h"

namespace myzel::ui
{

namespace
{
    const juce::String defaultViewKey { "defaultView" };
}

juce::String toString (ViewMode mode)
{
    return mode == ViewMode::studio ? "studio" : "panel";
}

ViewMode viewModeFromString (const juce::String& text, ViewMode fallback)
{
    if (text == "studio")
        return ViewMode::studio;

    if (text == "panel")
        return ViewMode::panel;

    return fallback;
}

namespace viewPreference
{
    juce::File getSettingsFile (const juce::String& pluginName)
    {
        return plugin::settingsFile::get (pluginName);
    }

    void setSettingsFileOverride (const juce::File& file)
    {
        plugin::settingsFile::setOverride (file);
    }

    ViewMode getDefault (const juce::String& pluginName)
    {
        const auto file = getSettingsFile (pluginName);

        if (! file.existsAsFile())
            return ViewMode::panel;

        juce::PropertiesFile props (file, plugin::settingsFile::options());
        return viewModeFromString (props.getValue (defaultViewKey), ViewMode::panel);
    }

    void setDefault (const juce::String& pluginName, ViewMode mode)
    {
        const auto file = getSettingsFile (pluginName);
        file.getParentDirectory().createDirectory();

        juce::PropertiesFile props (file, plugin::settingsFile::options());

        if (props.getValue (defaultViewKey) == toString (mode))
            return;

        props.setValue (defaultViewKey, toString (mode));
        props.saveIfNeeded();
    }
}

} // namespace myzel::ui
