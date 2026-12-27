#pragma once

#include "common/plugin/StartWet.h"
#include "common/plugin/UiState.h"
#include "common/testing/HostKeyTest.h"
#include "common/testing/ScratchSession.h"
#include "common/testing/TipManualChecks.h"
#include "common/testing/UiTestKit.h"
#include "common/ui/InlineDialog.h"
#include "common/ui/LampButton.h"
#include "common/ui/ManualSectionView.h"
#include "common/ui/PluginEditor.h"

#include <algorithm>
#include <thread>

namespace myzel::testing
{

/** What the shared editor checks need to know about a plugin. */
struct EditorCheckSpec
{
    juce::String pluginName;          // the default-view setting's name
    const char* parameter = nullptr;  // a sound parameter the checks edit; not a lockable one
    juce::StringArray lockableIds;    // the plugin's PresetFormat::lockableIds
    std::function<void (bool open)> setDeckOpen;   // the panel's Advanced deck, where it has one: the grown Tip's checks open it
};

namespace detail
{
    inline juce::RangedAudioParameter& param (plugin::PresetHost& host, const juce::String& id)
    {
        return *host.getState().getParameter (id);
    }

    /** Moves a parameter well away from where it is (works for bools and choices too). */
    inline void nudge (plugin::PresetHost& host, const juce::String& id)
    {
        auto& p = param (host, id);
        p.setValueNotifyingHost (p.getValue() < 0.5f ? 0.9f : 0.1f);
    }

    inline std::vector<float> valuesOf (plugin::PresetHost& host, const juce::StringArray& ids)
    {
        std::vector<float> values;

        for (const auto& id : ids)
            values.push_back (param (host, id).getValue());

        return values;
    }

    inline juce::String namesOf (plugin::PresetHost& host, const juce::StringArray& ids)
    {
        juce::StringArray names;

        for (const auto& id : ids)
            names.add (param (host, id).getName (64));

        return names.joinIntoString (" and ");
    }

    /** 1 if the menu ticks the item, 0 if not, -1 if it has no such item. */
    inline int menuItemTicked (const juce::PopupMenu& menu, int id)
    {
        for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();)
            if (it.getItem().itemID == id)
                return it.getItem().isTicked ? 1 : 0;

        return -1;
    }

    inline void click (juce::Component& c)
    {
        const auto centre = c.getLocalBounds().getCentre().toFloat();
        c.mouseDown (makeEvent (c, centre, juce::ModifierKeys::leftButtonModifier));
        c.mouseUp (makeEvent (c, centre, {}));
    }

    inline void pumpMessages()
    {
        // Needs JUCE_MODAL_LOOPS_PERMITTED=1 in the tool's build.
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    }

    /** A key press as the focused component gets it; Button::triggerClick() posts, so the click lands after pumpMessages(). */
    inline void press (juce::Component& c, int keyCode)
    {
        c.keyPressed (juce::KeyPress (keyCode));
        pumpMessages();
    }

    /** The first control of the view that takes the mouse at a point of the area (view coordinates). */
    inline juce::Component* controlIn (juce::Component& view, juce::Rectangle<int> area)
    {
        for (auto y = area.getY(); y < area.getBottom(); ++y)
            for (auto x = area.getX(); x < area.getRight(); ++x)
                if (auto* c = view.getComponentAt (juce::Point<int> (x, y)); c != nullptr && c != &view)
                    return c;

        return nullptr;
    }

    inline juce::TextEditor* findTextEditor (juce::Component& c)
    {
        for (auto* child : c.getChildren())
        {
            if (auto* ed = dynamic_cast<juce::TextEditor*> (child))
                return ed;

            if (auto* ed = findTextEditor (*child))
                return ed;
        }

        return nullptr;
    }

    /** Opens the Mix control's text field (a panel knob or a studio row) and returns its bounds in view coordinates. */
    inline juce::Rectangle<int> mixEntryBounds (juce::Component& view, juce::Component& mix)
    {
        if (auto* knob = dynamic_cast<ui::Knob*> (&mix))
            knob->mouseDown (makeEvent (*knob, knob->getLocalBounds().getCentre().toFloat(), juce::ModifierKeys::altModifier));
        else if (auto* slider = dynamic_cast<ui::StudioSlider*> (&mix))
            slider->showTextEntry();

        auto* ed = findTextEditor (mix);
        return ed != nullptr ? view.getLocalArea (ed->getParentComponent(), ed->getBounds()) : juce::Rectangle<int>();
    }

    /** A plain click on the bar or the knob closes the text field. */
    inline void closeMixEntry (juce::Component& mix)
    {
        const auto at = dynamic_cast<ui::StudioSlider*> (&mix) != nullptr ? dynamic_cast<ui::StudioSlider&> (mix).barArea().getCentre()
                                                                         : mix.getLocalBounds().getCentre().toFloat();
        mix.mouseDown (makeEvent (mix, at, juce::ModifierKeys::leftButtonModifier));
        mix.mouseUp (makeEvent (mix, at, {}));
    }

    inline bool comesRightAfter (const std::vector<juce::Component*>& order, const juce::Component* first, const juce::Component* second)
    {
        const auto at = std::find (order.begin(), order.end(), first);
        return at != order.end() && std::next (at) != order.end() && *std::next (at) == second;
    }
}

