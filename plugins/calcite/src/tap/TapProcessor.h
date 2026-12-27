#pragma once

#include "common/plugin/SessionSnapshot.h"
#include "dsp/link/TapEndpoint.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

namespace calcite
{

/**
    Calcite Tap, last insert on the reference track: outputs silence on every path, bypassed or not,
    so the reference never reaches the master bus through the track (PLAN.md, The two plugins). What
    it hears goes to Switch through its slot in the shared segment (dsp/NOTES.md).
*/
class TapProcessor final : public juce::AudioProcessor,
                           private juce::Timer
{
public:
    TapProcessor();
    ~TapProcessor() override;

    void prepareToPlay (double sampleRate, int maximumBlockSize) override;
    void releaseResources() override {}

    /** Mono -> mono or stereo -> stereo (PLAN.md, Plugin metadata). */
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

    /** The workbench editor (src/ui/DESIGN.md). */
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Calcite Tap"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    /** The name Switch lists the Tap under. Message thread only. */
    juce::String getTapName() const;
    void setTapName (const juce::String& name);

    /** The Tap's link ID (dsp/link/LinkId.h). */
    juce::String getLinkId() const;

    /** The status lamp (PLAN.md, Calcite Tap): Linked while a Switch reads it. Any thread. */
    enum class LinkState { unavailable, waiting, linked };
    LinkState getLinkState() const noexcept;

    /** Reports the latency a Switch on Any track asks for, else none; the timer calls it. Message thread. */
    void refreshLatency();

    /** The level sent: each channel's peak since the last call, and the mean square of the last block
        (a mono Tap reports its one channel twice). Message thread; the audio thread only stores atomics. */
    struct SendLevels
    {
        float peak[2] {}, meanSquare[2] {};
    };
    SendLevels takeSendLevels() noexcept;

    /** Bumped whenever the saved-state format changes, so old sessions can be migrated. */
    static constexpr int stateVersion = 1;

private:
    void timerCallback() override { refreshLatency(); }

    /** Claims the state's link ID for this Tap, giving the state a new one where a live Tap has it. */
    void publishLinkId (juce::ValueTree state);

    void storeSendLevels (const juce::AudioBuffer<float>&, int channels) noexcept;

    juce::AudioProcessorValueTreeState apvts;
    myzel::plugin::SessionSnapshot snapshot { apvts };
    link::TapEndpoint endpoint;
    std::atomic<float> peakHeld[2] {}, lastMeanSquare[2] {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TapProcessor)
};

namespace tapState
{
    // Saved in sessions: never rename.
    inline constexpr auto stateTag = "CalciteTapState";
    inline const juce::Identifier name { "name" };
    inline const juce::Identifier linkId { "linkId" };

    inline constexpr auto defaultName = "Reference";
    inline constexpr int maxNameLength = 64;
}

} // namespace calcite
