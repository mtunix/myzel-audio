#include "ui/GalenaEditor.h"

#include "common/ui/workbench/UserSettings.h"
#include "plugin/PluginProcessor.h"

namespace galena
{

using namespace ui;
using myzel::workbench::Dialog;
using myzel::workbench::HelpText;
using myzel::workbench::ThemeChoice;
namespace userSettings = myzel::workbench::userSettings;

namespace
{
    const juce::String times (juce::CharPointer_UTF8 (" \xc3\x97 "));
}

GalenaEditor::GalenaEditor (GalenaProcessor& p)
    : juce::AudioProcessorEditor (p),
      processor (p),
      controller (std::make_unique<GalenaController> (p)),
      model (p.getChain().feed()),
      header (*controller, params::bypass),
      toolbar (*controller),
      scope (*controller, model),
      meters (model),
      controlBar (*controller),
      vblank (this, [this] (double t)
              {
                  if (vblankClock)
                      animateFrame (t);
              })
{
    applyTheme();
    setLookAndFeel (&look);
    setOpaque (true);
    setTitle ("Galena");
    setFocusContainerType (FocusContainerType::keyboardFocusContainer);

    for (auto* c : std::initializer_list<juce::Component*> { &header, &toolbar, &scope, &meters, &controlBar })
        addAndMakeVisible (c);
    addChildComponent (helpCard);
    addChildComponent (dialog);

    // Keyboard order follows the window top to bottom; the scope is a picture, its lines are the Ceiling knob's.
    header.setExplicitFocusOrder (1);
    toolbar.setExplicitFocusOrder (2);
    controlBar.setExplicitFocusOrder (3);

    header.onPresetMenu = [this] { showMenu (header.getPresetName(), presetMenu(), [this] (int r) { performPresetItem (r); }); };
    header.onSettingsMenu = [this] { showMenu (header.getSettings(), settingsMenu(), [this] (int r) { performSettingsItem (r); }); };
    header.onAbMenu = [this] { showMenu (header.getAb(), abMenu(), [this] (int r) { performAbItem (r); }); };
    header.getUndo().onClick = [this] { undoEdit(); };
    header.getRedo().onClick = [this] { redoEdit(); };
    toolbar.showMenu = [this] (juce::Component& target, juce::PopupMenu m, std::function<void (int)> chosen)
    {
        showMenu (target, std::move (m), std::move (chosen));
    };

    controller->addListener (this);
    controller->getPresets().onChange = [this] { header.update(); };
    processor.getState().state.addListener (this);
    themeEvents->addChangeListener (this);
    juce::Desktop::getInstance().addDarkModeSettingListener (this);

    // Free resizing: any size from the minimum, no fixed aspect; the last size is the user's.
    setResizable (true, true);
    setResizeLimits (minWidth, minHeight, maxWidth, maxHeight);
    const auto stored = userSettings::windowSize();
    const auto valid = stored.getWidth() >= minWidth && stored.getHeight() >= minHeight;
    setSize (valid ? std::min (stored.getWidth(), maxWidth) : defaultWidth, valid ? std::min (stored.getHeight(), maxHeight) : defaultHeight);

    animateFrame (0.0);
}

GalenaEditor::~GalenaEditor()
{
    // A focused part going with the editor hands its focus on, and the help it reports would reach a help card already gone.
    if (hasKeyboardFocus (true))
        juce::Component::unfocusAllComponents();

    // Learn ends with the editor: its gesture on Input closes, and nothing moves Input afterwards.
    controller->stopLearn();
    cancelPendingUpdate();
    if (isTimerRunning())
        timerCallback();

    juce::Desktop::getInstance().removeDarkModeSettingListener (this);
    themeEvents->removeChangeListener (this);
    processor.getState().state.removeListener (this);
    controller->removeListener (this);
    controller->getPresets().onChange = nullptr;
    setLookAndFeel (nullptr);
}

//==============================================================================
void GalenaEditor::computeLayout()
{
    Layout l;
    l.compact = getHeight() < compactHeight;
    controlBar.setCompact (l.compact);

    auto area = getLocalBounds();
    l.header = area.removeFromTop (l.compact ? 40 : 44);
    l.controlBar = area.removeFromBottom (controlBar.preferredHeight());

    // The mock's content padding: 10 over the toolbar, 12 at the sides and over the bar.
    area = area.withTrimmedTop (l.compact ? 6 : 10).withTrimmedBottom (l.compact ? 8 : 12).reduced (12, 0);
    l.toolbar = area.removeFromTop (28);
    area.removeFromTop (8);
    l.meters = area.removeFromRight (MeterStrip::width);
    area.removeFromRight (8);
    l.scope = area;

    layout = l;
}

void GalenaEditor::resized()
{
    if (getWidth() <= 0 || getHeight() <= 0)
        return;

    computeLayout();

    header.setBounds (layout.header);
    toolbar.setBounds (layout.toolbar);
    scope.setBounds (layout.scope);
    meters.setBounds (layout.meters);
    controlBar.setBounds (layout.controlBar);
    dialog.setBounds (getLocalBounds());
    dialog.toFront (false);
    helpCard.clear();

    // The size is the user's: saved once resizing settles.
    startTimer (600);
    repaint();
}

void GalenaEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::current().background);
}

