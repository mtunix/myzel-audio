// The editor as one (src/ui/DESIGN.md, Integration): what the views share, checked across them.

#include "Registry.h"

#include "common/testing/UiTestKit.h"
#include "dsp/build/Quick.h"
#include "dsp/engine/InstrumentModel.h"
#include "formats/Pack.h"
#include "formats/SampleFiles.h"
#include "plugin/Presets.h"
#include "ui/FileDrag.h"
#include "ui/UiState.h"
#include "ui/views/map/MapView.h"
#include "ui/views/mod/ModText.h"
#include "ui/views/quick/QuickView.h"
#include "ui/views/sidebar/BrowserPanel.h"
#include "ui/views/sidebar/SidebarView.h"
#include "ui/views/wave/WaveView.h"

namespace
{
using namespace agate;
using namespace agate::snapshot;
using engine::ModTarget;
using ui::ViewKind;
namespace uistate = agate::ui::uistate;

juce::File corpusFile (const char* name) { return juce::File (AGATE_TEST_DATA_DIR).getChildFile ("corpus").getChildFile (name); }

void settle (Rig& rig)
{
    auto& host = rig.processor().getInstrumentHost();
    auto& manager = rig.processor().getPresets().manager();
    for (int i = 0; i < 5000 && (manager.isLoading() || ! host.isSettled()); ++i)
    {
        manager.deliverPendingLoads();
        host.service();
        juce::Thread::sleep (1);
    }
    Rig::pump (20);
    rig.frames (3);
}

/** Opens a file through the processor and waits until it is the instrument (its load applied); false on a timeout. */
bool openAndWait (Rig& rig, const juce::File& file, const juce::String& item = {}, const juce::String& name = {})
{
    auto& host = rig.processor().getInstrumentHost();
    auto& manager = rig.processor().getPresets().manager();
    const auto generation = host.loadGeneration();
    rig.processor().openInstrument (file, item, name);
    for (int i = 0; i < 10000 && host.loadGeneration() == generation; ++i)
    {
        manager.deliverPendingLoads();
        host.service();
        Rig::pump (1);
    }
    settle (rig);
    return host.loadGeneration() != generation;
}

/** The items of the popup menu open on the desktop now, by their accessible titles. */
juce::StringArray openMenuItems()
{
    juce::StringArray items;
    std::function<void (juce::Component&)> visit = [&] (juce::Component& c)
    {
        for (auto* child : c.getChildren())
        {
            if (auto* h = child->getAccessibilityHandler(); h != nullptr && h->getRole() == juce::AccessibilityRole::menuItem)
                items.add (h->getTitle());
            visit (*child);
        }
    };
    auto& desktop = juce::Desktop::getInstance();
    for (int i = 0; i < desktop.getNumComponents(); ++i)
        if (auto* c = desktop.getComponent (i); c != nullptr && c->isShowing())
            if (auto* h = c->getAccessibilityHandler(); h != nullptr && h->getRole() == juce::AccessibilityRole::popupMenu)
                visit (*c);
    return items;
}

juce::StringArray rightClickMenu (juce::Component& c)
{
    c.mouseDown (myzel::testing::makeEvent (c, c.getLocalBounds().getCentre().toFloat(), juce::ModifierKeys::rightButtonModifier));
    Rig::pump (60);
    const auto items = openMenuItems();
    juce::PopupMenu::dismissAllActiveMenus();
    Rig::pump (60);
    return items;
}

juce::String addItemText (ModTarget t) { return "Add modulation to " + ui::mod::targetName (t); }

//==============================================================================
void checkAddModulation (Rig& rig)
{
    std::printf ("Integration: Add modulation from a control's right-click (DESIGN.md, Mod)\n");
    auto& e = rig.editor();
    auto& m = rig.model();
    auto& bar = e.getControlBar();
    rig.frames (2);

    const auto cutoff = rightClickMenu (bar.getCutoff());
    check (cutoff.contains ("Type a value...") && cutoff.contains (addItemText (ModTarget::filter1Cutoff)),
           "the kit's knob menu ends with the editor's item: " + cutoff.joinIntoString (" | "));
    const auto attack = rightClickMenu (bar.getEnvField (0));
    check (attack.contains (addItemText (ModTarget::env1Attack)), "a field's menu too: " + attack.joinIntoString (" | "));
    const auto macro = rightClickMenu (bar.getMacro (0));
    check (! macro.joinIntoString ("|").contains ("Add modulation"), "a macro moves no target: no item (" + macro.joinIntoString (" | ") + ")");

    m.setUiValue (uistate::advancedOpen, true);
    rig.frames (2);
    const auto level = rightClickMenu (e.getAdvanced().getLevel());
    check (level.contains (addItemText (ModTarget::volume)), "the Advanced row's Level offers Volume: " + level.joinIntoString (" | "));
    m.setUiValue (uistate::advancedOpen, false);

    // At Group scope the slot applies to the focus group; with Filter 2 shown, the offsets move filter 2.
    m.selectGroups ({ "g00000002" });
    m.setScope (engine::UiScope::group);
    if (bar.getFilterSelect().setIndex != nullptr)
        bar.getFilterSelect().setIndex (1);
    rig.frames (2);

    juce::PopupMenu menu;
    e.addMenuItems (menu, bar.getCutoff(), bar.getCutoff().getHelp());
    juce::PopupMenu::MenuItemIterator it (menu);
    const auto found = it.next();
    const auto item = found ? it.getItem() : juce::PopupMenu::Item();
    check (found && item.text == addItemText (ModTarget::filter2Cutoff) + " in Trumpet" && item.isEnabled && item.action != nullptr,
           "at Group scope with Filter 2: '" + item.text + "'");

    auto& history = rig.processor().getUndoManager();
    const auto before = m.instrument().matrix.size();
    if (item.action != nullptr)
        item.action();
    rig.frames (3);
    const auto& matrix = m.instrument().matrix;
    const auto added = matrix.size() == before + 1 ? &matrix.back() : nullptr;
    check (added != nullptr && added->target == ModTarget::filter2Cutoff && added->scopeGroupId == "g00000002"
               && m.uiValue (uistate::modSlot, {}).toString() == added->id && m.view() == engine::UiView::mod
               && history.getUndoDescription() == "Add modulation",
           "choosing it adds the slot for the group as one step, selects it and shows Mod");
    e.getController().undo();
    settle (rig);
    check (m.instrument().matrix.size() == before, "one undo takes it back");

    if (bar.getFilterSelect().setIndex != nullptr)
        bar.getFilterSelect().setIndex (0);
    m.setScope (engine::UiScope::instrument);
    m.setView (engine::UiView::map);
    rig.frames (2);
}

//==============================================================================
void checkSharedSelection (Rig& rig)
{
    std::printf ("Integration: one selection across the Map, the Wave, the sidebar and the control bar\n");
    auto& e = rig.editor();
    auto& m = rig.model();
    auto& map = dynamic_cast<ui::MapView&> (e.getView (ViewKind::map));
    auto& wave = dynamic_cast<ui::WaveView&> (e.getView (ViewKind::wave));
    auto& groups = dynamic_cast<ui::SidebarView&> (e.getView (ViewKind::sidebar)).getGroups();

    m.setView (engine::UiView::map);
    m.setScope (engine::UiScope::zone);
    rig.frames (3);

    const auto boxOf = [&map] (const juce::String& id) -> const ui::MapView::ZoneBox*
    {
        for (const auto& b : map.zoneBoxes())
            if (b.id == id)
                return &b;
        return nullptr;
    };
    const auto zoneRow = [&groups] (const juce::String& id)
    {
        const auto& rows = groups.zoneRows();
        const auto it = std::find (rows.begin(), rows.end(), id);
        return it == rows.end() ? -1 : (int) std::distance (rows.begin(), it);
    };
    const auto zoneName = [&m] (const juce::String& id)
    {
        const auto found = m.findZone (id);
        return found.second != nullptr ? found.second->name : juce::String();
    };

    // A click on the Map: the sidebar lists the zone selected, the control bar edits it, the Wave shows it.
    if (const auto* box = boxOf ("z00000005"))
    {
        const auto at = box->rect.getCentre();
        map.mouseDown (myzel::testing::makeEvent (map, at, juce::ModifierKeys::leftButtonModifier));
        map.mouseUp (myzel::testing::makeEvent (map, at, {}));
    }
    rig.frames (3);
    const auto row = zoneRow ("z00000005");
    check (! m.selectedZones().empty() && m.selectedZones().front() == "z00000005" && boxOf ("z00000005") != nullptr
               && boxOf ("z00000005")->selected,
           "a click on the Map selects the zone");
    check (row >= 0 && groups.getZoneList().isSelected != nullptr && groups.getZoneList().isSelected (row),
           "the sidebar's zone list shows it selected");
    check (e.getControlBar().getChip().getName().contains (zoneName ("z00000005")),
           "Edit at Zone names it in the control bar ('" + e.getControlBar().getChip().getName() + "')");
    m.setView (engine::UiView::wave);
    rig.frames (3);
    check (wave.zone() != nullptr && wave.zone()->id == "z00000005", "the Wave shows it");

    // A click in the sidebar: the Wave follows, then the Map.
    const auto other = zoneRow ("z00000004");
    if (other >= 0 && groups.getZoneList().onClick != nullptr)
        groups.getZoneList().onClick (other, 0, {});
    rig.frames (3);
    check (wave.zone() != nullptr && wave.zone()->id == "z00000004", "a click on a sidebar row moves the Wave to that zone");
    check (e.getControlBar().getChip().getName().contains (zoneName ("z00000004")), "and the control bar to it");
    m.setView (engine::UiView::map);
    rig.frames (3);
    check (boxOf ("z00000004") != nullptr && boxOf ("z00000004")->selected && boxOf ("z00000005") != nullptr
               && ! boxOf ("z00000005")->selected,
           "and the Map's outline to it");
    m.setScope (engine::UiScope::instrument);
    rig.frames (2);
}

//==============================================================================
void checkFileDrags (Rig& rig)
{
    std::printf ("Integration: the Browser's rows dragged onto the Map and Quick (DESIGN.md, Drops)\n");
    auto& e = rig.editor();
    auto& m = rig.model();
    auto& sidebar = dynamic_cast<ui::SidebarView&> (e.getView (ViewKind::sidebar));
    m.setUiValue (uistate::sidebarMode, "browser");
    rig.frames (3);

    auto* panel = sidebar.getBrowser();
    check (panel != nullptr && juce::DragAndDropContainer::findParentDragContainerFor (&panel->getFiles()) == &e,
           "the editor is the drag container above the Browser's list");

    const juce::StringArray paths { corpusFile ("nsynth-brass_acoustic_006-034-100.flac").getFullPathName(),
                                    corpusFile ("nsynth-bass_synthetic_068-036-100.flac").getFullPathName() };
    const auto description = ui::filedrag::describe (paths);
    check (ui::filedrag::filesIn (description) == paths && ui::filedrag::filesIn (paths.joinIntoString ("\n")) == paths
               && ui::filedrag::filesIn (juce::var ("relative/one.wav")).isEmpty(),
           "the description carries the absolute paths, and only those");

    auto& map = dynamic_cast<ui::MapView&> (e.getView (ViewKind::map));
    juce::DragAndDropTarget::SourceDetails details (description, panel != nullptr ? &panel->getFiles() : nullptr, { 200, 200 });
    check (map.isInterestedInDragSource (details), "the Map takes the Browser's drag");

    juce::StringArray external;
    auto move = true;
    check (e.shouldDropFilesWhenDraggedExternally (details, external, move) && external == paths && ! move,
           "past the window it leaves as the files themselves, copied");

    const auto image = ui::filedrag::image (paths, 2.0f);
    check (image.getImage().isValid() && image.getScale() > 1.9f && image.getImage().getWidth() > 40,
           "the pill under the pointer is drawn at the window's scale");
    m.setUiValue (uistate::sidebarMode, "groups");
    rig.frames (2);
}

//==============================================================================
void checkOpensInQuick (Rig& rig)
{
    std::printf ("Integration: one sound opens in Quick (PLAN.md, Two depths)\n");
    auto& e = rig.editor();
    auto& m = rig.model();
    const auto* upright = m.findGroup ("g00000003");
    if (upright == nullptr)
    {
        check (false, "the test instrument has its Upright group");
        return;
    }
    const auto uprightGroup = *upright;

    m.setView (engine::UiView::map);
    m.edit ("Clear the zones", [] (engine::Instrument& i)
    {
        for (auto& g : i.groups)
            g.zones.clear();
    });
    settle (rig);
    check (m.view() == engine::UiView::map, "an emptied instrument keeps its view");

    m.edit ("Add a sound", [&uprightGroup] (engine::Instrument& i)
    {
        i.groups.clear();
        i.groups.push_back (uprightGroup);
    });
    settle (rig);
    const auto quick = build::quickView (m.instrument());
    check (quick.has_value() && m.view() == engine::UiView::quick, "an edit that fills the empty instrument with one sound shows it in Quick");

    auto& quickView = dynamic_cast<ui::QuickView&> (e.getView (ViewKind::quick));
    const auto keys = quickView.keyboardKeys();
    check (e.getKeyboard().isVisible() && ! keys.isEmpty() && e.getKeyboard().getKeys().contains (keys.getStart())
               && e.getKeyboard().getKeys().contains (keys.getEnd() - 1),
           "the strip comes with Quick's keys, the editor following the view");

    juce::DragAndDropTarget::SourceDetails details (ui::filedrag::describe ({ corpusFile ("nsynth-bass_synthetic_068-036-100.flac").getFullPathName() }),
                                                     nullptr, { 100, 100 });
    check (quickView.isInterestedInDragSource (details), "Quick takes the Browser's drag of an audio file");

    m.setView (engine::UiView::map);
    e.getController().undo();
    settle (rig);
    e.getController().redo();
    settle (rig);
    check (build::quickView (m.instrument()).has_value() && m.view() == engine::UiView::map, "a redo of it keeps the view");

    // An import brings no view: one sound opens in Quick. An Agate document brings its own.
    const auto scratch = juce::File::getSpecialLocation (juce::File::tempDirectory)
                             .getChildFile ("agate-ui-integration-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()));
    scratch.createDirectory();
    const auto sound = corpusFile ("nsynth-bass_synthetic_068-036-100.flac");
    sound.copyFileTo (scratch.getChildFile (sound.getFileName()));
    const auto sfz = scratch.getChildFile ("one.sfz");
    sfz.replaceWithText ("<region> sample=" + sound.getFileName() + " pitch_keycenter=36\n");

    m.setView (engine::UiView::map);
    rig.frames (2);
    const auto opened = openAndWait (rig, sfz);
    check (opened && m.instrument().groups.size() == 1 && m.view() == engine::UiView::quick,
           "an SFZ of one sound opens in Quick (" + juce::String ((int) m.instrument().groups.size()) + " group, view "
               + uistate::toString (m.view()) + ")");

    m.setView (engine::UiView::map);
    rig.frames (2);
    const auto document = scratch.getChildFile ("one.agate");
    check (rig.processor().saveInstrumentFile (document).wasOk(), "it saves as a document, its view the Map");
    m.edit ("Rename the group", [] (engine::Instrument& i) { i.groups.front().name = "Changed"; });
    m.setView (engine::UiView::wave);
    settle (rig);
    const auto reopened = openAndWait (rig, document);
    check (reopened && m.view() == engine::UiView::map && m.instrument().groups.front().name != "Changed",
           "the document opens in the view it was saved with (" + uistate::toString (m.view()) + ")");
    scratch.deleteRecursively();
}

//==============================================================================
/** Which part of the window a component sits in, top to bottom in the Tab order DESIGN.md gives. */
int partOf (ui::AgateEditor& e, juce::Component* c)
{
    juce::Component* parts[] { &e.getHeader(), &e.getToolbar(), &e.activeView(), e.rightColumnContent(), &e.getKeyboard(),
                               &e.getAdvanced(), &e.getControlBar() };
    for (int i = 0; i < (int) std::size (parts); ++i)
        if (parts[i] != nullptr && (parts[i] == c || parts[i]->isParentOf (c)))
            return i;
    return -1;
}

void checkTabOrder (Rig& rig)
{
    std::printf ("Integration: Tab through every part, top to bottom, on every tab (DESIGN.md, Accessibility and focus)\n");
    auto& e = rig.editor();
    auto& m = rig.model();
    m.setUiValue (uistate::advancedOpen, true);

    struct Case { const char* name; engine::UiView view; const char* sidebar; };
    const Case cases[] { { "Quick", engine::UiView::quick, "groups" }, { "Map", engine::UiView::map, "groups" },
                         { "Map with the Browser", engine::UiView::map, "browser" }, { "Wave", engine::UiView::wave, "groups" },
                         { "Mod", engine::UiView::mod, "groups" } };
    for (const auto& c : cases)
    {
        m.setView (c.view);
        m.setUiValue (uistate::sidebarMode, c.sidebar);
        m.selectZones ({ "z00000005" });
        rig.frames (3);

        std::unique_ptr<juce::ComponentTraverser> traverser (e.createKeyboardFocusTraverser());
        auto* first = traverser->getDefaultComponent (&e);
        std::vector<int> parts;
        juce::StringArray unnamed, outside;
        auto* stop = first;
        for (int i = 0; i < 400 && stop != nullptr; ++i)
        {
            parts.push_back (partOf (e, stop));
            if (stop->getTitle().isEmpty())
                unnamed.add (juce::String (typeid (*stop).name()));
            if (! stop->isShowing() || ! e.getLocalBounds().contains (e.getLocalArea (stop, stop->getLocalBounds()).getCentre()))
                outside.add (stop->getTitle());
            stop = traverser->getNextComponent (stop);
            if (stop == first)
                break;
        }

        const auto ordered = std::is_sorted (parts.begin(), parts.end()) && std::find (parts.begin(), parts.end(), -1) == parts.end();
        std::array<int, 7> counts {};
        for (auto p : parts)
            if (p >= 0)
                ++counts[(size_t) p];
        // Every part shown has stops; the strip shows under the Map alone here (the test instrument is no Quick sound).
        const bool shown[] { true, true, true, e.rightColumnContent() != nullptr, e.getKeyboard().isVisible(), e.getAdvanced().isVisible(), true };
        auto every = true;
        for (size_t i = 0; i < counts.size(); ++i)
            every = every && (counts[i] > 0) == shown[i];
        juce::String tally;
        for (auto n : counts)
            tally << n << " ";
        check (ordered && every, juce::String (c.name) + ": header, toolbar, view, right column, keyboard, Advanced, control bar in order ("
                                     + tally.trim() + " stops)");
        check (unnamed.isEmpty() && outside.isEmpty(), juce::String (c.name) + ": every stop named and on screen"
                                                           + (unnamed.isEmpty() ? juce::String() : " (unnamed: " + unnamed.joinIntoString (", ") + ")")
                                                           + (outside.isEmpty() ? juce::String() : " (off screen: " + outside.joinIntoString (", ") + ")"));
    }
    m.setUiValue (uistate::advancedOpen, false);
    m.setUiValue (uistate::sidebarMode, "groups");
    m.setView (engine::UiView::map);
    rig.frames (2);
}

//==============================================================================
void checkBrowserSummary (Rig& rig)
{
    std::printf ("Integration: the Browser's preview in the status line (board 07)\n");
    auto& e = rig.editor();
    auto& m = rig.model();
    m.setView (engine::UiView::quick);
    m.setUiValue (uistate::sidebarMode, "browser");
    rig.frames (3);

    auto* panel = dynamic_cast<ui::SidebarView&> (e.getView (ViewKind::sidebar)).getBrowser();
    auto& browser = m.browser();
    if (panel == nullptr)
    {
        check (false, "the Browser is made when the sidebar shows it");
        return;
    }
    // A click on a row previews it, as the user's would.
    panel->openFolder (juce::File (AGATE_TEST_DATA_DIR).getChildFile ("corpus"));
    for (int i = 0; i < 800 && (! browser.finished() || browser.entries().empty()); ++i)
        Rig::pump (10);
    rig.frames (2);
    auto row = -1;
    for (size_t i = 0; i < panel->rows().size() && row < 0; ++i)
        if (panel->rows()[i].file.hasFileExtension ("flac;wav"))
            row = (int) i;
    if (row >= 0 && panel->getFiles().onClick != nullptr)
        panel->getFiles().onClick (row, ui::BrowserPanel::fName, {});
    for (int i = 0; i < 200 && panel->summary().isEmpty(); ++i)
    {
        Rig::pump (5);
        rig.audio (0.01);
        rig.frames (1);
    }
    e.getStatusLine().update();
    const auto shown = e.getStatusLine().shownSummary();
    check (shown.contains ("Previewing"), "while a file previews the status line says so over the view's summary ('" + shown + "')");
    browser.stopPreview();
    for (int i = 0; i < 100 && panel->summary().isNotEmpty(); ++i)
    {
        Rig::pump (5);
        rig.audio (0.01);
        rig.frames (1);
    }
    rig.frames (2);
    e.getStatusLine().update();
    check (! e.getStatusLine().shownSummary().contains ("Previewing"), "and lets it go when the preview stops");
    m.setUiValue (uistate::sidebarMode, "groups");
    m.setView (engine::UiView::map);
    rig.frames (2);
}

/** One instrument of a pack: the header names it, nothing is unsaved, and the Wave view's analysis reads its sample. */
void checkPackInstrument (Rig& rig)
{
    std::printf ("Integration: an instrument inside a pack (its name in the header, its loop candidates)\n");
    auto& e = rig.editor();
    auto& m = rig.model();

    juce::Random random (11);
    auto instrument = engine::newInstrument (random);
    instrument.meta.name = "Muted Trumpet";
    engine::SampleRef sample;
    sample.id = "s00000001";
    sample.absolutePath = corpusFile ("vsco-Sum_SHTrumpet_sus_C3_v1_rr1.flac").getFullPathName();
    instrument.samples.push_back (sample);
    engine::Zone zone;
    zone.id = "z00000001";
    zone.sampleId = sample.id;
    zone.rootKey = 60;
    instrument.groups[0].zones.push_back (zone);
    engine::assignHandles (instrument);

    const juce::TemporaryFile temporary (".agatepack");
    const auto& pack = temporary.getFile();
    check (formats::pack::write ({ { instrument, formats::locateSamples (instrument, {}, {}) } }, pack).result.wasOk(), "the pack is written");
    check (openAndWait (rig, pack, "Muted Trumpet.agate", "Muted Trumpet"), "the pack's instrument opens");
    rig.frames (2);

    auto& header = e.getHeader();
    header.update();
    check (header.getPresetName().getTitle() == "Preset: Muted Trumpet", "the header names it, with no unsaved mark ('" + header.getPresetName().getTitle() + "')");
    m.edit ("Rename group", [] (engine::Instrument& i) { i.groups[0].name = "Changed"; });
    rig.frames (2);
    header.update();
    check (header.getPresetName().getTitle() == "Preset: Muted Trumpet, modified", "an edit marks it ('" + header.getPresetName().getTitle() + "')");

    m.selectZones ({ m.instrument().groups[0].zones[0].id });
    m.setView (engine::UiView::wave);
    rig.frames (2);
    auto& wave = dynamic_cast<ui::WaveView&> (e.getView (ViewKind::wave));
    wave.waitForDataForTest (30000);
    rig.frames (2);
    const auto* found = wave.candidates();
    check (found != nullptr && ! found->candidates.empty(), "the Wave view lists loop candidates for a sample in a pack ("
                                                                 + juce::String (found != nullptr ? (int) found->candidates.size() : 0) + " " + wave.candidatesStatus() + ")");
    m.setView (engine::UiView::map);
    rig.frames (2);
}

const CheckRegistration integrationChecks { "integration", [] (Rig& rig)
{
    checkAddModulation (rig);
    checkSharedSelection (rig);
    checkFileDrags (rig);
    checkTabOrder (rig);
    checkBrowserSummary (rig);
    checkOpensInQuick (rig);
    checkPackInstrument (rig);
} };

} // namespace
