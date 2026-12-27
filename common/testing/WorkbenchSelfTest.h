#pragma once

#include "common/testing/HostKeyTest.h"
#include "common/testing/UiTestKit.h"
#include "common/ui/workbench/Dialog.h"
#include "common/ui/workbench/EditorShell.h"
#include "common/ui/workbench/ManualLook.h"
#include "common/ui/workbench/UserSettings.h"
#include "common/ui/workbench/Widgets.h"
#include "common/ui/workbench/WorkbenchLook.h"

#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

namespace myzel::testing::workbench
{

/** What the shared checks of a workbench editor's shell need to know (common/DESIGN.md, Workbench, Editor shell). */
struct ShellSpec
{
    const char* title;                  // the section's heading in the report
    juce::String editorName {};         // the settings' editor name, where one brand has two editors
    int openWidth, openHeight;          // with no size stored
    int minWidth, minHeight;
    bool help = true;                   // ⚙ › Help...
    const char* undoParameter = nullptr; // a parameter the undo keys' check edits; none: the keys stay the host's
};

namespace detail
{
    inline int ticked (const juce::PopupMenu& menu, int id)
    {
        for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();)
            if (it.getItem().itemID == id)
                return it.getItem().isTicked ? 1 : 0;

        return -1;
    }

    inline juce::String sessionText (juce::AudioProcessor& p)
    {
        juce::MemoryBlock block;
        p.getStateInformation (block);
        if (auto xml = juce::AudioProcessor::getXmlFromBinary (block.getData(), (int) block.getSize()))
            return xml->toString();
        return block.toString();
    }

    inline juce::String text (const char* what, const juce::String& detail)
    {
        return juce::String::fromUTF8 (what) + " (" + detail + ")";
    }

    inline void expect (bool ok, const char* what) { check (ok, what); }
    inline void expect (bool ok, const juce::String& what) { check (ok, what.toRawUTF8()); }

    inline bool command (juce::Component& c, int key, juce::ModifierKeys mods = {})
    {
        return c.keyPressed (juce::KeyPress (key, mods.withFlags (juce::ModifierKeys::commandModifier), 0));
    }
}

/**
    The contrast of every pairing an editor draws, in both themes: the lane palette's (the kit's `theme::contrastPairs`)
    and the plugin's own (`ownPairs (tokens)`), text at 4.5:1, marks at 3:1; then the palette's rules (common/DESIGN.md,
    Workbench, Lane palette).
*/
template <typename OwnPairs>
void checkContrast (OwnPairs&& ownPairs)
{
    namespace wb = myzel::workbench;
    using detail::expect;
    std::printf ("Contrast (the lane palette's pairs and the plugin's own: 4.5:1 for text, 3:1 for marks)\n");

    for (const auto name : { wb::ThemeName::dark, wb::ThemeName::light })
    {
        const auto& t = wb::theme::tokens (name);
        auto pairs = wb::theme::contrastPairs (t);
        const auto lane = pairs.size();
        for (auto& pair : std::vector<wb::theme::ContrastPair> (ownPairs (t)))
            pairs.push_back (std::move (pair));

        juce::StringArray failed;
        juce::String closest;
        auto margin = 1.0e9;
        for (const auto& pair : pairs)
        {
            const auto ratio = wb::theme::contrast (pair.foreground, pair.background);
            if (ratio < pair.minimum)
                failed.add (pair.what + " " + juce::String (ratio, 2));
            if (ratio / pair.minimum < margin)
            {
                margin = ratio / pair.minimum;
                closest = pair.what + " " + juce::String (ratio, 2) + ":1";
            }
        }

        expect (failed.isEmpty(), juce::String (name == wb::ThemeName::dark ? "Dark: " : "Light: ") + juce::String ((int) pairs.size()) + " pairs ("
                                      + juce::String ((int) lane) + " the lane's) meet their ratio (closest: " + closest + ")"
                                      + (failed.isEmpty() ? juce::String() : "; " + failed.joinIntoString ("; ")));
        std::printf ("    the waveform's RMS core against its peak %.2f:1 (noted: a tone inside the peak, not a mark)\n",
                     wb::theme::contrast (t.signalCore, t.signal));
    }

    const auto& dark = wb::theme::tokens (wb::ThemeName::dark);
    const auto& light = wb::theme::tokens (wb::ThemeName::light);
    expect (dark.accentFill == juce::Colour (0xfff0b44c) && light.accentText == juce::Colour (0xff8f5600) && light.accentFill != light.accentText,
            "the lane's accent: amber, its ink split from its fill in Light");
    expect (std::abs (dark.caution.getHue() - dark.accentFill.getHue()) > 0.05f && dark.secondText != dark.accentText,
            "caution and the second accent apart from the accent");

    auto apart = true;
    for (const auto* t : { &dark, &light })
        for (const auto& c : t->categories)
            apart = apart && c.fill != t->accentFill && c.fill != t->secondFill && c.text != t->caution;
    expect (apart && &dark.category (wb::Tokens::categoryCount) == &dark.category (0) && &dark.category (-1) == &dark.category (wb::Tokens::categoryCount - 1),
            "six categorical colours apart from the accents and caution; a seventh item cycles to the first");
}

