#pragma once

#include "plugin/PluginProcessor.h"

#include "common/testing/PortableRandom.h"

#include <catch2/catch_test_macros.hpp>

#include <cstring>
#include <vector>

namespace galena::testing
{

inline void setParam (GalenaProcessor& p, const char* id, float plainValue)
{
    auto* rp = p.getState().getParameter (id);
    REQUIRE (rp != nullptr);
    rp->setValueNotifyingHost (rp->convertTo0to1 (plainValue));
}

inline float plainValue (GalenaProcessor& p, const char* id)
{
    return p.getState().getRawParameterValue (id)->load();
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

/** Runs the buffer through in place, in blocks of the given sizes (cycled), and returns it. */
inline juce::AudioBuffer<float> run (GalenaProcessor& p, const juce::AudioBuffer<float>& in, const std::vector<int>& sizes)
{
    juce::AudioBuffer<float> out (in);
    juce::MidiBuffer midi;
    int pos = 0;
    size_t k = 0;

    while (pos < in.getNumSamples())
    {
        const auto n = std::min (sizes[k++ % sizes.size()], in.getNumSamples() - pos);
        juce::AudioBuffer<float> block (out.getArrayOfWritePointers(), out.getNumChannels(), pos, n);
        p.processBlock (block, midi);
        pos += n;
    }
    return out;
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

/** From sample `from` on, bit for bit, every channel. */
inline bool identicalFrom (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int from)
{
    if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() != b.getNumSamples())
        return false;
    for (int ch = 0; ch < a.getNumChannels(); ++ch)
        if (std::memcmp (a.getReadPointer (ch, from), b.getReadPointer (ch, from), sizeof (float) * (size_t) (a.getNumSamples() - from)) != 0)
            return false;
    return true;
}

inline juce::MemoryBlock stateOf (GalenaProcessor& p)
{
    juce::MemoryBlock m;
    p.getStateInformation (m);
    return m;
}

inline void restore (GalenaProcessor& p, const juce::MemoryBlock& m)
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

/** A scratch user preset folder for the test's lifetime. Create it before any processor: the
    PresetManager scans the folder when it is built. ctest runs test cases as parallel processes, so
    the name is random: getNonexistentChildFile could hand two of them the same folder. */
struct ScratchPresets
{
    ScratchPresets()
    {
        dir.createDirectory();
        myzel::plugin::PresetManager::setUserPresetDirectoryOverride (dir);
    }

    ~ScratchPresets()
    {
        myzel::plugin::PresetManager::setUserPresetDirectoryOverride ({});
        dir.deleteRecursively();
    }

    juce::File dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("galena-preset-tests-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()));
};

} // namespace galena::testing
