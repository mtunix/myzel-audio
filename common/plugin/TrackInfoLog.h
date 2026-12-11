#pragma once

#if MYZEL_LOG_TRACK_INFO

#include <clap/host.h>
#include <juce_events/juce_events.h>

namespace myzel::plugin
{

/**
    The diagnostic build's log (MYZEL_LOG_TRACK_INFO; docs/research/return-track-detection.md,
    *Surveying a host*): one line per event in ~/myzel-track-info.log with what the CLAP host
    reports about the track at that moment. Writes on the main thread only.
*/
class TrackInfoLog final : private juce::AsyncUpdater
{
public:
    /** Logs `after-init` on the first main-thread turn after construction. */
    TrackInfoLog (const juce::String& pluginName, const clap_host& host);
    ~TrackInfoLog() override;

    /** Any thread: logged at once on the main thread, else on its next turn and marked so. */
    void event (const juce::String& name);

    static juce::File getFile();

    /** Tests (ScratchSession): log here instead; an empty File restores the default. Main thread. */
    static void setFileOverride (const juce::File& file);

private:
    void handleAsyncUpdate() override;
    void write (const juce::String& name) const;

    const juce::String plugin;
    const clap_host& host;
    const int instance;
    juce::CriticalSection pendingLock;
    juce::StringArray pending;

    JUCE_DECLARE_NON_COPYABLE (TrackInfoLog)
};

} // namespace myzel::plugin

#endif
