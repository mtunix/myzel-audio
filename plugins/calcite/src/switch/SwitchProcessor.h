#pragma once

#include "common/plugin/SessionSnapshot.h"
#include "dsp/link/SwitchEndpoint.h"
#include "dsp/switching/SwitchEngine.h"
#include "switch/Parameters.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <vector>

namespace calcite
{

/**
    Calcite Switch, last on the master bus: plays the mix, or a Tap's reference in its place
    (PLAN.md, The two plugins). The signal path is dsp/switching/SwitchEngine.
*/
class SwitchProcessor final : public juce::AudioProcessor,
                              private juce::Timer
{
public:
    SwitchProcessor();
    ~SwitchProcessor() override;

    void prepareToPlay (double sampleRate, int maximumBlockSize) override;
    void releaseResources() override {}

    /** Mono -> mono or stereo -> stereo (PLAN.md, Plugin metadata). */
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    /** The workbench editor (src/ui/DESIGN.md). */
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Calcite Switch"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    /** Listen is not stored: a session always opens on Mix (PLAN.md, Agreed 14). */
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override { return params.bypass; }

    juce::AudioProcessorValueTreeState& getState() noexcept { return apvts; }

    static constexpr int numReferences = switching::numReferences;
    static_assert (numReferences == params::maxReferences);

    /** The slots the editor shows: room for three, and up to the last one holding a Tap. Message thread. */
    int getShownReferences() const;
    static constexpr int defaultShownReferences = 3;

    /** The link ID of a slot's Tap (0 … numReferences − 1), empty for none. State, not a parameter.
        Message thread only. Setting a Tap clears it from any other slot. */
    juce::String getReferenceId (int reference) const;
    void setReferenceId (int reference, const juce::String& linkId);

    /** The slot Listen plays (the `reference` parameter). Any thread. */
    int getSelectedReference() const noexcept;

    /** The live Taps, as the slots' menus list them. Message thread. */
    std::vector<link::TapInfo> getTaps() const { return link::listTaps(); }

    /** A Tap this Switch has not met before fills the first empty slot (in the segment's order); after
        that only a choice moves it. Hands each slot's Tap, if live, to the audio thread. A timer runs it
        four times a second; tests call it directly. */
    void refreshLink();

    /** Placement (PLAN.md, Placement): Master bus (false, no latency) or Any track (true: the mix and
        the reference anyTrackDelay() samples late, reported as latency). State, not a parameter.
        Any thread; setting it: message thread. */
    bool isAnyTrack() const noexcept { return anyTrack.load (std::memory_order_relaxed); }
    void setAnyTrack (bool);

    /** Any track's delay: 20 ms, or the host's largest block if that is longer. */
    int anyTrackDelay() const noexcept { return anyTrackSamples.load(); }
    double anyTrackDelayMs() const noexcept { return 1000.0 * anyTrackSamples.load() / sampleRate; }
    static int anyTrackDelayFor (double sampleRate, int maximumBlockSize);
    static constexpr double anyTrackSeconds = 0.02;

    /** The status line (PLAN.md, Calcite Switch): the selected slot's, or a given one's. Message thread. */
    enum class Status { linked, noSignal, tapLate, noTap, rateMismatch, rendering, unavailable };
    Status getStatus() const { return getStatus (getSelectedReference()); }
    Status getStatus (int reference) const;

    /** The loudness read-outs and the applied match gain. Any thread. */
    const switching::Readouts& getReadouts() const noexcept { return engine.readouts(); }

    /** Bumped whenever the saved-state format changes, so old sessions can be migrated. */
    static constexpr int stateVersion = 1;

private:
    void timerCallback() override { refreshLink(); }
    switching::Settings readSettings() noexcept;
    void applyPlacement();
    void followPlacement (const juce::ValueTree& state);
    void forgetTemporaryIds (const std::vector<link::TapInfo>& taps);
    juce::StringArray getUnplacedTaps() const;
    void setUnplaced (const juce::String& linkId, bool unplaced);

    juce::AudioProcessorValueTreeState apvts;
    myzel::plugin::SessionSnapshot snapshot { apvts };
    ParameterRefs params;
    switching::SwitchEngine engine;

    double sampleRate = 48000.0;
    std::atomic<int> anyTrackSamples { anyTrackDelayFor (48000.0, 512) };   // a prepare on the host's thread writes it, Placement reads it
    std::atomic<int> delaySamples { 0 };
    std::atomic<bool> anyTrack { false };       // the tree's, which a prepare on the host's thread must not read

    /** Taps met that have not played yet: the link ID of one still loading may be a temporary one. Message thread. */
    struct Newcomer
    {
        std::uint64_t linkId = 0;
        int slot = 0;
    };
    std::vector<Newcomer> newcomers;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SwitchProcessor)
};

} // namespace calcite
