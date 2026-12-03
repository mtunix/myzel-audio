#pragma once

#include "common/ui/EditorController.h"
#include "common/ui/EditorView.h"
#include "common/ui/StudioControls.h"
#include "common/ui/StudioMeters.h"
#include "ui/MidSideFollower.h"
#include "ui/StudioLayout.h"
#include "ui/Theme.h"

#include <array>

namespace umber
{
class UmberProcessor;
}

namespace umber::ui
{

/**
    The studio view: every control on one flat screen, with exact values, typed entry and
    meters. Same parameters, presets and header as the panel.

    Cards: Circuit (the five circuits), Listen (Auto, Delta), Drive (Drive, Slam, Bias, Emphasis
    and a note on the circuit), Input (Stereo, Low Cut with Weight), Tone (High Cut, Tone) and
    Output (meters, Mix, Output). In Stereo M/S the Drive card's headline splits into MID and
    SIDE (Side Drive). See src/ui/DESIGN.md.
*/
class StudioPanel final : public EditorView
{
public:
    StudioPanel (EditorController& controller, UmberProcessor& processor);

    ViewMode getMode() const noexcept override { return ViewMode::studio; }
    int getBaseHeight() const noexcept override { return metrics::baseHeight; }
    void animateFrame (float dt) override;
    std::optional<MixLockPlacement> getMixLockPlacement() const override { return mixLock; }

    // Test hooks.
    StudioSlider* findSlider (const juce::String& parameterId) const;
    StudioToggle* findToggle (const juce::String& parameterId) noexcept;
    SelectorRow& getCircuitRow (int index) noexcept { return *circuitRows[(size_t) index]; }
    StudioMeters& getMeters() noexcept { return meters; }
    bool isShowingMidSide() const noexcept { return showingMidSide; }

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    void buildControls();
    StudioSlider& addSlider (const char* parameterId, const juce::String& label, juce::Rectangle<float> bounds, const juce::String& tip);
    StudioToggle& addToggle (StudioToggle& toggle, const char* parameterId, juce::Rectangle<float> bounds, const juce::String& tip);
    void renderBackground (juce::Graphics& g, juce::Rectangle<float> area) const;
    void updateDimming();
    void showHead (bool midSide);

    EditorController& controller;
    UmberProcessor& processor;

    StudioMeters meters;
    std::optional<MixLockPlacement> mixLock;

    std::array<std::unique_ptr<SelectorRow>, 5> circuitRows;
    std::unique_ptr<juce::ParameterAttachment> circuitAttachment;
    int shownCircuit = 0;

    std::vector<std::unique_ptr<StudioSlider>> sliders;
    StudioSlider* driveSlider = nullptr;
    StudioSlider* sideDriveSlider = nullptr;
    MidSideFollower midSide;
    bool showingMidSide = false;
    StudioToggle slamKey { "SLAM", StudioToggle::Style::block };
    StudioToggle weightKey { "WEIGHT", StudioToggle::Style::chip };
    StudioToggle autoKey { "AUTO", StudioToggle::Style::toggleSwitch };
    StudioToggle deltaKey { "DELTA", StudioToggle::Style::toggleSwitch };
    std::vector<std::pair<juce::String, StudioToggle*>> toggles;
    std::vector<std::unique_ptr<juce::ButtonParameterAttachment>> buttonAttachments;

    drawing::CachedLayer background;
    juce::SharedResourcePointer<Fonts> fonts;

    int framesSinceDimming = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StudioPanel)
};

} // namespace umber::ui
