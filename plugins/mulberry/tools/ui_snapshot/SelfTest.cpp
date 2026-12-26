#include "SelfTest.h"

#include "common/manual/Manual.h"
#include "common/testing/EditorSelfTest.h"
#include "common/ui/ManualSectionView.h"
#include "common/ui/StudioMeters.h"

#include "dsp/NoteValues.h"
#include "plugin/PluginProcessor.h"
#include "ui/FactoryPresets.h"
#include "ui/MulberryEditor.h"
#include "ui/Texts.h"
#include "ui/Theme.h"
#include "ui/UiState.h"

#include <functional>
#include <map>

namespace
{
using namespace myzel::testing;
using namespace mulberry;

void frames (MulberryEditor& editor, int n)
{
    static double t = 0.0;
    for (int i = 0; i < n; ++i)
        editor.animateFrame (t += 1.0 / 60.0);
}

int roundedValue (MulberryProcessor& p, const char* id) { return juce::roundToInt (valueOf (p, id)); }

using myzel::ui::tipOf;

// A character control's tip is titled with its legend on that machine ("Reverse"), and its tooltip is that tip's plain text.
bool namesLegend (juce::Component& c, const char* legend)
{
    const auto tip = tipOf (c);
    return tip.title.toUpperCase() == legend && dynamic_cast<juce::TooltipClient&> (c).getTooltip() == tip.toPlainText();
}

// A machine's tip is tagged with its kind, and only its kind; the plain tooltip says it too.
bool namesKind (juce::Component& c, Machine m)
{
    const auto electronic = info (m).kind == MachineKind::electronic;
    const auto plain = dynamic_cast<juce::TooltipClient&> (c).getTooltip();
    return tipOf (c).tag == (electronic ? ui::tips::electronicTag : ui::tips::mechanicalTag)
           && plain.contains ("Electronic machine") == electronic && plain.contains ("Mechanical machine") != electronic;
}

// Every tooltip under root has sections, but the header's one-line keys; returns those without.
juce::StringArray tooltipsWithoutSections (juce::Component& root)
{
    static const juce::StringArray oneLine { "Previous preset", "Next preset", "Undo", "Redo" };
    juce::StringArray missing;
    std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
    {
        if (dynamic_cast<myzel::ui::ManualCard*> (&c) != nullptr)
            return;

        if (auto* client = dynamic_cast<juce::TooltipClient*> (&c))
        {
            const auto plain = client->getTooltip();
            if (plain.isNotEmpty() && tipOf (c).isPlain() && ! oneLine.contains (plain))
                missing.add (plain);
        }

        for (auto* child : c.getChildren())
            walk (*child);
    };
    walk (root);

    for (const auto& m : missing)
        std::printf ("  no sections: %s\n", m.toRawUTF8());

    return missing;
}

// Circuit's tip on a machine, set as both views set it, with By machine naming that machine's circuit.
bool circuitTipFor (juce::Component& c, Machine m)
{
    const auto now = juce::String ("(now: ") + dsp::drive::circuitLabel (dsp::drive::circuitFor (m)) + ")";
    return tipOf (c) == ui::PanelController::circuitTip (m) && dynamic_cast<juce::TooltipClient&> (c).getTooltip().contains (now);
}

// How much ink a component draws (alpha-weighted brightness of its own render): a dimmed control draws less.
double inkOf (juce::Component& c, juce::Rectangle<int> area = {})
{
    const auto image = c.createComponentSnapshot (area.isEmpty() ? c.getLocalBounds() : area, true, 1.0f);
    const juce::Image::BitmapData data (image, juce::Image::BitmapData::readOnly);
    auto sum = 0.0;
    for (int y = 0; y < image.getHeight(); ++y)
        for (int x = 0; x < image.getWidth(); ++x)
        {
            const auto px = data.getPixelColour (x, y);
            sum += (double) px.getFloatAlpha() * (double) px.getBrightness();
        }
    return sum;
}

// A machine's tip is titled with its name and says what it sounds like, in the plain tooltip too.
bool titledWithMachine (juce::Component& c, Machine m)
{
    const auto tip = tipOf (c);
    return tip.title == info (m).name && tip.description.isNotEmpty()
           && dynamic_cast<juce::TooltipClient&> (c).getTooltip().contains (tip.description);
}
}

// A view closed or switched away from in mid-drag ends the drag's gesture.
void checkGoneMidDrag (MulberryProcessor& processor)
{
    std::printf ("Views gone in mid-drag\n");
    setParam (processor, params::mode, (float) (int) Mode::pattern);
    setParam (processor, params::steps, 4.0f);
    auto& step = *processor.getState().getParameter (params::stepId (1));

    for (const auto mode : { ui::ViewMode::panel, ui::ViewMode::studio })
        for (const auto switched : { false, true })
        {
            GestureRecorder r;
            step.addListener (&r);
            {
                MulberryEditor editor (processor);
                editor.setView (mode);
                frames (editor, 2);
                const auto press = [] (auto& display)
                {
                    const auto from = display.stepArea (1).getCentre();
                    display.mouseDown (makeEvent (display, from, {}));
                    display.mouseDrag (makeEvent (display, from.translated (0.0f, 10.0f), {}, 1, true));
                };
                if (mode == ui::ViewMode::panel)
                    press (editor.getMainPanel().getEchoMap());
                else
                    press (editor.getStudioPanel().getGraph());
                if (switched)
                    editor.setView (mode == ui::ViewMode::panel ? ui::ViewMode::studio : ui::ViewMode::panel);
            }
            step.removeListener (&r);
            check (r.begins == 1 && r.ends == 1, (juce::String (mode == ui::ViewMode::panel ? "the echo map" : "the studio's graph")
                                                  + (switched ? ", the view switched" : ", the editor closed") + " in mid-drag: the gesture ends ("
                                                  + juce::String (r.begins) + " begun, " + juce::String (r.ends) + " ended)").toRawUTF8());
        }
    resetParams (processor);
}

// The help card's body on Mulberry's manual, in its Tip palette (common/DESIGN.md, Manual, The section view; the
// cases are Galena's [manualview]).
void checkManualSection()
{
    std::printf ("Manual section view\n");
    const auto& manual = myzel::manual::PluginManual::get();
    myzel::ui::ManualSectionView view (myzel::ui::ManualLook::family (ui::Theme::palette()));
    view.setMaximumHeight (348);

    auto all = true;
    for (const auto& h : manual.doc().headings())
        if (const auto s = manual.section (h.anchor))
        {
            view.setSection (s->markdown);
            view.setSize (318, view.heightForWidth (318));
            all = all && view.getHeight() <= 348 && (view.getHeight() > 0) == ! s->markdown.empty();
        }
    check (all, "every section of the embedded manual lays out on the 340 px Tip, at most 348 px tall");

    const auto time = manual.section ("time-centre");
    check (time.has_value(), "the manual has Time (centre)");
    view.setSection (time ? time->markdown : std::string());
    view.setSize (318, view.heightForWidth (318));
    check (view.isScrollable() == (view.contentHeightForWidth (318) > 348), "it scrolls only if taller than the Tip allows");

    const auto loop = manual.section ("the-loop-left-top-row");
    view.setSection (loop ? loop->markdown : std::string());
    view.setHighlightedRow ("Feedback");
    view.setSize (318, view.heightForWidth (318));
    check (view.isScrollable() && view.showsFade() && view.getHeight() == 348, "The loop is taller: it scrolls, under the fade");
    check (view.getHighlightedRowArea().has_value(), "Feedback's row is found by its bold name and marked");
    view.setHighlightedRow ({});

    const auto feedback = manual.row ("the-loop-left-top-row", "Feedback");
    if (feedback)
        view.setRow (*feedback);
    check (feedback.has_value() && view.getPlainText().startsWith (juce::CharPointer_UTF8 ("Range: 0 \xe2\x80\x93 120 %\n")),
           "Feedback's row keeps the range its first cell carries, as Range");

    const auto machines = manual.section ("the-machines");
    view.setSection (machines ? machines->markdown : std::string());
    view.setSize (318, view.heightForWidth (318));
    auto opened = 0;
    view.onOpenFullManual = [&opened] { ++opened; };
    const auto lines = view.getFullManualLines();
    check (lines.size() == 1, "the machines' six-column table is one line to the full manual");
    if (! lines.empty())
    {
        juce::Component& line = *lines.front();
        line.keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
    }
    check (opened == 1, "Return on it calls the caller");
}

