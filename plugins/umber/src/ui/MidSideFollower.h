#pragma once

#include "plugin/Parameters.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

namespace umber::ui
{

/**
    Tells a view when to switch between its normal layout and its M/S layout (Drive split into
    Mid and Side). The switch follows Stereo, but waits while Drive or Side Drive is being edited
    (an open gesture, or a value being typed), so a control never moves or vanishes under the
    mouse or the caret.
*/
class MidSideFollower final : private juce::AudioProcessorParameter::Listener
{
public:
    explicit MidSideFollower (juce::AudioProcessorValueTreeState& s)
        : state (s),
          drive (*s.getParameter (params::drive)),
          sideDrive (*s.getParameter (params::sideDrive))
    {
        drive.addListener (this);
        sideDrive.addListener (this);
    }

    ~MidSideFollower() override
    {
        drive.removeListener (this);
        sideDrive.removeListener (this);
    }

    bool isMidSide() const noexcept
    {
        const auto mode = juce::roundToInt (state.getRawParameterValue (params::stereoMode)->load (std::memory_order_relaxed));
        return mode == static_cast<int> (StereoMode::midSide);
    }

    bool isEditing() const noexcept { return driveGestures.load() > 0 || sideDriveGestures.load() > 0; }

    /** True when the layout should change now from the one shown. The view says whether a Drive
        or Side Drive value is being typed. */
    bool shouldSwitch (bool showingMidSide, bool typingValue) const noexcept
    {
        return isMidSide() != showingMidSide && ! isEditing() && ! typingValue;
    }

private:
    void parameterValueChanged (int, float) override {}

    // Counted: a preset load, A/B switch or undo sends its own begin/end inside an open wheel
    // gesture, and its end must not release the layout under the wheel.
    void parameterGestureChanged (int index, bool starting) override
    {
        auto& depth = index == drive.getParameterIndex() ? driveGestures : sideDriveGestures;

        if (starting)
        {
            ++depth;
            return;
        }

        // Floored at 0: an end without a begin (a gesture open before the editor) is ignored.
        auto d = depth.load();
        while (d > 0 && ! depth.compare_exchange_weak (d, d - 1))
        {
        }
    }

    juce::AudioProcessorValueTreeState& state;
    juce::RangedAudioParameter& drive;
    juce::RangedAudioParameter& sideDrive;
    std::atomic<int> driveGestures { 0 }, sideDriveGestures { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidSideFollower)
};

} // namespace umber::ui
