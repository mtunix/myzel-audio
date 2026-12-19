#pragma once

#include "common/ui/workbench/Dialog.h"
#include "common/ui/workbench/EditorShell.h"
#include "common/ui/workbench/Header.h"
#include "common/ui/workbench/PresetMenus.h"
#include "common/ui/workbench/StatusLine.h"
#include "ui/AdvancedRow.h"
#include "ui/AgateController.h"
#include "ui/ControlBar.h"
#include "ui/DisplayToolbar.h"
#include "ui/EditorModel.h"
#include "ui/KeyboardStrip.h"
#include "ui/RelinkDialog.h"
#include "ui/View.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace agate
{
class AgateProcessor;
}

namespace agate::ui
{

/**
    Agate's editor: the workbench (src/ui/DESIGN.md). The kit's header with the voices and memory read-out; the toolbar
    over the display, which shows one view (Quick, Map, Wave, Mod) with the right column (the sidebar or the view's
    own panel) and, under the views that ask, the keyboard strip; the Advanced row; the control bar; the status line.
    A free layout from 960 × 600 with no fixed aspect, on the kit's EditorShell.
*/
class AgateEditor final : public myzel::workbench::EditorShell,
                          public juce::DragAndDropContainer,
                          private myzel::workbench::Controller::Listener,
                          private EditorModel::Listener
{
public:
    explicit AgateEditor (AgateProcessor&);
    ~AgateEditor() override;

    /** Every area, computed from the window's size and the UI state (DESIGN.md, Layout). */
    struct Layout
    {
        bool compact = false;
        juce::Rectangle<int> header, toolbar, display, view, keyboard, keyboardGutter, rightColumn, advanced, controlBar, status;

        bool operator== (const Layout&) const = default;
    };

    const Layout& getLayout() const noexcept { return layout; }

    static constexpr int minWidth = 960, minHeight = 600, maxWidth = 3840, maxHeight = 2400;
    static constexpr int defaultWidth = 1200, defaultHeight = 720;
    static constexpr int compactHeight = 640;       // lower: the header, the toolbar, the bar and the status line tighten

    static constexpr myzel::workbench::WindowSize windowSizes[] { { "S", 1000, 600 }, { "M", 1200, 720 }, { "L", 1440, 864 }, { "XL", 1680, 1008 } };

    /** One frame of the frame clock (vblank; the snapshot tool drives it directly). */
    void animateFrame (double timeSeconds);
    void stopVBlankClock() noexcept { vblankClock = false; }

    AgateController& getController() noexcept { return *controller; }
    EditorModel& getModel() noexcept { return *model; }
    myzel::workbench::Header& getHeader() noexcept { return header; }
    DisplayToolbar& getToolbar() noexcept { return toolbar; }
    KeyboardStrip& getKeyboard() noexcept { return keyboard; }
    AdvancedRow& getAdvanced() noexcept { return advanced; }
    ControlBar& getControlBar() noexcept { return controlBar; }
    myzel::workbench::StatusLine& getStatusLine() noexcept { return statusLine; }
    myzel::workbench::Dialog& getDialog() noexcept { return dialog; }
    myzel::workbench::PresetMenus& getPresetMenus() noexcept { return presetMenus; }
    RelinkDialog& getRelink() noexcept { return relink; }

    /** The status line's summary while it counts missing samples: a click there opens relink. Empty otherwise. */
    juce::Rectangle<int> relinkSummaryArea() const;

    /** A click on the status line at this point (its own coordinates): true when it opened relink. */
    bool statusLineClicked (juce::Point<int>);

    /** The instrument menu's item for *Embed samples in the session* (an instrument setting, one undo step). */
    static constexpr int embedItemId = 0x454d;
    void toggleEmbedding();
    juce::PopupMenu instrumentMenu();

    /** A warning the model raised (a save that left samples out), in the kit's dialog with Relink beside it. */
    void showWarning (const juce::String& title, const juce::String& message);

    /** The first A/B switch with embedding on says the slot not heard keeps its samples' paths (Settled 57). */
    void noteAbNotEmbedded();

    /** The view of a kind (each exists for the editor's lifetime), and the one shown now. */
    View& getView (ViewKind k) noexcept { return *views[(size_t) k]; }
    View& activeView() noexcept;

    /** What fills the right column now: the view's own panel, the sidebar, or nothing (closed). */
    juce::Component* rightColumnContent() noexcept;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** A control's right-click menu: Add modulation where the control moves a matrix target (src/ui/DESIGN.md, Mod). */
    void addMenuItems (juce::PopupMenu&, juce::Component& source, const myzel::workbench::HelpText&) override;
    static constexpr int addModulationItemId = 0x4d41;

    /** The Browser's rows dragged past the window leave as the files themselves (filedrag). */
    bool shouldDropFilesWhenDraggedExternally (const juce::DragAndDropTarget::SourceDetails&, juce::StringArray& files,
                                               bool& canMoveFiles) override;

    /** How often the window was laid out and repainted whole (a zoom or a scroll should not). */
    int fullLayoutsForTest() const noexcept { return fullLayouts; }

private:
    int fullLayouts = 0;
    void helpShown (const juce::Component*, const myzel::workbench::HelpText&, bool fromFocus) override;
    void helpHidden (const juce::Component*, bool fromFocus) override;
    float helpLinger() const override { return 0.8f; }
    bool keepsHelp() const override { return statusLine.holdsPointer(); }
    void uiChanged() override;
    void modelChanged (unsigned changes) override;
    void sessionRestored() override;
    void openHelp() override;
    bool dismiss() override;
    myzel::workbench::Controller* history() noexcept override { return controller.get(); }

    void computeLayout();
    void relayout (bool always);
    void layoutHeader();
    void showActiveView();
    void followKeyboard();

    AgateProcessor& processor;
    std::unique_ptr<AgateController> controller;    // outlives the parts
    std::unique_ptr<EditorModel> model;

    myzel::workbench::Header header;
    DisplayToolbar toolbar;
    std::array<std::unique_ptr<View>, 5> views;
    KeyboardStrip keyboard;
    AdvancedRow advanced;
    ControlBar controlBar;
    myzel::workbench::StatusLine statusLine;
    myzel::workbench::Dialog dialog;
    myzel::workbench::PresetMenus presetMenus;
    RelinkDialog relink;

    struct StatusClicks;
    std::unique_ptr<StatusClicks> statusClicks;

    Layout layout;
    View* shown = nullptr;
    juce::Component* shownPanel = nullptr;
    juce::Range<int> shownKeys { 0, -1 };
    int headerReadoutWidth = 0;

    bool vblankClock = true;
    bool abNoteShown = false;
    juce::VBlankAttachment vblank;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AgateEditor)
};

} // namespace agate::ui