/** User presets go to the scratch folder: save, rename, delete; SAVE in the header; stepping. */
inline void checkUserPresets (plugin::PresetHost& host, ui::PluginEditor& editor, const ScratchSession& scratch,
                              const EditorCheckSpec& spec)
{
    std::printf ("User presets\n");
    auto& presets = editor.getController().getPresets();
    auto& header = editor.getHeader();
    const auto folder = scratch.getPresetDirectory();

    check (presets.getUserPresetDirectory() == folder, "user presets live in the scratch folder");

    presets.load (0);
    header.refresh();
    check (! presets.isModified(), "freshly loaded preset is not modified");
    check (! header.getSaveButton().isVisible(), "no SAVE without changes");

    detail::nudge (host, spec.parameter);
    header.refresh();
    check (presets.isModified(), "editing marks the preset modified");
    check (header.getSaveButton().isVisible(), "SAVE appears with unsaved changes");

    const auto saved = presets.saveUserPreset ("Selftest Preset");
    check (saved.wasOk() && presets.isCurrentUserPreset(), "save user preset");
    check (folder.getChildFile ("Selftest Preset.xml").existsAsFile(), "user preset written to the scratch folder");

    const auto idx = presets.getCurrentIndex();
    check (presets.renameUserPreset (idx, "Selftest Renamed").wasOk() && presets.getCurrentName() == "Selftest Renamed",
           "rename user preset");
    check (folder.getChildFile ("Selftest Renamed.xml").existsAsFile() && ! folder.getChildFile ("Selftest Preset.xml").exists(),
           "the file is renamed in the scratch folder");
    check (presets.deleteUserPreset (presets.getCurrentIndex()).wasOk(), "delete user preset");
    check (! presets.userPresetExists ("Selftest Renamed")
           && folder.findChildFiles (juce::File::findFiles, false, "*" + plugin::PresetManager::fileExtension).isEmpty(),
           "file is gone");

    presets.load (0);
    presets.step (1);
    check (presets.getCurrentIndex() == 1, "next preset");
    presets.step (-2);
    check (presets.getCurrentIndex() == (int) presets.getEntries().size() - 1, "previous preset wraps around");
    presets.load (0);
}

/** A/B: each slot recalls its own sound, and the active slot copies to the other. */
inline void checkAbCompare (plugin::PresetHost& host, ui::PluginEditor& editor, const EditorCheckSpec& spec)
{
    std::printf ("A/B compare\n");
    auto& ab = editor.getController().getAb();
    auto& p = detail::param (host, spec.parameter);
    auto near = [&p] (float v) { return std::abs (p.getValue() - v) < 0.01f; };

    ab.selectSlot (0);
    p.setValueNotifyingHost (0.2f);
    const auto a = p.getValue();
    ab.selectSlot (1);
    p.setValueNotifyingHost (0.8f);
    const auto b = p.getValue();
    ab.selectSlot (0);
    check (near (a), "A recalls its own setting");
    ab.selectSlot (1);
    check (near (b), "B recalls its own setting");
    ab.copyActiveToOther();
    ab.selectSlot (0);
    check (near (b), "copy B to A");
}

/** The mix lock: preset loads and A/B leave the lockable parameters alone, and so does the modified dot. */
inline void checkMixLock (plugin::PresetHost& host, ui::PluginEditor& editor, const EditorCheckSpec& spec)
{
    std::printf ("Mix lock\n");
    auto& presets = editor.getController().getPresets();
    auto& ab = editor.getController().getAb();
    const auto& ids = spec.lockableIds;
    const auto names = detail::namesOf (host, ids);
    auto nudgeAll = [&] { for (const auto& id : ids) detail::nudge (host, id); };

    check (presets.canLockMix() && ! ids.isEmpty(), "the plugin has lockable parameters");

    presets.setMixLocked (false);
    presets.load (1);
    const auto loaded = detail::valuesOf (host, ids);
    nudgeAll();
    presets.load (1);
    check (detail::valuesOf (host, ids) == loaded, ("unlocked, a preset load sets " + names).toRawUTF8());

    nudgeAll();
    const auto kept = detail::valuesOf (host, ids);
    presets.setMixLocked (true);
    check (presets.isMixLocked() && (bool) host.getUiState().getProperty (plugin::uistate::mixLock), "the lock is stored in the session");
    presets.load (1);
    check (detail::valuesOf (host, ids) == kept, ("locked, a preset load leaves " + names + " alone").toRawUTF8());

    nudgeAll();
    check (! presets.isModified(), ("the modified dot ignores " + names + " while locked").toRawUTF8());

    const auto beforeAb = detail::valuesOf (host, ids);
    ab.selectSlot (1);
    const auto onB = detail::valuesOf (host, ids);
    ab.selectSlot (0);
    check (onB == beforeAb && detail::valuesOf (host, ids) == beforeAb, "and so does an A/B switch");

    presets.setMixLocked (false);
    check (! presets.isMixLocked(), "unlocked again");
    presets.load (0);
}

