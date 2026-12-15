#pragma once

#include "common/testing/UiTestKit.h"
#include "common/ui/workbench/EditorShell.h"
#include "common/ui/workbench/UserSettings.h"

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
}

} // namespace myzel::testing::workbench
