#include "SelfTest.h"

#include "common/plugin/UiState.h"
#include "common/testing/EditorSelfTest.h"
#include "common/testing/UiTestKit.h"
#include "dsp/common/SeedCode.h"
#include "dsp/modules/glitch/GlitchPattern.h"
#include "plugin/PluginProcessor.h"
#include "ui/InkcapEditor.h"
#include "ui/Texts.h"
#include "ui/UiState.h"

namespace
{
using namespace myzel::testing;
using namespace inkcap;
using ui::Display;

void frames (InkcapEditor& editor, int n)
{
    static double t = 0.0;
    for (int i = 0; i < n; ++i)
        editor.animateFrame (t += 1.0 / 60.0);
}

bool near (float a, float b, float tolerance = 0.002f) { return std::abs (a - b) <= tolerance; }

juce::String seedOf (InkcapProcessor& p) { return p.getSeeds().code(); }

/** A click: down and up at a point, as the mouse would. */
void click (juce::Component& c, juce::Point<float> at, juce::ModifierKeys mods = {})
{
    c.mouseDown (makeEvent (c, at, mods));
    c.mouseUp (makeEvent (c, at, mods));
}

/** A drag from a point by a distance, in steps. */
void dragBy (juce::Component& c, juce::Point<float> from, juce::Point<float> delta, juce::ModifierKeys mods = {})
{
    c.mouseDown (makeEvent (c, from, mods));
    for (int i = 1; i <= 4; ++i)
        c.mouseDrag (makeEvent (c, from + delta * ((float) i / 4.0f), mods, 1, true));
    c.mouseUp (makeEvent (c, from + delta, mods, 1, true));
}

/** Types into the open inline dialog's text field and presses Return. */
bool confirmDialog (myzel::ui::InlineDialog& dialog, const juce::String& text)
{
    if (! dialog.isOpen())
        return false;

    for (auto* child : dialog.getChildren())
        if (auto* field = dynamic_cast<juce::TextEditor*> (child))
            field->setText (text, false);

    dialog.keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
    return true;
}

struct Gestures
{
    Gestures (InkcapProcessor& p, const char* id) : parameter (p.getState().getParameter (id)) { parameter->addListener (&recorder); }
    ~Gestures() { parameter->removeListener (&recorder); }
    bool one() const { return recorder.begins == 1 && recorder.ends == 1; }

    juce::AudioProcessorParameter* parameter;
    GestureRecorder recorder;
};

int menuItemTicked (const juce::PopupMenu& menu, int id)
{
    for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();)
        if (it.getItem().itemID == id)
            return it.getItem().isTicked ? 1 : 0;
    return -1;
}

/**
    Shift pressed, or let go, with a drag past the range's end: the value moves as soon as the pointer turns back.
    `up` is the way the value grows.
*/
void checkShiftPastTheEnd (juce::Component& c, juce::RangedAudioParameter& parameter, juce::Point<float> from, juce::Point<float> up, const juce::String& name)
{
    const juce::ModifierKeys shift (juce::ModifierKeys::shiftModifier);
    const auto to = [&] (float px, juce::ModifierKeys mods)
    {
        c.mouseDrag (makeEvent (c, from + up * px, mods, 1, true));
        return parameter.getValue();
    };
    const auto original = parameter.getValue();
    c.mouseDown (makeEvent (c, from, {}));
    const auto top = to (2000.0f, {}), pressed = to (2000.0f, shift), down = to (1940.0f, shift);
    check (near (top, 1.0f) && near (pressed, top) && down < top - 0.01f,
           (name + ": Shift pressed past the end, it moves as the pointer turns back (" + juce::String (top, 3) + " to " + juce::String (down, 3) + ")").toRawUTF8());
    const auto bottom = to (-6000.0f, shift), let = to (-6000.0f, {}), back = to (-5940.0f, {});
    check (near (bottom, 0.0f) && near (let, bottom) && back > bottom + 0.05f,
           (name + ": and let go there (" + juce::String (bottom, 3) + " to " + juce::String (back, 3) + ")").toRawUTF8());
    c.mouseUp (makeEvent (c, from, {}, 1, true));
    parameter.setValueNotifyingHost (original);
}

using myzel::ui::Tip;
using myzel::ui::tipOf;

// Every tooltip under root has sections (Inkcap has no one-line tooltips); returns those without.
juce::StringArray tooltipsWithoutSections (juce::Component& root)
{
    juce::StringArray missing;
    std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
    {
        if (dynamic_cast<myzel::ui::ManualCard*> (&c) != nullptr)
            return;

        if (auto* client = dynamic_cast<juce::TooltipClient*> (&c))
            if (const auto plain = client->getTooltip(); plain.isNotEmpty() && tipOf (c).isPlain())
                missing.add (plain);

        for (auto* child : c.getChildren())
            walk (*child);
    };
    walk (root);

    for (const auto& m : missing)
        std::printf ("  no sections: %s\n", m.toRawUTF8());

    return missing;
}

// The tip the editor's tooltip window shows for a component, a state tag resolved to On or Off.
Tip shownTip (juce::Component& c)
{
    return Tip::fromMarkup (myzel::ui::TipWindow::textFor (c, dynamic_cast<juce::TooltipClient&> (c).getTooltip()));
}

// A component carries this tip, and its tooltip is the tip's plain text.
bool carries (juce::Component& c, const Tip& tip)
{
    return tipOf (c) == tip && dynamic_cast<juce::TooltipClient&> (c).getTooltip() == tip.toPlainText();
}

/** A host transport, playing or stopped: the chain follows the song position only while it plays. */
struct TestPlayHead final : juce::AudioPlayHead
{
    bool playing = true;

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setIsPlaying (playing);
        info.setPpqPosition (8.0);
        info.setBpm (120.0);
        return info;
    }
};

void processSilence (InkcapProcessor& p)
{
    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    buffer.clear();
    p.processBlock (buffer, midi);
}

