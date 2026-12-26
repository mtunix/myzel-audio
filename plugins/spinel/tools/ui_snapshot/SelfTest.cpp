#include "SelfTest.h"

#include "Bench.h"

#include "common/testing/UiTestKit.h"
#include "common/testing/WorkbenchSelfTest.h"
#include "common/ui/workbench/UserSettings.h"
#include "ui/SpinelEditor.h"

#include <cmath>

namespace spinel::tools
{

namespace
{
using myzel::testing::check;
using myzel::testing::failures;
using myzel::testing::makeEvent;
namespace wb = myzel::workbench;

struct Window
{
    explicit Window (SpinelProcessor& p, int width = SpinelEditor::defaultWidth, int height = SpinelEditor::defaultHeight)
    {
        wb::userSettings::setWindowSize ({ width, height });
        editor = std::make_unique<SpinelEditor> (p);
        editor->stopVBlankClock();
        editor->setVisible (true);
        frames (20);
    }
    void frames (int n)
    {
        for (int i = 0; i < n; ++i)
            editor->animateFrame (clock += 1.0 / 60.0);
    }
    SpinelEditor* operator->() const { return editor.get(); }
    std::unique_ptr<SpinelEditor> editor;
    double clock = 0.0;
};

void drag (juce::Component& c, juce::Point<float> from, juce::Point<float> to)
{
    const auto event = [&] (juce::Point<float> at)
    {
        const auto now = juce::Time::getCurrentTime();
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, from, now, 1, at != from);
    };
    c.mouseDown (event (from));
    for (int i = 1; i <= 4; ++i)
        c.mouseDrag (event (from + (to - from) * (static_cast<float> (i) / 4.0f)));
    c.mouseUp (event (to));
}

bool overlaps (juce::Component& parent)
{
    for (int i = 0; i < parent.getNumChildComponents(); ++i)
        for (int k = i + 1; k < parent.getNumChildComponents(); ++k)
        {
            auto *a = parent.getChildComponent (i), *b = parent.getChildComponent (k);
            // The window's resize corner lies over the status line and has no title.
            if (a->isVisible() && b->isVisible() && a->getTitle().isNotEmpty() && b->getTitle().isNotEmpty() && a->getBounds().intersects (b->getBounds()))
            {
                std::printf ("    %s and %s overlap\n", a->getTitle().toRawUTF8(), b->getTitle().toRawUTF8());
                return true;
            }
        }
    return false;
}

void checkLayout (Bench& bench)
{
    std::printf ("Layout\n");
    for (auto* p : { bench.lead.get(), &bench.dbl() })
        for (const auto& size : { juce::Rectangle<int> (640, 360), { 860, 460 }, { 640, 1200 }, { 2400, 500 } })
        {
            Window w (*p, size.getWidth(), size.getHeight());
            auto inside = true;
            for (auto* c : w->getChildren())
                inside = inside && (! c->isVisible() || (w->getLocalBounds().contains (c->getBounds()) && ! c->getBounds().isEmpty()));
            const auto what = juce::String (p == bench.lead.get() ? "the lead's" : "the double's") + " parts fit without overlapping at "
                            + juce::String (size.getWidth()) + " x " + juce::String (size.getHeight());
            check (inside && ! overlaps (*w.editor), what.toRawUTF8());
        }
}

void checkRoles (Bench& bench)
{
    std::printf ("Roles\n");
    Window w (bench.dbl());
    check (w->getTiming().isVisible() && w->getTightness().isVisible() && ! w->getDoubles().isShowing(), "a double shows its timing and controls");
    w->getRole().segment (0).triggerClick();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    w.frames (2);
    check (bench.dbl().getRole() == Role::lead && ! w->getTiming().isVisible() && ! w->getTightness().isVisible(), "Lead turns it into a lead's window");
    bench.dbl().setRole (Role::dbl);
    w.frames (2);
    check (w->getTiming().isVisible() && w->getRole().chosenText() == "Double", "a role restored by the host shows at once");
    bench.linked();
}

void checkNames (Bench& bench)
{
    std::printf ("Names\n");
    Window w (bench.dbl());
    auto& field = w->getNameField();
    check (field.getText() == bench.dbl().getUserName(), "the field shows the name");
    field.setText ("Tom, take 2", true);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    field.onReturnKey();
    check (bench.dbl().getUserName() == "Tom, take 2", "Return stores it");
    juce::Thread::sleep (150);
    Window lead (*bench.lead);
    const auto& rows = lead->getDoubles().rows();
    check (std::any_of (rows.begin(), rows.end(), [] (const auto& r) { return r.name == "Tom, take 2"; }), "the lead's list has it");
    bench.dbl().setUserName ("Double left");
    w.frames (2);
    check (field.getText() == "Double left", "a name set elsewhere reaches the field");
}

void checkFollow (Bench& bench)
{
    std::printf ("Follow\n");
    Window w (bench.dbl());
    check (w->getFollow().getText() == "Lead vocal", "the menu names the lead");
    auto menu = w->followMenu();
    auto names = juce::StringArray();
    for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();)
        if (it.getItem().itemID != 0)
            names.add (it.getItem().text);
    check (names == juce::StringArray ({ "The only lead", "Lead vocal" }), "it offers the only lead, and every lead by name");
    w->performFollowItem (2);
    check (bench.dbl().getChosenLead() == bench.lead->getLinkId(), "choosing one follows it");
    w->performFollowItem (1);
    check (bench.dbl().getChosenLead() == 0, "The only lead goes back to finding it");
}

