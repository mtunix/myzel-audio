// The Sidebar's scenes and self-test checks (src/ui/DESIGN.md, Sidebar; Snapshot tool).

#include "OnePointer.h"
#include "Programme.h"
#include "Registry.h"

#include "dsp/engine/InstrumentModel.h"
#include "support/ProcessorRig.h"
#include "ui/Theme.h"
#include "ui/UiState.h"
#include "ui/views/sidebar/SidebarView.h"

#include <array>
#include <chrono>

#if JUCE_LINUX || JUCE_MAC
 #include <cstdlib>
#endif

namespace agate::snapshot
{

namespace
{
    using ui::BrowserPanel;
    using ui::GroupsPanel;
    using ui::SidebarView;
    using T = wb::ThemeChoice;
    namespace uistate = ui::uistate;

    SidebarView& sidebarOf (AgateEditor& e) { return dynamic_cast<SidebarView&> (e.getView (ui::ViewKind::sidebar)); }

    juce::File corpusFolder() { return juce::File (AGATE_TEST_DATA_DIR).getChildFile ("corpus"); }

    /** Board 01's groups: three velocity layers of zones three keys apart, a release group, rules on the middle one. */
    engine::Instrument boardInstrument()
    {
        auto instrument = testInstrument();
        instrument.meta.name = "Felt layers";
        instrument.groups.clear();

        const char* names[] { "Sustain p", "Sustain mf", "Sustain f" };
        const char* layer[] { "p", "mf", "f" };
        const int velocity[][2] { { 1, 42 }, { 43, 90 }, { 91, 127 } };
        for (int gi = 0; gi < 3; ++gi)
        {
            engine::Group g;
            g.id = juce::String::formatted ("g2000000%d", gi + 1);
            g.name = names[gi];
            g.tint = gi;
            for (int k = 0; k < 20; ++k)
            {
                const auto root = 37 + 3 * k;
                auto z = testing::zoneOf (juce::String::formatted ("z20%02d%04d", gi, k), "s00000006", root);
                z.name = juce::String ("felt_") + layer[gi] + "_" + juce::MidiMessage::getMidiNoteName (root, true, true, 3) + ".flac";
                z.keyLo = root - 1;
                z.keyHi = root + 1;
                z.velLo = velocity[gi][0];
                z.velHi = velocity[gi][1];
                z.oneShot = true;
                g.zones.push_back (z);
            }
            instrument.groups.push_back (g);
        }
        instrument.groups[1].rules.cc.push_back ({ 64, 0, 63 });
        instrument.groups[1].voiceLimit = 16;
        instrument.groups[1].crossfadeSource = engine::CrossfadeSource::cc;
        instrument.groups[1].crossfadeNumber = 1;

        engine::Group release;
        release.id = "g20000004";
        release.name = "Release";
        release.tint = 3;
        release.rules.trigger = engine::Trigger::release;
        release.output = 2;
        release.mute = true;
        for (int k = 0; k < 4; ++k)
        {
            auto z = testing::zoneOf (juce::String::formatted ("z2030%04d", k), "s00000004", 84 + 6 * k);
            z.name = "release_" + juce::String (k + 1) + ".flac";
            z.keyLo = 84 + 6 * k;
            z.keyHi = 89 + 6 * k;
            release.zones.push_back (z);
        }
        instrument.groups.push_back (release);
        engine::assignHandles (instrument);
        return instrument;
    }

    void useBoard (AgateProcessor& p, juce::ValueTree& ui)
    {
        p.setInstrumentData (boardInstrument(), {});
        if (! testing::waitUntilSettled (p))
            check (false, "the board's instrument loads");
        ui.setProperty (uistate::sidebarMode, "groups", nullptr);
    }

    /** The selection goes in once the editor has read the instrument (a session's IDs are checked against it). */
    void selectBoard (AgateEditor& e)
    {
        auto& m = e.getModel();
        m.selectGroups ({ "g20000002" });
        m.selectZones ({ "z20010009" });
        m.setScope (engine::UiScope::group);
    }

    Scene boardScene (const juce::String& name, T theme, std::function<void (AgateEditor&)> then = nullptr)
    {
        return scene (name, theme, useBoard, [then] (AgateEditor& e)
        {
            selectBoard (e);
            if (then != nullptr)
                then (e);
        });
    }

    void useBrowser (AgateProcessor&, juce::ValueTree& ui) { ui.setProperty (uistate::sidebarMode, "browser", nullptr); }