/**
    The padlock's room in the view shown: a hit area of the kit's minimum around the glyph that no
    control of the view takes (Mix included), clear of Mix's text field, and the padlock right
    after Mix in the keyboard and screen-reader order.
*/
inline void checkMixLockRoom (ui::PluginEditor& editor)
{
    auto& view = editor.getView();
    auto& badge = editor.getMixLockBadge();
    const auto placement = view.getMixLockPlacement();
    const auto where = ui::toString (view.getMode());

    if (! placement.has_value() || placement->mix == nullptr)
    {
        check (false, ("the " + where + " view places the padlock after its Mix control").toRawUTF8());
        return;
    }

    auto& mix = *placement->mix;
    const auto hit = view.getLocalArea (badge.getParentComponent(), badge.getHitArea());
    const auto glyph = juce::Rectangle<int> (ui::LockBadge::width, ui::LockBadge::height).withCentre (placement->glyphCentre);
    check (hit.getWidth() >= ui::LockBadge::hitSize && hit.getHeight() >= ui::LockBadge::hitSize && hit.contains (glyph),
           ("in the " + where + " view its hit area is the kit's minimum and holds the glyph").toRawUTF8());

    auto* taken = detail::controlIn (view, hit);
    check (taken == nullptr, ("no control takes a point of its hit area" + (taken != nullptr ? " (" + taken->getTitle() + " does)" : juce::String())).toRawUTF8());

    const auto entry = detail::mixEntryBounds (view, mix);
    check (! entry.isEmpty() && ! entry.intersects (hit), "Mix's text field opens clear of it");
    detail::closeMixEntry (mix);
    check (detail::findTextEditor (mix) == nullptr, "and closes again");

    const auto keyboard = editor.createKeyboardFocusTraverser();
    const auto readers = editor.createFocusTraverser();
    check (detail::comesRightAfter (keyboard->getAllComponents (&editor), &mix, &badge) && keyboard->getNextComponent (&mix) == &badge
           && keyboard->getPreviousComponent (&badge) == &mix,
           "Tab reaches it right after Mix");
    check (detail::comesRightAfter (readers->getAllComponents (&editor), &mix, &badge), "and so do screen readers");
}

/** The padlock after Mix: shown in both views, lit while locked; a click locks and unlocks, in step with the ⚙ menu. */
inline void checkMixLockPadlock (ui::PluginEditor& editor)
{
    using ui::ViewMode;
    std::printf ("Mix lock padlock\n");
    auto& presets = editor.getController().getPresets();
    auto& header = editor.getHeader();
    auto& badge = editor.getMixLockBadge();
    auto ticked = [&header] { return detail::menuItemTicked (header.settingsMenu(), ui::HeaderBar::mixLockItemId); };

    presets.setMixLocked (false);
    check (badge.isVisible() && ! badge.isLocked() && ticked() == 0, "the padlock shows, dim, with the lock off");
    check (badge.getWidth() >= ui::LockBadge::hitSize && badge.getHeight() >= ui::LockBadge::hitSize, "its hit area is the kit's minimum");
    check (badge.getMouseCursor() == juce::MouseCursor (juce::MouseCursor::PointingHandCursor) && badge.getWantsKeyboardFocus(),
           "a hand cursor, and it takes keyboard focus");

    auto isChecked = [&badge]
    {
        const auto handler = badge.createAccessibilityHandler();
        return handler->getCurrentState().isChecked();
    };
    auto valueText = [&badge]
    {
        const auto handler = badge.createAccessibilityHandler();
        return handler->getValueInterface() != nullptr ? handler->getValueInterface()->getCurrentValueAsString() : juce::String();
    };
    check (badge.createAccessibilityHandler()->getRole() == juce::AccessibilityRole::toggleButton && ! isChecked() && valueText() == "Off",
           "an accessible toggle, unchecked, its value Off");
    const auto offTip = badge.getTooltip();

    detail::click (badge);
    check (presets.isMixLocked() && badge.isLocked(), "a click locks the mix and lights the padlock");
    check (ticked() == 1, "the settings menu ticks the lock");
    check (isChecked() && valueText() == "On", "and screen readers hear it checked, its value On");
    check (badge.getTooltip().isNotEmpty() && badge.getTooltip() != offTip, "the tooltip says the lock is on");

    header.performSettingsItem (ui::HeaderBar::mixLockItemId);
    check (! presets.isMixLocked() && ! badge.isLocked() && ticked() == 0, "the menu entry unlocks it, and the padlock follows");

    header.performSettingsItem (ui::HeaderBar::mixLockItemId);
    check (presets.isMixLocked() && badge.isLocked(), "and locks it again");

    detail::press (badge, juce::KeyPress::spaceKey);
    check (! presets.isMixLocked() && ! badge.isLocked(), "Space unlocks it");
    detail::press (badge, juce::KeyPress::returnKey);
    check (presets.isMixLocked() && badge.isLocked(), "and Return locks it");

    checkMixLockRoom (editor);

    editor.setView (ViewMode::studio);
    check (badge.isVisible() && badge.isLocked(), "the studio view shows it lit too");
    detail::click (badge);
    check (! presets.isMixLocked() && ! badge.isLocked() && ticked() == 0, "a click there unlocks it");
    checkMixLockRoom (editor);
    editor.setView (ViewMode::panel);
}

