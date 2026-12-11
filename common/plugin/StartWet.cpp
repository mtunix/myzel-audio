#include "common/plugin/StartWet.h"

#include "common/plugin/SettingsFile.h"

#include <clap-juce-extensions/clap-juce-extensions.h>

namespace myzel::plugin
{

namespace
{
    const juce::String startWetKey { "startWet" };

    // Stored names: never rename.
    constexpr const char* modeNames[] { "returnTracks", "always", "never" };

    // clap-juce-extensions keeps the host it hands to processors in construction private, and its
    // getExtension() gives no host pointer to call an extension with. An explicit instantiation may
    // name a private member, so this reads it.
    const clap_host** hostStaticAddress();

    template <const clap_host** member>
    struct HostStatic
    {
        friend const clap_host** hostStaticAddress() { return member; }
    };

    template struct HostStatic<&clap_juce_extensions::clap_juce_audio_processor_capabilities::clapHostStatic>;
}

namespace startWetPreference
{
    StartWetMode get (const juce::String& pluginName)
    {
        const auto file = settingsFile::get (pluginName);

        if (! file.existsAsFile())
            return StartWetMode::onReturnTracks;

        juce::PropertiesFile props (file, settingsFile::options());
        const auto stored = props.getValue (startWetKey);

        for (int i = 0; i < (int) std::size (modeNames); ++i)
            if (stored == modeNames[i])
                return static_cast<StartWetMode> (i);

        return StartWetMode::onReturnTracks;
    }

    void set (const juce::String& pluginName, StartWetMode mode)
    {
        const auto file = settingsFile::get (pluginName);
        file.getParentDirectory().createDirectory();

        juce::PropertiesFile props (file, settingsFile::options());
        const juce::String name (modeNames[(size_t) mode]);

        if (props.getValue (startWetKey) == name)
            return;

        props.setValue (startWetKey, name);
        props.saveIfNeeded();
    }
}

bool shouldStartWet (StartWetMode mode, bool onReturnTrack) noexcept
{
    return mode == StartWetMode::always || (mode == StartWetMode::onReturnTracks && onReturnTrack);
}

namespace clapTrackInfo
{
    const clap_host* hostBeingCreated() noexcept
    {
        return *hostStaticAddress();
    }

    Answer ask (const clap_host* host)
    {
        if (host == nullptr || host->get_extension == nullptr)
            return {};

        for (const char* id : { CLAP_EXT_TRACK_INFO, CLAP_EXT_TRACK_INFO_COMPAT })
        {
            const auto* extension = static_cast<const clap_host_track_info*> (host->get_extension (host, id));

            if (extension == nullptr || extension->get == nullptr)
                continue;

            clap_track_info info {};

            if (! extension->get (host, &info))
                return { id, {} };

            return { id, info };
        }

        return {};
    }

    std::optional<clap_track_info> query (const clap_host* host)
    {
        return ask (host).info;
    }

    bool isReturnTrack (const clap_track_info& info) noexcept
    {
        return (info.flags & CLAP_TRACK_INFO_IS_FOR_RETURN_TRACK) != 0;
    }

    ScopedHostForTests::ScopedHostForTests (const clap_host* host)
        : previous (*hostStaticAddress()),
          wasBuildingClap (clap_juce_extensions::clap_properties::building_clap)
    {
        *hostStaticAddress() = host;
        clap_juce_extensions::clap_properties::building_clap = true;
    }

    ScopedHostForTests::~ScopedHostForTests()
    {
        *hostStaticAddress() = previous;
        clap_juce_extensions::clap_properties::building_clap = wasBuildingClap;
    }
}

StartWet::StartWet (juce::AudioProcessor& processor, PresetManager& presetManager, juce::RangedAudioParameter& wetParameter)
    : presets (presetManager),
      wet (wetParameter),
      clapHost (clapTrackInfo::hostBeingCreated()),
      inWrapper (processor.wrapperType != juce::AudioProcessor::wrapperType_Undefined || clapHost != nullptr
                 || clap_juce_extensions::clap_properties::building_clap)
{
   #if MYZEL_LOG_TRACK_INFO
    if (clapHost != nullptr)
        log = std::make_unique<TrackInfoLog> (presets.getPluginName(), *clapHost);
   #endif
}

StartWet::~StartWet()
{
    cancelPendingUpdate();
}

void StartWet::stateRestored()
{
    restored.store (true);

   #if MYZEL_LOG_TRACK_INFO
    if (log != nullptr)
        log->event ("state.load");
   #endif
}

void StartWet::trackChanged()
{
   #if MYZEL_LOG_TRACK_INFO
    if (log != nullptr)
        log->event ("changed");
   #endif
}

void StartWet::prepared()
{
   #if MYZEL_LOG_TRACK_INFO
    if (log != nullptr && ! prepareLogged.exchange (true))
        log->event ("activate");
   #endif

    // LV2, AU and some VST3 hosts prepare before they restore a session: decide a message-loop turn
    // later, when such a restore has run.
    if (inWrapper && ! prepareSeen.exchange (true))
        triggerAsyncUpdate();
}

void StartWet::handleAsyncUpdate()
{
    [[maybe_unused]] const auto decision = decide();

   #if MYZEL_LOG_TRACK_INFO
    if (log != nullptr)
    {
        static constexpr const char* outcomes[] { "session restored, Wet left alone", "Start Wet is Never, dry",
                                                  "not a return track, dry", "Wet 100 %, mix locked" };
        log->event (juce::String ("decide: ") + outcomes[(int) decision]);
    }
   #endif
}

StartWet::Decision StartWet::decide()
{
    if (restored.load())
        return Decision::restored;

    const auto mode = startWetPreference::get (presets.getPluginName());

    if (mode == StartWetMode::never)
        return Decision::never;

    auto onReturnTrack = false;

    if (mode == StartWetMode::onReturnTracks)
        if (const auto info = clapTrackInfo::query (clapHost))
            onReturnTrack = clapTrackInfo::isReturnTrack (*info);

    // Checked again right before the write: a restore on another thread may have begun meanwhile.
    if (restored.load())
        return Decision::restored;

    if (! shouldStartWet (mode, onReturnTrack))
        return Decision::dry;

    // The lock first, so the modified dot ignores Wet; no gesture, so no undo step.
    presets.setMixLocked (true);
    wet.setValueNotifyingHost (1.0f);
    return Decision::wet;
}

} // namespace myzel::plugin
