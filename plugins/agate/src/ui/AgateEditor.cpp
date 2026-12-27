#include "ui/AgateEditor.h"

#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "ui/FileDrag.h"
#include "ui/UiState.h"
#include "ui/views/mod/ModMenus.h"

namespace agate::ui
{

using myzel::workbench::Dialog;
using myzel::workbench::HelpText;

/** A click on the status line's count of missing samples opens relink; the pointer shows it can. */
struct AgateEditor::StatusClicks final : juce::MouseListener
{
    explicit StatusClicks (AgateEditor& e) : editor (e) {}

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto over = editor.relinkSummaryArea().contains (e.getEventRelativeTo (&editor.statusLine).getPosition());
        editor.statusLine.setMouseCursor (over ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mouseWasClicked())
            editor.statusLineClicked (e.getEventRelativeTo (&editor.statusLine).getPosition());
    }

    AgateEditor& editor;
};

namespace
{
    constexpr ViewKind viewKinds[] { ViewKind::quick, ViewKind::map, ViewKind::wave, ViewKind::mod };

    ViewKind kindOf (engine::UiView v)
    {
        switch (v)
        {
            case engine::UiView::quick: return ViewKind::quick;
            case engine::UiView::wave:  return ViewKind::wave;
            case engine::UiView::mod:   return ViewKind::mod;
            case engine::UiView::map:   break;
        }
        return ViewKind::map;
    }
}

AgateEditor::AgateEditor (AgateProcessor& p)
    : EditorShell (p, { minWidth, minHeight, maxWidth, maxHeight, defaultWidth, defaultHeight, windowSizes }),
      processor (p),
      controller (std::make_unique<AgateController> (p)),
      model (std::make_unique<EditorModel> (p, *controller)),
      // Agate has no Bypass (src/ui/DESIGN.md, Header): the kit's header gets a real parameter to read, and its button stays hidden.
      header (*controller, params::quality),
      toolbar (*model),
      keyboard (*model),
      advanced (*controller, *model),
      controlBar (*controller, *model),
      statusLine (*controller),
      presetMenus (*this, header, *controller, dialog,
                   { "Name your instrument. It is stored as a file in your user instrument folder, with its samples' paths.", true }),
      relink (*model),
      vblank (this, [this] (double t)
              {
                  if (vblankClock)
                      animateFrame (t);
              })
{
    controller->setModel (model.get());
    setTitle ("Agate");

    header.setLatencyText ([this] { return controller->voicesText(); });
    header.getBypass().setVisible (false);
    header.getLatency().setTitle ("Voices and memory");

    for (size_t i = 0; i < views.size(); ++i)
    {
        views[i] = makeView ((ViewKind) i, *model);
        addChildComponent (*views[i]);
        views[i]->setFocusContainerType (juce::Component::FocusContainerType::focusContainer);
    }

    for (auto* c : std::initializer_list<juce::Component*> { &header, &toolbar, &controlBar, &statusLine })
        addAndMakeVisible (c);
    addChildComponent (keyboard);
    addChildComponent (advanced);
    addChildComponent (dialog);
    addChildComponent (relink);
    model->onRelink = [this]
    {
        dialog.close();
        relink.setBounds (getLocalBounds());
        relink.open();
    };
    statusClicks = std::make_unique<StatusClicks> (*this);
    statusLine.addMouseListener (statusClicks.get(), false);
    model->onWarning = [this] (const juce::String& title, const juce::String& message) { showWarning (title, message); };

    // The instrument's menu ends with its session setting; the kit builds the rest (Settled 56, 57).
    header.onPresetMenu = [this]
    {
        showMenu (header.getPresetName(), instrumentMenu(), [this] (int r)
                  {
                      if (r == embedItemId)
                          toggleEmbedding();
                      else
                          presetMenus.performPresetItem (r);
                  });
    };
    header.getAb().setIndex = [this] (int slot)
    {
        const auto embedding = model->instrument().embedSamplesInSession;
        controller->getAb().selectSlot (slot);
        if (embedding || processor.getInstrumentData().embedSamplesInSession)
            noteAbNotEmbedded();
    };

    // Keyboard order follows the window top to bottom: the view, its right column and the keyboard, then the rows below.
    header.setExplicitFocusOrder (1);
    toolbar.setExplicitFocusOrder (2);
    for (auto kind : viewKinds)
        views[(size_t) kind]->setExplicitFocusOrder (3);
    views[(size_t) ViewKind::sidebar]->setExplicitFocusOrder (4);
    keyboard.setExplicitFocusOrder (5);
    advanced.setExplicitFocusOrder (6);
    controlBar.setExplicitFocusOrder (7);

    const auto menus = [this] (juce::Component& target, juce::PopupMenu m, std::function<void (int)> chosen)
    {
        showMenu (target, std::move (m), std::move (chosen));
    };
    toolbar.showMenu = menus;
    controlBar.showMenu = menus;
    advanced.showMenu = menus;

    controller->addListener (this);
    model->addListener (this);
    followSession (processor.getState().state);

    showActiveView();
    restoreWindowSize();
    animateFrame (0.0);
}

