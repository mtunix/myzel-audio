#pragma once

#include "common/ui/workbench/Dialog.h"
#include "common/ui/workbench/Header.h"
#include "common/ui/workbench/WorkbenchLook.h"
#include "ui/ControlBar.h"
#include "ui/DisplayToolbar.h"
#include "ui/HelpCard.h"
#include "ui/MeterStrip.h"
#include "ui/ScopeView.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace galena
{

class GalenaProcessor;

namespace ui
{
    /** Shared by every open Galena editor in the process: a theme change in one restyles them all. */
    struct ThemeEvents final : juce::ChangeBroadcaster {};
}

/**
    Galena's editor: the workbench, layout A "Scope" (src/ui/DESIGN.md). The kit's header; the toolbar over the scope
    and the meters; the control bar. No status line: help comes as a card beside the control (PLAN.md, Settled 84).
    A free layout computed from the window's real size, from 760 × 420 with no fixed aspect; the window size and the
    theme are the user's settings (UserSettings), never the session's.
*/
class GalenaEditor final : public juce::AudioProcessorEditor,
                           public myzel::workbench::HelpHost,
                           private myzel::workbench::Controller::Listener,
                           private juce::ValueTree::Listener,
                           private juce::ChangeListener,
                           private juce::DarkModeSettingListener,
                           private juce::Timer,
                           private juce::AsyncUpdater
{
public:
    explicit GalenaEditor (GalenaProcessor&);
    ~GalenaEditor() override;

    /** Every area, computed from the window's size (DESIGN.md, Layout). */
    struct Layout
    {
        bool compact = false;
        juce::Rectangle<int> header, toolbar, scope, meters, controlBar;
    };

    const Layout& getLayout() const noexcept { return layout; }

    static constexpr int minWidth = 760, minHeight = 420, maxWidth = 3840, maxHeight = 2400;
    static constexpr int defaultWidth = 920, defaultHeight = 560;
    static constexpr int compactHeight = 480;       // lower: the header and the bar tighten, the discs shrink

    struct WindowSize
    {
        const char* name;
        int width, height;
    };

    static constexpr WindowSize windowSizes[] { { "S", 800, 488 }, { "M", 920, 560 }, { "L", 1150, 700 }, { "XL", 1380, 840 } };

    /** One frame of the frame clock (called on vblank; the snapshot tool drives it directly). */
    void animateFrame (double timeSeconds);

    /** The snapshot tool's: vblank no longer drives the frame clock, so a scene's frames are its own. */
    void stopVBlankClock() noexcept { vblankClock = false; }

    ui::GalenaController& getController() noexcept { return *controller; }
    myzel::workbench::Header& getHeader() noexcept { return header; }
    ui::DisplayToolbar& getToolbar() noexcept { return toolbar; }
    ui::ScopeView& getScope() noexcept { return scope; }
    ui::MeterStrip& getMeters() noexcept { return meters; }
    ui::ScopeModel& getModel() noexcept { return model; }
    ui::ControlBar& getControlBar() noexcept { return controlBar; }
    ui::HelpCard& getHelpCard() noexcept { return helpCard; }
    myzel::workbench::Dialog& getDialog() noexcept { return dialog; }

    // The menus, and what choosing an item does (the self-test calls both).
    juce::PopupMenu settingsMenu() const;
    void performSettingsItem (int itemId);
    juce::PopupMenu presetMenu() const;
    void performPresetItem (int itemId);
    juce::PopupMenu abMenu() const;
    void performAbItem (int itemId);

    static constexpr int themeItem = 200, sizeItem = 300, helpItem = 400, abCopyItem = 500;
    static constexpr int saveAsItem = 10001, saveItem = 10002, renameItem = 10003, deleteItem = 10004;

    void setThemeChoice (myzel::workbench::ThemeChoice);
    void setWindowSize (int width, int height);

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    // HelpHost
    void showHelp (const juce::Component*, const myzel::workbench::HelpText&, bool fromFocus) override;
    void hideHelp (const juce::Component*, bool fromFocus) override;

private:
    void undoEdit();
    void redoEdit();

    void uiChanged() override;
    void valueTreeRedirected (juce::ValueTree&) override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void darkModeSettingChanged() override;
    void timerCallback() override;
    void handleAsyncUpdate() override;

    void applyTheme();
    void followRestoredSession();
    void computeLayout();
    void showMenu (juce::Component& target, juce::PopupMenu, std::function<void (int)>);
    void openHelp();
    void savePresetAs();

    GalenaProcessor& processor;
    myzel::workbench::WorkbenchLook look;                   // declared first: outlives every child
    std::unique_ptr<ui::GalenaController> controller;      // outlives the parts
    ui::ScopeModel model;                                   // the parts' one reader of the scope feed

    myzel::workbench::Header header;
    ui::DisplayToolbar toolbar;
    ui::ScopeView scope;
    ui::MeterStrip meters;
    ui::ControlBar controlBar;
    ui::HelpCard helpCard;
    myzel::workbench::Dialog dialog;

    juce::SharedResourcePointer<ui::ThemeEvents> themeEvents;
    Layout layout;
    const juce::Component* focusSource = nullptr;
    myzel::workbench::HelpText focusHelp;

    double lastFrameTime = -1.0;
    bool vblankClock = true;
    juce::VBlankAttachment vblank;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GalenaEditor)
};

} // namespace galena
