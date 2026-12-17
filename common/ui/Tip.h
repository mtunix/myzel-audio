#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace myzel::ui
{

/**
    A tooltip in sections (common/DESIGN.md, Tooltips): a title row with an optional tag, the
    description, then context, a gesture row, "good for" tags, a list of choices and, last, the
    control's manual section (Manual: <section>, F1). Every section but the description is optional.
    A plain string converts to a description-only tip.

    A component carries a tip twice: getTooltip() is plain sentences (screen readers, the Slider's
    value box, the self-tests), and the markup rides in a component property that TipWindow hands
    to KitLookAndFeel. setTip() sets both.
*/
struct Tip
{
    /** A 12 px icon before the tag. */
    enum class Icon
    {
        none,
        chip,    // an electronic device
        reel     // a mechanical one (moving media)
    };

    /** A tag that says on or off. `button` follows the component's toggle state when shown. */
    enum class State
    {
        none,
        on,
        off,
        button
    };

    enum class Gesture
    {
        drag,       // "Drag"
        fine,       // Shift keycap, "Fine"
        reset,      // "Double-click resets"
        catches,    // detent, "Catches at <label>"
        advanced,   // "<label> under Advanced"
        type        // "Type <label>": the value can be typed, e.g. "375 ms or 1/8D"
    };

    struct GestureItem
    {
        Gesture gesture;
        juce::String label;

        bool operator== (const GestureItem&) const = default;
    };

    struct Choice
    {
        juce::String name, meaning;

        bool operator== (const Choice&) const = default;
    };

    Tip() = default;
    Tip (const juce::String& plainDescription) : description (plainDescription) {}
    Tip (const char* plainDescription) : description (plainDescription) {}

    juce::String title, tag;
    Icon icon = Icon::none;
    State state = State::none;
    juce::String description, context;
    std::vector<GestureItem> gestures;
    juce::StringArray goodFor;
    std::vector<Choice> choices;
    juce::String manual;    // the control's ID in the plugin's ManualMap.tsv (docs/MANUALS.md)

    bool operator== (const Tip&) const = default;

    Tip withTitle (const juce::String& newTitle) const;
    Tip withTag (const juce::String& newTag, Icon newIcon = Icon::none) const;
    Tip withState (State newState) const;
    Tip withContext (const juce::String& newContext) const;
    Tip withGesture (Gesture g, const juce::String& label = {}) const;
    Tip withGoodFor (const juce::StringArray& tags) const;
    Tip withChoice (const juce::String& name, const juce::String& meaning) const;
    Tip withManual (const juce::String& controlId) const;

    /** Drag, Shift for fine, double-click resets: the panel's knob gestures. */
    Tip withDragGestures() const;

    /** The tag as drawn: "On" / "Off" for a state, else the tag. */
    juce::String tagText() const;

    /** Only a description: draws as the plain bubble. */
    bool isPlain() const;

    /** What the Manual line names: the section the map links the control to, or the top-level section a table
        row sits under ("Controls"); empty where this binary's map or manual has no entry for it. */
    juce::String manualSection() const;

    /**
        Plain sentences, in reading order: the tag ("Dual mode."; a state is left out, since a
        toggle reports it itself), description, context, the gestures as one sentence ("Drag,
        Shift-drag for fine, double-click to reset."), "Good for a, b and c.", then the choices
        ("L/R: everything."), and "Manual: <section>." where the map has the control. The title is
        left out: it is the control's accessible name.
    */
    juce::String toPlainText() const;

    /** The tip as one string with light markup ("[tip]" and a line per field). */
    juce::String toMarkup() const;

    /** Reads toMarkup()'s string back; any other string is a description-only tip. */
    static Tip fromMarkup (const juce::String& text);

    static bool isMarkup (const juce::String& text);

    /** Opens every markup string; never part of plain text. */
    static constexpr const char* markupHeader = "[tip]";
};

/** Sets a component's tooltip to the tip's plain text and stores the tip for TipWindow. */
void attachTip (juce::Component& component, juce::SettableTooltipClient& client, const Tip& tip);

template <typename Client>
void setTip (Client& component, const Tip& tip)
{
    attachTip (component, component, tip);
}

/** False when a component's stored tip is stale: its tooltip was set directly after setTip(). */
bool tipIsCurrent (juce::Component& component);

/** The tip a component shows: its stored tip while that is still the one its tooltip came from, else its plain tooltip. */
Tip tipOf (juce::Component& component);

/** The tooltip window of the kit's editors: shows a component's stored tip, else its plain tooltip. */
class TipWindow final : public juce::TooltipWindow
{
public:
    explicit TipWindow (juce::Component* parent, int delayMs = 900);

    juce::String getTipFor (juce::Component& component) override;

    /** False for a component whose tip is not to show now (while a grown Tip is open, TipManual's); unset: every one. */
    std::function<bool (juce::Component&)> shows;

    /** What the window shows for a component whose tooltip (as JUCE found it) is plainTooltip. */
    static juce::String textFor (juce::Component& component, const juce::String& plainTooltip);

    /** What the window shows for a tip on this component (a state tag resolved to on or off). */
    static juce::String markupFor (juce::Component& component, const Tip& tip);
};

} // namespace myzel::ui