void checkScale (InkcapProcessor& p, InkcapEditor& editor)
{
    std::printf ("Window size\n");
    check (editor.getWidth() == ui::metrics::baseWidth && editor.getHeight() == ui::metrics::baseHeight, "opens at 928 x 568 (100 %)");

    editor.getDisplay().performMenuItem (Display::scaleItem + 3);
    check (editor.getWidth() == 1392 && editor.getHeight() == 852, "the settings menu's 150 % scales the face");
    check (near ((float) p.getUiState().getProperty (myzel::plugin::uistate::scale), 1.5f), "the scale is stored in the session");
    check (menuItemTicked (editor.getDisplay().settingsMenu(), Display::scaleItem + 3) == 1, "the menu ticks the size in use");

    editor.setScale (3.0f);
    check (near (editor.getScale(), 2.0f) && editor.getWidth() == 1856, "at most 200 %");
    editor.setScale (0.1f);
    check (near (editor.getScale(), 0.75f) && editor.getWidth() == 696 && editor.getHeight() == 426, "at least 75 %");

    editor.setScale (1.25f);
    {
        auto second = std::make_unique<InkcapEditor> (p);
        check (second->getWidth() == 1160 && second->getHeight() == 710, "a new editor opens at the session's scale");
    }
    editor.setScale (1.0f);
}

void checkPad (InkcapProcessor& p, InkcapEditor& editor)
{
    std::printf ("XY pad\n");
    auto& pad = editor.getDisplay().getPad();
    auto& c = editor.getController();
    setParam (p, params::damage, 50.0f);
    setParam (p, params::chaos, 25.0f);
    pad.update();
    c.getUndoManager().clearUndoHistory();

    {
        Gestures d (p, params::damage), ch (p, params::chaos);
        dragBy (pad, pad.puckCentre(), { 37.8f, -27.0f });   // a tenth of the travel each way
        check (near (valueOf (p, params::damage), 60.0f, 0.05f) && near (valueOf (p, params::chaos), 35.0f, 0.05f),
               "dragging the puck moves Damage right and Chaos up by the distance");
        check (d.one() && ch.one(), "a drag is one host gesture per parameter");
    }

    check (c.getUndoManager().canUndo(), "the drag is in the undo history");
    c.getUndoManager().undo();
    check (near (valueOf (p, params::damage), 50.0f) && near (valueOf (p, params::chaos), 25.0f), "one undo step takes back both");

    dragBy (pad, pad.puckCentre(), { 37.8f, 0.0f }, juce::ModifierKeys::shiftModifier);
    check (near (valueOf (p, params::damage), 52.0f, 0.05f), "Shift drags at a fifth of the speed");

    pad.mouseDoubleClick (makeEvent (pad, pad.puckCentre(), {}, 2));
    check (near (valueOf (p, params::damage), 0.0f) && near (valueOf (p, params::chaos), 0.0f), "double-click resets to 0 / 0");

    click (pad, pad.pointFor (0.8f, 0.3f));
    check (near (valueOf (p, params::damage), 80.0f, 0.1f) && near (valueOf (p, params::chaos), 30.0f, 0.1f),
           "a click away from the puck moves it there");

    setParam (p, params::damage, 50.0f);
    setParam (p, params::chaos, 50.0f);
    pad.update();
    checkOnePointer (pad, c.parameter (params::damage), pad.puckCentre(), { 4.0f, 0.0f }, "The pad");
    pad.update();
    checkShiftPastTheEnd (pad, c.parameter (params::damage), pad.puckCentre(), { 1.0f, 0.0f }, "Damage");
    checkShiftPastTheEnd (pad, c.parameter (params::chaos), pad.puckCentre(), { 0.0f, -1.0f }, "Chaos");
    setParam (p, params::damage, 80.0f);
    setParam (p, params::chaos, 30.0f);
    pad.update();

    dragBy (pad, pad.pointFor (0.8f, 0.3f), { 1000.0f, -1000.0f });
    check (near (valueOf (p, params::damage), 100.0f) && near (valueOf (p, params::chaos), 100.0f), "dragging past the edge stops at 100 %");

    setParam (p, params::damage, 50.0f);
    setParam (p, params::chaos, 50.0f);
    pad.keyPressed (juce::KeyPress (juce::KeyPress::rightKey));
    pad.keyPressed (juce::KeyPress (juce::KeyPress::upKey));
    pad.keyPressed (juce::KeyPress (juce::KeyPress::upKey, juce::ModifierKeys::shiftModifier, 0));
    check (near (valueOf (p, params::damage), 51.0f) && near (valueOf (p, params::chaos), 51.2f), "arrow keys move the puck (Shift: fine)");

    // Rings: tight at Chaos 0 or Damage 0, wide at both.
    auto ringWidth = [&] (float d, float ch)
    {
        setParam (p, params::damage, d);
        setParam (p, params::chaos, ch);
        pad.update();
        return pad.ringBounds (1).getWidth();
    };
    const auto calm = ringWidth (50.0f, 0.0f), wild = ringWidth (50.0f, 100.0f), clean = ringWidth (0.0f, 100.0f);
    check (wild > calm * 2.0f, "the contour rings widen with Chaos");
    check (near (clean, ringWidth (0.0f, 0.0f), 0.5f), "at Damage 0 the rings stay tight whatever Chaos says");

    // Accessibility: two sliders. Handlers exist only on the desktop, so this editor goes there.
    {
        auto onScreen = std::make_unique<InkcapEditor> (p);
        onScreen->addToDesktop (0);
        onScreen->setVisible (true);
        auto& shown = onScreen->getDisplay().getPad();

        auto* handler = shown.getAccessibilityHandler();
        check (handler != nullptr && handler->getRole() == juce::AccessibilityRole::group, "the pad is a group for screen readers");

        juce::StringArray sliders;
        juce::AccessibilityValueInterface* chaosValue = nullptr;
        for (auto* child : shown.getChildren())
            if (auto* h = child->getAccessibilityHandler(); h != nullptr && h->getRole() == juce::AccessibilityRole::slider)
            {
                sliders.add (child->getTitle());
                if (child->getTitle() == "Chaos")
                    chaosValue = h->getValueInterface();
            }
        check (sliders == juce::StringArray { "Damage", "Chaos" }, "with two sliders inside: Damage and Chaos");

        if (chaosValue != nullptr)
            chaosValue->setValue (0.42);
        check (near (valueOf (p, params::chaos), 42.0f), "a screen reader sets Chaos through its slider");

        onScreen->removeFromDesktop();
    }

    setParam (p, params::damage, 50.0f);
    setParam (p, params::chaos, 25.0f);
}