    /** The corpus as a place, listed, its headers read; then `rows` selected (the first one clicked: it previews). */
    void browseCorpus (AgateEditor& e, std::vector<int> rows, const juce::String& query = {})
    {
        auto* panel = sidebarOf (e).getBrowser();
        if (panel == nullptr)
        {
            check (false, "the Browser is made when the sidebar shows it");
            return;
        }
        auto& browser = e.getModel().browser();
        browser.addFavourite (corpusFolder());
        panel->openFolder (corpusFolder());
        if (query.isNotEmpty())
            panel->setSearch (query);

        const auto listed = [&]
        {
            if (! browser.finished() || browser.entries().empty())
                return false;
            for (const auto& entry : browser.entries())
                if (entry.kind != formats::browser::FileKind::folder && ! browser.info (entry.file).has_value())
                    return false;
            return true;
        };
        for (int i = 0; i < 800 && ! listed(); ++i)
            Rig::pump (10);
        check (listed(), "the corpus is listed and its headers read (" + juce::String ((int) browser.entries().size()) + " files)");

        if (! rows.empty() && rows.front() < (int) browser.entries().size())
        {
            panel->getFiles().onClick (rows.front(), BrowserPanel::fName, {});
            if (rows.size() > 1)
                panel->selectRows (rows);
        }
        Rig::pump (200);
    }

    int rowNamed (BrowserPanel& panel, const juce::String& part)
    {
        for (size_t i = 0; i < panel.rows().size(); ++i)
            if (panel.rows()[i].name.containsIgnoreCase (part))
                return (int) i;
        return 0;
    }