//==============================================================================
void GalenaEditor::animateFrame (double timeSeconds)
{
    const auto dt = lastFrameTime < 0.0 ? (1.0 / 60.0) : juce::jlimit (0.0, 0.1, timeSeconds - lastFrameTime);
    lastFrameTime = timeSeconds;

    controller->tick ((float) dt);
    controller->tickLearn();
    model.update (dt, controller->mode(), controller->bypassed());

    header.update();
    toolbar.update();
    scope.update();
    meters.update (dt, controller->bypassed());
    controlBar.update();

    const auto pressed = juce::Desktop::getInstance().getMainMouseSource().isDragging() || scope.isDragging();
    helpCard.tick (dt, pressed || dialog.isOpen());
}

//==============================================================================
void GalenaEditor::showHelp (const juce::Component* source, const HelpText& help, bool fromFocus)
{
    if (source == nullptr || dialog.isOpen())
        return;

    if (fromFocus)
    {
        focusSource = source;
        focusHelp = help;
    }

    auto anchor = getLocalArea (source, source->getLocalBounds());
    // Over a large part (the scope, the meters) the card follows the pointer rather than the part's edge.
    if (! fromFocus && anchor.getHeight() > 120)
        anchor = juce::Rectangle<int> (0, 0, 1, 16).withPosition (getMouseXYRelative()).translated (0, 4);

    helpCard.follow (source, help, anchor, layout.controlBar.intersects (anchor));
}

void GalenaEditor::hideHelp (const juce::Component* source, bool fromFocus)
{
    if (fromFocus && source == focusSource)
    {
        focusSource = nullptr;
        focusHelp = {};
    }

    if (helpCard.source() != source)
        return;

    // Leaving a control under the pointer gives the card back to the one in focus, if any.
    if (! fromFocus && focusSource != nullptr && focusSource != source)
        showHelp (focusSource, focusHelp, true);
    else
        helpCard.clear();
}

void GalenaEditor::uiChanged()
{
    toolbar.update();
    scope.update();
}

void GalenaEditor::valueTreeRedirected (juce::ValueTree&)
{
    // Hosts may restore a session off the message thread (JUCE's LV2 wrapper does); the editor follows on it.
    if (juce::MessageManager::existsAndIsCurrentThread())
        followRestoredSession();
    else
        triggerAsyncUpdate();
}

void GalenaEditor::handleAsyncUpdate()
{
    followRestoredSession();
}

void GalenaEditor::followRestoredSession()
{
    // The host restored a session while the editor is open: its UI state (the scope's window) comes with it.
    dialog.close();
    helpCard.clear();
    resized();
    animateFrame (lastFrameTime < 0.0 ? 0.0 : lastFrameTime);
}

void GalenaEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    applyTheme();
}

void GalenaEditor::darkModeSettingChanged()
{
    if (userSettings::theme() == ThemeChoice::system)
        applyTheme();
}

void GalenaEditor::timerCallback()
{
    stopTimer();
    userSettings::setWindowSize ({ getWidth(), getHeight() });
}

void GalenaEditor::applyTheme()
{
    theme::apply (theme::resolve (userSettings::theme()));
    look.refresh();
    repaint();
}

