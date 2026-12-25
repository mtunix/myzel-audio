#pragma once

#include "common/ui/workbench/Dialog.h"
#include "common/ui/workbench/EditorShell.h"
#include "common/ui/workbench/Header.h"
#include "common/ui/workbench/PresetMenus.h"
#include "common/ui/workbench/StatusLine.h"
#include "plugin/LearnControl.h"
#include "ui/ControlBar.h"
#include "ui/CurveView.h"
#include "ui/DisplayToolbar.h"
#include "ui/KeyEqView.h"
#include "ui/LevelPanel.h"
#include "ui/MeterStrip.h"
#include "ui/TimelineView.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace basalt
{

class BasaltProcessor;

/**
    Basalt's editor: the workbench with one dB ruler (src/ui/DESIGN.md). Levels, timeline, curve and
    meters stand side by side, equally tall on the same scale, over the control bar; the layout is
    computed from the window's real size.
*/
class BasaltEditor final : public ui::EditorShell,
                           private ui::BasaltController::Listener
{
public:
    explicit BasaltEditor (BasaltProcessor&);
    ~BasaltEditor() override;

    struct Layout
    {
        bool compact = false;
        juce::Rectangle<int> header, toolbar, levels, timeline, curve, meters, advanced, controlBar, status;
    };

    const Layout& getLayout() const noexcept { return layout; }

    static constexpr int minWidth = 960, minHeight = 520, maxWidth = 3840, maxHeight = 2400;
    static constexpr int defaultWidth = 1240, defaultHeight = 700;
    static constexpr int compactHeight = 600;
    static constexpr int minCurve = 290;
    static constexpr ui::WindowSize windowSizes[] { { "Small", 1000, 560 }, { "Medium", defaultWidth, defaultHeight }, { "Large", 1600, 900 } };

    /** One frame of the display at this time in seconds (the vblank; the self-test calls it). */
    void animateFrame (double timeSeconds);

    ui::BasaltController& getController() noexcept { return *controller; }
    ui::DisplayModel& getModel() noexcept { return model; }
    ui::Header& getHeader() noexcept { return header; }
    ui::DisplayToolbar& getToolbar() noexcept { return toolbar; }
    ui::LevelPanel& getLevels() noexcept { return levels; }
    ui::TimelineView& getTimeline() noexcept { return timeline; }
    ui::CurveView& getCurve() noexcept { return curve; }
    ui::KeyEqView& getKeyEq() noexcept { return keyEq; }
    ui::MeterStrip& getMeters() noexcept { return meters; }
    ui::AdvancedRow& getAdvanced() noexcept { return advanced; }
    ui::ControlBar& getControlBar() noexcept { return controlBar; }
    ui::StatusLine& getStatusLine() noexcept { return statusLine; }
    ui::Dialog& getDialog() noexcept { return dialog; }
    ui::PresetMenus& getPresetMenus() noexcept { return presetMenus; }

    juce::PopupMenu zoomMenu() const;
    void performZoomItem (int itemId);
    static constexpr int latencyItem = 100;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void helpShown (const juce::Component*, const ui::HelpText&, bool fromFocus) override;
    void helpHidden (const juce::Component*, bool fromFocus) override;
    float helpLinger() const override { return 0.8f; }
    bool keepsHelp() const override { return statusLine.holdsPointer(); }
    void uiChanged() override { resized(); }
    void sessionRestored() override;
    void openHelp() override;
    bool dismiss() override;
    void addSettingsSections (juce::PopupMenu&) const override;
    bool performSettingsSection (int itemId) override;
    myzel::workbench::Controller* history() noexcept override { return controller.get(); }

    juce::PopupMenu latencyMenu() const;
    void computeLayout();
    void followLearn();

    BasaltProcessor& processor;
    std::unique_ptr<ui::BasaltController> controller;       // outlives the parts
    ui::DisplayModel model;

    ui::Header header;
    ui::DisplayToolbar toolbar;
    ui::LevelPanel levels;
    ui::TimelineView timeline;
    ui::CurveView curve;
    ui::KeyEqView keyEq;
    ui::MeterStrip meters;
    ui::AdvancedRow advanced;
    ui::ControlBar controlBar;
    ui::StatusLine statusLine;
    ui::Dialog dialog;
    ui::PresetMenus presetMenus;

    Layout layout;
    LearnState shownLearn = LearnState::idle;
    bool learnWaits = false;
    juce::VBlankAttachment vblank;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BasaltEditor)
};

} // namespace basalt
