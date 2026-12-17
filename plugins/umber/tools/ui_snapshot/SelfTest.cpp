#include "SelfTest.h"

#include "common/testing/EditorSelfTest.h"

#include "ui/Texts.h"
#include "ui/Theme.h"

#include "plugin/PluginProcessor.h"
#include "ui/FactoryPresets.h"
#include "ui/Header.h"
#include "ui/UmberEditor.h"
#include "ui/UiState.h"

namespace
{
using namespace myzel::testing;
using namespace umber;

void flushUndo (UmberProcessor& p)
{
    // APVTS writes parameter values into its ValueTree (and so the undo history) on a timer;
    // copyState() forces that flush.
    juce::ignoreUnused (p.getState().copyState());
}

void frames (UmberEditor& editor, int count)
{
    for (int i = 0; i < count; ++i)
        editor.animateFrame ((double) i / 60.0);
}

using myzel::ui::Tip;
using myzel::ui::tipOf;

juce::String tooltipOf (juce::Component& c) { return dynamic_cast<juce::TooltipClient&> (c).getTooltip(); }

// The component shows this tip, and its tooltip is the tip's plain text.
bool shows (juce::Component& c, const Tip& tip) { return tipOf (c) == tip && tooltipOf (c) == tip.toPlainText(); }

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

// The panel's key with this accessible title.
juce::Button& keyTitled (juce::Component& panel, const juce::String& title)
{
    for (auto* c : panel.getChildren())
        if (auto* b = dynamic_cast<juce::Button*> (c); b != nullptr && c->getTitle() == title)
            return *b;

    jassertfalse;
    static juce::TextButton none;
    return none;
}

// A circuit's tip is titled with its name, tagged Circuit, says what it sounds like and lists what it is good on.
bool titledWithCircuit (juce::Component& c, int model)
{
    const auto tip = tipOf (c);
    return tip.title == params::modelNames()[model] && tip.tag == ui::tips::circuitTag && tip.description.isNotEmpty()
           && ! tip.goodFor.isEmpty() && tip == ui::circuitTip (model) && tooltipOf (c) == tip.toPlainText()
           && ui::circuitDescription (model).startsWith (tip.description);
}
}

