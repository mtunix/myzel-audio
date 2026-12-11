#include "common/plugin/SettingsFile.h"

namespace myzel::plugin::settingsFile
{

namespace
{
    juce::File& fileOverride()
    {
        static juce::File file;
        return file;
    }
}

juce::File get (const juce::String& pluginName)
{
    if (fileOverride() != juce::File())
        return fileOverride();

    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("Myzel Audio")
        .getChildFile (pluginName)
        .getChildFile (pluginName + ".settings");
}

juce::PropertiesFile::Options options()
{
    juce::PropertiesFile::Options o;
    o.storageFormat = juce::PropertiesFile::storeAsXML;
    o.millisecondsBeforeSaving = -1;
    return o;
}

void setOverride (const juce::File& file)
{
    fileOverride() = file;
}

} // namespace myzel::plugin::settingsFile