void checkSoftKeys (InkcapProcessor& p, InkcapEditor& editor)
{
    std::printf ("Soft keys\n");
    auto& d = editor.getDisplay();
    auto& c = editor.getController();

    d.getPresetsKey().onClick();
    frames (editor, 1);
    check (d.getPresetsPage().isVisible() && ! d.getPad().isVisible() && d.getPresetsKey().isLit(), "presets opens the browser over the display");
    d.getPresetsKey().onClick();
    frames (editor, 1);
    check (! d.getPresetsPage().isVisible() && d.getPad().isVisible(), "pressed again, it closes");

    // A/B through the a/b key.
    setParam (p, params::warbleAmount, 80.0f);
    d.getAbKey().onClick();
    check (c.getAb().getActiveSlot() == 1, "a/b switches to b");
    setParam (p, params::warbleAmount, 20.0f);
    d.getAbKey().onClick();
    check (c.getAb().getActiveSlot() == 0 && near (valueOf (p, params::warbleAmount), 80.0f), "and back to a, with a's sound");
    d.getAbKey().onClick();
    check (near (valueOf (p, params::warbleAmount), 20.0f), "b keeps its own sound");
    d.getAbKey().onSecondaryClick();
    d.getAbKey().onClick();
    check (near (valueOf (p, params::warbleAmount), 20.0f), "right-click copies the slot in use to the other");
    d.getAbKey().onClick();

    // Undo through the undo key.
    c.getUndoManager().clearUndoHistory();
    frames (editor, 1);
    check (! d.getUndoKey().isEnabled(), "undo is dimmed with nothing to undo");
    c.setPlain (params::crushAmount, 90.0f);
    frames (editor, 1);
    check (d.getUndoKey().isEnabled(), "an edit enables it");
    d.getUndoKey().onClick();
    check (near (valueOf (p, params::crushAmount), 50.0f), "undo takes the edit back");
    d.getUndoKey().onSecondaryClick();
    check (near (valueOf (p, params::crushAmount), 90.0f), "right-click on undo redoes");

    // Bypass: a listening switch, never an undo step.
    c.getUndoManager().clearUndoHistory();
    d.getBypassKey().onClick();
    frames (editor, 1);
    check (valueOf (p, params::bypass) > 0.5f && d.getBypassKey().isLit(), "bypass switches Bypass and lights in caution");
    check (! c.getUndoManager().canUndo(), "bypass is not an undo step");
    d.getBypassKey().onClick();

    // Settings: the mix lock.
    std::printf ("Settings menu: the mix lock\n");
    auto& pm = c.getPresets();
    d.performMenuItem (Display::mixLockItem);
    frames (editor, 1);
    auto& padlock = editor.getStrip().getMixLock();
    check (pm.isMixLocked() && editor.getStrip().getMix().isLocked() && padlock.isLocked(), "Lock Mix locks it, and the padlock at MIX lights");
    check (menuItemTicked (d.settingsMenu(), Display::mixLockItem) == 1, "the menu ticks it");
    setParam (p, params::mix, 40.0f);
    pm.load (0);
    check (near (valueOf (p, params::mix), 40.0f), "a preset load keeps Mix while locked");
    d.performMenuItem (Display::mixLockItem);
    pm.load (0);
    check (! pm.isMixLocked() && near (valueOf (p, params::mix), 100.0f), "unlocked, the preset sets Mix again");

    std::printf ("The padlock at MIX\n");
    frames (editor, 1);
    check (padlock.isVisible() && ! padlock.isLocked(), "it shows, dim, with the lock off");
    check (padlock.getWidth() >= myzel::ui::LockBadge::hitSize && padlock.getHeight() >= myzel::ui::LockBadge::hitSize,
           "its hit area is the kit's minimum");
    auto valueText = [&padlock]
    {
        const auto handler = padlock.createAccessibilityHandler();
        return handler->getValueInterface() != nullptr ? handler->getValueInterface()->getCurrentValueAsString() : juce::String();
    };
    check (padlock.createAccessibilityHandler()->getRole() == juce::AccessibilityRole::toggleButton && valueText() == "Off",
           "an accessible toggle, its value Off");
    {
        const auto centre = padlock.getLocalBounds().getCentre().toFloat();
        static_cast<juce::Component&> (padlock).mouseDown (makeEvent (padlock, centre, juce::ModifierKeys::leftButtonModifier));
        static_cast<juce::Component&> (padlock).mouseUp (makeEvent (padlock, centre, {}));
    }
    check (pm.isMixLocked() && padlock.isLocked() && padlock.createAccessibilityHandler()->getCurrentState().isChecked(), "a click locks the mix and lights it");
    check (menuItemTicked (d.settingsMenu(), Display::mixLockItem) == 1, "the menu ticks it");
    d.performMenuItem (Display::mixLockItem);
    frames (editor, 1);
    check (! pm.isMixLocked() && ! padlock.isLocked(), "the menu unlocks it, and the padlock follows");
    {
        auto& strip = editor.getStrip();
        auto& mix = strip.getMix();
        const auto hit = padlock.getHitArea();
        check (hit.getWidth() >= myzel::ui::LockBadge::hitSize && hit.getHeight() >= myzel::ui::LockBadge::hitSize,
               "its hit area is the kit's minimum");

        juce::Component* taken = nullptr;
        for (auto y = hit.getY(); y < hit.getBottom() && taken == nullptr; ++y)
            for (auto x = hit.getX(); x < hit.getRight() && taken == nullptr; ++x)
                if (auto* under = strip.getComponentAt (juce::Point<int> (x, y)); under != &padlock)
                    taken = under;
        check (taken == nullptr, "every point of it is the padlock's, none Mix's or another control's");

        padlock.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey));
        juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        frames (editor, 1);
        check (pm.isMixLocked() && padlock.isLocked() && valueText() == "On", "Space locks it, its value On");
        padlock.keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
        juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        frames (editor, 1);
        check (! pm.isMixLocked() && ! padlock.isLocked(), "and Return unlocks it");

        const auto traverser = mix.createKeyboardFocusTraverser();
        check (traverser->getNextComponent (&mix) == &padlock && traverser->getNextComponent (&padlock) == &strip.getOutput(),
               "Tab goes from Mix to the padlock, then to Output");

        mix.openTextEntry();
        check (! padlock.isVisible(), "it steps aside while Mix's text field is open (the field covers its hit area)");
        frames (editor, 1);
        check (! padlock.isVisible(), "and stays aside while the field is open");
        mix.getEntry().commitForTest (juce::String (valueOf (p, params::mix)));
        frames (editor, 1);
        check (padlock.isVisible(), "it returns when the field closes");
    }

    const auto matched = valueOf (p, params::match) > 0.5f;
    d.performMenuItem (Display::matchItem);
    check ((valueOf (p, params::match) > 0.5f) != matched, "Match loudness switches level matching");
    d.performMenuItem (Display::matchItem);

    d.performMenuItem (Display::bpmItem);
    check (confirmDialog (editor.getDialog(), "96") && near (valueOf (p, params::bpm), 96.0f), "the tempo without a host is typed in the dialog");
    d.performMenuItem (Display::bpmItem);
    confirmDialog (editor.getDialog(), "500");
    check (editor.getDialog().isOpen() && near (valueOf (p, params::bpm), 96.0f), "a tempo out of range keeps the dialog open");
    editor.getDialog().close();
}