AgateEditor::~AgateEditor()
{
    statusLine.removeMouseListener (statusClicks.get());
    model->onRelink = nullptr;
    model->onWarning = nullptr;
    closing();
    model->endGesture();
    model->removeListener (this);
    controller->removeListener (this);
}

//==============================================================================
View& AgateEditor::activeView() noexcept
{
    return *views[(size_t) kindOf (model->view())];
}

juce::Component* AgateEditor::rightColumnContent() noexcept
{
    if (! (bool) model->uiValue (uistate::sidebarOpen, true))
        return nullptr;
    if (auto* own = activeView().ownPanel())
        return own;
    return views[(size_t) ViewKind::sidebar].get();
}

void AgateEditor::showActiveView()
{
    auto* next = &activeView();
    auto* panel = rightColumnContent();

    if (next != shown)
    {
        if (shown != nullptr)
        {
            myzel::ui::FocusReturn().giveBack (*shown);
            shown->setVisible (false);
        }
        shown = next;
        shown->setVisible (true);
        shown->modelChanged (EditorModel::allChanged);
        toolbar.setView (shown);
    }

    if (panel != shownPanel)
    {
        if (shownPanel != nullptr)
        {
            myzel::ui::FocusReturn().giveBack (*shownPanel);
            shownPanel->setVisible (false);
        }
        shownPanel = panel;
        if (shownPanel != nullptr)
        {
            if (shownPanel->getParentComponent() != this)
            {
                // In Tab order where the sidebar would be: after the view, before the keyboard (order 0 would sort last).
                addChildComponent (*shownPanel);
                shownPanel->setExplicitFocusOrder (4);
                shownPanel->setFocusContainerType (juce::Component::FocusContainerType::focusContainer);
            }
            shownPanel->setVisible (true);
            if (auto* v = dynamic_cast<View*> (shownPanel))
                v->modelChanged (EditorModel::allChanged);
        }
    }

    shownKeys = shown->keyboardKeys();
    keyboard.setVisible (! shownKeys.isEmpty());
    if (! shownKeys.isEmpty())
        keyboard.setKeys (shownKeys);
    advanced.setVisible ((bool) model->uiValue (uistate::advancedOpen, false));
}

