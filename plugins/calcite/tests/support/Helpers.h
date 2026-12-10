#pragma once

#include "common/testing/PortableRandom.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <catch2/catch_test_macros.hpp>

#include <cstring>
#include <vector>

namespace calcite::testing
{

inline void setParam (juce::AudioProcessorValueTreeState& state, const char* id, float plainValue)
{
    auto* rp = state.getParameter (id);
    REQUIRE (rp != nullptr);
    rp->setValueNotifyingHost (rp->convertTo0to1 (plainValue));
}

inline float plainValue (juce::AudioProcessorValueTreeState& state, const char* id)
{
    return state.getRawParameterValue (id)->load();
}

inline juce::String idOf (juce::AudioProcessorParameter* param)
{
    return dynamic_cast<juce::HostedAudioProcessorParameter*> (param)->getParameterID();
}

inline juce::AudioProcessor::BusesLayout layout (juce::AudioChannelSet in, juce::AudioChannelSet out)
{
    juce::AudioProcessor::BusesLayout l;
    l.inputBuses.add (in);
    l.outputBuses.add (out);
    return l;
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

/** Block sizes 1 … 4096, a fixed random draw. */
inline std::vector<int> randomBlockSizes (unsigned seed, int count = 64)
{
    myzel::testing::PortableRandom rng (seed);
    std::vector<int> sizes;
    for (int i = 0; i < count; ++i)
        sizes.push_back (1 + (int) (rng.uniformFloat (0.0f, 1.0f) * 4095.0f));
    return sizes;
}

/** Runs the buffer through in place, in blocks of the given sizes (cycled), and returns it. */
template <typename Process>
juce::AudioBuffer<float> run (const juce::AudioBuffer<float>& in, const std::vector<int>& sizes, Process&& process)
{
    juce::AudioBuffer<float> out (in);
    juce::MidiBuffer midi;
    int pos = 0;
    size_t k = 0;

    while (pos < in.getNumSamples())
    {
        const auto n = std::min (sizes[k++ % sizes.size()], in.getNumSamples() - pos);
        juce::AudioBuffer<float> block (out.getArrayOfWritePointers(), out.getNumChannels(), pos, n);
        process (block, midi);
        pos += n;
    }
    return out;
}

inline juce::AudioBuffer<float> run (juce::AudioProcessor& p, const juce::AudioBuffer<float>& in, const std::vector<int>& sizes)
{
    return run (in, sizes, [&p] (auto& block, auto& midi) { p.processBlock (block, midi); });
}

/** Bit for bit, every channel. */
inline bool identical (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() != b.getNumSamples())
        return false;
    for (int ch = 0; ch < a.getNumChannels(); ++ch)
        if (std::memcmp (a.getReadPointer (ch), b.getReadPointer (ch), sizeof (float) * (size_t) a.getNumSamples()) != 0)
            return false;
    return true;
}

/** Every sample exactly +0.0f (bit pattern 0), every channel. */
inline bool silent (const juce::AudioBuffer<float>& b)
{
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const auto v = b.getSample (ch, i);
            std::uint32_t bits;
            std::memcpy (&bits, &v, sizeof bits);
            if (bits != 0)
                return false;
        }
    return true;
}

inline juce::MemoryBlock stateOf (juce::AudioProcessor& p)
{
    juce::MemoryBlock m;
    p.getStateInformation (m);
    return m;
}

inline void restore (juce::AudioProcessor& p, const juce::MemoryBlock& m)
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

} // namespace calcite::testing
