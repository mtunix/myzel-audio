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

void drag (juce::Component& c, juce::Point<float> from, juce::Point<float> to, const std::function<void()>& beforeRelease = {})
{
    const auto event = [&] (juce::Point<float> at)
    {
        const auto now = juce::Time::getCurrentTime();
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, from, now, 1, at != from);
    };
    c.mouseDown (event (from));
    for (int i = 1; i <= 4; ++i)
        c.mouseDrag (event (from + (to - from) * (static_cast<float> (i) / 4.0f)));
    if (beforeRelease != nullptr)
        beforeRelease();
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
    check (w->getDialog().isOpen() && bench.dbl().getRole() == Role::dbl, "Lead, while another track leads, asks first");
    const auto id = bench.lead->getLinkId();
    const auto until = [&] (const std::function<bool()>& done)
    {
        for (int i = 0; i < 500 && ! done(); ++i)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
            w.frames (2);
        }
        return done();
    };
    w->getDialog().confirmForTest ({});
    check (until ([&] { return bench.dbl().getRole() == Role::lead && bench.lead->getRole() == Role::dbl; }) && link::listLeads().size() == 1 && bench.dbl().getLinkId() == id,
           "Swap makes it the lead and the lead a double, never two leads");
    check (until ([&] { return link::listDoubles (id).size() == bench.doubles.size(); }), "and every other track follows it");
    bench.lead->swapWithLead();
    check (until ([&] { return bench.lead->getRole() == Role::lead && bench.dbl().getRole() == Role::dbl && bench.lead->getLinkId() == id; }), "swapped back, all is as it was");
    bench.lead->setChosenLead (0);
    bench.dbl().setChosenLead (0);
    bench.linked();
    w.frames (2);
    w->getRole().segment (0).triggerClick();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    w->getDialog().getLink().onClick();
    w.frames (2);
    check (! w->getDialog().isOpen() && link::listLeads().size() == 2, "a second lead is a click away for who means it");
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

    w->addToDesktop (0);
    w->setVisible (true);
    for (const auto* key : { "Return", "Escape" })
    {
        field.grabKeyboardFocus();
        const auto typing = field.hasKeyboardFocus (false);
        juce::String (key) == "Return" ? field.onReturnKey() : field.onEscapeKey();
        check (typing && w->hasKeyboardFocus (false), (juce::String (key) + " leaves the field to the editor, which keeps undo and the letters").toRawUTF8());
    }
    w->removeFromDesktop();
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