namespace detail
{
    /** The menus open now, the first opened first. */
    inline std::vector<juce::Component*> menuWindows (const juce::Component& editor)
    {
        std::vector<juce::Component*> found;
        auto& desktop = juce::Desktop::getInstance();
        for (int i = 0; i < desktop.getNumComponents(); ++i)
            if (auto* c = desktop.getComponent (i); c != &editor && c->isVisible() && c->getName() == "menu")
                found.push_back (c);
        return found;
    }

    /** Whether the ring's colour runs along all four sides of the component, half way along each. */
    inline bool ringOnEverySide (juce::Component& c, juce::Colour ink)
    {
        constexpr auto scale = 2.0f;
        const auto image = c.createComponentSnapshot (c.getLocalBounds(), true, scale);
        const auto w = image.getWidth(), h = image.getHeight();
        const auto near = [&] (juce::Point<int> from, juce::Point<int> step)
        {
            for (int i = 0; i < juce::roundToInt (6.0f * scale); ++i)
            {
                const auto p = image.getPixelAt (from.x + step.x * i, from.y + step.y * i);
                if (std::abs (p.getRed() - ink.getRed()) + std::abs (p.getGreen() - ink.getGreen()) + std::abs (p.getBlue() - ink.getBlue()) < 40)
                    return true;
            }
            return false;
        };
        return near ({ w / 2, 0 }, { 0, 1 }) && near ({ w / 2, h - 1 }, { 0, -1 }) && near ({ 0, h / 2 }, { 1, 0 }) && near ({ w - 1, h / 2 }, { -1, 0 });
    }
}

/** The editor's menus open in the kit's look, submenus too, in both themes, and close with the editor. */
template <typename Editor, typename Processor>
void checkMenus (Processor& p)
{
    namespace wb = myzel::workbench;
    using detail::expect;
    const auto before = wb::theme::currentName();

    for (const auto name : { wb::ThemeName::dark, wb::ThemeName::light })
    {
        auto editor = std::make_unique<Editor> (p);
        editor->addToDesktop (0);
        editor->setVisible (true);
        wb::theme::apply (name);

        juce::PopupMenu sub, menu;
        sub.addItem (2, "Inner");
        menu.addSubMenu ("More", sub);
        menu.addItem (1, "Item");
        editor->showMenu (*editor, menu, [] (int) {});
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        if (auto windows = detail::menuWindows (*editor); ! windows.empty())
        {
            windows.front()->keyPressed (juce::KeyPress (juce::KeyPress::downKey));
            windows.front()->keyPressed (juce::KeyPress (juce::KeyPress::rightKey));
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        }

        const auto windows = detail::menuWindows (*editor);
        auto styled = windows.size() == 2;
        for (auto* w : windows)
            styled = styled && &w->getLookAndFeel() == &editor->getLookAndFeel()
                     && w->createComponentSnapshot (w->getLocalBounds()).getPixelAt (2, 2) == wb::theme::tokens (name).raised;
        expect (styled, juce::String (name == wb::ThemeName::dark ? "Dark" : "Light") + ": a menu and its submenu open in the kit's look");

        editor.reset();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        juce::Component none;
        expect (detail::menuWindows (none).empty(), "an editor closing with a menu open takes the menu with it");
    }
    wb::theme::apply (before);
}

/** The kit's keyboard focus: a ring on every side of a control, and a dialog that gives the focus back. */
inline void checkFocus()
{
    namespace wb = myzel::workbench;
    using detail::expect;

    wb::WorkbenchLook look;
    juce::Component window;
    window.setLookAndFeel (&look);
    wb::ToolButton first ("First", wb::Icon::none, "First"), second ("Second", wb::Icon::none, "Second");
    wb::FilledButton filled ("Filled");
    wb::Dialog dialog;
    window.setSize (500, 400);
    first.setBounds (10, 10, 60, 24);
    second.setBounds (80, 10, 60, 24);
    filled.setBounds (150, 10, 80, 24);
    dialog.setBounds (window.getLocalBounds());
    for (auto* b : std::initializer_list<juce::Component*> { &first, &second, &filled })
        window.addAndMakeVisible (b);
    window.addChildComponent (dialog);
    window.addToDesktop (0);
    window.setVisible (true);

    const auto& t = wb::theme::current();
    second.grabKeyboardFocus();
    expect (second.hasKeyboardFocus (false) && detail::ringOnEverySide (second, t.focus), "a button's focus ring shows on all four sides");
    filled.grabKeyboardFocus();
    expect (filled.hasKeyboardFocus (false) && detail::ringOnEverySide (filled, t.onAccent), "a filled button's ring shows inside its fill");

    const auto openAndClose = [&]
    {
        dialog.open ({ .title = "Title", .message = "Message" });
        const auto taken = dialog.hasKeyboardFocus (true);
        dialog.close();
        return taken;
    };
    second.grabKeyboardFocus();
    expect (openAndClose() && second.hasKeyboardFocus (false), "a dialog gives the focus back to the control that had it");
    window.setWantsKeyboardFocus (true);
    window.grabKeyboardFocus();
    expect (openAndClose() && window.hasKeyboardFocus (false), "with no control in focus before, none is after a dialog");
    window.setLookAndFeel (nullptr);
}

