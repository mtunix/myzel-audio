#pragma once

#include <juce_data_structures/juce_data_structures.h>

/**
    The user's settings of a plugin, shared by all its instances and never part of a session:
    userApplicationDataDirectory/Myzel Audio/<plugin>/<plugin>.settings. Every reader opens it
    afresh, so open instances agree.
*/
namespace myzel::plugin::settingsFile
{

juce::File get (const juce::String& pluginName);

/** XML, saved explicitly. */
juce::PropertiesFile::Options options();

/** Tests: redirect the file (an empty File restores the default). */
void setOverride (const juce::File& file);

} // namespace myzel::plugin::settingsFile