void checkLearn (Bench& bench)
{
    std::printf ("Learn\n");
    Window w (bench.dbl());
    const auto status = [&] { return w->getStatusLabel().shown().title; };
    check (status() == "Not learned", "says it has learned nothing");
    w->getLearn().onClick();
    check (Bench::waitFor ([&] { return bench.dbl().getEngine().status() == learn::Status::armed; }), "Learn arms the double");
    w.frames (1);
    check (status() == "Ready to listen", "and says so");
    w->getLearn().onClick();
    check (Bench::waitFor ([&] { return bench.dbl().getEngine().status() == learn::Status::notLearned; }), "a second press takes it back");
    check (bench.learn (0), "the song plays and it learns");
    w.frames (2);
    check (status() == "Learned" && w->getController().points().size() > 10, "the display has its matches");
    const auto& timing = w->getTiming();
    const auto first = w->getController().points().front().at.dbl, last = w->getController().points().back().at.dbl;
    check (timing.viewStart() <= first && timing.viewStart() + timing.viewLength() >= last, "and shows all of them");

    // The button is Stop until the list, read four times a second, has seen the double finish.
    Window lead (*bench.lead);
    const auto listed = [&] (bool learning)
    {
        return Bench::waitFor ([&]
        {
            lead.frames (16);
            const auto& rows = lead->getDoubles().rows();
            const auto is = [] (const auto& r) { return learn::isLearning (static_cast<learn::Status> (r.status)); };
            return ! rows.empty() && (learning ? std::all_of (rows.begin(), rows.end(), is) : std::none_of (rows.begin(), rows.end(), is));
        });
    };
    check (listed (false), "the lead's list shows that nothing listens");
    lead->getLearn().onClick();
    const auto all = [&] (learn::Status s) { return Bench::waitFor ([&] { return std::all_of (bench.doubles.begin(), bench.doubles.end(), [s] (auto& d) { return d->getEngine().status() == s; }); }); };
    check (all (learn::Status::armed), "Learn all arms every double");
    check (listed (true), "and the list shows it");
    lead->getLearn().onClick();
    check (Bench::waitFor ([&] { return bench.dbl().getEngine().status() == learn::Status::learned; }), "Stop takes it back, and what was learned stays");
}

