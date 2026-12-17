#include "common/ui/Tip.h"

#include "common/manual/Manual.h"

#include <algorithm>

namespace myzel::ui
{

namespace
{
    const juce::Identifier markupProperty ("myzelTip"), plainProperty ("myzelTipPlain");

    struct Name
    {
        Tip::Gesture gesture;
        const char* key;
    };

    constexpr Name gestureNames[] = { { Tip::Gesture::drag, "drag" },       { Tip::Gesture::fine, "fine" },
                                      { Tip::Gesture::reset, "reset" },     { Tip::Gesture::catches, "catches" },
                                      { Tip::Gesture::advanced, "advanced" }, { Tip::Gesture::type, "type" } };

    juce::String escape (const juce::String& s)
    {
        return s.replace ("\\", "\\\\").replace ("\n", "\\n").replace ("\r", "\\r").replace ("\t", "\\t");
    }

    juce::String unescape (const juce::String& s)
    {
        juce::String out;
        out.preallocateBytes (s.getNumBytesAsUTF8());

        for (auto p = s.getCharPointer(); ! p.isEmpty();)
        {
            const auto c = p.getAndAdvance();

            if (c != '\\' || p.isEmpty())
            {
                out += juce::String::charToString (c);
                continue;
            }

            const auto next = p.getAndAdvance();
            out += next == 'n'   ? juce::String ("\n")
                   : next == 'r' ? juce::String ("\r")
                   : next == 't' ? juce::String ("\t")
                                 : juce::String::charToString (next);
        }

        return out;
    }

    juce::String withFirst (const juce::String& s, bool upper)
    {
        if (s.isEmpty())
            return s;

        const auto first = s.substring (0, 1);
        return (upper ? first.toUpperCase() : first.toLowerCase()) + s.substring (1);
    }

    juce::String sentence (const juce::String& s)
    {
        const auto t = s.trim();
        return t.isEmpty() || juce::String (".!?:").containsChar (t.getLastCharacter()) ? t : t + ".";
    }