/** Two matches are to check, the fifth and the eighth. */
void checkSettling (Bench& bench, Window& w)
{
    auto& timing = w->getTiming();
    auto& c = w->getController();
    auto& bar = w->getMatchBar();
    const auto count = c.points().size();
    check (w->getLearn().isVisible() && w->getLearnAgain().isVisible(), "with matches to check the filled button goes through them, Learn again stands beside it");
    w->getLearn().onClick();
    w.frames (1);
    const auto first = timing.selectedPoint();
    check (first >= 0 && c.points()[static_cast<std::size_t> (first)].toCheck() && bar.getKeep().isVisible() && bar.getRemove().isVisible(), "Check next chooses one, with Keep and Remove");
    bar.getKeep().onClick();
    w.frames (1);
    check (c.numToCheck() == 1 && c.points().size() == count && timing.selectedPoint() != first && bar.getKeep().isVisible(), "Keep settles it and goes to the next");
    const auto second = c.points()[static_cast<std::size_t> (timing.selectedPoint())].at;
    timing.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
    w.frames (1);
    check (c.numToCheck() == 0 && c.points().size() == count - 1, "Delete removes the other");
    check (! w->getLearn().isVisible() && w->getLearnAgain().isVisible(), "all settled, nothing is left to press");
    timing.mouseDoubleClick (makeEvent (timing, { timing.xOf (second.lead), timing.leadLane().getBottom() - 12.0f }, {}));
    w.frames (1);
    check (c.points().size() == count && c.learned().edits.removed.empty() && c.learned().edits.points.empty() && c.numToCheck() == 1, "a double-click where it was puts it back, as it was learned");
    c.undo();
    c.undo();
    c.undo();
    w.frames (1);
    check (! c.hasEdits() && c.numToCheck() == 2, "each was one undo step");
    juce::ignoreUnused (bench);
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
    const auto part = timing.chosenSpan();
    check (part && std::abs (part->from - 4.0) < 0.03 && std::abs (part->to - 5.0) < 0.03 && ! c.hasEdits(), "dragging across the double chooses that part and changes nothing");
    w.frames (1);
    auto& bar = w->getMatchBar();
    check (bar.getAlone().isVisible(), "the bar offers what to do with it");
    bar.getAlone().onClick();
    const auto& alone = c.learned().edits.leftAlone;
    check (alone.size() == 1 && timing.selectedSection() == 0, "Leave alone leaves it alone");
    drag (timing, { timing.xOf (4.8), y }, { timing.xOf (5.6), y });
    timing.keyPressed (juce::KeyPress ('l', {}, 'l'));
    check (alone.size() == 1 && std::abs (alone[0].from - 4.0) < 0.03 && std::abs (alone[0].to - 5.6) < 0.03, "one that touches it joins it");
    timing.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
    check (c.learned().edits.leftAlone.empty(), "Delete makes it follow again");

    std::printf ("Timing display, keyboard\n");
    timing.keyPressed (juce::KeyPress (juce::KeyPress::rightKey));
    timing.keyPressed (juce::KeyPress (juce::KeyPress::rightKey));
    check (timing.selectedPoint() == 1, "Right steps through the matches");
    const auto was = c.points()[1].at.dbl;
    timing.keyPressed (juce::KeyPress (juce::KeyPress::upKey));
    check (std::abs (c.points()[1].at.dbl - was - 0.005) < 1.0e-6, "Up moves one 5 ms later");
    check (timing.selectionText().contains ("set by hand"), "a screen reader hears where it stands");
    timing.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
    check (! c.hasEdits(), "Delete resets it");
    timing.keyPressed (juce::KeyPress (juce::KeyPress::rightKey, juce::ModifierKeys::shiftModifier, 0));
    timing.keyPressed (juce::KeyPress (juce::KeyPress::rightKey, juce::ModifierKeys::shiftModifier, 0));
    {
        const auto holds = [&] (std::size_t i) { return timing.chosenSpan() && c.points()[i].at.dbl > timing.chosenSpan()->from && c.points()[i].at.dbl < timing.chosenSpan()->to; };
        check (! holds (0) && holds (1) && holds (2) && holds (3) && ! holds (4), "Shift and Right choose a part, word by word");
        timing.keyPressed (juce::KeyPress (juce::KeyPress::leftKey, juce::ModifierKeys::shiftModifier, 0));
        check (holds (2) && ! holds (3), "Shift and Left give one back");
        timing.keyPressed (juce::KeyPress ('l', {}, 'l'));
        check (c.learned().edits.leftAlone.size() == 1 && c.points()[1].alone && c.points()[2].alone && ! c.points()[3].alone, "L leaves it alone");
        timing.keyPressed (juce::KeyPress ('l', {}, 'l'));
        check (! c.hasEdits(), "and again makes it follow");
        timing.keyPressed (juce::KeyPress (juce::KeyPress::rightKey));
        timing.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
        check (timing.selectedPoint() < 0 && ! timing.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)), "Escape lets go of what is chosen, then is the window's");
    }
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
        w.frames (1);
        checkSettling (bench, w);
        check (w->getStatusLabel().shown().detail.startsWith ("2 matches to check"), "the status counts the matches to check");
        w->keyPressed (next);
        check (c.points()[static_cast<std::size_t> (timing.selectedPoint())].toCheck(), "N works wherever the focus is");
        const auto& doubtful = c.points()[4].at;
        c.apply (c.withLeftAlone (doubtful.dbl - 0.04, doubtful.dbl + 0.04), "Leave alone");
        w.frames (1);
        check (w->getStatusLabel().shown().detail.startsWith ("1 match to check"), "one left alone is settled");
        c.clearEdits();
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
    const auto other = testing::sing (testing::makeLine (0.8, bench.seconds - 0.8, 91), bench.seconds, Bench::rate, 0.35f);
    const auto kept = std::exchange (bench.audio[0], other);
    bench.play (0.0, 5.0);
    w.frames (2);
    check (w->getStatusLabel().shown().title == "Changed", "another recording shows as changed");
    bench.audio[0] = kept;
    std::swap (bench.audio[0], bench.audio[1]);
    bench.stop();
    bench.playSlowly();
    w.frames (2);
    check (w->getStatusLabel().shown().title == "Learned", "the learned one played again is learned again");
}