    std::vector<Scene> sidebarScenes()
    {
        std::vector<Scene> s;

        for (const auto theme : { T::dark, T::light })
        {
            const juce::String suffix = theme == T::dark ? "-dark" : "-light";
            auto d = boardScene ("sidebar-01-groups" + suffix, theme);
            if (theme == T::dark)
                d.scales = { 1.0f, 2.0f };
            s.push_back (d);

            auto browser = scene ("sidebar-05-browser" + suffix, theme, useBrowser, [] (AgateEditor& e)
            {
                browseCorpus (e, {});
                auto& panel = *sidebarOf (e).getBrowser();
                const auto first = rowNamed (panel, "nsynth-guitar");
                panel.getFiles().onClick (first, BrowserPanel::fName, {});
                panel.getFiles().onClick (first + 2, BrowserPanel::fName, juce::ModifierKeys::shiftModifier);
                Rig::pump (200);
            });
            if (theme == T::dark)
                browser.named = "Ensemble";
            s.push_back (browser);
        }

        s.push_back (boardScene ("sidebar-02-multi-select-dark", T::dark, [] (AgateEditor& e)
        {
            auto& m = e.getModel();
            m.selectGroups ({ "g20000001", "g20000002", "g20000003" });
            m.edit ("Make round robin chain", [] (engine::Instrument& i)
            { ui::groupsEdit::makeRoundRobinChain (i, { "g20000001", "g20000002", "g20000003" }, engine::RoundRobinMode::cycle); });
            m.selectZones ({ "z20000004", "z20010004", "z20020004" });
        }));

        auto wide = scene ("sidebar-03-wide-light", T::light, [] (AgateProcessor& p, juce::ValueTree& ui)
        {
            useBoard (p, ui);
            ui.setProperty (uistate::sidebarWidth, 480, nullptr);
        }, selectBoard);
        wide.width = 1700;
        s.push_back (wide);

        auto minimum = boardScene ("sidebar-04-minimum-dark", T::dark);
        minimum.width = AgateEditor::minWidth;
        minimum.height = AgateEditor::minHeight;
        s.push_back (minimum);

        s.push_back (scene ("sidebar-06-search-dark", T::dark, useBrowser, [] (AgateEditor& e)
        {
            browseCorpus (e, { 0 }, "trumpet");
        }));

        auto browserMin = scene ("sidebar-07-browser-minimum-light", T::light, useBrowser, [] (AgateEditor& e)
        {
            browseCorpus (e, {});
            auto& panel = *sidebarOf (e).getBrowser();
            panel.getFiles().onClick (rowNamed (panel, "vsco-Sum_SHTrumpet_sus_C3_v1"), BrowserPanel::fName, {});
            Rig::pump (200);
        });
        browserMin.width = AgateEditor::minWidth;
        browserMin.height = AgateEditor::minHeight;
        s.push_back (browserMin);

        // The scenes share one settings file: this one takes the places the others added away first.
        s.push_back (scene ("sidebar-08-browser-empty-dark", T::dark, useBrowser, [] (AgateEditor& e)
        {
            auto& browser = e.getModel().browser();
            while (! browser.places().favourites.empty())
                browser.removeFavourite (browser.places().favourites.front());
            if (auto* panel = sidebarOf (e).getBrowser())
                panel->openFolder (browser.places().factory);
            Rig::pump (200);
        }));

        const auto noGroups = [] (AgateProcessor& p, juce::ValueTree& ui)
        {
            auto instrument = testInstrument();
            instrument.groups.clear();
            instrument.samples.clear();
            p.setInstrumentData (instrument, {});
            if (! testing::waitUntilSettled (p))
                check (false, "the empty instrument loads");
            ui.setProperty (uistate::sidebarMode, "groups", nullptr);
        };
        s.push_back (scene ("sidebar-16-groups-empty-dark", T::dark, noGroups));
        auto emptyNarrow = scene ("sidebar-17-groups-empty-minimum-light", T::light, [noGroups] (AgateProcessor& p, juce::ValueTree& ui)
        {
            noGroups (p, ui);
            ui.setProperty (uistate::sidebarWidth, 240, nullptr);
        });
        emptyNarrow.width = AgateEditor::minWidth;
        emptyNarrow.height = AgateEditor::minHeight;
        s.push_back (emptyNarrow);

        auto addRule = boardScene ("sidebar-09-menu-add-rule-dark", T::dark);
        addRule.menu = [] (AgateEditor& e)
        {
            auto& groups = sidebarOf (e).getGroups();
            return std::pair<juce::Component*, juce::PopupMenu> (&groups.getAddRule(), groups.addRuleMenu());
        };
        s.push_back (addRule);

        auto crossfade = boardScene ("sidebar-10-menu-crossfade-light", T::light);
        crossfade.menu = [] (AgateEditor& e)
        {
            auto& groups = sidebarOf (e).getGroups();
            const auto last = groups.numRuleRows() - 1;
            return std::pair<juce::Component*, juce::PopupMenu> (&groups.getRuleRow (last), groups.ruleMenu (last));
        };
        s.push_back (crossfade);

        auto groupMenu = boardScene ("sidebar-11-menu-group-dark", T::dark);
        groupMenu.menu = [] (AgateEditor& e)
        {
            auto& groups = sidebarOf (e).getGroups();
            return std::pair<juce::Component*, juce::PopupMenu> (&groups.getGroupList(), groups.groupMenu());
        };
        s.push_back (groupMenu);

        auto sendMenu = scene ("sidebar-12-menu-send-to-light", T::light, useBrowser, [] (AgateEditor& e)
        {
            browseCorpus (e, {});
            auto& panel = *sidebarOf (e).getBrowser();
            const auto first = rowNamed (panel, "vsco-");
            panel.getFiles().onClick (first, BrowserPanel::fName, {});
            panel.getFiles().onClick (first + 3, BrowserPanel::fName, juce::ModifierKeys::shiftModifier);
        });
        sendMenu.menu = [] (AgateEditor& e)
        {
            auto& panel = *sidebarOf (e).getBrowser();
            return std::pair<juce::Component*, juce::PopupMenu> (&panel.getSendButton(), panel.sendMenu());
        };
        s.push_back (sendMenu);

        s.push_back (boardScene ("sidebar-13-rename-dark", T::dark, [] (AgateEditor& e) { sidebarOf (e).getGroups().askRename(); }));

        // The board's default selection (the editor applies a new one at the next frame, after this key).
        s.push_back (scene ("sidebar-14-focus-light", T::light, useBoard, [] (AgateEditor& e)
        {
            auto& list = sidebarOf (e).getGroups().getZoneList();
            list.grabKeyboardFocus();
            list.keyPressed (juce::KeyPress (juce::KeyPress::downKey));
        }));

        s.push_back (scene ("sidebar-15-test-instrument-dark", T::dark, [] (AgateProcessor&, juce::ValueTree& ui)
        {
            ui.setProperty (uistate::scope, "zone", nullptr);
            ui.setProperty (uistate::selectedGroups, "g00000002", nullptr);
            ui.setProperty (uistate::selectedZones, "z00000005", nullptr);
        }));
        // The integration's sizes (src/ui/DESIGN.md, Snapshot tool): XL in both themes, the minimum in the other theme.
        const auto browsing = [] (AgateEditor& e)
        {
            browseCorpus (e, {});
            auto& panel = *sidebarOf (e).getBrowser();
            const auto first = rowNamed (panel, "nsynth-guitar");
            panel.getFiles().onClick (first, BrowserPanel::fName, {});
            panel.getFiles().onClick (first + 2, BrowserPanel::fName, juce::ModifierKeys::shiftModifier);
            Rig::pump (200);
        };
        for (const auto theme : { T::dark, T::light })
        {
            const juce::String suffix = theme == T::dark ? "-dark" : "-light";
            auto x = scene ("sidebar-20-browser-xl" + suffix, theme, useBrowser, browsing);
            x.width = AgateEditor::windowSizes[3].width;
            x.height = AgateEditor::windowSizes[3].height;
            s.push_back (x);
            auto g = boardScene ("sidebar-20-groups-xl" + suffix, theme);
            g.width = x.width;
            g.height = x.height;
            s.push_back (g);
        }
        auto groupsLight = boardScene ("sidebar-21-minimum-light", T::light);
        groupsLight.width = AgateEditor::minWidth;
        groupsLight.height = AgateEditor::minHeight;
        s.push_back (groupsLight);
        auto browserDark = scene ("sidebar-21-browser-minimum-dark", T::dark, useBrowser, browsing);
        browserDark.width = AgateEditor::minWidth;
        browserDark.height = AgateEditor::minHeight;
        s.push_back (browserDark);

        return s;
    }