void checkTiming (Bench& bench)
{
    std::printf ("Timing display\n");
    Window w (bench.dbl());
    auto& timing = w->getTiming();
    auto& c = w->getController();
    // The point with the most room about it: near ones stop each other.
    const auto roomAt = [&] (int i) { const auto x = [&] (int k) { return timing.handle (k, false).x; }; return std::min (x (i) - x (i - 1), x (i + 1) - x (i)); };
    int index = 1;
    for (int i = 2; i + 1 < static_cast<int> (c.points().size()); ++i)
        index = roomAt (i) > roomAt (index) ? i : index;
    const auto before = c.points()[static_cast<std::size_t> (index)].at;

    const auto at = timing.handle (index, false);
    drag (timing, at, at.translated (4.0f, 0.0f));
    const auto moved = c.points()[static_cast<std::size_t> (index)];
    check (moved.edited && std::abs (moved.at.dbl - before.dbl - 4.0 * timing.viewLength() / timing.getWidth()) < 0.02 && std::abs (moved.at.lead - before.lead) < 1.0e-9,
           "dragging a point on the double moves it there");
    check (bench.dbl().getEngine().learned()->edits.points.size() == 1, "as one edit");
    c.undo();
    w.frames (1);
    check (! c.hasEdits() && std::abs (c.points()[static_cast<std::size_t> (index)].at.dbl - before.dbl) < 1.0e-9, "one undo takes the whole drag back");
    c.redo();
    w.frames (1);
    check (c.hasEdits(), "and redo brings it again");
    timing.mouseDoubleClick (makeEvent (timing, timing.handle (index, false), {}));
    check (! c.hasEdits(), "a double-click puts the point back");

    const auto top = timing.handle (index, true);
    drag (timing, top, top.translated (-4.0f, 0.0f));
    check (c.hasEdits() && c.points()[static_cast<std::size_t> (index)].at.lead < before.lead, "a point can be dragged on the lead's side");
    c.clearEdits();

    drag (timing, at, at.translated (5000.0f, 0.0f));
    auto ordered = true;
    for (std::size_t i = 1; i < c.points().size(); ++i)
        ordered = ordered && c.points()[i].at.dbl > c.points()[i - 1].at.dbl && c.points()[i].at.lead > c.points()[i - 1].at.lead;
    check (ordered && c.points().size() > 10, "a point never passes its neighbours");
    c.clearEdits();
    check (! c.hasEdits(), "Clear edits drops it");

    const auto y = timing.doubleLane().getCentreY() + 6.0f;
    drag (timing, { timing.xOf (4.0), y }, { timing.xOf (5.0), y });
    const auto alone = c.learned().edits.leftAlone;
    check (alone.size() == 1 && std::abs (alone[0].from - 4.0) < 0.03 && std::abs (alone[0].to - 5.0) < 0.03, "dragging across the double leaves that part alone");
    drag (timing, { timing.xOf (4.8), y }, { timing.xOf (5.6), y });
    check (c.learned().edits.leftAlone.size() == 1, "one that touches it joins it");
    timing.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
    check (c.learned().edits.leftAlone.empty(), "Delete makes it follow again");

    std::printf ("Timing display, keyboard\n");
    timing.keyPressed (juce::KeyPress (juce::KeyPress::rightKey));
    timing.keyPressed (juce::KeyPress (juce::KeyPress::rightKey));
    check (timing.selectedPoint() == 1, "Right steps through the matches");
    const auto was = c.points()[1].at.dbl;
    timing.keyPressed (juce::KeyPress (juce::KeyPress::upKey));
    check (std::abs (c.points()[1].at.dbl - was - 0.005) < 1.0e-6, "Up moves one 5 ms later");
    check (timing.selectionText().contains ("moved by hand"), "a screen reader hears where it stands");
    timing.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
    check (! c.hasEdits(), "Delete resets it");
    {
        auto known = *bench.dbl().getEngine().learned();
        for (std::size_t i = 0; i < known.regions[0].points.size(); ++i)
            known.regions[0].points[i].doubt = i == 4 || i == 7 ? 5.0 : 1.0;
        bench.dbl().getEngine().setLearned (known);
        c.refresh();
        const juce::KeyPress next ('n', {}, 'n');
        timing.keyPressed (next);
        check (timing.selectedPoint() == 4 && timing.selectionText().contains ("not sure"), "N goes to the next match to check");
        timing.keyPressed (juce::KeyPress (juce::KeyPress::upKey));
        check (! c.points()[4].toCheck() && ! timing.selectionText().contains ("not sure"), "one moved by hand needs no check");
        timing.keyPressed (next);
        const auto second = timing.selectedPoint();
        timing.keyPressed (next);
        check (second > 4 && c.points()[static_cast<std::size_t> (second)].toCheck() && timing.selectedPoint() == second, "and on to the next, round the song");
        bench.dbl().getEngine().setEdits ({});
        c.refresh();
    }
    const auto whole = timing.viewLength();
    timing.keyPressed (juce::KeyPress ('+', {}, '+'));
    check (timing.viewLength() < whole, "+ zooms in");
    timing.keyPressed (juce::KeyPress (juce::KeyPress::homeKey));
    check (std::abs (timing.viewLength() - whole) < 1.0e-6, "Home shows everything");

    juce::MouseWheelDetails wheel {};
    wheel.deltaY = 0.3f;
    const auto pointer = juce::Point<float> (300.0f, 100.0f);
    const auto under = timing.timeAt (pointer.x);
    timing.mouseWheelMove (makeEvent (timing, pointer, {}), wheel);
    check (timing.viewLength() < whole && std::abs (timing.timeAt (pointer.x) - under) < 1.0e-3, "the wheel zooms about the pointer");
}