/** The panel's keys: toggle keys are accessible toggles that report their state and switch on Space, and every lamp's fade settles. */
inline void checkLampKeys (ui::PluginEditor& editor)
{
    std::printf ("Lamp keys\n");
    std::vector<ui::LampButton*> keys;
    std::function<void (juce::Component&)> collect = [&] (juce::Component& c)
    {
        if (auto* k = dynamic_cast<ui::LampButton*> (&c))
            keys.push_back (k);

        for (auto* child : c.getChildren())
            collect (*child);
    };
    collect (editor.getView());

    auto toggles = 0, accessible = 0, spaced = 0, settled = 0;

    for (auto* k : keys)
    {
        const auto handler = k->createAccessibilityHandler();
        const auto wasOn = k->getToggleState();

        if (k->getRole() == ui::LampButton::Role::toggle)
        {
            ++toggles;
            const auto checkedMatches = handler->getCurrentState().isChecked() == wasOn;
            const auto* value = handler->getValueInterface();
            const auto valueMatches = value != nullptr && value->getCurrentValueAsString() == (wasOn ? "On" : "Off");
            accessible += handler->getRole() == juce::AccessibilityRole::toggleButton && handler->getCurrentState().isCheckable()
                          && checkedMatches && valueMatches ? 1 : 0;

            // Space flips the key and flips it back, as Return does.
            detail::press (*k, juce::KeyPress::spaceKey);
            const auto flipped = k->getToggleState() != wasOn;
            detail::press (*k, juce::KeyPress::spaceKey);
            spaced += flipped && k->getToggleState() == wasOn ? 1 : 0;
        }

        // Flip the state behind the key's back, then let the fade run: it must stop asking for frames.
        k->setToggleState (! wasOn, juce::dontSendNotification);
        auto frames = 0;
        while (k->tick (1.0f / 60.0f) && frames < 120)
            ++frames;
        settled += frames < 30 && ! k->tick (1.0f / 60.0f) ? 1 : 0;
        k->setToggleState (wasOn, juce::dontSendNotification);
        k->snapLamp();
    }

    check (toggles > 0 && accessible == toggles, "toggle keys are accessible toggles with their state and value (On / Off)");
    check (spaced == toggles, "Space switches every toggle key");
    check (! keys.empty() && settled == (int) keys.size(), "every key's lamp fade settles within half a second");
}

/** A second pointer, as a touch screen has: JUCE makes one when a window first sees its finger. */
inline juce::MouseInputSource secondPointer()
{
    juce::Component window;
    window.setSize (20, 20);
    window.addToDesktop (0);
    window.setVisible (true);
    const auto touch = juce::MouseInputSource::InputSourceType::touch;
    const auto now = juce::Time::currentTimeMillis();
    window.getPeer()->handleMouseEvent (touch, { 5.0f, 5.0f }, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, now, {}, 1);
    window.getPeer()->handleMouseEvent (touch, { 5.0f, 5.0f }, {}, 0.0f, 0.0f, now + 1, {}, 1);
    const auto main = juce::Desktop::getInstance().getMainMouseSource();
    for (const auto& source : juce::Desktop::getInstance().getMouseSources())
        if (source != main)
            return source;
    return main;
}

/** An event of any pointer, its press at `start`. */
inline juce::MouseEvent pointerAt (const juce::MouseInputSource& source, juce::Component& c, juce::Point<float> start, juce::Point<float> pos,
                                   bool dragged, int clicks = 1)
{
    const auto now = juce::Time::getCurrentTime();
    return { source, pos, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, start, now, clicks, dragged };
}

/** One pointer's whole press, drag and release. */
inline void pointerDrag (const juce::MouseInputSource& source, juce::Component& c, juce::Point<float> from, juce::Point<float> to)
{
    c.mouseDown (pointerAt (source, c, from, from, false));
    c.mouseDrag (pointerAt (source, c, from, to, true));
    c.mouseUp (pointerAt (source, c, from, to, true));
}

/** Runs `press` with the mouse really held, as JUCE sees it, and lets go over another window: what was pressed never hears of it. */
template <typename Press>
void pressAndLoseRelease (Press&& press)
{
    juce::Component window;
    window.setSize (20, 20);
    window.addToDesktop (0);
    window.setVisible (true);
    const auto mouse = juce::MouseInputSource::InputSourceType::mouse;
    const auto now = juce::Time::currentTimeMillis();
    window.getPeer()->handleMouseEvent (mouse, { 5.0f, 5.0f }, juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, now);
    const auto held = juce::Desktop::getInstance().getMainMouseSource().isDragging();
    press();
    window.getPeer()->handleMouseEvent (mouse, { 5.0f, 5.0f }, {}, 0.0f, 0.0f, now + 1);
    if (! held || juce::Desktop::getInstance().getMainMouseSource().isDragging())
        check (false, "the mouse can be held and let go for the test");
}

