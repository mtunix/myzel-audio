#pragma once

#include "common/plugin/PresetManager.h"
#include "common/testing/PortableRandom.h"

#include <catch2/catch_test_macros.hpp>

#include <juce_audio_processors/juce_audio_processors.h>

#include <cstring>
#include <vector>

/**
    Helpers the plugins' processor tests share. A plugin's tests/support/ProcessorHelpers.h brings
    the ones it uses into its own testing namespace with using-declarations, beside its own.
*/
namespace myzel::testing
{

/** A processor whose parameters live in an AudioProcessorValueTreeState returned by getState(). */
template <typename Processor>
concept WithState = requires (Processor& p) { p.getState().getParameter (juce::String()); };

template <WithState Processor>
juce::RangedAudioParameter& parameter (Processor& p, const char* id)
{
    auto* rp = p.getState().getParameter (id);
    REQUIRE (rp != nullptr);
    return *rp;
}

template <WithState Processor>
void setParam (Processor& p, const char* id, float plainValue)
{
    auto& rp = parameter (p, id);
    rp.setValueNotifyingHost (rp.convertTo0to1 (plainValue));
}

template <WithState Processor>
float plainValue (Processor& p, const char* id)
{
    return p.getState().getRawParameterValue (id)->load();
}

inline juce::String idOf (juce::AudioProcessorParameter* param)
{
    return dynamic_cast<juce::HostedAudioProcessorParameter*> (param)->getParameterID();
}

inline juce::AudioBuffer<float> noise (int channels, int samples, unsigned seed)
{
    PortableRandom rng (seed);
    juce::AudioBuffer<float> b (channels, samples);
    for (int ch = 0; ch < channels; ++ch)
        for (int i = 0; i < samples; ++i)
            b.setSample (ch, i, rng.uniformFloat (-1.0f, 1.0f));
    return b;
}

/** Runs the buffer through in place, in blocks of the given sizes (cycled), and returns it. */
inline juce::AudioBuffer<float> run (juce::AudioProcessor& p, const juce::AudioBuffer<float>& in, const std::vector<int>& sizes)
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

/** The first `channels` channels of a and b, bit for bit. */
inline bool identical (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int channels)
{
    if (a.getNumChannels() < channels || b.getNumChannels() < channels || a.getNumSamples() != b.getNumSamples())
        return false;
    for (int ch = 0; ch < channels; ++ch)
        if (std::memcmp (a.getReadPointer (ch), b.getReadPointer (ch), sizeof (float) * (size_t) a.getNumSamples()) != 0)
            return false;
    return true;
}

/** Bit for bit, every channel. */
inline bool identical (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    return a.getNumChannels() == b.getNumChannels() && identical (a, b, a.getNumChannels());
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

/** The first `channels` channels of `out` are those of `in` delayed by `delay` samples (silence before), bit for bit. */
inline bool delayedIdentical (const juce::AudioBuffer<float>& out, const juce::AudioBuffer<float>& in, int channels, int delay)
{
    if (out.getNumChannels() < channels || in.getNumChannels() < channels || out.getNumSamples() != in.getNumSamples())
        return false;
    for (int ch = 0; ch < channels; ++ch)
        for (int i = 0; i < out.getNumSamples(); ++i)
        {
            const auto expected = i >= delay ? in.getSample (ch, i - delay) : 0.0f;
            const auto got = out.getSample (ch, i);
            if (std::memcmp (&expected, &got, sizeof (float)) != 0)
                return false;
        }
    return true;
}

/** From sample `delay` on, the first `channels` channels of `out` are those of `in` `delay` samples earlier, bit for bit
    (what came before belongs to an earlier block of the same stream). */
inline bool alignedFrom (const juce::AudioBuffer<float>& out, const juce::AudioBuffer<float>& in, int channels, int delay)
{
    if (out.getNumChannels() < channels || in.getNumChannels() < channels || out.getNumSamples() != in.getNumSamples())
        return false;
    for (int ch = 0; ch < channels; ++ch)
        for (int i = delay; i < out.getNumSamples(); ++i)
            if (std::memcmp (in.getReadPointer (ch, i - delay), out.getReadPointer (ch, i), sizeof (float)) != 0)
                return false;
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

/** A scratch user preset folder for the test's lifetime. Create it before any processor: the
    PresetManager scans the folder when it is built. ctest runs test cases as parallel processes, so
    the name is random: getNonexistentChildFile could hand two of them the same folder. */
struct ScratchPresets
{
    ScratchPresets()
    {
        dir.createDirectory();
        plugin::PresetManager::setUserPresetDirectoryOverride (dir);
    }

    ~ScratchPresets()
    {
        plugin::PresetManager::setUserPresetDirectoryOverride ({});
        dir.deleteRecursively();
    }

    juce::File dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                         .getChildFile ("myzel-preset-tests-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()));

    JUCE_DECLARE_NON_COPYABLE (ScratchPresets)
};

} // namespace myzel::testing