/**
    The shell's checks, on editors of their own: the window (opening size, limits, ⚙ › Window size, the size
    a user setting under the editor's name and never in the session), the theme (⚙ › Theme, ticked, a user
    setting never in the session, a new editor opens in it, System follows the desktop), Help, the keys
    (Escape with nothing open, undo and redo through the controller or left to the host) and closing with a
    part in keyboard focus. Leaves the stored size at the opening size and the theme as it found it.
*/
template <typename Editor, typename Processor>
void checkShell (Processor& p, const ShellSpec& spec)
{
    namespace wb = myzel::workbench;
    using detail::expect;
    using detail::text;
    std::printf ("%s\n", spec.title);

    wb::userSettings::setWindowSize ({}, spec.editorName);
    {
        Editor editor (p);
        const auto size = juce::String (editor.getWidth()) + " x " + juce::String (editor.getHeight());
        expect (editor.getWidth() == spec.openWidth && editor.getHeight() == spec.openHeight, text ("opens at its default size with none stored", size));

        auto* c = editor.getConstrainer();
        expect (c != nullptr && c->getMinimumWidth() == spec.minWidth && c->getMinimumHeight() == spec.minHeight && c->getFixedAspectRatio() <= 0.0,
                text ("resizes freely from its minimum, no fixed aspect", juce::String (spec.minWidth) + " x " + juce::String (spec.minHeight)));

        juce::StringArray wrong;
        for (int i = 0; i < (int) std::size (Editor::windowSizes); ++i)
        {
            const auto& s = Editor::windowSizes[i];
            editor.performSettingsItem (wb::EditorShell::sizeItem + i);
            if (editor.getWidth() != s.width || editor.getHeight() != s.height || wb::userSettings::windowSize (spec.editorName) != juce::Rectangle<int> (s.width, s.height)
                || detail::ticked (editor.settingsMenu(), wb::EditorShell::sizeItem + i) != 1)
                wrong.add (s.name);
        }
        expect (wrong.isEmpty(), text ("⚙ › Window size sets each size, ticks it and stores it under the editor's name", wrong.isEmpty() ? "every size" : wrong.joinIntoString (", ")));
        expect (! detail::sessionText (p).contains ("indowWidth"), "the window size is not in the session");

        editor.setWindowSize (1, 1);
        expect (editor.getWidth() == spec.minWidth && editor.getHeight() == spec.minHeight, "setWindowSize stops at the minimum");
        editor.setWindowSize (Editor::windowSizes[0].width, Editor::windowSizes[0].height);
        expect (detail::ticked (editor.settingsMenu(), wb::EditorShell::helpItem) == (spec.help ? 0 : -1), spec.help ? "⚙ offers Help" : "⚙ offers no Help");
    }
    {
        Editor second (p);
        expect (second.getWidth() == Editor::windowSizes[0].width && second.getHeight() == Editor::windowSizes[0].height, "a new editor opens at the user's size");
    }

    const auto before = wb::userSettings::theme();
    {
        Editor editor (p);
        juce::StringArray wrong;
        for (auto choice : { wb::ThemeChoice::light, wb::ThemeChoice::dark })
        {
            editor.performSettingsItem (wb::EditorShell::themeItem + (int) choice);
            const auto name = choice == wb::ThemeChoice::light ? wb::ThemeName::light : wb::ThemeName::dark;
            if (wb::theme::currentName() != name || wb::userSettings::theme() != choice || detail::ticked (editor.settingsMenu(), wb::EditorShell::themeItem + (int) choice) != 1)
                wrong.add (wb::theme::toString (choice));
        }
        expect (wrong.isEmpty(), text ("⚙ › Theme applies Dark and Light, ticks them and stores them", wrong.isEmpty() ? "both" : wrong.joinIntoString (", ")));

        editor.performSettingsItem (wb::EditorShell::themeItem + (int) wb::ThemeChoice::light);
        expect (! detail::sessionText (p).contains ("theme"), "the theme is not in the session");
        {
            wb::theme::apply (wb::ThemeName::dark);
            Editor second (p);
            expect (wb::theme::currentName() == wb::ThemeName::light, "a new editor opens in the user's theme");
        }

        editor.performSettingsItem (wb::EditorShell::themeItem + (int) wb::ThemeChoice::system);
        const auto desktop = juce::Desktop::getInstance().isDarkModeActive() ? wb::ThemeName::dark : wb::ThemeName::light;
        expect (wb::theme::currentName() == desktop, "System follows the desktop where JUCE can read it");
        editor.performSettingsItem (wb::EditorShell::themeItem + (int) before);
    }

    {
        Editor editor (p);
        expect (! editor.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)), "Escape with nothing open is left to the host");

        if constexpr (requires { editor.getController(); })
        {
            if (spec.undoParameter != nullptr)
            {
                auto& c = editor.getController();
                const auto id = spec.undoParameter;
                const auto start = c.normalised (id);
                const auto moved = start < 0.5f ? 0.9f : 0.1f;
                c.setNormalised (id, moved);
                const auto edited = c.normalised (id);

                detail::command (editor, 'z');
                const auto undone = c.normalised (id);
                detail::command (editor, 'z', juce::ModifierKeys::shiftModifier);
                const auto redone = c.normalised (id);
                detail::command (editor, 'z');
                detail::command (editor, 'y');
                const auto redoneByY = c.normalised (id);
                detail::command (editor, 'z');

                auto same = [] (float a, float b) { return std::abs (a - b) < 1.0e-4f; };
                expect (! same (edited, start) && same (undone, start) && same (redone, edited) && same (redoneByY, edited),
                        "⌘Z undoes, ⇧⌘Z and ⌘Y redo, through the controller");
            }
        }

        if (spec.undoParameter == nullptr)
            expect (! detail::command (editor, 'z'), "⌘Z is left to the host: the editor keeps no history");
    }

    wb::userSettings::setWindowSize ({ spec.openWidth, spec.openHeight }, spec.editorName);
    {
        auto editor = std::make_unique<Editor> (p);
        editor->addToDesktop (0);
        editor->setVisible (true);
        std::unique_ptr<juce::ComponentTraverser> traverser (editor->createKeyboardFocusTraverser());
        if (auto* first = traverser != nullptr ? traverser->getDefaultComponent (editor.get()) : nullptr)
            first->grabKeyboardFocus();
        const auto focused = editor->hasKeyboardFocus (true);
        editor.reset();
        expect (focused && juce::Component::getCurrentlyFocusedComponent() == nullptr,
                "an editor on the desktop closes with a part in keyboard focus, and the focus goes with it");
    }

    {
        Editor editor (p);
        juce::Component host;   // as a plugin format wraps it
        host.setSize (editor.getWidth(), editor.getHeight());
        host.addAndMakeVisible (editor);
        host.addToDesktop (0);
        host.setVisible (true);
        juce::Component::unfocusAllComponents();
        host.grabKeyboardFocus();
        expect (editor.hasKeyboardFocus (false), "in a host's window the editor itself takes the keys, with no ring on a control");

        const auto controls = editor.createKeyboardFocusTraverser()->getAllComponents (&editor);
        const auto reached = [&] (juce::ModifierKeys mods)
        {
            editor.grabKeyboardFocus();
            host.getPeer()->handleKeyPress (juce::KeyPress (juce::KeyPress::tabKey, mods, 0));
            return juce::Component::getCurrentlyFocusedComponent();
        };
        expect (! controls.empty() && reached ({}) == controls.front() && reached (juce::ModifierKeys::shiftModifier) == controls.back(),
                "Tab goes on to its first control, Shift+Tab to its last");
    }

    checkMenus<Editor> (p);
    checkFocus();
    {
        Editor editor (p);
        checkHostKeys (editor);
    }
}