/**
    One pointer at a time on a control or a display's handle that drags one parameter from `from` along `step`, the way
    with room for four of them (a handle's step 4 px, so that `from` still grabs it): a second finger, its double tap too, changes nothing, and a press whose release got lost blocks no later one.
*/
inline void checkOnePointer (juce::Component& c, juce::RangedAudioParameter& parameter, juce::Point<float> from, juce::Point<float> step, const juce::String& name)
{
    const auto mouse = juce::Desktop::getInstance().getMainMouseSource(), finger = secondPointer();
    check (finger != mouse, "there is a second pointer to test with");
    const auto original = parameter.getValue();
    GestureRecorder gestures;
    parameter.addListener (&gestures);
    auto figures = [&] (float a, float b)
    {
        return " (" + juce::String (a, 3) + ", " + juce::String (b, 3) + "; " + juce::String (gestures.begins) + " begun, " + juce::String (gestures.ends) + " ended)";
    };
    auto entryOpen = [&c] { return std::ranges::any_of (c.getChildren(), [] (auto* child) { return child->isVisible() && dynamic_cast<juce::TextEditor*> (child) != nullptr; }); };
    auto say = [&] (bool ok, const juce::String& what) { check (ok, (name + ": " + what).toRawUTF8()); };

    c.mouseDown (pointerAt (mouse, c, from, from, false));
    c.mouseDrag (pointerAt (mouse, c, from, from + step, true));
    const auto held = parameter.getValue();
    pointerDrag (finger, c, from, from - step * 2.0f);
    say (juce::exactlyEqual (parameter.getValue(), held) && gestures.begins == 1 && gestures.ends == 0,
         "a second finger changes nothing" + figures (held, parameter.getValue()));
    c.mouseDoubleClick (pointerAt (finger, c, from, from, false, 2));
    say (juce::exactlyEqual (parameter.getValue(), held) && gestures.begins == 1 && ! entryOpen(),
         "nor does its double tap" + figures (held, parameter.getValue()));
    c.mouseDrag (pointerAt (mouse, c, from, from + step * 2.0f, true));
    c.mouseUp (pointerAt (mouse, c, from, from + step * 2.0f, true));
    say (! juce::approximatelyEqual (held, original) && (parameter.getValue() - held) * (held - original) > 0.0f && gestures.begins == 1 && gestures.ends == 1,
         "and the first goes on, one gesture" + figures (held, parameter.getValue()));

    for (const auto& next : { mouse, finger })
    {
        parameter.setValueNotifyingHost (original);
        gestures.begins = gestures.ends = 0;
        pressAndLoseRelease ([&]
        {
            c.mouseDown (pointerAt (mouse, c, from, from, false));
            c.mouseDrag (pointerAt (mouse, c, from, from + step, true));
        });
        const auto left = parameter.getValue();
        pointerDrag (next, c, from, from + step * 2.0f);
        say ((parameter.getValue() - left) * (left - original) > 0.0f && gestures.begins == 2 && gestures.ends == 2,
             juce::String ("a press whose release got lost blocks no later one, ") + (next == mouse ? "the mouse's" : "a finger's")
                 + figures (left, parameter.getValue()));
    }

    parameter.setValueNotifyingHost (original);
    parameter.removeListener (&gestures);
}

/** One pointer at a time on the kit's knob in the panel and its slider in the studio. Starts and ends in the panel. */
inline void checkOnePointerInViews (ui::PluginEditor& editor, const EditorCheckSpec& spec)
{
    std::printf ("One pointer at a time\n");
    ui::Knob* knob = nullptr;
    ui::StudioSlider* slider = nullptr;
    std::function<void (juce::Component&)> find = [&] (juce::Component& c)
    {
        if (! c.isVisible())
            return;
        if (auto* k = dynamic_cast<ui::Knob*> (&c); k != nullptr && k->getParameter().getParameterID() == spec.parameter)
            knob = k;
        if (auto* s = dynamic_cast<ui::StudioSlider*> (&c); s != nullptr && s->getParameter().getParameterID() == spec.parameter)
            slider = s;
        for (auto* child : c.getChildren())
            find (*child);
    };
    auto run = [] (juce::Component& c, juce::RangedAudioParameter& p, juce::Point<float> from, const char* name)
    {
        checkOnePointer (c, p, from, { 0.0f, p.getValue() < 0.5f ? -20.0f : 20.0f }, name);
    };

    find (editor);
    check (knob != nullptr, "the panel has the parameter's knob");
    if (knob != nullptr)
        run (*knob, knob->getParameter(), knob->getLocalBounds().toFloat().getCentre(), "Knob");

    editor.setView (ui::ViewMode::studio);
    find (editor);
    check (slider != nullptr, "the studio has the parameter's slider");
    if (slider != nullptr)
        run (*slider, slider->getParameter(), slider->barArea().getCentre(), "Slider");
    editor.setView (ui::ViewMode::panel);
}