    juce::String gesturePhrase (const Tip::GestureItem& g)
    {
        switch (g.gesture)
        {
            case Tip::Gesture::drag:     return "drag";
            case Tip::Gesture::fine:     return "Shift-drag for fine";
            case Tip::Gesture::reset:    return "double-click to reset";
            case Tip::Gesture::catches:  return "catches at " + g.label;
            case Tip::Gesture::advanced: return g.label + " under Advanced";
            case Tip::Gesture::type:     return "click the value to type one, like " + g.label;
        }

        return {};
    }
}

Tip Tip::withTitle (const juce::String& newTitle) const
{
    auto t = *this;
    t.title = newTitle;
    return t;
}

Tip Tip::withTag (const juce::String& newTag, Icon newIcon) const
{
    auto t = *this;
    t.tag = newTag;
    t.icon = newIcon;
    t.state = State::none;
    return t;
}

Tip Tip::withState (State newState) const
{
    auto t = *this;
    t.state = newState;
    t.tag = {};
    t.icon = Icon::none;
    return t;
}

Tip Tip::withContext (const juce::String& newContext) const
{
    auto t = *this;
    t.context = newContext;
    return t;
}

Tip Tip::withGesture (Gesture g, const juce::String& label) const
{
    auto t = *this;
    t.gestures.push_back ({ g, label });
    return t;
}

Tip Tip::withDragGestures() const
{
    return withGesture (Gesture::drag).withGesture (Gesture::fine).withGesture (Gesture::reset);
}

Tip Tip::withGoodFor (const juce::StringArray& tags) const
{
    auto t = *this;
    t.goodFor = tags;
    return t;
}

Tip Tip::withChoice (const juce::String& name, const juce::String& meaning) const
{
    auto t = *this;
    t.choices.push_back ({ name, meaning });
    return t;
}

Tip Tip::withManual (const juce::String& controlId) const
{
    auto t = *this;
    t.manual = controlId;
    return t;
}

juce::String Tip::manualSection() const
{
    if (manual.isEmpty())
        return {};

    const auto& m = myzel::manual::PluginManual::get();
    const auto link = m.link (manual.toStdString());
    if (! link || ! (link->isRow() ? m.row (link->anchor, link->row).has_value() : m.section (link->anchor).has_value()))
        return {};

    const auto& headings = m.doc().headings();
    const auto at = std::find_if (headings.begin(), headings.end(), [&] (const auto& h) { return h.anchor == link->anchor; });
    if (at == headings.end())
        return {};

    // A row is named by the top-level section its table sits in (the family manuals' Controls).
    auto named = at;
    if (link->isRow())
        for (auto h = at; h->level > 2 && h != headings.begin();)
            if ((--h)->level <= 2)
                named = h;

    return juce::String::fromUTF8 (named->text.data(), (int) named->text.size());
}

juce::String Tip::tagText() const
{
    switch (state)
    {
        case State::on:     return "On";
        case State::off:    return "Off";
        case State::button:
        case State::none:   break;
    }

    return tag;
}

bool Tip::isPlain() const
{
    return title.isEmpty() && tag.isEmpty() && state == State::none && context.isEmpty() && gestures.empty()
           && goodFor.isEmpty() && choices.empty() && manual.isEmpty();
}

juce::String Tip::toPlainText() const
{
    if (isPlain())
        return description;

    juce::StringArray parts;

    if (state == State::none && tag.isNotEmpty())
        parts.add (sentence (tag));

    parts.add (description.trim());
    parts.add (context.trim());

    if (! gestures.empty())
    {
        juce::StringArray phrases;

        for (const auto& g : gestures)
            phrases.add (gesturePhrase (g));

        parts.add (sentence (withFirst (phrases.joinIntoString (", "), true)));
    }

    if (! goodFor.isEmpty())
    {
        auto list = goodFor[0];

        for (int i = 1; i < goodFor.size(); ++i)
            list += (i == goodFor.size() - 1 ? " and " : ", ") + goodFor[i];

        parts.add ("Good for " + list + ".");
    }

    for (const auto& c : choices)
        parts.add (c.name + ": " + c.meaning.trim());

    if (const auto section = manualSection(); section.isNotEmpty())
        parts.add ("Manual: " + section + ".");

    parts.removeEmptyStrings();
    return parts.joinIntoString (" ");
}

juce::String Tip::toMarkup() const
{
    juce::StringArray lines { markupHeader };
    auto add = [&lines] (const char* key, const juce::String& value)
    {
        if (value.isNotEmpty())
            lines.add (juce::String (key) + ": " + escape (value));
    };

    add ("title", title);
    add ("tag", tag);
    add ("icon", icon == Icon::chip ? "chip" : icon == Icon::reel ? "reel" : "");
    add ("state", state == State::on ? "on" : state == State::off ? "off" : state == State::button ? "button" : "");
    add ("text", description);
    add ("context", context);

    for (const auto& g : gestures)
        for (const auto& n : gestureNames)
            if (n.gesture == g.gesture)
                lines.add (juce::String ("gesture: ") + n.key + (g.label.isNotEmpty() ? " " + escape (g.label) : juce::String()));

    for (const auto& item : goodFor)
        add ("good", item);

    for (const auto& c : choices)
        lines.add ("choice: " + escape (c.name) + "\t" + escape (c.meaning));

    add ("manual", manual);

    // The header alone would read as a plain "[tip]": markup always has its line break.
    return lines.joinIntoString ("\n") + (lines.size() == 1 ? "\n" : "");
}

bool Tip::isMarkup (const juce::String& text)
{
    return text.startsWith (juce::String (markupHeader) + "\n");
}

Tip Tip::fromMarkup (const juce::String& text)
{
    if (! isMarkup (text))
        return Tip (text);

    Tip t;
    auto lines = juce::StringArray::fromLines (text);
    lines.remove (0);

    for (const auto& line : lines)
    {
        const auto key = line.upToFirstOccurrenceOf (": ", false, false);
        const auto raw = line.fromFirstOccurrenceOf (": ", false, false);

        if (key == "title")         t.title = unescape (raw);
        else if (key == "tag")      t.tag = unescape (raw);
        else if (key == "icon")     t.icon = raw == "chip" ? Icon::chip : raw == "reel" ? Icon::reel : Icon::none;
        else if (key == "state")    t.state = raw == "on" ? State::on : raw == "off" ? State::off : raw == "button" ? State::button : State::none;
        else if (key == "text")     t.description = unescape (raw);
        else if (key == "context")  t.context = unescape (raw);
        else if (key == "manual")   t.manual = unescape (raw);
        else if (key == "good")     t.goodFor.add (unescape (raw));
        else if (key == "choice")   t.choices.push_back ({ unescape (raw.upToFirstOccurrenceOf ("\t", false, false)),
                                                           unescape (raw.fromFirstOccurrenceOf ("\t", false, false)) });
        else if (key == "gesture")
        {
            const auto name = raw.upToFirstOccurrenceOf (" ", false, false);

            for (const auto& n : gestureNames)
                if (name == n.key)
                    t.gestures.push_back ({ n.gesture, unescape (raw.fromFirstOccurrenceOf (" ", false, false)) });
        }
    }

    return t;
}

void attachTip (juce::Component& component, juce::SettableTooltipClient& client, const Tip& tip)
{
    const auto plain = tip.toPlainText();
    jassert (plain.isNotEmpty() || tip.isPlain());   // a tip with no text to read never shows
    client.setTooltip (plain);
    auto& props = component.getProperties();

    if (tip.isPlain())
    {
        props.remove (markupProperty);
        props.remove (plainProperty);
        return;
    }

    props.set (markupProperty, tip.toMarkup());
    props.set (plainProperty, plain);
}

bool tipIsCurrent (juce::Component& component)
{
    const auto& props = component.getProperties();
    auto* client = dynamic_cast<juce::TooltipClient*> (&component);
    return ! props.contains (markupProperty) || (client != nullptr && props[plainProperty].toString() == client->getTooltip());
}

Tip tipOf (juce::Component& component)
{
    auto* client = dynamic_cast<juce::TooltipClient*> (&component);
    const auto plain = client != nullptr ? client->getTooltip() : juce::String();
    const auto& props = component.getProperties();

    // A tooltip set directly after the tip (setTooltip) wins: the stored tip is stale then.
    if (props.contains (markupProperty) && props[plainProperty].toString() == plain)
        return Tip::fromMarkup (props[markupProperty].toString());

    return Tip (plain);
}

TipWindow::TipWindow (juce::Component* parent, int delayMs)
    : juce::TooltipWindow (parent, delayMs)
{
}

juce::String TipWindow::getTipFor (juce::Component& component)
{
    if (shows != nullptr && ! shows (component))
        return {};
    return textFor (component, juce::TooltipWindow::getTipFor (component));
}

juce::String TipWindow::textFor (juce::Component& component, const juce::String& plainTooltip)
{
    const auto& props = component.getProperties();

    if (plainTooltip.isEmpty() || ! props.contains (markupProperty) || props[plainProperty].toString() != plainTooltip)
        return plainTooltip;

    // Called on every timer tick: only a tag that follows the button needs the markup touched.
    static const juce::String follows ("\nstate: button");
    const auto markup = props[markupProperty].toString();

    if (! markup.contains (follows))
        return markup;

    auto* button = dynamic_cast<juce::Button*> (&component);
    return markup.replace (follows, button != nullptr && button->getToggleState() ? "\nstate: on" : "\nstate: off");
}

juce::String TipWindow::markupFor (juce::Component& component, const Tip& tip)
{
    if (tip.isPlain())
        return tip.description;

    if (tip.state != Tip::State::button)
        return tip.toMarkup();

    auto* button = dynamic_cast<juce::Button*> (&component);
    return tip.withState (button != nullptr && button->getToggleState() ? Tip::State::on : Tip::State::off).toMarkup();
}

} // namespace myzel::ui
