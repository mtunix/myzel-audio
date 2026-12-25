#pragma once

#include "common/ui/workbench/Controller.h"
#include "dsp/Modes.h"
#include "dsp/dynamics/Model.h"
#include "ui/Help.h"
#include "ui/Theme.h"

#include <memory>

namespace basalt
{
class BasaltProcessor;
}

namespace basalt::ui
{

/**
    The workbench's controller with Basalt's meanings: the help texts and steps, the modes, the
    latency, the curve the model has now and the session's UI state (src/ui/UiState.h). Bypass and
    Listen edits are host gestures but no undo steps. Owned by the editor; message thread only.
*/
class BasaltController final : public myzel::workbench::Controller
{
public:
    explicit BasaltController (BasaltProcessor&);

    BasaltProcessor& getProcessor() noexcept { return processor; }

    HelpText help (const juce::String& id) const override;
    float step (const juce::String& id) const override;

    /** Model · Stereo · look-ahead · Character, for the status line's right side. */
    juce::String modeSummary() const override;

    // The modes, as the controls read them
    Model model() const;                    // as it runs: Clean for one of the 1.1 models a host may set
    int modelChoice() const;                // the parameter's index
    VcaDetector vcaDetector() const;
    bool lifts() const { return model() == Model::upward; }
    bool readsAuto() const { return readsAutoRelease (model(), vcaDetector()); }
    CharacterMode character() const;
    Listen listen() const;
    LatencyMode latency() const;
    bool bypassed() const;

    /** The key is not simply the input: the side chain, or a filter in front of the detector. */
    bool keyDiffers() const;

    /** What the model reads now, for its curve. */
    dynamics::ModelParams modelParams() const;
    dynamics::ModelParams modelParams (float ratio) const;      // with another Ratio, as the parameter stores it
    int engine() const;

    /** The change the model settles at for a level on the detector scale: positive reduces, negative lifts. */
    float settledChange (float levelDb) const { return (float) currentModel().staticReduction (modelParams(), levelDb); }

    /** The make-up Auto Gain adds at these settings, on or not. */
    float autoGainDb() const { return (float) dynamics::autoGainDb (currentModel(), modelParams()); }

    /** "11.6 ms" or "Live": the latency the host is told. */
    juce::String latencyText() const;
    static juce::String latencyMs (double sampleRate);
    void setLatency (LatencyMode);

    // UI state (stored in the session; never undoable)
    float getZoom() const;                  // seconds
    void setZoom (float seconds);
    bool isLevelsShown() const;
    void setLevelsShown (bool);
    bool isKeyEqShown() const;
    void setKeyEqShown (bool);
    bool isAdvancedOpen() const;
    void setAdvancedOpen (bool);

    /** Closes the controls' open bursts of steps: before a drag on a display or Learn edits the same parameter. */
    void endBursts() { if (onEndBursts) onEndBursts(); }
    std::function<void()> onEndBursts;

    static constexpr float zooms[] { 2.0f, 4.0f, 6.0f, 8.0f, 10.0f };

private:
    juce::ValueTree ui() const;
    const dynamics::DynamicsModel& currentModel() const;

    BasaltProcessor& processor;
    mutable std::unique_ptr<dynamics::DynamicsModel> shownModel;    // for its curve alone
    mutable int shownEngine = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BasaltController)
};

} // namespace basalt::ui
