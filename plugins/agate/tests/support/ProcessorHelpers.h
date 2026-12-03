#pragma once

#include "support/ProcessorRig.h"

#include "common/testing/PortableRandom.h"

#include <catch2/catch_test_macros.hpp>

namespace agate::testing
{

inline juce::RangedAudioParameter& parameter (AgateProcessor& p, const char* id)
{
    auto* rp = p.getState().getParameter (id);
    REQUIRE (rp != nullptr);
    return *rp;
}

inline void setParam (AgateProcessor& p, const char* id, float plainValue)
{
    auto& rp = parameter (p, id);
    rp.setValueNotifyingHost (rp.convertTo0to1 (plainValue));
}

inline float plainValue (AgateProcessor& p, const char* id)
{
    return p.getState().getRawParameterValue (id)->load();
}

inline juce::String idOf (juce::AudioProcessorParameter* param)
{
    return dynamic_cast<juce::HostedAudioProcessorParameter*> (param)->getParameterID();
}

inline juce::AudioBuffer<float> noise (int channels, int samples, unsigned seed)
{
    myzel::testing::PortableRandom rng (seed);
    juce::AudioBuffer<float> b (channels, samples);
    for (int ch = 0; ch < channels; ++ch)
        for (int i = 0; i < samples; ++i)
            b.setSample (ch, i, rng.uniformFloat (-1.0f, 1.0f));
    return b;
}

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

inline juce::MemoryBlock stateOf (AgateProcessor& p)
{
    juce::MemoryBlock m;
    p.getStateInformation (m);
    return m;
}

inline void restore (AgateProcessor& p, const juce::MemoryBlock& m)
{
    p.setStateInformation (m.getData(), (int) m.getSize());
}

inline juce::ValueTree treeOf (const juce::MemoryBlock& m)
{
    const auto xml = juce::AudioProcessor::getXmlFromBinary (m.getData(), (int) m.getSize());
    REQUIRE (xml != nullptr);
    return juce::ValueTree::fromXml (*xml);
}

inline juce::MemoryBlock save (const juce::ValueTree& t)
{
    juce::MemoryBlock m;
    juce::AudioProcessor::copyXmlToBinary (*t.createXml(), m);
    return m;
}

} // namespace agate::testing