void checkChanged (Bench& bench)
{
    std::printf ("Changed parts\n");
    Window w (bench.dbl());
    auto& c = w->getController();
    const auto status = [&] { w.frames (2); return w->getStatusLabel().shown(); };
    const auto other = testing::sing (testing::makeLine (0.8, bench.seconds - 0.8, 91), bench.seconds, Bench::rate);
    const auto replaced = [&] (std::vector<float> audio)
    {
        std::copy (other.begin() + 6 * 48000, other.begin() + 9 * 48000, audio.begin() + 6 * 48000);
        return audio;
    };

    const auto sung = std::exchange (bench.leadAudio, replaced (bench.leadAudio));
    bench.playSlowly();
    const auto said = status();
    std::printf ("    %s, %s\n", said.title.toRawUTF8(), said.detail.toRawUTF8());
    check (said.title == "Lead changed" && said.warning && said.detail.startsWith ("0:0") && said.detail.endsWith ("learn that part again"), "a lead sung again in one part is said, with its time");
    check (c.changes().lead.size() == 1 && c.changes().dbl.empty() && w->getLearn().isVisible(), "the part is marked and Learn is the next thing to do");
    juce::Thread::sleep (100);
    {
        Window lead (*bench.lead);
        const auto& rows = lead->getDoubles().rows();
        check (std::all_of (rows.begin(), rows.end(), [] (const auto& r) { return r.status == static_cast<std::uint32_t> (learn::Status::leadChanged) || r.status == static_cast<std::uint32_t> (learn::Status::notLearned); })
                   && lead->getStatusLabel().shown().title == "Lead changed" && lead->getLearn().isVisible(), "the lead says it for its doubles");
    }
    tools::setBypass (*bench.lead, true);
    check (Bench::waitFor ([&] { return bench.dbl().getEngine().isBypassedByLead(); }) && status().title == "Bypassed" && status().detail.startsWith ("in the lead"), "Bypass doubles bypasses this one, and it says who did");
    check (std::all_of (c.points().begin(), c.points().end(), [] (const auto& p) { return std::abs (p.heard - p.at.dbl) < 1.0e-9; }), "it is drawn as sung, as it then plays");
    tools::setBypass (*bench.lead, false);
    check (Bench::waitFor ([&] { return ! bench.dbl().getEngine().isBypassedByLead(); }), "and lets go of it again");
    bench.leadAudio = other;
    bench.playSlowly();
    check (status().title == "Lead changed" && status().detail.startsWith ("a different lead"), "another lead from start to end is said to be one");
    juce::Thread::sleep (100);
    {
        Window lead (*bench.lead);
        check (lead->getStatusLabel().shown().detail.startsWith ("a different lead") && lead->getLearn().isVisible(), "and the lead says what to do about it");
    }
    bench.leadAudio = sung;

    const auto own = std::exchange (bench.audio[0], replaced (bench.audio[0]));
    bench.playSlowly();
    check (status().title == "Changed" && c.changes().dbl.size() == 1 && c.changes().lead.empty(), "a double sung again in one part stays marked after it has played");
    w->getTiming().setAligned (true);
    const auto inside = 0.5 * (c.changes().dbl[0].from + c.changes().dbl[0].to);
    check (juce::exactlyEqual (c.sourceAt (inside), inside), "and Aligned shows that part as sung");
    bench.audio[0] = own;
    bench.playSlowly();
    check (status().title == "Learned" && c.changes().dbl.empty(), "played as learned, the marks go");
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
    for (const auto* text : { "5-3", "tight" })
    {
        second.openTextEntry();
        second.commitEntryForTest (text);
    }
    check (value (1) == "62.5 %" && doublesAre ({ 80, 62.5f, 80 }), "text that is no single number leaves a double at its own value");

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

void checkAdding (Bench& bench)
{
    std::printf ("Adding a match\n");
    Window w (bench.dbl());
    auto& timing = w->getTiming();
    auto& c = w->getController();
    const auto points = c.points();
    std::size_t gap = 1;
    for (std::size_t i = 1; i < points.size(); ++i)
        gap = points[i].at.lead - points[i - 1].at.lead > points[gap].at.lead - points[gap - 1].at.lead ? i : gap;
    const auto &before = points[gap - 1].at, &after = points[gap].at;
    const auto halfway = [&] (float down)
    {
        const auto top = timing.leadLane().getBottom(), bottom = timing.doubleLane().getY();
        return juce::Point<float> (timing.xOf (0.5 * ((before.lead + after.lead) * (1.0 - down) + (before.dbl + after.dbl) * down)), top + down * (bottom - top));
    };
    for (const auto down : { 0.0f, 0.5f, 1.0f })
    {
        timing.mouseDoubleClick (makeEvent (timing, halfway (down).translated (0.0f, down < 0.5f ? -12.0f : down > 0.5f ? 12.0f : 0.0f), {}));
        const auto at = timing.selectedPoint();
        check (c.points().size() == points.size() + 1 && at == static_cast<int> (gap) && c.points()[gap].edited
                   && std::abs (c.points()[gap].at.lead - 0.5 * (before.lead + after.lead)) < 0.02 && std::abs (c.points()[gap].at.late() - 0.5 * (before.late() + after.late())) < 0.004,
               juce::String ("a double-click adds a match on the line, " + juce::String (down, 1) + " of the way down").toRawUTF8());
        c.undo();
        w.frames (1);
        check (c.points().size() == points.size(), "undo takes it out");
    }
    c.redo();
    w.frames (1);
    timing.keyPressed (juce::KeyPress (juce::KeyPress::homeKey));
    drag (timing, timing.handle (static_cast<int> (gap), false), timing.handle (static_cast<int> (gap), false).translated (3.0f, 0.0f));
    check (c.points().size() == points.size() + 1 && c.points()[gap].at.dbl > 0.5 * (before.dbl + after.dbl), "it can be dragged like any other");
    timing.mouseDoubleClick (makeEvent (timing, timing.handle (static_cast<int> (gap), false), {}));
    check (c.points().size() == points.size() && ! c.hasEdits(), "a double-click on it takes it out");

    timing.mouseDoubleClick (makeEvent (timing, timing.handle (3, true).translated (0.0f, -20.0f), {}));
    check (! c.hasEdits() && timing.selectedPoint() == 3, "beside a match the match is chosen instead");
    timing.mouseDoubleClick (makeEvent (timing, { timing.xOf (-0.2), 60.0f }, {}));
    check (! c.hasEdits(), "outside what was learned nothing is added");

    juce::PopupMenu menu;
    const auto kept = timing.showMenu;
    std::function<void (int)> choose;
    timing.showMenu = [&] (juce::PopupMenu m, std::function<void (int)> chosen) { menu = std::move (m); choose = std::move (chosen); };
    timing.mouseDown (makeEvent (timing, halfway (0.5f), juce::ModifierKeys::rightButtonModifier));
    auto item = 0;
    for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();)
        if (it.getItem().text == "Add a match here" && it.getItem().isEnabled)
            item = it.getItem().itemID;
    check (item != 0, "the menu offers it");
    choose (item);
    check (c.points().size() == points.size() + 1, "and adds it");
    timing.showMenu = kept;
    c.clearEdits();

    const juce::KeyPress add ('a', {}, 'a');
    while (timing.viewLength() > 1.0)
        timing.keyPressed (juce::KeyPress ('+', {}, '+'));
    timing.keyPressed (add);
    check (timing.selectedPoint() >= 0 && c.points()[static_cast<std::size_t> (timing.selectedPoint())].at.dbl >= timing.viewStart() - 0.1, "A adds or chooses one in the middle of the view");
    c.clearEdits();
    timing.fit();

    const auto from = timing.handle (5, false);
    auto held = false;
    drag (timing, from, from.translated (3.0f, 0.0f), [&]
    {
        held = c.hasEdits();
        timing.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
    });
    check (held && ! c.hasEdits(), "Escape during a drag puts the point back");
}

