#pragma once

#include "common/ui/PressOwner.h"
#include "common/ui/workbench/Help.h"
#include "common/ui/workbench/Theme.h"

namespace myzel::workbench
{

/**
    What a knob or a typed field edits, as travel 0 … 1 (Bindings.h binds parameters). A drag or a
    burst of wheel steps is one begin() … end(); everything else is one edit of its own.
*/
class ValueBinding
{
public:
    virtual ~ValueBinding() = default;

    virtual HelpText help() const = 0;
    virtual float position() const = 0;
    virtual float defaultPosition() const = 0;
    virtual void begin() = 0;
    virtual void setPosition (float travel) = 0;    // between begin() and end()
    virtual void end() = 0;

    /** The read-out with its unit ("−17.0 dB"), and the knob's short form ("−17.0"). */
    virtual juce::String text() const = 0;
    virtual juce::String shortText() const { return text(); }

    /** Typed entry, one edit; text the parameter does not understand changes nothing. */
    virtual void setFromText (const juce::String&) = 0;

    /** One wheel notch or arrow key, in travel; Shift takes a fifth of it. */
    virtual float step() const = 0;

    /** Where a step of `travel` from `position` lands (a binding with a detent, as Speed's Auto, moves past it). */
    virtual float stepFrom (float position, float travel) const { return position + travel; }

    /** The parameters it edits (the self-test checks every one has a control). */
    virtual juce::StringArray parameterIds() const = 0;

    void setAsEdit (float travel) { begin(); setPosition (travel); end(); }
};

/** The rules every workbench control shares (common/DESIGN.md, Workbench). */
namespace interaction
{
    inline constexpr float dragPixels = 240.0f;     // the whole travel
    inline constexpr float fineFactor = 0.2f;       // Shift: drag, wheel and arrow keys
    inline constexpr int wheelGestureMs = 400;      // a burst of wheel steps is one gesture and one undo step
}

/** The editor learns what is under the pointer or in focus (HelpHost), for the status line. */
void reportHelp (juce::Component& source, const HelpText&, bool shown, bool fromFocus);

/** Adds "<Name> in the manual" (F1) to a control's menu where the editor has its section; false where it has none.
    The item acts by itself; a menu's own callback receives its ID, manualItemId, and does nothing with it. */
bool addManualItem (juce::PopupMenu&, juce::Component& source, const HelpText&);

/** Opens a menu in the look of the options' target. Every menu of a workbench editor opens here: JUCE's `showMenuAsync`
    alone draws the window in JUCE's own colours and font. */
void openMenu (juce::PopupMenu, const juce::PopupMenu::Options&, std::function<void (int)> chosen = {});
inline constexpr int manualItemId = 0x4d31;

/** What a kit control holds now, as the grown help card's tag: a knob's or field's read-out, the chosen segment, a
    menu button's text, On or Off for a switch, a latched or any toggleable button; empty for none. */
juce::String helpValue (const juce::Component& source);

/**
    A workbench control: help for the status line, a dimmed state (a control that does nothing in
    the current mode stays editable, drawn quieter), and a per-frame update that repaints only when
    what it shows changed.
*/
class Control : public juce::Component
{
public:
    Control();

    void setHelp (HelpText h) { help = std::move (h); setDescription (help.text); }
    const HelpText& getHelp() const noexcept { return help; }

    void setDimmed (bool shouldDim);
    bool isDimmed() const noexcept { return dimmed; }

    virtual void update() {}

    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void focusGained (FocusChangeType) override;
    void focusLost (FocusChangeType) override;

protected:
    juce::SharedResourcePointer<Fonts> fonts;
    HelpText help;
    bool dimmed = false, hovering = false;
};

/**
    A control over a ValueBinding: vertical drag (Shift fine), wheel, arrow keys (Shift fine, Page Up and
    Down ten steps, Home and End the ends), Delete or Backspace to the default, Return or a digit to type,
    Alt, Ctrl or Cmd-click to type, right-click for a menu (type a value, reset). Knobs reset on a
    double-click, fields open typed entry on one (common/DESIGN.md, Workbench).
*/
class ValueControl : public Control, private juce::Timer
{
public:
    explicit ValueControl (ValueBinding&);
    ~ValueControl() override;

    ValueBinding& getBinding() noexcept { return binding; }
    const ValueBinding& getBinding() const noexcept { return binding; }

    void update() override;

    void openTextEntry (const juce::String& initial = {});
    bool isEntryOpen() const noexcept { return entry != nullptr && entry->isVisible(); }