//==============================================================================
void AgateEditor::computeLayout()
{
    Layout l;
    l.compact = getHeight() < compactHeight;
    controlBar.setCompact (l.compact);

    auto area = getLocalBounds();
    l.header = area.removeFromTop (l.compact ? 40 : 44);
    l.status = area.removeFromBottom (l.compact ? 26 : 28);
    l.controlBar = area.removeFromBottom (controlBar.preferredHeight());
    if (advanced.isVisible())
        l.advanced = area.removeFromBottom (AdvancedRow::height);
    l.toolbar = area.removeFromTop (l.compact ? 30 : DisplayToolbar::height).reduced (12, 0);
    l.display = area;

    if (auto* panel = rightColumnContent())
    {
        int width = 0;
        if (panel == views[(size_t) ViewKind::sidebar].get())
        {
            // Groups at the user's width; the browser wider, for its file names and info line (the mocks: 280 and 360).
            const auto browser = model->uiValue (uistate::sidebarMode, "groups").toString() == "browser";
            width = browser ? uistate::browserSidebarWidth
                            : juce::jlimit (uistate::minSidebarWidth, uistate::maxSidebarWidth,
                                            (int) model->uiValue (uistate::sidebarWidth, uistate::defaultSidebarWidth));
        }
        else
            width = activeView().ownPanelWidth (area.getWidth());

        // The view keeps at least half the display.
        width = std::min (width, area.getWidth() / 2);
        l.rightColumn = area.removeFromRight (width);
        area.removeFromRight (1);
    }

    if (keyboard.isVisible())
    {
        // The view's own axis (the Map's velocity labels) keeps the strip's left end clear, so the keys align with its columns.
        auto row = area.removeFromBottom (KeyboardStrip::height);
        l.keyboardGutter = row.removeFromLeft (juce::jlimit (0, row.getWidth() / 4, activeView().keyboardInset()));
        l.keyboard = row;
    }
    l.view = area;
    layout = l;
}

void AgateEditor::layoutHeader()
{
    header.setBounds (layout.header);
    header.resized();

    // The kit lays out Bypass, which Agate hides: the cluster left of it moves right by its width and the gap.
    auto& bypass = header.getBypass();
    const auto shift = bypass.getWidth() + (header.getSettings().getX() - bypass.getRight());
    for (auto* c : std::initializer_list<juce::Component*> { &header.getLatency(), &header.getRedo(), &header.getUndo(), &header.getAb() })
        c->setTopLeftPosition (c->getX() + shift, c->getY());

    // The read-out lays out at the kit's placeholder width until it has its text; then it takes what it needs.
    auto& readout = header.getLatency();
    const auto ideal = (int) std::ceil (readout.idealWidth());
    if (ideal > readout.getWidth())
    {
        const auto grow = ideal - readout.getWidth();
        readout.setBounds (readout.getBounds().withLeft (readout.getX() - grow));
        for (auto* c : std::initializer_list<juce::Component*> { &header.getRedo(), &header.getUndo(), &header.getAb() })
            c->setTopLeftPosition (c->getX() - grow, c->getY());
    }
    headerReadoutWidth = ideal;
}

void AgateEditor::resized()
{
    relayout (true);
}

void AgateEditor::relayout (bool always)
{
    if (getWidth() <= 0 || getHeight() <= 0)
        return;

    const auto* wasShown = shown;
    const auto* wasPanel = shownPanel;
    const auto wasLayout = layout;
    showActiveView();
    computeLayout();

    // A zoom or a scroll changes UI state without moving anything: the view repaints what it shows, nothing else does.
    if (! always && shown == wasShown && shownPanel == wasPanel && layout == wasLayout)
        return;

    layoutHeader();
    toolbar.setBounds (layout.toolbar);
    if (shown != nullptr)
        shown->setBounds (layout.view);
    if (shownPanel != nullptr)
        shownPanel->setBounds (layout.rightColumn);
    keyboard.setBounds (layout.keyboard);
    advanced.setBounds (layout.advanced);
    controlBar.setBounds (layout.controlBar);
    statusLine.setBounds (layout.status);
    dialog.setBounds (getLocalBounds());
    dialog.toFront (false);
    relink.setBounds (getLocalBounds());
    ++fullLayouts;
    repaint();
}

