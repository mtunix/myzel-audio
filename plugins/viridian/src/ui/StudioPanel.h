#pragma once

#include "common/ui/EditorView.h"
#include "common/ui/StudioControls.h"
#include "common/ui/StudioMeters.h"
#include "ui/CurveDisplay.h"
#include "ui/ModelRow.h"
#include "ui/PanelController.h"
#include "ui/StudioTheme.h"

#include <array>

namespace viridian::ui
{

/**
    The studio view: every control visible with its exact value. The models with their taglines, Alt,
    EQ In and Stereo on the left; the large curve with draggable nodes; one card per slot below;
    meters, Drive, Output, Tolerance and Noise on the right. Same parameters as the panel.
*/
class StudioPanel final : public EditorView
{
public:
    explicit StudioPanel (PanelController& controller);
    ~StudioPanel() override;

    ViewMode getMode() const noexcept override { return ViewMode::studio; }
    int getBaseHeight() const noexcept override { return metrics::baseHeight; }
    void animateFrame (float dt) override;

    // Test hooks for the snapshot tool.
    StudioSlider* findSlider (const juce::String& parameterId) const;
    CurveDisplay& getGraph() noexcept { return graph; }
    StudioMeters& getMeters() noexcept { return meters; }
    ModelRow& getModelRow (Model m) noexcept { return *modelRows[(size_t) m]; }
    StudioToggle& getAltKey() noexcept { return altKey; }
    StudioToggle& getEqInKey() noexcept { return eqInKey; }
    StudioToggle& getAutoGainKey() noexcept { return autoGainKey; }
    StudioToggle& getShapeKey (Slot s) noexcept { return s == Slot::low ? lowShapeKey : highShapeKey; }
    StudioToggle& getStereoKey (StereoMode m) noexcept { return *stereoKeys[(size_t) m]; }
    StudioToggle& getAnalyserModeKey (PanelController::AnalyserMode m) noexcept { return *modeKeys[(size_t) m]; }

    void paint (juce::Graphics& g) override;

private:
    StudioSlider& addSlider (const char* id, const juce::String& label, juce::Rectangle<float> bounds, const Tip& tip);
    void addToggle (StudioToggle&, const char* id, juce::Rectangle<float> bounds);
    void buildControls();
    void updateMeanings();
    void refreshAnalyserKeys();

    PanelController& controller;

    std::vector<std::unique_ptr<StudioSlider>> sliders;
    std::array<StudioSlider*, (size_t) numControls> slotSliders {};
    std::array<std::unique_ptr<ModelRow>, (size_t) numModels> modelRows;
    std::array<std::unique_ptr<StudioToggle>, (size_t) numStereoModes> stereoKeys;
    std::array<std::unique_ptr<StudioToggle>, 3> modeKeys, speedKeys;
    std::unique_ptr<juce::ParameterAttachment> modelAttachment, stereoAttachment;

    StudioToggle altKey { "", StudioToggle::Style::toggleSwitch };
    StudioToggle eqInKey { "", StudioToggle::Style::toggleSwitch };
    StudioToggle autoGainKey { "", StudioToggle::Style::toggleSwitch };
    StudioToggle lowShapeKey { "BELL", StudioToggle::Style::chip };
    StudioToggle highShapeKey { "BELL", StudioToggle::Style::chip };
    std::vector<std::unique_ptr<juce::ButtonParameterAttachment>> buttonAttachments;

    CurveDisplay graph;
    StudioMeters meters;
    juce::SharedResourcePointer<Fonts> fonts;

    // The loudest input peak of the last seconds, for Drive's caption.
    float heldPeak = 0.0f;
    juce::String shownCaption;

    Meanings shown;
    bool meaningsShown = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StudioPanel)
};

} // namespace viridian::ui
