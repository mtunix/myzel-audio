#pragma once

#include "ui/AdvancedDrawer.h"
#include "common/ui/EditorView.h"
#include "common/ui/Knob.h"
#include "ui/KnobScale.h"
#include "common/ui/LampButton.h"
#include "common/ui/PanelArtwork.h"
#include "common/ui/ReductionStrip.h"
#include "ui/PanelController.h"
#include "ui/TailDisplay.h"
#include "common/ui/ValueBubble.h"
#include "ui/Theme.h"

#include <array>

namespace cerulean
{
class CeruleanProcessor;
}

namespace cerulean::ui
{

/**
    The panel view: the whole instrument face at base (100 %) size. The editor scales it with a transform, so
    everything is laid out once on the fixed grid in Theme.h.

    The editor's frame clock drives the lamps, the legend crossfades, the tail display and the
    Advanced drawer, and each of those repaints only its own pixels when something visibly
    changed. Each frame also follows the parameters that change what a control means
    (Algorithm relabels Param A/B; Pre-delay Sync and Echo Sync turn knobs into note values;
    Freeze Mode makes Freeze momentary), by polling the PanelController.
*/
class MainPanel final : public EditorView
{
public:
    explicit MainPanel (PanelController& controller);

    ViewMode getMode() const noexcept override { return ViewMode::panel; }
    void animateFrame (float dt) override;
    void sessionRestored() override { applyUiState(); }
    std::optional<MixLockPlacement> getMixLockPlacement() const override { return mixLock; }

    void setAdvancedOpen (bool shouldBeOpen);
    int getBaseHeight() const noexcept override;
    bool isAdvancedOpen() const noexcept { return drawer.isOpen(); }

    // Test hooks for the snapshot tool.
    Knob* findKnob (const juce::String& parameterId) const;
    LampButton& getFreezeKey() noexcept { return freezeKey; }
    LampButton& getDuckKey() noexcept { return duckKey; }
    LampButton& getWetKey() noexcept { return wetKey; }
    ReductionStrip& getDuckStrip() noexcept { return duckStrip; }
    AdvancedTab& getAdvancedTab() noexcept { return advancedTab; }
    LampButton& getSyncKey (bool echo) noexcept { return echo ? echoSyncKey : preSyncKey; }
    LampButton& getAlgorithmKey (int index) noexcept { return *algorithmKeys[(size_t) index]; }
    TailDisplay& getTail() noexcept { return tail; }
    AdvancedDrawer& getDrawer() noexcept { return drawer; }
    PresetManager& getPresets() noexcept { return controller.getPresets(); }
    AbCompare& getAb() noexcept { return controller.getAb(); }

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    void applyUiState();
    void buildControls();
    void updateMeanings (bool animate);

    PanelController& controller;
    CeruleanProcessor& processor;

    ValueBubble bubble;
    TailDisplay tail;

    std::vector<std::unique_ptr<Knob>> knobs;
    Knob* preDelayKnob = nullptr;
    Knob* paramAKnob = nullptr;
    Knob* paramBKnob = nullptr;
    KnobScale preDelayScale, paramAScale, paramBScale;
    std::optional<MixLockPlacement> mixLock;

    std::array<std::unique_ptr<LampButton>, 10> algorithmKeys;
    std::unique_ptr<juce::ParameterAttachment> algorithmAttachment;
    LampButton freezeKey { "FREEZE", LampButton::Shape::wide, LampButton::Role::toggle };
    std::unique_ptr<juce::ParameterAttachment> freezeAttachment;
    LampButton duckKey { "DUCK", LampButton::Shape::square, LampButton::Role::toggle };
    LampButton wetKey { "WET", LampButton::Shape::square, LampButton::Role::toggle };
    ReductionStrip duckStrip;
    LampButton preSyncKey { "SYNC", LampButton::Shape::compact, LampButton::Role::toggle };
    LampButton echoSyncKey { "SYNC", LampButton::Shape::compact, LampButton::Role::toggle };
    std::unique_ptr<juce::ParameterAttachment> preSyncAttachment;
    AdvancedTab advancedTab;
    std::vector<std::unique_ptr<juce::ButtonParameterAttachment>> buttonAttachments;

    AdvancedDrawer drawer;

    PanelArtworkSpec artwork;
    drawing::CachedLayer panelLayer;
    juce::SharedResourcePointer<Fonts> fonts;

    // What the meaning-changing controls currently show.
    Meanings shown;
    bool meaningsShown = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainPanel)
};

} // namespace cerulean::ui