/**
    A session the host restores on a thread of its own (JUCE's LV2 wrapper does): no component changes on that thread,
    the editor follows on the message thread, and an editor closed before that goes quietly. Starts in the panel, ends
    in the studio.
*/
template <typename Processor, typename Editor>
void checkRestoreOffTheMessageThread (Processor& processor, Editor& editor, const EditorCheckSpec& spec)
{
    using ui::ViewMode;
    auto& presets = editor.getController().getPresets();
    auto& save = editor.getHeader().getSaveButton();
    const auto restoreElsewhere = [] (Processor& p, const juce::MemoryBlock& session)
    {
        std::thread ([&] { p.setStateInformation (session.getData(), (int) session.getSize()); }).join();
    };

    // A studio session with an edited preset and the mix lock on: following it moves the view, the Save key and the padlock.
    const auto lockable = presets.canLockMix();
    juce::MemoryBlock session;
    presets.load (2);
    detail::nudge (processor, spec.parameter);
    presets.setMixLocked (lockable);
    editor.setView (ViewMode::studio);
    processor.getStateInformation (session);
    presets.load (2);
    presets.setMixLocked (false);
    editor.setView (ViewMode::panel);
    check (! save.isVisible(), "an unedited preset has no Save key");

    restoreElsewhere (processor, session);
    check (! editor.getMixLockBadge().isLocked() && ! save.isVisible() && editor.getViewMode() == ViewMode::panel,
           "a session restored on another thread changes no component on it");
    detail::pumpMessages();
    check (editor.getMixLockBadge().isLocked() == lockable && save.isVisible() && editor.getViewMode() == ViewMode::studio,
           "the editor follows it on the message thread");
    presets.setMixLocked (false);
    presets.load (2);

    {
        Processor closing;
        auto closed = std::make_unique<Editor> (closing);
        restoreElsewhere (closing, session);
        closed.reset();
        detail::pumpMessages();
        check (true, "an editor closed before it has followed is gone without a trace");
    }
}

/**
    The two views: synchronous and header switching, the header keys, the session's view, the
    default view for new instances, and following a restored session. Starts and ends in the panel.
*/
template <typename Processor, typename Editor>
void checkTwoViews (Processor& processor, Editor& editor, const EditorCheckSpec& spec)
{
    using ui::ViewMode;
    std::printf ("Two views\n");
    auto& presets = editor.getController().getPresets();
    auto& ab = editor.getController().getAb();
    auto storedView = [&] (plugin::PresetHost& h) { return h.getUiState().getProperty (plugin::uistate::view).toString(); };

    check (editor.getViewMode() == ViewMode::panel, "starts in the panel view");
    auto& header = editor.getHeader();
    check (header.getViewButton (ViewMode::panel).isLit() && ! header.getViewButton (ViewMode::studio).isLit(),
           "PANEL is lit in the panel view");

    presets.load (2);
    const auto presetName = presets.getCurrentName();
    const auto abSlot = ab.getActiveSlot();
    const auto sizeBefore = editor.getWidth();
    const auto bypassBounds = header.getBypassButton().getBounds();
    const auto settingsBounds = header.getSettingsButton().getBounds();

    editor.setView (ViewMode::studio);
    check (editor.getViewMode() == ViewMode::studio, "switches to the studio view");
    check (storedView (processor) == ui::toString (ViewMode::studio), "view stored in the session");
    check (ui::viewPreference::getDefault (spec.pluginName) == ViewMode::studio, "the chosen view becomes the default for new instances");
    check (editor.getWidth() == sizeBefore, "switching does not resize the window");
    check (presets.getCurrentName() == presetName && ab.getActiveSlot() == abSlot, "preset and A/B state survive the switch");

    check (header.getBypassButton().getBounds() == bypassBounds
           && header.getSettingsButton().getBounds() == settingsBounds, "the header keys keep their places in both views");
    check (header.getViewButton (ViewMode::studio).isLit() && ! header.getViewButton (ViewMode::panel).isLit(),
           "STUDIO is lit in the studio view");

    // A new editor follows the session's view, or the default when the session has none.
    {
        Processor fresh;
        auto e2 = std::make_unique<Editor> (fresh);
        check (e2->getViewMode() == ViewMode::studio, "a new instance opens in the default view (studio)");
        check (storedView (fresh) == ui::toString (ViewMode::studio), "and writes it into its session");
        fresh.getUiState().setProperty (plugin::uistate::view, ui::toString (ViewMode::panel), nullptr);
        e2.reset();
        e2 = std::make_unique<Editor> (fresh);
        check (e2->getViewMode() == ViewMode::panel, "a session's stored view wins over the default");
    }

    // A host restoring a session while the editor is open: the editor follows it.
    juce::MemoryBlock studioSession;
    processor.getStateInformation (studioSession);
    editor.setView (ViewMode::panel);
    check (editor.getViewMode() == ViewMode::panel, "switches back synchronously");
    processor.setStateInformation (studioSession.getData(), (int) studioSession.getSize());
    detail::pumpMessages();
    check (editor.getViewMode() == ViewMode::studio, "a restored session's view is followed");
    editor.setView (ViewMode::panel);
    checkRestoreOffTheMessageThread (processor, editor, spec);

    // The header belongs to the editor, not to the view it replaces, so a click switches at once.
    header.getViewButton (ViewMode::panel).onClick();
    check (editor.getViewMode() == ViewMode::panel, "a header click switches to the panel straight away");
    check (ui::viewPreference::getDefault (spec.pluginName) == ViewMode::panel, "and the panel is the default again");

    checkOnePointerInViews (editor, spec);
}