    const SceneRegistration scenes { "sidebar", sidebarScenes };

    //==============================================================================
    engine::Instrument documentOf (const engine::Instrument& i)
    {
        auto copy = i;
        engine::clearRunTimeFields (copy);
        return copy;
    }

    /** Each group edit: one more step in the history, and one undo brings the instrument back. */
    void checkEdits (Rig& rig)
    {
        auto& m = rig.model();
        auto& history = rig.processor().getUndoManager();
        auto& groups = sidebarOf (rig.editor()).getGroups();
        rig.frames (2);

        const auto step = [&] (const juce::String& what, const std::function<void()>& edit)
        {
            history.clearUndoHistory();
            const auto before = documentOf (m.instrument());
            edit();
            Rig::pump (20);
            rig.frames (1);
            const auto steps = history.getUndoDescriptions().size();
            const auto changed = ! (documentOf (m.instrument()) == before);
            rig.editor().getController().undo();
            rig.frames (1);
            const auto restored = documentOf (m.instrument()) == before;
            check (steps == 1 && changed && restored,
                   what + ": one undo step (" + juce::String (steps) + (steps > 0 ? ", \"" + history.getRedoDescription() + "\"" : juce::String()) + ")"
                       + (changed ? "" : ", nothing changed") + (restored ? "" : ", the undo does not restore it"));
        };

        const auto chooseFrom = [] (juce::PopupMenu menu, const juce::String& text)
        {
            for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();)
                if (it.getItem().text == text && it.getItem().action != nullptr && it.getItem().isEnabled)
                {
                    it.getItem().action();
                    return true;
                }
            check (false, "the menu has \"" + text + "\"");
            return false;
        };
        const auto ruleIndex = [&] (const juce::String& label)
        {
            for (int i = 0; i < groups.numRuleRows(); ++i)
                if (groups.getRuleRow (i).getLabel() == label)
                    return i;
            return -1;
        };

        m.selectGroups ({ "g00000002" });
        rig.frames (1);
        step ("Add group", [&] { groups.addGroup(); });
        step ("Duplicate group", [&] { groups.duplicateSelected(); });
        step ("Delete group", [&] { groups.deleteSelected(); });
        step ("Mute", [&] { groups.getGroupList().onClick (0, GroupsPanel::gMute, {}); });
        step ("Solo", [&] { groups.getGroupList().onClick (1, GroupsPanel::gSolo, {}); });
        step ("Rename", [&]
        {
            groups.askRename();
            auto& dialog = rig.editor().getDialog();
            check (dialog.isOpen(), "Rename opens the dialog");
            dialog.confirmForTest ("Trumpet lead");
        });
        step ("Add key switch", [&]
        {
            chooseFrom (groups.addRuleMenu(), "Key switch...");
            rig.editor().getDialog().confirmForTest ("C-1-D-1");
        });
        step ("Add choke", [&] { chooseFrom (groups.addRuleMenu(), "Choke"); });
        rig.frames (1);
        step ("Set trigger", [&] { chooseFrom (groups.ruleMenu (ruleIndex ("Trigger")), "Release"); });
        step ("Set voice limit", [&] { chooseFrom (groups.ruleMenu (ruleIndex ("Voice limit")), "4"); });
        step ("Set output", [&] { chooseFrom (groups.ruleMenu (ruleIndex ("Output")), "Out 3"); });
        step ("Set crossfade", [&] { chooseFrom (groups.ruleMenu (ruleIndex ("Crossfade")), "Mod wheel (CC 1)"); });

        // Several groups: one step for all of them, and a drag on a range is one gesture however far it goes.
        m.selectGroups ({ "g00000002", "g00000003" });
        rig.frames (1);
        step ("Output of two groups", [&] { chooseFrom (groups.ruleMenu (ruleIndex ("Output")), "Out 2"); });
        step ("Round robin chain", [&] { chooseFrom (groups.addRuleMenu(), "Round robin chain of 2 groups"); });
        step ("Mute two groups", [&] { groups.toggleMute ("g00000003"); });

