#pragma once

#include "common/plugin/StartWet.h"
#include "common/testing/ClapHostStub.h"
#include "common/testing/ScratchSession.h"

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <thread>

/**
    Start Wet through a send effect's processor (common/DESIGN.md, *Start Wet*): the cases Cerulean
    and Mulberry share, each called from a TEST_CASE of the plugin's own. The processor needs
    getState(), getPresets(), getUndoManager() and processPendingRequests() (which runs a waiting
    decision, as the message loop's next turn would).
*/
namespace myzel::testing::startWet
{

using plugin::StartWetMode;
using Stub = ClapHostStub;

// The diagnostic build's log asks the host as well, so the query counts are not Start Wet's alone.
#if MYZEL_LOG_TRACK_INFO
inline constexpr bool onlyStartWetAsks = false;
#else
inline constexpr bool onlyStartWetAsks = true;
#endif

template <typename Processor>
struct Plugin
{
    const char* name;       // the settings file's
    const char* wetId;

    juce::RangedAudioParameter& wet (Processor& p) const { return *p.getState().getParameter (wetId); }
    bool isWet (Processor& p) const { return wet (p).getValue() >= 0.5f; }
    static bool isLocked (Processor& p) { return p.getPresets().isMixLocked(); }

    /** Built as the CLAP wrapper builds it, for this host (null: the host lost). */
    static std::unique_ptr<Processor> onClapHost (const clap_host* host)
    {
        const plugin::clapTrackInfo::ScopedHostForTests creating (host);
        return std::make_unique<Processor>();
    }

    /** Built as a plugin wrapper of another format builds it. */
    static std::unique_ptr<Processor> inFormat (juce::AudioProcessor::WrapperType type)
    {
        juce::AudioProcessor::setTypeOfNextNewPlugin (type);
        auto p = std::make_unique<Processor>();
        juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
        return p;
    }

    /** prepareToPlay, then the message loop's next turn. */
    static void prepare (Processor& p)
    {
        p.prepareToPlay (48000.0, 512);
        p.processPendingRequests();
    }

    juce::MemoryBlock session (bool isWetSaved, bool lockSaved) const
    {
        Processor p;
        wet (p).setValueNotifyingHost (isWetSaved ? 1.0f : 0.0f);
        p.getPresets().setMixLocked (lockSaved);
        juce::MemoryBlock data;
        p.getStateInformation (data);
        return data;
    }

    static void restore (Processor& p, const juce::MemoryBlock& data)
    {
        p.setStateInformation (data.getData(), (int) data.getSize());
    }
};

/** Counts the host notifications of one parameter. */
struct ChangeCounter final : private juce::AudioProcessorParameter::Listener
{
    explicit ChangeCounter (juce::AudioProcessorParameter& p) : parameter (p) { parameter.addListener (this); }
    ~ChangeCounter() override { parameter.removeListener (this); }

    int changes = 0;

private:
    void parameterValueChanged (int, float) override { ++changes; }
    void parameterGestureChanged (int, bool) override {}

