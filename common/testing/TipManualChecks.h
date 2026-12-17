#pragma once

#include "common/manual/Manual.h"
#include "common/testing/UiTestKit.h"
#include "common/ui/Knob.h"
#include "common/ui/LampButton.h"
#include "common/ui/StudioControls.h"
#include "common/ui/TipManual.h"

namespace myzel::testing
{

/** What checkTipManual needs about an editor: its views, its sizes, a knob to drag. */
struct TipManualSpec
{
    struct View
    {
        juce::String name;
        std::function<void()> show;
    };

    std::vector<View> views;                    // each view the editor has, the first the one it is left in
    std::vector<std::pair<juce::String, std::function<void()>>> sizes;  // the minimum and default sizes
    juce::String dragParameter;                 // a panel knob's parameter: a press on it closes the card and turns it
    std::function<juce::Component*()> dragControl;   // or, for an editor without kit knobs, the control to drag
    juce::RangedAudioParameter* dragged = nullptr;   // and the parameter it turns
    ui::TipWindow* tips = nullptr;
};

namespace tipManualDetail
{
    inline bool shownIn (const juce::Component& c, const juce::Component& root)
    {
        for (auto* p = &c; p != nullptr && p != &root; p = p->getParentComponent())
            if (! p->isVisible() || p->getWidth() <= 0 || p->getHeight() <= 0)
                return false;
        return true;
    }

    /** Every component under root with a tip in sections, outside the card. */
    inline std::vector<juce::Component*> tipped (juce::Component& root, const juce::Component& card)
    {
        std::vector<juce::Component*> out;
        std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
        {
            if (&c == &card)
                return;
            if (auto* client = dynamic_cast<juce::TooltipClient*> (&c); client != nullptr && client->getTooltip().isNotEmpty()
                                                                         && ! ui::tipOf (c).isPlain())
                out.push_back (&c);
            for (auto* child : c.getChildren())
                walk (*child);
        };
        walk (root);
        return out;
    }

    inline juce::String nameOf (juce::Component& c)
    {
        const auto tip = ui::tipOf (c);
        return tip.title.isNotEmpty() ? tip.title : c.getTitle();
    }

    /** A mouse event through the window, as the host's would come: listeners and hover follow it. */
    inline void mouse (juce::Component& top, juce::Point<int> where, juce::ModifierKeys mods)
    {
        if (auto* peer = top.getPeer())
            peer->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, where.toFloat(), mods,
                                    juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation,
                                    juce::Time::currentTimeMillis());
    }

    inline juce::Point<int> centreIn (juce::Component& top, juce::Component& c)
    {
        return top.getLocalPoint (&c, c.getLocalBounds().getCentre());
    }

    inline juce::String url (const std::string& anchor)
    {
        return juce::String::fromUTF8 (manual::PluginManual::get().url (anchor).c_str());
    }

    inline void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

    /** What the control shows as its value, read apart from TipManual::valueOf: a screen reader's value, else a
        toggle's state. */
    inline juce::String displayedValue (juce::Component& c)
    {
        if (auto* h = c.getAccessibilityHandler())
            if (auto* v = h->getValueInterface())
                return v->getCurrentValueAsString();
        if (auto* b = dynamic_cast<juce::Button*> (&c); b != nullptr && ui::tipOf (c).state == ui::Tip::State::button)
            return b->getToggleState() ? "On" : "Off";
        return {};
    }

    inline void retip (juce::Component& c, const ui::Tip& t)
    {
        ui::attachTip (c, dynamic_cast<juce::SettableTooltipClient&> (c), t);
    }

    inline void click (juce::Component& top, juce::Component& c, juce::ModifierKeys button)
    {
        mouse (top, centreIn (top, c), button);
        mouse (top, centreIn (top, c), {});
        pump (30);
    }
}

/** The shown control whose tip names this manual entry, if any. */
inline juce::Component* findTipped (juce::Component& root, const juce::String& id)
{
    juce::Component* found = nullptr;
    std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
    {
        if (found != nullptr || dynamic_cast<ui::ManualCard*> (&c) != nullptr || ! c.isVisible())
            return;
        if (auto* client = dynamic_cast<juce::TooltipClient*> (&c); client != nullptr && client->getTooltip().isNotEmpty()
                                                                     && ui::tipOf (c).manual == id)
            found = &c;
        for (auto* child : c.getChildren())
            walk (*child);
    };
    walk (root);
    return found;
}