void GalenaEditor::setThemeChoice (ThemeChoice choice)
{
    userSettings::setTheme (choice);
    applyTheme();
    themeEvents->sendSynchronousChangeMessage();
}

void GalenaEditor::setWindowSize (int width, int height)
{
    setSize (juce::jlimit (minWidth, maxWidth, width), juce::jlimit (minHeight, maxHeight, height));
    timerCallback();
}

// Learn ends first, so its step is in the history and an undo takes back what it set.
void GalenaEditor::undoEdit()
{
    controller->stopLearn();
    controller->getUndoManager().undo();
}

void GalenaEditor::redoEdit()
{
    controller->stopLearn();
    controller->getUndoManager().redo();
}

bool GalenaEditor::keyPressed (const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    const auto letter = juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) key.getKeyCode());

    if (mods.isCommandDown() && letter == 'Z')
    {
        mods.isShiftDown() ? redoEdit() : undoEdit();
        return true;
    }

    if (mods.isCommandDown() && letter == 'Y')
    {
        redoEdit();
        return true;
    }

    if (key == juce::KeyPress::escapeKey)
    {
        if (dialog.isOpen())
            dialog.close();
        else if (helpCard.isShowing())
            helpCard.clear();
        else
            return false;
        return true;
    }

    return false;
}

//==============================================================================
void GalenaEditor::showMenu (juce::Component& target, juce::PopupMenu menu, std::function<void (int)> chosen)
{
    helpCard.clear();
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target),
                        [safe = juce::Component::SafePointer<GalenaEditor> (this), chosen] (int result)
                        {
                            if (safe != nullptr && result > 0)
                                chosen (result);
                        });
}

juce::PopupMenu GalenaEditor::settingsMenu() const
{
    juce::PopupMenu m;

    m.addSectionHeader ("Theme");
    const auto choice = userSettings::theme();
    m.addItem (themeItem + (int) ThemeChoice::dark, "Dark", true, choice == ThemeChoice::dark);
    m.addItem (themeItem + (int) ThemeChoice::light, "Light", true, choice == ThemeChoice::light);
    m.addItem (themeItem + (int) ThemeChoice::system, "System", true, choice == ThemeChoice::system);

    m.addSectionHeader ("Window size");
    for (int i = 0; i < (int) std::size (windowSizes); ++i)
    {
        const auto& s = windowSizes[i];
        m.addItem (sizeItem + i, juce::String (s.name) + "   " + juce::String (s.width) + times + juce::String (s.height), true,
                   getWidth() == s.width && getHeight() == s.height);
    }

    m.addSeparator();
    m.addItem (helpItem, "Help...");
    return m;
}

void GalenaEditor::performSettingsItem (int id)
{
    if (id >= themeItem && id <= themeItem + (int) ThemeChoice::system)
        setThemeChoice ((ThemeChoice) (id - themeItem));
    else if (id >= sizeItem && id < sizeItem + (int) std::size (windowSizes))
        setWindowSize (windowSizes[id - sizeItem].width, windowSizes[id - sizeItem].height);
    else if (id == helpItem)
        openHelp();
}

juce::PopupMenu GalenaEditor::presetMenu() const
{
    auto& pm = controller->getPresets();
    const auto& entries = pm.getEntries();
    const auto current = pm.getCurrentIndex();

    juce::PopupMenu m;
    juce::String category;

    for (int i = 0; i < (int) entries.size(); ++i)
    {
        const auto& e = entries[(size_t) i];
        const auto c = e.isFactory ? e.category : juce::String ("User");

        if (c != category)
        {
            m.addSectionHeader (c.isEmpty() ? juce::String ("Factory") : c);
            category = c;
        }

        m.addItem (i + 1, e.name, true, i == current);
    }

    m.addSeparator();
    if (pm.isCurrentUserPreset() && pm.isModified())
        m.addItem (saveItem, "Save");
    m.addItem (saveAsItem, "Save as...");
    m.addItem (renameItem, "Rename...", pm.isCurrentUserPreset() && current >= 0);
    m.addItem (deleteItem, "Delete...", pm.isCurrentUserPreset() && current >= 0);
    return m;
}

