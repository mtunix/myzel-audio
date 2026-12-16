#pragma once

#include "common/ui/EditorController.h"
#include "common/ui/workbench/Help.h"

namespace myzel::workbench
{

/**
    What a workbench editor's parts share: parameter access in the workbench's terms, every edit as a host
    gesture and an undo step, the status line's help and short messages, and a signal that something every
    part may show changed. A plugin derives from it for its own meanings: the help texts, the steps and the
    status line's summary. Owned by the editor; message thread only.
*/
class Controller : public myzel::ui::EditorController
{
public:
    using EditorController::EditorController;

    /** A control's name and sentence, by parameter ID or by a name for a control that is not a parameter.
        The kit's own texts cover the header (preset, presetPrev, presetNext, ab, undo, redo, latency,
        settings); a plugin returns its own and falls back to these. */
    virtual HelpText help (const juce::String& id) const;

    /** One wheel notch or arrow key in travel (Shift takes a fifth of it). */
    virtual float step (const juce::String& id) const;

    /** The status line's right side; empty for none. */
    virtual juce::String modeSummary() const { return {}; }

    /** Undo and redo as the header's buttons run them, and whether it offers them: the history's, unless the plugin
        holds an edit the history records only when it ends, which these close or count first. A plugin's keys call
        the same two, so they and the buttons agree. */
    virtual void undo() { getUndoManager().undo(); }
    virtual void redo() { getUndoManager().redo(); }
    virtual bool canUndo() { return getUndoManager().canUndo(); }
    virtual bool canRedo() { return getUndoManager().canRedo(); }

    float plain (const char* id) const;
    float normalised (const char* id) const;
    juce::String text (const char* id) const;       // the parameter's read-out, minus sign typeset

    /** One edit: a host gesture and one undo step. */
    void setNormalised (const char* id, float value01);
    void setPlain (const char* id, float value);
    void toggle (const char* id);
    void resetToDefault (const char* id);

    /** Typed entry: the parameter's own parser reads the text; text it does not understand changes nothing. */
    void setFromText (const char* id, const juce::String& text);

    /** A drag or a burst of wheel steps: one gesture from begin to end. Two parameters edited as one
        (Speed: Auto and its release) open one undo transaction between them. */
    void beginEdit (const char* id, bool newTransaction = true);
    void endEdit (const char* id);

    void setHover (const juce::Component*, const HelpText&);
    void clearHover (const juce::Component*);
    void setFocusHelp (const juce::Component*, const HelpText&);
    void clearFocusHelp (const juce::Component*);
    HelpText currentHelp() const;

    /** The control whose help currentHelp() is: none for a message. */
    const juce::Component* currentHelpSource() const;

    /** A short message ("Threshold set to −14.2 dB"), shown for a moment in the status line. */
    void flash (const juce::String& title, const juce::String& message);
    bool isFlashing() const noexcept { return flashLeft > 0.0f; }

    /** Advances the message clock (the editor's frame clock). */
    void tick (float dt);

    /** Something every part may show changed (UI state, theme, a session restored): re-read and repaint. */
    struct Listener
    {
        virtual ~Listener() = default;
        virtual void uiChanged() = 0;
    };

    void addListener (Listener* l) { listeners.add (l); }
    void removeListener (Listener* l) { listeners.remove (l); }
    void notifyUiChanged() { listeners.call ([] (Listener& l) { l.uiChanged(); }); }

    static constexpr float flashSeconds = 3.0f;

private:
    juce::ListenerList<Listener> listeners;

    // Safe: a control can go while it holds the help (a slot removed), and the status line's link opens its card.
    juce::Component::SafePointer<juce::Component> hoverSource, focusSource;
    HelpText hoverHelp, focusHelp, flashHelp;
    float flashLeft = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Controller)
};

} // namespace myzel::workbench
