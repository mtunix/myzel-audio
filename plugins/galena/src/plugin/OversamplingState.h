#pragma once

#include "common/plugin/PresetManager.h"
#include "dsp/Modes.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <functional>
#include <optional>
#include <vector>

namespace galena
{

namespace stateKeys
{
    // Properties of the state tree's root, saved in sessions and preset files: never rename.
    inline const juce::Identifier osLive   { "osLive" };     // int, factor index 0-5 (Off, 2x … 32x); default 2 (4x)
    inline const juce::Identifier osRender { "osRender" };   // int, factor index 0-5; default 4 (16x)
    inline const juce::Identifier osFilter { "osFilter" };   // int, 0 = Linear phase, 1 = Minimum phase; default 0
}

/**
    Live, Render and Filter (PLAN.md, Parameter IDs, Settled 28): not host parameters, so not
    automatable. They live in the APVTS state tree, so sessions, user presets and A/B carry them
    (PresetStateProperty), a preset load sets them in its undo step, and a change made here is one
    undo step of its own. A missing or unreadable value (an older or damaged session or preset)
    reads as the default.

    The audio thread reads them through current() only. Everything else: message thread.
*/
class OversamplingState final : private juce::ValueTree::Listener
{
public:
    explicit OversamplingState (myzel::plugin::PresetHost& host);
    ~OversamplingState() override;

    /** The settings in effect. Any thread. */
    OversamplingSettings current() const noexcept;

    /** Writes the settings in effect into a saved state (getStateInformation, any thread): the atomics are
        the session's truth, never the live tree a host thread must not read (PLAN.md, Settled 81). */
    void writeTo (juce::ValueTree& savedState) const;

    void setLive (int factorIndex);
    void setRender (int factorIndex);
    void setFilter (OversamplingFilter);

    /** The preset properties that carry the three, with their defaults for a preset without them. */
    static std::vector<myzel::plugin::PresetStateProperty> presetProperties();

    /** Gives a saved state's missing or unreadable values their defaults. Any thread: touches only that tree. */
    static void repair (juce::ValueTree& savedState);

    /** After a preset or A/B: unreadable values become their defaults, in the load's undo step. */
    void repairAfterPreset();

    /** A stored index: digits only, below `count`; anything else is nothing. */
    static std::optional<int> parse (const juce::var& property, int count);

    /** Called after the Filter changed, on the thread that changed the tree (a session restore may run off the message thread). */
    std::function<void()> onFilterChanged;

private:
    void set (const juce::Identifier& key, int value, const juce::String& undoName);
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeRedirected (juce::ValueTree&) override;
    void sync();

    myzel::plugin::PresetHost& host;
    std::atomic<int> live { OversamplingSettings {}.live };
    std::atomic<int> render { OversamplingSettings {}.render };
    std::atomic<int> filter { static_cast<int> (OversamplingSettings {}.filter) };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OversamplingState)
};

} // namespace galena