/** What the grown help card's checks need to know of an editor (common/DESIGN.md, Workbench, The manual card). */
struct ManualCardSpec
{
    const char* title;
    juce::String editorName {};
    juce::String sectionId, rowId;              // a control with a section of its own; one that links a table row
    juce::String dragId;                        // a knob the click-through check drags while the card is open
    juce::String toggleId;                      // a button a right-click must not press
    juce::StringArray moreIds {};               // help IDs of parts no kit control reports (a scope, a display's line)
    std::vector<juce::Rectangle<int>> sizes {}; // windows the card is placed in: the minimum and the default
};

namespace detail
{
    inline const myzel::workbench::HelpText* kitHelp (const juce::Component& c)
    {
        namespace wb = myzel::workbench;
        if (auto* control = dynamic_cast<const wb::Control*> (&c))
            return &control->getHelp();
        if (auto* button = dynamic_cast<const wb::HelpedButton*> (&c))
            return &button->getHelp();
        return nullptr;
    }

    template <typename Fn>
    void forEachKitControl (juce::Component& root, Fn&& fn)
    {
        for (auto* child : root.getChildren())
        {
            if (auto* h = kitHelp (*child); h != nullptr && h->title.isNotEmpty())
                fn (*child, *h);
            forEachKitControl (*child, fn);
        }
    }

    inline bool shownIn (const juce::Component& c, const juce::Component& root)
    {
        for (auto* p = &c; p != nullptr && p != &root; p = p->getParentComponent())
            if (! p->isVisible() || p->getWidth() <= 0 || p->getHeight() <= 0)
                return false;
        return true;
    }

    inline juce::Component* findKitControl (juce::Component& root, const juce::String& id, bool shownOnly = true)
    {
        juce::Component* found = nullptr;
        forEachKitControl (root, [&] (juce::Component& c, const myzel::workbench::HelpText& h)
        {
            if (found == nullptr && h.id == id && (! shownOnly || shownIn (c, root)))
                found = &c;
        });
        return found;
    }

    inline void mouse (juce::Component& top, juce::Point<int> where, juce::ModifierKeys mods)
    {
        if (auto* peer = top.getPeer())
            peer->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, where.toFloat(), mods,
                                    juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation,
                                    juce::Time::currentTimeMillis());
    }

    inline juce::String url (const std::string& anchor)
    {
        return juce::String::fromUTF8 (myzel::manual::PluginManual::get().url (anchor).c_str());
    }
}