void GalenaEditor::performPresetItem (int id)
{
    auto& pm = controller->getPresets();
    const auto current = pm.getCurrentIndex();

    if (id >= 1 && id <= (int) pm.getEntries().size())
    {
        pm.load (id - 1);
        return;
    }

    if (id == saveItem && current >= 0)
    {
        // No status line to flash in: a failure says so in a dialog.
        if (const auto result = pm.saveUserPreset (pm.getCurrentName()); result.failed())
        {
            Dialog::Options o;
            o.title = "Preset not saved";
            o.message = result.getErrorMessage();
            o.confirmLabel = "Close";
            o.withCancel = false;
            dialog.open (o);
        }
    }
    else if (id == saveAsItem)
    {
        savePresetAs();
    }
    else if (id == renameItem && current >= 0)
    {
        Dialog::Options o;
        o.title = "Rename preset";
        o.message = "A new name for " + pm.getCurrentName() + ".";
        o.withTextField = true;
        o.initialText = pm.getCurrentName();
        o.confirmLabel = "Rename";
        o.onConfirm = [this, current] (const juce::String& name) -> juce::String
        {
            if (name.isEmpty())
                return "A preset needs a name.";
            const auto r = controller->getPresets().renameUserPreset (current, name);
            return r.wasOk() ? juce::String() : r.getErrorMessage();
        };
        dialog.open (o);
    }
    else if (id == deleteItem && current >= 0)
    {
        Dialog::Options o;
        o.title = "Delete preset";
        o.message = "Delete " + pm.getCurrentName() + "? Its file is removed from your user preset folder.";
        o.confirmLabel = "Delete";
        o.onConfirm = [this, current] (const juce::String&) -> juce::String
        {
            const auto r = controller->getPresets().deleteUserPreset (current);
            return r.wasOk() ? juce::String() : r.getErrorMessage();
        };
        dialog.open (o);
    }
}

void GalenaEditor::savePresetAs()
{
    auto& pm = controller->getPresets();

    Dialog::Options o;
    o.title = "Save preset";
    o.message = "Name your preset. It is stored as a file in your user preset folder, with the oversampling.";
    o.withTextField = true;
    o.initialText = pm.isCurrentUserPreset() ? pm.getCurrentName() : juce::String();
    o.confirmLabel = "Save";
    o.onConfirm = [this] (const juce::String& name) -> juce::String
    {
        auto& presets = controller->getPresets();

        if (name.isEmpty())
            return "A preset needs a name.";

        if (presets.userPresetExists (name))
        {
            Dialog::Options replace;
            replace.title = "Replace preset";
            replace.message = name + " exists. Replace it with the current sound?";
            replace.confirmLabel = "Replace";
            replace.onConfirm = [this, name] (const juce::String&) -> juce::String
            {
                const auto r = controller->getPresets().saveUserPreset (name);
                return r.wasOk() ? juce::String() : r.getErrorMessage();
            };
            dialog.open (replace);
            return {};
        }

        const auto r = presets.saveUserPreset (name);
        return r.wasOk() ? juce::String() : r.getErrorMessage();
    };
    dialog.open (o);
}

juce::PopupMenu GalenaEditor::abMenu() const
{
    juce::PopupMenu m;
    m.addItem (abCopyItem, controller->getAb().getActiveSlot() == 0 ? "Copy A to B" : "Copy B to A");
    return m;
}

void GalenaEditor::performAbItem (int id)
{
    // The slots are UI state, as the family's A/B keeps them: a copy is no undo step.
    if (id == abCopyItem)
        controller->getAb().copyActiveToOther();
}

void GalenaEditor::openHelp()
{
    helpCard.clear();
    Dialog::Options o;
    o.title = "Using Galena";
    o.message = "Drag a knob up or down; Shift drags finely and the wheel steps. Double-click a knob to reset it; Alt-click or "
                "Return types a value, right-click offers both. In the scope, drag either dashed line to set the Ceiling, "
                "double-click one to reset it. Learn listens while you play the loudest part and sets Input to bring its peak "
                "to 0 dBFS; click it again to stop. Tab moves between controls and the arrow keys change them. Rest the pointer "
                "on anything for a moment to see what it does; click a meter to reset its hold.";
    o.confirmLabel = "Close";
    o.withCancel = false;
    dialog.open (o);
}

} // namespace galena
