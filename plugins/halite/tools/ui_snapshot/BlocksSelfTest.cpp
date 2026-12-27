#include "ScannedSong.h"
#include "SelfTest.h"
#include "SelfTestParts.h"

#include "common/testing/EditorSelfTest.h"
#include "common/testing/WorkbenchSelfTest.h"
#include "common/ui/workbench/UserSettings.h"
#include "ui/UiState.h"

/** Blocks' part of the editor self-test (src/ui/DESIGN.md, Blocks), on a real processor and a transport of its own. */
namespace
{
using namespace halite;
using namespace halite::selftest;
using ui::BlocksView;
using Block = dsp::blocks::Block;
using Song = dsp::blocks::Song;
using Grab = BlocksView::Grab;

const juce::ModifierKeys shift (juce::ModifierKeys::shiftModifier), command (juce::ModifierKeys::commandModifier);

/** A processor with a song scanned and the editor open on it, the parts by name. */
struct Fixture
{
    explicit Fixture (double seconds = 40.0)
    {
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        resetParams (p);
        song.scan (seconds);
        song.playTo (10.0, false);
        editor = std::make_unique<HaliteEditor> (p);
        editor->setSize (1200, 720);
        editor->setVisible (true);
        frames (*editor, 3);
        undo().clearUndoHistory();
    }

    ui::BlocksModel& model() { return editor->getBlocks(); }
    BlocksView& view() { return editor->getBlocksView(); }
    ui::BlocksSidebar& sidebar() { return editor->getBlocksSidebar(); }
    ScanControl& scan() { return p.getScan(); }
    juce::UndoManager& undo() { return editor->getController().getUndoManager(); }
    const Song& known() { return p.getScan().song(); }

    void frame (int n = 1)
    {
        frames (*editor, n);
        // As a window would: the chips and lines are placed by painting.
        snapshotOf (view());
    }

    std::vector<Block> inView (float least = 2.0f)
    {
        std::vector<Block> found;
        for (const auto& b : model().blocks())
            if (view().songMap().xOf (b.start) > 40.0f && view().songMap().xOf (b.end) < (float) view().getWidth() - 140.0f && model().cutOf (b) >= least)
                found.push_back (b);
        return found;
    }

    float middle (const Block& b) { return view().songMap().xOf (0.5 * (b.start + b.end)); }

    /** On the block's body, clear of its lower edge and of the threshold. */
    juce::Point<float> onBody (const Block& b)
    {
        const auto plot = view().geometry().timeline.plot;
        for (auto y = plot.getBottom() - 12.0f; y > plot.getY(); y -= 4.0f)
            if (view().targetAt ({ middle (b), y }) == BlocksView::Target { Grab::body, b.id } && std::abs (y - view().cutBottom (b)) > 8.0f)
                return { middle (b), y };
        return { middle (b), view().cutBottom (b) };
    }

    /** A place in the plot with no block near it. */
    juce::Point<float> empty()
    {
        const auto plot = view().geometry().timeline.plot;
        for (auto x = plot.getX() + 30.0f; x < plot.getRight() - 150.0f; x += 3.0f)
        {
            auto clear = true;
            for (auto d = -14.0f; d <= 14.0f; d += 2.0f)
                clear = clear && view().targetAt ({ x + d, plot.getBottom() - 6.0f }).grab == Grab::none;
            if (clear)
                return { x, plot.getBottom() - 6.0f };
        }
        return { 0.0f, 0.0f };
    }

    /** One edit made one undo step that takes everything back, and Redo makes it again. */
    bool oneStep (const Song& before)
    {
        const auto after = known();
        const auto had = undo().canUndo();
        undo().undo();
        const auto back = known().blocks == before.blocks && ! undo().canUndo();
        undo().redo();
        const auto again = known().blocks == after.blocks;
        undo().undo();
        undo().clearUndoHistory();
        frame();
        return had && back && again;
    }