/**
    The grown help card (#65), on an editor of its own: every kit control's help has an ID and the map an entry for
    it, and its card opens; F1 grows the help under the pointer and the one in keyboard focus; the pointer leaving
    keeps it, F1 again and Full manual ↗ open the section online (recorded, no browser); Escape, the × and a press
    elsewhere close it, and that press still reaches its control; See also swaps the section; the right-click
    item; placement inside the window and off the control at each size; the title over the section's heading; the
    card's contrast in both themes. Leaves the stored size at the last of spec.sizes.
*/
template <typename Editor, typename Processor>
void checkManualCard (Processor& p, const ManualCardSpec& spec)
{
    namespace wb = myzel::workbench;
    namespace mu = myzel::ui;
    using detail::expect;
    using detail::text;
    std::printf ("%s\n", spec.title);

    const auto f1 = juce::KeyPress (juce::KeyPress::F1Key);
    const auto escape = juce::KeyPress (juce::KeyPress::escapeKey);
    const auto standard = spec.sizes.back();
    wb::userSettings::setWindowSize (standard, spec.editorName);

    // xvfb starts the pointer over a window at the top left, where it would hover a control and own F1.
    const auto screen = juce::Desktop::getInstance().getDisplays().getTotalBounds (true);
    juce::Desktop::getInstance().getMainMouseSource().setScreenPosition ((screen.getBottomRight() - juce::Point<int> (1, 1)).toFloat());

    auto editor = std::make_unique<Editor> (p);
    editor->addToDesktop (0);
    editor->setVisible (true);
    double clock = 1.0e7;   // ahead of the vblank clock's times, so these frames advance whatever it drew last
    const auto frames = [&] (int n)
    {
        for (int i = 0; i < n; ++i)
            if constexpr (requires { editor->animateFrame (0.0); })
                editor->animateFrame (clock += 1.0 / 60.0);
    };
    const auto pump = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };
    frames (2);

    auto& card = editor->getManualCard();
    auto& help = editor->getManualHelp();
    juce::StringArray urls;
    card.openUrl = [&urls] (const juce::String& u) { urls.add (u); };

    {
        juce::StringArray noId, unmapped, noCard;
        int count = 0;
        detail::forEachKitControl (*editor, [&] (juce::Component& c, const wb::HelpText& h)
        {
            ++count;
            if (h.id.isEmpty())
                noId.addIfNotAlreadyThere (h.title);
            else if (! mu::ManualHelp::linkFor (h.id))
                unmapped.addIfNotAlreadyThere (h.id);
            else if (! editor->hasManual (h))
                noCard.addIfNotAlreadyThere (h.id);
            else if (detail::shownIn (c, *editor) ? ! help.open (&c, { h.id, h.title, h.text }, false)
                                                  : ! card.setContent ({ h.title, {}, h.text, *mu::ManualHelp::linkFor (h.id) }))
                noCard.addIfNotAlreadyThere (h.id);
        });
        for (const auto& id : spec.moreIds)
            if (! mu::ManualHelp::linkFor (id))
                unmapped.addIfNotAlreadyThere (id);
        help.close();
        expect (count > 0 && noId.isEmpty() && unmapped.isEmpty() && noCard.isEmpty(),
                text ("every kit control's help has an ID, the map an entry and the manual its section or row",
                      juce::String (count) + " controls"
                          + (noId.isEmpty() ? juce::String() : "; no ID: " + noId.joinIntoString (", "))
                          + (unmapped.isEmpty() ? juce::String() : "; not in the map: " + unmapped.joinIntoString (", "))
                          + (noCard.isEmpty() ? juce::String() : "; no card: " + noCard.joinIntoString (", "))));
    }

    auto* sectioned = detail::findKitControl (*editor, spec.sectionId);
    auto* row = detail::findKitControl (*editor, spec.rowId);
    expect (sectioned != nullptr && row != nullptr, text ("the controls the card's checks use are shown", spec.sectionId + ", " + spec.rowId));
    if (sectioned == nullptr || row == nullptr)
        return;

    const auto sectionHelp = *detail::kitHelp (*sectioned);
    const auto sectionLink = *mu::ManualHelp::linkFor (spec.sectionId);
    editor->showHelp (sectioned, sectionHelp, false);
    const auto used = editor->keyPressed (f1);
    expect (used && help.isOpen() && help.source() == sectioned && card.shownAnchor() == sectionLink.anchor && ! card.showsRow()
                && card.getContent().title == sectionHelp.title && card.shownHeading().isNotEmpty(),
            text ("F1 grows the help under the pointer into its section", sectionHelp.title + " › " + card.shownHeading()));
    editor->hideHelp (sectioned, false);
    frames (60);
    expect (help.isOpen(), "the pointer leaving keeps the card open");

    editor->keyPressed (f1);
    expect (urls.size() == 1 && urls[0] == detail::url (sectionLink.anchor), text ("F1 again opens the section online", urls.isEmpty() ? juce::String ("nothing") : urls[0]));
    card.getFullManualLink().triggerClick();
    for (int tries = 0; tries < 60 && urls.size() < 2; ++tries)     // the click is a message; a busy machine brings it late
        pump (30);
    expect (urls.size() == 2 && urls[1] == urls[0] && help.isOpen(), "Full manual ↗ opens it too, and the card stays");

    if (auto links = card.getSeeAlsoLinks(); ! links.empty())
    {
        const auto before = card.shownAnchor();
        links.front()->triggerClick();
        pump (30);
        const auto inside = editor->getLocalBounds().contains (card.getBounds());
        const auto back = card.getSeeAlsoLinks();
        expect (card.shownAnchor() != before && inside && ! back.empty() && back.front()->getButtonText().isNotEmpty(),
                text ("See also swaps the section, the card stays in the window and offers its own back",
                      juce::String (before) + " › " + juce::String (card.shownAnchor())));
    }
    else
        expect (false, text ("the section control's entry has See also links", spec.sectionId));

    expect (editor->keyPressed (escape) && ! help.isOpen(), "Escape closes the card first");

    const auto rowHelp = *detail::kitHelp (*row);
    editor->showHelp (row, rowHelp, false);
    editor->keyPressed (f1);
    expect (help.isOpen() && card.showsRow() && card.getContent().tag.isNotEmpty(),
            text ("a control without a section of its own shows its table row, its value as the tag", rowHelp.title + " " + card.getContent().tag));
    if (auto* knob = dynamic_cast<wb::ValueControl*> (row))
    {
        auto& binding = knob->getBinding();
        const auto start = binding.position();
        binding.setAsEdit (start < 0.5f ? start + 0.2f : start - 0.2f);
        frames (1);
        const auto follows = card.getContent().tag == binding.text() && binding.text() != rowHelp.title;
        binding.setAsEdit (start);
        frames (1);
        expect (follows && card.getContent().tag == binding.text(), text ("the tag follows the value while open", binding.text()));
    }
    card.getCloseButton().triggerClick();
    pump (30);
    expect (! help.isOpen(), "the × closes it");
    editor->hideHelp (row, false);
    frames (60);

    // The open card follows the pointer once it rests on another control (the follow delay, ended here at once); a
    // pass moves nothing; resting on a control without an entry closes it.
    {
        help.open (sectioned, { sectionHelp.id, sectionHelp.title, sectionHelp.text }, false);
        editor->showHelp (row, rowHelp, false);
        const auto pending = help.isFollowPending();
        editor->hideHelp (row, false);
        frames (60);
        const auto passed = ! help.isFollowPending() && help.source() == sectioned;
        editor->showHelp (row, rowHelp, false);
        help.finishFollow();
        const auto area = editor->getLocalArea (row, row->getLocalBounds());
        expect (pending && passed && help.isOpen() && help.source() == row && card.getContent().title == rowHelp.title
                    && card.showsRow() && ! card.getBounds().intersects (area) && editor->getLocalBounds().contains (card.getBounds()),
                text ("resting on another control moves the card there, off it; a pass moves nothing",
                      juce::String (help.getFollowDelay()) + " ms, " + card.getContent().title + " " + card.getContent().tag));
        editor->hideHelp (row, false);
        editor->showHelp (sectioned, { sectionHelp.title, sectionHelp.text, {} }, false);
        help.finishFollow();
        expect (! help.isOpen(), "resting on a control without an entry closes the card");
        editor->hideHelp (sectioned, false);
        frames (60);
    }

    row->grabKeyboardFocus();
    const auto focused = row->hasKeyboardFocus (false);
    editor->keyPressed (f1);
    const auto cardFocus = card.hasKeyboardFocus (true);
    card.keyPressed (escape);
    expect (focused && cardFocus && ! help.isOpen() && row->hasKeyboardFocus (false),
            "F1 grows the help in keyboard focus; the card takes the focus and Escape gives it back");

    if (auto* knob = dynamic_cast<wb::ValueControl*> (detail::findKitControl (*editor, spec.dragId)))
    {
        auto& binding = knob->getBinding();
        const auto start = binding.position();
        editor->showHelp (sectioned, sectionHelp, false);
        editor->keyPressed (f1);
        const auto wasOpen = help.isOpen();
        const auto centre = editor->getLocalPoint (knob, knob->getLocalBounds().getCentre());
        const auto down = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier);
        detail::mouse (*editor, centre, down);
        for (int dy = 4; dy <= 40; dy += 4)
            detail::mouse (*editor, centre.translated (0, start < 0.5f ? -dy : dy), down);
        detail::mouse (*editor, centre.translated (0, start < 0.5f ? -40 : 40), {});
        const auto moved = std::abs (binding.position() - start) > 0.05f;
        expect (wasOpen && ! help.isOpen() && moved, text ("a press on another control closes the card and still reaches it: the drag turns the knob", binding.text()));
        binding.setAsEdit (start);
        editor->hideHelp (sectioned, false);
        frames (60);
    }
    else
        expect (false, text ("the drag check's knob is shown", spec.dragId));

    // The card follows its control through a resize (a host rescaling the window), and goes when the control does.
    {
        const auto first = spec.sizes.front();
        editor->setWindowSize (first.getWidth(), first.getHeight());
        frames (2);
        help.open (sectioned, { sectionHelp.id, sectionHelp.title, sectionHelp.text }, false);
        editor->setWindowSize (standard.getWidth(), standard.getHeight());
        frames (2);
        const auto area = editor->getLocalArea (sectioned, sectioned->getLocalBounds());
        const auto follows = help.isOpen() && ! card.getBounds().intersects (area)
                             && editor->getLocalBounds().contains (card.getBounds());
        sectioned->setVisible (false);
        help.place();
        const auto gone = ! help.isOpen();
        sectioned->setVisible (true);
        editor->resized();
        expect (follows && gone, "after a resize the card is placed from its control as it is now, and closes when it hides");
    }

    if (auto* button = dynamic_cast<wb::HelpedButton*> (detail::findKitControl (*editor, spec.toggleId)))
    {
        juce::PopupMenu menu;
        const auto added = wb::addManualItem (menu, *button, button->getHelp());
        juce::PopupMenu::MenuItemIterator it (menu);
        const auto item = it.next() ? it.getItem() : juce::PopupMenu::Item();
        expect (added && item.text == button->getHelp().title + " in the manual" && item.shortcutKeyDescription == "F1" && item.action != nullptr,
                text ("the right-click menu offers the manual, with F1 beside it", item.text));
        if (item.action != nullptr)
            item.action();
        expect (help.isOpen() && help.source() == button, "and opens the card");
        help.close();

        const auto state = button->getToggleState();
        const auto centre = editor->getLocalPoint (button, button->getLocalBounds().getCentre());
        const auto right = juce::ModifierKeys (juce::ModifierKeys::rightButtonModifier);
        detail::mouse (*editor, centre, right);
        detail::mouse (*editor, centre, {});
        pump (30);
        const auto shown = juce::PopupMenu::dismissAllActiveMenus();
        pump (30);
        expect (shown && button->getToggleState() == state, "a right-click on a button opens that menu and presses nothing");
    }
    else
        expect (false, text ("the right-click check's button is shown", spec.toggleId));

    // Every control the window shows, at each size, from the keyboard: inside the window at its width, at least the
    // compact card; off the control, but for a display the shell lets it cover (off its top edge then).
    for (const auto& size : spec.sizes)
    {
        editor->setWindowSize (size.getWidth(), size.getHeight());
        frames (2);
        juce::StringArray outside, over, small, covered, compact;
        auto lowest = 1 << 20;
        detail::forEachKitControl (*editor, [&] (juce::Component& c, const wb::HelpText& h)
        {
            if (! detail::shownIn (c, *editor) || ! help.open (&c, { h.id, h.title, h.text }, true))
                return;
            const auto r = card.getBounds();
            const auto area = editor->getLocalArea (&c, c.getLocalBounds());
            const auto width = std::min (wb::manualCardWidth, size.getWidth() - 2 * mu::cardPlacement::margin);
            if (! editor->getLocalBounds().contains (r) || r.getWidth() != width)
                outside.addIfNotAlreadyThere (h.id);
            if (r.intersects (area))
            {
                const auto edge = area.withHeight (std::min (area.getHeight(), (int) mu::cardPlacement::edge));
                if (help.mayCover == nullptr || ! help.mayCover (c) || r.intersects (edge))
                    over.addIfNotAlreadyThere (h.id);
                else
                    covered.addIfNotAlreadyThere (h.id);
            }
            if (r.getHeight() < card.compactHeight (width))
                small.addIfNotAlreadyThere (h.id);
            if (! card.showsSection())
                compact.addIfNotAlreadyThere (h.id);
            lowest = std::min (lowest, r.getHeight());
            help.close();
        });
        const auto where = juce::String (size.getWidth()) + " x " + juce::String (size.getHeight());
        const auto list = [] (const char* what, const juce::StringArray& ids)
        {
            return ids.isEmpty() ? juce::String() : "; " + juce::String (what) + ": " + ids.joinIntoString (", ");
        };
        expect (outside.isEmpty() && over.isEmpty() && small.isEmpty(),
                text ("the card sits inside the window at its width, off its control, never under the compact card",
                      where + ", lowest " + juce::String (lowest) + " px" + list ("compact", compact)
                          + list ("display covered", covered) + list ("outside", outside) + list ("over", over)
                          + list ("too small", small)));
    }

    {
        const auto& look = card.getLook();
        expect (look.titleFont.getHeight() > look.headingFont.getHeight() && look.titleFont.getHeight() > look.section.heading.getHeight(),
                text ("the card's title is larger than the section's heading",
                      juce::String (look.titleFont.getHeight(), 1) + " over " + juce::String (look.headingFont.getHeight(), 1)));

        for (const auto name : { wb::ThemeName::dark, wb::ThemeName::light })
        {
            const auto l = wb::manualCardLook (wb::theme::tokens (name));
            auto pairs = l.contrastPairs();
            for (auto& pair : l.section.contrastPairs())
                pairs.push_back (pair);
            juce::StringArray failed;
            for (const auto& pair : pairs)
                if (const auto ratio = mu::ManualLook::contrast (pair.foreground, pair.background); ratio < pair.minimum)
                    failed.add (pair.what + " " + juce::String (ratio, 2));
            expect (failed.isEmpty(), text (name == wb::ThemeName::dark ? "Dark: the card's pairs meet their ratio" : "Light: the card's pairs meet their ratio",
                                            juce::String ((int) pairs.size()) + " pairs" + (failed.isEmpty() ? juce::String() : "; " + failed.joinIntoString ("; "))));
        }
    }

    const auto theme = wb::userSettings::theme();
    editor->performSettingsItem (wb::EditorShell::themeItem + (int) wb::ThemeChoice::light);
    const auto followsLight = card.getLook().fill == wb::theme::tokens (wb::ThemeName::light).raised;
    editor->performSettingsItem (wb::EditorShell::themeItem + (int) wb::ThemeChoice::dark);
    expect (followsLight && card.getLook().fill == wb::theme::tokens (wb::ThemeName::dark).raised, "the card follows the theme");
    editor->performSettingsItem (wb::EditorShell::themeItem + (int) theme);

    editor->setWindowSize (standard.getWidth(), standard.getHeight());
    editor.reset();
    wb::userSettings::setWindowSize (standard, spec.editorName);
}

