#include "common/ui/workbench/EditorShell.h"

#include "common/ui/workbench/UserSettings.h"

namespace myzel::workbench
{

EditorShell::EditorShell (juce::AudioProcessor& p, Window w)
    : juce::AudioProcessorEditor (p),
      window (std::move (w))
{
    applyTheme();
    setLookAndFeel (&look);
    setOpaque (true);
    setFocusContainerType (FocusContainerType::keyboardFocusContainer);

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
    setResizeLimits (window.minWidth, window.minHeight, window.maxWidth, window.maxHeight);

    const auto stored = userSettings::windowSize (window.name);
    const auto valid = stored.getWidth() >= window.minWidth && stored.getHeight() >= window.minHeight;
    setSize (valid ? std::min (stored.getWidth(), window.maxWidth) : window.defaultWidth,
             valid ? std::min (stored.getHeight(), window.maxHeight) : window.defaultHeight);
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
    return dt;
}

//==============================================================================
void EditorShell::applyTheme()
{
    theme::apply (theme::resolve (userSettings::theme()));
    look.refresh();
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
    setSize (juce::jlimit (window.minWidth, window.maxWidth, width), juce::jlimit (window.minHeight, window.maxHeight, height));
    timerCallback();
}

void EditorShell::componentMovedOrResized (juce::Component&, bool, bool wasResized)
{
    // The size is the user's: saved once resizing settles.
    if (wasResized && getWidth() > 0 && getHeight() > 0)
        startTimer (600);
}

void EditorShell::timerCallback()
{
    stopTimer();
    userSettings::setWindowSize ({ getWidth(), getHeight() }, window.name);
}

//==============================================================================
void EditorShell::valueTreeRedirected (juce::ValueTree&)
{
    // Hosts may restore a session off the message thread (JUCE's LV2 wrapper does); the editor follows on it.
    if (juce::MessageManager::existsAndIsCurrentThread())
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
    menuOpening();
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target),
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
                   getWidth() == s.width && getHeight() == s.height);
    }

    if (window.help)
    {
        m.addSeparator();
        m.addItem (helpItem, "Help...");
    }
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
        openHelp();
}

bool EditorShell::keyPressed (const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    const auto letter = juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) key.getKeyCode());

    if (auto* c = history(); c != nullptr && mods.isCommandDown() && (letter == 'Z' || letter == 'Y'))
    {
        letter == 'Y' || mods.isShiftDown() ? c->redo() : c->undo();
        return true;
    }

    return key == juce::KeyPress::escapeKey && dismiss();
}

} // namespace myzel::workbench