void checkSeeds (InkcapProcessor& p, InkcapEditor& editor)
{
    std::printf ("Seeds\n");
    auto& d = editor.getDisplay();
    auto& c = editor.getController();
    auto& um = c.getUndoManager();

    d.performMenuItem (Display::seedCopyItem);
    check (juce::SystemClipboard::getTextFromClipboard() == seedOf (p), "Copy puts the code on the clipboard");

    juce::SystemClipboard::copyTextToClipboard ("3f2a91c7");
    d.performMenuItem (Display::seedPasteItem);
    check (seedOf (p) == "3F2A-91C7" && p.getSeeds().label().isEmpty(), "Paste takes a code as that seed");

    c.pasteSeed ("thrift");
    frames (editor, 1);
    check (seedOf (p) == "8719-8E02" && p.getSeeds().label() == "thrift", "a word hashes to its seed and becomes the label");
    check (d.getStatusLine().getSeedText().contains ("\"thrift\" 8719-8E02"), "the seed line shows the word and the code");

    c.pasteSeed ("   ");
    check (seedOf (p) == "8719-8E02" && c.getFlash().contains ("nothing"), "empty text changes nothing, and says so");

    um.undo();
    check (seedOf (p) == "3F2A-91C7", "undo takes a seed change back");
    um.redo();
    check (seedOf (p) == "8719-8E02", "and redo brings it again");

    juce::SystemClipboard::copyTextToClipboard ("0x00000001");
    d.keyPressed (juce::KeyPress ('v', juce::ModifierKeys::commandModifier, 0));
    check (seedOf (p) == "0000-0001", "Ctrl/Cmd+V on the display pastes");
    d.keyPressed (juce::KeyPress ('c', juce::ModifierKeys::commandModifier, 0));
    check (juce::SystemClipboard::getTextFromClipboard() == "0000-0001", "Ctrl/Cmd+C copies");

    d.performMenuItem (Display::seedWordItem);
    check (confirmDialog (editor.getDialog(), "mushroom")
               && seedOf (p) == juce::String (dsp::seedcode::format (dsp::seedcode::wordHash ("mushroom"))),
           "Type a word... seeds from the word");

    const auto before = seedOf (p);
    editor.getStrip().getReroll().triggerClick();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    check (seedOf (p) != before, "the Reroll pill draws a new seed");

    const auto history = p.getSeeds().history();
    check (history.size() >= 2, "the history keeps the seeds rerolls replaced");
    if (history.size() >= 2)
    {
        d.performMenuItem (Display::historyItem + 1);
        check (p.getSeeds().current() == history[1].seed, "a pick from the history brings that seed back");
    }

    // Lock: presets keep the seed.
    editor.getStrip().getLock().triggerClick();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    frames (editor, 1);
    const auto locked = seedOf (p);
    check (p.isSeedLocked() && editor.getStrip().getLock().isLit(), "the Lock pill locks the seed and lights its LED");
    c.getPresets().load (0);
    check (seedOf (p) == locked, "a preset load keeps a locked seed");
    d.performMenuItem (Display::seedLockItem);
    c.getPresets().load (0);
    check (! p.isSeedLocked() && seedOf (p) == "4393-0A3D", "unlocked, the preset brings its own");
    check (menuItemTicked (d.seedMenu(), Display::seedLockItem) == 0, "the seed menu shows the lock off");
}

