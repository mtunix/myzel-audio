#pragma once

#include "common/ui/EditorView.h"
#include "common/ui/Knob.h"
#include "common/ui/LampButton.h"
#include "common/ui/PanelArtwork.h"
#include "common/ui/ValueBubble.h"
#include "ui/AdvancedDrawer.h"
#include "ui/CurveDisplay.h"
#include "ui/KnobScale.h"
#include "ui/PanelController.h"
#include "ui/Theme.h"

#include <array>

namespace viridian::ui
{

/**
    The panel view: the whole instrument face at base size, laid out on the grid in Theme.h.

    Each frame follows Model and Alt, which decide what every slot knob means: legends and scales
    crossfade, a control the model lacks dims and stops taking the mouse, and no knob ever moves.
*/
class MainPanel final : public EditorView
{
public:
    explicit MainPanel (PanelController& controller);

    ViewMode getMode() const noexcept override { return ViewMode::panel; }
    void animateFrame (float dt) override;
    void sessionRestored() override { applyUiState(); }

    void setAdvancedOpen (bool shouldBeOpen);
    int getBaseHeight() const noexcept override;
    bool isAdvancedOpen() const noexcept { return drawer.isOpen(); }

    // Test hooks for the snapshot tool.
    Knob* findKnob (const juce::String& parameterId) const;
    LampButton& getModelKey (Model m) noexcept { return *modelKeys[(size_t) m]; }
    LampButton& getAltKey() noexcept { return altKey; }
    LampButton& getEqInKey() noexcept { return eqInKey; }
    LampButton& getAutoGainKey() noexcept { return autoGainKey; }
    LampButton& getShapeKey (Slot s) noexcept { return s == Slot::low ? lowShapeKey : highShapeKey; }
    AdvancedTab& getAdvancedTab() noexcept { return advancedTab; }
    CurveDisplay& getCurveDisplay() noexcept { return curve; }
    AdvancedDrawer& getDrawer() noexcept { return drawer; }
    PresetManager& getPresets() noexcept { return controller.getPresets(); }
    AbCompare& getAb() noexcept { return controller.getAb(); }

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    struct SlotKnob
    {
        Control control;
        std::unique_ptr<Knob> knob;
        std::unique_ptr<KnobScale> scale;
    };

    void applyUiState();
    void buildControls();
    void buildArtwork();
    void updateMeanings (bool animate);
    std::array<LampButton*, 5> keys() noexcept { return { &altKey, &eqInKey, &autoGainKey, &lowShapeKey, &highShapeKey }; }

    PanelController& controller;

    ValueBubble bubble;
    CurveDisplay curve;

    std::vector<SlotKnob> slotKnobs;
    std::vector<std::unique_ptr<Knob>> knobs;       // Drive, Stereo, Output

    std::array<std::unique_ptr<LampButton>, (size_t) numModels> modelKeys;
    std::unique_ptr<juce::ParameterAttachment> modelAttachment;
    LampButton altKey { "ALT", LampButton::Shape::square, LampButton::Role::toggle };
    LampButton eqInKey { "EQ IN", LampButton::Shape::square, LampButton::Role::toggle };
    LampButton autoGainKey { "AUTO GAIN", LampButton::Shape::compact, LampButton::Role::toggle };
    LampButton lowShapeKey { "BELL", LampButton::Shape::compact, LampButton::Role::toggle };
    LampButton highShapeKey { "BELL", LampButton::Shape::compact, LampButton::Role::toggle };
    std::vector<std::unique_ptr<juce::ButtonParameterAttachment>> buttonAttachments;

    AdvancedTab advancedTab;
    AdvancedDrawer drawer;

    PanelArtworkSpec artwork;
    drawing::CachedLayer panelLayer;
    juce::SharedResourcePointer<Fonts> fonts;

    Meanings shown;
    bool meaningsShown = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainPanel)
};

} // namespace viridian::ui
