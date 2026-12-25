#pragma once

#include "common/ui/EditorController.h"
#include "plugin/Parameters.h"
#include "ui/CurveModel.h"
#include "ui/FactoryPresets.h"
#include "ui/SpectrumAnalyser.h"
#include "ui/Theme.h"

namespace viridian
{
class ViridianProcessor;
}

namespace viridian::ui
{

/** What decides the slot controls' meaning: every legend, scale and tip follows these. */
struct Meanings
{
    Model model = Model::inductor;
    bool alt = false;

    bool operator== (const Meanings&) const = default;
};

/**
    The editor's model, shared by both views: presets, A/B, the response curve, the analyser and
    its settings. It outlives the views. Message thread only.
*/
class PanelController : public EditorController
{
public:
    explicit PanelController (ViridianProcessor& processor);
    ~PanelController() override;

    ViridianProcessor& getProcessor() noexcept { return processor; }

    Meanings readMeanings() const;

    /** A slot parameter: the knob position, 0 ... 1. */
    juce::RangedAudioParameter& parameter (Control c) const { return EditorController::parameter (params::controlId (c)); }
    using EditorController::parameter;

    /** A slot control's read-out on the model in use: "110 Hz", "+4 dB", "Off". */
    juce::String controlText (Control) const;

    /** Follows the parameters: the sum at once, then one slot curve per call. True when a curve changed. */
    bool updateCurve();
    const CurveModel& getCurve() const noexcept { return curve; }

    enum class AnalyserMode { off = 0, post, prePost };

    /** UI state, not sound: saved with the session, in no preset, not undoable. */
    AnalyserMode getAnalyserMode() const;
    void setAnalyserMode (AnalyserMode);
    AnalyserSpeed getAnalyserSpeed() const;
    void setAnalyserSpeed (AnalyserSpeed);

    /** Advances the spectra; true when they moved. */
    bool updateAnalyser (float dt);
    const SpectrumAnalyser& getAnalyser() const noexcept { return analyser; }

    /** The loudest recent input peak where it meets the circuit, in dBu (0 dBFS = +18 dBu, plus Drive). */
    static float circuitLevelDbu (float inputPeak, float driveDb) noexcept;

private:
    ViridianProcessor& processor;
    CurveModel curve;
    SpectrumAnalyser analyser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PanelController)
};

} // namespace viridian::ui