void checkHolding (Bench& bench)
{
    std::printf ("Holding on to a match\n");
    auto& engine = bench.dbl().getEngine();
    auto& undo = bench.dbl().getUndoManager();
    {
        Window w (bench.dbl());
        auto& timing = w->getTiming();
        auto& c = w->getController();
        const auto points = c.points();
        std::size_t gap = 1;
        for (std::size_t i = 1; i < points.size(); ++i)
            gap = points[i].at.lead - points[i - 1].at.lead > points[gap].at.lead - points[gap - 1].at.lead ? i : gap;
        const auto &before = points[gap - 1].at, &after = points[gap].at;
        timing.mouseDoubleClick (makeEvent (timing, { timing.xOf (0.5 * (before.lead + after.lead)), timing.leadLane().getBottom() - 12.0f }, {}));
        check (timing.selectedPoint() == static_cast<int> (gap), "a match is added and chosen");
        c.undo();
        w.frames (1);
        check (timing.selectedPoint() < 0, "undone, nothing else is chosen in its place");
        timing.keyPressed (juce::KeyPress (juce::KeyPress::upKey));
        check (! c.hasEdits(), "and a key moves nothing");

        timing.mouseDown (makeEvent (timing, timing.handle (8, false), {}));
        timing.mouseUp (makeEvent (timing, timing.handle (8, false), {}));
        const auto eighth = c.points()[8].at;
        timing.keyPressed (juce::KeyPress (juce::KeyPress::upKey));
        c.undo();
        w.frames (1);
        check (timing.selectedPoint() == 8 && std::abs (c.points()[8].at.dbl - eighth.dbl) < 1.0e-9, "a nudge undone keeps its match chosen");

        // Slowly past the next match: it stops before it, however many steps the pointer takes.
        const auto free = [&] (std::size_t i)
        {
            const auto apart = [&] (std::size_t k) { return std::min (points[k + 1].at.lead - points[k].at.lead, points[k + 1].at.dbl - points[k].at.dbl); };
            return apart (i - 1) > 0.09 && apart (i) > 0.09 && points[i + 1].at.dbl - 0.03 - points[i].at.lead < 0.25;
        };
        std::size_t held = 1;
        while (held + 2 < points.size() && ! free (held))
            ++held;
        const auto index = static_cast<int> (held);
        const auto next = points[held + 1].at;
        const auto from = timing.handle (index, false);
        const juce::KeyPress undoKey ('z', juce::ModifierKeys::commandModifier, 0), add ('a', {}, 'a');
        auto deaf = true, back = true;
        timing.mouseDown (makeEvent (timing, from, {}));
        const auto dragTo = [&] (float x)
        {
            const auto now = juce::Time::getCurrentTime();
            timing.mouseDrag (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), { x, from.y }, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &timing, &timing, now, from, now, 1, true));
        };
        const auto far = timing.xOf (next.dbl) + 30.0f;
        for (auto x = from.x + 3.0f; x < far; x += 1.0f)
            dragTo (x);
        check (free (held), "a match has room on both sides");
        const auto stopped = c.learned().edits.points.back().dbl;
        const auto one = c.learned().edits.points.size() == 1;
        for (const auto& key : { undoKey, add, juce::KeyPress (juce::KeyPress::rightKey), juce::KeyPress (juce::KeyPress::upKey) })
            deaf = deaf && w->keyPressed (key) | timing.keyPressed (key) && c.learned().edits.points.size() == 1 && juce::exactlyEqual (c.learned().edits.points.back().dbl, stopped);
        dragTo (from.x + 0.01f);
        back = c.points().size() == points.size();
        timing.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
        check (one && std::abs (stopped - (next.dbl - 0.030)) < 1.0e-6, "a slow drag stops before the next match");
        check (deaf, "keys leave a drag alone");
        check (back && ! c.hasEdits(), "dragged back, everything is as it was");

        // A session loaded under a drag is not touched by its end.
        for (const auto escape : { true, false })
        {
            timing.mouseDown (makeEvent (timing, timing.handle (index, false), {}));
            dragTo (from.x + 6.0f);
            engine.setEdits ({ {}, { { 1.0, 1.5 } }, {}, {} });
            if (escape)
                timing.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
            timing.mouseUp (makeEvent (timing, from, {}));
            check (engine.learned()->edits.points.empty() && engine.learned()->edits.leftAlone.size() == 1, escape ? "Escape leaves a loaded session's edits" : "so does letting go");
            engine.setEdits ({});
            c.refresh();
        }

        // Narrower than some match is late: it can come nearer, and never jumps.
        std::size_t latest = 0;
        for (std::size_t i = 0; i < c.points().size(); ++i)
            latest = std::abs (c.points()[i].at.late()) > std::abs (c.points()[latest].at.late()) ? i : latest;
        const auto late = c.points()[latest];
        const auto far200 = c.withMoved (late, { late.at.lead, late.at.lead + (late.at.late() > 0.0 ? 0.24 : -0.24) });
        c.setPlain (params::range, 0.0f);
        const ui::ShownPoint stands { far200.at, true };
        engine.setEdits (far200.edits);
        c.refresh();
        const auto nearer = c.withMoved (stands, { stands.at.lead, stands.at.dbl - (stands.at.late() > 0.0 ? 0.005 : -0.005) });
        check (std::abs (std::abs (nearer.at.dbl - stands.at.dbl) - 0.005) < 1.0e-9, "a narrower Range never throws a match about");
        c.setPlain (params::range, static_cast<float> (params::defaultRange));
        engine.setEdits ({});
        engine.waitForPlan (20000);
        c.refresh();

        undo.clearUndoHistory();
        timing.mouseDown (makeEvent (timing, timing.handle (index, false), {}));
        dragTo (from.x + 6.0f);
    }
    check (! engine.learned()->edits.empty() && undo.canUndo(), "a window closed during a drag leaves one undo step");
    undo.undo();
    check (engine.learned()->edits.empty(), "that takes it back");
}

