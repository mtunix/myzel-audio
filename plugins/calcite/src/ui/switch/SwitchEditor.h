#pragma once

#include "common/ui/workbench/Bindings.h"
#include "common/ui/workbench/Dialog.h"
#include "common/ui/workbench/EditorShell.h"
#include "dsp/link/SwitchEndpoint.h"
#include "switch/SwitchProcessor.h"
#include "ui/switch/SwitchController.h"
#include "ui/switch/SwitchParts.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <memory>

namespace calcite
{

/**
    Calcite Switch's editor (src/ui/DESIGN.md): Listen as panels, Mix and the reference slots (three, and
    one more for each Tap beyond), each with its loudness; under the slots their match figures and Trims,
    under Mix the Match switch; the status line. Free resizing from 420 × 240 with three slots, each more
    slot one panel wider, on the kit's EditorShell (its size under the name "switch", without the extra slots).
*/
class SwitchEditor final : public ui::wb::EditorShell
{
public:
    explicit SwitchEditor (SwitchProcessor&);
    ~SwitchEditor() override;

    static constexpr int numReferences = SwitchProcessor::numReferences;

    struct Layout
    {
        juce::Rectangle<int> header, mix, controls, matchTitle, trimTitle, status, placement;
        juce::Rectangle<int> references[numReferences], matchValues[numReferences], trims[numReferences];
    };

    const Layout& getLayout() const noexcept { return layout; }

    static constexpr int minWidth = 420, minHeight = 240, maxWidth = 1260, maxHeight = 720;
    static constexpr int headerHeight = 36, controlsHeight = 74, statusHeight = 26;
    static constexpr ui::wb::WindowSize windowSizes[] { { "S", 420, 240 }, { "M", 560, 320 }, { "L", 700, 400 } };
    static constexpr int masterBusItem = 1, anyTrackItem = 2;   // the Placement menu
    static constexpr int emptyItem = 1000;                      // a slot's menu: no Tap

    /** One frame of the frame clock (vblank; the snapshot tool drives it directly). */
    void animateFrame (double timeSeconds);

    ui::SwitchController& getController() noexcept { return controller; }
    ui::MiniHeader& getHeader() noexcept { return header; }
    ui::ListenPanel& getMixPanel() noexcept { return mixPanel; }
    ui::ListenPanel& getReferencePanel (int k) noexcept { return *referencePanels[(size_t) k]; }
    /** The slots shown: the processor's, as of the last frame. */
    int shownReferences() const noexcept { return shown; }
    ui::wb::Switch& getMatchSwitch() noexcept { return matchSwitch; }
    ui::wb::ValueField& getTrim (int k) noexcept { return *trims[(size_t) k]; }
    ui::LinkStatusLine& getStatusLine() noexcept { return statusLine; }
    ui::PlacementButton& getPlacementButton() noexcept { return placementButton; }
    ui::wb::Dialog& getDialog() noexcept { return dialog; }

    /** A slot's match figure as drawn ("−4.3 dB"), and whether the figures are drawn as applied. */
    const juce::String& matchText (int k) const noexcept { return shownMatch[(size_t) k]; }
    bool matchShownApplied() const noexcept { return shownMatchOn; }
    /** The match figures' size: the widest, "−24.0 dB", across a slot's column, 12 to 17 px. */
    float matchFontSize() const;

    // The menus, and what choosing an item does (the self-test calls both).
    juce::PopupMenu referenceMenu (int k) const;
    void performReferenceItem (int k, int itemId);
    juce::PopupMenu placementMenu() const;
    void performPlacementItem (int itemId);

    /** The Taps as the menu lists them (re-read four times a second). */
    const std::vector<link::TapInfo>& listedTaps() const noexcept { return taps; }
    void refreshTaps();

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isKeyDown) override;

private:
    void helpShown (const juce::Component*, const ui::wb::HelpText&, bool fromFocus) override;
    void helpHidden (const juce::Component*, bool fromFocus) override;
    float helpLinger() const override { return 0.8f; }
    bool keepsHelp() const override;
    bool overManualLink (juce::Point<int>) const;
    void openHelp() override;
    bool dismiss() override;
    int extraWidth (int baseWidth) const override;

    void takeKeys();
    void chooseTap (int k, std::uint64_t linkId);
    void computeLayout();
    void listenTo (int choice);   // 0 Mix, 1 … numReferences a slot
    int listening() const;
    void updateStatus();
    void updatePlacement();
    juce::String tapName (int k) const;

    SwitchProcessor& processor;
    ui::KitHost host;
    ui::SwitchController controller;

    ui::MiniHeader header { "Switch", true };
    ui::ListenPanel mixPanel { "Mix", false };
    std::array<std::unique_ptr<ui::ListenPanel>, numReferences> referencePanels;
    ui::wb::Switch matchSwitch { "Match" };
    std::array<std::unique_ptr<ui::wb::ParameterBinding>, numReferences> trimBindings;
    std::array<std::unique_ptr<ui::wb::ValueField>, numReferences> trims;
    ui::LinkStatusLine statusLine;
    ui::PlacementButton placementButton;
    ui::wb::Dialog dialog;

    juce::SharedResourcePointer<ui::wb::Fonts> fonts;
    Layout layout;

    std::vector<link::TapInfo> taps;
    double tapsAge = 1.0;
    std::array<juce::String, numReferences> shownMatch;
    bool shownMatchOn = true;
    int heldArrow = 0;            // an arrow held down steps once
    int shown = SwitchProcessor::defaultShownReferences;

    juce::VBlankAttachment vblank;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SwitchEditor)
};

} // namespace calcite
