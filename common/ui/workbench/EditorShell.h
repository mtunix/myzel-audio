#pragma once

#include "common/ui/ManualCard.h"
#include "common/ui/workbench/Controller.h"
#include "common/ui/workbench/WorkbenchLook.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <span>

namespace myzel::workbench
{

/** One entry of ⚙ › Window size. */
struct WindowSize
{
    const char* name;
    int width, height;
};

/**
    What every workbench editor is besides its parts (common/DESIGN.md, Workbench, Editor shell): the look
    and the theme (the user's, followed by every open editor), the window's free size and its memory, ⚙'s
    Theme, Window size and Help, the undo, redo and Escape keys, following a session the host restores,
    the frame clock's step and an orderly close; the help its controls report, and the grown help card F1 makes
    of it (common/DESIGN.md, Workbench, The manual card). The editor brings its parts and their layout, and calls
    two things itself: restoreWindowSize() last in its constructor and closing() first in its destructor.
*/
class EditorShell : public juce::AudioProcessorEditor,
                    public HelpHost,
                    private juce::ChangeListener,
                    private juce::DarkModeSettingListener,
                    private juce::ComponentListener,
                    private juce::ValueTree::Listener,
                    private juce::Timer,
                    private juce::AsyncUpdater
{
public:
    struct Window
    {
        int minWidth, minHeight, maxWidth, maxHeight;
        int defaultWidth, defaultHeight;            // with no size stored
        std::span<const WindowSize> sizes;          // ⚙ › Window size
        juce::String name {};                       // the settings' editor name, where one brand has two (Calcite's "switch")
        bool help = true;                           // ⚙ › Help..., which runs openHelp()
        bool manualCard = true;                     // F1 grows a control's help into its manual section
        bool manualItem = false;                    // ⚙ › Manual ↗, the manual online at manualAnchor (Calcite Tap's)
        std::string manualAnchor {};
    };

    EditorShell (juce::AudioProcessor&, Window);
    ~EditorShell() override;

    juce::PopupMenu settingsMenu() const;
    void performSettingsItem (int itemId);

    /** Stores the user's theme and restyles every open editor of the plugin. */
    void setThemeChoice (ThemeChoice);

    /** Sets the window's size within its limits and stores it at once. */
    void setWindowSize (int width, int height);

    /** Shows a menu beside the target; the choice arrives only while the editor is open. */
    void showMenu (juce::Component& target, juce::PopupMenu, std::function<void (int)> chosen);

    bool keyPressed (const juce::KeyPress&) override;

    // HelpHost: the help is followed here for the card, then handed to the editor (helpShown, helpHidden).
    void showHelp (const juce::Component* source, const HelpText&, bool fromFocus) final;
    void hideHelp (const juce::Component* source, bool fromFocus) final;
    bool hasManual (const HelpText&) const override;
    void openManual (const juce::Component* source, const HelpText&, bool fromKeyboard) override;
    void releaseHelp() override;

    /** The grown help card and what opens and closes it (the self-tests drive both). */
    ui::ManualCard& getManualCard() noexcept { return manualCard; }
    ui::ManualHelp& getManualHelp() noexcept { return manualHelp; }

    /** The manual online at an anchor (its top for none), in the browser: the card's openUrl. */
    void openManualOnline (const std::string& anchor = {});

    /** The grown card's tag for a control's help: what the control holds (helpValue), else its parameter's text. */
    virtual juce::String helpValueFor (const juce::Component* source, const HelpText&) const;

    static constexpr int themeItem = 200, sizeItem = 300, helpItem = 400, manualItem = 401;
    static constexpr int largePart = 120;       // taller, and no button: a display the card may cover (mayCover)

protected:
    /** Last in the editor's constructor, once every part exists: free resizing from the minimum, at the stored size. */
    void restoreWindowSize();

    /** First in the editor's destructor: the focus leaves while every part that reports help still exists. */
    void closing();

    /** Follows a session the host restores into the processor's state tree (the tree itself, not a copy: a
        redirect reaches only its own listeners), on the message thread (sessionRestored()). */
    void followSession (juce::ValueTree& state);

    /** The frame clock's step for a vblank at this time: a sixtieth at the first, never above 0.1 s. It also runs
        the help's linger and the open card's value. */
    double frameStep (double timeSeconds) noexcept;
    double lastFrameTime() const noexcept { return frameTime < 0.0 ? 0.0 : frameTime; }

    /** Restyles to the user's theme now; editors of one brand in two binaries (Calcite) poll the file with followThemeFile(). */
    void applyTheme();
    void followThemeFile (double dt);

    virtual void themeApplied() {}
    virtual void sessionRestored() {}

    /** What a control reported, after the shell has followed it for the card. */
    virtual void helpShown (const juce::Component*, const HelpText&, bool /*fromFocus*/) {}
    virtual void helpHidden (const juce::Component*, bool /*fromFocus*/) {}

    /** How long the help of a control the pointer left lingers (seconds; 0: it goes at once), so a status line's
        Manual link can be reached across the gap below the control. */
    virtual float helpLinger() const { return 0.0f; }

    /** The pointer is on the part that keeps a lingering help (the status line): it stays, for the line and for F1. */
    virtual bool keepsHelp() const { return false; }

    /** How long the pointer rests on another control before the open card follows it (seconds): the editor's own help
        delay where it has one (Galena's small card), else the family's Tip delay. */
    virtual double manualFollowDelay() const { return 0.9; }

    /** The card opened or closed (Galena hides its small card meanwhile). */
    virtual void manualCardChanged (bool /*isOpen*/) {}
    virtual void openHelp() {}
    virtual void menuOpening() {}

    /** Sections above Theme in ⚙, and what their items do (true when the item was one of them). */
    virtual void addSettingsSections (juce::PopupMenu&) const {}
    virtual bool performSettingsSection (int) { return false; }

    /** The controller whose undo and redo the keys run; none leaves the keys to the host. */
    virtual Controller* history() noexcept { return nullptr; }

    /** Escape: closes what is open over the editor; false when nothing was. */
    virtual bool dismiss() { return false; }

    /** Width the editor adds to a window of this base width for content it grows by (Calcite's reference
        slots); never decreasing in it. The limits take it in; the stored size and ⚙'s sizes leave it out. */
    virtual int extraWidth (int /*baseWidth*/) const { return 0; }

    /** After extraWidth() changed: new limits, and the window resized around the same base width. */
    void extraWidthChanged();

    WorkbenchLook look;     // a base member: outlives every part
    ui::ManualCard manualCard;
    ui::ManualHelp manualHelp;

private:
    struct ThemeEvents final : juce::ChangeBroadcaster {};

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void darkModeSettingChanged() override;
    void componentMovedOrResized (juce::Component&, bool wasMoved, bool wasResized) override;
    void valueTreeRedirected (juce::ValueTree&) override;
    void timerCallback() override;
    void handleAsyncUpdate() override;

    void applyLimits();
    int baseWidthOf (int width) const;

    Window window;
    juce::SharedResourcePointer<ThemeEvents> themeEvents;
    juce::ValueTree* session = nullptr;
    int baseWidth = 0;
    double frameTime = -1.0, themeAge = 0.0;
    juce::Component::SafePointer<juce::Component> lingering;
    double lingerLeft = 0.0;
    void endLinger();
    bool closed = false;

    JUCE_DECLARE_NON_COPYABLE (EditorShell)
};

} // namespace myzel::workbench