int runUiSelfTest (const ScratchSession& scratch)
{
    failures = 0;
    UmberProcessor processor;
    auto editor = std::make_unique<UmberEditor> (processor);
    editor->setVisible (true);
    auto& panel = editor->getMainPanel();

    auto* drive = panel.findKnob (params::drive);
    auto* tone = panel.findKnob (params::tone);
    check (drive != nullptr && tone != nullptr, "knobs exist");

    GestureRecorder rec;
    processor.getState().getParameter (params::drive)->addListener (&rec);

    std::printf ("Knob drag\n");
    {
        const auto before = valueOf (processor, params::drive);
        drag (*drive, -64.0f);
        const auto after = valueOf (processor, params::drive);
        check (after > before + 1.5f && after < before + 2.5f, "64 px up raises Drive by ~2 (320 px = full range)");
        check (rec.begins == 1 && rec.ends == 1, "one host gesture for the drag");

        const auto mid = valueOf (processor, params::drive);
        drag (*drive, -64.0f, juce::ModifierKeys::shiftModifier);
        const auto fine = valueOf (processor, params::drive) - mid;
        check (fine > 0.1f && fine < 0.4f, "Shift-drag is ~8x finer");

        const auto c = drive->getLocalBounds().toFloat().getCentre();
        drive->mouseDoubleClick (makeEvent (*drive, c, {}, 2));
        check (std::abs (valueOf (processor, params::drive) - 3.0f) < 0.01f, "double-click resets to default (3.0)");

        const auto beforeWheel = valueOf (processor, params::drive);
        juce::MouseWheelDetails wheel { 0.0f, 0.1f, false, false, false };
        drive->mouseWheelMove (makeEvent (*drive, c, {}), wheel);
        check (valueOf (processor, params::drive) > beforeWheel, "wheel up raises the value");
    }

    std::printf ("Tone centre detent\n");
    {
        setParam (processor, params::tone, -1.0f);
        drag (*tone, -15.0f);
        check (std::abs (valueOf (processor, params::tone)) < 0.001f, "dragging through centre sticks at Flat");
        check (processor.getState().getParameter (params::tone)->getCurrentValueAsText() == "Flat", "Tone shows 'Flat' at 12 o'clock");
    }

    std::printf ("Stereo and the M/S centre\n");
    {
        auto* stereo = panel.findKnob (params::stereoMode);
        auto* sideDrive = panel.findKnob (params::sideDrive);
        check (stereo != nullptr && sideDrive != nullptr, "Stereo and Side Drive knobs exist");

        if (stereo != nullptr && sideDrive != nullptr)
        {
            auto focusOrder = [&panel] { return juce::KeyboardFocusTraverser().getAllComponents (&panel); };
            auto indexIn = [] (const std::vector<juce::Component*>& order, juce::Component* c)
            {
                return (int) (std::find (order.begin(), order.end(), c) - order.begin());
            };

            // The wheel gesture above closes on a 350 ms timer, which needs a message loop: close it here,
            // or the layout would rightly wait for it.
            drive->setNormalisedValueAsGesture (drive->getNormalisedValue());

            const auto driveBounds = drive->getBounds();
            check (! panel.isShowingMidSide() && ! sideDrive->isVisible(), "outside M/S the centre is Drive alone, Side Drive hidden");
            check (drive->getTitle() == "Drive", "Drive is announced as Drive");
            check (indexIn (focusOrder(), sideDrive) == (int) focusOrder().size(), "and Side Drive is out of the focus order");

            // Column by column: the left block, the centre, the right column, each in reading order.
            auto expectedOrder = [&panel, drive, sideDrive] (bool ms)
            {
                auto key = [&panel] (const juce::String& title) -> juce::Component*
                {
                    for (auto* c : panel.getChildren())
                        if (dynamic_cast<juce::Button*> (c) != nullptr && c->getTitle() == title)
                            return c;

                    return nullptr;
                };

                std::vector<juce::Component*> order { panel.findKnob (params::stereoMode), panel.findKnob (params::emphasis), panel.findKnob (params::bias),
                                                      panel.findKnob (params::lowCut), panel.findKnob (params::highCut), panel.findKnob (params::tone),
                                                      key ("WEIGHT"), drive };
                if (ms)
                    order.push_back (sideDrive);

                order.push_back (&panel.getSlamKey());

                for (const auto& name : params::modelNames())
                    order.push_back (key (name + " model"));

                for (auto* c : std::initializer_list<juce::Component*> { &panel.getMeter(), panel.findKnob (params::mix), panel.findKnob (params::output),
                                                                         key ("DELTA"), key ("AUTO") })
                    order.push_back (c);

                return order;
            };

            check (focusOrder() == expectedOrder (false), "focus runs column by column: left block and WEIGHT, Drive and SLAM and the circuits, meter to AUTO");

            setParam (processor, params::stereoMode, 2.0f);
            const auto c = stereo->getLocalBounds().toFloat().getCentre();
            juce::MouseWheelDetails wheel { 0.0f, 0.1f, false, false, false };
            stereo->mouseWheelMove (makeEvent (*stereo, c, {}), wheel);
            check (juce::roundToInt (valueOf (processor, params::stereoMode)) == 3, "Stereo steps from Side to M/S, its fourth position");
            check (processor.getState().getParameter (params::stereoMode)->getCurrentValueAsText() == "M/S", "the fourth position reads M/S");

            frames (*editor, 1);
            check (panel.isShowingMidSide() && sideDrive->isVisible(), "in M/S the centre splits into MID and SIDE");
            check (drive->getBounds().getWidth() == sideDrive->getWidth() && drive->getY() == sideDrive->getY()
                       && drive->getRight() <= sideDrive->getX() + 8, "two knobs of equal size side by side, MID left");
            check (drive->getTitle() == "Mid drive" && sideDrive->getTitle() == "Side drive", "announced as Mid drive and Side drive");
            check (sideDrive->getTooltip().contains ("offset from Drive in dB") && sideDrive->getDescription() == sideDrive->getTooltip(),
                   "SIDE's tooltip and accessible description call it an offset from Drive in dB");
            check (shows (*sideDrive, ui::tips::catchesAt (ui::tips::sideDrive(), ui::tips::catchesAt0dB))
                       && tipOf (*sideDrive).title == "Side drive" && tipOf (*sideDrive).tag == ui::tips::midSideTag,
                   "SIDE's tip: Side drive, tagged Stereo M/S, catching at 0 dB");
            check (drive->getTooltip().contains ("drives the sides too"), "MID's tooltip says it drives the sides too");
            check (shows (*drive, ui::tips::midDrive()) && tipOf (*drive).title == "Mid drive" && tipOf (*drive).tag == ui::tips::midSideTag
                       && drive->getTooltip().startsWith ("Stereo M/S."),
                   "MID's tip: Mid drive, tagged Stereo M/S, in the plain text too");
            check (tooltipsWithoutSections (panel).isEmpty(), "every tooltip of the M/S centre has sections");
            checkPlainTooltips (panel, "panel, M/S");

            const auto order = focusOrder();
            check (indexIn (order, drive) + 1 == indexIn (order, sideDrive) && indexIn (order, sideDrive) + 1 == indexIn (order, &panel.getSlamKey())
                       && indexIn (order, &panel.getSlamKey()) < (int) order.size(), "focus order MID -> SIDE -> SLAM, in a row");
            check (order == expectedOrder (true), "and the rest of the order as outside M/S");

            check (panel.isCrossfading(), "the centre crossfades to the new layout");
            frames (*editor, 13);
            check (! panel.isCrossfading(), "and the crossfade settles (180 ms)");

            sideDrive->mouseDoubleClick (makeEvent (*sideDrive, sideDrive->getLocalBounds().toFloat().getCentre(), {}, 2));
            check (std::abs (valueOf (processor, params::sideDrive)) < 0.01f, "double-click resets Side Drive to 0 dB");
            drag (*sideDrive, -6.0f);
            check (std::abs (valueOf (processor, params::sideDrive)) < 0.01f, "SIDE sticks at 0 dB (centre detent)");

            // An automated Stereo change during a drag waits until the drag ends.
            const auto sc = sideDrive->getLocalBounds().toFloat().getCentre();
            sideDrive->mouseDown (makeEvent (*sideDrive, sc, {}));
            sideDrive->mouseDrag (makeEvent (*sideDrive, sc.translated (0.0f, -40.0f), {}, 1, true));
            setParam (processor, params::stereoMode, 0.0f);
            frames (*editor, 7);
            check (panel.isShowingMidSide() && sideDrive->isVisible(), "a Stereo change waits while SIDE is dragged");
            sideDrive->mouseUp (makeEvent (*sideDrive, sc.translated (0.0f, -40.0f), {}, 1, true));
            check (valueOf (processor, params::sideDrive) > 1.0f, "and the drag still lands");
            frames (*editor, 1);
            check (! panel.isShowingMidSide() && ! sideDrive->isVisible(), "the centre changes once the drag ends");
            check (drive->getBounds() == driveBounds && drive->getTitle() == "Drive" && shows (*drive, ui::tips::drive()),
                   "Drive is back where and as it was");
            frames (*editor, 13);
            check (! panel.isCrossfading(), "and that crossfade settles too");
            setParam (processor, params::sideDrive, 0.0f);

            auto settle = [&] { frames (*editor, 14); };
            auto* stereoParam = processor.getState().getParameter (params::stereoMode);
            auto* driveParam = processor.getState().getParameter (params::drive);

            setParam (processor, params::stereoMode, 3.0f);
            frames (*editor, 1);
            check (panel.isHiddenLayoutCached(), "during the fade the hidden layout's panel layer is kept (a swap back reuses it)");
            settle();
            check (panel.isShowingMidSide() && ! panel.isHiddenLayoutCached(), "once the fade ends it is released");

            // A preset load, A/B switch or undo sends its own begin/end inside an open wheel burst.
            const auto dc = drive->getLocalBounds().toFloat().getCentre();
            drive->mouseWheelMove (makeEvent (*drive, dc, {}), wheel);
            driveParam->beginChangeGesture();
            driveParam->setValueNotifyingHost (0.5f);
            driveParam->endChangeGesture();
            stereoParam->setValueNotifyingHost (stereoParam->convertTo0to1 (0.0f));
            frames (*editor, 7);
            check (panel.isShowingMidSide() && sideDrive->isVisible(), "a nested begin/end inside a wheel burst keeps the layout waiting");
            drive->setNormalisedValueAsGesture (drive->getNormalisedValue());
            frames (*editor, 1);
            check (! panel.isShowingMidSide(), "the centre changes once the wheel burst closes");
            settle();

            // A value being typed holds the layout too: the field stays on its knob and nothing half-typed is written.
            setParam (processor, params::stereoMode, 3.0f);
            frames (*editor, 1);
            settle();
            const auto sideBounds = sideDrive->getBounds();
            sideDrive->mouseDown (makeEvent (*sideDrive, sc, juce::ModifierKeys::altModifier));
            sideDrive->mouseUp (makeEvent (*sideDrive, sc, juce::ModifierKeys::altModifier));
            juce::TextEditor* field = nullptr;
            for (auto* child : sideDrive->getChildren())
                if (auto* f = dynamic_cast<juce::TextEditor*> (child))
                    field = f;
            check (sideDrive->isTextEntryOpen() && field != nullptr, "Alt-click opens SIDE's text entry");

            if (field != nullptr)
            {
                field->setText (juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92")) + "6", false);   // the printed minus
                setParam (processor, params::stereoMode, 0.0f);
                frames (*editor, 7);
                check (panel.isShowingMidSide() && sideDrive->isVisible() && sideDrive->getBounds() == sideBounds
                           && sideDrive->isTextEntryOpen(), "a Stereo change waits while a value is typed into SIDE");
                check (std::abs (valueOf (processor, params::sideDrive)) < 0.01f, "and nothing is written before Return");
                field->onReturnKey();
                detail::pumpMessages();
                check (std::abs (valueOf (processor, params::sideDrive) + 6.0f) < 0.01f, "Return writes the typed value, -6 dB");
                check (! sideDrive->isTextEntryOpen(), "and closes the field");
                frames (*editor, 1);
                check (! panel.isShowingMidSide() && ! sideDrive->isVisible(), "then the centre changes");
                settle();
            }

            setParam (processor, params::sideDrive, 0.0f);
            setParam (processor, params::stereoMode, 0.0f);
            frames (*editor, 1);
            settle();
        }
    }

    std::printf ("Tooltips\n");
    {
        auto keysNameTheirCircuit = true;
        for (int i = 0; i < 5; ++i)
            keysNameTheirCircuit = keysNameTheirCircuit && titledWithCircuit (keyTitled (panel, params::modelNames()[i] + " model"), i);
        check (keysNameTheirCircuit, "every circuit key's tip is titled with its circuit, tagged Circuit, with what it is good on");

        check (shows (*drive, ui::tips::drive()) && tipOf (*drive).tag.isEmpty() && drive->getTooltip().contains ("Drag, Shift-drag for fine, double-click to reset."),
               "Drive's tip has no tag outside M/S, and the panel's drag");
        check (shows (*tone, ui::tips::catchesAt (ui::tips::tone(), ui::tips::catchesAtFlat)) && tone->getTooltip().contains ("Catches at Flat"),
               "Tone's tip says it catches at Flat");

        const auto stereoTip = tipOf (*panel.findKnob (params::stereoMode));
        check (stereoTip.choices.size() == 4 && stereoTip.choices[0].name == "L/R" && stereoTip.choices[3].name == "M/S"
                   && panel.findKnob (params::stereoMode)->getTooltip().contains ("Mid: Only the centre"),
               "Stereo's tip lists its four choices, in the plain text too");

        auto keysAreOnOff = true;
        for (auto* key : { static_cast<juce::Button*> (&panel.getSlamKey()), &keyTitled (panel, "WEIGHT"), &keyTitled (panel, "AUTO"),
                           &keyTitled (panel, "DELTA") })
            keysAreOnOff = keysAreOnOff && tipOf (*key).state == Tip::State::button && tooltipOf (*key).isNotEmpty();
        check (keysAreOnOff, "SLAM, WEIGHT, AUTO and DELTA carry an On/Off tag");

        auto& slam = panel.getSlamKey();
        const auto slamWas = slam.getToggleState();
        slam.setToggleState (true, juce::dontSendNotification);
        const auto on = Tip::fromMarkup (myzel::ui::TipWindow::textFor (slam, slam.getTooltip())).tagText();
        slam.setToggleState (false, juce::dontSendNotification);
        const auto off = Tip::fromMarkup (myzel::ui::TipWindow::textFor (slam, slam.getTooltip())).tagText();
        slam.setToggleState (slamWas, juce::dontSendNotification);
        check (on == "On" && off == "Off" && ! slam.getTooltip().contains ("On") && ! slam.getTooltip().contains ("Off"),
               "the window shows SLAM's state as its tag; the plain text leaves it to the key");

        check (shows (panel.getMeter(), ui::tips::meter()), "the meter's tip");
        check (tooltipsWithoutSections (*editor).isEmpty(), "panel: every tooltip has sections but the preset arrows, undo and redo");
    }

    std::printf ("Accessibility\n");
    {
        // (The live handler needs a native window; create one directly for the test.)
        auto owned = drive->createAccessibilityHandler();
        auto* handler = owned.get();
        check (handler != nullptr && handler->getRole() == juce::AccessibilityRole::slider, "knob is an accessible slider");

        if (handler != nullptr && handler->getValueInterface() != nullptr)
        {
            handler->getValueInterface()->setValueAsString ("7.5");
            check (std::abs (valueOf (processor, params::drive) - 7.5f) < 0.01f, "screen reader can type a value");
            check (handler->getValueInterface()->getCurrentValueAsString() == "7.5", "value text uses the parameter's formatting");
        }
    }

    std::printf ("Undo\n");
    {
        auto& um = processor.getUndoManager();
        um.clearUndoHistory();
        flushUndo (processor);
        um.clearUndoHistory();

        const auto before = valueOf (processor, params::drive);
        drive->setNormalisedValueAsGesture (0.9f);
        flushUndo (processor);
        check (um.canUndo(), "edit is undoable");
        um.undo();
        flushUndo (processor);
        check (std::abs (valueOf (processor, params::drive) - before) < 0.02f, "undo restores the value");
    }

    std::printf ("Factory presets\n");
    {
        auto& presets = editor->getController().getPresets();
        check (presets.getEntries().size() >= 20, "at least 20 factory presets");

        const auto& entries = presets.getEntries();
        int fuzzIndex = -1;

        for (size_t i = 0; i < entries.size(); ++i)
            if (entries[i].name == "Scorched Earth")
                fuzzIndex = (int) i;

        presets.load (fuzzIndex);
        check (juce::roundToInt (valueOf (processor, params::model)) == 4 && valueOf (processor, params::slam) > 0.5f,
               "loading a preset sets the parameters");
        presets.load (0);
    }

    std::printf ("Scale\n");
    {
        editor->setScale (1.5f);
        check (editor->getWidth() == juce::roundToInt (umber::ui::metrics::baseWidth * 1.5f)
               && editor->getHeight() == juce::roundToInt (umber::ui::metrics::baseHeight * 1.5f), "150 % size");
        check (std::abs ((float) processor.getUiState().getProperty (ui::uistate::scale) - 1.5f) < 0.001f, "scale persisted");
        editor->setScale (5.0f);
        check (editor->getWidth() == 2 * umber::ui::metrics::baseWidth, "scale is clamped to 200 %");
    }

    std::printf ("Settings menu\n");
    {
        juce::PopupMenu menu;
        ui::headerConfig (processor).addSettings (menu);

        bool allHaveIds = true;
        juce::PopupMenu::Item* highest = nullptr;

        for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
        {
            auto& item = it.getItem();

            if (item.action != nullptr)
            {
                allHaveIds = allHaveIds && item.itemID != 0;

                if (highest == nullptr && item.itemID >= myzel::ui::HeaderConfig::firstPluginItemId
                                       && item.itemID < myzel::ui::HeaderConfig::firstPluginItemId + 100)
                    highest = &item;   // the first realtime quality entry
            }
        }

        check (allHaveIds, "every settings entry with an action has an ID (JUCE skips the action otherwise)");
        check (highest != nullptr, "the realtime quality choices are in the settings menu");

        if (highest != nullptr)
        {
            auto* quality = processor.getState().getParameter (params::quality);
            quality->setValueNotifyingHost (1.0f);
            highest->action();
            check (quality->getValue() < 0.5f, "choosing a quality in the settings menu sets it");
        }
    }

    std::printf ("Meter mode\n");
    {
        auto& meter = panel.getMeter();
        meter.toggleMode();
        check ((int) processor.getUiState().getProperty (ui::uistate::meterMode) == 1, "meter mode persisted");
    }

    std::printf ("Studio view\n");
    {
        editor->setView (ui::ViewMode::studio);
        auto& studio = editor->getStudioPanel();
        frames (*editor, 2);

        // Every sound parameter (plus the listening switches) has a control.
        bool all = true;

        for (const auto* id : { params::drive, params::bias, params::emphasis, params::stereoMode, params::sideDrive,
                                params::lowCut, params::highCut, params::tone, params::mix, params::output })
            all = all && studio.findSlider (id) != nullptr;

        for (const auto* id : { params::slam, params::weight, params::autoGain, params::delta })
            all = all && studio.findToggle (id) != nullptr;

        check (all, "every parameter has a control");

        auto& toneSlider = *studio.findSlider (params::tone);
        toneSlider.setNormalisedValueAsGesture (0.2f);
        {
            GestureRecorder r;
            processor.getState().getParameter (params::tone)->addListener (&r);
            dragSlider (toneSlider, { 60.0f, 0.0f });
            processor.getState().getParameter (params::tone)->removeListener (&r);
            check (std::abs (toneSlider.getNormalisedValue() - 0.4f) < 0.01f, "60 px right moves a slider by 0.2 (300 px = full range)");
            check (r.begins == 1 && r.ends == 1, "one host gesture for the drag");
        }

        studio.getCircuitRow (4).onClick();
        check (juce::roundToInt (valueOf (processor, params::model)) == 4, "a circuit row selects the circuit");
        check (studio.getCircuitRow (4).getToggleState() && ! studio.getCircuitRow (0).getToggleState(), "only the selected row is lit");

        setParam (processor, params::lowCut, 20.0f);
        frames (*editor, 7);
        check (studio.findToggle (params::weight)->isDimmed(), "Weight is greyed out while Low Cut is off");
        setParam (processor, params::lowCut, 120.0f);
        frames (*editor, 7);
        check (! studio.findToggle (params::weight)->isDimmed(), "and lit normally with Low Cut on");

        auto& driveHead = *studio.findSlider (params::drive);
        auto& sideHead = *studio.findSlider (params::sideDrive);
        check (! studio.isShowingMidSide() && ! sideHead.isVisible() && driveHead.getLabel() == "DRIVE", "outside M/S the head is Drive alone");
        setParam (processor, params::stereoMode, 3.0f);
        frames (*editor, 1);
        check (studio.isShowingMidSide() && sideHead.isVisible() && driveHead.getLabel() == "MID" && sideHead.getLabel() == "SIDE",
               "in M/S the head splits into MID and SIDE");
        check (driveHead.getTitle() == "Mid drive" && sideHead.getTitle() == "Side drive"
                   && sideHead.getTooltip().contains ("offset from Drive in dB") && sideHead.getDescription() == sideHead.getTooltip(),
               "SIDE is announced as Side drive, an offset from Drive in dB");
        check (shows (driveHead, ui::tips::midDrive()) && shows (sideHead, ui::tips::sideDrive().withGesture (Tip::Gesture::reset)),
               "MID's and SIDE's tips, tagged Stereo M/S; the studio's SIDE resets but does not catch");
        check (tooltipsWithoutSections (*editor).isEmpty(), "studio, M/S: every tooltip has sections but the preset arrows, undo and redo");
        checkPlainTooltips (studio, "studio, M/S");
        sideHead.showTextEntry();
        setParam (processor, params::stereoMode, 0.0f);
        frames (*editor, 1);
        check (studio.isShowingMidSide() && sideHead.isVisible(), "the head waits while a value is typed into SIDE");
        for (auto* child : sideHead.getChildren())
            if (auto* f = dynamic_cast<juce::TextEditor*> (child); f != nullptr && f->onEscapeKey != nullptr)
                f->onEscapeKey();
        detail::pumpMessages();
        frames (*editor, 1);
        check (! sideHead.isVisible() && driveHead.getLabel() == "DRIVE" && driveHead.getTitle() == "Drive", "and back to Drive alone once it closes");
        check (shows (driveHead, ui::tips::drive()), "and Drive's tip with it");

        auto rowsNameTheirCircuit = true;
        for (int i = 0; i < 5; ++i)
            rowsNameTheirCircuit = rowsNameTheirCircuit && titledWithCircuit (studio.getCircuitRow (i), i);
        check (rowsNameTheirCircuit, "every circuit row's tip is titled with its circuit, tagged Circuit, with what it is good on");
        check (shows (*studio.findSlider (params::tone), ui::tips::tone()), "the studio's Tone does not catch");
        check (tipOf (*studio.findToggle (params::weight)).state == Tip::State::button && tipOf (*studio.findToggle (params::delta)).state == Tip::State::button,
               "the studio's toggles carry an On/Off tag");
        check (tooltipsWithoutSections (*editor).isEmpty(), "studio: every tooltip has sections but the preset arrows, undo and redo");

        studio.getMeters().setLevelsForSnapshot ({ -12.0f, -6.0f, -9.0f });
        check (studio.getMeters().getReadoutText().startsWith ("In -7.5 dB, Drive -1.5 dB, Out -4.5 dB"), "the meters read out In, Drive and Out");

        // The studio view opens in its final state: Side Drive and Weight need no frame first.
        setParam (processor, params::lowCut, 20.0f);
        setParam (processor, params::stereoMode, 3.0f);
        editor->setView (ui::ViewMode::panel);
        editor->setView (ui::ViewMode::studio);
        {
            auto& reopened = editor->getStudioPanel();
            check (reopened.isShowingMidSide() && reopened.findSlider (params::sideDrive)->isVisible()
                       && reopened.findToggle (params::weight)->isDimmed(), "the studio view opens with Side Drive shown and Weight greyed as they should be");
        }
        editor->setView (ui::ViewMode::panel);
        check (editor->getMainPanel().isShowingMidSide() && ! editor->getMainPanel().isCrossfading(), "the panel opens in the M/S layout without a crossfade");
        setParam (processor, params::stereoMode, 0.0f);
        setParam (processor, params::lowCut, 120.0f);
        frames (*editor, 14);
        check (editor->getViewMode() == ui::ViewMode::panel, "and back to the panel");
    }

    processor.getState().getParameter (params::drive)->removeListener (&rec);
    runEditorChecks (processor, *editor, scratch, { .pluginName = "Umber", .parameter = params::drive,
                                                    .lockableIds = ui::presetFormat().lockableIds, .setDeckOpen = {} });
    editor.reset();

    std::printf ("%s: %d failure(s)\n", failures == 0 ? "PASSED" : "FAILED", failures);
    return failures;
}