    HaliteProcessor p;
    ScannedSong song { p };
    std::unique_ptr<HaliteEditor> editor;
};

const Block* blockOf (Fixture& f, std::uint32_t id) { return f.model().find (id); }

juce::String figure (float v, int places = 2) { return juce::String (v, places); }

//==============================================================================
void checkModes()
{
    std::printf ("Auto and Blocks\n");
    auto owned = std::make_unique<HaliteProcessor>();
    auto& p = *owned;
    resetParams (p);
    ScannedSong song (p);
    Programme idle;
    idle.prepare (p);
    idle.play (p, 1.0);
    auto editor = std::make_unique<HaliteEditor> (p);
    editor->setSize (1200, 720);
    editor->setVisible (true);
    frames (*editor, 2);
    auto& c = editor->getController();
    auto& bar = editor->getControlBar();
    auto& tools = editor->getToolbar();
    auto& main = editor->getMainView();

    check (! c.isBlocks() && main.getTimeline().isVisible() && ! main.getBlocks().isVisible() && bar.getLearn().isVisible() && ! bar.getScan().isVisible()
               && tools.getTabs().isVisible() && tools.getFreeze().isVisible() && ! tools.getFollow().isVisible(),
           "Auto is what opens: the Timeline, its tabs, Freeze and Learn");
    const auto liveMeters = editor->getLayout().meters.getX(), liveBar = editor->getLayout().controlBar.getY();
    const auto learnAt = bar.getLearn().getBounds();

    editor->getModel().setFrozen (true);
    click (tools.getMode().segment (1));
    frames (*editor, 2);
    check (c.isBlocks() && p.getScan().isOn() && main.getBlocks().isVisible() && ! main.getTimeline().isVisible() && ! main.getCloud().isVisible(),
           "a click on Blocks shows the block view");
    check (! tools.getTabs().isVisible() && ! tools.getFreeze().isVisible() && tools.getFollow().isVisible() && ! bar.getLearn().isVisible()
               && bar.getScan().isVisible() && bar.getScan().getBounds() == learnAt && editor->getBlocksSidebar().isVisible() && ! editor->getSidebar().isVisible(),
           "the tabs give way, Follow stands in Freeze's place, Scan in Learn's, the block list in the events'");
    check (editor->getLayout().meters.getX() == liveMeters && editor->getLayout().controlBar.getY() == liveBar && ! editor->getModel().isFrozen(),
           "the meters and the control bar stay where they were; a frozen display runs on");
    check (editor->getStatusLine().shownSummary().startsWith ("Blocks"), ("the mode summary: " + editor->getStatusLine().shownSummary()).toRawUTF8());

    // Each mode has its own shape.
    const auto liveShape = c.choice (params::shape);
    check (bar.getShape().getIndex() == (int) Shape::wide, "Blocks starts on Wide");
    click (bar.getShape().segment ((int) Shape::spectral));
    frames (*editor, 1);
    const auto kept = p.getScan().shape() == Shape::spectral && c.choice (params::shape) == liveShape;
    click (tools.getMode().segment (0));
    frames (*editor, 2);
    check (kept && ! p.getScan().isOn() && bar.getShape().getIndex() == liveShape && main.getTimeline().isVisible(),
           "Shape sets Blocks' own; Auto's is as it was on the way back");
    p.getScan().setShape (Shape::wide);

    // With the song running already, there is nothing to wait for.
    song.begin (0.0);
    song.play (1.0);
    click (tools.getMode().segment (1));
    const auto started = p.getScan().isActive();
    song.play (1.0);
    frames (*editor, 1);
    check (started && p.getScan().state() == ScanState::scanning, "turned on while the song plays and nothing is scanned, it scans at once");
    p.getScan().stop();
}

void checkScan()
{
    std::printf ("Scan\n");
    auto owned = std::make_unique<HaliteProcessor>();
    auto& p = *owned;
    resetParams (p);
    ScannedSong song (p);
    Programme idle;
    idle.prepare (p);
    idle.play (p, 1.0);
    p.getScan().setOn (true);
    auto editor = std::make_unique<HaliteEditor> (p);
    editor->setSize (1200, 720);
    editor->setVisible (true);
    frames (*editor, 2);
    auto& scan = editor->getControlBar().getScan();
    auto& view = editor->getBlocksView();
    using Face = ui::ScanButton::Face;

    check (scan.getFace() == Face::scan && scan.getText() == "Scan" && view.emptyText().startsWith ("Press Scan, then play the song"),
           "nothing scanned: Scan, and the view says in one sentence what to do");
    click (scan);
    frames (*editor, 1);
    check (scan.getFace() == Face::armed && scan.getText() == "Play the song" && view.emptyText().startsWith ("Play the song"), "pressed: Play the song");
    auto hear = [&] (int quarters)
    {
        for (int i = 0; i < quarters; ++i)
        {
            idle.play (p, 0.25);
            p.getScan().service();
            frames (*editor, 15);
        }
    };
    hear (8);
    const auto patient = view.emptyText().startsWith ("Play the song");
    hear (12);
    check (patient && view.emptyText() == ui::BlocksView::noPosition, "audio for four seconds and no song position from the host: the view says what is missing");
    click (scan);
    frames (*editor, 1);
    check (scan.getFace() == Face::scan, "pressed again, it lets go");

    click (scan);
    song.begin (0.0);
    song.play (12.0);
    frames (*editor, 1);
    check (scan.getFace() == Face::scanning && scan.getText().startsWith ("Scanning 0:1") && ! p.getScan().song().blocks.empty(),
           ("while it listens the time runs and blocks are there already: " + scan.getText() + ", " + juce::String ((int) p.getScan().song().blocks.size())).toRawUTF8());
    check (editor->getBlocks().window().contains (editor->getBlocks().playhead().seconds), "and the view follows the playhead");
    song.stop();
    frames (*editor, 1);
    const auto found = (int) p.getScan().song().blocks.size();
    check (scan.getFace() == Face::scanned && scan.getText() == "Scan", "the transport stops: the scan is done");
    check (editor->getStatusLine().shownHelp().text == juce::String (found) + " esses found.",
           ("and the status line says what it found: " + editor->getStatusLine().shownHelp().text).toRawUTF8());

    // A setting the blocks' levels depend on.
    const auto before = valueOf (p, params::detectLow);
    setParam (p, params::detectLow, before + 700.0f);
    song.play (0.25);
    frames (*editor, 1);
    check (scan.getFace() == Face::again && scan.getText() == "Scan again" && scan.getHelp().title == "Scan again", "Detect Low moved: Scan again");
    const auto& older = editor->getBlocks().olderPlaces();
    check (older.size() == 1 && older[0] == editor->getBlocks().extent(), "and the view marks the whole song as scanned with other settings");
    setParam (p, params::detectLow, before);
    song.play (0.25);
    frames (*editor, 1);
    check (scan.getFace() == Face::scanned && older.empty(), "and back: the scan holds again");

    // Edits outlive the next scan; one whose ess is gone is told of.
    auto& control = p.getScan();
    const auto third = control.song().blocks[2].id;
    control.setTrim (std::array { third }, -2.0f);
    click (scan);
    song.begin (0.0);
    song.play (12.0);
    frames (*editor, 1);
    song.stop();
    frames (*editor, 1);
    check (control.report().kept == 1 && editor->getStatusLine().shownHelp().text.contains ("1 change kept") && view.shownWarning().isEmpty(),
           ("a new scan keeps the trim: " + editor->getStatusLine().shownHelp().text).toRawUTF8());

    std::vector<std::uint32_t> all;
    for (const auto& b : control.song().blocks)
        all.push_back (b.id);
    control.setTrim (all, -3.0f);
    click (scan);
    song.begin (0.0);
    song.getProgramme().setEsses (false);
    song.play (12.0);
    frames (*editor, 1);
    song.stop();
    frames (*editor, 1);
    const auto lost = control.report().lost;
    const auto told = juce::String (lost) + (lost == 1 ? " change lost" : " changes lost");
    check (lost > 0 && view.shownWarning().startsWith (told) && editor->getStatusLine().shownHelp().text.contains (told),
           ("where the recording is another one the changes go, and the view says so in caution: " + view.shownWarning()).toRawUTF8());
    frames (*editor, 190);
    check (view.shownWarning().isEmpty(), "for three seconds");

    // Scanned again in part: what is left keeps the mark, and its blocks go on.
    setParam (p, params::detectLow, before + 700.0f);
    click (scan);
    song.begin (0.0);
    song.play (5.0);
    song.stop();
    frames (*editor, 1);
    check (older.size() == 1 && older[0].getStart() > 4.0 && older[0].getStart() < 6.0 && older[0].getEnd() > 11.0
               && scan.getFace() == Face::again && editor->getBlocks().playsAt (9.0),
           "scanned again in part, only the rest is marked, and works on");
}

//==============================================================================
void checkDrags()
{
    std::printf ("Blocks under the hand\n");
    Fixture f;
    auto& v = f.view();
    auto& m = f.model();
    f.frame();
    const auto shown = f.inView();
    check (shown.size() >= 3, ("the programme has blocks to work on in view (" + juce::String ((int) shown.size()) + ")").toRawUTF8());
    if (shown.size() < 3)
        return;
    const auto a = shown[0], b = shown[1], c = shown[2];
    const auto pxPerDb = v.geometry().timeline.cutPxPerDb;
    const auto start = f.known();

    // The trim: what the pointer moved, over the cut's own scale, in tenths.
    const auto from = f.onBody (a);
    dragFromTo (v, from, from.translated (0.0f, 24.0f));
    const auto wanted = -std::round (24.0f / pxPerDb * 10.0f) * 0.1f;
    check (near (blockOf (f, a.id)->trimDb, wanted, 0.001f) && m.selection() == std::vector { a.id },
           ("a block pulled down 24 px cuts " + figure (-wanted, 1) + " dB more, exactly (" + figure (blockOf (f, a.id)->trimDb) + "), and is selected").toRawUTF8());
    f.frame();
    check (near (v.cutBottom (*blockOf (f, a.id)) - v.cutBottom (a), -wanted * pxPerDb, 0.1f), "its lower edge went with the pointer");
    check (f.oneStep (start), "one undo step, back and forth");

    dragFromTo (v, from, from.translated (0.0f, 50.0f), shift);
    check (near (blockOf (f, a.id)->trimDb, -std::round (10.0f / pxPerDb * 10.0f) * 0.1f, 0.11f), ("Shift moves a fifth as far (" + figure (blockOf (f, a.id)->trimDb) + ")").toRawUTF8());
    check (f.oneStep (start), "one undo step");

    // Shift in mid-drag moves nothing.
    v.mouseDown (dragEvent (v, from, from, {}, false));
    v.mouseDrag (dragEvent (v, from, from.translated (0.0f, 30.0f), {}, true));
    const auto coarse = blockOf (f, a.id)->trimDb;
    v.mouseDrag (dragEvent (v, from, from.translated (0.0f, 30.0f), shift, true));
    const auto held = blockOf (f, a.id)->trimDb;
    v.mouseDrag (dragEvent (v, from, from.translated (0.0f, 50.0f), shift, true));
    const auto fine = blockOf (f, a.id)->trimDb;
    check (near (held, coarse, 0.001f) && near (fine, coarse - 4.0f / pxPerDb, 0.06f),
           ("Shift pressed in mid-drag holds the value, then goes finely (" + figure (coarse) + ", " + figure (held) + ", " + figure (fine) + ")").toRawUTF8());
    check (f.editor->getStatusLine().shownHelp().title.startsWith ("Trim ") || (frames (*f.editor, 1), f.editor->getStatusLine().shownHelp().title.startsWith ("Trim ")),
           ("the status line reads the value under the hand: " + f.editor->getStatusLine().shownHelp().title + " " + f.editor->getStatusLine().shownHelp().text).toRawUTF8());
    check (f.editor->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)) && f.known().blocks == start.blocks && ! f.undo().canUndo(),
           "Escape puts it back, with no undo step");
    v.mouseDrag (dragEvent (v, from, from.translated (0.0f, 90.0f), {}, true));
    v.mouseUp (dragEvent (v, from, from.translated (0.0f, 90.0f), {}, true));
    check (f.known().blocks == start.blocks && ! f.undo().canUndo(), "and the rest of that drag does nothing");

    // Up past no cut and down past the deepest: the way back is felt at once.
    const auto topLimit = m.automaticCutOf (a);
    dragFromTo (v, from, from.translated (0.0f, -400.0f));
    check (near (blockOf (f, a.id)->trimDb, topLimit, 0.06f) && near (m.cutOf (*blockOf (f, a.id)), 0.0f, 0.06f), "pushed up past the top it stops where the cut is gone");
    f.oneStep (start);
    dragFromTo (v, from, from.translated (0.0f, 900.0f));
    check (near (m.cutOf (*blockOf (f, a.id)), dsp::blocks::deepestCutDb, 0.06f) && blockOf (f, a.id)->trimDb >= -dsp::blocks::trimLimitDb,
           "pulled down it stops at 24 dB");
    f.oneStep (start);

    // Several together.
    m.select ({ a.id, b.id, c.id }, b.id);
    f.scan().setTrim (std::array { b.id }, 1.0f);
    f.undo().clearUndoHistory();
    const auto uneven = f.known();
    f.frame();
    const auto onB = f.onBody (*blockOf (f, b.id));
    dragFromTo (v, onB, onB.translated (0.0f, 20.0f));
    const auto step = -std::round (20.0f / pxPerDb * 10.0f) * 0.1f;
    check (near (blockOf (f, a.id)->trimDb, step, 0.001f) && near (blockOf (f, b.id)->trimDb, 1.0f + step, 0.001f) && near (blockOf (f, c.id)->trimDb, step, 0.001f)
               && m.selection().size() == 3,
           "selected blocks move together, each from its own trim");
    check (f.oneStep (uneven), "one undo step for all of them");
    f.scan().setTrim (std::array { b.id }, 0.0f);
    m.clearSelection();
    f.undo().clearUndoHistory();
    f.frame();

    // The edges.
    const auto& map = v.songMap();
    const auto plot = v.geometry().timeline.plot;
    const juce::Point<float> right (map.xOf (a.end) + 1.0f, plot.getBottom() - 8.0f), left (map.xOf (a.start) - 1.0f, plot.getBottom() - 8.0f);
    check (v.targetAt (right) == BlocksView::Target { Grab::endEdge, a.id } && v.targetAt (left) == BlocksView::Target { Grab::startEdge, a.id },
           "a pixel off either side the edge is under the pointer");
    dragFromTo (v, right, right.translated (12.0f, 0.0f));
    check (std::abs (blockOf (f, a.id)->end - (a.end + 12.0 / map.pixelsPerSecond())) < 0.002 && near ((float) blockOf (f, a.id)->start, (float) a.start, 1.0e-5f)
               && blockOf (f, a.id)->edgesByHand,
           ("the right edge pulled 12 px out: " + figure ((float) (1000.0 * (blockOf (f, a.id)->end - a.end)), 1) + " ms longer").toRawUTF8());
    check (f.oneStep (start), "one undo step");
    dragFromTo (v, left, left.translated (400.0f, 0.0f));
    check (blockOf (f, a.id)->end - blockOf (f, a.id)->start >= dsp::blocks::minBlockSeconds - 1.0e-6 && blockOf (f, a.id)->end <= a.end + 1.0e-6,
           "the left edge pushed past the right one stops at the shortest block");
    check (f.oneStep (start), "one undo step");
    v.mouseMove (dragEvent (v, right, right, {}, false));
    const auto across = v.getMouseCursor() == juce::MouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    v.mouseMove (dragEvent (v, from, from, {}, false));
    const auto down = v.getMouseCursor() == juce::MouseCursor (juce::MouseCursor::UpDownResizeCursor);
    v.mouseMove (dragEvent (v, f.empty(), f.empty(), {}, false));
    check (across && down && v.getMouseCursor() == juce::MouseCursor (juce::MouseCursor::NormalCursor), "the pointer's shape says what a drag will do");

    // A block turned off comes back under the hand, from the outline it showed.
    f.scan().setOff (std::array { a.id }, true);
    f.undo().clearUndoHistory();
    const auto withOff = f.known();
    f.frame();
    dragFromTo (v, from, from.translated (0.0f, 24.0f));
    check (! blockOf (f, a.id)->off && near (blockOf (f, a.id)->trimDb, wanted, 0.001f), "a block that is off is turned on by dragging it");
    check (f.oneStep (withOff), "one undo step");
    f.scan().setOff (std::array { a.id }, false);
    f.undo().clearUndoHistory();
    f.frame();

    // A second finger.
    const auto finger = secondPointer();
    v.mouseDown (dragEvent (v, from, from, {}, false));
    v.mouseDrag (dragEvent (v, from, from.translated (0.0f, 24.0f), {}, true));
    pointerDrag (finger, v, f.onBody (c), f.onBody (c).translated (0.0f, 40.0f));
    v.mouseUp (dragEvent (v, from, from.translated (0.0f, 24.0f), {}, true));
    check (near (blockOf (f, a.id)->trimDb, wanted, 0.001f) && near (blockOf (f, c.id)->trimDb, 0.0f), "a second finger is ignored while the first drags");
    check (f.oneStep (start), "one undo step");

    // The threshold, over the same view.
    const auto threshold = valueOf (f.p, params::threshold);
    const juce::Point<float> line (f.empty().x, v.getThresholds().lineY (ui::Band::ess));
    check (v.targetAt (line).grab == Grab::threshold, "the threshold line is there to drag");
    dragFromTo (v, line, line.translated (0.0f, -20.0f));
    const auto generation = m.generation();
    frames (*f.editor, 1);
    check (valueOf (f.p, params::threshold) > threshold + 0.5f && m.generation() != generation && m.cutOf (*blockOf (f, a.id)) < m.cutOf (a) + 0.001f,
           "dragging it moves Threshold, and every block follows");
    f.undo().undo();
    check (near (valueOf (f.p, params::threshold), threshold), "one undo step");
    f.frame();

    // A release the view never heard of, then the editor closed in mid-drag.
    f.undo().clearUndoHistory();
    v.mouseDown (dragEvent (v, from, from, {}, false));
    v.mouseDrag (dragEvent (v, from, from.translated (0.0f, 24.0f), {}, true));
    f.editor.reset();
    check (! f.scan().isEditing() && f.scan().song().blocks != start.blocks, "the editor closed in mid-drag ends the edit where it stands");
    f.p.getUndoManager().undo();
    check (f.scan().song().blocks == start.blocks, "one undo step");
}