void checkModules (InkcapProcessor& p, InkcapEditor& editor)
{
    std::printf ("Module rows, pages and keys\n");
    auto& d = editor.getDisplay();
    auto& c = editor.getController();
    resetParams (p);
    frames (editor, 1);

    auto& row = d.getModuleList().getRow (Module::crush);
    click (row, row.dotArea().getCentre());
    check (valueOf (p, params::crushOn) < 0.5f, "a click on a row's dot switches the module");
    click (row, row.dotArea().getCentre());

    {
        Gestures g (p, params::crushAmount);
        dragBy (row, row.barArea().getCentre(), { row.barArea().getWidth() * 0.2f, 0.0f });
        check (near (valueOf (p, params::crushAmount), 70.0f, 0.2f) && g.one(), "dragging a row sets its Amount, one gesture");
    }
    checkOnePointer (row, c.parameter (params::crushAmount), row.barArea().getCentre(), { 8.0f, 0.0f }, "A module row");
    checkShiftPastTheEnd (row, c.parameter (params::crushAmount), row.barArea().getCentre(), { 1.0f, 0.0f }, "A module row");
    {
        // A second finger's tap on the dot or the row, while the first holds the row.
        const auto finger = secondPointer();
        const auto bar = row.barArea().getCentre(), dot = row.dotArea().getCentre();
        const auto on = valueOf (p, params::crushOn);
        row.mouseDown (makeEvent (row, bar, {}));
        for (const auto at : { dot, bar })
        {
            row.mouseDown (pointerAt (finger, row, at, at, false));
            row.mouseUp (pointerAt (finger, row, at, at, false));
        }
        check (near (valueOf (p, params::crushOn), on) && d.getModuleList().isVisible(), "a second finger's tap on a held row does nothing");
        row.mouseUp (makeEvent (row, bar.translated (0.0f, 400.0f), {}));
    }
    row.openAmountEntry();
    row.getEntry().commitForTest ("33");
    check (near (valueOf (p, params::crushAmount), 33.0f), "the Amount takes a typed value");
    setParam (p, params::crushAmount, 33.4f);
    row.openAmountEntry();
    row.getEntry().commitForTest ("33");
    check (near (valueOf (p, params::crushAmount), 33.4f), "Return on the shown value keeps the exact one");
    row.openAmountEntry();
    row.getEntry().commitForTest ("33.2");
    check (near (valueOf (p, params::crushAmount), 33.2f), "a typed value finer than the read-out counts");
    setParam (p, params::crushAmount, 33.0f);
    check (d.getModuleList().isVisible(), "neither opens the page");

    click (row, row.barArea().getCentre().withX (60.0f));
    frames (editor, 1);
    auto& page = d.getModulePage();
    check (page.isVisible() && page.getModule() == Module::crush && ! d.getModuleList().isVisible(), "a click on the row opens its page");
    check ((int) p.getUiState().getProperty (ui::uistate::modulePage) == (int) Module::crush, "the page is stored in the session");

    page.getTab ((int) CrushType::valve)->onClick();
    check ((int) valueOf (p, params::crushType) == (int) CrushType::valve, "a type tab sets the type");
    frames (editor, 1);
    check (page.getTab ((int) CrushType::valve)->isLit() && ! page.getTab (0)->isLit(), "the tab in use is lit");

    setParam (p, params::damage, 100.0f);
    frames (editor, 1);
    check (page.getCaption() == "damage 100 brings it to 33 %", "the caption says what Damage makes of the module");
    setParam (p, params::damage, 0.0f);
    frames (editor, 1);
    check (page.getCaption().startsWith ("damage 0"), "at Damage 0 it says the module does nothing yet");
    setParam (p, params::damage, 50.0f);

    auto* tone = page.findRow (params::crushTone);
    check (tone != nullptr && tone->getKind() == ui::ValueRow::Kind::bipolar, "Tone is a bipolar row");
    if (tone != nullptr)
    {
        tone->openTextEntry();
        tone->getEntry().commitForTest ("dark 40");
        check (near (valueOf (p, params::crushTone), -40.0f) && tone->getValueText() == "dark 40", "typed \"dark 40\" reads back as dark 40");
        tone->openTextEntry();
        tone->getEntry().commitForTest ("loud");
        check (near (valueOf (p, params::crushTone), -40.0f), "text that does not parse changes nothing");
        tone->mouseDown (makeEvent (*tone, tone->barArea().getCentre(), juce::ModifierKeys::altModifier));
        tone->mouseUp (makeEvent (*tone, tone->barArea().getCentre(), juce::ModifierKeys::altModifier));
        check (near (valueOf (p, params::crushTone), 0.0f), "Alt-click returns a row to its default");
        checkOnePointer (*tone, c.parameter (params::crushTone), tone->barArea().getCentre(), { 8.0f, 0.0f }, "A page's row");
        checkShiftPastTheEnd (*tone, c.parameter (params::crushTone), tone->barArea().getCentre(), { 1.0f, 0.0f }, "A page's row");
    }

    page.getOnKey().onClick();
    check (valueOf (p, params::crushOn) < 0.5f, "the page's on key switches the module");
    page.getOnKey().onClick();

    page.getBackKey().onClick();
    frames (editor, 1);
    check (! page.isVisible() && d.getModuleList().isVisible(), "back returns to the module list");

    // Glitch's page: rows, the rate's steps, and the events beside the pad.
    d.openModulePage ((int) Module::glitch);
    frames (editor, 1);
    check (! d.getWear().isVisible() && page.getEvents().isVisible(), "Glitch's page shows its events where the wear matrix was");

    if (auto* rate = page.findRow (params::glitchRate))
    {
        rate->openTextEntry();
        rate->getEntry().commitForTest ("1/32");
        check ((int) valueOf (p, params::glitchRate) == 10, "Rate takes a note value");
        Gestures g (p, params::glitchRate);
        dragBy (*rate, rate->barArea().getCentre(), { -rate->barArea().getWidth() / 11.0f * 3.0f, 0.0f });
        check ((int) valueOf (p, params::glitchRate) == 7 && g.one(), "dragging Rate moves in whole steps");
    }

    if (auto* length = page.findRow (params::glitchLength))
    {
        Gestures g (p, params::glitchLength);
        dragBy (*length, length->barArea().getCentre(), { length->barArea().getWidth() * 0.25f, 0.0f });
        check (near (valueOf (p, params::glitchLength), 75.0f, 0.5f) && g.one(), "dragging a row moves its value by the distance, one gesture");
        length->keyPressed (juce::KeyPress (juce::KeyPress::leftKey));
        check (near (valueOf (p, params::glitchLength), 74.0f, 0.5f), "arrow keys step a row");
    }

    // The events are glitch::eventAt's for the window shown.
    setParam (p, params::glitchOn, 1.0f);
    setParam (p, params::glitchAmount, 100.0f);
    setParam (p, params::damage, 100.0f);
    setParam (p, params::chaos, 0.0f);
    frames (editor, 1);
    auto& events = page.getEvents();
    const auto s = p.readSettings();
    const auto pattern = dsp::glitch::patternFor (s.glitch, s.damage, s.chaos);
    int expected = 0;
    for (auto k = pattern.grid.firstSlotFrom (events.getWindowStart()); pattern.grid.slotStart (k) < events.getWindowStart() + events.getWindowBeats(); ++k)
        if (dsp::glitch::eventAt (p.getSeeds().current(), pattern, k))
            ++expected;
    int shownInWindow = 0;
    for (const auto& e : events.getEvents())
        if (e.startBeat >= events.getWindowStart())
            ++shownInWindow;
    check (expected > 0 && shownInWindow == expected, "the event view shows exactly the events eventAt gives for its bars");

    setParam (p, params::damage, 0.0f);
    frames (editor, 1);
    check (events.getEvents().empty(), "at Damage 0 nothing fails");

    d.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
    frames (editor, 1);
    check (! page.isVisible(), "Escape closes a page");

    // Warble's Sync is a switch row.
    d.openModulePage ((int) Module::warble);
    if (auto* sync = page.findRow (params::warbleSync))
    {
        click (*sync, sync->getLocalBounds().toFloat().getCentre());
        frames (editor, 1);
        check (valueOf (p, params::warbleSync) > 0.5f, "a click on Sync switches it");
        const auto finger = secondPointer();
        const auto at = sync->barArea().getCentre();
        sync->mouseDown (makeEvent (*sync, at, {}));
        sync->mouseDown (pointerAt (finger, *sync, at, at, false));
        sync->mouseUp (pointerAt (finger, *sync, at, at, false));
        check (valueOf (p, params::warbleSync) > 0.5f, "a second finger's tap on it while it is held does nothing");
        sync->mouseUp (makeEvent (*sync, at, {}));
        check (valueOf (p, params::warbleSync) < 0.5f, "and the first's release switches it");
        setParam (p, params::warbleSync, 1.0f);
        check (page.findRow (params::warbleRate)->getValueText().contains ("/"), "Rate then reads as a note value");
    }
    d.openModulePage (-1);

    // The strip.
    auto& strip = editor.getStrip();
    c.getUndoManager().clearUndoHistory();
    strip.getKey (Module::bits).triggerClick();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    check (valueOf (p, params::bitsOn) > 0.5f, "a module key switches its module");
    c.getUndoManager().undo();
    check (valueOf (p, params::bitsOn) < 0.5f, "one undo step");

    auto& mix = strip.getMix();
    {
        Gestures g (p, params::mix);
        setParam (p, params::mix, 50.0f);
        dragBy (mix, mix.knobArea().getCentre(), { 0.0f, -40.0f });
        check (near (valueOf (p, params::mix), 70.0f, 0.2f) && g.one(), "dragging MIX up 40 px adds a fifth, one gesture");
    }
    mix.mouseEnter (makeEvent (mix, mix.knobArea().getCentre(), {}));
    check (c.getHint().startsWith ("mix 70"), "MIX lends its read-out to the status line");
    mix.mouseExit (makeEvent (mix, mix.knobArea().getCentre(), {}));
    mix.mouseDoubleClick (makeEvent (mix, mix.knobArea().getCentre(), {}, 2));
    check (near (valueOf (p, params::mix), 100.0f), "double-click returns MIX to its default");

    setParam (p, params::mix, 50.0f);
    mix.update();
    checkOnePointer (mix, c.parameter (params::mix), mix.knobArea().getCentre(), { 0.0f, -10.0f }, "MIX");
    checkShiftPastTheEnd (mix, c.parameter (params::mix), mix.knobArea().getCentre(), { 0.0f, -1.0f }, "MIX");
    setParam (p, params::mix, 100.0f);

    auto& out = strip.getOutput();
    out.openTextEntry();
    out.getEntry().commitForTest ("-6");
    check (near (valueOf (p, params::output), -6.0f), "OUT takes a typed value in dB");

    // The wear matrix lights with Damage.
    auto& wear = d.getWear();
    for (const auto& [damage, lit] : { std::pair { 0.0f, 0 }, { 50.0f, 48 }, { 100.0f, 96 } })
    {
        setParam (p, params::damage, damage);
        wear.update();
        check (wear.litDots() == lit, (juce::String ("wear at Damage ") + juce::String (damage, 0) + ": " + juce::String (lit) + " dots lit").toRawUTF8());
    }
    resetParams (p);
}

