#include "common/ui/workbench/EditorShell.h"

#include "common/ui/FocusReturn.h"
#include "common/ui/HostKeys.h"
#include "common/ui/workbench/ManualLook.h"
#include "common/ui/workbench/UserSettings.h"
#include "common/ui/workbench/Widgets.h"

namespace myzel::workbench
{

EditorShell::EditorShell (juce::AudioProcessor& p, Window w)
    : juce::AudioProcessorEditor (p),
      manualCard (manualCardLook (theme::current())),
      manualHelp (*this, manualCard, manualCardWidth),
      window (std::move (w))
{
    addChildComponent (manualCard);
    manualHelp.valueOf = [this] (const juce::Component* source, const ui::ManualHelp::Topic& t)
    {
        return helpValueFor (source, { t.title, t.text, t.id });
    };
    // A display (a scope, a timeline: tall, and no button) leaves no room beside it in a small window; a button,
    // however large (Calcite's panels), is never covered.
    manualHelp.mayCover = [] (const juce::Component& source)
    {
        return source.getHeight() > largePart && dynamic_cast<const juce::Button*> (&source) == nullptr;
    };
    manualHelp.onOpenChanged = [this] (bool open) { manualCardChanged (open); };
    manualHelp.setEnabled (window.manualCard);

    applyTheme();
    setLookAndFeel (&look);
    setOpaque (true);
    setFocusContainerType (FocusContainerType::keyboardFocusContainer);
    setWantsKeyboardFocus (true);   // with no control in focus: a host's wrapper would swallow undo and F1
    setMouseClickGrabsKeyboardFocus (false);   // a click on the background leaves the host its keys

    themeEvents->addChangeListener (this);
    juce::Desktop::getInstance().addDarkModeSettingListener (this);
    addComponentListener (this);
}

EditorShell::~EditorShell()
{
    closing();
}

void EditorShell::closing()
{
    if (closed)
        return;
    closed = true;

    // A focused part going with the editor hands its focus on, and the help it reports would reach a part already gone.
    if (hasKeyboardFocus (true))
        juce::Component::unfocusAllComponents();

    // JUCE leaves a menu open when its target goes.
    juce::PopupMenu::dismissAllActiveMenus();

    if (session != nullptr)
        session->removeListener (this);
    cancelPendingUpdate();
    if (isTimerRunning())
        timerCallback();

    removeComponentListener (this);
    juce::Desktop::getInstance().removeDarkModeSettingListener (this);
    themeEvents->removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void EditorShell::restoreWindowSize()
{
    setResizable (true, true);
    applyLimits();

    const auto stored = userSettings::windowSize (window.name);
    const auto valid = stored.getWidth() >= window.minWidth && stored.getHeight() >= window.minHeight;
    baseWidth = valid ? std::min (stored.getWidth(), window.maxWidth) : window.defaultWidth;
    setSize (baseWidth + extraWidth (baseWidth), valid ? std::min (stored.getHeight(), window.maxHeight) : window.defaultHeight);
}

void EditorShell::applyLimits()
{
    setResizeLimits (window.minWidth + extraWidth (window.minWidth), window.minHeight,
                     window.maxWidth + extraWidth (window.maxWidth), window.maxHeight);
}

int EditorShell::baseWidthOf (int width) const
{
    // The largest base whose window fits the width: base + extraWidth (base) only grows with base.
    auto lo = window.minWidth, hi = window.maxWidth;
    while (lo < hi)
    {
        const auto mid = (lo + hi + 1) / 2;
        if (mid + extraWidth (mid) <= width)
            lo = mid;
        else
            hi = mid - 1;
    }
    return lo;
}

void EditorShell::extraWidthChanged()
{
    const auto base = baseWidth > 0 ? baseWidth : baseWidthOf (getWidth());
    applyLimits();
    setSize (base + extraWidth (base), getHeight());
    baseWidth = base;
}

void EditorShell::followSession (juce::ValueTree& state)
{
    session = &state;
    session->addListener (this);
}

double EditorShell::frameStep (double timeSeconds) noexcept
{
    const auto dt = frameTime < 0.0 ? (1.0 / 60.0) : juce::jlimit (0.0, 0.1, timeSeconds - frameTime);
    frameTime = timeSeconds;

    if (lingering != nullptr)
    {
        lingerLeft = keepsHelp() ? (double) helpLinger() : lingerLeft - dt;
        if (lingerLeft <= 0.0)
            endLinger();
    }
    manualHelp.refreshValue();
    return dt;
}

//==============================================================================
void EditorShell::applyTheme()
{
    theme::apply (theme::resolve (userSettings::theme()));
    look.refresh();
    manualCard.setLook (manualCardLook (theme::current()));
    themeApplied();
    repaint();
}

void EditorShell::followThemeFile (double dt)
{
    themeAge += dt;
    if (themeAge < 1.0)
        return;

    themeAge = 0.0;
    if (theme::resolve (userSettings::theme()) != theme::currentName())
        applyTheme();
}

void EditorShell::setThemeChoice (ThemeChoice choice)
{
    userSettings::setTheme (choice);
    themeEvents->sendSynchronousChangeMessage();
}

void EditorShell::changeListenerCallback (juce::ChangeBroadcaster*)
{
    applyTheme();
}

void EditorShell::darkModeSettingChanged()
{
    if (userSettings::theme() == ThemeChoice::system)
        applyTheme();
}

//==============================================================================
void EditorShell::setWindowSize (int width, int height)
{
    baseWidth = juce::jlimit (window.minWidth, window.maxWidth, width);
    setSize (baseWidth + extraWidth (baseWidth), juce::jlimit (window.minHeight, window.maxHeight, height));
    timerCallback();
}

void EditorShell::componentMovedOrResized (juce::Component&, bool, bool wasResized)
{
    // The size is the user's: saved once resizing settles.
    if (wasResized && getWidth() > 0 && getHeight() > 0)
    {
        baseWidth = baseWidthOf (getWidth());
        startTimer (600);
    }
}

void EditorShell::timerCallback()
{
    stopTimer();
    userSettings::setWindowSize ({ baseWidthOf (getWidth()), getHeight() }, window.name);
}

//==============================================================================
void EditorShell::valueTreeRedirected (juce::ValueTree&)
{
    // A session a host restored off the message thread (JUCE's LV2 wrapper does) is taken in here, perhaps in the
    // middle of an edit or of this editor's constructor: followed a message later.
    if (! plugin::SessionSnapshot::isAdopting())
        sessionRestored();
    else
        triggerAsyncUpdate();
}

void EditorShell::handleAsyncUpdate()
{
    sessionRestored();
}

//==============================================================================
void EditorShell::showMenu (juce::Component& target, juce::PopupMenu menu, std::function<void (int)> chosen)
{
    manualHelp.close();
    menuOpening();
    openMenu (std::move (menu), juce::PopupMenu::Options().withTargetComponent (&target),
              [safe = juce::Component::SafePointer<EditorShell> (this), chosen] (int result)
              {
                  if (safe != nullptr && result > 0)
                      chosen (result);
              });
}

juce::PopupMenu EditorShell::settingsMenu() const
{
    juce::PopupMenu m;
    addSettingsSections (m);

    m.addSectionHeader ("Theme");
    const auto choice = userSettings::theme();
    m.addItem (themeItem + (int) ThemeChoice::dark, "Dark", true, choice == ThemeChoice::dark);
    m.addItem (themeItem + (int) ThemeChoice::light, "Light", true, choice == ThemeChoice::light);
    m.addItem (themeItem + (int) ThemeChoice::system, "System", true, choice == ThemeChoice::system);

    m.addSectionHeader ("Window size");
    const juce::String times (juce::CharPointer_UTF8 (" \xc3\x97 "));
    for (int i = 0; i < (int) window.sizes.size(); ++i)
    {
        const auto& s = window.sizes[(size_t) i];
        m.addItem (sizeItem + i, juce::String (s.name) + "   " + juce::String (s.width) + times + juce::String (s.height), true,
                   baseWidthOf (getWidth()) == s.width && getHeight() == s.height);
    }

    if (window.help || window.manualItem)
        m.addSeparator();
    if (window.help)
        m.addItem (helpItem, "Help...");
    if (window.manualItem)
        m.addItem (manualItem, juce::String (juce::CharPointer_UTF8 ("Manual \xe2\x86\x97")));
    return m;
}

void EditorShell::performSettingsItem (int id)
{
    if (performSettingsSection (id))
        return;

    if (id >= themeItem && id <= themeItem + (int) ThemeChoice::system)
        setThemeChoice ((ThemeChoice) (id - themeItem));
    else if (id >= sizeItem && id < sizeItem + (int) window.sizes.size())
        setWindowSize (window.sizes[(size_t) (id - sizeItem)].width, window.sizes[(size_t) (id - sizeItem)].height);
    else if (id == helpItem && window.help)
    {
        manualHelp.close();
        openHelp();
    }
    else if (id == manualItem && window.manualItem)
        openManualOnline (window.manualAnchor);
}

//==============================================================================
void EditorShell::showHelp (const juce::Component* source, const HelpText& help, bool fromFocus)
{
    // Another control under the pointer: the help that lingered goes first, as it would have at once.
    if (! fromFocus && lingering != nullptr && lingering.getComponent() != source)
        endLinger();
    if (! fromFocus && lingering.getComponent() == source)
        lingering = nullptr;
    manualHelp.setFollowDelay (juce::roundToInt (1000.0 * manualFollowDelay()));
    manualHelp.shown (source, { help.id, help.title, help.text }, fromFocus);
    helpShown (source, help, fromFocus);
}

void EditorShell::hideHelp (const juce::Component* source, bool fromFocus)
{
    if (! fromFocus && helpLinger() > 0.0f && source != nullptr)
    {
        // The help lingers for the status line, but a control the pointer left no longer waits to take the card.
        manualHelp.cancelFollow (source);
        if (lingering != nullptr && lingering.getComponent() != source)
            endLinger();
        lingering = const_cast<juce::Component*> (source);
        lingerLeft = helpLinger();
        return;
    }
    manualHelp.hidden (source, fromFocus);
    helpHidden (source, fromFocus);
}

void EditorShell::endLinger()
{
    const juce::Component* source = lingering.getComponent();
    lingering = nullptr;
    if (source != nullptr)
    {
        manualHelp.hidden (source, false);
        helpHidden (source, false);
    }
}

void EditorShell::releaseHelp()
{
    if (lingering != nullptr && ! keepsHelp())
        endLinger();
}

bool EditorShell::hasManual (const HelpText& help) const
{
    return manualHelp.isEnabled() && ui::ManualHelp::linkFor (help.id).has_value();
}

void EditorShell::openManual (const juce::Component* source, const HelpText& help, bool fromKeyboard)
{
    manualHelp.open (source, { help.id, help.title, help.text }, fromKeyboard);
}

void EditorShell::openManualOnline (const std::string& anchor)
{
    if (manualCard.openUrl != nullptr)
        manualCard.openUrl (juce::String::fromUTF8 (manual::PluginManual::get().url (anchor).c_str()));
}

juce::String EditorShell::helpValueFor (const juce::Component* source, const HelpText& help) const
{
    if (source != nullptr)
        if (const auto v = helpValue (*source); v.isNotEmpty())
            return v;

    // A part that is no control of the kit's (a display's line) reports its parameter's help.
    for (auto* p : processor.getParameters())
        if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (p); withId != nullptr && withId->paramID == help.id)
            return withMinus (p->getCurrentValueAsText());
    return {};
}

bool EditorShell::keyPressed (const juce::KeyPress& key)
{
    // F1 and, while the card is open, Escape; the card closes before anything dismiss() closes.
    if (manualHelp.handleKey (key) || ui::tabIntoEditor (*this, key) || ui::isDeletion (key) || ui::isSpentFieldUndo (key))
        return true;

    if (auto* c = history(); c != nullptr && ui::isUndoOrRedo (key))
    {
        const auto redo = key.getModifiers().isShiftDown() || juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) key.getKeyCode()) == 'Y';
        redo ? c->redo() : c->undo();
        return true;
    }

    return key == juce::KeyPress::escapeKey && dismiss();
}

} // namespace myzel::workbench