void checkSelection()
{
    std::printf ("Selection, keys and the menu\n");
    Fixture f;
    auto& v = f.view();
    auto& m = f.model();
    auto& list = f.sidebar().getList();
    f.frame();
    const auto shown = f.inView (0.0f);
    if (shown.size() < 4)
    {
        check (false, "the programme has blocks in view");
        return;
    }
    const auto start = f.known();
    const auto a = shown[0], b = shown[1], c = shown[2], d = shown[3];

    clickAt (v, f.onBody (b));
    f.frame();
    check (m.selection() == std::vector { b.id } && ! list.rowArea (m.indexOf (b.id)).isEmpty() && ! f.undo().canUndo(),
           "a click selects a block, its row comes into the list, nothing is edited");
    v.mouseDown (dragEvent (v, f.onBody (d), f.onBody (d), shift, false));
    v.mouseUp (dragEvent (v, f.onBody (d), f.onBody (d), shift, false));
    check (m.selection().size() == (size_t) (m.indexOf (d.id) - m.indexOf (b.id) + 1), "Shift-click takes all in between");
    v.mouseDown (dragEvent (v, f.onBody (c), f.onBody (c), command, false));
    v.mouseUp (dragEvent (v, f.onBody (c), f.onBody (c), command, false));
    check (! m.isSelected (c.id) && m.isSelected (b.id) && m.isSelected (d.id), "Ctrl-click takes one out");
    clickAt (v, f.empty());
    check (m.selection().empty(), "a click beside the blocks lets go");

    // The marquee.
    const auto plot = v.geometry().timeline.plot;
    const juce::Point<float> free = f.empty();
    const auto to = v.songMap().xOf (d.end) + 8.0f;
    auto expected = 0;
    for (const auto& x : m.blocks())
        if (x.end > v.songMap().secondsAt (std::min (free.x, to)) && x.start < v.songMap().secondsAt (std::max (free.x, to)))
            ++expected;
    dragFromTo (v, free, { to, plot.getCentreY() });
    check ((int) m.selection().size() == expected && expected > 0 && ! f.undo().canUndo(), ("drawn over an empty place it selects what it touches (" + juce::String (expected) + ")").toRawUTF8());

    // Keys.
    f.model().select ({ b.id }, b.id);
    auto key = [&] (int code, juce::ModifierKeys mods = {}) { return v.keyPressed (juce::KeyPress (code, mods, 0)); };
    key (juce::KeyPress::rightKey);
    const auto next = m.primary()->id;
    key (juce::KeyPress::leftKey);
    check (next == m.blocks()[(size_t) m.indexOf (b.id) + 1].id && m.primary()->id == b.id && m.selection().size() == 1, "Right and Left step through the blocks");

    const auto trims = std::abs (m.automaticCutOf (b)) >= 2.0f ? b : f.inView().front();
    m.select ({ trims.id }, trims.id);
    for (int i = 0; i < 4; ++i)
        key (juce::KeyPress::downKey);
    key (juce::KeyPress::upKey);
    key (juce::KeyPress::downKey, shift);
    check (near (blockOf (f, trims.id)->trimDb, -1.6f, 0.001f), ("Up and Down trim 0.5 dB, with Shift 0.1 dB (" + figure (blockOf (f, trims.id)->trimDb) + ")").toRawUTF8());
    frames (*f.editor, 40);
    check (! f.scan().isEditing() && f.oneStep (start), "a burst of them is one undo step");

    key (juce::KeyPress::downKey);
    f.editor->getController().undo();
    check (f.known().blocks == start.blocks, "Undo in the middle of a burst takes back the whole burst");
    f.undo().clearUndoHistory();
    f.frame();

    key (juce::KeyPress::deleteKey);
    check (blockOf (f, trims.id) != nullptr && blockOf (f, trims.id)->off && f.oneStep (start), "Delete turns a found block off; one undo step");
    m.setSelectedTrim (-4.0f);
    f.undo().clearUndoHistory();
    const auto trimmed = f.known();
    f.frame();
    key (juce::KeyPress::returnKey);
    check (near (blockOf (f, trims.id)->trimDb, 0.0f) && f.oneStep (trimmed), "Return resets it; one undo step");
    v.mouseDoubleClick (dragEvent (v, f.onBody (*blockOf (f, trims.id)), f.onBody (*blockOf (f, trims.id)), {}, false));
    check (near (blockOf (f, trims.id)->trimDb, 0.0f) && f.oneStep (trimmed), "so does a double-click");
    f.scan().reset (std::array { trims.id });
    f.undo().clearUndoHistory();
    v.keyPressed (juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0));
    const auto all = m.selection().size() == m.blocks().size();
    key (juce::KeyPress::escapeKey);
    check (all && m.selection().empty(), "Ctrl + A selects them all, Escape lets go");

    // Drawn by hand.
    f.frame();
    const auto gap = f.empty();
    const auto at = v.songMap().secondsAt (gap.x);
    v.mouseDoubleClick (dragEvent (v, gap, gap, {}, false));
    const auto* drawn = m.primary();
    const auto fits = drawn != nullptr && drawn->byHand && drawn->start <= at && drawn->end >= at;
    check (fits && m.selection().size() == 1, "a double-click beside the blocks draws one there, selected");
    check (f.known().blocks.size() == start.blocks.size() + 1 && f.oneStep (start), "one undo step");
    v.performMenuItem (BlocksView::addItem, at);
    f.undo().clearUndoHistory();
    const auto withDrawn = f.known();
    f.frame();
    key (juce::KeyPress::deleteKey);
    check (f.known().blocks.size() == start.blocks.size() && f.oneStep (withDrawn), "Delete takes a drawn one away again");
    f.scan().remove (std::array { withDrawn.blocks[0].id == 0 ? 0u : m.primary() != nullptr ? m.primary()->id : 0u });
    for (const auto& x : std::vector<Block> (f.known().blocks))
        if (x.byHand)
            f.scan().remove (std::array { x.id });
    f.scan().reset (std::vector<std::uint32_t> { a.id, b.id, c.id, d.id });
    f.undo().clearUndoHistory();
    f.frame();

    // The menu.
    m.select ({ trims.id }, trims.id);
    auto names = [] (const juce::PopupMenu& menu)
    {
        juce::StringArray n;
        for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
            if (! it.getItem().isSeparator)
                n.add (it.getItem().text);
        return n;
    };
    const auto items = names (v.menuFor ({ Grab::body, trims.id }, trims.start));
    check (items.contains ("Trim...") && items.contains ("Turn off") && items.contains ("Reset") && ! items.contains ("Delete") && items[items.size() - 1].contains ("manual"),
           ("the menu on a block: " + items.joinIntoString (", ")).toRawUTF8());
    v.performMenuItem (BlocksView::offItem, trims.start);
    check (names (v.menuFor ({ Grab::body, trims.id }, trims.start)).contains ("Turn on") && f.oneStep (f.known().blocks.empty() ? start : [&]
           {
               auto s = f.known();
               for (auto& x : s.blocks)
                   if (x.id == trims.id)
                       x.off = false;
               return s;
           }()),
           "Turn off, then Turn on is offered; one undo step");
    v.openTrimEntry();
    const auto open = v.isEntryOpen();
    v.commitEntryForTest (juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92")) + "3,4 dB");
    check (open && ! v.isEntryOpen() && near (blockOf (f, trims.id)->trimDb, -3.4f, 0.001f), "Trim... takes a typed value, with a comma or a real minus too");
    f.undo().undo();
    f.frame();

    v.performMenuItem (BlocksView::forgetItem, 0.0);
    f.frame();
    const auto gone = f.known().empty() && v.emptyText().isNotEmpty() && m.extent().isEmpty();
    f.undo().undo();
    f.frame();
    check (gone && f.known().blocks.size() == start.blocks.size(), "Forget the scan empties the view; Undo brings it back");

    // The list and the view are one selection.
    f.frame();
    const auto far = m.blocks().back();
    m.choose ((int) m.blocks().size() - 1);
    f.frame();
    const auto window = m.window();
    check (far.start >= window.getStart() && far.end <= window.getEnd() && ! list.rowArea (m.indexOf (far.id)).isEmpty(), "a block chosen in the list comes into view");
    const auto row = list.firstShown() + 1;
    const auto centre = list.rowArea (row).toFloat().getCentre();
    clickAt (list, centre);
    f.frame();
    check (m.primary() != nullptr && m.indexOf (m.primary()->id) == row, "a click on a row selects its block");
    list.keyPressed (juce::KeyPress (juce::KeyPress::downKey));
    check (m.indexOf (m.primary()->id) == row + 1, "Down steps on in the list");
    f.scan().setTrim (std::array { m.primary()->id }, -2.0f);
    f.frame();
    const auto texts = list.textsOf (*m.primary());
    const juce::String minus (juce::CharPointer_UTF8 ("\xe2\x88\x92"));
    check (texts[3] == minus + "2.0" && texts[0] == ui::scales::clockText (m.primary()->start), ("a row reads " + juce::StringArray (texts.data(), 4).joinIntoString (" | ")).toRawUTF8());

    // What a screen reader reads.
    const auto value = [] (juce::Component& part)
    {
        auto* h = part.getAccessibilityHandler();
        return h != nullptr && h->getValueInterface() != nullptr ? h->getValueInterface()->getCurrentValueAsString() : juce::String();
    };
    f.editor->addToDesktop (0);
    pump (30);
    const auto read = value (v);
    check (read.startsWith (texts[0] + ", level ") && read.contains (" dB, cut ") && read.endsWith ("trim " + minus + "2.0 dB") && value (list) == read,
           ("the view's accessible value reads the selected block: " + read).toRawUTF8());
    v.mouseExit (dragEvent (v, {}, {}, {}, false));
    frames (*f.editor, 200);    // the last message goes first
    v.grabKeyboardFocus();
    pump (30);
    frames (*f.editor, 1);
    check (v.hasKeyboardFocus (false) && f.editor->getStatusLine().shownHelp().text.contains ("Up and Down trim"), ("in focus the status line tells its keys: " + juce::String ((int) v.hasKeyboardFocus (false)) + " " + f.editor->getStatusLine().shownHelp().text).toRawUTF8());
    const auto totals = f.sidebar().getTotals().texts();
    check (totals[0] == juce::String (m.totals().cutting) && totals[2] == "1", ("the totals: " + juce::StringArray (totals.data(), 3).joinIntoString (" | ")).toRawUTF8());
    auto counted = 0;
    for (const auto n : f.sidebar().getLevels().bars())
        counted += n;
    check (counted == (int) m.blocks().size() && f.sidebar().getLevels().readout() == "0:40 scanned", ("the histogram holds every block; " + f.sidebar().getLevels().readout()).toRawUTF8());
    f.editor->removeFromDesktop();
}