void checkPresets (InkcapProcessor& p, InkcapEditor& editor, const ScratchSession& scratch)
{
    std::printf ("Presets page\n");
    auto& d = editor.getDisplay();
    auto& page = d.getPresetsPage();
    auto& pm = editor.getController().getPresets();
    auto& dialog = editor.getDialog();

    check (pm.getUserPresetDirectory() == scratch.getPresetDirectory(), "user presets live in the scratch folder");
    d.setPresetsOpen (true);
    pm.load (0);
    frames (editor, 1);

    setParam (p, params::roomOn, 1.0f);
    p.getSeeds().paste ("selftest");
    page.getSaveAsKey().onClick();
    check (confirmDialog (dialog, "Selftest A") && ! dialog.isOpen(), "save as asks for a name and saves");
    frames (editor, 1);
    check (scratch.getPresetDirectory().getChildFile ("Selftest A.xml").existsAsFile(), "the file lands in the user folder");
    check (pm.isCurrentUserPreset() && pm.getCurrentName() == "Selftest A", "and becomes the current preset");

    const auto xml = juce::parseXML (scratch.getPresetDirectory().getChildFile ("Selftest A.xml"));
    check (xml != nullptr && xml->getStringAttribute ("seed") == seedOf (p), "the preset keeps the seed");

    page.setCategory ("User");
    check (page.getVisible().size() == 1, "the user category lists it alone");
    page.setCategory ({});
    page.setSearch ("selftest");
    check (page.getVisible().size() == 1, "the search finds it by name");
    page.setSearch ({});

    setParam (p, params::roomAmount, 90.0f);
    frames (editor, 1);
    check (page.getSaveKey().isEnabled(), "save is offered for a changed user preset");
    page.getSaveKey().onClick();
    check (! pm.isModified(), "save writes the changes");

    page.getRenameKey().onClick();
    check (confirmDialog (dialog, "Selftest B") && scratch.getPresetDirectory().getChildFile ("Selftest B.xml").existsAsFile()
               && ! scratch.getPresetDirectory().getChildFile ("Selftest A.xml").existsAsFile(),
           "rename renames the file");

    // A click on a row loads it and keeps the page open (the list paints its rows: find the row's component).
    // The list follows the current preset to the end of the factory set: back to the top for Init's row.
    pm.load ((int) pm.getEntries().size() - 1);
    frames (editor, 1);
    page.getList().scrollToEnsureRowIsOnscreen (0);
    frames (editor, 1);
    auto* content = page.getList().getViewport()->getViewedComponent();
    auto* initRow = content != nullptr ? content->getComponentAt (juce::Point<int> (20, (int) ui::PresetsPage::rowHeight / 2)) : nullptr;
    check (initRow != nullptr && initRow != content, "the list shows its rows");
    if (initRow != nullptr && initRow != content)
    {
        click (*initRow, initRow->getLocalBounds().toFloat().getCentre());
        check (pm.getCurrentIndex() == 0 && page.isVisible(), "a click on a row loads it, the page stays");
    }

    pm.load ((int) pm.getEntries().size() - 1);
    page.getDeleteKey().onClick();
    check (confirmDialog (dialog, {}) && ! scratch.getPresetDirectory().getChildFile ("Selftest B.xml").existsAsFile(), "delete removes the file");

    d.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
    frames (editor, 1);
    check (! page.isVisible(), "Escape closes the browser");
}