int runUiSelfTest (const ScratchSession& scratch)
{
    failures = 0;

    MulberryProcessor processor;
    auto editor = std::make_unique<MulberryEditor> (processor);
    editor->setVisible (true);
    auto& panel = editor->getMainPanel();

    auto* feedback = panel.findKnob (params::feedback);
    auto* wobble = panel.findKnob (params::wobble);
    check (feedback != nullptr && wobble != nullptr, "knobs exist");

    std::printf ("Knob drag\n");
    {
        GestureRecorder rec;
        auto* p = processor.getState().getParameter (params::feedback);
        p->addListener (&rec);
        const auto before = p->getValue();
        drag (*feedback, -52.0f);
        check (p->getValue() > before + 0.15f && p->getValue() < before + 0.25f, "52 px up moves Feedback by ~0.2 (260 px = full range)");
        check (rec.begins == 1 && rec.ends == 1, "one host gesture for the drag");
        p->removeListener (&rec);
        feedback->mouseDoubleClick (makeEvent (*feedback, feedback->getLocalBounds().toFloat().getCentre(), {}, 2));
        check (std::abs (valueOf (processor, params::feedback) - 35.0f) < 0.01f, "double-click resets to default (35 %)");
    }

    std::printf ("Wobble centre detent\n");
    {
        setParam (processor, params::wobble, 45.0f);
        drag (*wobble, -18.0f);
        check (std::abs (valueOf (processor, params::wobble) - 50.0f) < 0.001f, "dragging through centre sticks at nominal");
    }

    std::printf ("Machine keys and Param A/B legends\n");
    {
        for (int i = 0; i < numMachines; ++i)
        {
            const auto m = static_cast<Machine> (i);
            panel.getMachineKey (i).onClick();
            frames (*editor, 2);
            check (roundedValue (processor, params::machine) == i, (juce::String ("key selects ") + info (m).name).toRawUTF8());
            check (panel.findKnob (params::paramA)->getStyle().title == info (m).paramA
                   && panel.findKnob (params::paramB)->getStyle().title == info (m).paramB, "Param A/B relabel");
            check (namesLegend (*panel.findKnob (params::paramA), info (m).paramA)
                       && namesLegend (*panel.findKnob (params::paramB), info (m).paramB),
                   "and their tooltips say what they do on this machine");
        }
        check (panel.getMachineKey (numMachines - 1).getToggleState() && ! panel.getMachineKey ((int) Machine::loop).getToggleState(),
               "only the selected key is lit");

        auto followsAutomation = true;
        for (int i = numMachines - 1; i >= 0; --i)
        {
            setParam (processor, params::machine, (float) i);
            frames (*editor, 1);
            const auto& mi = info (static_cast<Machine> (i));
            followsAutomation = followsAutomation && namesLegend (*panel.findKnob (params::paramA), mi.paramA)
                                && namesLegend (*panel.findKnob (params::paramB), mi.paramB);
        }
        check (followsAutomation, "A/B tooltips follow a machine change by automation too");
        panel.getMachineKey ((int) Machine::rack).onClick();
        frames (*editor, 1);
        check (namesLegend (*panel.findKnob (params::paramA), "BITS"), "Rack's key: A's tooltip is Bits'");
        processor.getUndoManager().undo();
        frames (*editor, 1);
        check (roundedValue (processor, params::machine) == (int) Machine::clean && namesLegend (*panel.findKnob (params::paramA), "GLIDE"),
               "and undo brings back Glide's");

        auto keysSayWhatAMachineIs = true;
        for (int i = 0; i < numMachines; ++i)
            keysSayWhatAMachineIs = keysSayWhatAMachineIs && titledWithMachine (panel.getMachineKey (i), static_cast<Machine> (i));
        check (keysSayWhatAMachineIs, "every machine key's tip is titled with its machine and says what it sounds like");

        auto keysNameTheirKind = true;
        for (int i = 0; i < numMachines; ++i)
        {
            const auto m = static_cast<Machine> (i);
            const auto topRow = panel.getMachineKey (i).getBounds().getY() == panel.getMachineKey ((int) Machine::clean).getBounds().getY();
            keysNameTheirKind = keysNameTheirKind && namesKind (panel.getMachineKey (i), m)
                                && topRow == (info (m).kind == MachineKind::electronic);
        }
        check (keysNameTheirKind, "every machine key's tooltip names its kind: electronic on top, mechanical below");

        setParam (processor, params::machine, (float) (int) Machine::loop);
        setParam (processor, params::paramA, 92.9f);
        frames (*editor, 1);
        check (panel.findKnob (params::paramA)->getValueText() == "1+2+3", "Loop's Heads read out the head combination");
        auto* heads = panel.findKnob (params::paramA);
        setParam (processor, params::paramA, 7.1f);
        heads->keyPressed (juce::KeyPress (juce::KeyPress::upKey));
        check (heads->getValueText() == "2", "arrow key steps one head combination");

        setParam (processor, params::machine, (float) (int) Machine::drum);
        setParam (processor, params::paramA, 100.0f);
        frames (*editor, 1);
        check (panel.findKnob (params::paramA)->getValueText() == "1+2+3+4", "Drum's Heads read out the head combination");
        check (panel.findKnob (params::paramA)->getStyle().steps == 15, "Drum's Heads is a 15-position switch");
        check (panel.getMachineKey ((int) Machine::drum).getBounds().getY() > panel.getMachineKey ((int) Machine::clean).getBounds().getY(),
               "Drum sits in the lower row, with the moving media");

        setParam (processor, params::machine, (float) (int) Machine::delta);
        setParam (processor, params::paramA, 62.5f);
        frames (*editor, 1);
        check (panel.findKnob (params::paramA)->getValueText() == "256k", "Delta's Memory reads out its size");
        check (panel.findKnob (params::paramA)->getStyle().steps == 4, "Delta's Memory is a 4-position switch");
        check (panel.getMachineKey ((int) Machine::delta).getBounds().getY() == panel.getMachineKey ((int) Machine::clean).getBounds().getY(),
               "Delta sits in the top row, with the electronic machines");
        auto oneWidth = true;
        for (int i = 0; i < numMachines; ++i)
            oneWidth = oneWidth && juce::approximatelyEqual (ui::layout::machineKey (i).getWidth(), 67.0f);
        check (oneWidth, "every machine key is 67 px wide, 4 over 4");
        setParam (processor, params::machine, (float) (int) Machine::reel);
        setParam (processor, params::paramA, 50.0f);
        frames (*editor, 1);
    }

    // A machine change from the editor (either view): A and B at the new machine's defaults, one undo step.
    auto& um = processor.getUndoManager();
    const auto near = [&] (const char* id, float value) { return std::abs (valueOf (processor, id) - value) < 0.006f; };
    const auto setOld = [&] (Machine m)
    {
        setParam (processor, params::machine, (float) (int) m);
        setParam (processor, params::paramA, 37.0f);
        setParam (processor, params::paramB, 63.0f);
        um.clearUndoHistory();
    };
    const auto atDefaults = [&] (Machine m)
    {
        return roundedValue (processor, params::machine) == (int) m && near (params::paramA, 100.0f * info (m).defaultA)
               && near (params::paramB, 100.0f * info (m).defaultB);
    };
    // One undo brings back the machine, A and B, and leaves nothing to undo.
    const auto undoneTo = [&] (Machine m)
    {
        um.undo();
        return roundedValue (processor, params::machine) == (int) m && near (params::paramA, 37.0f) && near (params::paramB, 63.0f) && ! um.canUndo();
    };
    // Every machine change from every other machine.
    const auto everyPair = [&] (const std::function<void (Machine)>& choose, bool& sets, bool& undoes)
    {
        sets = undoes = true;
        for (int from = 0; from < numMachines; ++from)
            for (int to = 0; to < numMachines; ++to)
            {
                if (from == to)
                    continue;
                setOld (static_cast<Machine> (from));
                choose (static_cast<Machine> (to));
                sets = sets && atDefaults (static_cast<Machine> (to));
                undoes = undoes && undoneTo (static_cast<Machine> (from));
            }
    };
    GestureRecorder machineGestures;
    const auto listenToMachine = [&] (bool on)
    {
        for (const auto* id : { params::machine, params::paramA, params::paramB })
            on ? processor.getState().getParameter (id)->addListener (&machineGestures)
               : processor.getState().getParameter (id)->removeListener (&machineGestures);
    };
    // Choosing the machine in use: no gesture, no value, no undo step.
    const auto writesNothing = [&] (Machine m, const std::function<void()>& choose)
    {
        setOld (m);
        machineGestures.begins = machineGestures.changes = 0;
        listenToMachine (true);
        choose();
        listenToMachine (false);
        return machineGestures.begins == 0 && machineGestures.changes == 0 && roundedValue (processor, params::machine) == (int) m
               && near (params::paramA, 37.0f) && near (params::paramB, 63.0f) && ! um.canUndo();
    };

    // Double-click on A and Delete on B: each one gesture and one undo step, back to the machine's starting point.
    GestureRecorder resetGestures;
    const auto resetsToStart = [&] (Machine m, const std::function<void()>& doubleClickA, const std::function<void()>& deleteB)
    {
        um.clearUndoHistory();
        resetGestures.begins = resetGestures.ends = resetGestures.changes = 0;
        for (const auto* id : { params::paramA, params::paramB })
            processor.getState().getParameter (id)->addListener (&resetGestures);
        doubleClickA();
        deleteB();
        for (const auto* id : { params::paramA, params::paramB })
            processor.getState().getParameter (id)->removeListener (&resetGestures);
        const auto atStart = atDefaults (m) && resetGestures.begins == 2 && resetGestures.ends == 2;
        um.undo();
        const auto bUndone = near (params::paramA, 100.0f * info (m).defaultA) && near (params::paramB, 63.0f);
        um.undo();
        return atStart && bUndone && near (params::paramA, 37.0f) && ! um.canUndo();
    };

    std::printf ("Machine keys set A and B to the machine's defaults\n");
    {
        auto sets = false, undoes = false;
        everyPair ([&] (Machine m) { panel.getMachineKey ((int) m).onClick(); }, sets, undoes);
        check (sets, "every machine key, from every other machine: A and B at the new machine's defaults");
        check (undoes, "and one undo restores the machine, A and B together");
        check (writesNothing (Machine::drum, [&] { panel.getMachineKey ((int) Machine::drum).onClick(); }),
               "the key of the machine in use writes nothing: no gesture, no undo step");

        setOld (Machine::clean);
        setParam (processor, params::machine, (float) (int) Machine::rack);
        frames (*editor, 1);
        check (roundedValue (processor, params::machine) == (int) Machine::rack && near (params::paramA, 37.0f) && near (params::paramB, 63.0f),
               "a machine change by automation leaves A and B as they are");

        auto& presets = panel.getPresets();
        for (size_t i = 0; i < presets.getEntries().size(); ++i)
            if (presets.getEntries()[i].name == "Three Heads")
                presets.load ((int) i);
        check (roundedValue (processor, params::machine) == (int) Machine::loop && near (params::paramA, 92.9f) && near (params::paramB, 40.0f),
               "a preset sets its own A and B, not the machine's defaults");

        auto& ab = panel.getAb();
        setOld (Machine::clean);
        ab.selectSlot (1);
        setParam (processor, params::machine, (float) (int) Machine::bucket);
        setParam (processor, params::paramA, 21.0f);
        setParam (processor, params::paramB, 79.0f);
        ab.selectSlot (0);
        const auto slotA = roundedValue (processor, params::machine) == (int) Machine::clean && near (params::paramA, 37.0f) && near (params::paramB, 63.0f);
        ab.selectSlot (1);
        const auto slotB = roundedValue (processor, params::machine) == (int) Machine::bucket && near (params::paramA, 21.0f) && near (params::paramB, 79.0f);
        check (slotA && slotB, "A/B compare brings back each slot's machine with its own A and B");
        ab.selectSlot (0);

        presets.load (0);
        um.clearUndoHistory();
        frames (*editor, 1);
    }

    std::printf ("Double-click and Delete return A and B to the machine's starting point\n");
    {
        auto* a = panel.findKnob (params::paramA);
        auto* b = panel.findKnob (params::paramB);
        const auto doubleClickA = [a] { a->mouseDoubleClick (makeEvent (*a, a->getLocalBounds().toFloat().getCentre(), {}, 2)); };
        const auto deleteB = [b] { b->keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)); };

        // The machine set by automation and no frame in between: the reset reads the machine at the gesture.
        auto everyMachine = true;
        for (int i = 0; i < numMachines; ++i)
        {
            setOld (static_cast<Machine> (i));
            everyMachine = everyMachine && resetsToStart (static_cast<Machine> (i), doubleClickA, deleteB);
        }
        check (everyMachine, "every machine: A and B back to its starting point, one gesture and one undo step each");

        setOld (Machine::clean);
        b->mouseDoubleClick (makeEvent (*b, b->getLocalBounds().toFloat().getCentre(), {}, 2));
        frames (*editor, 1);
        check (near (params::paramB, 0.0f) && b->getValueText() == "Off", "Clean's Reverse resets to Off, not the parameter's 50 %");

        auto& presets = panel.getPresets();
        for (size_t i = 0; i < presets.getEntries().size(); ++i)
            if (presets.getEntries()[i].name == "Three Heads")
                presets.load ((int) i);
        setParam (processor, params::paramA, 37.0f);
        setParam (processor, params::paramB, 63.0f);
        check (resetsToStart (Machine::loop, doubleClickA, deleteB), "after a preset changed the machine");

        setOld (Machine::clean);
        panel.getMachineKey ((int) Machine::rack).onClick();
        um.undo();
        setParam (processor, params::paramA, 37.0f);
        setParam (processor, params::paramB, 63.0f);
        check (resetsToStart (Machine::clean, doubleClickA, deleteB), "after undo brought the machine back");

        setParam (processor, params::feedback, 60.0f);
        feedback->keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
        check (std::abs (valueOf (processor, params::feedback) - 35.0f) < 0.01f, "the other knobs keep their parameter's default");

        presets.load (0);
        um.clearUndoHistory();
        frames (*editor, 1);
    }

    std::printf ("Echo map: Clean's Reverse\n");
    {
        const auto& map = panel.getEchoMap();
        const auto eventsAt = [&] (Machine m, float b)
        {
            setParam (processor, params::machine, (float) (int) m);
            setParam (processor, params::paramB, b);
            frames (*editor, 1);
            return ui::echoEvents (map.getShape(), ui::chooseSpan (map.getShape()));
        };
        setParam (processor, params::feedback, 50.0f);

        const auto off = eventsAt (Machine::clean, 0.0f);
        auto forwardOnly = juce::exactlyEqual (map.getShape().reverse, 0.0f) && ! off.empty();
        for (const auto& e : off)
            forwardOnly = forwardOnly && juce::exactlyEqual (e.reversedLeft, 0.0f) && juce::exactlyEqual (e.reversedRight, 0.0f)
                          && juce::exactlyEqual (e.windowMs, 0.0f) && e.left + e.right > 0.0f;
        check (forwardOnly, "Clean at Off: the forward spikes alone");

        const auto time = map.getShape().timeMs[0];
        const auto full = eventsAt (Machine::clean, 100.0f);
        auto reversed = juce::exactlyEqual (map.getShape().reverse, 1.0f) && full.size() == off.size();
        for (size_t i = 0; reversed && i < full.size(); ++i)
            reversed = juce::exactlyEqual (full[i].timeMs, off[i].timeMs) && juce::exactlyEqual (full[i].left, 0.0f)
                       && juce::exactlyEqual (full[i].right, 0.0f) && juce::exactlyEqual (full[i].reversedLeft, off[i].left)
                       && juce::exactlyEqual (full[i].reversedRight, off[i].right) && std::abs (full[i].windowMs - time) < 1.0e-3f;
        check (reversed, "Clean at full Reverse: every repeat reversed, at its level, over one Time");

        const auto half = eventsAt (Machine::clean, 50.0f);
        auto equalPower = half.size() == off.size();
        for (size_t i = 0; equalPower && i < half.size(); ++i)
            equalPower = std::abs (half[i].left - half[i].reversedLeft) < 1.0e-6f
                         && std::abs (half[i].left * half[i].left + half[i].reversedLeft * half[i].reversedLeft - off[i].left * off[i].left) < 1.0e-6f
                         && std::abs (half[i].right * half[i].right + half[i].reversedRight * half[i].reversedRight - off[i].right * off[i].right) < 1.0e-6f;
        check (equalPower, "Clean at 50 %: each repeat split at equal power");

        eventsAt (Machine::clean, 0.4f);
        const auto nearOff = juce::exactlyEqual (map.getShape().reverse, 0.0f);
        eventsAt (Machine::clean, 99.6f);
        check (nearOff && juce::exactlyEqual (map.getShape().reverse, 1.0f), "Clean at 0.4 % and 99.6 %: Off and full, as the read-out and the sound");

        eventsAt (Machine::rack, 100.0f);
        check (juce::exactlyEqual (map.getShape().reverse, 0.0f), "on the other machines B never reverses the picture");

        panel.getPresets().load (0);
        um.clearUndoHistory();
        frames (*editor, 1);
    }

    std::printf ("Sync binds Time to the note\n");
    {
        check (&panel.getTimeKnob().getParameter() == processor.getState().getParameter (params::note), "synced by default: Time is the note");
        check (panel.getTimeKnob().getStyle().steps == notes::count, "a 21-position switch");
        check (panel.getTimeKnob().getValueText().startsWith ("1/8D") && panel.getTimeKnob().getValueText().contains ("ms"),
               "the read-out names the note and its length");
        setParam (processor, params::time, 800.0f);
        panel.getSyncKey().setToggleState (false, juce::sendNotificationSync);
        frames (*editor, 1);
        check (valueOf (processor, params::sync) < 0.5f, "the SYNC key turns Sync off");
        check (&panel.getTimeKnob().getParameter() == processor.getState().getParameter (params::time), "Time is in ms again");
        check (std::abs (valueOf (processor, params::time) - 375.0f) < 0.01f, "at the note's length: 1/8D at 120 BPM is 375 ms");
        processor.getUndoManager().undo();
        frames (*editor, 1);
        check (valueOf (processor, params::sync) > 0.5f && std::abs (valueOf (processor, params::time) - 800.0f) < 0.01f
                   && panel.getSyncKey().getToggleState(),
               "one undo brings back Sync and the old free time");
        processor.getUndoManager().redo();
        frames (*editor, 1);
        panel.getSyncKey().setToggleState (true, juce::sendNotificationSync);
        frames (*editor, 1);
    }

    std::printf ("The mode knob follows Mode\n");
    {
        auto boundTo = [&] (const char* id) { return &panel.getModeAmountKnob().getParameter() == processor.getState().getParameter (id); };
        check (boundTo (params::width) && panel.getModeAmountKnob().getStyle().title == "WIDTH", "Single: Width");
        check (tipOf (panel.getModeAmountKnob()).title == "Width", "and its tip is Width's");
        check (panel.getTimeKnob().getTooltip().startsWith (ui::tips::time), "Time is the time between echoes");
        check (panel.findKnob (params::mode)->getTooltip().contains ("Time sets the left echo and that knob the right one"),
               "Mode's tooltip says what Dual does with Time and the knob beside it");
        setParam (processor, params::mode, (float) (int) Mode::dual);
        frames (*editor, 1);
        check (boundTo (params::noteRight) && panel.getModeAmountKnob().getStyle().title == "RIGHT TIME", "Dual, synced: the right note");
        check (tipOf (panel.getModeAmountKnob()).title == "Right time" && panel.getModeAmountKnob().getTooltip().contains ("Time sets the left"),
               "its tooltip: the right echo's time, Time the left one");
        check (tipOf (panel.getTimeKnob()).tag == ui::tips::dualMode && panel.getTimeKnob().getTooltip().contains ("The left echo's time"),
               "and Time's says it is the left echo's, tagged Dual mode");
        setParam (processor, params::sync, 0.0f);
        frames (*editor, 1);
        check (boundTo (params::timeRight), "Dual, free: the right time in ms");
        setParam (processor, params::mode, (float) (int) Mode::pattern);
        frames (*editor, 1);
        check (boundTo (params::steps) && panel.getModeAmountKnob().getStyle().steps == params::maxSteps, "Pattern: Steps");
        check (tipOf (panel.getModeAmountKnob()).title == "Steps", "and its tip is Steps'");
        check (tipOf (panel.getTimeKnob()).tag == ui::tips::patternMode && panel.getTimeKnob().getTooltip().contains ("The length of the pattern"),
               "and Time's says it is the pattern's length, tagged Pattern mode");
        setParam (processor, params::mode, (float) (int) Mode::pingPong);
        frames (*editor, 1);
        check (boundTo (params::width) && tipOf (panel.getModeAmountKnob()).title == "Width", "Ping-Pong: Width, and its tip");
        setParam (processor, params::mode, 0.0f);
        setParam (processor, params::sync, 1.0f);
        frames (*editor, 1);
    }

    std::printf ("Tap\n");
    {
        auto& c = editor->getController();
        check (! c.tap (10.0), "one tap does nothing");
        check (c.tap (10.5), "a second tap sets the time");
        check (std::abs (valueOf (processor, params::time) - 500.0f) < 0.5f && valueOf (processor, params::sync) < 0.5f,
               "two taps 500 ms apart: Time 500 ms, Sync off");
        c.tap (10.9);
        c.tap (11.3);
        check (std::abs (valueOf (processor, params::time) - 433.3f) < 0.5f, "the average of the intervals");
        check (! c.tap (14.0), "a pause over 2 s starts over");
        setParam (processor, params::sync, 1.0f);
        frames (*editor, 1);
    }

    std::printf ("Hold\n");
    {
        auto& key = panel.getHoldKey();
        setParam (processor, params::holdMode, 0.0f);
        frames (*editor, 1);
        key.onClick();
        check (valueOf (processor, params::hold) > 0.5f, "latching: a click holds");
        frames (*editor, 1);
        check (panel.getEchoMap().getShape().hold, "the echo map says HOLD");
        key.onClick();
        check (valueOf (processor, params::hold) < 0.5f, "latching: a second click releases");

        check (tipOf (key).state == myzel::ui::Tip::State::button && key.getTooltip().contains ("Momentary mode under Advanced"),
               "latching: the tip has the On/Off tag and Momentary mode under Advanced");

        setParam (processor, params::holdMode, 1.0f);
        frames (*editor, 1);
        check (key.isMomentary(), "Hold Mode Momentary makes the key momentary");
        check (tipOf (key).tag == "Momentary" && key.getTooltip().contains ("Latch mode under Advanced"),
               "and its tip is tagged Momentary, with Latch mode under Advanced");
        const auto c = key.getLocalBounds().toFloat().getCentre();
        static_cast<juce::Component&> (key).mouseDown (makeEvent (key, c, juce::ModifierKeys::leftButtonModifier));
        check (valueOf (processor, params::hold) > 0.5f, "momentary: held while pressed");
        static_cast<juce::Component&> (key).mouseUp (makeEvent (key, c, {}));
        check (valueOf (processor, params::hold) < 0.5f, "momentary: released on mouse up");
        setParam (processor, params::holdMode, 0.0f);
        frames (*editor, 1);
        check (tipOf (key) == ui::tips::hold().withGesture (myzel::ui::Tip::Gesture::advanced, ui::tips::holdModeHint),
               "Latch again: the latching tip is back");
    }

    std::printf ("Clear\n");
    {
        auto& key = panel.getClearKey();
        check (key.getRole() == myzel::ui::LampButton::Role::select && key.isMomentary(), "CLEAR is an action key (the bar), held while pressed");
        check (tipOf (key) == ui::tips::clear() && key.getTitle() == "Clear", "CLEAR has its tip and its accessible title");

        um.clearUndoHistory();
        const auto before = processor.clearPresses();
        const auto c = key.getLocalBounds().toFloat().getCentre();
        static_cast<juce::Component&> (key).mouseDown (makeEvent (key, c, juce::ModifierKeys::leftButtonModifier));
        // Painted down, as on screen: a button never painted down flashes down again on mouse up.
        key.createComponentSnapshot (key.getLocalBounds());
        check (valueOf (processor, params::clear) > 0.5f && key.getToggleState(), "Clear is on while CLEAR is pressed, its bar lit");
        check (processor.clearPresses() == before + 1, "a press clears once");
        frames (*editor, 30);
        check (processor.clearPresses() == before + 1 && key.getToggleState(), "holding it clears no more");
        static_cast<juce::Component&> (key).mouseUp (makeEvent (key, c, {}));
        check (valueOf (processor, params::clear) < 0.5f && ! key.getToggleState() && processor.clearPresses() == before + 1,
               "released on mouse up, without a second press");

        // Space, Return and screen readers click: a press and release at once, which still counts.
        key.onClick();
        check (processor.clearPresses() == before + 2 && valueOf (processor, params::clear) < 0.5f, "a keyboard click clears, and leaves Clear off");
        check (key.getToggleState(), "its bar flashes");
        frames (*editor, 12);
        check (! key.getToggleState(), "and goes out");
        check (! um.canUndo(), "Clear is not recorded");

        setParam (processor, params::clear, 1.0f);
        frames (*editor, 1);
        check (key.getToggleState(), "Clear from automation (a footswitch) lights the bar");
        setParam (processor, params::clear, 0.0f);
        frames (*editor, 1);
        check (! key.getToggleState(), "and puts it out");
    }

    std::printf ("Pattern steps in the echo map\n");
    {
        setParam (processor, params::mode, (float) (int) Mode::pattern);
        setParam (processor, params::steps, 4.0f);
        frames (*editor, 2);
        auto& map = panel.getEchoMap();
        const auto area = map.stepArea (1);
        check (! area.isEmpty() && map.stepArea (4).isEmpty(), "four step handles");
        GestureRecorder r;
        processor.getState().getParameter (params::stepId (1))->addListener (&r);
        map.mouseDown (makeEvent (map, { area.getCentreX(), area.getY() + area.getHeight() * 0.75f }, {}));
        map.mouseDrag (makeEvent (map, { area.getCentreX(), area.getBottom() - 1.0f }, {}, 1, true));
        map.mouseUp (makeEvent (map, { area.getCentreX(), area.getBottom() - 1.0f }, {}, 1, true));
        processor.getState().getParameter (params::stepId (1))->removeListener (&r);
        check (valueOf (processor, params::stepId (1).toRawUTF8()) < 2.0f, "dragging a step to the floor silences it");
        check (r.begins == 1 && r.ends == 1, "one host gesture per drag");
        map.mouseDoubleClick (makeEvent (map, area.getCentre(), {}, 2));
        check (std::abs (valueOf (processor, params::stepId (1).toRawUTF8()) - 100.0f) < 0.01f, "double-click resets it to full");

        // A right-click is the manual's entry: no step moves, and no gesture opens (so no undo step).
        GestureRecorder right;
        processor.getState().getParameter (params::stepId (1))->addListener (&right);
        const auto rightButton = juce::ModifierKeys (juce::ModifierKeys::rightButtonModifier);
        const auto low = juce::Point<float> (area.getCentreX(), area.getBottom() - 1.0f);
        map.mouseDown (makeEvent (map, low, rightButton));
        map.mouseDrag (makeEvent (map, low, rightButton, 1, true));
        map.mouseUp (makeEvent (map, low, {}, 1, true));
        map.mouseDoubleClick (makeEvent (map, low, rightButton, 2));
        processor.getState().getParameter (params::stepId (1))->removeListener (&right);
        check (std::abs (valueOf (processor, params::stepId (1).toRawUTF8()) - 100.0f) < 0.01f && right.begins == 0,
               "a right-click on the echo map changes no step");

        checkOnePointer (map, *processor.getState().getParameter (params::stepId (1)), area.getCentre(), { 0.0f, 4.0f }, "Echo map's step");
        setParam (processor, params::mode, 0.0f);
        frames (*editor, 1);
    }

    // The deck's Circuit text per machine and choice, for the studio to agree with.
    std::map<std::pair<int, int>, juce::String> deckCircuitTexts;

    std::printf ("Advanced drawer\n");
    {
        const auto closedHeight = editor->getHeight();
        panel.setAdvancedOpen (true);
        frames (*editor, 2);
        check (panel.getDrawer().isVisible() && panel.isAdvancedOpen(), "ADVANCED opens the deck");
        check (editor->getHeight() == juce::roundToInt ((ui::metrics::baseHeight + ui::layout::deckHeight) * editor->getScale()),
               "the window grows by the deck");
        check (panel.getDrawer().getY() >= ui::metrics::baseHeight, "the deck sits below the panel");
        for (const auto* id : { params::groove, params::feel, params::width, params::crossFeed, params::panRule, params::wobbleRate,
                                params::wobbleShape, params::noise, params::duckAmount, params::duckThreshold, params::duckRelease,
                                params::bpm, params::holdMode })
            if (panel.getDrawer().findKnob (id) == nullptr)
                check (false, (juce::String ("deck knob for ") + id).toRawUTF8());
        check (panel.getDrawer().findKey (params::trails) != nullptr, "Trails key exists");
        check (panel.getDrawer().findKnob (params::driveCircuit) != nullptr, "deck knob for Circuit");
        setParam (processor, params::groove, 66.0f);
        frames (*editor, 1);
        check (panel.getDrawer().getValueTextFor (params::groove) == "66 %", "deck values follow the parameters");

        {
            // A deck knob's bubble lands over its printed value, though the bubble belongs to the panel.
            auto* knob = panel.getDrawer().findKnob (params::groove);
            const juce::Component* bubble = nullptr;
            for (auto* c : panel.getChildren())
                if (dynamic_cast<myzel::ui::ValueBubble*> (c) != nullptr)
                    bubble = c;
            knob->setHoverForSnapshot (true);
            const auto expected = panel.getLocalPoint (knob->getParentComponent(), knob->getLegendAnchor());
            check (bubble != nullptr && bubble->isVisible()
                       && bubble->getBounds().toFloat().getCentre().getDistanceFrom (expected) < 1.0f
                       && panel.getDrawer().getBounds().contains (bubble->getBounds()),
                   "a deck knob's value bubble sits over its value");
            knob->setHoverForSnapshot (false);
        }

        processor.getMeters().hostHasTempo.store (true);
        processor.getMeters().bpm.store (97.0);
        frames (*editor, 1);
        check (! panel.getDrawer().findKnob (params::bpm)->isEnabled(), "BPM is greyed out while the host gives the tempo");
        processor.getMeters().hostHasTempo.store (false);
        processor.getMeters().bpm.store (120.0);
        frames (*editor, 1);

        // Every title and value, with each knob at its ends, middle and every step, alone and all
        // together, is drawn whole and at least 4 px from its neighbour's (66 px cells).
        {
            auto& drawer = panel.getDrawer();
            const std::vector<const char*> ids { params::groove, params::feel, params::width, params::crossFeed, params::panRule,
                                                 params::wobbleRate, params::wobbleShape, params::noise, params::driveCircuit,
                                                 params::duckAmount, params::duckThreshold, params::duckRelease, params::bpm, params::holdMode };
            juce::StringArray crowded;
            const auto look = [&]
            {
                frames (*editor, 1);
                for (const auto& t : drawer.crowdedTexts (4.0f))
                    crowded.addIfNotAlreadyThere (t);
            };
            std::vector<float> before;
            for (const auto* id : ids)
                before.push_back (processor.getState().getParameter (id)->getValue());
            const auto restore = [&]
            {
                for (size_t i = 0; i < ids.size(); ++i)
                    processor.getState().getParameter (ids[i])->setValueNotifyingHost (before[i]);
            };

            const auto syncBefore = valueOf (processor, params::sync);

            // Synced and free (Feel prints a note fraction or milliseconds).
            for (const auto sync : { 1.0f, 0.0f })
            {
                setParam (processor, params::sync, sync);
                for (size_t i = 0; i < ids.size(); ++i)
                {
                    auto* p = processor.getState().getParameter (ids[i]);
                    const auto steps = drawer.findKnob (ids[i])->getStyle().steps;
                    const auto n = steps > 1 ? steps - 1 : 2;
                    for (int k = 0; k <= n; ++k)
                    {
                        p->setValueNotifyingHost ((float) k / (float) n);
                        look();
                    }
                    p->setValueNotifyingHost (before[i]);
                }
                for (const auto v : { 0.0f, 0.5f, 1.0f })
                {
                    for (const auto* id : ids)
                        processor.getState().getParameter (id)->setValueNotifyingHost (v);
                    look();
                }
                restore();
            }
            setParam (processor, params::sync, syncBefore);
            for (int m = 0; m < numMachines; ++m)
            {
                setParam (processor, params::machine, (float) m);
                look();
            }
            processor.getMeters().hostHasTempo.store (true);
            processor.getMeters().bpm.store (999.0);
            look();
            processor.getMeters().hostHasTempo.store (false);
            processor.getMeters().bpm.store (120.0);
            setParam (processor, params::machine, (float) (int) Machine::reel);
            frames (*editor, 1);
            for (const auto& t : crowded)
                std::printf ("  crowded: %s\n", t.toRawUTF8());
            check (crowded.isEmpty(), "every deck title and value is drawn whole, 4 px or more from its neighbour's");
        }

        std::printf ("Circuit\n");
        {
            auto& drawer = panel.getDrawer();
            auto* circuit = drawer.findKnob (params::driveCircuit);
            check (circuit->getStyle().steps == dsp::drive::numCircuits + 1, "Circuit is a four-position switch");
            const auto text = [&] { return drawer.getValueTextFor (params::driveCircuit); };
            const auto dimmedValue = [&] { return drawer.isValueDimmed (params::driveCircuit); };
            const auto dimmedKnob = [&] { return circuit->getAlpha() < 0.99f; };

            setParam (processor, params::drive, 5.0f);
            auto byMachine = true, chosen = true;
            for (int i = 0; i < numMachines; ++i)
            {
                const auto m = static_cast<Machine> (i);
                setParam (processor, params::machine, (float) i);
                for (int c = 0; c <= dsp::drive::numCircuits; ++c)
                {
                    setParam (processor, params::driveCircuit, (float) c);
                    frames (*editor, 1);
                    deckCircuitTexts[{ i, c }] = text();
                    if (c == 0)
                        byMachine = byMachine && text() == dsp::drive::circuitLabel (dsp::drive::circuitFor (m)) && dimmedValue() && ! dimmedKnob();
                    else
                        chosen = chosen && text() == dsp::drive::circuitLabel (static_cast<dsp::drive::Circuit> (c - 1)) && ! dimmedValue()
                                 && ! dimmedKnob();
                }
            }
            check (byMachine, "By machine prints each machine's circuit, in the dimmed value style");
            check (chosen, "a chosen circuit prints itself at full brightness on every machine");
            check (deckCircuitTexts[{ (int) Machine::oilCan, 0 }] == "Valve" && deckCircuitTexts[{ (int) Machine::reel, 0 }] == "Desk"
                       && deckCircuitTexts[{ (int) Machine::bucket, 0 }] == "Class A" && deckCircuitTexts[{ (int) Machine::reel, 2 }] == "Class A",
                   "Oil Can's is Valve, Reel's Desk, Bucket's Class A; Class A chosen on Reel is Class A");

            setParam (processor, params::driveCircuit, 0.0f);
            setParam (processor, params::machine, (float) (int) Machine::oilCan);
            frames (*editor, 1);
            panel.getMachineKey ((int) Machine::bucket).onClick();
            frames (*editor, 1);
            check (text() == "Class A" && circuitTipFor (*circuit, Machine::bucket), "By machine follows a machine key at once: value and tip");
            um.undo();
            frames (*editor, 1);
            check (text() == "Valve" && circuitTipFor (*circuit, Machine::oilCan), "and undo");
            setParam (processor, params::machine, (float) (int) Machine::reel);
            frames (*editor, 1);
            check (text() == "Desk" && circuitTipFor (*circuit, Machine::reel), "and automation");

            setParam (processor, params::driveCircuit, 3.0f);
            frames (*editor, 1);
            panel.getMachineKey ((int) Machine::bucket).onClick();
            frames (*editor, 1);
            check (roundedValue (processor, params::driveCircuit) == 3 && text() == "Valve" && ! dimmedValue(),
                   "a machine key leaves a chosen circuit as it is");
            check (circuitTipFor (*circuit, Machine::bucket), "while the tip still names the machine's own");

            setParam (processor, params::drive, 0.0f);
            frames (*editor, 1);
            check (dimmedKnob() && dimmedValue() && circuit->isEnabled(), "the whole control dims at Drive 0 and stays editable");
            drag (*circuit, 20.0f);
            frames (*editor, 1);
            check (roundedValue (processor, params::driveCircuit) < 3, "a drag moves it there");
            setParam (processor, params::drive, 0.01f);
            frames (*editor, 1);
            check (! dimmedKnob(), "and undims as soon as Drive moves above 0, by automation");
            setParam (processor, params::drive, 0.0f);
            frames (*editor, 1);
            drag (*panel.findKnob (params::drive), -30.0f);
            frames (*editor, 1);
            check (valueOf (processor, params::drive) > 0.0f && ! dimmedKnob(), "or by Drive's knob");

            check (tipOf (*panel.findKnob (params::drive)) == ui::tips::drive().withGesture (myzel::ui::Tip::Gesture::advanced, ui::tips::circuitHint)
                       && panel.findKnob (params::drive)->getTooltip().contains ("Choose the circuit under Advanced."),
                   "Drive's tip points to Circuit under Advanced");

            setParam (processor, params::drive, 0.0f);
            setParam (processor, params::driveCircuit, 0.0f);
            setParam (processor, params::machine, (float) (int) Machine::reel);
            frames (*editor, 1);
            um.clearUndoHistory();
        }

        panel.setAdvancedOpen (false);
        frames (*editor, 2);
        check (! panel.getDrawer().isVisible() && editor->getHeight() == closedHeight, "closing shrinks the window back");
        panel.getAdvancedTab().onClick();
        frames (*editor, 2);
        check (panel.isAdvancedOpen(), "the ADVANCED tab opens it");
        panel.getAdvancedTab().onClick();
        frames (*editor, 2);
        check (! panel.isAdvancedOpen(), "and closes it");
    }

    std::printf ("Bypass\n");
    {
        setParam (processor, params::bypass, 1.0f);
        frames (*editor, 1);
        check (panel.getEchoMap().getShape().bypassed && editor->getHeader().getBypassButton().isLit(), "Bypass shows on the echo map");
        setParam (processor, params::bypass, 0.0f);
        frames (*editor, 1);
        check (! panel.getEchoMap().getShape().bypassed, "and goes away");
    }

    std::printf ("Undo\n");
    {
        um.clearUndoHistory();
        const auto before = valueOf (processor, params::drive);
        panel.findKnob (params::drive)->setNormalisedValueAsGesture (0.9f);
        check (um.canUndo(), "edit is undoable");
        um.undo();
        check (std::abs (valueOf (processor, params::drive) - before) < 0.05f, "undo restores the value");
        um.clearUndoHistory();
        panel.getHoldKey().onClick();
        panel.getHoldKey().onClick();
        check (! um.canUndo(), "Hold is not recorded");
    }

    std::printf ("Factory presets and A/B restart the engine\n");
    {
        auto& presets = panel.getPresets();
        check (presets.getEntries().size() >= 38, "about 40 factory presets");
        int index = -1;
        for (size_t i = 0; i < presets.getEntries().size(); ++i)
            if (presets.getEntries()[i].name == "Three Heads")
                index = (int) i;
        auto generation = processor.readSettings().presetGeneration;
        presets.load (index);
        check (roundedValue (processor, params::machine) == (int) Machine::loop, "loading a preset sets the parameters");
        frames (*editor, 1);
        check (namesLegend (*panel.findKnob (params::paramA), "HEADS") && namesLegend (*panel.findKnob (params::paramB), "WEAR"),
               "and the A/B tooltips follow the preset's machine");
        auto* circuit = panel.getDrawer().findKnob (params::driveCircuit);
        check (circuitTipFor (*circuit, Machine::loop), "and the deck's Circuit tip names Loop's circuit");
        check (processor.readSettings().presetGeneration != generation, "loading a preset starts a fresh engine (trails)");
        auto& ab = panel.getAb();
        ab.selectSlot (1);
        setParam (processor, params::feedback, 70.0f);
        setParam (processor, params::machine, (float) (int) Machine::oilCan);
        generation = processor.readSettings().presetGeneration;
        ab.selectSlot (0);
        check (processor.readSettings().presetGeneration != generation, "switching A/B starts a fresh engine (trails)");
        frames (*editor, 1);
        const auto tipOnA = roundedValue (processor, params::machine) == (int) Machine::loop && circuitTipFor (*circuit, Machine::loop);
        ab.selectSlot (1);
        frames (*editor, 1);
        const auto tipOnB = roundedValue (processor, params::machine) == (int) Machine::oilCan && circuitTipFor (*circuit, Machine::oilCan);
        ab.selectSlot (0);
        check (tipOnA && tipOnB, "A/B brings back each slot's machine, and the deck's Circuit tip names its circuit");
        presets.load (0);
        frames (*editor, 1);
    }

    std::printf ("Keys\n");
    {
        auto keyArea = [] (ui::LampButton& k) { return k.getBounds().reduced ((int) ui::LampButton::margin); };

        // Lamp (rim included) and label caps centred as a group, the lamp on whole pixels.
        auto checkPlacement = [&] (ui::LampButton& k, const char* name)
        {
            for (const auto scale : { 1.0f, 2.0f })
            {
                const auto rows = brightRows (k, scale);
                const auto at = juce::String (name) + (scale > 1.5f ? " at 200 %: " : " at 100 %: ");

                check (rows.size() == 2, (at + "a lamp and a label").toRawUTF8());

                if (rows.size() != 2)
                    continue;

                const auto lamp = rows[0], caps = rows[1];
                const auto above = lamp.getStart() - 1.0f, below = (float) keyArea (k).getHeight() - caps.getEnd();
                check (std::abs (lamp.getLength() - 9.0f) < 0.01f && std::abs (lamp.getStart() - std::round (lamp.getStart())) < 0.01f,
                       (at + "the lamp is 9 whole pixels").toRawUTF8());
                check (std::abs (above - below) <= 0.5f, (at + "lamp and caps centred on the key").toRawUTF8());
                check (caps.getStart() - lamp.getEnd() >= 7.0f && caps.getStart() - lamp.getEnd() <= 8.0f,
                       (at + "7-8 px between the lamp and the caps").toRawUTF8());
            }
        };

        checkPlacement (panel.getDuckKey(), "DUCK");
        checkPlacement (panel.getWetKey(), "WET");

        check (keyArea (panel.getDuckKey()).getWidth() == 58 && keyArea (panel.getDuckKey()).getHeight() == 48
                   && keyArea (panel.getWetKey()).getWidth() == 58 && keyArea (panel.getWetKey()).getHeight() == 48,
               "DUCK and WET are 58 x 48, Cerulean's keys");

        const auto sync = brightRows (panel.getSyncKey(), 1.0f);
        check (! sync.empty() && std::abs (sync[0].getStart() + sync[0].getEnd() - 18.0f) < 0.01f,
               "the 32 px time keys keep the height-following layout (lamp at 9)");
        check (sync.size() == 2 && sync[1].getStart() - sync[0].getEnd() >= 5.0f && sync[1].getEnd() <= 28.0f,
               "a time key's label sits 5 px clear of its lamp, inside the key");

        const auto tap = brightRows (panel.getTapKey(), 1.0f);
        check (tap.size() == 2 && sync.size() == 2 && tap[1] == sync[1], "TAP's label lines up with SYNC's");
        const auto clear = brightRows (panel.getClearKey(), 1.0f);
        check (clear.size() == 2 && clear[1].getStart() - clear[0].getEnd() >= 3.0f && clear[1].getEnd() <= 24.0f,
               "CLEAR's label sits clear of its bar, inside the 26 px key");

        auto* feedback = panel.findKnob (params::feedback);
        const auto well = ui::layout::clearKey().expanded (ui::layout::clearWellInset);
        check (feedback != nullptr && juce::exactlyEqual (ui::layout::clearKey().getCentreX(), ui::layout::col0),
               "CLEAR is centred under Feedback");
        check (feedback != nullptr && ! panel.getClearKey().getHitBounds().intersects (feedback->getHitBounds())
                   && well.getY() >= feedback->getLegendAnchor().y + 6.0f && well.getBottom() <= 296.0f - 4.0f,
               "CLEAR takes no mouse from Feedback; its well sits between the FEEDBACK legend and the groove");

        panel.setAdvancedOpen (true);
        auto* trails = panel.getDrawer().findKey (params::trails);
        const auto deck = trails != nullptr ? brightRows (*trails, 1.0f) : std::vector<juce::Range<float>> {};
        check (deck.size() == 2 && deck[1].getStart() - deck[0].getEnd() >= 5.0f && deck[1].getEnd() <= 24.0f,
               "a deck key's label sits 5 px clear of its lamp, inside the key");
        panel.setAdvancedOpen (false);

        const auto machine = brightRows (panel.getMachineKey (0), 1.0f);
        check (! machine.empty() && std::abs ((machine[0].getStart() + machine[0].getEnd()) * 0.5f - 44.0f * 0.27f) < 1.0f,
               "the 44 px machine keys keep the height-following layout (bar at 27 %)");
    }

    std::printf ("Duck reduction strip\n");
    {
        auto& strip = panel.getDuckStrip();
        const auto fill = ui::Theme::extras().reduction;
        const auto window = strip.getSlot();
        auto setReduction = [&] (float db) { processor.getMeters().duckGain.store (juce::Decibels::decibelsToGain (-db)); };
        auto reduce = [&] (float db)
        {
            setReduction (db);
            frames (*editor, 1);
        };

        setParam (processor, params::duck, 1.0f);
        reduce (0.0f);
        const auto idle = stripPixels (strip, fill, 1.0f);
        check (strip.isActive() && idle.litStart < 0.0f && ! idle.litOutside, "Duck on, nothing ducked: the strip is empty");

        for (const auto scale : { 0.75f, 1.0f, 2.0f })
        {
            const auto at = juce::String (scale < 0.9f ? "at 75 %: " : scale > 1.5f ? "at 200 %: " : "at 100 %: ");
            const auto tolerance = 1.0f / scale + 0.01f;

            reduce (6.0f);
            const auto part = stripPixels (strip, fill, scale);
            check (std::abs (part.litLength - window.getHeight() * 6.0f / 24.0f) <= tolerance && std::abs (part.litStart) <= tolerance
                       && ! part.litOutside,
                   (at + "6 dB lights the window's top quarter").toRawUTF8());

            reduce (24.0f);
            const auto full = stripPixels (strip, fill, scale);
            check (std::abs (full.litLength - window.getHeight()) <= tolerance && ! full.litOutside, (at + "24 dB, the scale's end, fills it").toRawUTF8());
        }

        reduce (30.0f);
        check (std::abs (strip.getLitLength() - window.getHeight()) < 0.01f, "past the scale's end it stays full");

        reduce (6.0f);
        check (std::abs (strip.getReductionDb() - ui::StudioMeters::reductionDbForGain (processor.getMeters().duckGain.load())) < 1.0e-5f,
               "it shows the studio DUCK meter's value");

        // The pixel steps at 100 %: painted there last, the strip quantises at that scale (6 dB = 10 px).
        juce::ignoreUnused (stripPixels (strip, fill, 1.0f));
        frames (*editor, 1);
        check (! strip.tick (true) && ! strip.tick (true), "no repaint while the reduction holds");
        setReduction (6.2f);
        check (! strip.tick (true), "at 100 %: no repaint for a change under a pixel (10.3 px)");
        setReduction (7.0f);
        check (strip.tick (true), "at 100 %: a repaint once it moves a pixel (11.7 px)");

        // On screen, counting real paints: idle frames paint nothing.
        {
            auto* mm = juce::MessageManager::getInstance();
            auto pump = [&] (int n)
            {
                for (int i = 0; i < n; ++i)
                {
                    frames (*editor, 1);
                    mm->runDispatchLoopUntil (5);
                }
            };
            auto idlePaints = [&]
            {
                pump (10);
                const auto before = strip.getPaintCount();
                pump (30);
                return strip.getPaintCount() - before;
            };

            editor->addToDesktop (0);
            editor->setVisible (true);

            reduce (0.0f);
            check (idlePaints() == 0, "on screen, Duck on, nothing ducked: 30 frames paint the strip 0 times");

            const auto beforeMove = strip.getPaintCount();
            setReduction (6.0f);
            pump (5);
            check (strip.getPaintCount() > beforeMove, "on screen, a new reduction paints the strip");
            check (idlePaints() == 0, "on screen, a held reduction: 30 frames paint the strip 0 times");

            const auto beforeOff = strip.getPaintCount();
            setParam (processor, params::duck, 0.0f);
            pump (5);
            check (strip.getPaintCount() > beforeOff, "on screen, Duck off paints the strip dimmed");
            check (idlePaints() == 0, "on screen, Duck off: 30 frames paint the strip 0 times");

            editor->removeFromDesktop();
        }

        reduce (0.0f);
        setParam (processor, params::duck, 1.0f);
        frames (*editor, 1);
        const auto unlitOn = stripPixels (strip, fill, 1.0f);
        reduce (6.0f);
        setParam (processor, params::duck, 0.0f);
        frames (*editor, 1);
        const auto off = stripPixels (strip, fill, 1.0f);
        check (! strip.isActive() && off.litStart < 0.0f && ! off.litOutside, "Duck off: unlit, whatever the meter holds");
        check (off.windowLuma > unlitOn.windowLuma + 4.0f, "Duck off: the window is dimmed");
        check (! strip.tick (false) && ! strip.tick (false), "Duck off: no repaints");

        // 75 -> 200 %: the window repaints at the new scale, and the strip's next tick repaints it at its pixels there.
        setParam (processor, params::duck, 1.0f);
        reduce (9.0f);
        editor->setScale (0.75f);
        juce::ignoreUnused (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f));
        frames (*editor, 1);
        check (! strip.tick (true), "at 75 %: settled");
        editor->setScale (2.0f);
        juce::ignoreUnused (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f));
        check (strip.tick (true), "75 -> 200 %: the first tick after the change repaints");
        const auto big = stripPixels (strip, fill, 2.0f);
        check (std::abs (big.litLength - window.getHeight() * 9.0f / 24.0f) <= 0.51f && ! big.litOutside, "75 -> 200 %: it draws 9 dB's length");
        editor->setScale (1.0f);
        juce::ignoreUnused (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f));
        frames (*editor, 1);

        const auto bounds = strip.getBounds();
        auto takesClicks = true, childrenTakeClicks = true;
        strip.getInterceptsMouseClicks (takesClicks, childrenTakeClicks);
        check (! takesClicks && ! strip.getWantsKeyboardFocus(), "the strip takes no mouse and no focus");
        check (! bounds.intersects (panel.getDuckKey().getHitBounds()) && ! bounds.intersects (panel.getWetKey().getBounds()),
               "clear of DUCK's hit area and of WET");
        check (! bounds.toFloat().intersects (ui::layout::duckKey().expanded (8.0f + 2.0f)) && ! bounds.toFloat().intersects (ui::layout::wetKey().expanded (8.0f + 2.0f)),
               "clear of the wells' edges");

        const auto lock = panel.getMixLockPlacement();
        check (lock.has_value() && ! bounds.intersects (lock->hitArea), "clear of the padlock's hit area");

        for (const auto* id : { params::mix, params::output })
        {
            auto* knob = panel.findKnob (id);
            const auto legend = knob != nullptr ? juce::Rectangle<float> (96.0f, 16.0f).withCentre (knob->getLegendAnchor()) : juce::Rectangle<float>();
            check (knob != nullptr && ! bounds.toFloat().intersects (legend), "clear of the MIX and OUTPUT legends");
        }

        setParam (processor, params::duck, 0.0f);
        processor.getMeters().duckGain.store (1.0f);
        frames (*editor, 1);
    }

    std::printf ("Scale\n");
    {
        editor->setScale (1.5f);
        check (editor->getWidth() == juce::roundToInt (ui::metrics::baseWidth * 1.5f)
               && editor->getHeight() == juce::roundToInt (ui::metrics::baseHeight * 1.5f), "150 % size");
        editor->setScale (5.0f);
        check (editor->getWidth() == 2 * ui::metrics::baseWidth, "scale is clamped to 200 %");
        editor->setScale (1.0f);
    }

    std::printf ("Character text parsing\n");
    {
        auto textOf = [] (Machine m, bool b, const char* typed)
        {
            const auto pct = params::characterPercentFromText (m, b, typed);
            return pct < 0.0f ? juce::String ("?") : params::characterText (m, b, pct);
        };
        check (textOf (Machine::clean, true, "Reverse") == "Reverse", "Clean reverse by its read-out");
        check (textOf (Machine::clean, true, "off") == "Off", "Clean reverse off by name");
        check (textOf (Machine::clean, true, "40") == "40 %", "Clean reverse by number");
        check (textOf (Machine::rack, false, "12") == "12 bits", "Rack bits by number");
        check (textOf (Machine::bucket, false, "4096") == "4096 stages", "Bucket stages");
        check (textOf (Machine::loop, false, "1+3") == "1+3", "Loop heads by name");
        check (textOf (Machine::reel, false, "7.5 ips") == "7.5 ips", "Reel speed");
        check (textOf (Machine::reel, true, "loud") == "?", "nonsense is rejected");
    }

    std::printf ("Tooltips have sections\n");
    {
        check (tooltipsWithoutSections (*editor).isEmpty(), "panel and deck: every tooltip has sections but the preset arrows, undo and redo");
    }

    std::printf ("Studio view\n");
    {
        editor->setView (ui::ViewMode::studio);
        auto& studio = editor->getStudioPanel();
        frames (*editor, 2);

        for (const auto* id : { params::feedback, params::drive, params::wobble, params::wobbleRate, params::wobbleShape, params::paramA,
                                params::paramB, params::diffuse, params::lowCut, params::highCut, params::width, params::crossFeed,
                                params::panRule, params::steps, params::groove, params::feel, params::noise, params::bpm,
                                params::duckAmount, params::duckThreshold, params::duckRelease, params::mix, params::output })
            if (studio.findSlider (id) == nullptr)
                check (false, (juce::String ("slider for ") + id).toRawUTF8());
        check (true, "every parameter has a control (no hidden drawer)");

        setParam (processor, params::sync, 0.0f);
        frames (*editor, 1);
        for (const auto* id : { params::time, params::timeRight, params::duckRelease })
            check (studio.findSlider (id)->commitText ("0,125 s") && std::abs (valueOf (processor, id) - 125.0f) < 0.5f,
                   (juce::String (id) + ": seconds typed with a decimal comma").toRawUTF8());
        resetParams (processor);
        frames (*editor, 1);

        std::printf ("Studio: Circuit\n");
        {
            auto* circuit = studio.findSlider (params::driveCircuit);
            auto* noise = studio.findSlider (params::noise);
            auto* tempo = studio.findSlider (params::bpm);
            check (circuit != nullptr && circuit->getLabel() == "CIRCUIT" && circuit->getX() == noise->getX()
                       && circuit->getY() > noise->getY() && tempo->getY() > circuit->getBottom()
                       && tempo->getBottom() == studio.findSlider (params::wobbleShape)->getBottom()
                       && (float) tempo->getBottom() <= ui::studio::paramCard (3).getBottom(),
                   "CIRCUIT is the Time card's row under Noise, and Tempo its fifth, as the Loop card's");

            setParam (processor, params::drive, 5.0f);
            auto agree = deckCircuitTexts.size() == (size_t) (numMachines * (dsp::drive::numCircuits + 1));
            auto tipsFollow = true;
            for (int i = 0; i < numMachines; ++i)
            {
                setParam (processor, params::machine, (float) i);
                for (int c = 0; c <= dsp::drive::numCircuits; ++c)
                {
                    setParam (processor, params::driveCircuit, (float) c);
                    frames (*editor, 1);
                    agree = agree && circuit->getValueText() == deckCircuitTexts[{ i, c }];
                }
                tipsFollow = tipsFollow && circuitTipFor (*circuit, static_cast<Machine> (i));
            }
            check (agree, "its value is the deck's on every machine and choice");
            check (tipsFollow, "and its tip names each machine's circuit");
            setParam (processor, params::driveCircuit, 0.0f);
            studio.getMachineRow ((int) Machine::oilCan).onClick();
            frames (*editor, 1);
            check (circuit->getValueText() == "Valve" && circuitTipFor (*circuit, Machine::oilCan), "a machine row: Valve on Oil Can, at once");

            // The name line: the name left, the value right; both Valve, By machine's dimmed.
            const auto nameInk = [&] { return inkOf (*circuit, { 0, 0, circuit->getWidth() * 3 / 5, 18 }); };
            const auto valueInk = [&] { return inkOf (*circuit, { circuit->getWidth() * 3 / 5, 0, circuit->getWidth() * 2 / 5, 18 }); };
            const auto accessibleValue = [&]
            {
                // The live handler needs a native window; create one directly.
                const auto handler = circuit->createAccessibilityHandler();
                return handler->getValueInterface() != nullptr ? handler->getValueInterface()->getCurrentValueAsString() : juce::String();
            };
            const auto byMachineName = nameInk(), byMachineValue = valueInk();
            check (circuit->isValueDimmed() && accessibleValue() == "Valve (by machine)", "By machine: the value dimmed, and named so for screen readers");
            setParam (processor, params::driveCircuit, 3.0f);
            frames (*editor, 1);
            const auto chosenName = nameInk(), chosenValue = valueInk();
            check (! circuit->isValueDimmed() && circuit->getValueText() == "Valve" && accessibleValue() == "Valve",
                   "Valve chosen: the same text at full brightness, for screen readers too");
            if (! (byMachineValue < 0.7 * chosenValue && std::abs (byMachineName - chosenName) < 0.01 * chosenName))
                std::printf ("  ink: name %.1f / %.1f, value %.1f / %.1f\n", byMachineName, chosenName, byMachineValue, chosenValue);
            check (byMachineValue < 0.7 * chosenValue && std::abs (byMachineName - chosenName) < 0.01 * chosenName,
                   "as drawn: By machine dims the value only, as the deck does");

            auto typed = true;
            for (const auto& [text, expected] : { std::pair { "Desk", 1 }, std::pair { "class a", 2 }, std::pair { "CLASSA", 2 },
                                                  std::pair { " valve ", 3 }, std::pair { "By Machine", 0 }, std::pair { "Class A", 2 },
                                                  std::pair { "machine", 0 }, std::pair { "desk", 1 }, std::pair { "VALVE", 3 },
                                                  std::pair { "bymachine", 0 } })
            {
                const auto ok = circuit->commitText (text) && roundedValue (processor, params::driveCircuit) == expected;
                if (! ok)
                    std::printf ("  typed \"%s\": choice %d\n", text, roundedValue (processor, params::driveCircuit));
                typed = typed && ok;
            }
            check (typed, "type each choice by name, any case, spaces optional");
            setParam (processor, params::driveCircuit, 2.0f);
            check (! circuit->commitText ("Fuzz") && ! circuit->commitText ("2") && ! circuit->commitText ("by")
                       && roundedValue (processor, params::driveCircuit) == 2,
                   "anything else is refused and changes nothing");
            setParam (processor, params::driveCircuit, 0.0f);
            frames (*editor, 1);
            um.clearUndoHistory();
            check (circuit->commitText (circuit->getValueText()) && roundedValue (processor, params::driveCircuit) == 0 && ! um.canUndo(),
                   "on By machine, the printed circuit committed unchanged keeps By machine");

            const auto lit = inkOf (*circuit);
            setParam (processor, params::drive, 0.0f);
            frames (*editor, 1);
            const auto idle = inkOf (*circuit);
            setParam (processor, params::drive, 0.01f);
            frames (*editor, 1);
            check (idle < 0.7 * lit && std::abs (inkOf (*circuit) - lit) < 0.01 * lit, "Circuit dims at Drive 0 and undims above it");
            check (tipOf (*studio.findSlider (params::drive)) == ui::tips::driveStudio()
                       && studio.findSlider (params::drive)->getTooltip().contains ("Choose another with Circuit, on the Time card."),
                   "Drive's tip points to Circuit on the Time card");
            setParam (processor, params::drive, 0.0f);
            setParam (processor, params::machine, (float) (int) Machine::reel);
            frames (*editor, 1);
            um.clearUndoHistory();
        }

        auto* time = studio.findSlider (params::note);
        check (time != nullptr && time->getValueText() == "1/8D" && time->getCaption().contains ("ms"),
               "synced Time shows the note, and its length under it");
        check (time != nullptr && time->commitText ("1/4") && roundedValue (processor, params::note) == 13, "type a note value");
        setParam (processor, params::time, 900.0f);
        studio.getSyncKey().setToggleState (false, juce::sendNotificationSync);
        frames (*editor, 1);
        check (valueOf (processor, params::sync) < 0.5f && std::abs (valueOf (processor, params::time) - 500.0f) < 0.01f,
               "SYNC off keeps the note's length: 1/4 at 120 BPM is 500 ms");
        setParam (processor, params::sync, 1.0f);
        setParam (processor, params::time, 900.0f);
        setParam (processor, params::sync, 0.0f);
        frames (*editor, 1);
        check (std::abs (valueOf (processor, params::time) - 900.0f) < 0.01f, "Sync off from the host leaves Time as stored");
        time = studio.findSlider (params::time);
        check (time != nullptr && time->commitText ("0.25 s") && std::abs (valueOf (processor, params::time) - 250.0f) < 0.5f, "type seconds");
        check (time != nullptr && time->commitText ("375 ms") && std::abs (valueOf (processor, params::time) - 375.0f) < 0.5f, "type ms");
        check (time != nullptr && ! time->commitText ("soon"), "nonsense is rejected");
        setParam (processor, params::sync, 1.0f);
        frames (*editor, 1);

        auto rowsInCard = true;
        for (int slot = 0; slot < numMachines; ++slot)
            rowsInCard = rowsInCard && ui::studio::machineCard().reduced (4.0f).contains (ui::studio::machineRow (slot));
        check (rowsInCard, "every machine row sits inside the Machine card");

        studio.getMachineRow ((int) Machine::clean).onClick();
        frames (*editor, 1);
        check (roundedValue (processor, params::machine) == (int) Machine::clean, "clicking Clean selects it");
        auto* b = studio.findSlider (params::paramB);
        check (b != nullptr && b->getLabel().contains ("REVERSE"), "Param B relabels to REVERSE");
        check (b != nullptr && tipOf (*b).title == "Reverse" && b->getTooltip().contains ("plays backwards"), "and its tip says what Reverse does");

        auto rowsSayWhatAMachineIs = true, studioByRow = true, studioByAutomation = true;
        for (int i = 0; i < numMachines; ++i)
        {
            const auto& mi = info (static_cast<Machine> (i));
            rowsSayWhatAMachineIs = rowsSayWhatAMachineIs && titledWithMachine (studio.getMachineRow (i), static_cast<Machine> (i));
            studio.getMachineRow (i).onClick();
            frames (*editor, 1);
            studioByRow = studioByRow && namesLegend (*studio.findSlider (params::paramA), mi.paramA)
                          && namesLegend (*studio.findSlider (params::paramB), mi.paramB);
        }
        for (int i = numMachines - 1; i >= 0; --i)
        {
            const auto& mi = info (static_cast<Machine> (i));
            setParam (processor, params::machine, (float) i);
            frames (*editor, 1);
            studioByAutomation = studioByAutomation && namesLegend (*studio.findSlider (params::paramA), mi.paramA)
                                 && namesLegend (*studio.findSlider (params::paramB), mi.paramB);
        }
        check (rowsSayWhatAMachineIs, "every machine row's tooltip says what a machine is, then names its own");
        auto rowsNameTheirKind = true;
        for (int i = 0; i < numMachines; ++i)
            rowsNameTheirKind = rowsNameTheirKind && namesKind (studio.getMachineRow (i), static_cast<Machine> (i));
        check (rowsNameTheirKind, "and its kind");
        check (studioByRow, "the studio's A/B tooltips name each machine's controls");
        check (studioByAutomation, "and follow a machine change by automation");

        auto sets = false, undoes = false;
        everyPair ([&] (Machine m) { studio.getMachineRow ((int) m).onClick(); }, sets, undoes);
        check (sets, "every machine row, from every other machine: A and B at the new machine's defaults");
        check (undoes, "and one undo restores the machine, A and B together");
        auto arrowsSet = true;
        for (size_t slot = 0; slot + 1 < machineOrder.size(); ++slot)
        {
            const auto upper = machineOrder[slot], lower = machineOrder[slot + 1];
            setOld (upper);
            studio.getMachineRow ((int) upper).keyPressed (juce::KeyPress (juce::KeyPress::downKey));
            arrowsSet = arrowsSet && atDefaults (lower) && undoneTo (upper);
            setOld (lower);
            studio.getMachineRow ((int) lower).keyPressed (juce::KeyPress (juce::KeyPress::upKey));
            arrowsSet = arrowsSet && atDefaults (upper) && undoneTo (lower);
        }
        check (arrowsSet, "and the list's Up/Down keys, one undo step each");
        const auto first = machineOrder.front(), last = machineOrder.back();
        check (writesNothing (first, [&] { studio.getMachineRow ((int) first).onClick(); })
                   && writesNothing (first, [&] { studio.getMachineRow ((int) first).keyPressed (juce::KeyPress (juce::KeyPress::upKey)); })
                   && writesNothing (last, [&] { studio.getMachineRow ((int) last).keyPressed (juce::KeyPress (juce::KeyPress::downKey)); }),
               "the row of the machine in use, or an arrow past either end, writes nothing");

        auto* sa = studio.findSlider (params::paramA);
        auto* sb = studio.findSlider (params::paramB);
        auto studioResets = true;
        for (int i = 0; i < numMachines; ++i)
        {
            setOld (static_cast<Machine> (i));
            studioResets = studioResets
                           && resetsToStart (static_cast<Machine> (i),
                                             [sa] { sa->mouseDoubleClick (makeEvent (*sa, sa->barArea().getCentre(), {}, 2)); },
                                             [sb] { sb->keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)); });
        }
        check (studioResets, "studio: double-click and Delete return A and B to the machine's starting point, one undo step each");
        setOld (Machine::rack);
        sa->keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
        check (near (params::paramA, 100.0f * info (Machine::rack).defaultA), "studio: Delete on a stepped A lands on the key's value, not a snapped one");
        frames (*editor, 1);

        setParam (processor, params::paramA, 50.0f);
        setParam (processor, params::paramB, 100.0f);
        um.clearUndoHistory();
        setParam (processor, params::machine, (float) (int) Machine::clean);
        frames (*editor, 1);
        check (juce::exactlyEqual (studio.getGraph().getShape().reverse, 1.0f), "the studio's graph follows Clean's Reverse");
        setParam (processor, params::paramB, 50.0f);
        frames (*editor, 1);

        auto* width = studio.findSlider (params::width);
        auto* right = studio.findSlider (params::noteRight);
        auto* steps = studio.findSlider (params::steps);
        check (width != nullptr && width->getTooltip() == ui::PanelController::modeAmountTip (Mode::single).toPlainText()
                   && right != nullptr && right->getTooltip() == ui::PanelController::modeAmountTip (Mode::dual).toPlainText()
                   && steps != nullptr && steps->getTooltip() == ui::PanelController::modeAmountTip (Mode::pattern).toPlainText(),
               "Width, Right and Steps share the mode knob's tooltips");
        check (studio.getModeRow ((int) Mode::dual).getTooltip().contains ("Time sets the left one and Right the right one"),
               "the Dual row says which time is which");
        check (studio.findSlider (params::note)->getTooltip().startsWith (ui::tips::time), "in Single, Time's tooltip is the time between echoes");
        setParam (processor, params::mode, (float) (int) Mode::dual);
        frames (*editor, 1);
        check (studio.findSlider (params::note)->getTooltip().contains ("The left echo's time"), "in Dual, Time's tooltip says it is the left echo's");
        setParam (processor, params::mode, (float) (int) Mode::pattern);
        frames (*editor, 1);
        check (studio.findSlider (params::note)->getTooltip().contains ("The length of the pattern"), "in Pattern, the pattern's length");
        setParam (processor, params::mode, 0.0f);
        frames (*editor, 1);

        auto& presets = editor->getController().getPresets();
        for (size_t i = 0; i < presets.getEntries().size(); ++i)
            if (presets.getEntries()[i].name == "Three Heads")
                presets.load ((int) i);
        frames (*editor, 1);
        check (roundedValue (processor, params::machine) == (int) Machine::loop
                   && namesLegend (*studio.findSlider (params::paramA), "HEADS")
                   && namesLegend (*studio.findSlider (params::paramB), "WEAR"),
               "a preset's machine changes the studio's A/B tooltips too");
        check (studio.findSlider (params::driveCircuit)->getValueText() == "Class A" && circuitTipFor (*studio.findSlider (params::driveCircuit), Machine::loop),
               "and Circuit's value and tip");
        presets.load (0);
        setParam (processor, params::machine, (float) (int) Machine::clean);
        frames (*editor, 1);
        check (b != nullptr && b->commitText ("reverse") && b->getValueText() == "Reverse", "type Reverse by name");
        studio.getModeRow ((int) Mode::pattern).onClick();
        frames (*editor, 1);
        check (roundedValue (processor, params::mode) == (int) Mode::pattern && studio.getGraph().getShape().plan.mode == Mode::pattern,
               "the mode list sets Pattern, and the graph follows");
        {
            auto& graph = studio.getGraph();
            const auto step = graph.stepArea (1).getCentre();
            checkOnePointer (graph, *processor.getState().getParameter (params::stepId (1)), step, { 0.0f, 4.0f }, "Studio graph's step");
        }

        {
            auto& chip = studio.getClearKey();
            check (tipOf (chip) == ui::tips::clear() && chip.getTitle() == "Clear", "studio: CLEAR has its tip and title");
            auto* feedbackRow = studio.findSlider (params::feedback);
            const auto loopCard = ui::studio::paramCard (0);
            check (feedbackRow != nullptr && loopCard.contains (chip.getBounds().toFloat())
                       && chip.getBottom() <= feedbackRow->getY() && ! chip.getBounds().intersects (feedbackRow->getBounds()),
                   "studio: CLEAR sits in the LOOP card's title, over Feedback");
            um.clearUndoHistory();
            const auto before = processor.clearPresses();
            const auto c = chip.getLocalBounds().toFloat().getCentre();
            static_cast<juce::Component&> (chip).mouseDown (makeEvent (chip, c, juce::ModifierKeys::leftButtonModifier));
            chip.createComponentSnapshot (chip.getLocalBounds());
            check (valueOf (processor, params::clear) > 0.5f && chip.getToggleState() && processor.clearPresses() == before + 1,
                   "studio: CLEAR clears once and is lit while pressed");
            static_cast<juce::Component&> (chip).mouseUp (makeEvent (chip, c, {}));
            check (valueOf (processor, params::clear) < 0.5f && ! chip.getToggleState() && processor.clearPresses() == before + 1,
                   "studio: released on mouse up");
            chip.onClick();
            check (processor.clearPresses() == before + 2 && valueOf (processor, params::clear) < 0.5f, "studio: a keyboard click clears");
            check (! um.canUndo(), "studio: Clear is not recorded");
        }

        auto& key = studio.getHoldBlock();
        key.onClick();
        check (valueOf (processor, params::hold) > 0.5f, "HOLD holds");
        key.onClick();
        check (valueOf (processor, params::hold) < 0.5f, "and releases");

        um.clearUndoHistory();
        const auto mixValue = valueOf (processor, params::diffuse);
        studio.findSlider (params::diffuse)->setNormalisedValueAsGesture (0.9f);
        check (um.canUndo(), "studio edits are undoable");
        um.undo();
        check (std::abs (valueOf (processor, params::diffuse) - mixValue) < 0.05f, "undo restores the value");

        setParam (processor, params::holdMode, 1.0f);
        frames (*editor, 1);
        check (tipOf (studio.getHoldBlock()) == ui::tips::holdMomentary(), "studio: HOLD's tip follows Hold Mode Momentary");
        setParam (processor, params::holdMode, 0.0f);
        frames (*editor, 1);
        check (tipOf (studio.getHoldBlock()) == ui::tips::hold(), "and Latch");

        check (tooltipsWithoutSections (*editor).isEmpty(), "studio: every tooltip has sections but the preset arrows, undo and redo");

        setParam (processor, params::mode, 0.0f);
        setParam (processor, params::machine, (float) (int) Machine::reel);
        editor->setView (ui::ViewMode::panel);
        check (editor->getViewMode() == ui::ViewMode::panel, "and back to the panel");
    }

    runEditorChecks (processor, *editor, scratch, { .pluginName = "Mulberry", .parameter = params::feedback,
                                                    .lockableIds = ui::presetFormat().lockableIds,
                                                    .setDeckOpen = [&editor] (bool open) { editor->getMainPanel().setAdvancedOpen (open); } });
    checkManualSection();
    editor.reset();
    checkGoneMidDrag (processor);

    std::printf ("%s: %d failure(s)\n", failures == 0 ? "PASSED" : "FAILED", failures);
    return failures;
}