//==============================================================================
void checkWindowOnSong()
{
    std::printf ("The window on the song\n");
    Fixture f;
    auto& v = f.view();
    auto& m = f.model();
    f.frame();
    check (near ((float) m.span(), 6.0f) && m.window().contains (m.playhead().seconds), "it opens with 6 s around the playhead");

    juce::MouseWheelDetails w {};
    w.deltaY = 0.25f;
    const juce::Point<float> at (300.0f, 200.0f);
    const auto under = v.songMap().secondsAt (at.x);
    v.mouseWheelMove (dragEvent (v, at, at, command, false), w);
    f.frame();
    check (m.span() < 5.0 && std::abs (v.songMap().secondsAt (at.x) - under) < 0.02, ("Ctrl and the wheel zoom at the pointer (" + figure ((float) m.span()) + " s, the place under it "
           + figure ((float) (1000.0 * (v.songMap().secondsAt (at.x) - under)), 1) + " ms off)").toRawUTF8());
    const auto zoomed = m.start();
    w.deltaY = -0.25f;
    v.mouseWheelMove (dragEvent (v, at, at, {}, false), w);
    check (near ((float) (m.start() - zoomed), (float) (0.125 * m.span()), 0.01f), "the wheel scrolls an eighth of the view a notch");
    m.setZoom (0.0f);
    f.frame();
    check (m.zoomText() == "Fit" && near ((float) m.span(), (float) m.extent().getLength(), 0.01f), "Fit shows the whole song");
    f.editor->performZoomItem (4);
    f.frame();
    check (near ((float) m.span(), 6.0f) && f.editor->getToolbar().getZoom().getText() == "6 s", "the zoom menu's 6 s");
    for (int i = 0; i < 30; ++i)
        m.zoomAt (m.start(), 1.5);
    check (m.isFitted(), "zooming out ends at the whole song");
    for (int i = 0; i < 40; ++i)
        m.zoomAt (m.start(), 0.5);
    check (near ((float) m.span(), ui::HaliteController::minBlocksZoom), "zooming in ends at half a second");
    m.setZoom (6.0f);
    m.scrollTo (12.0);
    f.frame();

    // The overview.
    const auto strip = v.geometry().overview;
    const auto x0 = v.overviewX (m.start()), x1 = v.overviewX (m.start() + m.span());
    const juce::Point<float> grip (0.5f * (x0 + x1), strip.getCentreY());
    const auto before = m.start();
    dragFromTo (v, grip, grip.translated (100.0f, 0.0f));
    check (std::abs (m.start() - before - 100.0 / strip.getWidth() * m.extent().getLength()) < 0.05, "the overview's window drags along the song");
    const juce::Point<float> there (v.overviewX (30.0), strip.getCentreY());
    clickAt (v, there);
    check (std::abs (m.start() + 0.5 * m.span() - 30.0) < 0.1, "a click beside it brings the window there");

    // Follow, with the song played again.
    f.p.getScan().service();
    m.setFollowing (true);
    f.song.begin (0.0);
    f.song.play (1.0);
    frames (*f.editor, 1);
    const auto page = m.start();
    f.song.play (3.0);
    frames (*f.editor, 1);
    const auto stays = near ((float) m.start(), (float) page);
    f.song.play (4.0);
    frames (*f.editor, 1);
    check (stays && m.start() > page + 4.0 && m.window().contains (m.playhead().seconds), "the page stands while the playhead crosses it, then turns");
    m.scrollTo (25.0);
    f.song.play (1.0);
    frames (*f.editor, 1);
    check (! f.editor->getController().isFollowing() && ! f.editor->getToolbar().getFollow().isOn() && near ((float) m.start(), 25.0f, 0.01f), "scrolled away while it plays, it lets go");
    click (f.editor->getToolbar().getFollow());
    frames (*f.editor, 1);
    check (f.editor->getController().isFollowing() && m.window().contains (m.playhead().seconds), "Follow brings it back to the playhead");

    // Scrolled ahead a little, the playhead still in view, it holds on.
    m.scrollTo (m.playhead().seconds - 1.0);
    check (f.editor->getController().isFollowing(), "a scroll that keeps the playhead in view does not let go");
}

