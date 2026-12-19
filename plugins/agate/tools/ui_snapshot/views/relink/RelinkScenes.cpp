// Relink and the Browser's preview waveform: scenes and self-test checks (src/ui/DESIGN.md, Relink; Sidebar).

#include "../../Programme.h"
#include "../../Registry.h"

#include "formats/Fingerprint.h"
#include "formats/Relink.h"
#include "plugin/Browser.h"
#include "support/ProcessorRig.h"
#include "ui/UiState.h"
#include "ui/views/sidebar/BrowserPanel.h"
#include "ui/views/sidebar/SidebarView.h"
#include "ui/views/wave/WaveInspector.h"
#include "ui/views/wave/WavePlot.h"
#include "ui/views/wave/WaveView.h"

namespace agate::snapshot
{

namespace
{
    namespace uistate = ui::uistate;
    using T = wb::ThemeChoice;

    juce::File corpusFile (const char* name) { return juce::File (AGATE_TEST_DATA_DIR).getChildFile ("corpus").getChildFile (name); }

    const char* const softName = "vsco-Sum_SHTrumpet_sus_C3_v1_rr1.flac";
    const char* const loudName = "vsco-Sum_SHTrumpet_sus_C3_v3_rr1.flac";
    const char* const uprightName = "vsco-UR1_C3_f_RR2.flac";
    const char* const previewName = "nsynth-reed_acoustic_018-085-100.flac";     // no other check reads its peaks first