/**
    Tooltips are plain sentences wherever something reads them as text (getTooltip(), a screen
    reader's help); the structure lives only in the stored tip, which matches the tooltip. Walks
    every component under root, hidden ones (a closed drawer) included.
*/
inline void checkPlainTooltips (juce::Component& root, const char* where)
{
    int tooltips = 0, structured = 0;
    bool plain = true, helpPlain = true, current = true;
    const juce::String header (ui::Tip::markupHeader);

    std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
    {
        if (auto* client = dynamic_cast<juce::TooltipClient*> (&c); client != nullptr && client->getTooltip().isNotEmpty())
        {
            ++tooltips;
            plain = plain && ! client->getTooltip().contains (header);
            current = current && ui::tipIsCurrent (c);
            structured += ui::tipOf (c).isPlain() ? 0 : 1;
        }

        if (auto* handler = c.getAccessibilityHandler())
            helpPlain = helpPlain && ! handler->getHelp().contains (header) && ! handler->getTitle().contains (header);

        for (auto* child : c.getChildren())
            walk (*child);
    };

    walk (root);
    std::printf ("Tooltips (%s): %d, %d with sections\n", where, tooltips, structured);
    check (tooltips > 0, "there are tooltips");
    check (plain, "no tooltip text holds the markup");
    check (helpPlain, "no accessible help or title holds the markup");
    check (current, "every stored tip is the one the tooltip was made from");
}

/** checkPlainTooltips in both views, and the editor's tooltip window showing a tip in sections. Starts and ends in the panel view. */
inline void checkPlainTooltipsInViews (ui::PluginEditor& editor)
{
    ui::TipWindow* window = nullptr;
    juce::Component* sectioned = nullptr;
    std::function<void (juce::Component&)> find = [&] (juce::Component& c)
    {
        if (auto* w = dynamic_cast<ui::TipWindow*> (&c))
            window = w;
        else if (sectioned == nullptr && ! ui::tipOf (c).isPlain())
            sectioned = &c;

        for (auto* child : c.getChildren())
            find (*child);
    };
    find (editor);
    check (window != nullptr, "the editor's tooltip window is the kit's");
    const auto shown = sectioned != nullptr ? ui::TipWindow::textFor (*sectioned, dynamic_cast<juce::TooltipClient&> (*sectioned).getTooltip())
                                            : juce::String();
    check (ui::Tip::isMarkup (shown) && ui::Tip::fromMarkup (shown).title == ui::tipOf (*sectioned).title
               && ui::Tip::fromMarkup (shown).description == ui::tipOf (*sectioned).description,
           "and shows a tip in sections");

    checkPlainTooltips (editor, "panel");
    editor.setView (ui::ViewMode::studio);
    checkPlainTooltips (editor, "studio");
    editor.setView (ui::ViewMode::panel);
}

/** ⚙ › Start Wet, where the header offers it: ticks the stored choice, and a choice is stored for every instance. */
inline void checkStartWetMenu (ui::PluginEditor& editor, const EditorCheckSpec& spec)
{
    using plugin::StartWetMode;
    auto& header = editor.getHeader();
    auto& presets = editor.getController().getPresets();
    constexpr auto first = ui::HeaderBar::startWetItemId;
    auto ticked = [&header] (StartWetMode mode) { return detail::menuItemTicked (header.settingsMenu(), first + (int) mode); };

    if (ticked (StartWetMode::onReturnTracks) < 0)
        return;

    std::printf ("Start Wet\n");
    const auto onlyTicked = [&ticked] (StartWetMode mode)
    {
        for (const auto m : { StartWetMode::onReturnTracks, StartWetMode::always, StartWetMode::never })
            if (ticked (m) != (m == mode ? 1 : 0))
                return false;

        return true;
    };

    check (plugin::startWetPreference::get (spec.pluginName) == StartWetMode::onReturnTracks && onlyTicked (StartWetMode::onReturnTracks),
           "On return tracks by default, ticked in ⚙ › Start Wet");

    const auto locked = presets.isMixLocked();

    for (const auto mode : { StartWetMode::always, StartWetMode::never, StartWetMode::onReturnTracks })
    {
        header.performSettingsItem (first + (int) mode);
        check (plugin::startWetPreference::get (spec.pluginName) == mode && onlyTicked (mode),
               "a choice is stored in the settings file and ticked");
    }

    check (presets.isMixLocked() == locked, "choosing leaves the open instance's mix lock alone");
}

/** The manual section view's family look on this plugin's palette (common/DESIGN.md, Manual, The section view):
    every text it draws at 4.5:1, the focus ring at 3:1. */
inline void checkManualContrast()
{
    std::printf ("Manual section view: contrast on this plugin's Tip palette\n");
    for (const auto& pair : ui::ManualLook::family (ui::Theme::palette()).contrastPairs())
    {
        const auto ratio = ui::ManualLook::contrast (pair.foreground, pair.background);
        check (ratio >= pair.minimum, (pair.what + " " + juce::String (ratio, 2) + ":1 (at least " + juce::String (pair.minimum, 1) + ")").toRawUTF8());
    }
}

