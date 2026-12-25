#include "ui/BasaltController.h"

#include "dsp/chain/Engines.h"
#include "plugin/PluginProcessor.h"
#include "ui/UiState.h"

namespace basalt::ui
{

BasaltController::BasaltController (BasaltProcessor& p)
    : Controller (p, p.getPresets()),
      processor (p)
{
}

HelpText BasaltController::help (const juce::String& id) const
{
    const auto own = helpFor (id);
    return own.title.isNotEmpty() ? own : Controller::help (id);
}

float BasaltController::step (const juce::String& id) const
{
    using namespace params;

    // A round step in the parameter's unit.
    if (id == threshold)                    return 0.5f / -thresholdMinDb;
    if (id == knee)                         return 0.5f / kneeMaxDb;
    if (id == range)                        return 0.5f / rangeMaxDb;
    if (id == floor)                        return 1.0f / (floorMaxDb - floorMinDb);
    if (id == gain || id == output)         return 0.1f / (2.0f * gainRangeDb);
    if (id == drive)                        return 0.5f / driveMaxDb;
    if (id == target)                       return 0.5f / (targetMaxDb - targetMinDb);
    if (id == mix || id == link)            return 0.01f;
    if (id == lookahead)                    return 0.1f / lookaheadMaxMs;
    if (id == keyBellGain)                  return 0.5f / (2.0f * keyBellRangeDb);
    if (id == keyBellFreq)                  return 1.0f / (12.0f * std::log2 (keyBellMaxHz / keyBellMinHz));    // 1/12 octave
    return Controller::step (id);
}

juce::ValueTree BasaltController::ui() const
{
    return processor.getUiState();
}

int BasaltController::modelChoice() const
{
    return juce::jlimit (0, numModels - 1, choice (params::model));
}

Model BasaltController::model() const
{
    return runningModel ((Model) modelChoice());
}

VcaDetector BasaltController::vcaDetector() const
{
    return (VcaDetector) juce::jlimit (0, numVcaDetectors - 1, choice (params::vcaDetector));
}

CharacterMode BasaltController::character() const
{
    return (CharacterMode) juce::jlimit (0, numCharacterModes - 1, choice (params::character));
}

Listen BasaltController::listen() const
{
    return (Listen) juce::jlimit (0, numListenModes - 1, choice (params::listen));
}

LatencyMode BasaltController::latency() const
{
    return processor.getLatencyMode();
}

bool BasaltController::bypassed() const
{
    return flag (params::bypass);
}

bool BasaltController::keyDiffers() const
{
    const auto s = processor.readSettings();
    return (s.key == KeySource::external && processor.hasSideChain()) || s.keyEq.highPass || s.keyEq.lowPass || ! juce::exactlyEqual (s.keyEq.bellDb, 0.0);
}

dynamics::ModelParams BasaltController::modelParams() const
{
    return dsp::BasaltChain::paramsFor (processor.readSettings());
}

dynamics::ModelParams BasaltController::modelParams (float ratio) const
{
    auto s = processor.readSettings();
    s.inverseRatio = params::inverseRatio (ratio);
    return dsp::BasaltChain::paramsFor (s);
}

int BasaltController::engine() const
{
    return static_cast<int> (dsp::engineFor (model(), vcaDetector()));
}

const dynamics::DynamicsModel& BasaltController::currentModel() const
{
    if (const auto which = engine(); shownModel == nullptr || which != shownEngine)
    {
        shownModel = dsp::makeEngine (static_cast<dsp::Engine> (which));
        shownModel->prepare (48000.0);
        shownEngine = which;
    }
    return *shownModel;
}

juce::String BasaltController::latencyMs (double sampleRate)
{
    // Before the host prepares, the likeliest rate.
    const auto rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    return juce::String (1000.0 * dsp::BasaltChain::latencySamples (LatencyMode::normal, rate) / rate, 1) + " ms";
}

juce::String BasaltController::latencyText() const
{
    return latency() == LatencyMode::live ? juce::String ("Live") : latencyMs (processor.getSampleRate());
}

juce::String BasaltController::modeSummary() const
{
    const juce::String dot (juce::CharPointer_UTF8 (" \xc2\xb7 "));

    auto s = params::modelNames()[static_cast<int> (model())];
    if (readsVcaDetector (model()) && vcaDetector() == VcaDetector::rms)
        s << " RMS";
    if (! isOffered ((Model) modelChoice()))
        s << " (" << params::modelNames()[modelChoice()] << " is not in this version)";

    s << dot << params::stereoModeNames()[juce::jlimit (0, numStereoModes - 1, choice (params::stereo))];
    s << dot << (latency() == LatencyMode::live ? juce::String ("Live, no look-ahead")
                      : "look-ahead " + juce::String (plain (params::lookahead), 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " ms");
    if (choice (params::key) == static_cast<int> (KeySource::external))
        s << dot << (processor.hasSideChain() ? "side-chain key" : "side chain is off");
    if (character() != CharacterMode::off)
        s << dot << params::characterNames()[static_cast<int> (character())];
    return s;
}

void BasaltController::setLatency (LatencyMode mode)
{
    processor.setLatencyMode (mode);
    notifyUiChanged();
}

float BasaltController::getZoom() const
{
    const auto stored = (float) ui().getProperty (uistate::timelineZoom, 6.0f);
    return std::isfinite (stored) ? juce::jlimit (2.0f, 10.0f, stored) : 6.0f;
}

void BasaltController::setZoom (float seconds)
{
    ui().setProperty (uistate::timelineZoom, juce::jlimit (2.0f, 10.0f, seconds), nullptr);
    notifyUiChanged();
}

bool BasaltController::isLevelsShown() const { return (bool) ui().getProperty (uistate::levelsShown, true); }
bool BasaltController::isKeyEqShown() const { return (bool) ui().getProperty (uistate::keyEqShown, false); }
bool BasaltController::isAdvancedOpen() const { return (bool) ui().getProperty (uistate::advancedOpen, false); }

void BasaltController::setLevelsShown (bool shown)
{
    ui().setProperty (uistate::levelsShown, shown, nullptr);
    notifyUiChanged();
}

void BasaltController::setKeyEqShown (bool shown)
{
    ui().setProperty (uistate::keyEqShown, shown, nullptr);
    notifyUiChanged();
}

void BasaltController::setAdvancedOpen (bool open)
{
    ui().setProperty (uistate::advancedOpen, open, nullptr);
    notifyUiChanged();
}

} // namespace basalt::ui