void checkSession (InkcapProcessor& p, InkcapEditor& editor)
{
    std::printf ("Session\n");
    auto& d = editor.getDisplay();
    d.openModulePage ((int) Module::room);

    juce::MemoryBlock withRoom;
    p.getStateInformation (withRoom);
    d.openModulePage (-1);
    frames (editor, 1);

    p.setStateInformation (withRoom.getData(), (int) withRoom.getSize());
    frames (editor, 1);
    check (d.getModulePage().isVisible() && d.getModulePage().getModule() == Module::room, "a restored session opens its page");

    auto second = std::make_unique<InkcapEditor> (p);
    check (second->getDisplay().getModulePage().isVisible(), "so does a new editor on it");
    second.reset();
    d.openModulePage (-1);
}

void checkTooltips (InkcapProcessor& p, InkcapEditor& editor)
{
    std::printf ("Tooltips\n");
    namespace tips = ui::tips;
    auto& d = editor.getDisplay();
    auto& c = editor.getController();
    auto& strip = editor.getStrip();
    frames (editor, 1);

    check (carries (d.getPresetsKey(), tips::presets()) && carries (d.getAbKey(), tips::ab()) && carries (d.getUndoKey(), tips::undo())
               && carries (d.getBypassKey(), tips::bypass()) && carries (d.getSettingsKey(), tips::settings())
               && carries (d.getPresetButton(), tips::preset()),
           "the soft keys and the preset name carry their tips, titled, the tooltip their plain text");
    check (carries (strip.getLock(), tips::lock()) && carries (strip.getReroll(), tips::reroll()), "and the Lock and Reroll pills theirs");
    check (d.getUndoKey().getTooltip() == "Undo the last change. Right-click to redo. Manual: Presets."
               && d.getAbKey().getTooltip() == "Switch between two settings to compare them. Right-click to copy this one to the other. Manual: Presets.",
           "the keys' second action (right-click) stays in their plain text");

    auto& bypass = d.getBypassKey();
    check (shownTip (bypass).tagText() == "Off" && shownTip (bypass).title == "Bypass", "bypass: the tooltip window tags it Off");
    bypass.onClick();
    frames (editor, 1);
    check (shownTip (bypass).tagText() == "On" && bypass.getTooltip() == tips::bypass().toPlainText(), "On while bypassed, the plain text unchanged");
    bypass.onClick();
    frames (editor, 1);
    check (shownTip (bypass).tagText() == "Off", "and Off again");

    auto& lock = strip.getLock();
    check (shownTip (lock).tagText() == "Off", "Lock: tagged Off");
    lock.triggerClick();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    frames (editor, 1);
    check (p.isSeedLocked() && shownTip (lock).tagText() == "On", "On while the seed is locked");
    lock.triggerClick();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    frames (editor, 1);
    check (! p.isSeedLocked() && shownTip (lock).tagText() == "Off", "and Off again");

    auto& padlock = strip.getMixLock();
    check (carries (padlock, tips::mixLockOff()) && shownTip (padlock).tagText() == "Off", "the padlock at MIX: the unlocked tip, tagged Off");
    d.performMenuItem (Display::mixLockItem);
    frames (editor, 1);
    check (c.getPresets().isMixLocked() && carries (padlock, tips::mixLockOn()) && shownTip (padlock).tagText() == "On",
           "locked from the menu: the locked tip, tagged On");
    d.performMenuItem (Display::mixLockItem);
    frames (editor, 1);
    check (carries (padlock, tips::mixLockOff()), "unlocked: the unlocked tip again");

    // The seed line's tip follows its clock: sync while the host plays, free while it is stopped.
    auto& seed = d.getStatusLine().getSeedButton();
    TestPlayHead head;
    p.setPlayHead (&head);
    p.prepareToPlay (48000.0, 512);
    processSilence (p);
    frames (editor, 1);
    check (carries (seed, tips::seed (true)) && tipOf (seed).tag == tips::syncTag && seed.getTooltip().startsWith ("Sync. ")
               && seed.getTooltip().contains ("song position"),
           "the seed line while the host plays: tagged Sync, the song position in its context and plain text");
    head.playing = false;
    processSilence (p);
    frames (editor, 1);
    check (carries (seed, tips::seed (false)) && tipOf (seed).tag == tips::freeTag && seed.getTooltip().startsWith ("Free. ")
               && seed.getTooltip().contains ("runs on its own"),
           "stopped: tagged Free, the grid running on its own");
    p.setPlayHead (nullptr);

    // Every page the display shows, and the tooltip window showing a tip in sections.
    auto everyPage = true;
    for (int m = -1; m < numModules; ++m)
    {
        d.openModulePage (m);
        frames (editor, 1);
        everyPage = tooltipsWithoutSections (editor).isEmpty() && everyPage;
    }
    d.setPresetsOpen (true);
    frames (editor, 1);
    everyPage = tooltipsWithoutSections (editor).isEmpty() && everyPage;
    d.setPresetsOpen (false);
    d.openModulePage (-1);
    frames (editor, 1);
    check (everyPage, "on the main page, every module page and the browser, every tooltip has sections");

    myzel::ui::TipWindow* window = nullptr;
    std::function<void (juce::Component&)> find = [&] (juce::Component& comp)
    {
        if (auto* w = dynamic_cast<myzel::ui::TipWindow*> (&comp))
            window = w;
        for (auto* child : comp.getChildren())
            find (*child);
    };
    find (editor);
    const auto shown = myzel::ui::TipWindow::textFor (seed, seed.getTooltip());
    check (window != nullptr && Tip::isMarkup (shown) && Tip::fromMarkup (shown) == tipOf (seed),
           "the face's tooltip window is the kit's, and shows the seed line's tip in sections");
}

} // namespace