void checkPlaying (Bench& bench)
{
    std::printf ("Playing\n");
    Window w (bench.dbl());
    bench.play (2.0, 3.0);
    w.frames (2);
    check (w->getStatusLabel().shown().title == "Learned", "the learned take stays learned while it plays");
    bench.stop();

    std::swap (bench.audio[0], bench.audio[1]);
    const auto other = testing::sing (testing::makeLine (0.8, Bench::seconds - 0.8, 91), Bench::seconds, Bench::rate, 0.35f);
    const auto kept = std::exchange (bench.audio[0], other);
    bench.play (0.0, 5.0);
    w.frames (2);
    check (w->getStatusLabel().shown().title == "Changed", "another recording shows as changed");
    bench.audio[0] = kept;
    std::swap (bench.audio[0], bench.audio[1]);
    bench.stop();
}

bool near (float a, float b) { return std::abs (a - b) < 0.06f; }

float tightnessOf (SpinelProcessor& p) { return p.getState().getRawParameterValue (params::tightness)->load(); }

void checkLeadsTightness (Bench& bench)
{
    std::printf ("Tightness from the lead\n");
    const auto count = static_cast<int> (bench.doubles.size());
    for (int i = 0; i < count; ++i)
        bench.dbl (i).getState().getParameter (params::tightness)->setValueNotifyingHost (0.8f);
    Window w (*bench.lead, SpinelEditor::minWidth, SpinelEditor::minHeight);
    auto& list = w->getDoubles();
    auto& all = w->getAllTightness();
    auto& undo = bench.lead->getUndoManager();
    undo.clearUndoHistory();

    // The doubles answer on the message thread, their windows closed.
    const auto reach = [&] (const std::function<bool()>& done)
    {
        for (int i = 0; i < 500 && ! done(); ++i)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
            w.frames (2);
        }
        return done();
    };
    const auto doublesAre = [&] (std::vector<float> want)
    {
        return reach ([&]
        {
            for (int i = 0; i < count; ++i)
                if (! near (tightnessOf (bench.dbl (i)), want[static_cast<std::size_t> (i)]) || ! near (list.rows()[static_cast<std::size_t> (i)].tightness, want[static_cast<std::size_t> (i)]))
                    return false;
            return true;
        });
    };
    const auto value = [&] (int row) { return list.tightnessOf (row).getBinding().text(); };
    check (doublesAre ({ 80, 80, 80 }) && value (1) == "80 %" && all.getBinding().text() == "80 %", "every row and the knob show the doubles' value");

    auto& second = list.tightnessOf (1);
    second.openTextEntry();
    second.commitEntryForTest ("62.5");
    check (value (1) == "62.5 %" && doublesAre ({ 80, 62.5f, 80 }), "a value typed in a row reaches that double and no other");
    check (all.getBinding().text() == "mixed" && near (all.getBinding().position() * 100.0f, 74.2f), "the knob says mixed and stands at the mean");
    all.openTextEntry();
    all.commitEntryForTest ("mixed");
    check (doublesAre ({ 80, 62.5f, 80 }), "Return on the word mixed changes nothing");

    second.keyPressed (juce::KeyPress (juce::KeyPress::upKey));
    second.keyPressed (juce::KeyPress (juce::KeyPress::upKey, juce::ModifierKeys::shiftModifier, 0));
    second.endBurst();
    check (doublesAre ({ 80, 63.7f, 80 }), "Up steps it by 1, with Shift by 0.2");
    juce::MouseWheelDetails wheel {};
    wheel.deltaY = -0.3f;
    second.mouseWheelMove (makeEvent (second, second.getLocalBounds().getCentre().toFloat(), {}), wheel);
    second.endBurst();
    check (doublesAre ({ 80, 62.7f, 80 }), "the wheel by 1");
    second.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
    check (doublesAre ({ 80, 80, 80 }), "Delete resets it");
    for (int i = 0; i < 4; ++i)
        w->getController().undo();
    check (! undo.canUndo() && doublesAre ({ 80, 80, 80 }), "each was one step in the lead's history");
    w->getController().redo();
    check (doublesAre ({ 80, 62.5f, 80 }), "redo asks again");

    all.keyPressed (juce::KeyPress (juce::KeyPress::endKey));
    check (all.getBinding().text() == "100 %" && value (0) == "100 %" && doublesAre ({ 100, 100, 100 }), "the knob sets every double");
    w->getController().undo();
    check (value (1) == "62.5 %" && doublesAre ({ 80, 62.5f, 80 }), "one undo gives each its own value back");
    w->getController().redo();
    check (doublesAre ({ 100, 100, 100 }), "and one redo sets them all again");
    all.mouseDoubleClick (makeEvent (all, all.getLocalBounds().getCentre().toFloat(), {}));
    check (doublesAre ({ 80, 80, 80 }), "a double-click on the knob resets all");

    std::printf ("Tightness from the lead, dragging\n");
    const auto dragEvent = [&] (juce::Component& c, float up)
    {
        const auto now = juce::Time::getCurrentTime();
        const juce::Point<float> from (20.0f, 15.0f);
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), from.translated (0.0f, -up), {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, from, now, 1, up > 0.0f);
    };
    auto& third = list.tightnessOf (2);
    undo.clearUndoHistory();
    third.mouseDown (dragEvent (third, 0.0f));
    third.mouseDrag (dragEvent (third, 24.0f));
    check (value (2) == "90 %" && reach ([&] { return near (tightnessOf (bench.dbl (2)), 90.0f); }), "a drag is heard while it lasts");
    bench.dbl (2).getState().getParameter (params::tightness)->setValueNotifyingHost (0.2f);
    bench.dbl (0).setUserName ("Renamed");
    check (reach ([&] { return list.rows()[0].name == "Renamed" && near (list.rows()[2].tightness, 20.0f); }) && &list.tightnessOf (2) == &third && value (2) == "90 %",
           "the list is read again under it: the row and the user's value stay");
    // The first double leaves: the dragged row moves up and stays the same double's.
    bench.dbl (1).setChosenLead (bench.lead->getLinkId());
    bench.dbl (2).setChosenLead (bench.lead->getLinkId());
    bench.dbl (0).setRole (Role::lead);
    check (reach ([&] { return list.rows().size() == 2; }) && &list.tightnessOf (1) == &third, "another double leaving moves the row, not the drag");
    third.mouseDrag (dragEvent (third, 36.0f));
    third.mouseUp (dragEvent (third, 36.0f));
    check (value (1) == "95 %" && reach ([&] { return near (tightnessOf (bench.dbl (2)), 95.0f); }) && near (tightnessOf (bench.dbl (1)), 80.0f), "and it ends on its own double");
    w->getController().undo();
    check (! undo.canUndo() && reach ([&] { return near (tightnessOf (bench.dbl (2)), 80.0f); }), "as one step");

    all.keyPressed (juce::KeyPress (juce::KeyPress::homeKey));
    check (reach ([&] { return near (tightnessOf (bench.dbl (1)), 0.0f) && near (tightnessOf (bench.dbl (2)), 0.0f); }), "the knob sets the two that are left");
    bench.dbl (1).setRole (Role::lead);
    check (reach ([&] { return list.rows().size() == 1; }), "one more leaves");
    w->getController().undo();
    check (reach ([&] { return near (tightnessOf (bench.dbl (2)), 80.0f); }) && near (tightnessOf (bench.dbl (1)), 0.0f), "undo skips a double that has gone");

    bench.dbl (2).setRole (Role::lead);
    check (reach ([&] { return list.rows().empty(); }) && ! all.isEnabled() && all.isDimmed(), "with no doubles the knob rests");
    for (int i = 0; i < count; ++i)
    {
        bench.dbl (i).setRole (Role::dbl);
        bench.dbl (i).setChosenLead (0);
        bench.dbl (i).getState().getParameter (params::tightness)->setValueNotifyingHost (0.8f);
    }
    bench.dbl (0).setUserName ("Double left");
    check (bench.linked() && reach ([&] { return list.rows().size() == 3 && all.isEnabled(); }), "and wakes when they are back");

    {
        std::vector<ui::DoublesList::Row> many;
        for (std::uint64_t i = 1; i <= 9; ++i)
            many.push_back ({ i, "Double " + juce::String (static_cast<int> (i)), static_cast<std::uint32_t> (learn::Status::learned), 0, 80.0f });
        w->addToDesktop (0);
        list.show (many);
        list.setSize (list.getWidth(), list.preferredHeight());
        auto* port = list.findParentComponentOfClass<juce::Viewport>();
        const auto shows = [&] (int row)
        {
            list.tightnessOf (row).grabKeyboardFocus();
            return list.tightnessOf (row).hasKeyboardFocus (false) && port->getViewArea().contains (list.getLocalArea (&list.tightnessOf (row), list.tightnessOf (row).getLocalBounds()));
        };
        const auto last = shows (8);
        check (last && shows (0), "a row reached by key scrolls into view");
        w->removeFromDesktop();
    }
    check (reach ([&] { return list.rows().size() == 3; }), "and the list is the doubles' again");

    std::printf ("Matches to check, in the lead\n");
    auto known = *bench.dbl().getEngine().learned();
    for (std::size_t i = 0; i < known.regions[0].points.size(); ++i)
        known.regions[0].points[i].doubt = i % 9 == 4 ? 5.0 : 1.0;
    // It plays another take since checkPlaying(): start again.
    bench.dbl().prepareToPlay (Bench::rate, Bench::block);
    bench.dbl().getEngine().setLearned (known);
    const auto left = learn::numToCheck (known);
    check (left > 1 && reach ([&] { return list.rows()[0].toCheck == left; }) && list.getDescription().contains (juce::String (left) + " to check"),
           "a learned double's row says how many");
    check (bench.lead->getEngine().status() != learn::Status::learned && near (tightnessOf (*bench.lead), 80.0f), "the lead's own Tightness was never touched");
    undo.clearUndoHistory();
}

