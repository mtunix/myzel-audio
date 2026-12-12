#pragma once

#include "plugin/PluginProcessor.h"

#include "common/testing/ProcessorHelpers.h"

#include <catch2/catch_test_macros.hpp>

namespace galena::testing
{

using myzel::testing::ScratchPresets;
using myzel::testing::idOf;
using myzel::testing::identical;
using myzel::testing::identicalFrom;
using myzel::testing::noise;
using myzel::testing::plainValue;
using myzel::testing::restore;
using myzel::testing::run;
using myzel::testing::save;
using myzel::testing::setParam;
using myzel::testing::stateOf;
using myzel::testing::treeOf;

inline juce::AudioProcessor::BusesLayout layout (juce::AudioChannelSet in, juce::AudioChannelSet out)
{
    juce::AudioProcessor::BusesLayout l;
    l.inputBuses.add (in);
    l.outputBuses.add (out);
    return l;
}

} // namespace galena::testing
