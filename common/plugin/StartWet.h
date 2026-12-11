#pragma once

#include "common/plugin/PresetManager.h"

#include <clap/ext/track-info.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <optional>

namespace myzel::plugin
{

/** ⚙ › Start Wet: when a new instance of a send effect starts Wet with the mix lock on. */
enum class StartWetMode
{
    onReturnTracks = 0,     // the default
    always,
    never
};

/** The choice in the plugin's settings file (key `startWet`), shared by every instance. */
namespace startWetPreference
{
    StartWetMode get (const juce::String& pluginName);
    void set (const juce::String& pluginName, StartWetMode mode);
}

/** Always, or On return tracks where the host reports one. */
bool shouldStartWet (StartWetMode mode, bool onReturnTrack) noexcept;

/**
    The host's CLAP track info, queried here because clap-juce-extensions passes on only the
    track's name and colour. The one place that asks the host about its track.
*/
namespace clapTrackInfo
{
    /** The host while the CLAP wrapper builds the processor (create_plugin), else null: a member
        of the processor reads it in construction. Kept for later; CLAP forbids calling it before init(). */
    const clap_host* hostBeingCreated() noexcept;

    /** `clap.track-info/1`, else the draft ID. Nothing when the host offers neither or reports
        no track. Main thread, from the plugin's init() on. */
    std::optional<clap_track_info> query (const clap_host* host);

    bool isReturnTrack (const clap_track_info& info) noexcept;

    /** Tests: stands in for the wrapper's create_plugin, which marks processors built in its scope
        as CLAP and hands them the host (null: as if the host were lost). */
    class ScopedHostForTests
    {
    public:
        explicit ScopedHostForTests (const clap_host* host);
        ~ScopedHostForTests();

    private:
        const clap_host* const previous;
        const bool wasBuildingClap;
        JUCE_DECLARE_NON_COPYABLE (ScopedHostForTests)
    };
}

/** Starts a new instance Wet with the mix lock on, once (common/DESIGN.md, *Start Wet*). */
class StartWet final : private juce::AsyncUpdater
{
public:
    StartWet (juce::AudioProcessor& processor, PresetManager& presets, juce::RangedAudioParameter& wet);
    ~StartWet() override;

    /** First thing in setStateInformation; any thread. */
    void stateRestored() noexcept { restored.store (true); }

    /** From prepareToPlay; any thread. The first call decides on the message thread's next turn. */
    void prepared();

    /** Tests: decides now if a decision is waiting for the message thread. */
    void decidePending() { handleUpdateNowIfNeeded(); }

    /** The CLAP host this instance was built for; null in other formats. */
    const clap_host* getClapHost() const noexcept { return clapHost; }

private:
    void handleAsyncUpdate() override;

    PresetManager& presets;
    juce::RangedAudioParameter& wet;
    const clap_host* const clapHost;
    const bool inWrapper;
    std::atomic<bool> restored { false }, prepareSeen { false };

    JUCE_DECLARE_NON_COPYABLE (StartWet)
};

} // namespace myzel::plugin
