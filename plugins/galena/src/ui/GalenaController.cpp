#include "ui/GalenaController.h"

#include "dsp/chain/EngineDesign.h"
#include "dsp/chain/GalenaChain.h"
#include "plugin/PluginProcessor.h"
#include "ui/UiState.h"

namespace galena::ui
{

GalenaController::GalenaController (GalenaProcessor& p)
    : Controller (p, p.getPresets()),
      processor (p)
{
}

HelpText GalenaController::help (const juce::String& id) const
{
    if (auto h = helpFor (id); h.title.isNotEmpty())
        return h;
    return Controller::help (id);
}

float GalenaController::step (const juce::String& id) const
{
    // Half a dB a notch or arrow key; Shift takes a fifth of it, the parameters' 0.1 dB.
    if (id == params::input)   return 0.5f / (2.0f * params::inputRangeDb);
    if (id == params::ceiling) return 0.5f / -params::ceilingMinDb;
    if (id == params::output)  return 0.5f / (2.0f * params::outputRangeDb);
    return Controller::step (id);
}

Mode GalenaController::mode() const
{
    return (Mode) juce::jlimit (0, numModes - 1, choice (params::mode));
}

bool GalenaController::autoGainOn() const { return flag (params::autoGain); }
bool GalenaController::deltaOn() const    { return flag (params::delta); }
bool GalenaController::bypassed() const   { return flag (params::bypass); }

double GalenaController::sampleRate() const
{
    if (const auto fed = processor.getChain().feed().sampleRate(); fed > 0.0)
        return fed;
    return processor.getSampleRate() > 0.0 ? processor.getSampleRate() : 48000.0;
}

OversamplingSettings GalenaController::oversampling() const
{
    return processor.getOversampling().current();
}

void GalenaController::setLive (int i)                 { processor.getOversampling().setLive (i); }
void GalenaController::setRender (int i)               { processor.getOversampling().setRender (i); }
void GalenaController::setFilter (OversamplingFilter f) { processor.getOversampling().setFilter (f); }

int GalenaController::inEffect (int factorIndex) const
{
    return dsp::design::effectiveFactorIndex (factorIndex, sampleRate());
}

juce::String GalenaController::factorText (int factorIndex)
{
    if (factorIndex <= 0)
        return "Off";
    return juce::String (oversamplingFactor (factorIndex)) + juce::String (juce::CharPointer_UTF8 ("\xc3\x97"));
}

juce::String GalenaController::latencyText (OversamplingFilter filter, double rate)
{
    const auto ms = 1000.0 * dsp::GalenaChain::latencySamples (filter, rate) / rate;
    return juce::String (ms, ms < 0.995 ? 2 : 1) + " ms";
}

juce::String GalenaController::latencyText() const
{
    return latencyText (oversampling().filter, sampleRate());
}

juce::String GalenaController::autoGainText (float ceilingDb, float inputDb)
{
    // Exactly −Ceiling − Input dB (Settled 108), read out in the parameters' 0.1 dB steps.
    const auto gain = std::round (params::autoGainDb (ceilingDb, inputDb) * 10.0f) / 10.0f;
    if (std::abs (gain) < 0.05f)
        return "0.0 dB";
    return (gain > 0.0f ? juce::String ("+") : juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92"))) + juce::String (std::abs (gain), 1) + " dB";
}

juce::String GalenaController::autoGainText() const
{
    return autoGainText (plain (params::ceiling), plain (params::input));
}

//==============================================================================
void GalenaController::startLearn()
{
    if (learning)
        return;

    processor.resetLearnPeak();
    // One gesture spans the whole Learn; the recorder makes it an undo step when it ends (stopLearn).
    beginEdit (params::input, false);
    learning = true;
    learnWrote = false;
    learnValue = parameter (params::input).getValue();
    learnStart = learnValue;
}

void GalenaController::stopLearn()
{
    if (! learning)
        return;

    learning = false;
    // Its own step, after any edit made while it listened; one that wrote nothing joins the edit that moved Input.
    if (learnWrote)
        getUndoManager().beginNewTransaction();
    endEdit (params::input);
}

void GalenaController::undo()
{
    stopLearn();
    Controller::undo();
}

void GalenaController::redo()
{
    stopLearn();
    Controller::redo();
}

bool GalenaController::learnHoldsStep()
{
    // The recorder keeps a gesture only if it moved its parameter: a Learn back where it started leaves no step.
    return learning && ! juce::approximatelyEqual (parameter (params::input).getValue(), learnStart);
}

bool GalenaController::canUndo()
{
    return learnHoldsStep() || Controller::canUndo();
}

bool GalenaController::canRedo()
{
    return ! learnHoldsStep() && Controller::canRedo();
}

void GalenaController::tickLearn()
{
    if (! learning)
        return;

    auto& input = parameter (params::input);
    // A preset, A/B or the host moved Input: it is theirs now, and Learn stops.
    if (! juce::exactlyEqual (input.getValue(), learnValue))
    {
        stopLearn();
        return;
    }

    const auto target = params::inputForPeak (processor.learnPeak());
    if (! target.has_value() || std::abs (input.convertFrom0to1 (input.getValue()) - *target) < 0.5f * params::dbStep)
        return;

    input.setValueNotifyingHost (input.convertTo0to1 (*target));
    learnValue = input.getValue();
    learnWrote = true;
}

juce::ValueTree GalenaController::ui() const
{
    return processor.getUiState();
}

float GalenaController::getScopeWindow() const
{
    const auto stored = ui().getProperty (uistate::scopeWindow, defaultScopeWindow);
    const auto seconds = (float) stored;
    // A value that is not a number (a damaged session) reads as the default.
    return std::isfinite (seconds) && seconds > 0.0f ? juce::jlimit (minScopeWindow, maxScopeWindow, seconds) : defaultScopeWindow;
}

void GalenaController::setScopeWindow (float seconds)
{
    ui().setProperty (uistate::scopeWindow, juce::jlimit (minScopeWindow, maxScopeWindow, seconds), nullptr);
    notifyUiChanged();
}

} // namespace galena::ui