void checkHelp (Bench& bench)
{
    std::printf ("Help\n");
    for (auto* p : { bench.lead.get(), &bench.dbl() })
    {
        Window w (*p, SpinelEditor::minWidth, SpinelEditor::minHeight);
        juce::StringArray silent, cut;
        myzel::testing::workbench::detail::forEachKitControl (*w.editor, [&] (juce::Component& c, const wb::HelpText& help)
        {
            if (! myzel::testing::workbench::detail::shownIn (c, *w.editor))
                return;
            if (help.text.isEmpty())
                silent.add (c.getTitle());
            else if (! w->getStatusLine().fits (help))
                cut.add (help.title);
        });
        check (silent.isEmpty(), ("every control has help: " + silent.joinIntoString (", ")).toRawUTF8());
        check (cut.size() <= 4, ("help is cut short at the minimum size for: " + cut.joinIntoString (", ")).toRawUTF8());
    }
}
} // namespace

int runUiSelfTest (const myzel::testing::ScratchSession&)
{
    namespace kit = myzel::testing::workbench;
    kit::checkContrast ([] (const wb::Tokens& t) -> std::vector<wb::theme::ContrastPair>
    {
        return { { "a quiet match on the canvas", t.secondary, t.canvas, 3.0 }, { "a match that moves on the canvas", t.accentText, t.canvas, 3.0 },
                 { "the playhead on the signal", t.text, t.signal, 1.5 }, { "a row's words on the canvas", t.secondary, t.canvas, 4.5 } };
    });

    Bench bench (3);
    check (bench.linked(), "the doubles find the lead");
    kit::checkShell<SpinelEditor> (bench.dbl(), { "Window, theme and keys (the kit's shell)", {}, SpinelEditor::defaultWidth, SpinelEditor::defaultHeight,
                                                  SpinelEditor::minWidth, SpinelEditor::minHeight, true, params::tightness });
    checkLayout (bench);
    checkRoles (bench);
    checkNames (bench);
    checkFollow (bench);
    checkLearn (bench);
    checkTiming (bench);
    checkPlaying (bench);
    checkLeadsTightness (bench);
    checkHelp (bench);
    kit::checkManualCard<SpinelEditor> (*bench.lead, { "The grown help card (F1), the lead", {}, "role", params::bypass, "allTightness", params::bypass, {}, { { 640, 360 }, { 860, 460 } } });
    kit::checkManualCard<SpinelEditor> (bench.dbl(), { "The grown help card (F1)", {}, "follow", params::tightness, params::tightness, params::bypass, {}, { { 640, 360 }, { 860, 460 } } });
    return failures;
}

} // namespace spinel::tools