    /** Closes an open burst of wheel or arrow steps, so an edit of another kind is a gesture of its own. */
    void endBurst();

    /** Types the text into the open entry and presses Return (the self-test). */
    void commitEntryForTest (const juce::String& text);

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void resized() override;

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

protected:
    virtual juce::Rectangle<int> entryArea() const = 0;
    virtual juce::Justification entryJustification() const { return juce::Justification::centredRight; }
    virtual bool doubleClickResets() const = 0;

    bool isDragging() const noexcept { return dragging; }

    ValueBinding& binding;
    float shownPosition = -1.0f;
    juce::String shownText;

private:
    void timerCallback() override;
    void step (float travel);
    void endDrag();
    void finishEntry (bool commit);
    void showMenu();

    float dragStart = 0.0f, dragValue = 0.0f;   // the drag's own travel: a detent's read-back must not hold it
    ui::PressOwner press;
    bool dragging = false, inWheel = false;
    float wheelAccumulator = 0.0f;
    std::unique_ptr<juce::TextEditor> entry;
};

/**
    The disc knob (common/DESIGN.md, Workbench, Controls; the class keeps its old name): a thin track and value arc
    around a raised disc with a notch, the value read out under the disc, the label under that.
*/
class RingKnob final : public ValueControl
{
public:
    RingKnob (ValueBinding&, const juce::String& label);

    void setLabel (const juce::String& newLabel) { label = newLabel; setTitle (newLabel); repaint(); }
    const juce::String& getLabel() const noexcept { return label; }

    /** The label's width under the knob: the bar's cells are at least this wide. */
    float labelWidth() const;

    void setDiameter (float d, bool compactRail);
    float getDiameter() const noexcept { return diameter; }
    bool isLarge() const noexcept { return diameter >= 60.0f; }

    /** The control's ink for the value arc (and the large knob's read-out); the accent's ink without it. */
    std::function<juce::Colour()> accent;

    /** Where the value arc starts, in travel: 0, the default, fills from the start; a bipolar knob (a gain around
        0 dB) sets its centre and fills from there either way. */
    void setArcOrigin (float travel) { arcOrigin = juce::jlimit (0.0f, 1.0f, travel); repaint(); }
    float getArcOrigin() const noexcept { return arcOrigin; }

    juce::Rectangle<float> ringArea() const;
    juce::Rectangle<float> readoutArea() const;

    /** The knob's height: the ring, the read-out's line and the label (the bar centres the discs on one line). */
    static int heightFor (float diameter, bool compactRail);

    void paint (juce::Graphics&) override;

private:
    juce::Rectangle<int> entryArea() const override;
    juce::Justification entryJustification() const override { return juce::Justification::centred; }
    bool doubleClickResets() const override { return true; }

    static float readoutHeight (bool compactRail) { return compactRail ? 14.0f : 16.0f; }
    static float readoutTop (float diameter, bool compactRail);
    static constexpr float labelHeight = 13.0f;
    static constexpr float discInset = 8.0f;    // the disc's radius under the ring's: room for the arc and a gap

    juce::String label;
    float diameter = 56.0f, arcOrigin = 0.0f;
    bool compact = false;
};

/** A typed field: label on the left, the value in a box (Detect Low/High, Freq/Width, the Advanced row). */
class ValueField final : public ValueControl
{
public:
    ValueField (ValueBinding&, const juce::String& label);

    void setLabel (const juce::String& newLabel) { label = newLabel; setTitle (newLabel); repaint(); }
    void setWidths (float labelWidth, float boxWidth);
    float idealWidth() const noexcept { return labelWidth + gap + boxWidth; }
    juce::Rectangle<float> boxArea() const;

    static constexpr float height = 22.0f, gap = 8.0f;

    void paint (juce::Graphics&) override;

private:
    juce::Rectangle<int> entryArea() const override { return boxArea().toNearestInt(); }
    bool doubleClickResets() const override { return false; }

    juce::String label;
    float labelWidth = 40.0f, boxWidth = 64.0f;
};

/** A button that reports its help and draws the workbench's focus ring; Space or Return clicks it, once per press. */
class HelpedButton : public juce::Button, private juce::Timer
{
public:
    explicit HelpedButton (const juce::String& name);

    void setHelp (HelpText h) { help = std::move (h); setDescription (help.text); }
    const HelpText& getHelp() const noexcept { return help; }

    virtual void update() {}

    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void focusGained (FocusChangeType) override;
    void focusLost (FocusChangeType) override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool keyDown) override;

