#pragma once

#include "support/ProcessorRig.h"

#include "common/testing/ProcessorHelpers.h"

#include <catch2/catch_test_macros.hpp>

namespace agate::testing
{

using myzel::testing::idOf;
using myzel::testing::noise;
using myzel::testing::parameter;
using myzel::testing::plainValue;
using myzel::testing::restore;
using myzel::testing::save;
using myzel::testing::setParam;
using myzel::testing::stateOf;
using myzel::testing::treeOf;

/** Every sample of every channel is +0.0f, bit for bit. */
inline bool allZero (const juce::AudioBuffer<float>& b)
{
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (const auto x = b.getSample (ch, i); ! juce::exactlyEqual (x, 0.0f) || std::signbit (x))
                return false;
    return true;
}

/** A note on every key and channel, sustain, bend, pressure and a CC, spread over `samples`. */
inline juce::MidiBuffer busyMidi (int samples, unsigned seed)
{
    myzel::testing::PortableRandom rng (seed);
    juce::MidiBuffer midi;
    const auto at = [&] { return juce::jlimit (0, samples - 1, (int) rng.uniformFloat (0.0f, (float) samples)); };

    for (int note = 0; note < 128; note += 5)
    {
        const auto channel = 1 + note % 16;
        midi.addEvent (juce::MidiMessage::noteOn (channel, note, (juce::uint8) (1 + note % 127)), at());
        midi.addEvent (juce::MidiMessage::noteOff (channel, note), at());
    }
    midi.addEvent (juce::MidiMessage::controllerEvent (1, 64, 127), at());
    midi.addEvent (juce::MidiMessage::pitchWheel (2, 12000), at());
    midi.addEvent (juce::MidiMessage::channelPressureChange (3, 90), at());
    midi.addEvent (juce::MidiMessage::aftertouchChange (4, 60, 70), at());
    midi.addEvent (juce::MidiMessage::controllerEvent (5, 1, 64), at());
    return midi;
}

} // namespace agate::testing
