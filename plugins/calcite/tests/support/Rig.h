#pragma once

#include "support/Helpers.h"
#include "switch/SwitchProcessor.h"
#include "tap/TapProcessor.h"

#include <cstdint>
#include <optional>

namespace calcite::testing
{

/** A host's playhead: playing at a position, or stopped, or none at all. */
struct TestPlayHead final : juce::AudioPlayHead
{
    bool playing = false;
    std::optional<std::int64_t> position;

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setIsPlaying (playing);
        if (position)
            info.setTimeInSamples (*position);
        return info;
    }
};

/** A reference signal that depends only on the position: what the Tap's track plays there. */
inline float sourceAt (std::int64_t position, int channel)
{
    auto x = static_cast<std::uint64_t> (position) * 2 + static_cast<std::uint64_t> (channel) + 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    x ^= x >> 31;
    return static_cast<float> (x >> 40) / static_cast<float> (1 << 24) - 0.5f;
}

inline juce::AudioBuffer<float> sourceBlock (int channels, std::int64_t position, int samples)
{
    juce::AudioBuffer<float> b (channels, samples);
    for (int ch = 0; ch < channels; ++ch)
        for (int i = 0; i < samples; ++i)
            b.setSample (ch, i, sourceAt (position + i, ch));
    return b;
}

/** Runs one block through a processor with the playhead playing at `position`, or stopped. */
inline void processAt (juce::AudioProcessor& p, TestPlayHead& head, juce::AudioBuffer<float>& block, std::optional<std::int64_t> position)
{
    head.playing = position.has_value();
    head.position = position;
    juce::MidiBuffer midi;
    p.processBlock (block, midi);
}

/** A Tap and a Switch as a host has them, each with its own playhead. */
struct Pair
{
    Pair (juce::AudioChannelSet tapLayout, juce::AudioChannelSet switchLayout, double rate, int maxBlock)
    {
        REQUIRE (tap.setBusesLayout (layout (tapLayout, tapLayout)));
        REQUIRE (sw.setBusesLayout (layout (switchLayout, switchLayout)));
        tap.setPlayHead (&tapHead);
        sw.setPlayHead (&switchHead);
        tap.prepareToPlay (rate, maxBlock);
        sw.prepareToPlay (rate, maxBlock);
        sw.refreshLink();
        REQUIRE (sw.getReferenceId (0) == tap.getLinkId());
    }

    /** Listen on Reference, Match off, Trim 0: Switch then plays the reference as it is. */
    void listenUnmatched()
    {
        setParam (sw.getState(), params::listen, 1.0f);
        setParam (sw.getState(), params::match, 0.0f);
        setParam (sw.getState(), params::trims[0], 0.0f);
    }

    TapProcessor tap;
    SwitchProcessor sw;
    TestPlayHead tapHead, switchHead;
};

} // namespace calcite::testing
