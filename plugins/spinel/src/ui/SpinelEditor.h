#pragma once

#include "common/ui/workbench/Dialog.h"
#include "common/ui/workbench/EditorShell.h"
#include "common/ui/workbench/StatusLine.h"
#include "dsp/link/Endpoints.h"
#include "plugin/PluginProcessor.h"
#include "ui/DoublesList.h"
#include "ui/MatchBar.h"
#include "ui/Parts.h"
#include "ui/TimingView.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace spinel
{

/**
    Spinel's editor (src/ui/DESIGN.md): the header; the track's role, name and lead; then the double's
    timing with its controls, or the lead's list of doubles with Learn all; the status line.
*/
class SpinelEditor final : public ui::wb::EditorShell
{
public:
    explicit SpinelEditor (SpinelProcessor&);
    ~SpinelEditor() override;

    static constexpr int minWidth = 640, minHeight = 360, maxWidth = 3840, maxHeight = 1600;
    static constexpr int defaultWidth = 860, defaultHeight = 460;
    static constexpr ui::wb::WindowSize windowSizes[] { { "S", 700, 380 }, { "M", 860, 460 }, { "L", 1120, 580 }, { "XL", 1400, 700 } };

    void animateFrame (double timeSeconds);
    void stopVBlankClock() noexcept { vblankClock = false; }

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    // The self-test and the snapshots.
    ui::SpinelController& getController() noexcept { return controller; }
    ui::Header& getHeader() noexcept { return header; }
    ui::TimingView& getTiming() noexcept { return timing; }
    ui::DoublesList& getDoubles() noexcept { return doubles; }
    ui::StatusLabel& getStatusLabel() noexcept { return status; }
    ui::wb::StatusLine& getStatusLine() noexcept { return statusLine; }
    ui::wb::Dialog& getDialog() noexcept { return dialog; }
    ui::wb::Segmented& getRole() noexcept { return role; }
    ui::wb::Segmented& getRange() noexcept { return range; }
    ui::wb::MenuButton& getFollow() noexcept { return follow; }
    ui::wb::Segmented& getView() noexcept { return view; }
    ui::wb::RingKnob& getTightness() noexcept { return tightness; }
    ui::wb::RingKnob& getAllTightness() noexcept { return allTightness; }
    ui::wb::FilledButton& getLearn() noexcept { return learn; }
    ui::wb::ToolButton& getLearnAgain() noexcept { return again; }
    ui::MatchBar& getMatchBar() noexcept { return matchBar; }
    juce::TextEditor& getNameField() noexcept { return nameField; }
    juce::PopupMenu followMenu();
    void performFollowItem (int item);

private:
    void showSteps (bool learnFirst, int toCheck);
    void themeApplied() override;
    void helpShown (const juce::Component*, const ui::wb::HelpText&, bool fromFocus) override;
    void helpHidden (const juce::Component*, bool fromFocus) override;
    float helpLinger() const override { return 0.6f; }
    bool keepsHelp() const override { return statusLine.holdsPointer(); }
    void openHelp() override;
    bool dismiss() override;
    ui::wb::Controller* history() noexcept override { return &controller; }

    void commitName();
    void pressRole (Role);
    void askToSwap();
    void pressLearn();
    void updateLead();
    void enableLearn (bool);
    void updateDouble();
    bool isLead() const noexcept { return shownRole == Role::lead; }

    SpinelProcessor& processor;
    ui::KitHost kitHost;
    ui::SpinelController controller;
    juce::SharedResourcePointer<ui::wb::Fonts> fonts;

    ui::Header header;
    ui::wb::Segmented role { "Role", { "Lead", "Double" } };
    juce::TextEditor nameField;
    ui::wb::MenuButton follow { "Follow" };
    ui::wb::Segmented view { "View", { "Sung", "Aligned" } };
    ui::StatusLabel status;
    ui::TimingView timing;
    ui::MatchBar matchBar;
    ui::wb::ToolButton again { "Learn again", ui::wb::Icon::none, "Learn again" };
    ui::DoublesList doubles;
    juce::Viewport doublesPort;
    ui::wb::RingKnob allTightness;
    ui::wb::ParameterBinding tightnessBinding;
    ui::wb::RingKnob tightness;
    ui::wb::Segmented range { "Range", { "100 ms", "250 ms", "500 ms" } };
    ui::wb::FilledButton learn { "Learn" };
    ui::wb::StatusLine statusLine;
    ui::wb::Dialog dialog;

    std::vector<link::LeadInfo> leads;      // as the open Follow menu lists them
    Role shownRole = Role::dbl;
    juce::Rectangle<int> trackRow, controlBar, nameLabel, followLabel, showLabel, withinLabel;
    float shownTightness = -1.0f;
    bool checking = false;      // the filled button goes through the matches
    double sinceList = 1.0;
    bool nameEdited = false, anyLearning = false, vblankClock = true;
    juce::VBlankAttachment vblank;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpinelEditor)
};

} // namespace spinel
