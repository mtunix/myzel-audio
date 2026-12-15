#pragma once

#include "dsp/link/Segment.h"
#include "switch/SwitchProcessor.h"
#include "tap/TapProcessor.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace calcite::tools
{

/** The tool maps a segment of its own, so it never pairs with a host the user has open. */
struct PrivateSegment
{
    PrivateSegment() { link::setSegmentNameOverride (name); }
    ~PrivateSegment() { link::unlinkSegment (name); }

#if defined(_WIN32)
    std::string name = "Local\\MyzelCalciteUi-" + std::to_string (link::currentProcessId());
#else
    std::string name = "/calcite-ui-" + std::to_string (link::currentProcessId());
#endif
};

inline void setParam (juce::AudioProcessorValueTreeState& state, const char* id, float value)
{
    auto* p = state.getParameter (id);
    p->setValueNotifyingHost (p->convertTo0to1 (value));
}

inline float valueOf (juce::AudioProcessorValueTreeState& state, const char* id)
{
    return state.getRawParameterValue (id)->load();
}

/**
    A Tap and a Switch as one host runs them, stopped (stream order): the Tap's track plays noise at
    `refGain`, the master noise at `mixGain`. Either may be left out.
*/
struct Bench
{
    static constexpr double rate = 48000.0;
    static constexpr int block = 512;

    explicit Bench (bool withTap = true, bool withSwitch = true)
    {
        // The Tap first: a Switch opened with exactly one Tap running chooses it.
        if (withTap)
        {
            tap = std::make_unique<TapProcessor>();
            tap->prepareToPlay (rate, block);
        }
        if (withSwitch)
        {
            sw = std::make_unique<SwitchProcessor>();
            // Match is off by default; the scenes show it applied, as it is used (one scene turns it off).
            sw->getState().getParameter (params::match)->setValueNotifyingHost (1.0f);
            sw->prepareToPlay (rate, block);
            sw->refreshLink();
        }
    }

    /** More Taps, so `count` of Switch's slots play, each at a level of its own. */
    void fillSlots (int count = 3)
    {
        static constexpr float gains[] { 0.18f, 0.4f, 0.3f, 0.22f, 0.35f };
        tap->setTapName ("Master A");
        for (int k = 1; k < count; ++k)
        {
            auto t = std::make_unique<TapProcessor>();
            t->setTapName ("Master " + juce::String::charToString ((juce::juce_wchar) ('A' + k)));
            t->prepareToPlay (rate, block);
            moreTaps.push_back ({ std::move (t), gains[(k - 1) % 5] });
        }
        if (sw != nullptr)
            sw->refreshLink();
    }

    void play (double seconds, bool tapRuns = true)
    {
        juce::AudioBuffer<float> buffer (2, block);
        juce::MidiBuffer midi;

        for (int b = 0; b < juce::roundToInt (seconds * rate / block); ++b)
        {
            if (tap != nullptr && tapRuns)
            {
                fill (buffer, refGain);
                tap->processBlock (buffer, midi);
                for (auto& [more, gain] : moreTaps)
                {
                    fill (buffer, gain);
                    more->processBlock (buffer, midi);
                }
            }
            if (sw != nullptr)
            {
                fill (buffer, mixGain);
                sw->processBlock (buffer, midi);
            }
        }
    }

    /** Plays on a timeline with Switch running before its Tap, as a host runs two plain tracks side by
        side (PLAN.md, Placement). */
    void playSwitchFirst (double seconds)
    {
        juce::AudioBuffer<float> buffer (2, block);
        juce::MidiBuffer midi;
        if (sw != nullptr)
            sw->setPlayHead (&switchHead);
        if (tap != nullptr)
            tap->setPlayHead (&tapHead);

        for (int b = 0; b < juce::roundToInt (seconds * rate / block); ++b, timeline += block)
        {
            switchHead.position = tapHead.position = timeline;
            if (sw != nullptr)
            {
                fill (buffer, mixGain);
                sw->processBlock (buffer, midi);
            }
            if (tap != nullptr)
            {
                fill (buffer, refGain);
                tap->processBlock (buffer, midi);
            }
        }

        if (sw != nullptr)
            sw->setPlayHead (nullptr);
        if (tap != nullptr)
            tap->setPlayHead (nullptr);
    }

    float mixGain = 0.12f, refGain = 0.25f;
    std::unique_ptr<TapProcessor> tap;
    std::unique_ptr<SwitchProcessor> sw;
    std::vector<std::pair<std::unique_ptr<TapProcessor>, float>> moreTaps;

private:
    struct Playing final : juce::AudioPlayHead
    {
        std::int64_t position = 0;

        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setIsPlaying (true);
            info.setTimeInSamples (position);
            return info;
        }
    };

    Playing switchHead, tapHead;
    std::int64_t timeline = 0;

    void fill (juce::AudioBuffer<float>& buffer, float gain)
    {
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            for (int i = 0; i < buffer.getNumSamples(); ++i)
                buffer.setSample (ch, i, gain * (2.0f * random.nextFloat() - 1.0f));
    }

    juce::Random random { 0x5ca1c17e };
};

} // namespace calcite::tools