/** What the status line's manual link check needs: the line, its link in the line's coordinates, a control above it. */
template <typename Editor>
struct StatusLinkSpec
{
    const char* title;
    juce::String editorName;
    juce::Rectangle<int> size;
    juce::String controlId;
    std::function<juce::Component& (Editor&)> line;
    std::function<juce::Rectangle<float> (Editor&)> link;
};

/**
    The status line's Manual link reached the way a hand reaches it (#74): the real pointer (warped, so the window
    gets its own enter and exit events) on a control, then over the bare padding under it, then on the link, where
    the help stays past its linger, then a click on the link grows the card; off the line, the help goes.
*/
template <typename Editor, typename Processor>
void checkStatusLink (Processor& p, const StatusLinkSpec<Editor>& spec)
{
    using detail::expect;
    using detail::text;
    namespace wb = myzel::workbench;
    std::printf ("%s\n", spec.title);

    wb::userSettings::setWindowSize (spec.size, spec.editorName);
    auto editor = std::make_unique<Editor> (p);
    editor->addToDesktop (0);
    editor->setVisible (true);
    double clock = 1.0e7;   // ahead of the vblank clock's times, so these frames advance whatever it drew last
    const auto frames = [&] (int n)
    {
        for (int i = 0; i < n; ++i)
            editor->animateFrame (clock += 1.0 / 60.0);
    };
    const auto pump = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };
    const auto moveTo = [&] (juce::Point<int> local)
    {
        const auto screen = editor->localPointToGlobal (local).toFloat();
        juce::Desktop::getInstance().getMainMouseSource().setScreenPosition (screen);
        pump (80);
    };
    pump (100);
    frames (2);

    auto* control = detail::findKitControl (*editor, spec.controlId);
    auto& line = spec.line (*editor);
    expect (control != nullptr, text ("the control is shown", spec.controlId));
    if (control == nullptr)
        return;

    const auto area = editor->getLocalArea (control, control->getLocalBounds());
    const auto lineTop = editor->getLocalArea (&line, line.getLocalBounds()).getY();
    const juce::Point<int> padding (area.getCentreX(), lineTop - 3);
    auto* under = editor->getComponentAt (padding);
    const auto bare = under != nullptr && detail::kitHelp (*under) == nullptr;

    // The first move after the window opens can reach a loaded machine late (CI), so wait for it rather than a fixed time.
    moveTo (area.getCentre());
    frames (2);
    for (auto waited = 0; spec.link (*editor).isEmpty() && waited < 2000; waited += 20)
    {
        pump (20);
        frames (1);
    }
    const auto onControl = ! spec.link (*editor).isEmpty();

    moveTo (padding);
    frames (12);
    const auto crossing = ! spec.link (*editor).isEmpty();

    const auto linkArea = spec.link (*editor);
    const auto linkCentre = editor->getLocalPoint (&line, linkArea.getCentre().roundToInt());
    moveTo (linkCentre);
    frames (90);
    const auto held = ! spec.link (*editor).isEmpty();

    if (auto* peer = editor->getPeer())
    {
        const auto at = linkCentre.toFloat();
        const auto send = [&] (juce::ModifierKeys mods)
        {
            peer->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, at, mods,
                                    juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation,
                                    juce::Time::currentTimeMillis());
        };
        send (juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier));
        send ({});
    }
    pump (50);
    auto& help = editor->getManualHelp();
    const auto grown = help.isOpen() && help.source() == control;
    expect (bare && onControl && crossing && held && grown,
            text ("from the control over the bare padding onto the line, its Manual link holds and grows the card",
                  juce::String ("on the control ") + (onControl ? "linked" : "not linked") + ", padding "
                      + (bare ? "bare" : "a control") + ", crossing " + (crossing ? "kept" : "lost") + ", on the line "
                      + (held ? "held" : "lost") + ", click " + (grown ? "grew the card" : "did nothing")));

    editor->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
    moveTo (padding);
    frames (60);
    expect (spec.link (*editor).isEmpty() && ! help.hasCurrent(), "off the line, the help goes after its moment");

    editor.reset();
    pump (50);
}

} // namespace myzel::testing::workbench