    /** A right-click opens the control's menu, "<Name> in the manual", and clicks nothing. */
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

protected:
    juce::SharedResourcePointer<Fonts> fonts;
    HelpText help;

private:
    void timerCallback() override;
    void releaseKey();
    void showHelpMenu();

    bool keyHeld = false;
};

/**
    Segmented choice: a well with one segment chosen (Shape, Detection, Stereo, Key, the view tabs, A/B).
    Each segment is a button in the accessibility tree; Left and Right move the choice.
*/
class Segmented final : public Control
{
public:
    Segmented (const juce::String& title, const juce::StringArray& items);
    ~Segmented() override;

    std::function<int()> getIndex;
    std::function<void (int)> setIndex;
    std::function<bool (int)> isItemDimmed;     // drawn faint, still selectable (Spectral in Live)
    std::function<void()> onPopupMenu;          // a right-click anywhere on it, in place of choosing (A/B's copy)

    /** The group's help, also each segment's: the status line explains a segment under the pointer or in focus. */
    void setHelp (HelpText h);

    /** An optional label beside (or above) the well, as the control bar draws it. */
    void setLabel (const juce::String& text, float width, bool above);
    float labelWidth() const noexcept { return label.isEmpty() || labelAbove ? 0.0f : labelSpace; }

    /** Width of the well alone. */
    float wellWidth() const;
    float idealWidth() const { return labelWidth() + wellWidth(); }
    float idealHeight() const { return label.isNotEmpty() && labelAbove ? 16.0f + wellHeight : wellHeight; }

    void setCompact (bool c) { compact = c; resized(); }
    void setSegmentFont (bool mono) { useMono = mono; }

    /** The chosen segment's text; empty without one. */
    juce::String chosenText() const;

    void update() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseDown (const juce::MouseEvent&) override;

    juce::Button& segment (int i);
    int numSegments() const noexcept { return (int) segments.size(); }

    static constexpr float wellHeight = 26.0f;

private:
    class Segment;
    juce::Rectangle<float> wellArea() const;
    float segmentWidth (int i) const;

    juce::String label;
    float labelSpace = 0.0f;
    bool labelAbove = false, compact = false, useMono = false;
    int shown = -1;
    std::uint32_t shownDimmed = 0;
    std::vector<std::unique_ptr<Segment>> segments;
};

/** The workbench's vector icons (paths after mock E's SVGs). */
enum class Icon
{
    none,
    undo,
    redo,
    gear,
    freeze,
    play,
    sidebar,
    sidebarLeft,
    chevronLeft,
    chevronRight,
    caretDown,
    caretUp,
    help
};

namespace draw
{
    void icon (juce::Graphics&, Icon, juce::Rectangle<float> area, juce::Colour ink, float stroke = 1.3f);
    /** The keyboard focus's ring, 2 px outside `area` where the component has the room, else along its edge. */
    void focusRing (juce::Graphics&, const juce::Component&, juce::Rectangle<float> area, float corner);
    /** The ring of a control filled with the accent, whose own ink would not show: inside, in `onAccent`. */
    void focusRingOnFill (juce::Graphics&, juce::Rectangle<float> area, float corner);

    /** A key's name as a keycap centred in the area (F1 beside "Manual"), as the grown help card draws it. */
    void keycap (juce::Graphics&, juce::Rectangle<float> area, const juce::String& key);
    float keycapWidth (const juce::String& key);

    /** A bordered button's fill: raised, `hover` while pressed, and the "on" fill (onFill) while on. */
    juce::Colour buttonFill (const Tokens&, bool on, bool down);
    juce::Colour onFill (const Tokens&);

    inline constexpr float buttonCorner = 6.0f;
}

/**
    A small bordered button: an icon or a word (undo, redo, ⚙, freeze, the sidebar toggle, Bypass).
    "On" fills it (sidebar shown); caution colours it (Bypass engaged); a latched one takes the accent
    and its own icon while on (freeze held: the display no longer shows now).
*/
class ToolButton final : public HelpedButton
{
public:
    ToolButton (const juce::String& name, Icon, const juce::String& text = {});