void AgateEditor::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.background);
    g.setColour (t.canvas);
    g.fillRect (layout.keyboardGutter);

    if (! layout.rightColumn.isEmpty())
    {
        g.setColour (t.line);
        g.fillRect (layout.rightColumn.getX() - 1, layout.display.getY(), 1, layout.display.getHeight());
    }
    g.setColour (t.line);
    g.fillRect (layout.display.getX(), layout.display.getY(), layout.display.getWidth(), 1);
}

//==============================================================================
void AgateEditor::animateFrame (double timeSeconds)
{
    const auto dt = frameStep (timeSeconds);

    controller->tick ((float) dt);
    model->tick (dt);

    header.update();
    if ((int) std::ceil (header.getLatency().idealWidth()) > headerReadoutWidth)
        layoutHeader();

    if (shown != nullptr)
        shown->frame (dt);
    if (auto* panelView = dynamic_cast<View*> (shownPanel))
        panelView->frame (dt);

    // The Browser's preview, while it sounds, says so over the view's own summary (board 07).
    if (shown != nullptr)
    {
        auto summary = shownPanel == views[(size_t) ViewKind::sidebar].get() ? views[(size_t) ViewKind::sidebar]->modeSummary() : juce::String();
        controller->setViewSummary (summary.isNotEmpty() ? summary : shown->modeSummary());
    }

    if (keyboard.isVisible())
        keyboard.frame();

    controlBar.update();
    advanced.update();
    statusLine.update();
    relink.frame();
}

juce::PopupMenu AgateEditor::instrumentMenu()
{
    auto m = presetMenus.presetMenu();
    m.addSeparator();
    m.addItem (embedItemId, "Embed samples in the session", ! model->isLoading(), model->instrument().embedSamplesInSession);
    return m;
}

void AgateEditor::showWarning (const juce::String& title, const juce::String& message)
{
    // Never over a dialog the user is in: the status line has said it already.
    if (dialog.isOpen() || relink.isOpen())
        return;
    Dialog::Options o;
    o.title = title;
    o.message = message;
    o.confirmLabel = "OK";
    o.withCancel = false;
    if (model->missingSamples() > 0)
    {
        o.linkLabel = "Relink...";
        o.onLink = [this] { model->requestRelink(); };
    }
    dialog.open (o);
}

void AgateEditor::toggleEmbedding()
{
    const auto on = ! model->instrument().embedSamplesInSession;
    if (! model->edit (on ? "Embed samples in the session" : "Keep samples out of the session",
                       [on] (engine::Instrument& i) { i.embedSamplesInSession = on; }))
        return;
    controller->flash (on ? "Samples embedded" : "Samples referred to",
                       on ? "Every save of the session holds the samples this instrument plays; the A/B slot you do not hear keeps its paths."
                          : "The session refers to the samples' files; moved samples are found again by Relink.");
}

void AgateEditor::noteAbNotEmbedded()
{
    // Once per editor: the second switch needs no reminder (Settled 57).
    if (abNoteShown || dialog.isOpen() || relink.isOpen())
        return;
    abNoteShown = true;
    Dialog::Options o;
    o.title = "A/B slots are not embedded";
    o.message = "A saved session holds the samples of the instrument you hear when the host saves. The other slot keeps its "
                "instrument as text, so when you switch to it its samples are found by their paths, or by Relink if they moved.";
    o.confirmLabel = "OK";
    o.withCancel = false;
    dialog.open (o);
}

bool AgateEditor::statusLineClicked (juce::Point<int> at)
{
    if (! relinkSummaryArea().contains (at))
        return false;
    model->requestRelink();
    return relink.isOpen();
}

juce::Rectangle<int> AgateEditor::relinkSummaryArea() const
{
    // The kit draws the summary right-aligned, 20 px in from the right, in at least 30 % of the line: that much is sure.
    const auto summary = controller->modeSummary();
    if (model->missingSamples() <= 0 || ! summary.contains ("missing"))
        return {};
    const auto line = statusLine.getLocalBounds().reduced (14, 0).withTrimmedRight (6);
    const juce::SharedResourcePointer<myzel::workbench::Fonts> fonts;
    const auto width = std::min ((int) std::ceil (myzel::workbench::textWidth (fonts->mono (myzel::workbench::type::label), summary)) + 2,
                                 line.getWidth() * 3 / 10);
    return line.withLeft (line.getRight() - width);
}