        auto& list = groups.getGroupList();
        const auto drag = [&] (ui::RowList& l, int row, int column, int steps)
        {
            l.onEditBegin (row, column);
            for (int k = 1; k <= std::abs (steps); ++k)
                l.onEdit (steps > 0 ? k : -k);
            l.onEditEnd();
        };
        const auto keysOf = [&] (const char* zone) { return m.findZone (zone).second->keyLo; };
        const auto lo4 = keysOf ("z00000004"), lo6 = keysOf ("z00000006");
        step ("Move two groups' keys", [&]
        {
            const auto row = (int) (std::find (groups.groupRows().begin(), groups.groupRows().end(), "g00000003") - groups.groupRows().begin());
            drag (list, row, GroupsPanel::gKeys, 5);
            check (keysOf ("z00000004") == lo4 + 5 && keysOf ("z00000006") == lo6 + 5, "a drag of five steps moves both groups' zones five keys");
        });

        m.selectGroups ({ "g00000002" });
        m.selectZones ({ "z00000004", "z00000005" });
        rig.frames (1);
        auto& zones = groups.getZoneList();
        step ("Move two zones' roots", [&] { drag (zones, 0, GroupsPanel::zRoot, 2); });
        // The two layers span 1 … 127 together, so a relative move of both has no room; the loud one alone moves down.
        m.selectZones ({ "z00000005" });
        rig.frames (1);
        step ("Move a zone's velocities", [&] { drag (zones, 1, GroupsPanel::zVel, -3); });
        m.selectZones ({ "z00000004", "z00000005" });
        rig.frames (1);
        step ("Delete two zones", [&] { chooseFrom (groups.zoneMenu(), "Delete 2 zones"); });
        history.clearUndoHistory();
    }

    void checkKeysAndCache (Rig& rig)
    {
        auto& m = rig.model();
        auto& groups = sidebarOf (rig.editor()).getGroups();
        m.selectGroups ({ "g00000002" });
        rig.frames (2);

        auto& list = groups.getGroupList();
        list.grabKeyboardFocus();
        list.keyPressed (juce::KeyPress (juce::KeyPress::downKey));
        rig.frames (1);
        check (m.selectedGroups() == std::vector<juce::String> { groups.groupRows()[2] }, "Down selects the next group");
        list.keyPressed (juce::KeyPress (juce::KeyPress::upKey, juce::ModifierKeys::shiftModifier, 0));
        rig.frames (1);
        check (m.selectedGroups().size() == 2, "Shift+Up extends the selection");

        // Every stop Tab reaches in the sidebar has a name (the editor's own walk checks the order).
        {
            auto& sidebar = sidebarOf (rig.editor());
            juce::StringArray unnamed;
            int stops = 0;
            std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
            {
                if (! c.isVisible())
                    return;
                if (c.getWantsKeyboardFocus() && c.isEnabled())
                {
                    ++stops;
                    if (c.getTitle().isEmpty())
                        unnamed.add (juce::String (typeid (c).name()) + " under " + (c.getParentComponent() != nullptr ? c.getParentComponent()->getTitle() : juce::String()));
                }
                for (auto* child : c.getChildren())
                    walk (*child);
            };
            walk (sidebar);
            check (unnamed.isEmpty(), juce::String (stops) + " sidebar stops, every one named" + (unnamed.isEmpty() ? juce::String() : ": unnamed " + unnamed.joinIntoString (", ")));
        }

        // An idle frame with nothing playing draws no row: the lists are cached images.
        juce::Image image (juce::Image::ARGB, groups.getWidth(), groups.getHeight(), true);
        const auto paint = [&]
        {
            juce::Graphics g (image);
            groups.paintEntireComponent (g, true);
        };
        paint();
        const auto renders = list.renders() + groups.getZoneList().renders();
        for (int i = 0; i < 30; ++i)
        {
            rig.frames (1);
            paint();
        }
        check (list.renders() + groups.getZoneList().renders() == renders, "idle frames draw no list rows");

        // Its own colours over the selected and hovered rows, both themes.
        for (const auto name : { wb::ThemeName::dark, wb::ThemeName::light })
        {
            const auto& t = wb::theme::tokens (name);
            const juce::String themeName = name == wb::ThemeName::dark ? "dark" : "light";
            const auto selected = t.panel.overlaidWith (t.selectedTint);
            const auto hovered = t.panel.overlaidWith (t.hover);
            const std::vector<wb::theme::ContrastPair> pairs {
                { "text on a selected row", t.text, selected, 4.5 },
                { "secondary on a selected row", t.secondary, selected, 4.5 },
                { "secondary on a hovered row", t.secondary, hovered, 4.5 },
                { "the playing dot on a selected row", t.accentText, selected, 3.0 },
                { "a group's number on a selected row", ui::theme::groupTint (t, 0).text, selected, 4.5 },
                { "a group's number on the panel", ui::theme::groupTint (t, 5).text, t.panel, 4.5 },
                { "M and S on the amber", t.onAccent, t.accentFill, 4.5 },
            };
            for (const auto& p : pairs)
            {
                const auto ratio = wb::theme::contrast (p.foreground, p.background);
                check (ratio >= p.minimum, themeName + ": " + p.what + " " + juce::String (ratio, 2) + " >= " + juce::String (p.minimum, 1));
            }
        }
    }

