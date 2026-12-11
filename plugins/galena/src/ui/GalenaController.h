#pragma once

#include "common/ui/workbench/Controller.h"
#include "dsp/Modes.h"
#include "ui/Help.h"
#include "ui/Theme.h"

namespace galena
{
class GalenaProcessor;
}

namespace galena::ui
{

/**
    The workbench's controller (common/ui/workbench/Controller.h) with Galena's meanings: the help texts and
    steps, the oversampling state and the factor in effect, the latency, and the session's UI state
    (src/ui/UiState.h). Bypass and Delta edits are host gestures but no undo steps. Owned by the editor;
    message thread only.
*/
class GalenaController final : public myzel::workbench::Controller
{
public:
    explicit GalenaController (GalenaProcessor&);

    GalenaProcessor& getProcessor() noexcept { return processor; }

    HelpText help (const juce::String& id) const override;
    float step (const juce::String& id) const override;

    Mode mode() const;
    bool autoGainOn() const;
    bool deltaOn() const;
    bool bypassed() const;

    /** The rate the editor reads for: the one the chain was prepared at, else the host's, else 48 kHz. */
    double sampleRate() const;

    // The oversampling state (not parameters: PLAN.md, Settled 28), each change one undo step.
    OversamplingSettings oversampling() const;
    void setLive (int factorIndex);
    void setRender (int factorIndex);
    void setFilter (OversamplingFilter);

    /** The factor index in effect for a chosen one at this rate (the cap, Settled 27): what the fields show. */
    int inEffect (int factorIndex) const;

    /** "Off", "2×" … "32×". */
    static juce::String factorText (int factorIndex);

    /** The latency the host is told, "2.0 ms" (two decimals under 1 ms, "0.15 ms"). */
    juce::String latencyText() const;
    static juce::String latencyText (OversamplingFilter, double sampleRate);

    /** Auto Gain's gain for the current Input and Ceiling, "+6.0 dB", "−4.0 dB": what it adds when on, would add when off. */
    juce::String autoGainText() const;
    static juce::String autoGainText (float ceilingDb, float inputDb);

    /**
        Learn (PLAN.md, Controls): while it listens, each frame sets Input so the raw input's peak since the press
        sits at 0 dBFS. One host gesture on Input from start to stop, one undo step of its own when it stops;
        anything else moving Input ends it, and so do undo, redo and the editor closing (src/ui/DESIGN.md, Controls).
    */
    void startLearn();
    void stopLearn();
    void toggleLearn() { learning ? stopLearn() : startLearn(); }
    bool isLearning() const noexcept { return learning; }

    /** Undo and redo end Learn first, so its step is in the history and an undo takes back what it set. While it
        listens having moved Input, the header offers Undo and not Redo: its step reaches the history when it ends. */
    void undo() override;
    void redo() override;
    bool canUndo() override;
    bool canRedo() override;

    /** The frame clock's: reads the processor's peak and writes Input. */
    void tickLearn();

    // UI state (stored in the session; never undoable)
    float getScopeWindow() const;           // seconds
    void setScopeWindow (float seconds);

    static constexpr float scopeWindows[] { 1.0f, 2.0f, 3.0f, 5.0f, 10.0f };
    static constexpr float defaultScopeWindow = 3.0f, minScopeWindow = 1.0f, maxScopeWindow = 10.0f;

private:
    juce::ValueTree ui() const;
    bool learnHoldsStep();

    GalenaProcessor& processor;

    float learnValue = 0.0f;        // Input, normalised, as Learn last left it
    float learnStart = 0.0f;        // Input, normalised, as Learn found it
    bool learning = false, learnWrote = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GalenaController)
};

} // namespace galena::ui