//==============================================================================
void checkDrawing()
{
    std::printf ("What Blocks draws\n");
    Fixture f;
    auto& v = f.view();
    auto& m = f.model();
    f.frame();
    const auto& t = ui::theme::current();

    // The removed part hangs to the cut's depth: at each wide block's middle the pixel over the edge is the accent's.
    const auto picture = snapshotOf (v);
    const auto plot = v.geometry().timeline.plot;
    auto right = 0, wrong = 0;
    for (const auto& b : f.inView())
    {
        const auto x = juce::roundToInt (f.middle (b)), y = juce::roundToInt (v.cutBottom (b));
        const auto edge = picture.getPixelAt (x, y - 1);
        const auto is = std::abs (edge.getRed() - t.accentText.getRed()) + std::abs (edge.getGreen() - t.accentText.getGreen()) + std::abs (edge.getBlue() - t.accentText.getBlue()) < 40;
        (is ? right : wrong) += 1;
    }
    check (right >= 3 && wrong == 0, ("every cut's lower edge is drawn at its depth (" + juce::String (right) + " of " + juce::String (right + wrong) + ")").toRawUTF8());

    // Chips at every zoom and size: apart, inside, clear of the threshold's, none where blocks are ticks.
    Invariants inv;
    auto most = 0;
    for (const auto& [w, h] : { std::pair (1200, 720), std::pair (720, 420), std::pair (960, 576), std::pair (1680, 1008) })
        for (const auto zoom : { 0.5f, 1.0f, 2.0f, 4.0f, 6.0f, 10.0f, 30.0f, 0.0f })
        {
            f.editor->setSize (w, h);
            m.setZoom (zoom);
            m.clearSelection();
            const auto shown = f.inView();
            f.frame (2);
            if (! shown.empty())
            {
                f.scan().setTrim (std::array { shown.front().id }, -2.5f);
                m.select ({ shown.front().id }, shown.front().id);
            }
            f.frame (2);
            const auto where = juce::String (w) + "x" + juce::String (h) + " " + m.zoomText();
            const auto& chips = v.shownChips();
            most = std::max (most, (int) chips.size());
            auto apart = true, inside = true;
            const auto area = v.geometry().timeline.plot;
            for (size_t i = 0; i < chips.size(); ++i)
            {
                inside = inside && area.expanded (0.5f, 10.0f).contains (chips[i].area());
                for (size_t j = i + 1; j < chips.size(); ++j)
                    apart = apart && ! chips[i].area().intersects (chips[j].area());
            }
            inv.expect ("no two chips overlap", apart, where);
            inv.expect ("every chip lies in the view", inside, where);
            const auto geo = v.geometry();
            inv.expect ("the song keeps 48 px, the overview 16", geo.timeline.plot.getHeight() >= 48.0f && (geo.overview.isEmpty() || geo.overview.getHeight() >= 16.0f), where);
        }
    inv.report();
    check (most >= 6, ("chips are shown where there is room (" + juce::String (most) + ")").toRawUTF8());
    f.editor->setSize (1200, 720);
    m.setZoom (0.0f);
    m.clearSelection();
    f.frame (2);
    check (v.shownChips().empty(), "with the whole song in view the blocks are ticks without chips");
    m.setZoom (6.0f);
    m.setFollowing (true);
    f.frame (2);

    // Repainted only where asked, a playhead crossing the view with it: the same picture as painted whole.
    f.song.begin (0.0);
    f.song.play (1.0);
    f.frame (2);
    for (const auto scale : { 1.0f, 1.5f, 2.0f })
    {
        const auto redraws = v.fullRedraws();
        // A level or two apart are allowed: at 150 % the overview's shade ends inside a row, and a clip rounds its blend differently.
        const auto [apart, share] = repaintedWhereAsked (v, 24, [&] { f.song.play (1.0 / 48.0); frames (*f.editor, 1); }, scale, 2);
        check (apart == 0 && share < 0.12 && v.fullRedraws() - redraws <= 2,
               ("at " + juce::String (juce::roundToInt (scale * 100.0f)) + " % the playhead repaints two strips (" + juce::String (100.0 * share, 1) + " % of the view, " + juce::String (apart)
                + " pixels apart, " + juce::String (v.fullRedraws() - redraws) + " redraws)").toRawUTF8());
    }
    f.song.stop();
    f.model().zoomAt (f.model().start() + 3.0, 6.0 / f.model().span());
    f.frame (2);

    // An edit draws only the columns it changes; scrolled away and back the view is drawn whole.
    {
        const auto shown = f.inView();
        const auto redraws = v.fullRedraws();
        for (const auto& [db, fromX] : { std::pair (-6.0f, 0), std::pair (4.0f, 1) })
        {
            m.select ({ shown[(size_t) fromX].id });
            m.setSelectedTrim (db);
            f.frame (2);
        }
        m.beginEdges (shown[2].id);
        m.dragEdges (shown[2].id, shown[2].start - 0.03, shown[2].end + 0.02);
        m.endDrag();
        f.frame (2);
        setParam (f.p, params::threshold, valueOf (f.p, params::threshold) + 2.0f);
        f.frame (2);
        const auto partly = v.fullRedraws() == redraws;
        const auto edited = snapshotOf (v);
        const auto start = m.start();
        m.scrollTo (start + 9.0);
        f.frame (2);
        m.scrollTo (start);
        f.frame (2);
        const auto apart = pixelsApart (edited, snapshotOf (v));
        check (partly && v.fullRedraws() > redraws && apart == 0, ("an edit draws the columns it changes, as a whole redraw would (" + juce::String (apart) + " pixels apart)").toRawUTF8());
    }

    v.takeAskedArea();
    f.sidebar().update();
    const auto asked = v.frameRepaints(), list = f.sidebar().frameRepaints();
    frames (*f.editor, 30);
    check (v.frameRepaints() == asked && f.sidebar().frameRepaints() == list, "with nothing moving nothing is painted");
    juce::ignoreUnused (plot);
}

