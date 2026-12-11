#include "plugin/PluginProcessor.h"

#include "common/plugin/SettingsFile.h"
#include "common/testing/StartWetChecks.h"

using namespace mulberry;
namespace startWet = myzel::testing::startWet;
using myzel::plugin::StartWetMode;
using Stub = myzel::testing::ClapHostStub;

namespace
{
    constexpr auto pluginName = "Mulberry";
    const startWet::Plugin<MulberryProcessor> plugin { pluginName, params::wetOnly };
}

TEST_CASE ("Start Wet: a new CLAP instance on a return track starts Wet with the mix lock on", "[startwet]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    startWet::returnTrackStartsWet (plugin);
}

TEST_CASE ("Start Wet: other CLAP tracks, and hosts without track info, start as they are", "[startwet]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    startWet::otherTracksStartDry (plugin);
}

TEST_CASE ("Start Wet: Always starts a new instance in any format Wet, Never none", "[startwet]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    startWet::alwaysAndNever (plugin);
}

TEST_CASE ("Start Wet: a restored session keeps its Wet, restored before or after the first prepare", "[startwet][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    startWet::restoredSessionWins (plugin);
}

TEST_CASE ("Start Wet: a prepare on another thread decides on the message thread", "[startwet]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    startWet::decidedOnTheMessageThread (plugin);
}

TEST_CASE ("Start Wet: later track changes leave Wet alone", "[startwet]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    startWet::laterTrackChangesIgnored (plugin);
}

TEST_CASE ("Start Wet: a processor outside a plugin wrapper never starts Wet", "[startwet]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    startWet::neverOutsideAWrapper (plugin);
}

// The shared helper's own checks live here, the kit having no suite of its own.

TEST_CASE ("Start Wet: the rule", "[startwet]")
{
    using myzel::plugin::shouldStartWet;
    CHECK (shouldStartWet (StartWetMode::always, false));
    CHECK (shouldStartWet (StartWetMode::always, true));
    CHECK (shouldStartWet (StartWetMode::onReturnTracks, true));
    CHECK_FALSE (shouldStartWet (StartWetMode::onReturnTracks, false));
    CHECK_FALSE (shouldStartWet (StartWetMode::never, true));
    CHECK_FALSE (shouldStartWet (StartWetMode::never, false));
}

TEST_CASE ("Start Wet: the choice is the user's, in the settings file", "[startwet]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const myzel::testing::ScratchSession scratch (pluginName);
    namespace preference = myzel::plugin::startWetPreference;

    CHECK (preference::get (pluginName) == StartWetMode::onReturnTracks);

    for (const auto mode : { StartWetMode::always, StartWetMode::never, StartWetMode::onReturnTracks })
    {
        preference::set (pluginName, mode);
        CHECK (preference::get (pluginName) == mode);
    }

    const auto file = scratch.getDirectory().getChildFile (juce::String (pluginName) + ".settings");
    REQUIRE (file.existsAsFile());

    // The view preference shares the file; neither loses the other.
    myzel::ui::viewPreference::setDefault (pluginName, myzel::ui::ViewMode::studio);
    preference::set (pluginName, StartWetMode::never);
    CHECK (myzel::ui::viewPreference::getDefault (pluginName) == myzel::ui::ViewMode::studio);
    CHECK (preference::get (pluginName) == StartWetMode::never);

    juce::PropertiesFile props (file, myzel::plugin::settingsFile::options());
    CHECK (props.getValue ("startWet") == "never");
    props.setValue ("startWet", "sometimes");
    props.saveIfNeeded();
    CHECK (preference::get (pluginName) == StartWetMode::onReturnTracks);
}

TEST_CASE ("Start Wet: the CLAP query asks for both track-info IDs", "[startwet]")
{
    namespace info = myzel::plugin::clapTrackInfo;

    CHECK_FALSE (info::query (nullptr).has_value());

    Stub current (CLAP_TRACK_INFO_IS_FOR_RETURN_TRACK);
    const auto fromFinal = info::query (&current.host);
    REQUIRE (fromFinal.has_value());
    CHECK (info::isReturnTrack (*fromFinal));

    Stub draft (CLAP_TRACK_INFO_IS_FOR_BUS, Stub::Offers::draftOnly);
    const auto fromDraft = info::query (&draft.host);
    REQUIRE (fromDraft.has_value());
    CHECK_FALSE (info::isReturnTrack (*fromDraft));
    CHECK (fromDraft->flags == CLAP_TRACK_INFO_IS_FOR_BUS);

    Stub none (CLAP_TRACK_INFO_IS_FOR_RETURN_TRACK, Stub::Offers::nothing);
    CHECK_FALSE (info::query (&none.host).has_value());
    CHECK (none.queries == 0);

    Stub noTrack (CLAP_TRACK_INFO_IS_FOR_RETURN_TRACK);
    noTrack.trackInfo.get = [] (const clap_host*, clap_track_info*) { return false; };
    CHECK_FALSE (info::query (&noTrack.host).has_value());

    // ask() says which ID answered, for the diagnostic log.
    const auto idOf = [] (const info::Answer& a) { return juce::String (a.extensionId != nullptr ? a.extensionId : "none"); };
    CHECK (idOf (info::ask (&current.host)) == CLAP_EXT_TRACK_INFO);
    CHECK (idOf (info::ask (&draft.host)) == CLAP_EXT_TRACK_INFO_COMPAT);
    CHECK (idOf (info::ask (&none.host)) == "none");
    CHECK (idOf (info::ask (&noTrack.host)) == CLAP_EXT_TRACK_INFO);
    CHECK_FALSE (info::ask (&noTrack.host).info.has_value());

    CHECK (info::hostBeingCreated() == nullptr);
    {
        const info::ScopedHostForTests creating (&current.host);
        CHECK (info::hostBeingCreated() == &current.host);
    }
    CHECK (info::hostBeingCreated() == nullptr);
}
