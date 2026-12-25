#pragma once

#include "dsp/chain/BasaltChain.h"
#include "dsp/learn/LearnSolver.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace basalt
{

/** What Learn is doing, for the UI (PLAN.md, Learn). */
enum class LearnState
{
    idle = 0,
    listening,      // the capture runs
    solving,        // the search for the Threshold: a moment
    learned,        // Threshold was set; the captured histogram stays, marked Learned
    tooQuiet,       // under 2 s of key over -60 dBFS: Threshold stayed
    outOfReach,     // no Threshold gives as much as Target with these settings: Threshold stayed
    tooMuch         // every Threshold gives more than Target: Threshold stayed
};

/**
    Learn on the message thread (PLAN.md, Learn), as Halite's: start() asks the chain for an 8 s
    capture; when it is done the solver looks for the Threshold that gives Target with the settings
    of that moment, a few runs a tick so the editor never stalls, and Threshold moves as one
    host-visible gesture, never while the user holds a control (it waits, then solves for what they
    set, on a new capture if that changed the key), inside the undo transaction the processor opens in beforeApplying. The
    outcome stays until the next edit (a gesture on any sound parameter: a control, a preset, an
    undo; not the host's automation, Bypass or Listen) or dismiss(). Nothing runs on its own, and
    nothing is stored.
*/
class LearnControl final : private juce::Timer,
                           private juce::AudioProcessorParameter::Listener
{
public:
    /** `settings` reads the chain's settings as they are now, `key` the ones the detectors' key comes from. */
    LearnControl (juce::AudioProcessorValueTreeState&, dsp::KeyCapture&, std::function<dsp::ChainSettings()> settings,
                  std::function<dsp::KeySettings()> key);
    ~LearnControl() override;

    /** Message thread: capture the next 8 s. Pressed again, the capture starts over. */
    void start();

    /** Message thread: takes a finished capture further. The timer calls it while listening; tests may too. */
    void service();

    /** Message thread: the outcome leaves the display (the next edit, or a click on it). */
    void dismiss() noexcept;

    /** Message thread: stops a capture, or takes an outcome away: the button pressed again, a session restored. */
    void cancel() noexcept;

    /** Any thread: the same, before anything else Learn does. A capture's answer is not for a session restored after it. */
    void cancelSoon() noexcept { cancelRequested.store (true); }

    bool isWorking() const noexcept { return current == LearnState::listening || current == LearnState::solving; }

    /** Listening, but no audio has come for a moment: the host is stopped, or does not run the plugin. */
    bool isWaitingForAudio() const noexcept { return current == LearnState::listening && waiting; }

    LearnState state() const noexcept { return current; }

    /** The last finished capture's outcome. */
    const dsp::LearnResult& result() const noexcept { return last; }

    /** The Target it aimed at. */
    double targetDb() const noexcept { return task.targetDb; }

    /** The last finished capture's frame levels (dB on the detector scale), for the histogram marked Learned. */
    const std::vector<double>& capturedLevels() const noexcept { return levels; }

    /** 0 … 1 of the capture done while listening. */
    float progress() const noexcept;

    /** Called just before Learn changes Threshold: the processor opens its undo transaction here. */
    std::function<void()> beforeApplying;

    static constexpr int pollHz = 30;
    static constexpr double solveMsPerTick = 8.0, waitingAfterMs = 500.0;

private:
    void timerCallback() override { service(); }
    void apply (double thresholdDb);
    void watchProgress() noexcept;

    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int index, bool starting) override;

    juce::AudioProcessorValueTreeState& apvts;
    dsp::KeyCapture& capture;
    std::function<dsp::ChainSettings()> readSettings;
    std::function<dsp::KeySettings()> readKey;
    std::vector<bool> edits;        // per parameter index: a gesture on it is an edit
    std::vector<bool> held;         // a gesture on it is open
    bool applying = false;
    std::uint32_t pending = 0;      // the capture asked for; 0: none
    LearnState current = LearnState::idle;
    std::atomic<bool> cancelRequested { false };
    bool waiting = false;
    float progressSeen = 0.0f;
    double progressSeenMs = 0.0;
    dsp::LearnTask task;
    std::unique_ptr<dsp::LearnSolver> solver;
    dsp::LearnResult last;
    std::vector<double> levels;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LearnControl)
};

} // namespace basalt