void checkOptions()
{
    std::printf ("Fade, Curve and Burst Guard\n");
    Fixture f;
    auto& c = f.editor->getController();
    auto& row = f.editor->getAdvanced();
    auto& scan = f.scan();
    const dsp::blocks::Options usual;
    c.setAdvancedOpen (true);
    f.frame (2);
    check (row.getFade().isVisible() && row.getCurve().isVisible() && row.getBurstGuard().isVisible() && row.getSpeed().isVisible() && row.getLookahead().isVisible(),
           "the Advanced row has them in Blocks, beside its own at 1200 px");
    check (row.getFade().getBinding().text() == "10 ms" && row.getBurstGuard().getBinding().text() == "20 ms" && row.getCurve().chosenText() == "Smooth", "they read their defaults");

    const auto once = [&] (const dsp::blocks::Options& wanted)
    {
        const auto good = scan.options() == wanted && f.undo().canUndo();
        c.undo();
        const auto back = scan.options() == usual && ! f.undo().canUndo();
        f.undo().clearUndoHistory();
        f.frame();
        return good && back;
    };
    auto& fade = row.getFade();
    const auto from = fade.boxArea().getCentre();
    fade.mouseDown (dragEvent (fade, from, from, {}, false));
    for (auto y = 4.0f; y <= 48.0f; y += 4.0f)
        fade.mouseDrag (dragEvent (fade, from, from.translated (0.0f, -y), {}, true));
    fade.mouseUp (dragEvent (fade, from, from.translated (0.0f, -48.0f), {}, true));
    check (once ({ 19, usual.curve, usual.guardMs }), "a drag on Fade is one undo step");
    click (row.getCurve().segment (1));
    check (once ({ usual.fadeMs, dsp::blocks::FadeCurve::linear, usual.guardMs }), "so is Linear");
    row.getBurstGuard().openTextEntry();
    row.getBurstGuard().commitEntryForTest ("off");
    f.frame();
    check (row.getBurstGuard().getBinding().text() == "Off", "Burst Guard types and reads Off");
    check (once ({ usual.fadeMs, usual.curve, 0 }), "a typed value is one step");
    row.getFade().openTextEntry();
    row.getFade().commitEntryForTest ("32 ms");
    check (once ({ 32, usual.curve, usual.guardMs }), "Fade types a time");
    row.getFade().keyPressed (juce::KeyPress (juce::KeyPress::upKey, shift, 0));
    row.getBurstGuard().keyPressed (juce::KeyPress (juce::KeyPress::downKey));
    check (scan.options() == dsp::blocks::Options { 11, usual.curve, 15 }, "a key's step, fine or not, is the smallest there is");
    c.undo();
    c.undo();
    check (scan.options() == usual, "Undo in the middle of a burst of keys takes it back");
    f.undo().clearUndoHistory();
    f.frame();

    // What is drawn is what plays: longer fades reach out of the blocks, a lower guard deepens cuts.
    const auto plain = snapshotOf (f.view());
    scan.setOptions ({ 50, dsp::blocks::FadeCurve::linear, usual.guardMs });
    f.frame (2);
    check (pixelsApart (plain, snapshotOf (f.view())) > 0, "the view draws other fades");
    scan.setOptions (usual);
    f.frame (2);
    check (pixelsApart (plain, snapshotOf (f.view())) == 0, "and the first ones again");
    const auto cut = f.model().totals().averageCutDb;
    const auto cutting = f.model().totals().cutting;
    scan.setOptions ({ usual.fadeMs, usual.curve, 0 });
    f.frame (2);
    check (f.model().totals().cutting >= cutting && ! near (f.model().totals().averageCutDb, cut), "the totals follow Burst Guard");
    scan.setOptions (usual);

    c.setBlocks (false);
    f.frame (2);
    check (! row.getFade().isVisible() && ! row.getCurve().isVisible() && ! row.getBurstGuard().isVisible() && row.getSpeed().isVisible(), "in Auto they are gone");
    c.setBlocks (true);
    f.editor->setSize (720, 420);
    f.frame (2);
    check (row.getFade().isVisible() && row.getOutput().isVisible() && ! row.getSpeed().isVisible() && ! row.getLookahead().isVisible(),
           "in the smallest window Ess speed and Look-ahead give way to them");
    c.setAdvancedOpen (false);
}