void checkAligned (Bench& bench)
{
    std::printf ("Aligned\n");
    Window w (bench.dbl());
    auto& timing = w->getTiming();
    auto& c = w->getController();
    auto& engine = bench.dbl().getEngine();
    c.setPlain (params::tightness, 100.0f);
    check (engine.waitForPlan (20000), "the plan is made");
    w.frames (2);
    check (! timing.isAligned() && w->getView().chosenText() == "Sung", "the window opens on the double as sung");
    const auto sung = timing.handle (3, false);
    w->getView().setIndex (1);
    w.frames (1);
    check (timing.isAligned() && w->getView().chosenText() == "Aligned", "the switch shows the result");
    std::vector<double> off, was;
    for (const auto& p : c.points())
    {
        off.push_back (std::abs (p.heard - p.at.lead));
        was.push_back (std::abs (p.at.late()));
    }
    const auto median = [] (std::vector<double> v) { std::nth_element (v.begin(), v.begin() + std::ssize (v) / 2, v.end()); return v[v.size() / 2]; };
    check (median (off) < 0.008 && median (was) > 0.02, "at Tightness 100 the matches stand under each other");
    const auto y = timing.handle (3, false);
    check (std::abs (y.x - timing.handle (3, true).x) <= std::abs (sung.x - timing.handle (3, true).x) + 1.0f, "and are drawn so");
    drag (timing, y, y.translated (8.0f, 0.0f));
    timing.mouseDoubleClick (makeEvent (timing, { timing.xOf (5.0), timing.leadLane().getBottom() + 10.0f }, {}));
    check (! c.hasEdits() && timing.selectedPoint() >= 0, "there a point is chosen, not dragged, and none is added");
    timing.keyPressed (juce::KeyPress (juce::KeyPress::upKey));
    check (c.hasEdits(), "but nudged by key");
    c.clearEdits();
    c.setPlain (params::bypass, 1.0f);
    w.frames (1);
    check (std::all_of (c.points().begin(), c.points().end(), [] (const auto& p) { return std::abs (p.heard - p.at.dbl) < 1.0e-9; }), "bypassed it is drawn as sung, as it then plays");
    c.setPlain (params::bypass, 0.0f);
    c.setPlain (params::tightness, 0.0f);
    engine.waitForPlan (20000);
    w.frames (2);
    check (std::all_of (c.points().begin(), c.points().end(), [] (const auto& p) { return std::abs (p.heard - p.at.dbl) < 1.0e-9; }), "Tightness 0 draws it as sung");
    c.setPlain (params::tightness, params::defaultTightness);
    engine.waitForPlan (20000);
    w->keyPressed (juce::KeyPress ('v', {}, 'v'));
    check (! timing.isAligned(), "V goes back");
}

