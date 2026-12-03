#pragma once

#include "common/ui/EditorController.h"
#include "common/ui/EditorView.h"
#include "ui/FactoryPresets.h"
#include "common/ui/Knob.h"
#include "common/ui/LampButton.h"
#include "ui/NeedleMeter.h"
#include "common/ui/PanelArtwork.h"
#include "common/ui/ValueBubble.h"
#include "ui/MidSideFollower.h"
#include "ui/Theme.h"

#include <array>

namespace umber
{
class UmberProcessor;
}

namespace umber::ui
{

/**
    The whole instrument face at base (100 %) size. The editor scales it with a transform, so
    everything is laid out once on the fixed grid in Theme.h.

    The editor's frame clock drives the lamps and the meter, and each of those repaints only
    its own pixels when something visibly changed.

    In Stereo M/S the centre changes layout: Drive becomes MID beside a SIDE knob (Side Drive).
    Each layout has its own cached panel artwork; a change crossfades from a snapshot of the old
    centre (metrics::legendFadeSeconds).
*/
class MainPanel final : public EditorView
{
public:
    MainPanel (EditorController& controller, UmberProcessor& processor);

    ViewMode getMode() const noexcept override { return ViewMode::panel; }
    int getBaseHeight() const noexcept override { return metrics::baseHeight; }
    void animateFrame (float dt) override;
    void sessionRestored() override { applyUiState(); }
    std::optional<MixLockPlacement> getMixLockPlacement() const override { return mixLock; }

    // Test hooks for the snapshot tool.
    Knob* findKnob (const juce::String& parameterId) const;
    NeedleMeter& getMeter() noexcept { return meter; }
    LampButton& getSlamKey() noexcept { return slamKey; }
    bool isShowingMidSide() const noexcept { return showingMidSide; }
    bool isCrossfading() const noexcept { return fadeImage.isValid(); }
    bool isHiddenLayoutCached() const noexcept { return (showingMidSide ? panelLayer : midSidePanelLayer).isValid(); }

    void paint (juce::Graphics& g) override;
    void paintOverChildren (juce::Graphics& g) override;
    void resized() override;

private:
    void applyUiState();
    void buildControls();
    void updateDimming();
    void showCentre (bool midSide, bool crossfade);

    EditorController& controller;
    UmberProcessor& processor;

    ValueBubble bubble;
    NeedleMeter meter;
    std::optional<MixLockPlacement> mixLock;

    std::vector<std::unique_ptr<Knob>> knobs;
    Knob* driveKnob = nullptr;
    Knob* sideDriveKnob = nullptr;
    KnobStyle driveStyle, midStyle;

    std::array<std::unique_ptr<LampButton>, 5> modelKeys;
    std::unique_ptr<juce::ParameterAttachment> modelAttachment;
    LampButton slamKey { "SLAM", LampButton::Shape::wide, LampButton::Role::toggle };
    LampButton weightKey { "WEIGHT", LampButton::Shape::square, LampButton::Role::toggle };
    LampButton autoKey { "AUTO", LampButton::Shape::square, LampButton::Role::toggle };
    LampButton deltaKey { "DELTA", LampButton::Shape::square, LampButton::Role::toggle };
    std::vector<std::unique_ptr<juce::ButtonParameterAttachment>> buttonAttachments;

    PanelArtworkSpec artwork, midSideArtwork;
    drawing::CachedLayer panelLayer, midSidePanelLayer;
    juce::SharedResourcePointer<Fonts> fonts;

    MidSideFollower midSide;
    bool showingMidSide = false;
    juce::Image fadeImage;   // the old centre, at fadeScale, fading out over the new one
    float fadeScale = 1.0f, fadeProgress = 1.0f, lastPhysicalScale = 1.0f;

    int framesSinceDimming = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainPanel)
};

} // namespace umber::ui