/** checkTipManual on the two views (and the panel with its deck open), at the smallest scale and at 100 %. */
inline void checkTipManualInViews (ui::PluginEditor& editor, const EditorCheckSpec& spec)
{
    TipManualSpec t;
    t.views.push_back ({ "panel", [&editor, &spec]
    {
        editor.setView (ui::ViewMode::panel);
        if (spec.setDeckOpen != nullptr)
            spec.setDeckOpen (false);
    } });
    if (spec.setDeckOpen != nullptr)
        t.views.push_back ({ "panel, deck open", [&editor, &spec]
        {
            editor.setView (ui::ViewMode::panel);
            spec.setDeckOpen (true);
        } });
    t.views.push_back ({ "studio", [&editor] { editor.setView (ui::ViewMode::studio); } });
    t.sizes.push_back ({ "75 %", [&editor] { editor.setScale (ui::metrics::minScale); } });
    t.sizes.push_back ({ "100 %", [&editor] { editor.setScale (1.0f); } });
    t.dragParameter = spec.parameter;
    t.tips = &editor.getTipWindow();
    checkTipManual (editor, editor.getTipManual(), t);
}

/** No control takes the keyboard focus unasked: not the header once the view with the focus goes, nor the first control
    after a dialog. On an editor of its own, in a window as a plugin format's. */
template <typename Processor, typename Editor>
void checkFocusReturn (Processor& processor)
{
    std::printf ("Keyboard focus after a view or a dialog\n");
    const auto focused = [] { return juce::Component::getCurrentlyFocusedComponent(); };
    {
        Editor editor (processor);
        juce::Component host;
        host.setSize (editor.getWidth(), editor.getHeight());
        host.addAndMakeVisible (editor);
        host.addToDesktop (0);
        host.setVisible (true);
        juce::Component::unfocusAllComponents();
        host.grabKeyboardFocus();
        check (focused() == &editor, "in a host's window the editor itself takes the keys, with no ring on a control");
        host.getPeer()->handleKeyPress (juce::KeyPress (juce::KeyPress::tabKey));
        check (focused() != nullptr && focused() != &editor && editor.isParentOf (focused()), "Tab goes on to a control");
        const auto start = editor.getViewMode();

        for (const auto mode : { ui::ViewMode::studio, ui::ViewMode::panel })
        {
            editor.setView (mode == ui::ViewMode::studio ? ui::ViewMode::panel : ui::ViewMode::studio);
            juce::Component* part = nullptr;
            std::function<void (juce::Component&)> find = [&] (juce::Component& c)
            {
                for (auto* child : c.getChildren())
                {
                    if (part == nullptr && child->isShowing() && child->getWantsKeyboardFocus()
                        && (dynamic_cast<ui::Knob*> (child) != nullptr || dynamic_cast<ui::StudioSlider*> (child) != nullptr))
                        part = child;
                    find (*child);
                }
            };
            find (editor);
            if (part != nullptr)
                part->grabKeyboardFocus();
            const auto had = part != nullptr && focused() == part;
            editor.setView (mode);
            check (had && focused() == &editor, mode == ui::ViewMode::studio ? "a panel's knob in focus: Studio opens with no control in focus"
                                                                             : "a studio slider in focus: the panel opens with no control in focus");
        }
        editor.setView (start);
    }

    juce::Component window;
    juce::TextButton first, second;
    ui::InlineDialog dialog;
    window.setSize (600, 400);
    first.setBounds (10, 10, 60, 24);
    second.setBounds (80, 10, 60, 24);
    dialog.setBounds (window.getLocalBounds());
    window.addAndMakeVisible (first);
    window.addAndMakeVisible (second);
    window.addChildComponent (dialog);
    window.addToDesktop (0);
    window.setVisible (true);
    const auto openAndClose = [&]
    {
        dialog.open ({ .title = "Title", .message = "Message" });
        const auto taken = dialog.hasKeyboardFocus (true);
        dialog.close();
        return taken;
    };
    second.grabKeyboardFocus();
    check (openAndClose() && focused() == &second, "a dialog gives the focus back to the control that had it");
    window.setWantsKeyboardFocus (true);
    window.grabKeyboardFocus();
    check (openAndClose() && focused() == &window, "with no control in focus before, none is after a dialog");
}

/** The keyboard in a host's window, on editors of its own. */
template <typename Processor, typename Editor>
void checkKeyboardInHost (Processor& processor)
{
    checkFocusReturn<Processor, Editor> (processor);
    Editor hosted (processor);
    checkHostKeys (hosted);
}

/** Every check of the shared editor code, in order. Starts and ends in the panel view. */
template <typename Processor, typename Editor>
void runEditorChecks (Processor& processor, Editor& editor, const ScratchSession& scratch, const EditorCheckSpec& spec)
{
    checkUserPresets (processor, editor, scratch, spec);
    checkAbCompare (processor, editor, spec);
    checkMixLock (processor, editor, spec);
    checkMixLockPadlock (editor);
    checkStartWetMenu (editor, spec);
    checkLampKeys (editor);
    checkPlainTooltipsInViews (editor);
    checkTipManualInViews (editor, spec);
    checkTwoViews (processor, editor, spec);
    checkManualContrast();
    checkKeyboardInHost<Processor, Editor> (processor);
}

} // namespace myzel::testing
