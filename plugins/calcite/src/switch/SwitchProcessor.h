#pragma once

#include "switch/Parameters.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace calcite
{

/**
    Calcite Switch, last on the master bus: plays the mix, or a Tap's reference in its place
    (PLAN.md, The two plugins). Until M1 brings the handover it passes the mix whatever Listen says.
*/
class SwitchProcessor final : public juce::AudioProcessor
{
public:
    SwitchProcessor();

    void prepareToPlay (double sampleRate, int maximumBlockSize) override;
    void releaseResources() override {}

    /** Mono -> mono or stereo -> stereo (PLAN.md, Plugin metadata). */
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    /** JUCE's generic editor until M2 (PLAN.md, Milestones). */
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

    /** The link ID of the chosen Tap, empty for none. State, not a parameter. Message thread only. */
    juce::String getReferenceId() const;
    void setReferenceId (const juce::String& linkId);

    /** Bumped whenever the saved-state format changes, so old sessions can be migrated. */
    static constexpr int stateVersion = 1;

private:
    juce::AudioProcessorValueTreeState apvts;
    ParameterRefs params;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SwitchProcessor)
};

} // namespace calcite
