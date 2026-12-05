#pragma once

#include "plugin/Parameters.h"
#include "ui/FactoryPresets.h"
#include "ui/TailModel.h"
#include "common/ui/EditorController.h"
#include "common/ui/Tip.h"
#include "ui/Theme.h"

namespace cerulean
{
class CeruleanProcessor;
}

namespace cerulean::ui
{

/**
    What the meaning-changing parameters currently say. Several controls change what they do
    with these: Param A/B relabel with the algorithm, Pre-delay becomes a note value with Sync,
    Param A picks the echo note with Echo + Echo Sync, and Freeze Mode makes Freeze momentary.
*/
struct Meanings
{
    Algorithm algorithm = Algorithm::hall;
    bool preDelaySynced = false;
    bool echoNoteOnParamA = false;      // Echo is selected and Echo Sync is on
    FreezeMode freezeMode = FreezeMode::latch;

    bool operator== (const Meanings&) const = default;
};

/**
    The editor's model, shared by both views (panel and studio): presets, A/B compare, the
    parameter meanings, value texts and the tail shape. It outlives the view, so switching views
    keeps the preset browser and A/B state, and the views never duplicate this logic.

    Message thread only.
*/
class PanelController : public EditorController
{
public:
    explicit PanelController (CeruleanProcessor& processor);

    CeruleanProcessor& getProcessor() noexcept { return processor; }

    //==============================================================================
    Meanings readMeanings() const;

    /** The parameter the Pre-delay control edits: preDelay, or preDelayNote with Sync on. */
    static const char* preDelayParameterId (const Meanings& m) noexcept;

    /** The parameter the Param A control edits: paramA, or echoNote with Echo + Echo Sync. */
    static const char* paramAParameterId (const Meanings& m) noexcept;

    /** Param A / B legend for the algorithm (front-panel caps, e.g. "INTERVAL"). */
    static juce::String characterLegend (Algorithm a, bool isParamB);

    /** Positions of a stepped Param A / B (e.g. Halo's five intervals), or 0 if continuous. */
    static int characterSteps (Algorithm a, bool isParamB) noexcept;

    /** Value text of the Pre-delay control for a normalised value of the parameter it edits. */
    juce::String preDelayText (const Meanings& m, float value01) const;

    /** Value text of Param A / B for a normalised value of the parameter it edits. */
    juce::String characterText (const Meanings& m, bool isParamB, float value01) const;

    /** A note value with its length at the current tempo, e.g. "1/8D  375 ms". */
    juce::String noteText (int noteIndex) const;

    /** A note value's name alone, e.g. "1/8D". */
    static juce::String noteName (int noteIndex);

    /** A note value's length at the current tempo, e.g. "375 ms at 120 BPM". */
    juce::String noteLengthText (int noteIndex) const;

    /** Parses typed text into a note value index ("1/8D", "1/8d  375 ms"); -1 if none matches. */
    static int noteIndexFromText (const juce::String& text);

    double currentBpm() const;
    bool hostHasTempo() const;

    /** The tempo synced times follow: the host's, or the BPM parameter without one. */
    double syncTempo() const;

    /**
        Pre-delay's SYNC key, in both views. Turning Sync off first sets Pre-delay to the note's
        length at the tempo in use (at most 500 ms), so the reverb starts where it did; Sync and
        Pre-delay are one undo step. Only the editor's key does this: Sync changed by automation,
        a preset, A/B or undo leaves Pre-delay as stored.
    */
    void setPreDelaySynced (bool shouldBeSynced);

    /** The free Pre-delay a note plays at: its length at the tempo, within Pre-delay's 0 - 500 ms. */
    static float freePreDelayForNote (int noteIndex, double bpm) noexcept;

    //==============================================================================
    /** The decay envelope the tail displays draw, from the current settings. */
    TailShape currentTailShape() const;

    /** An algorithm key's (and studio row's) tip: what it sounds like, tagged Algorithm, and what it is good for. */
    static myzel::ui::Tip algorithmTip (Algorithm a);

    /** What Param A / B does on an algorithm, titled with its legend and tagged with the algorithm (their tips follow the algorithm). */
    static myzel::ui::Tip characterTip (Algorithm a, bool isParamB);

    /** A few words on an algorithm's character (the studio view's algorithm list). */
    static juce::String algorithmTagline (Algorithm a);

private:
    CeruleanProcessor& processor;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PanelController)
};

} // namespace cerulean::ui