void checkFollowing (Bench& bench)
{
    std::printf ("Following the playhead\n");
    Window w (bench.dbl());
    auto& timing = w->getTiming();
    while (timing.viewLength() > 2.0)
        timing.keyPressed (juce::KeyPress ('+', {}, '+'));
    const auto shows = [&] (double s) { return s >= timing.viewStart() && s < timing.viewStart() + timing.viewLength(); };
    const auto playTo = [&] (double s)
    {
        // The host is the latency ahead of what is heard.
        const auto ahead = bench.dbl().getLatencySamples() / bench.dbl().getSampleRate();
        bench.play (s + ahead, s + ahead + 0.05);
        w.frames (1);
    };
    const auto from = timing.viewStart() + 0.5 * timing.viewLength();
    playTo (from);
    const auto stood = timing.viewStart();
    playTo (from + 0.2);
    check (juce::exactlyEqual (stood, timing.viewStart()), "the view stands while the playhead is in it");
    playTo (from + 2.0);
    check (shows (from + 2.05) && timing.viewStart() > stood, "and turns the page when it leaves");
    check (std::abs (bench.dbl().getSongSeconds() - from - 2.05) < 0.02, "the playhead stands at what is heard");
    bench.stop();
    w.frames (1);
    playTo (1.0);
    check (shows (1.0), "played again from elsewhere, the view goes along");
    timing.keyPressed (juce::KeyPress (juce::KeyPress::homeKey));
    while (timing.viewLength() > 2.0)
        timing.keyPressed (juce::KeyPress ('+', {}, '+'));
    playTo (1.0);
    const auto elsewhere = timing.viewStart();
    playTo (1.3);
    check (! shows (1.35) && juce::exactlyEqual (elsewhere, timing.viewStart()), "a view that looks elsewhere is left there");
    bench.stop();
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
    checkAdding (bench);
    checkHolding (bench);
    checkAligned (bench);
    checkFollowing (bench);
    checkPlaying (bench);
    checkChanged (bench);
    checkLeadsTightness (bench);
    checkHelp (bench);
    kit::checkManualCard<SpinelEditor> (*bench.lead, { "The grown help card (F1), the lead", {}, "role", params::bypass, "allTightness", params::bypass, {}, { { 640, 360 }, { 860, 460 } } });
    kit::checkManualCard<SpinelEditor> (bench.dbl(), { "The grown help card (F1)", {}, "follow", params::tightness, params::tightness, params::bypass, {}, { { 640, 360 }, { 860, 460 } } });
    return failures;
}

} // namespace spinel::tools