    juce::AudioProcessorParameter& parameter;
};

template <typename Processor>
void returnTrackStartsWet (const Plugin<Processor>& plugin)
{
    const ScratchSession scratch (plugin.name);

    for (const auto offers : { Stub::Offers::final, Stub::Offers::draftOnly })
    {
        Stub stub (CLAP_TRACK_INFO_IS_FOR_RETURN_TRACK | CLAP_TRACK_INFO_HAS_TRACK_NAME, offers);
        auto p = plugin.onClapHost (&stub.host);
        CHECK (stub.queries == 0);   // CLAP forbids asking in construction

        p->prepareToPlay (48000.0, 512);
        CHECK_FALSE (plugin.isWet (*p));   // a turn later
        p->processPendingRequests();
        CHECK (plugin.isWet (*p));
        CHECK (plugin.isLocked (*p));
        if constexpr (onlyStartWetAsks)
            CHECK (stub.queries == 1);
        CHECK_FALSE (p->getUndoManager().canUndo());
        CHECK_FALSE (p->getPresets().isModified());

        // Once per instance: a later prepare asks nothing and changes nothing.
        plugin.wet (*p).setValueNotifyingHost (0.0f);
        plugin.prepare (*p);
        CHECK_FALSE (plugin.isWet (*p));
        if constexpr (onlyStartWetAsks)
            CHECK (stub.queries == 1);
    }
}

template <typename Processor>
void otherTracksStartDry (const Plugin<Processor>& plugin)
{
    const ScratchSession scratch (plugin.name);

    for (const auto flags : { uint64_t (0), uint64_t (CLAP_TRACK_INFO_IS_FOR_BUS), uint64_t (CLAP_TRACK_INFO_IS_FOR_MASTER) })
    {
        Stub stub (flags);
        auto p = plugin.onClapHost (&stub.host);
        plugin.prepare (*p);
        if constexpr (onlyStartWetAsks)
            CHECK (stub.queries == 1);
        CHECK_FALSE (plugin.isWet (*p));
        CHECK_FALSE (plugin.isLocked (*p));
    }

    Stub silent (CLAP_TRACK_INFO_IS_FOR_RETURN_TRACK, Stub::Offers::nothing);
    auto p = plugin.onClapHost (&silent.host);
    plugin.prepare (*p);
    CHECK_FALSE (plugin.isWet (*p));

    auto lost = plugin.onClapHost (nullptr);
    plugin.prepare (*lost);
    CHECK_FALSE (plugin.isWet (*lost));
}

template <typename Processor>
void alwaysAndNever (const Plugin<Processor>& plugin)
{
    const ScratchSession scratch (plugin.name);
    plugin::startWetPreference::set (plugin.name, StartWetMode::always);

    for (const auto type : { juce::AudioProcessor::wrapperType_VST3, juce::AudioProcessor::wrapperType_LV2,
                             juce::AudioProcessor::wrapperType_AudioUnit, juce::AudioProcessor::wrapperType_Standalone })
    {
        auto p = plugin.inFormat (type);
        plugin.prepare (*p);
        CHECK (plugin.isWet (*p));
        CHECK (plugin.isLocked (*p));
        CHECK_FALSE (p->getUndoManager().canUndo());
        CHECK_FALSE (p->getPresets().isModified());
    }

    Stub plainTrack;
    auto clap = plugin.onClapHost (&plainTrack.host);
    plugin.prepare (*clap);
    CHECK (plugin.isWet (*clap));
    if constexpr (onlyStartWetAsks)
        CHECK (plainTrack.queries == 0);

    // CLAP without the host the wrapper hands out still counts as a plugin.
    auto lost = plugin.onClapHost (nullptr);
    plugin.prepare (*lost);
    CHECK (plugin.isWet (*lost));

    plugin::startWetPreference::set (plugin.name, StartWetMode::never);
    Stub returnTrack (CLAP_TRACK_INFO_IS_FOR_RETURN_TRACK);
    auto never = plugin.onClapHost (&returnTrack.host);
    plugin.prepare (*never);
    CHECK_FALSE (plugin.isWet (*never));
    CHECK_FALSE (plugin.isLocked (*never));
    if constexpr (onlyStartWetAsks)
        CHECK (returnTrack.queries == 0);
}

template <typename Processor>
void restoredSessionWins (const Plugin<Processor>& plugin)
{
    const ScratchSession scratch (plugin.name);
    plugin::startWetPreference::set (plugin.name, StartWetMode::always);

    for (const auto savedWet : { false, true })
    {
        const auto saved = plugin.session (savedWet, false);
        Stub stub (CLAP_TRACK_INFO_IS_FOR_RETURN_TRACK);

        {
            INFO ("restore, then prepare; saved Wet " << savedWet);
            auto p = plugin.onClapHost (&stub.host);
            plugin.restore (*p, saved);
            plugin.prepare (*p);
            CHECK (plugin.isWet (*p) == savedWet);
            CHECK_FALSE (plugin.isLocked (*p));
            if constexpr (onlyStartWetAsks)
                CHECK (stub.queries == 0);
        }

        {
            // LV2 and AU prepare while they instantiate, before the host restores.
            INFO ("prepare, restore, then the message loop's turn; saved Wet " << savedWet);
            auto p = plugin.inFormat (juce::AudioProcessor::wrapperType_LV2);
            const ChangeCounter counter (plugin.wet (*p));
            p->prepareToPlay (48000.0, 512);
            plugin.restore (*p, saved);
            p->processPendingRequests();
            CHECK (counter.changes == (savedWet ? 1 : 0));   // the restore's own, no more
            CHECK (plugin.isWet (*p) == savedWet);
            CHECK_FALSE (plugin.isLocked (*p));
        }

        {
            INFO ("prepare and decide, then restore; saved Wet " << savedWet);
            auto p = plugin.onClapHost (&stub.host);
            plugin.prepare (*p);
            CHECK (plugin.isWet (*p));
            plugin.restore (*p, saved);
            CHECK (plugin.isWet (*p) == savedWet);
            CHECK_FALSE (plugin.isLocked (*p));
        }
    }
}

template <typename Processor>
void decidedOnTheMessageThread (const Plugin<Processor>& plugin)
{
    const ScratchSession scratch (plugin.name);
    plugin::startWetPreference::set (plugin.name, StartWetMode::always);

    auto prepareElsewhere = [] (Processor& p)
    {
        std::thread audioDevice ([&p] { p.prepareToPlay (48000.0, 512); });
        audioDevice.join();
    };

    auto p = plugin.inFormat (juce::AudioProcessor::wrapperType_Standalone);
    prepareElsewhere (*p);
    CHECK_FALSE (plugin.isWet (*p));
    CHECK_FALSE (plugin.isLocked (*p));
    p->processPendingRequests();
    CHECK (plugin.isWet (*p));
    CHECK (plugin.isLocked (*p));

    const auto saved = plugin.session (false, false);
    auto restored = plugin.inFormat (juce::AudioProcessor::wrapperType_Standalone);
    prepareElsewhere (*restored);
    plugin.restore (*restored, saved);
    restored->processPendingRequests();
    CHECK_FALSE (plugin.isWet (*restored));
    CHECK_FALSE (plugin.isLocked (*restored));
}

template <typename Processor>
void laterTrackChangesIgnored (const Plugin<Processor>& plugin)
{
    const ScratchSession scratch (plugin.name);
    Stub stub (CLAP_TRACK_INFO_IS_FOR_RETURN_TRACK);
    auto p = plugin.onClapHost (&stub.host);
    plugin.prepare (*p);
    REQUIRE (plugin.isWet (*p));

    plugin.wet (*p).setValueNotifyingHost (0.0f);
    juce::AudioProcessor::TrackProperties track;
    track.name = "FX 2";
    p->updateTrackProperties (track);
    plugin.prepare (*p);
    CHECK_FALSE (plugin.isWet (*p));
    if constexpr (onlyStartWetAsks)
        CHECK (stub.queries == 1);
}

template <typename Processor>
void neverOutsideAWrapper (const Plugin<Processor>& plugin)
{
    const ScratchSession scratch (plugin.name);
    plugin::startWetPreference::set (plugin.name, StartWetMode::always);

    Processor p;
    plugin.prepare (p);
    CHECK_FALSE (plugin.isWet (p));
    CHECK_FALSE (plugin.isLocked (p));
}

} // namespace myzel::testing::startWet
