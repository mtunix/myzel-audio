#include "plugin/LearnControl.h"

#include "plugin/Parameters.h"

#include <algorithm>
#include <utility>

namespace basalt
{

LearnControl::LearnControl (juce::AudioProcessorValueTreeState& state, dsp::KeyCapture& c, std::function<dsp::ChainSettings()> settings,
                            std::function<dsp::KeySettings()> key)
    : apvts (state), capture (c), readSettings (std::move (settings)), readKey (std::move (key))
{
    const auto& parameters = apvts.processor.getParameters();
    edits.assign ((size_t) parameters.size(), false);
    held.assign (edits.size(), false);
    for (int i = 0; i < parameters.size(); ++i)
    {
        const auto* p = dynamic_cast<const juce::RangedAudioParameter*> (parameters[i]);
        edits[(size_t) i] = p != nullptr && params::soundParameterIds().contains (p->getParameterID());
        parameters[i]->addListener (this);
    }
}

LearnControl::~LearnControl()
{
    stopTimer();
    for (auto* p : apvts.processor.getParameters())
        p->removeListener (this);
}

void LearnControl::parameterGestureChanged (int index, bool starting)
{
    // Gestures come from the plugin's own side (controls, presets, undo), on the message thread.
    if (applying || ! juce::isPositiveAndBelow (index, (int) edits.size()) || ! juce::MessageManager::existsAndIsCurrentThread())
        return;

    held[(size_t) index] = starting;
    if (starting && edits[(size_t) index])
    {
        solver = nullptr;   // it was solving for the settings before this edit
        dismiss();
    }
}

void LearnControl::start()
{
    cancelRequested.store (false);
    solver = nullptr;
    pending = capture.request();
    current = LearnState::listening;
    waiting = false;
    progressSeen = 0.0f;
    progressSeenMs = juce::Time::getMillisecondCounterHiRes();
    startTimerHz (pollHz);
}

void LearnControl::watchProgress() noexcept
{
    const auto now = juce::Time::getMillisecondCounterHiRes();
    const auto done = progress();
    if (! juce::exactlyEqual (std::exchange (progressSeen, done), done))
        progressSeenMs = now;
    waiting = now - progressSeenMs > waitingAfterMs;
}

void LearnControl::service()
{
    if (cancelRequested.load())
        cancel();

    if (pending == 0)
    {
        stopTimer();
        return;
    }

    // The id first: once it is ours, the phase is this capture's.
    if (capture.captureId() != pending || capture.phase() != dsp::KeyCapture::Phase::captured)
    {
        watchProgress();
        return;
    }

    if (std::find (held.begin(), held.end(), true) != held.end())
        return;

    if (solver == nullptr)
    {
        // The audio thread leaves a finished capture alone until the next request, which only start() makes.
        const auto s = readSettings();
        const auto info = capture.info();
        if (! readKey().sameKey (info.key))
        {
            start();    // set after the capture was full: what it heard is not what the detectors hear now
            return;
        }
        task.engine = dsp::engineFor (s.model, s.vcaDetector);
        task.params = dsp::BasaltChain::paramsFor (s);
        task.lookaheadMs = s.latency == LatencyMode::live ? 0.0 : s.lookaheadMs;
        task.targetDb = apvts.getRawParameterValue (params::target)->load();
        task.minThresholdDb = params::thresholdMinDb;
        solver = std::make_unique<dsp::LearnSolver> (capture.captured(), info, task);

        levels.clear();
        for (int i = 0; i < info.frames; ++i)
            levels.push_back (dsp::LearnSolver::levelOf (capture.captured()[(size_t) i], info.detectorChannels));
        current = LearnState::solving;
    }

    const auto until = juce::Time::getMillisecondCounterHiRes() + solveMsPerTick;
    while (! solver->step())
        if (juce::Time::getMillisecondCounterHiRes() >= until)
            return;

    if (cancelRequested.load())     // a session came in while this solved
    {
        cancel();
        return;
    }

    last = solver->result();
    solver = nullptr;
    pending = 0;
    stopTimer();

    switch (last.outcome)
    {
        case dsp::LearnOutcome::solved:     current = LearnState::learned; break;
        case dsp::LearnOutcome::tooQuiet:   current = LearnState::tooQuiet; break;
        case dsp::LearnOutcome::outOfReach: current = LearnState::outOfReach; break;
        case dsp::LearnOutcome::tooMuch:    current = LearnState::tooMuch; break;
    }
    if (current == LearnState::learned)
        apply (last.thresholdDb);
}

void LearnControl::dismiss() noexcept
{
    if (! isWorking())
        current = LearnState::idle;
}

void LearnControl::cancel() noexcept
{
    cancelRequested.store (false);
    stopTimer();
    solver = nullptr;
    pending = 0;
    current = LearnState::idle;
}

float LearnControl::progress() const noexcept
{
    if (current != LearnState::listening)
        return current == LearnState::idle ? 0.0f : 1.0f;
    return capture.captureId() == pending ? capture.progress() : 0.0f;
}

void LearnControl::apply (double thresholdDb)
{
    if (beforeApplying)
        beforeApplying();

    const juce::ScopedValueSetter<bool> guard (applying, true);
    auto* p = apvts.getParameter (params::threshold);
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->convertTo0to1 ((float) thresholdDb));
    p->endChangeGesture();

    // What the parameter now holds, for the display.
    last.thresholdDb = p->convertFrom0to1 (p->getValue());
}

} // namespace basalt