    void setOn (bool shouldBeOn) { if (on != shouldBeOn) { on = shouldBeOn; repaint(); } }
    bool isOn() const noexcept { return on; }
    void setCaution (bool usesCaution) { caution = usesCaution; }
    void setLatched (Icon iconWhenOn) { latched = true; onIcon = iconWhenOn; }
    bool isLatched() const noexcept { return latched; }
    bool usesCaution() const noexcept { return caution; }
    void setBorderless (bool b) { borderless = b; }
    void setMonoText (bool m) { mono = m; }
    void setText (const juce::String& t) { if (text != t) { text = t; repaint(); } }
    float idealWidth() const;

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    Icon icon, onIcon = Icon::none;
    juce::String text;
    bool on = false, caution = false, borderless = false, mono = false, latched = false;
};

/** A button that opens a menu: text and a caret (Listen, zoom). The owner builds and shows the menu in onClick. */
class MenuButton final : public HelpedButton
{
public:
    explicit MenuButton (const juce::String& name);

    void setText (const juce::String& t) { if (text != t) { text = t; repaint(); } }
    const juce::String& getText() const noexcept { return text; }
    void setMonoText (bool m) { mono = m; }
    void setSmall (bool s) { small = s; }

    /** Text in the accent: a setting that changes what you hear from the usual (Listen off Output). */
    void setAccented (bool a) { if (accented != a) { accented = a; repaint(); } }
    float idealWidth() const;

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    juce::String text;
    bool mono = false, small = false, accented = false;
};

/** The control bar's one filled button, with a progress fill while it works. */
class FilledButton final : public HelpedButton
{
public:
    explicit FilledButton (const juce::String& name);

    void setText (const juce::String& t) { if (text != t) { text = t; repaint(); } }
    void setProgress (float p) { if (! juce::approximatelyEqual (p, progress)) { progress = p; repaint(); } }

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    juce::String text;
    float progress = -1.0f;     // < 0: not working
};

/** An on/off switch (Harsh's, inside its pill). */
class Switch final : public HelpedButton
{
public:
    explicit Switch (const juce::String& name);

    std::function<juce::Colour()> accent;
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

/**
    A band's solo, the "S" at the right end of its pill: lit while Listen plays that band's trigger,
    whichever way Listen got there. The owner sets Listen in onClick and lights it from Listen in update.
*/
class SoloButton final : public HelpedButton
{
public:
    explicit SoloButton (const juce::String& name);

    std::function<juce::Colour()> ink;          // the band's line colour
    void setLit (bool lit) { if (getToggleState() != lit) setToggleState (lit, juce::dontSendNotification); }
    bool isLit() const noexcept { return getToggleState(); }

    /** While its band is off: drawn quieter (hollow when lit), still clickable (Halite src/ui/DESIGN.md, Dimmed, still editable). */
    void setDimmed (bool d) { if (dimmed != d) { dimmed = d; repaint(); } }
    bool isDimmed() const noexcept { return dimmed; }

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

    static constexpr int hitSize = 22;
    static constexpr float diameter = 16.0f;

private:
    bool dimmed = false;
};

/**
    A band pill: the band's dot (hollow, filled when selected), the name, its solo at the right end; Harsh's carries its
    Switch beside it. The chip size is the spectrum's copy of the control bar's pill (Halite src/ui/DESIGN.md, Spectrum).
*/
class BandPill final : public HelpedButton
{
public:
    enum class Size { bar, chip };

    BandPill (const juce::String& name, bool withSwitch, Size = Size::bar);

    std::function<juce::Colour()> ink;          // the band's line and text colour
    void setSelected (bool s) { if (selected != s) { selected = s; setToggleState (s, juce::dontSendNotification); repaint(); } }
    bool isSelected() const noexcept { return selected; }

    Switch* getSwitch() noexcept { return toggle.get(); }
    SoloButton& getSolo() noexcept { return solo; }

    /** The width that holds the dot, the name in SemiBold (as selected), the switch and the solo. */
    int idealWidth() const;
    int idealHeight() const noexcept { return (int) metrics.height; }

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    void resized() override;

    static constexpr float height = 30.0f;

private:
    struct Metrics
    {
        float height, edge, dot, dotGap, fontSize;
        int soloWidth, switchWidth;
    };
    static constexpr Metrics barMetrics { height, 12.0f, 7.0f, 7.0f, type::button, 28, 24 };
    // 22 px tall: the solo's whole 22 px hit area fits in the round end.
    static constexpr Metrics chipMetrics { 22.0f, 8.0f, 6.0f, 5.0f, type::label, SoloButton::hitSize, 22 };
    static constexpr int nameGap = 4;

    const Metrics metrics;
    bool selected = false;
    SoloButton solo;
    std::unique_ptr<Switch> toggle;
};

} // namespace myzel::workbench
