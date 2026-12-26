#pragma once

#include "common/ui/workbench/Dialog.h"
#include "common/ui/workbench/EditorShell.h"
#include "common/ui/workbench/Header.h"
#include "common/ui/workbench/PresetMenus.h"
#include "common/ui/workbench/StatusLine.h"
#include "plugin/LearnControl.h"
#include "ui/BlocksSidebar.h"
#include "ui/BlocksView.h"
#include "ui/ControlBar.h"
#include "ui/DisplayParts.h"
#include "ui/DisplayToolbar.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace halite
{

class HaliteProcessor;

/**
    Halite's editor: the workbench (src/ui/DESIGN.md). Its own editor on the shared EditorController
    (PLAN.md, Settled 63), not on the shared PluginEditor: its own header and a free layout computed
    from the window's real size, from 720 × 420 with no fixed aspect, on the kit's EditorShell (theme,
    window size, ⚙, keys, session) with the frame clock and an in-editor dialog.
*/
class HaliteEditor final : public ui::EditorShell,
                           private ui::HaliteController::Listener
{
public:
    explicit HaliteEditor (HaliteProcessor&);
    ~HaliteEditor() override;

    /** Every area, computed from the window's size (DESIGN.md, Layout; Breakpoints). */
    struct Layout
    {
        bool compact = false, sidebarDocked = false, sidebarOverlay = false;
        ui::ControlBar::Mode barMode = ui::ControlBar::Mode::wide;
        juce::Rectangle<int> header, toolbar, main, spectrum, meters, sidebar, advanced, controlBar, status, display;
    };

    const Layout& getLayout() const noexcept { return layout; }

    static constexpr int minWidth = 720, minHeight = 420, maxWidth = 3840, maxHeight = 2400;
    static constexpr int dockWidth = 1000;          // narrower: the sidebar collapses, the toggle opens it as an overlay
    static constexpr int compactHeight = 600;       // lower: smaller knobs and rails
    static constexpr int minSpectrum = 120;
    static constexpr int minBlocksSpectrum = 84;    // in Blocks the song view takes more
    static constexpr int defaultWidth = 1200, defaultHeight = 720;

    static constexpr ui::WindowSize windowSizes[] { { "S", 960, 576 }, { "M", 1200, 720 }, { "L", 1440, 864 }, { "XL", 1680, 1008 } };

    /** One frame of the frame clock (called on vblank; the snapshot tool drives it directly). */
    void animateFrame (double timeSeconds);

    ui::HaliteController& getController() noexcept { return *controller; }
    ui::Header& getHeader() noexcept { return header; }
    ui::DisplayToolbar& getToolbar() noexcept { return toolbar; }
    ui::MainView& getMainView() noexcept { return mainView; }
    ui::SpectrumView& getSpectrum() noexcept { return spectrum; }
    ui::MeterStrip& getMeters() noexcept { return meters; }
    ui::DisplayModel& getModel() noexcept { return model; }
    ui::EventsSidebar& getSidebar() noexcept { return sidebar; }
    ui::BlocksModel& getBlocks() noexcept { return blocks; }
    ui::BlocksView& getBlocksView() noexcept { return mainView.getBlocks(); }
    ui::BlocksSidebar& getBlocksSidebar() noexcept { return blocksSidebar; }
    ui::AdvancedRow& getAdvanced() noexcept { return advanced; }
    ui::ControlBar& getControlBar() noexcept { return controlBar; }
    ui::StatusLine& getStatusLine() noexcept { return statusLine; }
    ui::Dialog& getDialog() noexcept { return dialog; }
    ui::PresetMenus& getPresetMenus() noexcept { return presetMenus; }

    // The zoom menu, and what choosing an item does (the self-test calls both).
    juce::PopupMenu zoomMenu() const;
    void performZoomItem (int itemId);

    static constexpr int latencyItem = 100;

    /** The events toggle: the stored choice when the sidebar can dock, a passing overlay when it cannot. */
    void toggleSidebar();
    bool isSidebarShowing() const noexcept { return layout.sidebarDocked || layout.sidebarOverlay; }

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

private:
    void helpShown (const juce::Component*, const ui::HelpText&, bool fromFocus) override;
    void helpHidden (const juce::Component*, bool fromFocus) override;
    float helpLinger() const override { return 0.8f; }
    bool keepsHelp() const override { return statusLine.holdsPointer(); }
    void uiChanged() override;
    void sessionRestored() override;
    void openHelp() override;
    bool dismiss() override;
    void addSettingsSections (juce::PopupMenu&) const override;
    bool performSettingsSection (int itemId) override;
    myzel::workbench::Controller* history() noexcept override { return controller.get(); }

    juce::PopupMenu latencyMenu() const;
    void computeLayout();
    void followLearn();
    void followScan();
    void followMode();

    HaliteProcessor& processor;
    std::unique_ptr<ui::HaliteController> controller;      // outlives the parts
    ui::DisplayModel model;                                 // the parts' one reader of the display feed
    ui::BlocksModel blocks;                                 // the scanned song, its selection and the part in view

    ui::Header header;
    ui::DisplayToolbar toolbar;
    ui::MainView mainView;
    ui::SpectrumView spectrum;
    ui::MeterStrip meters;
    ui::EventsSidebar sidebar;
    ui::BlocksSidebar blocksSidebar;
    ui::AdvancedRow advanced;
    ui::ControlBar controlBar;
    ui::StatusLine statusLine;
    ui::Dialog dialog;
    ui::PresetMenus presetMenus;

    Layout layout;
    bool overlayOpen = false;
    LearnState shownLearn = LearnState::idle;
    ScanState shownScan = ScanState::ready;
    bool shownLack = false;
    bool shownBlocks = false;

    juce::VBlankAttachment vblank;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HaliteEditor)
};

} // namespace halite