void checkBlocksLayout()
{
    std::printf ("Blocks at every size\n");
    Fixture f (12.0);
    auto& e = *f.editor;
    auto& c = e.getController();
    const juce::SharedResourcePointer<ui::Fonts> fonts;
    Invariants inv;
    for (const auto& [w, h] : { std::pair (720, 420), std::pair (760, 480), std::pair (860, 600), std::pair (899, 620), std::pair (900, 600), std::pair (960, 576), std::pair (1000, 700),
                                std::pair (1200, 720), std::pair (1680, 1008), std::pair (900, 1100), std::pair (3840, 2400) })
        for (const auto advanced : { false, true })
            for (const auto overlay : { false, true })
            {
                if (overlay && w >= HaliteEditor::dockWidth)
                    continue;
                e.setSize (1200, 720);
                c.setAdvancedOpen (advanced);
                e.setSize (w, h);
                if (overlay)
                    e.toggleSidebar();
                frames (e, 2);
                const auto where = juce::String (w) + "x" + juce::String (h) + (advanced ? " advanced" : "") + (overlay ? " overlay" : "");
                const auto& l = e.getLayout();
                inv.expect ("the parts tile the window",
                            l.toolbar.getHeight() + l.main.getHeight() + l.spectrum.getHeight() == l.display.getHeight() && l.main.getWidth() + l.meters.getWidth() == l.display.getWidth(), where);
                inv.expect ("the song view is taller than the spectrum, which keeps 72 px", l.main.getHeight() >= 48 && l.spectrum.getHeight() >= 72
                                                                                                  && (advanced || l.main.getHeight() >= l.spectrum.getHeight()), where);
                checkPart (inv, "toolbar", e.getToolbar(), where);
                checkPart (inv, "control bar", e.getControlBar(), where);
                if (advanced)
                    checkPart (inv, "Advanced row", e.getAdvanced(), where);
                checkPart (inv, "blocks sidebar", e.getBlocksSidebar(), where);
                auto& scan = e.getControlBar().getScan();
                const auto needs = juce::GlyphArrangement::getStringWidth (fonts->sansSemiBold (ui::type::button), "Scanning 10:12") + 13.0f + 8.0f;
                inv.expect ("Scan's longest face fits", (float) scan.getWidth() >= needs, where + " " + juce::String (scan.getWidth()) + " of " + juce::String (needs, 0));
                inv.expect ("the sidebar is the blocks'", e.getBlocksSidebar().isVisible() == e.isSidebarShowing() && ! e.getSidebar().isVisible(), where);
            }
    inv.report();
    c.setAdvancedOpen (false);

    // The session keeps the window's zoom and Follow.
    e.setSize (1200, 720);
    c.setBlocksZoom (10.0f);
    c.setFollowing (false);
    juce::MemoryBlock state;
    f.p.getStateInformation (state);
    c.setBlocksZoom (4.0f);
    c.setFollowing (true);
    f.p.setStateInformation (state.getData(), (int) state.getSize());
    pump (50);
    frames (e, 2);
    check (near (c.getBlocksZoom(), 10.0f) && ! c.isFollowing() && near ((float) e.getBlocks().span(), 10.0f) && c.isBlocks(), "the session keeps Blocks, its zoom and Follow");
}
}

void runBlocksSelfTest()
{
    ui::userSettings::setWindowSize ({ 1200, 720 });
    checkModes();
    checkScan();
    checkDrags();
    checkSelection();
    checkWindowOnSong();
    checkDrawing();
    checkOptions();
    checkBlocksLayout();
}
