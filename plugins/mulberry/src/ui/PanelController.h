#pragma once

#include "common/ui/EditorController.h"
#include "common/ui/Tip.h"
#include "plugin/Parameters.h"
#include "ui/EchoModel.h"
#include "ui/FactoryPresets.h"
#include "ui/Theme.h"

namespace mulberry
{
class MulberryProcessor;
}

namespace mulberry::ui
{

/**
    What the meaning-changing parameters currently say: Param A/B relabel with the machine, Time
    is a note value with Sync, the mode knob (Ⓜ) is Width, Right time (or note) or Steps with the
    mode, and Hold Mode makes Hold momentary.
*/
struct Meanings
{
    Machine machine = Machine::reel;
    Mode mode = Mode::single;
    bool synced = true;
    HoldMode holdMode = HoldMode::latch;

    bool operator== (const Meanings&) const = default;
};

/** What the Circuit control shows, in both views. */
struct CircuitShown
{
    juce::String text;          // the circuit Drive saturates ("Valve")
    bool byMachine = true;      // By machine chose it: the value is drawn dimmed
    bool idle = true;           // Drive is 0, where Circuit does nothing: the whole control dims
};

/**
    The editor's model, shared by both views: presets, A/B, the parameter meanings, value texts,
    the echo shape and Tap. It outlives the views. Message thread only.
*/
class PanelController : public EditorController
{
public:
    explicit PanelController (MulberryProcessor& processor);

    MulberryProcessor& getProcessor() noexcept { return processor; }

    Meanings readMeanings() const;

    /** The parameter the Time control edits: time, or note with Sync. */
    static const char* timeParameterId (const Meanings& m) noexcept;

    /** The parameter the mode knob edits: width (Single, Ping-Pong), timeRight / noteRight (Dual), steps (Pattern). */
    static const char* modeAmountParameterId (const Meanings& m) noexcept;

    /** The mode knob's legend ("WIDTH", "RIGHT TIME", "STEPS"). */
    static juce::String modeAmountLegend (Mode m);

    static juce::String characterLegend (Machine m, bool isParamB);
    static int characterSteps (Machine m, bool isParamB) noexcept;

    juce::String characterText (const Meanings& m, bool isParamB, float value01) const;

    /** A note value with its length at the current tempo, e.g. "1/8D  375 ms" (folded: "1/1D  3.0 s / 2"). */
    juce::String noteText (int noteIndex) const;
    static juce::String noteName (int noteIndex);
    juce::String noteLengthText (int noteIndex) const;
    static int noteIndexFromText (const juce::String& text);

    double currentBpm() const;
    bool hostHasTempo() const;

    /** The echo map's picture, from the current settings. */
    EchoShape currentShape() const;

    /**
        Tap: two or more taps set Time (free, in ms) and turn Sync off; the average of the last
        four intervals; a 2 s pause starts over. Returns true when it set the time.
    */
    bool tap (double nowSeconds);

    /**
        The CLEAR key, in both views: Clear is on while the key is held (one gesture), and a click
        from the keyboard or a screen reader is a press and release. Each press empties the echoes
        (the processor counts the press, however short). Not undoable.
    */
    void pressClear (bool isDown);
    void clearEchoes();

    /**
        The SYNC key, in both views. Turning Sync off first sets Time (and in Dual the right time)
        to the note's length at the tempo in use, folded as the read-out shows, and Feel to the
        offset it gave in ms, so the echoes stay where they are; it is all one undo step. Only the
        editor's key does this: Sync changed by automation, a preset, A/B or undo leaves the times
        and Feel as stored.
    */
    void setSynced (bool shouldBeSynced);

    /**
        A machine key or row, in both views: sets the machine, then A and B to its defaults
        (MachineInfo), as one undo step with one gesture each. Choosing the machine in use does
        nothing. Only the editor does this: automation, presets and A/B set the machine alone, and
        undo and redo restore all three.
    */
    void setMachine (Machine m);

    /** Where A or B starts on a machine (normalised): what its key sets (MachineInfo defaultA / defaultB). */
    float startingValue (Machine m, bool isParamB) const;

    /**
        Where A or B starts on the machine in use, read when asked: what double-click and Delete
        return A and B to in both views, so a machine changed by automation, a preset or undo counts.
    */
    float startingValueNow (bool isParamB) const;

    /** The free time a note plays at: its length at the tempo, folded under 4 s, within Time's range. */
    static float freeTimeForNote (int noteIndex, double bpm) noexcept;

    /** The free Feel (ms) that moves the heads as far as a synced Feel (a fraction of a 1/64 note) does, within ±30 ms. */
    static float freeFeelForSynced (float syncedFeel, double bpm) noexcept;

    /** The tempo synced times follow: the host's, or the BPM parameter without one. */
    double syncTempo() const;

    /** A machine key's (and studio row's) tip: the machine, its kind as the tag, what that kind means as context. */
    static myzel::ui::Tip machineTip (Machine m);
    static juce::String machineTagline (Machine m) { return info (m).tagline; }

    /** What a mode does, in the studio's words (its mode list is the only place that shows it). */
    static myzel::ui::Tip modeTip (Mode m);

    /** What Time does in a mode: the time between echoes, the left echo's time (Dual) or the pattern length. */
    static myzel::ui::Tip timeTip (Mode m);

    /** What Param A / B does on a machine, titled with its legend (their tips follow the machine). */
    static myzel::ui::Tip characterTip (Machine m, bool isParamB);

    /** What the knob beside Mode does in a mode: Width, Right time or Steps. */
    static myzel::ui::Tip modeAmountTip (Mode m);

    /** The circuit in use as Circuit prints it: the chosen one, or on By machine (choice 0) the machine's (drive::circuitInUse). */
    static juce::String circuitText (Machine m, int choiceIndex);

    /** Circuit's value text and dimming, from the parameters now (machine, Circuit, Drive). */
    CircuitShown circuitShown() const;

    /** circuitShown's two dims alone, without building the text (per frame). */
    bool circuitByMachine() const;
    bool circuitIdle() const;

    /** Circuit's tip: By machine names the machine's circuit, so it follows the machine. */
    static myzel::ui::Tip circuitTip (Machine m);

private:
    MulberryProcessor& processor;
    std::vector<double> taps;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PanelController)
};

} // namespace mulberry::ui
