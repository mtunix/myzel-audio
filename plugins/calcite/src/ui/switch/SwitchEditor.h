#pragma once

#include "common/ui/workbench/Bindings.h"
#include "common/ui/workbench/Dialog.h"
#include "common/ui/workbench/WorkbenchLook.h"
#include "dsp/link/SwitchEndpoint.h"
#include "ui/switch/SwitchController.h"
#include "ui/switch/SwitchParts.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace calcite
{

class SwitchProcessor;

/**
    Calcite Switch's editor (src/ui/DESIGN.md): Listen as two panels, Mix and Reference, each with its
    loudness; under them the Reference drop-down, Match with the difference, Trim; the status line.
    Free resizing from 420 × 240; the window size and the theme are the user's settings, never the session's.
*/
class SwitchEditor final : public juce::AudioProcessorEditor,
                           public ui::wb::HelpHost,
                           private juce::ChangeListener,
                           private juce::DarkModeSettingListener,
                           private juce::Timer
{
public:
    explicit SwitchEditor (SwitchProcessor&);
    ~SwitchEditor() override;

    struct Layout
    {
        juce::Rectangle<int> header, mix, reference, controls, tapTitle, tap, matchTitle, matchValue, matchNote, trimTitle, trim,
            status, placement;
        juce::Rectangle<float> dividers[2];
    };

    const Layout& getLayout() const noexcept { return layout; }

    static constexpr int minWidth = 420, minHeight = 240, maxWidth = 1260, maxHeight = 720;
    static constexpr int headerHeight = 36, controlsHeight = 74, statusHeight = 26;
    static constexpr ui::WindowSize windowSizes[] { { "S", 420, 240 }, { "M", 560, 320 }, { "L", 700, 400 } };
    static constexpr int masterBusItem = 1, anyTrackItem = 2;   // the Placement menu

    /** One frame of the frame clock (vblank; the snapshot tool drives it directly). */
    void animateFrame (double timeSeconds);

    ui::SwitchController& getController() noexcept { return controller; }
    ui::MiniHeader& getHeader() noexcept { return header; }
    ui::ListenPanel& getMixPanel() noexcept { return mixPanel; }
    ui::ListenPanel& getReferencePanel() noexcept { return referencePanel; }
    ui::ReferenceButton& getReferenceButton() noexcept { return referenceButton; }
    ui::wb::Switch& getMatchSwitch() noexcept { return matchSwitch; }
    ui::wb::ValueField& getTrim() noexcept { return trim; }
    ui::LinkStatusLine& getStatusLine() noexcept { return statusLine; }
    ui::PlacementButton& getPlacementButton() noexcept { return placementButton; }
    ui::wb::Dialog& getDialog() noexcept { return dialog; }

    /** The match figure as drawn ("−4.3 dB"), and whether it is drawn as applied. */
    const juce::String& matchText() const noexcept { return shownMatch; }
    bool matchShownApplied() const noexcept { return shownMatchOn; }

    // The menus, and what choosing an item does (the self-test calls both).
    juce::PopupMenu referenceMenu() const;
    void performReferenceItem (int itemId);
    juce::PopupMenu settingsMenu() const;
    void performSettingsItem (int itemId);
    juce::PopupMenu placementMenu() const;
    void performPlacementItem (int itemId);

    /** The Taps as the menu lists them (re-read four times a second). */
    const std::vector<link::TapInfo>& listedTaps() const noexcept { return taps; }
    void refreshTaps();

    void setWindowSize (int width, int height);

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isKeyDown) override;

    // HelpHost
    void showHelp (const juce::Component*, const ui::wb::HelpText&, bool fromFocus) override;
    void hideHelp (const juce::Component*, bool fromFocus) override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void darkModeSettingChanged() override;
    void timerCallback() override;

    void applyTheme();
    void followTheme (double dt);
    void takeKeys();
    void chooseTap (std::uint64_t linkId);
    void computeLayout();
    void setListen (bool reference);
    void updateStatus();
    void updatePlacement();
    void showMenu (juce::Component& target, juce::PopupMenu, std::function<void (int)>);
    void openHelp();
    juce::String chosenTapName() const;

    SwitchProcessor& processor;
    ui::wb::WorkbenchLook look;     // declared first: outlives every child
    ui::KitHost host;
    ui::SwitchController controller;

    ui::MiniHeader header { "Switch", true };
    ui::ListenPanel mixPanel { "Mix", "after your chain" };
    ui::ListenPanel referencePanel { "Reference", "as it is, no chain" };
    ui::ReferenceButton referenceButton;
    ui::wb::Switch matchSwitch { "Match" };
    ui::wb::ParameterBinding trimBinding;
    ui::wb::ValueField trim;
    ui::LinkStatusLine statusLine;
    ui::PlacementButton placementButton;
    ui::wb::Dialog dialog;

    juce::SharedResourcePointer<ui::ThemeEvents> themeEvents;
    juce::SharedResourcePointer<ui::wb::Fonts> fonts;
    Layout layout;

    std::vector<link::TapInfo> taps;
    double tapsAge = 1.0, themeAge = 0.0;
    bool spaceDown = false;
    juce::String shownMatch;
    bool shownMatchOn = true;

    juce::VBlankAttachment vblank;
    double lastFrameTime = -1.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SwitchEditor)
};

} // namespace calcite