    double loadAverage()
    {
       #if JUCE_LINUX || JUCE_MAC
        double load[1] {};
        return getloadavg (load, 1) > 0 ? load[0] : -1.0;
       #else
        return -1.0;
       #endif
    }

    /** Gate 13 from the editor: a folder of 10,000 files lists with no frame of message-thread work over 20 ms. */
    void checkLargeFolder (Rig& rig)
    {
        auto& m = rig.model();
        m.setUiValue (uistate::sidebarMode, "browser");
        rig.frames (2);
        auto& sidebar = sidebarOf (rig.editor());
        auto* panel = sidebar.getBrowser();
        check (panel != nullptr && panel->isVisible(), "the Browser shows when the sidebar is switched to it");
        if (panel == nullptr)
            return;

        const auto folder = juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                                .getNonexistentChildFile ("agate-sidebar-10k-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()), {});
        folder.createDirectory();
        constexpr int count = 10000;
        for (int i = 0; i < count; ++i)
            folder.getChildFile (juce::String::formatted ("felt_%05d_C3.wav", i)).create();

        auto& browser = m.browser();
        juce::Image image (juce::Image::ARGB, sidebar.getWidth(), sidebar.getHeight(), true);
        using Clock = std::chrono::steady_clock;
        auto worst = 0.0, total = 0.0, worstLoop = 0.0, worstUi = 0.0;
        int frames = 0;
        std::vector<std::array<double, 5>> slowest;     // the three slowest frames: total, loop, editor, index, window repaint
        const auto since = [] (Clock::time_point t) { return std::chrono::duration<double, std::milli> (Clock::now() - t).count(); };
        const auto frame = [&]
        {
            // The window's pending repaint, the message loop (the back end's merge of the listing's batches, its timers), the editor's frame and the sidebar's paint.
            const auto start = Clock::now();
            if (auto* peer = rig.editor().getPeer())
                peer->performAnyPendingRepaintsNow();
            const auto repaintMs = since (start);
            Rig::pump (1);
            const auto loopMs = since (start);
            const auto ui = Clock::now();
            rig.frames (1);
            {
                juce::Graphics g (image);
                sidebar.paintEntireComponent (g, true);
            }
            const auto uiMs = since (ui);
            const auto ms = since (start);
            worst = std::max (worst, ms);
            worstLoop = std::max (worstLoop, loopMs);
            worstUi = std::max (worstUi, uiMs);
            slowest.push_back ({ ms, loopMs, uiMs, (double) frames, repaintMs });
            std::sort (slowest.begin(), slowest.end(), [] (const auto& a, const auto& b) { return a[0] > b[0]; });
            if (slowest.size() > 3)
                slowest.pop_back();
            total += ms;
            ++frames;
        };

        const auto load0 = loadAverage();
        const auto start = Clock::now();
        panel->openFolder (folder);
        frame();
        while (! browser.finished() && frames < 3000)
            frame();
        const auto listedMs = std::chrono::duration<double, std::milli> (Clock::now() - start).count();
        const auto listed = (int) browser.entries().size();

        // Scrolled to the end, then a jump back: the info lines follow the rows on screen.
        auto& files = panel->getFiles();
        files.setCursor (listed - 1, true);
        for (int i = 0; i < 30; ++i)
            frame();
        files.setCursor (0, true);
        for (int i = 0; i < 30; ++i)
            frame();

        const auto load1 = loadAverage();
        std::printf ("  10,000 files: %d listed in %.0f ms over %d frames, worst frame %.2f ms (message loop %.2f, sidebar frame and paint %.2f), "
                     "mean %.2f ms (load average %.2f to %.2f%s)\n",
                     listed, listedMs, frames, worst, worstLoop, worstUi, total / std::max (1, frames), load0, load1,
                     std::max (load0, load1) > 2.0 ? ", timing void" : "");
        for (const auto& f : slowest)
            std::printf ("    frame %d: %.2f ms (message loop %.2f with the window's repaint %.2f, editor %.2f)\n", (int) f[3], f[0], f[1], f[4], f[2]);
        check (listed == count, "the 10,000-file folder lists whole (" + juce::String (listed) + ")");
        if (std::max (load0, load1) <= 2.0)
            check (worst < 20.0, "no frame over 20 ms while 10,000 files list (" + juce::String (worst, 2) + " ms)");
        else
            std::printf ("  (the 20 ms rule is not judged above load average 2)\n");

        panel->openFolder (corpusFolder());
        for (int i = 0; i < 20; ++i)
            frame();
        folder.deleteRecursively();
        m.setUiValue (uistate::sidebarMode, "groups");
        rig.frames (2);
    }

    void checkBrowser (Rig& rig)
    {
        auto& m = rig.model();
        auto& history = rig.processor().getUndoManager();
        m.setUiValue (uistate::sidebarMode, "browser");
        rig.frames (2);
        auto& panel = *sidebarOf (rig.editor()).getBrowser();
        browseCorpus (rig.editor(), {});
        rig.frames (2);

        const auto vsco = rowNamed (panel, "vsco-");
        panel.getFiles().onClick (vsco, BrowserPanel::fName, {});
        panel.getFiles().onClick (vsco + 2, BrowserPanel::fName, juce::ModifierKeys::shiftModifier);
        rig.frames (2);
        check (panel.selectedFiles().size() == 3, "Shift-click selects a run of files");
        check (panel.sendText().startsWith ("Send 3 files to"), "the Send button counts the files (" + panel.sendText() + ")");
        check (panel.infoText().startsWith ("3 files selected"), "the info line sums the selection (" + panel.infoText() + ")");

        // The file the instrument plays carries the dot; the keys move the cursor (Auto-preview decides whether it plays).
        auto& files = panel.getFiles();
        files.grabKeyboardFocus();
        files.keyPressed (juce::KeyPress (juce::KeyPress::downKey));
        rig.frames (1);
        check (panel.selectedFiles().size() == 1 && files.getCursor() == vsco + 3,
               "Down moves to the next file and selects it alone (cursor " + juce::String (files.getCursor()) + ", " + juce::String ((int) panel.selectedFiles().size())
                   + " selected, from " + juce::String (vsco) + ")");
        check (panel.infoText().contains ("kHz"), "the info line reads the header (" + panel.infoText() + ")");

        // Add to the selected group: one step.
        m.selectGroups ({ "g00000003" });
        rig.frames (1);
        history.clearUndoHistory();
        const auto zones0 = m.findGroup ("g00000003")->zones.size();
        panel.addToGroup();
        for (int i = 0; i < 600 && m.findGroup ("g00000003")->zones.size() == zones0; ++i)
        {
            Rig::pump (10);
            rig.frames (1);
        }
        check (m.findGroup ("g00000003")->zones.size() == zones0 + 1 && history.getUndoDescriptions().size() == 1,
               "Add to group adds the file as one step (" + juce::String ((int) history.getUndoDescriptions().size()) + ")");

        // Send to: through the drop target's operation, one step.
        history.clearUndoHistory();
        const auto groups0 = m.instrument().groups.size();
        panel.getFiles().onClick (vsco, BrowserPanel::fName, {});
        panel.getFiles().onClick (vsco + 1, BrowserPanel::fName, juce::ModifierKeys::shiftModifier);
        panel.sendTo (build::DropTarget::velocityStack);
        for (int i = 0; i < 1500 && m.instrument().groups.size() == groups0; ++i)
        {
            Rig::pump (10);
            rig.frames (1);
        }
        check (m.instrument().groups.size() > groups0 && history.getUndoDescriptions().size() == 1,
               "Send to Velocity stack maps the files as one step (" + juce::String ((int) history.getUndoDescriptions().size()) + ")");
        check (panel.sendText().contains ("Velocity stack"), "the button keeps the last target (" + panel.sendText() + ")");
        m.browser().stopPreview();
        history.clearUndoHistory();
        m.setUiValue (uistate::sidebarMode, "groups");
        rig.frames (2);
    }

    void checkPointers (Rig& rig)
    {
        std::printf ("Sidebar: one pointer at a time on a list\n");
        auto& m = rig.model();
        auto& groups = sidebarOf (rig.editor()).getGroups();
        auto& list = groups.getGroupList();
        m.selectGroups ({ "g00000003" });
        rig.frames (2);
        const auto& order = groups.groupRows();
        const auto row = (int) (std::find (order.begin(), order.end(), "g00000003") - order.begin());
        const auto from = list.cellArea (list.rowArea (row), GroupsPanel::gKeys).getCentre().toFloat();
        checkOnePointer (rig, { list, from, { 0.0f, -6.0f }, [&m] { return (double) m.findZone ("z00000006").second->keyLo; }, nullptr }, "A list's cell");

        // A second finger's tap on another row, while the first holds this one.
        using myzel::testing::pointerAt;
        const auto mouse = juce::Desktop::getInstance().getMainMouseSource(), finger = myzel::testing::secondPointer();
        const auto other = list.cellArea (list.rowArea (row > 0 ? row - 1 : row + 1), GroupsPanel::gName).getCentre().toFloat();
        m.selectGroups ({ "g00000003" });
        rig.frames (1);
        list.mouseDown (pointerAt (mouse, list, from, from, false));
        list.mouseDown (pointerAt (finger, list, other, other, false));
        list.mouseUp (pointerAt (finger, list, other, other, false));
        check (m.selectedGroups() == std::vector<juce::String> { "g00000003" }, "a second finger's tap on another row selects nothing");
        list.mouseUp (pointerAt (mouse, list, from, from, false));
        rig.processor().getUndoManager().clearUndoHistory();
    }

    /** The lists' empty texts have room for every line at the narrowest and the default width. */
    void checkEmptyTexts (Rig& rig)
    {
        std::printf ("Sidebar: the empty Groups list's hint fits\n");
        const auto before = rig.processor().getInstrumentData();
        auto empty = before;
        empty.groups.clear();
        rig.processor().setInstrumentData (empty, {});
        testing::waitUntilSettled (rig.processor());
        auto& groups = sidebarOf (rig.editor()).getGroups();
        for (const auto width : { 240, uistate::defaultSidebarWidth })
        {
            rig.model().setUiValue (uistate::sidebarWidth, width);
            rig.frames (3);
            const auto& list = groups.getGroupList();
            const auto needed = list.emptyTextNeeds();
            check (groups.groupRows().empty() && needed > 0 && needed <= list.getHeight(),
                   juce::String (width) + " px: the hint needs " + juce::String (needed) + " px of the list's " + juce::String (list.getHeight()));
        }
        rig.model().setUiValue (uistate::sidebarWidth, uistate::defaultSidebarWidth);
        rig.processor().setInstrumentData (before, {});
        testing::waitUntilSettled (rig.processor());
        rig.processor().getUndoManager().clearUndoHistory();
        rig.frames (3);
    }

    /** Without the factory library its place says what it is and which folder it goes in, as the manual does. */
    void checkFactoryText (Rig& rig)
    {
        std::printf ("Sidebar: the factory place without the library\n");
        rig.model().setUiValue (uistate::sidebarMode, "browser");
        rig.frames (2);
        auto* panel = sidebarOf (rig.editor()).getBrowser();
        auto& browser = rig.model().browser();
        const auto folder = browser.places().factory;
        check (panel != nullptr && folder.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 0, "the tool's own factory folder is empty");
        if (panel == nullptr)
            return;
        panel->openFolder (folder);
        for (int i = 0; i < 200 && ! browser.finished(); ++i)
            Rig::pump (10);
        rig.frames (2);
        const auto& list = panel->getFiles();
        check (list.getEmptyText().contains ("separate download") && list.getEmptyText().contains (".agatepack")
                   && list.getEmptyText().contains (folder.getRelativePathFrom (folder.getParentDirectory().getParentDirectory())),
               "it says so and names the folder ('" + list.getEmptyText() + "')");
        check (list.emptyTextNeeds() <= list.getHeight(), "and the text fits the list");
        rig.model().setUiValue (uistate::sidebarMode, "groups");
        rig.frames (2);
    }

    const CheckRegistration checks { "sidebar", [] (Rig& rig)
    {
        auto& sidebar = sidebarOf (rig.editor());
        check (sidebar.isShowing() && ! sidebar.showsBrowser(), "the sidebar shows Groups");
        check (sidebar.getWidth() == uistate::defaultSidebarWidth, "Groups is 280 px wide (" + juce::String (sidebar.getWidth()) + ")");
        checkEdits (rig);
        checkKeysAndCache (rig);
        checkBrowser (rig);
        checkLargeFolder (rig);
        checkPointers (rig);
        checkEmptyTexts (rig);
        checkFactoryText (rig);
        rig.model().setUiValue (uistate::sidebarMode, "browser");
        rig.frames (2);
        check (sidebar.getWidth() == 360, "the Browser is 360 px wide (" + juce::String (sidebar.getWidth()) + ")");
        rig.model().setUiValue (uistate::sidebarMode, "groups");
        rig.frames (2);
    } };
}

} // namespace agate::snapshot