/** A snapshot scene's grown Tip: the card of the control with this entry, opened as by the pointer. */
inline bool openGrownTip (juce::Component& root, ui::TipManual& tm, const juce::String& id)
{
    auto* c = findTipped (root, id);
    return c != nullptr && tm.open (*c, false);
}

/**
    The family's grown Tip (common/DESIGN.md, Tooltips, The grown Tip) on an editor: every tip in sections names a
    map entry and its manual has it, the Manual line in every such tip's plain text and markup, F1 by pointer and by
    focus, F1 again and Full manual ↗ (recorded, no browser), Escape, the × and a press elsewhere closing it (the
    press dragging a knob), no tips over the open card, the right-click entry (a knob's menu, a key pressing nothing),
    every shown control's card inside the layer at its width and off its control in each view at each size, the
    title over the section's heading, and the look's contrast on the plugin's palette. Ends in the first view.
*/
inline void checkTipManual (juce::Component& editor, ui::TipManual& tm, const TipManualSpec& spec)
{
    using namespace tipManualDetail;
    namespace mu = myzel::ui;
    using mu::Tip;
    std::printf ("Grown Tip (F1)\n");

    auto& card = tm.getCard();
    auto& help = tm.getHelp();
    auto* layer = card.getParentComponent();
    check (layer != nullptr, "the card sits in the editor's layer");
    if (layer == nullptr)
        return;

    const auto f1 = juce::KeyPress (juce::KeyPress::F1Key);
    const auto escape = juce::KeyPress (juce::KeyPress::escapeKey);
    const auto onDesktop = editor.isOnDesktop();
    juce::Desktop::getInstance().getMainMouseSource().setScreenPosition (
        (juce::Desktop::getInstance().getDisplays().getTotalBounds (true).getBottomRight() - juce::Point<int> (1, 1)).toFloat());
    if (! onDesktop)
    {
        editor.addToDesktop (0);
        editor.setVisible (true);
    }
    pump (20);

    juce::StringArray urls;
    const auto openUrl = card.openUrl;
    card.openUrl = [&urls] (const juce::String& u) { urls.add (u); };
    const auto press = [&editor] (const juce::KeyPress& k) { return editor.keyPressed (k); };

    // Every tip in sections, in every view: an ID, a map entry, the manual's section or row, and the Manual line.
    for (const auto& view : spec.views)
    {
        view.show();
        juce::StringArray noId, unmapped, noCard, noLine;
        int count = 0;
        for (auto* c : tipped (editor, card))
        {
            ++count;
            const auto tip = mu::tipOf (*c);
            const auto link = mu::ManualHelp::linkFor (tip.manual);
            if (tip.manual.isEmpty())
                noId.addIfNotAlreadyThere (nameOf (*c));
            else if (! link)
                unmapped.addIfNotAlreadyThere (tip.manual);
            else if (! card.setContent ({ nameOf (*c), {}, tip.description, *link }))
                noCard.addIfNotAlreadyThere (tip.manual);
            else
            {
                const auto plain = dynamic_cast<juce::TooltipClient&> (*c).getTooltip();
                const auto line = "Manual: " + tip.manualSection() + ".";
                const auto markup = mu::TipWindow::textFor (*c, plain);
                if (! plain.endsWith (line) || plain.indexOf (line) != plain.lastIndexOf (line)
                    || ! markup.contains ("\nmanual: " + tip.manual))
                    noLine.addIfNotAlreadyThere (tip.manual);
            }
        }
        const auto list = [] (const char* what, const juce::StringArray& a)
        {
            return a.isEmpty() ? juce::String() : "; " + juce::String (what) + ": " + a.joinIntoString (", ");
        };
        check (count > 0 && noId.isEmpty() && unmapped.isEmpty() && noCard.isEmpty() && noLine.isEmpty(),
               (view.name + ": every tip in sections names its manual entry, the map has it, the manual its section or row, "
                            "and the plain text ends in its Manual line (" + juce::String (count) + " tips"
                + list ("no ID", noId) + list ("not in the map", unmapped) + list ("no card", noCard)
                + list ("no Manual line", noLine) + ")").toRawUTF8());
    }
    spec.views.front().show();
    pump (10);

    // The shown controls with an entry, in this view; the control the press check drags; a toggle key; the control
    // the card checks open (a knob where the editor has one).
    std::vector<juce::Component*> shown;
    juce::Component* drag = spec.dragControl != nullptr ? spec.dragControl() : nullptr;
    auto* dragged = spec.dragged;
    juce::Button* toggle = nullptr;
    for (auto* c : tipped (editor, card))
        if (shownIn (*c, editor) && mu::TipManual::hasEntry (*c))
        {
            shown.push_back (c);
            if (auto* k = dynamic_cast<mu::Knob*> (c); drag == nullptr && k != nullptr && k->getParameter().getParameterID() == spec.dragParameter)
            {
                drag = k;
                dragged = &k->getParameter();
            }
            if (auto* b = dynamic_cast<juce::Button*> (c); toggle == nullptr && b != nullptr && dynamic_cast<mu::TipButton*> (b) != nullptr
                                                           && mu::tipOf (*b).state == Tip::State::button)
                toggle = b;
        }
    auto* other = [&]() -> juce::Component*
    {
        for (auto* c : shown)
            if (c != drag && dynamic_cast<mu::Knob*> (c) != nullptr)
                return c;
        for (auto* c : shown)
            if (c != drag && c != toggle)
                return c;
        return nullptr;
    }();
    check (drag != nullptr && dragged != nullptr && other != nullptr, ("the checks' controls are shown: " + spec.dragParameter).toRawUTF8());
    if (drag == nullptr || dragged == nullptr || other == nullptr)
        return;

    // The Manual line is drawn: the bubble is taller with it.
    {
        mu::KitLookAndFeel lf;
        const auto withLine = mu::tipOf (*other);
        auto without = withLine;
        without.manual = {};
        const auto at = juce::Point<int> (10, 10);
        const auto area = juce::Rectangle<int> (0, 0, 2000, 2000);
        check (lf.getTooltipBounds (withLine.toMarkup(), at, area).getHeight() > lf.getTooltipBounds (without.toMarkup(), at, area).getHeight(),
               "the bubble draws the Manual line under its last hairline");
    }

    // F1 by pointer: the help under it grows; the pointer leaving keeps it.
    const auto link = *mu::ManualHelp::linkFor (mu::tipOf (*other).manual);
    mouse (editor, centreIn (editor, *other), {});
    pump (10);
    const auto used = press (f1);
    check (used && help.isOpen() && help.source() == other && card.shownAnchor() == link.anchor && card.isVisible()
               && layer->getLocalBounds().contains (card.getBounds()),
           ("F1 grows the tip under the pointer into its manual entry: " + nameOf (*other) + " > " + card.shownHeading()).toRawUTF8());
    check (card.getLook().titleFont.getHeight() > card.getLook().section.heading.getHeight()
               && card.getLook().titleFont.getHeight() > card.getLook().headingFont.getHeight(),
           "the card's title is larger than the section's headings");

    if (spec.tips != nullptr)
        check (spec.tips->shows != nullptr && ! spec.tips->shows (*drag) && spec.tips->shows (card.getFullManualLink()),
               "while it is open no other tip shows over it; its own links keep theirs");

    mouse (editor, { 1, 1 }, {});
    pump (10);
    check (help.isOpen(), "the pointer leaving keeps the card open");

    press (f1);
    check (urls.size() == 1 && urls[0] == url (card.shownAnchor()),
           ("F1 again opens the section online: " + (urls.isEmpty() ? juce::String ("nothing") : urls[0])).toRawUTF8());
    card.getFullManualLink().triggerClick();
    pump (30);
    check (urls.size() == 2 && urls[1] == urls[0] && help.isOpen(), "Full manual opens it too, and the card stays");
    check (press (escape) && ! help.isOpen(), "Escape closes the card");
    if (spec.tips != nullptr)
        check (spec.tips->shows (*drag), "and the tips show again");

    // The header is the Tip's sections: a tip with a gesture row, with room for all of it, is taller than a title.
    if (auto* gestured = [&]() -> juce::Component* {
            for (auto* c : shown)
                if (! mu::tipOf (*c).gestures.empty())
                    return c;
            return nullptr; }())
    {
        tm.open (*gestured, false);
        check (help.isOpen() && card.getTip() == mu::tipOf (*gestured) && card.showsSentence()
                   && card.getHeaderHeight() > card.getLook().titleLine + 40,
               ("the card's header holds the Tip's sections, gestures included: " + nameOf (*gestured) + ", "
                + juce::String (card.getHeaderHeight()) + " px").toRawUTF8());
        help.close();
    }
    else
        std::printf ("  (no tip with a gesture row is shown here)\n");

    // The tag carries the value the control shows, and follows it while open; the ×.
    if (auto* valued = displayedValue (*other).isNotEmpty() ? other : toggle; valued == nullptr)
        check (false, "a control with a value or a state is shown");
    else
    {
        tm.open (*valued, false);
        const auto shownValue = displayedValue (*valued);
        check (help.isOpen() && shownValue.isNotEmpty() && card.getContent().tag == shownValue,
               ("the card's tag is the value the control shows: " + card.getContent().tag).toRawUTF8());

        if (auto* knob = dynamic_cast<mu::Knob*> (valued))
        {
            auto& parameter = knob->getParameter();
            const auto start = parameter.getValue();
            parameter.setValueNotifyingHost (start < 0.5f ? start + 0.3f : start - 0.3f);
            pump (10);
            tm.frame();
            const auto follows = card.getContent().tag == displayedValue (*knob) && card.getContent().tag != shownValue;
            parameter.setValueNotifyingHost (start);
            pump (10);
            tm.frame();
            check (follows && card.getContent().tag == displayedValue (*knob), "the tag follows the value while open");
        }
        else if (auto* b = dynamic_cast<juce::Button*> (valued))
        {
            const auto state = b->getToggleState();
            b->setToggleState (! state, juce::dontSendNotification);
            tm.frame();
            const auto follows = card.getContent().tag == displayedValue (*b);
            b->setToggleState (state, juce::dontSendNotification);
            tm.frame();
            check (follows && card.getContent().tag == displayedValue (*b), "the tag follows the state while open");
        }

        // The tip changing while open (automation relabelling Param A): the header follows it.
        const auto original = mu::tipOf (*valued);
        const auto before = card.getHeaderHeight();
        retip (*valued, original.withContext ((original.context + " A sentence this tip did not have, long enough to wrap onto a "
                                               "line of its own on the card, and then a little more so it surely does.").trim()));
        tm.frame();
        const auto follows = card.getTip().context == mu::tipOf (*valued).context && card.getHeaderHeight() > before;
        retip (*valued, original);
        tm.frame();
        check (follows && card.getTip() == original, "the header follows the control's tip while open");

        card.getCloseButton().triggerClick();
        pump (30);
        check (! help.isOpen(), "the close button closes it");
    }

    // F1 and Escape through the window's key listener (nothing in focus), the tip read as it is when F1 arrives.
    if (auto* peer = editor.getPeer())
    {
        juce::Component::unfocusAllComponents();
        mouse (editor, centreIn (editor, *other), {});
        pump (10);
        const auto original = mu::tipOf (*other);
        retip (*other, original.withTitle (original.title + " relabelled"));
        peer->handleKeyPress (f1);
        const auto opened = help.isOpen() && card.getContent().title == original.title + " relabelled"
                            && card.getTip().title == original.title + " relabelled";
        peer->handleKeyPress (escape);
        check (opened && ! help.isOpen(), "F1 and Escape through the window's keys, the tip as it is when F1 arrives");
        retip (*other, original);
        mouse (editor, { 1, 1 }, {});
        pump (10);
    }

    // F1 by focus: the card takes the focus, Escape gives it back.
    other->grabKeyboardFocus();
    const auto focused = other->hasKeyboardFocus (false);
    mouse (editor, { 1, 1 }, {});
    pump (10);
    press (f1);
    const auto cardFocus = help.isOpen() && help.source() == other && card.hasKeyboardFocus (true);
    card.keyPressed (escape);
    check (focused && cardFocus && ! help.isOpen() && other->hasKeyboardFocus (false),
           "F1 grows the tip in keyboard focus; the card takes the focus and Escape gives it back");
    juce::Component::unfocusAllComponents();

    // A press on another control closes the card and reaches it: the drag turns the knob.
    {
        auto& parameter = *dragged;
        const auto start = parameter.getValue();
        tm.open (*other, false);
        const auto wasOpen = help.isOpen();
        const auto centre = centreIn (editor, *drag);
        const auto down = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier);
        mouse (editor, centre, down);
        for (int dy = 4; dy <= 60; dy += 4)
            mouse (editor, centre.translated (0, start < 0.5f ? -dy : dy), down);
        mouse (editor, centre.translated (0, start < 0.5f ? -60 : 60), {});
        pump (10);
        const auto moved = std::abs (parameter.getValue() - start) > 0.02f;
        check (wasOpen && ! help.isOpen() && moved, "a press on another control closes the card and still reaches it: the drag turns it");
        parameter.setValueNotifyingHost (start);
    }

    // A click beside the card, on nothing, closes it too.
    tm.open (*other, false);
    {
        const auto beside = juce::Point<int> (2, layer->getHeight() - 2);
        mouse (editor, editor.getLocalPoint (layer, beside), juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier));
        mouse (editor, editor.getLocalPoint (layer, beside), {});
        pump (10);
        check (! help.isOpen(), "a click beside the card closes it");
    }

    // The right-click entry: a knob's menu offers it after Type a value; a key's right-click presses nothing.
    {
        juce::PopupMenu menu;
        const auto added = mu::TipManual::addMenuItem (menu, *other);
        juce::PopupMenu::MenuItemIterator it (menu);
        const auto item = it.next() ? it.getItem() : juce::PopupMenu::Item();
        check (added && item.text == nameOf (*other) + " in the manual" && item.shortcutKeyDescription == "F1" && item.action != nullptr,
               ("the right-click entry names the control, with F1 beside it: " + item.text).toRawUTF8());
        if (item.action != nullptr)
            item.action();
        check (help.isOpen() && help.source() == other, "and grows its tip");
        help.close();

        const auto right = juce::ModifierKeys (juce::ModifierKeys::rightButtonModifier);
        if (auto* knob = dynamic_cast<mu::Knob*> (other))
        {
            mouse (editor, centreIn (editor, *other), right);
            mouse (editor, centreIn (editor, *other), {});
            pump (30);
            const auto knobMenu = juce::PopupMenu::dismissAllActiveMenus();
            pump (30);
            check (knobMenu && ! knob->isTextEntryOpen(), "a right-click on a knob opens its menu, not the text field");
        }

        if (toggle != nullptr)
        {
            const auto state = toggle->getToggleState();
            mouse (editor, centreIn (editor, *toggle), right);
            mouse (editor, centreIn (editor, *toggle), {});
            pump (30);
            const auto keyMenu = juce::PopupMenu::dismissAllActiveMenus();
            pump (30);
            check (keyMenu && toggle->getToggleState() == state, "a right-click on a key opens its entry and presses nothing");
        }
        else
            check (false, "a toggle key with an entry is shown");

        // Without an entry, a right-click is what it was: a knob types a value, a key is pressed.
        if (auto* knob = dynamic_cast<mu::Knob*> (other))
        {
            const auto original = mu::tipOf (*knob);
            retip (*knob, original.withManual ({}));
            click (editor, *knob, right);
            const auto menuShown = juce::PopupMenu::dismissAllActiveMenus();
            const auto typing = knob->isTextEntryOpen();
            click (editor, *knob, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier));
            retip (*knob, original);
            check (typing && ! menuShown, "a knob without an entry: a right-click still opens its text field");
        }
        if (toggle != nullptr)
        {
            const auto original = mu::tipOf (*toggle);
            const auto state = toggle->getToggleState();
            const auto onClick = toggle->onClick;
            auto pressed = false;
            toggle->onClick = [&pressed] { pressed = true; };
            retip (*toggle, original.withManual ({}));
            click (editor, *toggle, right);
            const auto menuShown = juce::PopupMenu::dismissAllActiveMenus();
            toggle->onClick = onClick;
            toggle->setToggleState (state, juce::dontSendNotification);
            retip (*toggle, original);
            check (pressed && ! menuShown, "a key without an entry: a right-click still presses it");
        }
    }

    // The open card follows the pointer once it rests on another control (the follow delay, ended here at once); a
    // pass moves nothing; resting on a control without an entry closes it and lets its own tip show.
    {
        tm.open (*other, false);
        const auto clearOfCard = [&] (juce::Component& c)
        {
            return ! card.getBounds().intersects (layer->getLocalArea (&c, c.getLocalBounds()));
        };
        juce::Component* next = nullptr;
        for (auto* c : shown)
            if (next == nullptr && c != other && clearOfCard (*c))
                next = c;
        check (next != nullptr, "another control with an entry is shown beside the card");
        if (next == nullptr)
            return;
        mouse (editor, centreIn (editor, *next), {});
        pump (10);
        const auto pending = help.isFollowPending();
        mouse (editor, { 1, 1 }, {});
        pump (10);
        const auto passed = ! help.isFollowPending() && help.source() == other;
        mouse (editor, centreIn (editor, *next), {});
        pump (10);
        help.finishFollow();
        const auto area = layer->getLocalArea (next, next->getLocalBounds());
        check (pending && passed && help.isOpen() && help.source() == next && card.getContent().title == nameOf (*next)
                   && card.getContent().tag == mu::TipManual::valueOf (*next) && ! card.getBounds().intersects (area)
                   && layer->getLocalBounds().contains (card.getBounds()),
               ("resting on another control moves the card there, off it; a pass moves nothing ("
                + juce::String (help.getFollowDelay()) + " ms, " + card.getContent().title + ")").toRawUTF8());

        juce::Component* plain = nullptr;
        std::function<void (juce::Component&)> find = [&] (juce::Component& c)
        {
            if (plain != nullptr || &c == &card)
                return;
            if (auto* client = dynamic_cast<juce::TooltipClient*> (&c); client != nullptr && client->getTooltip().isNotEmpty()
                                                                         && shownIn (c, editor) && ! mu::TipManual::hasEntry (c)
                                                                         && clearOfCard (c))
                plain = &c;
            for (auto* child : c.getChildren())
                find (*child);
        };
        find (editor);
        if (plain != nullptr)
        {
            mouse (editor, centreIn (editor, *plain), {});
            pump (10);
            help.finishFollow();
            check (! help.isOpen() && (spec.tips == nullptr || spec.tips->shows (*plain)),
                   ("resting on a control without an entry closes the card, and its own tip may show: "
                    + dynamic_cast<juce::TooltipClient&> (*plain).getTooltip()).toRawUTF8());
        }
        else
            std::printf ("  (no control without an entry is shown here)\n");
        help.close();
        mouse (editor, { 1, 1 }, {});
        pump (10);
    }

    // A switch of view closes the card (its control goes with the view); the controls above are gone after it.
    if (spec.views.size() > 1)
    {
        tm.open (*other, false);
        const auto wasOpen = help.isOpen();
        spec.views.back().show();
        pump (10);
        check (wasOpen && ! help.isOpen(), "switching the view closes the card");
        spec.views.front().show();
        pump (10);
    }

    // Every shown control's card, in each view at each size: inside the layer at its width, off its control.
    for (const auto& view : spec.views)
        for (const auto& [sizeName, setSize] : spec.sizes)
        {
            view.show();
            setSize();
            pump (10);
            juce::StringArray outside, over, small;
            int count = 0, lowest = 1 << 20;
            const auto width = std::min (mu::tipCardWidth, layer->getWidth() - 2 * mu::cardPlacement::margin);
            for (auto* c : tipped (editor, card))
            {
                if (! shownIn (*c, editor) || ! mu::TipManual::hasEntry (*c) || ! tm.open (*c, true))
                    continue;
                ++count;
                const auto r = card.getBounds();
                const auto area = layer->getLocalArea (c, c->getLocalBounds());
                if (! layer->getLocalBounds().contains (r) || r.getWidth() != width)
                    outside.addIfNotAlreadyThere (nameOf (*c));
                if (r.intersects (area))
                    over.addIfNotAlreadyThere (nameOf (*c));
                if (r.getHeight() < card.compactHeight (width))
                    small.addIfNotAlreadyThere (nameOf (*c));
                lowest = std::min (lowest, r.getHeight());
                help.close();
            }
            const auto list = [] (const char* what, const juce::StringArray& a)
            {
                return a.isEmpty() ? juce::String() : "; " + juce::String (what) + ": " + a.joinIntoString (", ");
            };
            check (count > 0 && outside.isEmpty() && over.isEmpty() && small.isEmpty(),
                   (view.name + " at " + sizeName + ": every control's card sits inside the window at its width, off its control ("
                    + juce::String (count) + " cards, lowest " + juce::String (lowest) + " px" + list ("outside", outside)
                    + list ("over", over) + list ("too small", small) + ")").toRawUTF8());
        }
    spec.sizes.back().second();
    spec.views.front().show();

    std::printf ("  the card's contrast on this plugin's palette\n");
    auto pairs = card.getLook().contrastPairs();
    for (const auto& p : card.getLook().section.contrastPairs())
        pairs.push_back (p);
    juce::StringArray failed;
    for (const auto& p : pairs)
        if (const auto ratio = mu::ManualLook::contrast (p.foreground, p.background); ratio < p.minimum)
            failed.add (p.what + " " + juce::String (ratio, 2));
    check (failed.isEmpty(), ("every pair the card draws meets its ratio (" + juce::String ((int) pairs.size()) + " pairs"
                              + (failed.isEmpty() ? juce::String() : "; " + failed.joinIntoString ("; ")) + ")").toRawUTF8());

    card.openUrl = openUrl;
    if (! onDesktop)
        editor.removeFromDesktop();
}

} // namespace myzel::testing