void AgateEditor::modelChanged (unsigned changes)
{
    if ((changes & EditorModel::uiStateChanged) != 0)
        relayout (false);

    toolbar.update();
    if (shown != nullptr)
        shown->modelChanged (changes);
    if (auto* panelView = dynamic_cast<View*> (shownPanel))
        panelView->modelChanged (changes);
    followKeyboard();
}

void AgateEditor::followKeyboard()
{
    // Quick's keys follow its slices and root: the strip comes, goes or moves with them.
    if (shown != nullptr && shown->keyboardKeys() != shownKeys)
        relayout (false);
}

void AgateEditor::addMenuItems (juce::PopupMenu& menu, juce::Component& source, const HelpText& help)
{
    auto target = modTargetFor (help.id, source);
    if (target == engine::ModTarget::none)
        return;

    // A group's or zone's filter offsets move the filter the bar shows.
    if (controlBar.getSelectedFilter() == 1 && help.id.startsWith ("offset"))
    {
        if (target == engine::ModTarget::filter1Cutoff)
            target = engine::ModTarget::filter2Cutoff;
        else if (target == engine::ModTarget::filter1Resonance)
            target = engine::ModTarget::filter2Resonance;
    }

    const auto group = modulationScopeGroup (*model);
    auto item = modulationItem (*model, target, group, addModulationItemId);
    item.action = [safe = juce::Component::SafePointer<AgateEditor> (this), target, group]
    {
        if (safe != nullptr)
            addModulation (safe->getModel(), target, engine::ModSource::none, 0, group);
    };
    menu.addItem (std::move (item));
}

bool AgateEditor::shouldDropFilesWhenDraggedExternally (const juce::DragAndDropTarget::SourceDetails& details, juce::StringArray& files,
                                                        bool& canMoveFiles)
{
    files = filedrag::filesIn (details.description);
    canMoveFiles = false;
    return ! files.isEmpty();
}

//==============================================================================
void AgateEditor::helpShown (const juce::Component* source, const HelpText& help, bool fromFocus)
{
    if (fromFocus)
        controller->setFocusHelp (source, help);
    else
        controller->setHover (source, help);
    statusLine.update();
}

void AgateEditor::helpHidden (const juce::Component* source, bool fromFocus)
{
    if (fromFocus)
        controller->clearFocusHelp (source);
    else
        controller->clearHover (source);
    statusLine.update();
}

void AgateEditor::uiChanged()
{
    resized();
}

void AgateEditor::sessionRestored()
{
    // The host restored a session while the editor is open: its UI state (view, scope, selection, sidebar) comes with it.
    dialog.close();
    relink.close();
    model->sessionRestored();
    resized();
    animateFrame (lastFrameTime());
}

bool AgateEditor::dismiss()
{
    if (relink.isOpen())
    {
        relink.close();
        return true;
    }
    if (! dialog.isOpen())
        return false;
    dialog.close();
    return true;
}

void AgateEditor::openHelp()
{
    Dialog::Options o;
    o.title = "Using Agate";
    o.message = "Drop samples on the Map to make zones, or open an instrument from the header or the browser. Edit at chooses "
                "what the control bar changes: the whole instrument, the selected groups or the selected zones, which add "
                "their offsets to the instrument's. Drag a knob up or down; Shift drags finely and the wheel steps. Double-click "
                "a knob to reset it; Alt-click or Return types a value. Click the keyboard to play. Tab moves between controls and "
                "the arrow keys change them. Rest the pointer on anything to read what it does in the status line.";
    o.confirmLabel = "Close";
    o.withCancel = false;
    dialog.open (o);
}

} // namespace agate::ui
