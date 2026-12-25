#pragma once

#include "plugin/PluginProcessor.h"

#include "common/testing/ProcessorHelpers.h"

#include <catch2/catch_test_macros.hpp>

namespace basalt::testing
{

using myzel::testing::alignedFrom;
using myzel::testing::delayedIdentical;
using myzel::testing::idOf;
using myzel::testing::identical;
using myzel::testing::noise;
using myzel::testing::plainValue;
using myzel::testing::restore;
using myzel::testing::run;
using myzel::testing::save;
using myzel::testing::ScratchPresets;
using myzel::testing::setParam;
using myzel::testing::stateOf;
using myzel::testing::treeOf;

/** Main bus in and out, plus the side-chain key (disabled by default). */
inline juce::AudioProcessor::BusesLayout layout (juce::AudioChannelSet in, juce::AudioChannelSet out,
                                                 juce::AudioChannelSet key = juce::AudioChannelSet::disabled())
{
    juce::AudioProcessor::BusesLayout l;
    l.inputBuses.add (in);
    l.inputBuses.add (key);
    l.outputBuses.add (out);
    return l;
}

} // namespace basalt::testing