    /** Where the moved samples are now: the soft trumpet under another name, and a different file under the loud one's name. */
    juce::File library() { return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library").getChildFile ("Trumpets"); }

    /** The test instrument as saved on a disk that is gone: the trumpets and the upright point nowhere, with their fingerprints. */
    engine::Instrument movedInstrument()
    {
        auto folder = library();
        folder.createDirectory();
        corpusFile (softName).copyFileTo (folder.getChildFile ("Trumpet soft take.flac"));
        corpusFile ("nsynth-bass_synthetic_068-036-100.flac").copyFileTo (folder.getChildFile (loudName));   // same name, other content: changed
        juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Samples").createDirectory();

        auto instrument = testInstrument();
        for (auto& ref : instrument.samples)
        {
            const auto name = juce::File (ref.absolutePath).getFileName();
            if (name != softName && name != loudName && name != uprightName)
                continue;
            if (const auto f = formats::fingerprintOf (juce::File (ref.absolutePath)))
                ref.fingerprint = *f;
            ref.path = "Strings/" + name;
            ref.absolutePath = "/media/Old Disk/Strings/" + name;
        }
        return instrument;
    }

    void loadMoved (AgateProcessor& p)
    {
        p.setInstrumentData (movedInstrument(), {});
        testing::waitUntilSettled (p);
    }

    template <typename Done>
    bool waitFor (Rig& rig, Done done, int ms = 15000)
    {
        for (int i = 0; i < ms / 10; ++i)
        {
            if (done())
                return true;
            Rig::pump (10);
            rig.frames (1);
        }
        return done();
    }

    /** In a scene's `after`: the message loop and the frame clock until `done`. */
    template <typename Done>
    void runUntil (AgateEditor& e, Done done, int ms = 15000)
    {
        static double t = 1000.0;
        for (int i = 0; i < ms / 10 && ! done(); ++i)
        {
            Rig::pump (10);
            e.animateFrame (t += 1.0 / 60.0);
        }
    }

    void openWithLibrary (AgateEditor& e)
    {
        auto& m = e.getModel();
        runUntil (e, [&] { return m.missingSamples() >= 3; });
        m.requestRelink();
        auto& r = e.getRelink();
        r.addFolder (juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Samples"));
        r.addFolder (library());
    }

    std::vector<Scene> relinkScenes()
    {
        std::vector<Scene> s;
        s.push_back (scene ("relink-01-choose-dark", T::dark, [] (AgateProcessor& p, juce::ValueTree&) { loadMoved (p); }, openWithLibrary));

        s.push_back (scene ("relink-02-found-light", T::light, [] (AgateProcessor& p, juce::ValueTree&) { loadMoved (p); }, [] (AgateEditor& e)
                            {
                                openWithLibrary (e);
                                auto& r = e.getRelink();
                                r.search();
                                runUntil (e, [&] { return r.phase() == ui::RelinkDialog::Phase::done; });
                                runUntil (e, [&] { return e.getModel().missingSamples() == 2; });
                            }));

        s.push_back (scene ("relink-03-status-dark", T::dark, [] (AgateProcessor& p, juce::ValueTree&) { loadMoved (p); }, [] (AgateEditor& e)
                            {
                                runUntil (e, [&] { return e.getModel().missingSamples() >= 3; });
                            }));

        s.push_back (scene ("relink-04-wave-dark", T::dark, [] (AgateProcessor& p, juce::ValueTree& ui)
                            {
                                loadMoved (p);
                                ui.setProperty (uistate::displayView, "wave", nullptr);
                                ui.setProperty (uistate::scope, "zone", nullptr);
                                ui.setProperty (uistate::selectedGroups, "g00000002", nullptr);
                                ui.setProperty (uistate::selectedZones, "z00000004", nullptr);
                                ui.setProperty (uistate::waveZone, "z00000004", nullptr);
                            }));

        auto minimum = scene ("relink-05-minimum-light", T::light, [] (AgateProcessor& p, juce::ValueTree&) { loadMoved (p); }, [] (AgateEditor& e)
                              {
                                  openWithLibrary (e);
                                  auto& r = e.getRelink();
                                  r.search();
                                  runUntil (e, [&] { return r.phase() == ui::RelinkDialog::Phase::done; });
                                  runUntil (e, [&] { return e.getModel().missingSamples() == 2; });
                              });
        minimum.width = AgateEditor::minWidth;
        minimum.height = AgateEditor::minHeight;
        s.push_back (minimum);

        // The Browser's preview strip with the selected file's waveform (board 07).
        s.push_back (scene ("relink-06-preview-wave-dark", T::dark, [] (AgateProcessor&, juce::ValueTree& ui)
                            { ui.setProperty (uistate::sidebarMode, "browser", nullptr); },
                            [] (AgateEditor& e)
                            {
                                auto& sidebar = dynamic_cast<ui::SidebarView&> (e.getView (ui::ViewKind::sidebar));
                                auto* panel = sidebar.getBrowser();
                                if (panel == nullptr)
                                    return;
                                panel->openFolder (corpusFile (softName).getParentDirectory());
                                runUntil (e, [&] { return e.getModel().browser().finished() && ! panel->rows().empty(); });
                                for (int i = 0; i < (int) panel->rows().size(); ++i)
                                    if (panel->rows()[(size_t) i].name == previewName)
                                        panel->selectRows ({ i });
                                runUntil (e, [&] { return panel->showsPreviewWave(); });
                                panel->repaint();
                            }));
        // Settled 56 and 57 in the kit's dialog: a save that left samples out, and the first A/B switch with embedding on.
        s.push_back (scene ("relink-07-save-warning-dark", T::dark, [] (AgateProcessor& p, juce::ValueTree&)
                            {
                                auto moved = movedInstrument();
                                moved.embedSamplesInSession = true;
                                p.setInstrumentData (moved, {});
                                testing::waitUntilSettled (p);
                            },
                            [] (AgateEditor& e)
                            {
                                runUntil (e, [&] { return e.getModel().missingSamples() >= 3; });
                                juce::MemoryBlock state;
                                e.getModel().processor().getStateInformation (state);
                                runUntil (e, [&] { return e.getDialog().isOpen(); }, 3000);
                            }));
        s.push_back (scene ("relink-08-ab-note-light", T::light, nullptr, [] (AgateEditor& e)
                            {
                                e.toggleEmbedding();
                                runUntil (e, [&] { return e.getModel().instrument().embedSamplesInSession; }, 2000);
                                e.getHeader().getAb().setIndex (1);
                                runUntil (e, [] { return false; }, 200);
                            }));
        auto menu = scene ("relink-09-instrument-menu-dark", T::dark);
        menu.menu = [] (AgateEditor& e) -> std::pair<juce::Component*, juce::PopupMenu>
        {
            return { &e.getHeader().getPresetName(), e.instrumentMenu() };
        };
        s.push_back (menu);
        return s;
    }

    void checkMessages (Rig& rig)
    {
        std::printf ("Settled 56 and 57: embedding, the save report's warning and the A/B note in the kit's dialog\n");
        auto& e = rig.editor();
        auto& m = rig.model();
        auto& dialog = e.getDialog();
        auto& history = rig.processor().getUndoManager();

        loadMoved (rig.processor());
        waitFor (rig, [&] { return m.missingSamples() == 3; });
        bool listed = false;
        const auto menu = e.instrumentMenu();
        for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
            if (it.getItem().itemID == AgateEditor::embedItemId && ! it.getItem().isTicked)
                listed = true;
        check (listed, "the instrument menu offers Embed samples in the session, unticked");

        const auto undoBefore = history.getUndoDescriptions().size();
        e.toggleEmbedding();
        waitFor (rig, [&] { return m.instrument().embedSamplesInSession; }, 3000);
        check (m.instrument().embedSamplesInSession && history.getUndoDescriptions().size() == undoBefore + 1,
               "turning it on is one undo step (" + history.getUndoDescription() + ")");

        juce::MemoryBlock state;
        rig.processor().getStateInformation (state);
        check (! rig.processor().lastSaveReport().items.empty(), "a save with missing samples reports what it left out");
        check (waitFor (rig, [&] { return dialog.isOpen(); }, 3000), "the warning opens in the kit's dialog");
        check (dialog.getLink().isVisible() && dialog.getLink().getButtonText() == "Relink...", "the warning offers Relink");
        dialog.close();
        rig.processor().getStateInformation (state);
        waitFor (rig, [] { return false; }, 700);
        check (! dialog.isOpen(), "the same report does not open it again at the next save");

        e.getHeader().getAb().setIndex (1);
        rig.frames (2);
        check (dialog.isOpen(), "the first A/B switch with embedding on says the other slot is not embedded");
        dialog.close();
        e.getHeader().getAb().setIndex (0);
        rig.frames (2);
        check (! dialog.isOpen(), "the second switch does not say it again");
        history.undo();
        waitFor (rig, [&] { return ! m.instrument().embedSamplesInSession; }, 3000);
    }

    void checkRelink (Rig& rig)
    {
        std::printf ("Relink: the dialog, its entry points, search, cancel and the changed file\n");
        auto& e = rig.editor();
        auto& m = rig.model();
        auto& r = e.getRelink();
        auto& history = rig.processor().getUndoManager();

        loadMoved (rig.processor());
        waitFor (rig, [&] { return m.missingSamples() == 3; });
        check (m.missingSamples() == 3, "three samples point at a disk that is gone (" + juce::String (m.missingSamples()) + ")");

        // The status line's count opens it; elsewhere on the line a click does not.
        m.setUiValue (uistate::displayView, "map");
        rig.frames (2);
        const auto area = e.relinkSummaryArea();
        check (! area.isEmpty() && e.getController().modeSummary().contains ("3 samples missing"),
               "the status line counts the missing samples (" + e.getController().modeSummary() + ")");
        check (! e.statusLineClicked ({ 4, e.getStatusLine().getHeight() / 2 }) && ! r.isOpen(), "a click on the line's help does not open relink");
        check (e.statusLineClicked (area.getCentre()) && r.isOpen(), "a click on the count opens relink");
        check (r.messageText().startsWith ("3 samples are missing"), "the dialog says what is missing (" + r.messageText() + ")");
        r.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
        check (! r.isOpen(), "Escape closes relink");

        // The Map, the zone list and Wave offer it where the missing samples show.
        check (m.relinkItemText() == "Relink 3 missing samples...", "the menus' item names the count (" + m.relinkItemText() + ")");
        m.setUiValue (uistate::displayView, "wave");
        m.selectZones ({ "z00000004" });
        m.setUiValue (uistate::waveZone, "z00000004");
        rig.frames (3);
        auto& wave = dynamic_cast<ui::WaveView&> (e.getView (ui::ViewKind::wave));
        juce::Button* plotRelink = nullptr;
        juce::Button* inspectorRelink = nullptr;
        for (auto* c : wave.getChildren())
            if (auto* p = dynamic_cast<ui::WavePlot*> (c))
                plotRelink = &p->getRelink();
        if (auto* inspector = dynamic_cast<ui::WaveInspector*> (wave.ownPanel()))
            inspectorRelink = &inspector->getRelink();
        check (plotRelink != nullptr && plotRelink->isVisible(), "Wave's plot offers Relink under its note");
        check (inspectorRelink != nullptr && inspectorRelink->isVisible(), "the zone inspector offers Relink beside its note");
        check (! wave.audioStatus().contains ("relink it"), "Wave's note names the button (" + wave.audioStatus() + ")");
        if (plotRelink != nullptr && plotRelink->onClick != nullptr)
            plotRelink->onClick();
        check (r.isOpen(), "Wave's Relink opens the dialog");

        // Off Wave before the search: a found trumpet would have its peaks read and stored now, and Wave's own check
        // wants to be the first to read them.
        m.setUiValue (uistate::displayView, "map");
        rig.frames (2);

        // A search finds the renamed file by its content, offers the changed one, fixes every zone in one step.
        while (r.folders().size() > 0)
            r.removeFolder (0);
        check (r.primaryText() == "Choose folder...", "with no folder the button asks for one (" + r.primaryText() + ")");
        r.addFolder (library());
        check (r.primaryText() == "Search", "with a folder it searches");
        const auto undoBefore = history.getUndoDescriptions().size();
        r.search();
        check (r.phase() == ui::RelinkDialog::Phase::searching && r.primaryText() == "Stop", "a search runs with Stop on its button");
        waitFor (rig, [&] { return r.phase() == ui::RelinkDialog::Phase::done; });
        const auto& o = r.outcome();
        check (r.phase() == ui::RelinkDialog::Phase::done && ! o.cancelled && o.found == 1 && o.changed.size() == 1 && o.stillMissing == 2,
               "the search found the renamed file, offered the changed one and left two ("
                   + juce::String (o.found) + " found, " + juce::String ((int) o.changed.size()) + " offered, " + juce::String (o.stillMissing) + " missing)");
        waitFor (rig, [&] { return m.missingSamples() == 2; }, 5000);
        check (m.missingSamples() == 2, "the found sample plays again (" + juce::String (m.missingSamples()) + " missing)");
        check (history.getUndoDescriptions().size() == undoBefore + 1 && history.getUndoDescription() == "Relink samples",
               "the relink is one undo step (" + history.getUndoDescription() + ")");
        check (r.messageText().contains ("under another name") && r.messageText().contains ("differs"),
               "the dialog says what it found (" + r.messageText() + ")");
        check (formats::relink::loadMemory().folders.contains (library().getFullPathName()), "the folder searched is remembered");

        // The changed file: taken only on Use, as its own step.
        r.useOffer (0);
        waitFor (rig, [&] { return m.missingSamples() == 1; }, 5000);
        check (m.missingSamples() == 1 && history.getUndoDescription() == "Use changed sample",
               "Use takes the changed file as its own step (" + history.getUndoDescription() + ")");
        rig.processor().getUndoManager().undo();
        rig.processor().getUndoManager().undo();
        waitFor (rig, [&] { return m.missingSamples() == 3; }, 5000);
        check (m.missingSamples() == 3, "two undos take both back");

        // Stop: nothing changes, no step.
        r.open();
        const auto undoNow = history.getUndoDescriptions().size();
        r.search();
        r.stop();
        waitFor (rig, [&] { return r.phase() == ui::RelinkDialog::Phase::done; });
        check (r.outcome().cancelled && r.messageText().startsWith ("Stopped"), "Stop ends the search (" + r.messageText() + ")");
        rig.frames (3);
        check (history.getUndoDescriptions().size() == undoNow && m.missingSamples() == 3, "a stopped search changes nothing");

        // Every control says what it does.
        bool helped = true;
        for (auto* b : { &r.getPrimary(), &r.getAddFolder(), &r.getClose() })
            if (auto* hb = dynamic_cast<wb::HelpedButton*> (b); hb == nullptr || hb->getHelp().text.isEmpty() || b->getTitle().isEmpty())
                helped = false;
        check (helped, "relink's buttons have titles and help");
        r.close();
        check (! r.isOpen(), "Close closes it");
    }

    void checkPreviewWave (Rig& rig)
    {
        std::printf ("Browser: the preview strip's waveform\n");
        auto& e = rig.editor();
        auto& m = rig.model();
        m.setUiValue (uistate::sidebarMode, "browser");
        m.setUiValue (uistate::displayView, "map");
        rig.frames (2);
        auto* panel = dynamic_cast<ui::SidebarView&> (e.getView (ui::ViewKind::sidebar)).getBrowser();
        check (panel != nullptr, "the Browser shows");
        if (panel == nullptr)
            return;
        panel->openFolder (corpusFile (softName).getParentDirectory());
        waitFor (rig, [&] { return m.browser().finished() && ! panel->rows().empty(); });
        int row = -1;
        for (int i = 0; i < (int) panel->rows().size(); ++i)
            if (panel->rows()[(size_t) i].name == previewName)
                row = i;
        panel->selectRows ({ row });
        check (panel->previewWaveFile().getFileName() == previewName, "the strip follows the one audio file selected");
        const juce::SharedResourcePointer<ui::WavePeaks> peaks;
        const auto before = peaks->counters().onMessageThread;
        check (waitFor (rig, [&] { return panel->showsPreviewWave(); }), "its waveform shows once the peak cache has read it");
        check (peaks->counters().onMessageThread == before, "the levels were read off the message thread");
        panel->selectRows ({});
        check (panel->previewWaveFile() == juce::File(), "with nothing selected the strip has no waveform");
        m.setUiValue (uistate::sidebarMode, "groups");
        rig.frames (2);
    }
}

static const SceneRegistration relinkSceneRegistration { "relink", relinkScenes };
static const CheckRegistration relinkCheckRegistration { "relink", [] (Rig& rig)
{
    checkRelink (rig);
    checkPreviewWave (rig);
    checkMessages (rig);
} };

} // namespace agate::snapshot