// An editor closed in mid-drag ends the drag's gesture.
void checkClosedMidDrag (InkcapProcessor& p)
{
    std::printf ("Closed in mid-drag\n");
    resetParams (p);
    const auto close = [&p] (const char* name, const char* id, const std::function<juce::Component* (InkcapEditor&)>& find, juce::Point<float> by)
    {
        Gestures g (p, id);
        {
            InkcapEditor editor (p);
            frames (editor, 2);
            auto& c = *find (editor);
            const auto* pad = dynamic_cast<ui::XyPad*> (&c);
            const auto from = pad != nullptr ? pad->puckCentre() : c.getLocalBounds().toFloat().getCentre();
            c.mouseDown (makeEvent (c, from, {}));
            c.mouseDrag (makeEvent (c, from + by, {}, 1, true));
        }
        check (g.one(), (juce::String (name) + ": the gesture ends (" + juce::String (g.recorder.begins) + " begun, " + juce::String (g.recorder.ends)
                         + " ended)").toRawUTF8());
    };
    close ("the pad", params::damage, [] (InkcapEditor& e) { return &e.getDisplay().getPad(); }, { 20.0f, 0.0f });
    close ("a module row", params::crushAmount, [] (InkcapEditor& e) { return &e.getDisplay().getModuleList().getRow (Module::crush); }, { 20.0f, 0.0f });
    close ("a page's row", params::crushTone, [] (InkcapEditor& e)
    {
        e.getDisplay().openModulePage ((int) Module::crush);
        frames (e, 1);
        return e.getDisplay().getModulePage().findRow (params::crushTone);
    }, { 20.0f, 0.0f });
    close ("MIX", params::mix, [] (InkcapEditor& e) { return &e.getStrip().getMix(); }, { 0.0f, 20.0f });
    resetParams (p);
}

int runUiSelfTest (const ScratchSession& scratch)
{
    failures = 0;

    // On the heap: the chain's buffers are too large for the stack.
    auto processor = std::make_unique<InkcapProcessor>();
    auto& p = *processor;
    auto editor = std::make_unique<InkcapEditor> (p);
    editor->setVisible (true);
    frames (*editor, 2);

    checkScale (p, *editor);
    checkPad (p, *editor);
    checkSoftKeys (p, *editor);
    checkSeeds (p, *editor);
    checkModules (p, *editor);
    checkPresets (p, *editor, scratch);
    checkSession (p, *editor);
    checkTooltips (p, *editor);
    checkPlainTooltips (*editor, "glass face");
    checkManualContrast();

    TipManualSpec grown;
    grown.views.push_back ({ "glass face", [] {} });
    grown.sizes.push_back ({ "75 %", [&editor] { editor->setScale (ui::metrics::minScale); } });
    grown.sizes.push_back ({ "100 %", [&editor] { editor->setScale (1.0f); } });
    grown.dragControl = [&editor]() -> juce::Component* { return &editor->getStrip().getMix(); };
    grown.dragged = p.getState().getParameter (editor->getStrip().getMix().getParameterId());
    grown.tips = &editor->getTipWindow();
    checkTipManual (*editor, editor->getTipManual(), grown);

    editor.reset();
    checkClosedMidDrag (p);
    std::printf ("%s: %d failure%s\n", failures == 0 ? "PASS" : "FAIL", failures, failures == 1 ? "" : "s");
    return failures;
}
