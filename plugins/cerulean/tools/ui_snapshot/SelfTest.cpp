#include "SelfTest.h"

#include "common/testing/EditorSelfTest.h"
#include "common/ui/StudioMeters.h"

#include "ui/Theme.h"

#include "dsp/AlgorithmInfo.h"
#include "plugin/PluginProcessor.h"
#include "ui/CeruleanEditor.h"
#include "ui/FactoryPresets.h"
#include "ui/Texts.h"
#include "ui/UiState.h"

namespace
{
using namespace myzel::testing;
using namespace cerulean;

void frames (CeruleanEditor& editor, int n)
{
    static double t = 0.0;

    for (int i = 0; i < n; ++i)
        editor.animateFrame (t += 1.0 / 60.0);
}

using myzel::ui::Tip;
using myzel::ui::tipOf;
namespace tips = ui::tips;

juce::String tooltipOf (juce::Component& c) { return dynamic_cast<juce::TooltipClient&> (c).getTooltip(); }

// A character control's tip is titled with its legend on that algorithm and tagged with the algorithm; its tooltip is that tip's plain text.
bool namesLegend (juce::Component& c, Algorithm a, bool isParamB)
{
    const auto tip = tipOf (c);
    return tip.title.toUpperCase() == ui::PanelController::characterLegend (a, isParamB)
           && tip.tag == juce::String (info (a).name) + " algorithm" && tip.description.isNotEmpty()
           && tooltipOf (c) == tip.toPlainText();
}

// An algorithm's tip is titled with it and tagged Algorithm, and says what it sounds like and what it is good for, in the plain tooltip too.
bool describesAlgorithm (juce::Component& c, Algorithm a)
{
    const auto tip = tipOf (c);
    const auto plain = tooltipOf (c);
    return tip.title == info (a).name && tip.tag == tips::algorithmTag && tip.description.isNotEmpty() && ! tip.goodFor.isEmpty()
           && plain == tip.toPlainText() && plain.startsWith ("Algorithm. ") && plain.contains (tip.description) && plain.contains ("Good for ");
}

// A toggle's tip carries an On/Off tag that follows the key; the plain tooltip leaves the state to the button.
bool tagFollowsToggle (juce::Button& b)
{
    const auto was = b.getToggleState();
    auto shownTag = [&b] (bool on)
    {
        b.setToggleState (on, juce::dontSendNotification);
        return Tip::fromMarkup (myzel::ui::TipWindow::textFor (b, b.getTooltip())).tagText();
    };
    const auto tip = tipOf (b);
    const auto ok = tip.state == Tip::State::button && shownTag (true) == "On" && shownTag (false) == "Off"
                    && b.getTooltip() == tip.withState (Tip::State::none).toPlainText();
    b.setToggleState (was, juce::dontSendNotification);
    return ok;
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


// Shift in mid-drag moves nothing by itself, and past the range's end a handle moves as soon as the pointer turns back.
void checkShiftMidDrag (CeruleanProcessor& p, CeruleanEditor& editor, const char* id, juce::Point<float> from)
{
    auto& graph = editor.getStudioPanel().getTail();
    const juce::ModifierKeys shift (juce::ModifierKeys::shiftModifier);
    const auto to = [&] (float dx, juce::ModifierKeys mods)
    {
        graph.mouseDrag (makeEvent (graph, from.translated (dx, 0.0f), mods, 1, true));
        frames (editor, 1);
        return valueOf (p, id);
    };
    const auto say = [id] (bool ok, const juce::String& what) { check (ok, ("tail graph, " + juce::String (id) + ": " + what).toRawUTF8()); };

    graph.mouseDown (makeEvent (graph, from, {}));
    const auto plain = to (20.0f, {}), pressed = to (20.0f, shift), fine = to (60.0f, shift), let = to (60.0f, {}), on = to (70.0f, {});
    say (juce::exactlyEqual (pressed, plain) && juce::exactlyEqual (let, fine),
         "pressing Shift in mid-drag and letting go move nothing (" + juce::String (plain, 3) + " to " + juce::String (pressed, 3) + ", " + juce::String (fine, 3)
             + " to " + juce::String (let, 3) + ")");
    say (fine > plain && on - let > fine - plain, "with it the handle moves a tenth as far");

    const auto end = to (-2000.0f, {}), there = to (-2000.0f, shift), back = to (-1940.0f, shift);
    say (juce::exactlyEqual (end, there) && back > end, "Shift pressed past the range's end, it moves as the pointer turns back (" + juce::String (end, 3) + " to " + juce::String (back, 3) + ")");
    graph.mouseUp (makeEvent (graph, from, {}, 1, true));
}

// The studio view closed or switched away from in mid-drag ends the drag's gesture.
void checkGoneMidDrag (CeruleanProcessor& processor)
{
    std::printf ("Tail graph gone in mid-drag\n");
    resetParams (processor);
    auto& decay = *processor.getState().getParameter (params::decay);

    for (const auto switched : { false, true })
    {
        GestureRecorder r;
        decay.addListener (&r);
        {
            CeruleanEditor editor (processor);
            editor.setView (ui::ViewMode::studio);
            frames (editor, 2);
            auto& graph = editor.getStudioPanel().getTail();
            const auto from = *graph.getDecayHandle();
            graph.mouseDown (makeEvent (graph, from, {}));
            graph.mouseDrag (makeEvent (graph, from.translated (10.0f, 0.0f), {}, 1, true));
            if (switched)
                editor.setView (ui::ViewMode::panel);
        }
        decay.removeListener (&r);
        check (r.begins == 1 && r.ends == 1, (juce::String (switched ? "the view switched" : "the editor closed") + " in mid-drag: the gesture ends ("
                                              + juce::String (r.begins) + " begun, " + juce::String (r.ends) + " ended)").toRawUTF8());
    }
    resetParams (processor);
}
}

int runUiSelfTest (const ScratchSession& scratch)
{
    failures = 0;

    CeruleanProcessor processor;
    auto editor = std::make_unique<CeruleanEditor> (processor);
    editor->setVisible (true);
    auto& panel = editor->getMainPanel();

    auto* decay = panel.findKnob (params::decay);
    auto* tone = panel.findKnob (params::tone);
    check (decay != nullptr && tone != nullptr, "knobs exist");

    GestureRecorder rec;
    processor.getState().getParameter (params::decay)->addListener (&rec);

    std::printf ("Knob drag\n");
    {
        auto* p = processor.getState().getParameter (params::decay);
        const auto before = p->getValue();
        drag (*decay, -64.0f);
        const auto after = p->getValue();
        check (after > before + 0.17f && after < before + 0.23f, "64 px up moves Decay by ~0.2 (320 px = full range)");
        check (rec.begins == 1 && rec.ends == 1, "one host gesture for the drag");

        const auto mid = p->getValue();
        drag (*decay, -64.0f, juce::ModifierKeys::shiftModifier);
        const auto fine = p->getValue() - mid;
        check (fine > 0.01f && fine < 0.04f, "Shift-drag is ~8x finer");

        decay->mouseDoubleClick (makeEvent (*decay, decay->getLocalBounds().toFloat().getCentre(), {}, 2));
        check (std::abs (valueOf (processor, params::decay) - 3.0f) < 0.01f, "double-click resets to default (3 s)");

        const auto beforeWheel = valueOf (processor, params::decay);
        juce::MouseWheelDetails wheel { 0.0f, 0.1f, false, false, false };
        decay->mouseWheelMove (makeEvent (*decay, decay->getLocalBounds().toFloat().getCentre(), {}), wheel);
        check (valueOf (processor, params::decay) > beforeWheel, "wheel up raises the value");
    }

    std::printf ("Tone centre detent\n");
    {
        setParam (processor, params::tone, -1.0f);
        drag (*tone, -15.0f);
        check (std::abs (valueOf (processor, params::tone)) < 0.001f, "dragging through centre sticks at Flat");
        check (processor.getState().getParameter (params::tone)->getCurrentValueAsText() == "Flat", "Tone shows 'Flat' at 12 o'clock");
    }

    std::printf ("Accessibility\n");
    {
        auto owned = decay->createAccessibilityHandler();
        auto* handler = owned.get();
        check (handler != nullptr && handler->getRole() == juce::AccessibilityRole::slider, "knob is an accessible slider");

        if (handler != nullptr && handler->getValueInterface() != nullptr)
        {
            handler->getValueInterface()->setValueAsString ("5");
            check (std::abs (valueOf (processor, params::decay) - 5.0f) < 0.01f, "screen reader can type a value");
            check (handler->getValueInterface()->getCurrentValueAsString() == "5.00 s", "value text uses the parameter's formatting");
        }
    }

    std::printf ("Algorithm keys and Param A/B legends\n");
    {
        panel.getAlgorithmKey (5).onClick();
        frames (*editor, 2);
        check (juce::roundToInt (valueOf (processor, params::algorithm)) == 5, "clicking HALO selects Halo");
        check (panel.getAlgorithmKey (5).getToggleState() && ! panel.getAlgorithmKey (1).getToggleState(), "only the selected key is lit");

        auto* a = panel.findKnob (params::paramA);
        check (a != nullptr && a->getStyle().title == "INTERVAL", "Param A relabels to INTERVAL");
        check (a != nullptr && tipOf (*a).title == "Interval" && tipOf (*panel.findKnob (params::paramB)).title == "Amount",
               "Param A and B tips say what they do on Halo");
        check (a != nullptr && a->getTooltip().startsWith ("Halo algorithm. How far the shimmer is pitched"), "and their tooltips name it in plain sentences");

        auto keysDescribe = true, byKey = true, byAutomation = true;
        for (int i = 0; i < numAlgorithms; ++i)
        {
            const auto alg = static_cast<Algorithm> (i);
            keysDescribe = keysDescribe && describesAlgorithm (panel.getAlgorithmKey (i), alg);
            panel.getAlgorithmKey (i).onClick();
            frames (*editor, 1);
            byKey = byKey && namesLegend (*panel.findKnob (params::paramA), alg, false) && namesLegend (*panel.findKnob (params::paramB), alg, true);
        }
        for (int i = numAlgorithms - 1; i >= 0; --i)
        {
            const auto alg = static_cast<Algorithm> (i);
            setParam (processor, params::algorithm, (float) i);
            frames (*editor, 1);
            byAutomation = byAutomation && namesLegend (*panel.findKnob (params::paramA), alg, false)
                           && namesLegend (*panel.findKnob (params::paramB), alg, true);
        }
        check (keysDescribe, "every algorithm key's tip is titled with it, tagged Algorithm, and says how it sounds and what it is good for");
        check (byKey, "Param A/B's tips are titled with each algorithm's legends and tagged with it, by key");
        check (byAutomation, "and by automation");

        setParam (processor, params::algorithm, (float) (int) Algorithm::room);
        frames (*editor, 1);
        check (panel.findKnob (params::paramA)->getTooltip().contains ("Catches at Even, double-click to reset."),
               "Room's Early/Late says where it catches");
        auto& um = processor.getUndoManager();
        panel.getAlgorithmKey ((int) Algorithm::plate).onClick();
        frames (*editor, 1);
        check (namesLegend (*panel.findKnob (params::paramA), Algorithm::plate, false) && tipOf (*panel.findKnob (params::paramA)).gestures.empty(),
               "Plate's key: A's tip is Density's, with no detent");
        um.undo();
        frames (*editor, 1);
        check (juce::roundToInt (valueOf (processor, params::algorithm)) == (int) Algorithm::room
                   && namesLegend (*panel.findKnob (params::paramA), Algorithm::room, false),
               "and undo brings back Early/Late's");
        setParam (processor, params::algorithm, (float) (int) Algorithm::halo);
        frames (*editor, 1);
        setParam (processor, params::paramA, 75.0f);
        check (a != nullptr && a->getValueText() == "+12", "Param A reads out the interval");
    }

    std::printf ("Echo sync binds Param A to the echo note\n");
    {
        setParam (processor, params::algorithm, (float) (int) Algorithm::echo);
        setParam (processor, params::echoSync, 1.0f);
        frames (*editor, 2);
        auto* note = panel.findKnob (params::echoNote);
        check (note != nullptr && note->getStyle().steps == numNoteValues, "the Param A knob now controls the echo note");
        check (note != nullptr && namesLegend (*note, Algorithm::echo, false), "and keeps Echo time's tip");
        check (tagFollowsToggle (panel.getSyncKey (true)) && tagFollowsToggle (panel.getSyncKey (false)), "the SYNC keys' tips say On or Off");

        const auto before = juce::roundToInt (valueOf (processor, params::echoNote));

        if (note != nullptr)
        {
            note->keyPressed (juce::KeyPress (juce::KeyPress::upKey));
            check (juce::roundToInt (valueOf (processor, params::echoNote)) == before + 1, "arrow key steps one note value");
        }

        setParam (processor, params::echoSync, 0.0f);
        frames (*editor, 2);
        check (panel.findKnob (params::paramA) != nullptr && panel.findKnob (params::paramA)->getStyle().title == "ECHO TIME",
               "Echo Sync off: Param A is Echo time again");
    }

    std::printf ("Pre-delay sync\n");
    {
        setParam (processor, params::preDelaySync, 1.0f);
        frames (*editor, 2);
        auto* k = panel.findKnob (params::preDelayNote);
        check (k != nullptr && k->getStyle().title == "PRE-DELAY", "the Pre-delay knob controls the note value when synced");
        check (k != nullptr && k->getValueText().contains ("ms"), "the synced read-out shows the note and its length");
        setParam (processor, params::preDelaySync, 0.0f);
        frames (*editor, 2);
        check (panel.findKnob (params::preDelay) != nullptr && panel.findKnob (params::preDelay)->getStyle().title == "PRE-DELAY",
               "Sync off: back to milliseconds");
    }

    std::printf ("Freeze\n");
    {
        auto& key = panel.getFreezeKey();
        setParam (processor, params::freezeMode, 0.0f);
        frames (*editor, 1);
        key.onClick();
        check (valueOf (processor, params::freeze) > 0.5f, "latching: a click freezes");
        key.onClick();
        check (valueOf (processor, params::freeze) < 0.5f, "latching: a second click releases");
        check (tagFollowsToggle (key) && key.getTooltip().contains ("Momentary mode under Advanced."),
               "latching: the tip has the On/Off tag and Momentary mode under Advanced");

        setParam (processor, params::freezeMode, 1.0f);
        frames (*editor, 1);
        check (key.isMomentary(), "Freeze Mode Momentary makes the key momentary");
        check (tipOf (key).tag == tips::momentaryTag && key.getTooltip().startsWith ("Momentary. ") && key.getTooltip().contains ("Latch mode under Advanced."),
               "and its tip is tagged Momentary, with Latch mode under Advanced");
        const auto c = key.getLocalBounds().toFloat().getCentre();
        static_cast<juce::Component&> (key).mouseDown (makeEvent (key, c, juce::ModifierKeys::leftButtonModifier));
        check (valueOf (processor, params::freeze) > 0.5f, "momentary: frozen while held");
        static_cast<juce::Component&> (key).mouseUp (makeEvent (key, c, {}));
        check (valueOf (processor, params::freeze) < 0.5f, "momentary: released on mouse up");
        setParam (processor, params::freezeMode, 0.0f);
        frames (*editor, 1);
        check (tipOf (key) == tips::freeze().withGesture (Tip::Gesture::advanced, tips::freezeModeHint), "Latch again: the latching tip is back");
    }

    std::printf ("Advanced drawer\n");
    {
        const auto closedHeight = editor->getHeight();
        panel.setAdvancedOpen (true);
        frames (*editor, 2);
        check (panel.getDrawer().isVisible() && panel.isAdvancedOpen(), "ADVANCED opens the deck");
        check (editor->getHeight() == juce::roundToInt ((ui::metrics::baseHeight + ui::layout::deckHeight) * editor->getScale()),
               "the window grows by the deck");
        check (panel.getDrawer().getY() >= ui::metrics::baseHeight, "the deck sits below the panel (nothing is covered)");
        check (panel.getAdvancedTab().getY() > ui::metrics::baseHeight, "the ADVANCED tab moves to the deck's bottom edge");
        check ((bool) processor.getUiState().getProperty (ui::uistate::advancedOpen), "drawer state persisted");
        check (panel.findKnob (params::lowEnd) != nullptr && panel.findKnob (params::duckRelease) != nullptr, "drawer knobs exist");
        check (panel.getDrawer().findKey (params::trails) != nullptr, "Trails key exists");
        setParam (processor, params::width, 150.0f);
        frames (*editor, 1);
        check (panel.getDrawer().getValueTextFor (params::width) == "150 %", "drawer values follow the parameters");

        {
            // A deck knob's bubble lands over its printed value, though the bubble belongs to the panel.
            auto* knob = panel.getDrawer().findKnob (params::width);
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
        check (! panel.findKnob (params::bpm)->isEnabled() && panel.getDrawer().getValueTextFor (params::bpm).startsWith ("Host"),
               "BPM is greyed out while the host gives the tempo");
        processor.getMeters().hostHasTempo.store (false);
        frames (*editor, 1);
        check (panel.findKnob (params::bpm)->isEnabled(), "BPM editable again without host tempo");

        panel.setAdvancedOpen (false);
        frames (*editor, 2);
        check (! panel.getDrawer().isVisible() && editor->getHeight() == closedHeight, "closing shrinks the window back");

        panel.getAdvancedTab().onClick();
        frames (*editor, 2);
        check (panel.isAdvancedOpen(), "the ADVANCED tab opens it");
        panel.getAdvancedTab().onClick();
        frames (*editor, 2);
        check (! panel.isAdvancedOpen() && panel.getAdvancedTab().getY() < ui::metrics::baseHeight, "and closes it");
    }

    std::printf ("Sync keys on the panel\n");
    {
        auto& preSync = panel.getSyncKey (false);
        check (preSync.isVisible(), "Pre-delay has its Sync key");
        preSync.setToggleState (true, juce::sendNotificationSync);
        frames (*editor, 1);
        check (valueOf (processor, params::preDelaySync) > 0.5f, "it turns Pre-delay Sync on");
        check (panel.findKnob (params::preDelayNote) != nullptr, "and Pre-delay picks the note");
        const auto preDelayBefore = valueOf (processor, params::preDelay);
        setParam (processor, params::preDelayNote, (float) (int) NoteValue::n1_8D);
        preSync.setToggleState (false, juce::sendNotificationSync);
        frames (*editor, 1);
        check (std::abs (valueOf (processor, params::preDelay) - 375.0f) < 0.01f, "Sync off keeps the note's length: 1/8D at 120 BPM is 375 ms");
        processor.getUndoManager().undo();
        frames (*editor, 1);
        check (valueOf (processor, params::preDelaySync) > 0.5f && std::abs (valueOf (processor, params::preDelay) - preDelayBefore) < 0.01f
                   && preSync.getToggleState(),
               "one undo brings back Sync and the old pre-delay");
        setParam (processor, params::preDelaySync, 0.0f);
        setParam (processor, params::preDelay, preDelayBefore);
        frames (*editor, 1);

        setParam (processor, params::algorithm, (float) (int) Algorithm::hall);
        frames (*editor, 1);
        check (! panel.getSyncKey (true).isVisible(), "Echo's Sync key is hidden unless Echo is selected");
        setParam (processor, params::algorithm, (float) (int) Algorithm::echo);
        frames (*editor, 1);
        check (panel.getSyncKey (true).isVisible(), "and shown with Echo");
        setParam (processor, params::algorithm, (float) (int) Algorithm::hall);
        frames (*editor, 1);
    }

    std::printf ("Bypass, value read-out\n");
    {
        setParam (processor, params::bypass, 1.0f);
        frames (*editor, 1);
        check (panel.getTail().getShape().bypassed && editor->getHeader().getBypassButton().isLit(), "Bypass shows on the tail display");
        setParam (processor, params::bypass, 0.0f);
        frames (*editor, 1);
        check (! panel.getTail().getShape().bypassed, "and goes away");

        auto* toneKnob = panel.findKnob (params::tone);
        check (toneKnob->getValueAnchor().y < toneKnob->getBounds().getCentreY(), "the value sits above the knob (legend stays)");
    }

    std::printf ("Undo\n");
    {
        auto& um = processor.getUndoManager();
        um.clearUndoHistory();

        const auto before = valueOf (processor, params::size);
        panel.findKnob (params::size)->setNormalisedValueAsGesture (0.9f);
        check (um.canUndo(), "edit is undoable");
        um.undo();
        check (std::abs (valueOf (processor, params::size) - before) < 0.05f, "undo restores the value");

        um.clearUndoHistory();
        panel.getFreezeKey().onClick();
        panel.getFreezeKey().onClick();
        check (! um.canUndo(), "Freeze is not recorded");
    }

    std::printf ("Factory presets and A/B restart the engine\n");
    {
        auto& presets = panel.getPresets();
        check (presets.getEntries().size() >= 10, "at least 10 factory presets");

        const auto& entries = presets.getEntries();
        int haloIndex = -1;

        for (size_t i = 0; i < entries.size(); ++i)
            if (entries[i].name == "Octave Halo")
                haloIndex = (int) i;

        auto generation = processor.readSettings().presetGeneration;
        presets.load (haloIndex);
        check (juce::roundToInt (valueOf (processor, params::algorithm)) == (int) Algorithm::halo, "loading a preset sets the parameters");
        check (processor.readSettings().presetGeneration != generation, "loading a preset starts a fresh engine (trails)");
        frames (*editor, 1);
        check (namesLegend (*panel.findKnob (params::paramA), Algorithm::halo, false) && namesLegend (*panel.findKnob (params::paramB), Algorithm::halo, true),
               "and the A/B tips follow the preset's algorithm");

        auto& ab = panel.getAb();
        ab.selectSlot (1);
        setParam (processor, params::decay, 9.0f);
        generation = processor.readSettings().presetGeneration;
        ab.selectSlot (0);
        check (processor.readSettings().presetGeneration != generation, "switching A/B starts a fresh engine (trails)");
        presets.load (0);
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

        const auto rail = keyArea (panel.getAlgorithmKey (0));
        check (rail.getWidth() == 58 && rail.getHeight() == 48, "the algorithm keys are 58 x 48");
        check (keyArea (panel.getDuckKey()).getWidth() == rail.getWidth() && keyArea (panel.getDuckKey()).getHeight() == rail.getHeight()
                   && keyArea (panel.getWetKey()).getWidth() == rail.getWidth() && keyArea (panel.getWetKey()).getHeight() == rail.getHeight(),
               "DUCK and WET are the algorithm keys' size");

        const auto bar = brightRows (panel.getAlgorithmKey (0), 1.0f), duck = brightRows (panel.getDuckKey(), 1.0f);
        check (bar.size() == 2 && duck.size() == 2 && std::abs (bar[0].getStart() + bar[0].getEnd() - duck[0].getStart() - duck[0].getEnd()) < 0.01f
                   && bar[1] == duck[1],
               "an algorithm key's bar and label line up with DUCK's lamp and label");

        auto litKeys = 0;

        for (int i = 0; i < 10; ++i)
            litKeys += panel.getAlgorithmKey (i).getToggleState() ? 1 : 0;

        check (litKeys == 1 && panel.getAlgorithmKey (juce::roundToInt (valueOf (processor, params::algorithm))).getToggleState(),
               "measuring a key leaves the selected algorithm's key lit, and only it");

        panel.setAdvancedOpen (true);
        auto* trails = panel.getDrawer().findKey (params::trails);
        const auto deck = trails != nullptr ? brightRows (*trails, 1.0f) : std::vector<juce::Range<float>> {};
        check (! deck.empty() && std::abs (deck[0].getStart() + deck[0].getEnd() - 18.0f) < 0.01f,
               "the deck's 28 px keys keep the height-following layout (lamp at 9)");
        check (deck.size() == 2 && deck[1].getStart() - deck[0].getEnd() >= 5.0f && deck[1].getEnd() <= 24.0f,
               "a deck key's label sits 5 px clear of its lamp, inside the key");
        panel.setAdvancedOpen (false);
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
        check (std::abs ((float) processor.getUiState().getProperty (ui::uistate::scale) - 1.5f) < 0.001f, "scale persisted");
        editor->setScale (5.0f);
        check (editor->getWidth() == 2 * ui::metrics::baseWidth, "scale is clamped to 200 %");
    }

    std::printf ("Character text parsing\n");
    {
        auto textOf = [] (Algorithm a, bool b, const char* typed)
        {
            const auto pct = params::characterPercentFromText (a, b, typed);
            return pct < 0.0f ? juce::String ("?") : params::characterText (a, b, pct);
        };

        check (textOf (Algorithm::halo, false, "+7") == "+7", "Halo interval by name");
        check (textOf (Algorithm::halo, false, "12") == "+12", "Halo interval by number");
        check (textOf (Algorithm::spring, false, "2") == "2 springs", "Spring count by number");
        check (textOf (Algorithm::choir, false, "o") == "O", "Choir vowel by letter");
        check (textOf (Algorithm::choir, true, "3 voices") == "3.0 voices", "Choir voices");
        check (textOf (Algorithm::room, false, "Early 40") == "Early 40", "Room balance by its read-out");
        check (textOf (Algorithm::rise, false, "350 ms") == "350 ms", "Rise time in ms");
        check (textOf (Algorithm::echo, false, "1.2 s") == "1.20 s", "Echo time in s");
        check (textOf (Algorithm::hall, true, "40") == "40 %", "plain number is a percentage");
        check (textOf (Algorithm::hall, true, "loud") == "?", "nonsense is rejected");
    }

    std::printf ("Tooltips have sections\n");
    {
        check (tooltipsWithoutSections (*editor).isEmpty(), "panel and deck: every tooltip has sections but the preset arrows, undo and redo");
        check (tagFollowsToggle (panel.getDuckKey()) && panel.getDuckKey().getTooltip().contains ("Fine-tune under Advanced."),
               "DUCK: On/Off, and Fine-tune under Advanced");
        check (tagFollowsToggle (panel.getWetKey()), "WET: On/Off");
        check (tagFollowsToggle (*panel.getDrawer().findKey (params::trails)) && tagFollowsToggle (*panel.getDrawer().findKey (params::freezeLayer)),
               "the deck's TRAILS and LAYER: On/Off");
        check (tagFollowsToggle (editor->getHeader().getBypassButton()), "Bypass: On/Off");
        check (panel.findKnob (params::mod)->getTooltip().contains ("Mod Rate under Advanced."), "Mod points to Mod Rate under Advanced");
        check (tipOf (*panel.findKnob (params::decay)).gestures.size() == 3, "Decay: drag, Shift for fine, double-click");
        check (panel.findKnob (params::tone)->getTooltip().contains ("Catches at Flat, double-click to reset.")
                   && panel.findKnob (params::output)->getTooltip().contains ("Catches at 0 dB, double-click to reset.")
                   && panel.findKnob (params::lowEnd)->getTooltip().contains ("Catches at 1x, double-click to reset.")
                   && panel.findKnob (params::modRate)->getTooltip().contains ("Catches at 1x, double-click to reset."),
               "Tone, Output, Low End and Mod Rate say where they catch");
        check (tipOf (*panel.findKnob (params::duckAmount)).tag == "Duck" && tipOf (*panel.findKnob (params::freezeMode)).choices.size() == 2,
               "the deck's Duck controls are tagged Duck; Freeze's Mode lists Latch and Momentary");
        check (tipOf (panel.getTail()).title == "Tail display" && tipOf (panel.getAdvancedTab()).title == "Advanced",
               "the tail display and ADVANCED have tips");
    }

    std::printf ("Studio view\n");
    {
        editor->setView (ui::ViewMode::studio);
        auto& studio = editor->getStudioPanel();
        frames (*editor, 2);

        // Every sound parameter (plus the performance ones) has a control.
        for (const auto* id : { params::decay, params::preDelay, params::size, params::diffusion, params::paramA, params::paramB,
                                params::mod, params::modRate, params::tone, params::lowEnd, params::inLowCut, params::inHighCut,
                                params::duckAmount, params::duckThreshold, params::duckRelease, params::mix, params::width,
                                params::output, params::bpm })
            if (studio.findSlider (id) == nullptr)
                check (false, (juce::String ("slider for ") + id).toRawUTF8());

        for (const auto* id : { params::duck, params::wetOnly, params::trails, params::preDelaySync, params::echoSync, params::freeze })
            if (studio.findToggle (id) == nullptr)
                check (false, (juce::String ("toggle for ") + id).toRawUTF8());

        check (true, "every parameter has a control (no hidden drawer)");

        auto& decaySlider = *studio.findSlider (params::decay);
        decaySlider.setNormalisedValueAsGesture (0.5f);
        {
            GestureRecorder r;
            processor.getState().getParameter (params::decay)->addListener (&r);
            dragSlider (decaySlider, { 60.0f, 0.0f });
            processor.getState().getParameter (params::decay)->removeListener (&r);
            check (std::abs (decaySlider.getNormalisedValue() - 0.7f) < 0.01f, "60 px right moves a slider by 0.2 (300 px = full range)");
            check (r.begins == 1 && r.ends == 1, "one host gesture for the drag");
        }
        dragSlider (decaySlider, { 0.0f, 30.0f });
        check (std::abs (decaySlider.getNormalisedValue() - 0.6f) < 0.01f, "dragging down lowers it");
        dragSlider (decaySlider, { 100.0f, 0.0f }, juce::ModifierKeys::shiftModifier);
        check (std::abs (decaySlider.getNormalisedValue() - 0.6333f) < 0.01f, "Shift-drag is 10x finer");

        decaySlider.mouseDoubleClick (makeEvent (decaySlider, { 4.0f, 4.0f }, {}, 2));
        check (std::abs (valueOf (processor, params::decay) - 3.0f) < 0.01f, "double-click resets to default");

        check (decaySlider.commitText ("4.2 s") && std::abs (valueOf (processor, params::decay) - 4.2f) < 0.01f, "type 4.2 s");
        check (decaySlider.commitText ("800 ms") && std::abs (valueOf (processor, params::decay) - 0.8f) < 0.01f, "type 800 ms");
        check (! decaySlider.commitText ("long"), "nonsense is rejected");
        check (std::abs (valueOf (processor, params::decay) - 0.8f) < 0.01f, "and leaves the value alone");
        check (decaySlider.getValueText() == "800 ms", "value text uses the parameter's formatting");

        auto& preDelay = *studio.findSlider (params::preDelay);
        check (preDelay.commitText ("0.2 s") && std::abs (valueOf (processor, params::preDelay) - 200.0f) < 0.5f, "pre-delay accepts seconds");
        check (preDelay.commitText ("0,125 s") && std::abs (valueOf (processor, params::preDelay) - 125.0f) < 0.5f,
               "and a decimal comma");
        check (studio.findSlider (params::duckRelease)->commitText ("0,35 s")
                   && std::abs (valueOf (processor, params::duckRelease) - 350.0f) < 0.5f,
               "as Duck's release does");
        check (studio.findSlider (params::duckAmount)->commitText ("-18") && std::abs (valueOf (processor, params::duckAmount) - 18.0f) < 0.01f,
               "duck amount reads -18 dB as 18 dB of ducking");
        check (studio.findSlider (params::output)->commitText ("+3 dB") && std::abs (valueOf (processor, params::output) - 3.0f) < 0.01f,
               "output reads +3 dB");

        {
            auto sliderHandler = decaySlider.createAccessibilityHandler();
            check (sliderHandler != nullptr && sliderHandler->getRole() == juce::AccessibilityRole::slider, "slider is an accessible slider");

            if (sliderHandler != nullptr && sliderHandler->getValueInterface() != nullptr)
            {
                sliderHandler->getValueInterface()->setValueAsString ("5 s");
                check (std::abs (valueOf (processor, params::decay) - 5.0f) < 0.01f, "screen reader can type a value");
            }
        }

        auto& um = processor.getUndoManager();
        um.clearUndoHistory();
        const auto sizeValue = valueOf (processor, params::size);
        studio.findSlider (params::size)->setNormalisedValueAsGesture (0.9f);
        check (um.canUndo(), "studio edits are undoable");
        um.undo();
        check (std::abs (valueOf (processor, params::size) - sizeValue) < 0.05f, "undo restores the value");

        // Algorithm list and the character controls.
        studio.getSelectorRow (5).onClick();
        frames (*editor, 1);
        check (juce::roundToInt (valueOf (processor, params::algorithm)) == 5, "clicking HALO selects Halo");
        check (studio.getSelectorRow (5).getToggleState() && ! studio.getSelectorRow (1).getToggleState(), "only the selected row is lit");
        studio.getSelectorRow (5).keyPressed (juce::KeyPress (juce::KeyPress::downKey));
        check (juce::roundToInt (valueOf (processor, params::algorithm)) == 6, "Down arrow selects the next algorithm");
        studio.getSelectorRow (6).keyPressed (juce::KeyPress (juce::KeyPress::upKey));
        frames (*editor, 1);
        auto* a = studio.findSlider (params::paramA);
        check (a != nullptr && a->getLabel().contains ("INTERVAL"), "Param A relabels to INTERVAL");
        check (a != nullptr && namesLegend (*a, Algorithm::halo, false) && namesLegend (*studio.findSlider (params::paramB), Algorithm::halo, true),
               "Param A and B tips say what they do on Halo");
        check (studio.getCharacterTitle().contains ("Halo"), "the Character card names the algorithm");
        check (a != nullptr && a->commitText ("+7") && a->getValueText() == "+7", "type an interval");

        setParam (processor, params::algorithm, (float) (int) Algorithm::echo);
        setParam (processor, params::echoSync, 1.0f);
        frames (*editor, 1);
        auto* note = studio.findSlider (params::echoNote);
        check (note != nullptr && note->getLabel().contains ("ECHO TIME"), "with Echo Sync, Param A edits the echo note");
        check (studio.findToggle (params::echoSync)->isVisible(), "Echo's SYNC key is shown with Echo");
        check (note != nullptr && note->commitText ("1/4") && juce::roundToInt (valueOf (processor, params::echoNote)) == (int) NoteValue::n1_4,
               "type a note value");
        setParam (processor, params::echoSync, 0.0f);
        setParam (processor, params::algorithm, (float) (int) Algorithm::hall);
        frames (*editor, 1);
        check (studio.findSlider (params::paramA) != nullptr && ! studio.findToggle (params::echoSync)->isVisible(),
               "back to Param A, SYNC hidden");

        setParam (processor, params::preDelaySync, 1.0f);
        frames (*editor, 1);
        auto* preNote = studio.findSlider (params::preDelayNote);
        check (preNote != nullptr && ! preNote->getValueText().contains ("ms") && preNote->getCaption().contains ("ms"),
               "synced pre-delay shows the note, and its length under the bar");
        check (preNote != nullptr && preNote->commitText ("1/8d  375 ms") && juce::roundToInt (valueOf (processor, params::preDelayNote)) == (int) NoteValue::n1_8D,
               "the read-out can be typed back");
        const auto preDelayBefore = valueOf (processor, params::preDelay);
        setParam (processor, params::preDelayNote, (float) (int) NoteValue::n1_2);
        studio.findToggle (params::preDelaySync)->setToggleState (false, juce::sendNotificationSync);
        frames (*editor, 1);
        check (valueOf (processor, params::preDelaySync) < 0.5f && std::abs (valueOf (processor, params::preDelay) - 500.0f) < 0.01f,
               "SYNC off keeps the note's length, at most 500 ms (1/2 at 120 BPM is 1 s)");
        setParam (processor, params::preDelay, preDelayBefore);
        frames (*editor, 1);

        {
            auto rowsDescribe = true, byRow = true, byAutomation = true;
            for (int i = 0; i < numAlgorithms; ++i)
            {
                const auto alg = static_cast<Algorithm> (i);
                rowsDescribe = rowsDescribe && describesAlgorithm (studio.getSelectorRow (i), alg);
                studio.getSelectorRow (i).onClick();
                frames (*editor, 1);
                byRow = byRow && namesLegend (*studio.findSlider (params::paramA), alg, false)
                        && namesLegend (*studio.findSlider (params::paramB), alg, true);
            }
            for (int i = numAlgorithms - 1; i >= 0; --i)
            {
                const auto alg = static_cast<Algorithm> (i);
                setParam (processor, params::algorithm, (float) i);
                frames (*editor, 1);
                byAutomation = byAutomation && namesLegend (*studio.findSlider (params::paramA), alg, false)
                               && namesLegend (*studio.findSlider (params::paramB), alg, true);
            }
            check (rowsDescribe, "every algorithm row's tip is titled with it, tagged Algorithm, and says how it sounds and what it is good for");
            check (byRow, "the studio's A/B tips follow each algorithm, by row");
            check (byAutomation, "and by automation");
            check (studio.findSlider (params::paramA)->getTooltip().startsWith ("Room algorithm. ")
                       && tipOf (*studio.findSlider (params::paramA)).gestures.empty(),
                   "Room's Early/Late has no detent in the studio");

            auto& presets = editor->getController().getPresets();
            for (size_t i = 0; i < presets.getEntries().size(); ++i)
                if (presets.getEntries()[i].name == "Octave Halo")
                    presets.load ((int) i);
            frames (*editor, 1);
            check (juce::roundToInt (valueOf (processor, params::algorithm)) == (int) Algorithm::halo
                       && namesLegend (*studio.findSlider (params::paramA), Algorithm::halo, false),
                   "a preset's algorithm changes the studio's A/B tips too");
            presets.load (0);
            frames (*editor, 1);

            const auto decayTip = tipOf (*studio.findSlider (params::decay));
            check (decayTip.context == tips::decayHandle && decayTip.gestures.size() == 2
                       && studio.findSlider (params::decay)->getTooltip().contains ("Drag, click the value to type one, like 4.2 s or 800 ms."),
                   "Decay: the graph's handle, drag, and a typed value");
            check (tagFollowsToggle (*studio.findToggle (params::duck)) && tipOf (*studio.findToggle (params::duck)).gestures.empty(),
                   "the studio's Duck: On/Off, nothing under Advanced");
            check (tagFollowsToggle (*studio.findToggle (params::wetOnly)) && tagFollowsToggle (*studio.findToggle (params::trails))
                       && tagFollowsToggle (*studio.findToggle (params::preDelaySync)) && tagFollowsToggle (*studio.findToggle (params::echoSync)),
                   "Wet, Trails and the SYNC chips: On/Off");
            check (tipOf (studio.getFreezeModeKey (FreezeMode::latch)).tag == "Freeze mode"
                       && tipOf (studio.getFreezeModeKey (FreezeMode::momentary)).title == "Hold",
                   "LATCH and HOLD are tagged Freeze mode");
            check (tipOf (studio.getTail()).title == "Tail graph" && tipOf (studio.getMeters()).title == "Meters", "the graph and the meters have tips");
        }

        // Freeze, latching and momentary.
        auto& key = studio.getFreezeKey();
        check (tipOf (key) == tips::freeze() && tagFollowsToggle (key), "studio: FREEZE's tip, On/Off, nothing under Advanced");
        key.onClick();
        check (valueOf (processor, params::freeze) > 0.5f, "latching: a click freezes");
        key.onClick();
        check (valueOf (processor, params::freeze) < 0.5f, "latching: a second click releases");
        studio.getFreezeModeKey (FreezeMode::momentary).onClick();
        frames (*editor, 1);
        check (juce::roundToInt (valueOf (processor, params::freezeMode)) == 1 && key.isMomentary(), "MOMENTARY sets Freeze Mode");
        const auto c = key.getLocalBounds().toFloat().getCentre();
        static_cast<juce::Component&> (key).mouseDown (makeEvent (key, c, juce::ModifierKeys::leftButtonModifier));
        check (valueOf (processor, params::freeze) > 0.5f, "momentary: frozen while held");
        static_cast<juce::Component&> (key).mouseUp (makeEvent (key, c, {}));
        check (valueOf (processor, params::freeze) < 0.5f, "momentary: released on mouse up");
        check (tipOf (key) == tips::freezeMomentary(), "studio: FREEZE's tip follows Freeze Mode Momentary");
        studio.getFreezeModeKey (FreezeMode::latch).onClick();
        frames (*editor, 1);
        check (tipOf (key) == tips::freeze(), "and Latch");

        // Tempo, duck and the read-outs.
        processor.getMeters().hostHasTempo.store (true);
        processor.getMeters().bpm.store (97.0);
        frames (*editor, 7);
        auto* bpm = studio.findSlider (params::bpm);
        check (! bpm->isEnabled() && bpm->getValueText().startsWith ("Host 97.0"), "Tempo shows the host's tempo, read-only");
        processor.getMeters().hostHasTempo.store (false);
        frames (*editor, 7);
        check (bpm->isEnabled(), "Tempo editable without host tempo");

        setParam (processor, params::duck, 0.0f);
        frames (*editor, 7);
        check (studio.getMeters().getReadoutText().endsWith ("Duck off"), "reduction meter off with Duck off");
        setParam (processor, params::duck, 1.0f);
        frames (*editor, 7);
        check (! studio.getMeters().getReadoutText().endsWith ("Duck off"), "and on with Duck on");
        setParam (processor, params::duck, 0.0f);

        setParam (processor, params::decay, 3.0f);
        setParam (processor, params::lowEnd, 2.0f);
        setParam (processor, params::tone, 0.0f);
        frames (*editor, 1);
        check (studio.getTail().getReadoutText().startsWith ("Low 6.00 s, Mid 3.00 s"), "the graph reads out RT60 per band");
        setParam (processor, params::lowEnd, 1.0f);
        frames (*editor, 1);

        // The graph's Decay handle.
        {
            auto& tailGraph = studio.getTail();
            const auto handle = tailGraph.getDecayHandle();
            check (handle.has_value(), "the graph has a Decay handle");

            if (handle.has_value())
            {
                GestureRecorder r;
                processor.getState().getParameter (params::decay)->addListener (&r);
                tailGraph.mouseDown (makeEvent (tailGraph, *handle, {}));
                tailGraph.mouseDrag (makeEvent (tailGraph, handle->translated (40.0f, 0.0f), {}, 1, true));
                frames (*editor, 1);
                const auto during = tailGraph.getDecayHandle();
                check (during.has_value() && std::abs (during->x - (handle->x + 40.0f)) < 1.5f, "the handle follows the mouse (the axis holds still)");
                tailGraph.mouseUp (makeEvent (tailGraph, handle->translated (40.0f, 0.0f), {}, 1, true));
                processor.getState().getParameter (params::decay)->removeListener (&r);
                check (valueOf (processor, params::decay) > 3.05f, "dragging it right lengthens Decay");
                check (r.begins == 1 && r.ends == 1, "one host gesture for the drag");
                setParam (processor, params::decay, 3.0f);
            }

            {
                auto& decayParameter = *processor.getState().getParameter (params::decay);
                auto& preDelayParameter = *processor.getState().getParameter (params::preDelay);
                setParam (processor, params::preDelay, 60.0f);
                frames (*editor, 1);
                checkOnePointer (tailGraph, decayParameter, *tailGraph.getDecayHandle(), { 4.0f, 0.0f }, "Tail graph's Decay handle");
                checkOnePointer (tailGraph, preDelayParameter, *tailGraph.getPreDelayHandle(), { 2.0f, 0.0f }, "Tail graph's Pre-delay handle");
                checkShiftMidDrag (processor, *editor, params::decay, *tailGraph.getDecayHandle());
                checkShiftMidDrag (processor, *editor, params::preDelay, *tailGraph.getPreDelayHandle());
                setParam (processor, params::preDelay, 20.0f);
                setParam (processor, params::decay, 3.0f);
                frames (*editor, 1);
            }

            setParam (processor, params::bypass, 1.0f);
            frames (*editor, 1);
            check (tailGraph.getShape().bypassed && ! tailGraph.getDecayHandle().has_value(), "bypassed: the graph says so and hides its handles");
            setParam (processor, params::bypass, 0.0f);
            frames (*editor, 1);
        }

        check (tooltipsWithoutSections (*editor).isEmpty(), "studio: every tooltip has sections but the preset arrows, undo and redo");

        editor->setView (ui::ViewMode::panel);
        check (editor->getViewMode() == ui::ViewMode::panel, "and back to the panel");
        check (editor->getMainPanel().getAdvancedTab().isVisible(), "ADVANCED is on the panel");
    }

    processor.getState().getParameter (params::decay)->removeListener (&rec);
    runEditorChecks (processor, *editor, scratch, { .pluginName = "Cerulean", .parameter = params::decay,
                                                    .lockableIds = ui::presetFormat().lockableIds,
                                                    .setDeckOpen = [&editor] (bool open) { editor->getMainPanel().setAdvancedOpen (open); } });
    editor.reset();
    checkGoneMidDrag (processor);

    std::printf ("%s: %d failure(s)\n", failures == 0 ? "PASSED" : "FAILED", failures);
    return failures;
}
