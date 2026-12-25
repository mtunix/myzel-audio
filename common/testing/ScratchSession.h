#pragma once

#include "common/plugin/PresetManager.h"
#include "common/plugin/TrackInfoLog.h"
#include "common/ui/ViewMode.h"

/**
    Redirects every file a plugin writes for the user (user presets, the settings file, the
    diagnostic build's track-info log) to a fresh temporary folder, and deletes it again. Create it
    before any processor exists: the PresetManager scans the preset folder in its constructor. The name
    is random, as ScratchPresets' is: tools started together could be handed the same free one.
*/
namespace myzel::testing
{

class ScratchSession
{
public:
    explicit ScratchSession (const juce::String& pluginName)
        : directory (juce::File::getSpecialLocation (juce::File::tempDirectory)
                         .getChildFile (pluginName.toLowerCase() + "-ui-scratch-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64())))
    {
        directory.createDirectory();
        plugin::PresetManager::setUserPresetDirectoryOverride (getPresetDirectory());
        ui::viewPreference::setSettingsFileOverride (directory.getChildFile (pluginName + ".settings"));

       #if MYZEL_LOG_TRACK_INFO
        plugin::TrackInfoLog::setFileOverride (directory.getChildFile ("myzel-track-info.log"));
       #endif
    }

    ~ScratchSession()
    {
        plugin::PresetManager::setUserPresetDirectoryOverride ({});
        ui::viewPreference::setSettingsFileOverride ({});

       #if MYZEL_LOG_TRACK_INFO
        plugin::TrackInfoLog::setFileOverride ({});
       #endif

        directory.deleteRecursively();
    }

    const juce::File& getDirectory() const noexcept { return directory; }
    juce::File getPresetDirectory() const { return directory.getChildFile ("Presets"); }

private:
    const juce::File directory;

    JUCE_DECLARE_NON_COPYABLE (ScratchSession)
};

} // namespace myzel::testing
