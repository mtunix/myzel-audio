#include "ui/PanelController.h"

#include "plugin/PluginProcessor.h"
#include "ui/UiState.h"

namespace viridian::ui
{

PanelController::PanelController (ViridianProcessor& p)
    : EditorController (p, p.getPresets()),
      processor (p)
{
    processor.getAnalyserFeed().addReader();
    updateCurve();
}

PanelController::~PanelController()
{
    processor.getAnalyserFeed().removeReader();
}

Meanings PanelController::readMeanings() const
{
    return { static_cast<Model> (juce::jlimit (0, numModels - 1, choice (params::model))), flag (params::alt) };
}

juce::String PanelController::controlText (Control c) const
{
    const auto m = readMeanings();
    return params::controlText (m.model, m.alt, c, parameter (c).getValue());
}

bool PanelController::updateCurve()
{
    const auto m = readMeanings();
    CurveState s;
    s.model = m.model;
    s.alt = m.alt && info (m.model).alt.active;
    s.eqIn = flag (params::eqIn);
    s.tolerance = (double) parameter (params::tolerance).getValue();
    s.sampleRate = processor.getSampleRate() > 0.0 ? processor.getSampleRate() : 48000.0;
    for (int i = 0; i < numControls; ++i)
        s.positions[(size_t) i] = parameter (static_cast<Control> (i)).getValue();

    const auto sumChanged = curve.setState (s);
    return curve.step() || sumChanged;
}

PanelController::AnalyserMode PanelController::getAnalyserMode() const
{
    const int mode = processor.getUiState().getProperty (uistate::analyserMode, (int) AnalyserMode::post);
    return static_cast<AnalyserMode> (juce::jlimit (0, 2, mode));
}

void PanelController::setAnalyserMode (AnalyserMode mode)
{
    processor.getUiState().setProperty (uistate::analyserMode, (int) mode, nullptr);
}

AnalyserSpeed PanelController::getAnalyserSpeed() const
{
    const int speed = processor.getUiState().getProperty (uistate::analyserSpeed, (int) AnalyserSpeed::medium);
    return static_cast<AnalyserSpeed> (juce::jlimit (0, 2, speed));
}

void PanelController::setAnalyserSpeed (AnalyserSpeed speed)
{
    processor.getUiState().setProperty (uistate::analyserSpeed, (int) speed, nullptr);
}

bool PanelController::updateAnalyser (float dt)
{
    const auto mode = getAnalyserMode();
    return analyser.update (processor.getAnalyserFeed(), processor.getSampleRate(), dt, getAnalyserSpeed(),
                            mode == AnalyserMode::prePost, mode != AnalyserMode::off);
}

float PanelController::circuitLevelDbu (float inputPeak, float driveDb) noexcept
{
    return juce::Decibels::gainToDecibels (inputPeak, -120.0f) + 18.0f + driveDb;
}

} // namespace viridian::ui
