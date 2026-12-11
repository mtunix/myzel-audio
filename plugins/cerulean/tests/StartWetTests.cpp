#include "plugin/PluginProcessor.h"

#include "common/testing/StartWetChecks.h"

using namespace cerulean;
namespace startWet = myzel::testing::startWet;

namespace
{
    const startWet::Plugin<CeruleanProcessor> plugin { "Cerulean", params::wetOnly };
}

TEST_CASE ("Start Wet: a new CLAP instance on a return track starts Wet with the mix lock on", "[startwet]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    startWet::returnTrackStartsWet (plugin);
}

TEST_CASE ("Start Wet: other CLAP tracks, and hosts without track info, start as they are", "[startwet]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    startWet::otherTracksStartDry (plugin);
}

TEST_CASE ("Start Wet: Always starts a new instance in any format Wet, Never none", "[startwet]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    startWet::alwaysAndNever (plugin);
}

TEST_CASE ("Start Wet: a restored session keeps its Wet, restored before or after the first prepare", "[startwet][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    startWet::restoredSessionWins (plugin);
}

TEST_CASE ("Start Wet: a prepare on another thread decides on the message thread", "[startwet]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    startWet::decidedOnTheMessageThread (plugin);
}

TEST_CASE ("Start Wet: later track changes leave Wet alone", "[startwet]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    startWet::laterTrackChangesIgnored (plugin);
}

TEST_CASE ("Start Wet: a processor outside a plugin wrapper never starts Wet", "[startwet]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    startWet::neverOutsideAWrapper (plugin);
}
