#include "ui/PanelController.h"

#include "dsp/AlgorithmInfo.h"
#include "plugin/PluginProcessor.h"
#include "ui/Texts.h"
#include "ui/UiState.h"

namespace cerulean::ui
{

PanelController::PanelController (CeruleanProcessor& p)
    : EditorController (p, p.getPresets()),
      processor (p)
{
}

//==============================================================================
Meanings PanelController::readMeanings() const
{
    Meanings m;
    m.algorithm = static_cast<Algorithm> (juce::jlimit (0, numAlgorithms - 1, choice (params::algorithm)));
    m.preDelaySynced = flag (params::preDelaySync);
    m.echoNoteOnParamA = m.algorithm == Algorithm::echo && flag (params::echoSync);
    m.freezeMode = choice (params::freezeMode) == (int) FreezeMode::momentary ? FreezeMode::momentary : FreezeMode::latch;
    return m;
}

const char* PanelController::preDelayParameterId (const Meanings& m) noexcept
{
    return m.preDelaySynced ? params::preDelayNote : params::preDelay;
}

const char* PanelController::paramAParameterId (const Meanings& m) noexcept
{
    return m.echoNoteOnParamA ? params::echoNote : params::paramA;
}

juce::String PanelController::characterLegend (Algorithm a, bool isParamB)
{
    const auto legends = params::characterLegends (a);
    return isParamB ? legends.second : legends.first;
}

int PanelController::characterSteps (Algorithm a, bool isParamB) noexcept
{
    return isParamB ? info (a).paramBSteps : info (a).paramASteps;
}

juce::String PanelController::preDelayText (const Meanings& m, float value01) const
{
    if (m.preDelaySynced)
        return noteText (juce::roundToInt (value01 * (float) (numNoteValues - 1)));

    return parameter (params::preDelay).getText (value01, 32);
}

juce::String PanelController::characterText (const Meanings& m, bool isParamB, float value01) const
{
    if (! isParamB && m.echoNoteOnParamA)
        return noteText (juce::roundToInt (value01 * (float) (numNoteValues - 1)));

    return params::characterText (m.algorithm, isParamB, value01 * 100.0f);
}

juce::String PanelController::noteText (int noteIndex) const
{
    const auto note = juce::jlimit (0, numNoteValues - 1, noteIndex);
    const auto bpm = juce::jlimit (20.0, 999.0, currentBpm());
    const auto ms = 60000.0 / bpm * noteValueInBeats (static_cast<NoteValue> (note));
    return params::noteValueNames()[note] + "  " + juce::String (juce::roundToInt (ms)) + " ms";
}

juce::String PanelController::noteName (int noteIndex)
{
    return params::noteValueNames()[juce::jlimit (0, numNoteValues - 1, noteIndex)];
}

juce::String PanelController::noteLengthText (int noteIndex) const
{
    const auto note = juce::jlimit (0, numNoteValues - 1, noteIndex);
    const auto bpm = juce::jlimit (20.0, 999.0, currentBpm());
    const auto ms = 60000.0 / bpm * noteValueInBeats (static_cast<NoteValue> (note));
    const auto wholeBpm = std::abs (bpm - std::round (bpm)) < 0.05;
    return juce::String (juce::roundToInt (ms)) + " ms at " + (wholeBpm ? juce::String (juce::roundToInt (bpm)) : juce::String (bpm, 1)) + " BPM";
}

int PanelController::noteIndexFromText (const juce::String& text)
{
    const auto token = text.trim().upToFirstOccurrenceOf (" ", false, false).trim();
    const auto names = params::noteValueNames();

    for (int i = 0; i < names.size(); ++i)
        if (names[i].equalsIgnoreCase (token))
            return i;

    return -1;
}

double PanelController::currentBpm() const
{
    return processor.getMeters().bpm.load (std::memory_order_relaxed);
}

bool PanelController::hostHasTempo() const
{
    return processor.getMeters().hostHasTempo.load (std::memory_order_relaxed);
}

double PanelController::syncTempo() const
{
    if (hostHasTempo())
        return currentBpm();

    auto& bpm = parameter (params::bpm);
    return (double) bpm.convertFrom0to1 (bpm.getValue());
}

void PanelController::setPreDelaySynced (bool shouldBeSynced)
{
    auto& sync = parameter (params::preDelaySync);
    if (shouldBeSynced == (sync.getValue() >= 0.5f))
        return;

    getUndoManager().beginNewTransaction();

    // Pre-delay goes first, so the processor never reads Sync off with a stale time.
    if (! shouldBeSynced)
    {
        auto& preDelay = parameter (params::preDelay);
        preDelay.beginChangeGesture();
        preDelay.setValueNotifyingHost (preDelay.convertTo0to1 (freePreDelayForNote (choice (params::preDelayNote), syncTempo())));
        preDelay.endChangeGesture();
    }

    sync.beginChangeGesture();
    sync.setValueNotifyingHost (shouldBeSynced ? 1.0f : 0.0f);
    sync.endChangeGesture();
}

float PanelController::freePreDelayForNote (int noteIndex, double bpm) noexcept
{
    const auto note = static_cast<NoteValue> (juce::jlimit (0, numNoteValues - 1, noteIndex));
    const auto ms = 60000.0 / juce::jlimit (20.0, 999.0, bpm) * noteValueInBeats (note);
    return (float) juce::jlimit (0.0, (double) params::preDelayMaxMs, ms);
}

//==============================================================================
TailShape PanelController::currentTailShape() const
{
    const auto cs = processor.readSettings (currentBpm());

    TailShape s;
    s.algorithm = cs.algorithm;
    s.decaySeconds = cs.engine.decaySeconds;
    s.preDelayMs = cs.preDelayMs;
    s.sizeScale = cs.engine.sizeScale;
    s.lowEnd = cs.engine.lowEnd;
    s.tone = cs.engine.tone;
    s.paramA = cs.engine.paramA;
    s.paramB = cs.engine.paramB;
    s.echoTimeMs = cs.engine.echoTimeMs;
    s.diffusion = cs.engine.diffusion;
    s.freeze = cs.freeze;
    s.layering = cs.freeze && cs.freezeLayer;
    s.bypassed = flag (params::bypass);
    s.trailsRinging = s.bypassed && flag (params::trails);
    return s;
}

myzel::ui::Tip PanelController::algorithmTip (Algorithm a)
{
    struct Text
    {
        const char* sound;
        juce::StringArray goodFor;
    };

    const auto text = [a]() -> Text
    {
        switch (a)
        {
            case Algorithm::room:   return { "Natural small and medium rooms. It can make a DI track sound like it was recorded in a room.",
                                             { "drums", "vocals" } };
            case Algorithm::hall:   return { "A big, smooth concert hall with gentle movement.", { "everything" } };
            case Algorithm::plate:  return { "A bright steel plate, dense from the first moment.", { "vocals", "snare", "clean guitar" } };
            case Algorithm::spring: return { "An amp's spring tank, with drip and splash.", { "surf", "twang", "dub" } };
            case Algorithm::nimbus: return { "A huge, dark cloud of reverb.", { "pads", "drones", "ambient guitar" } };
            case Algorithm::halo:   return { "Shimmer: a pitch-shifted copy rises through the tail.", { "swells", "pads", "soaring leads" } };
            case Algorithm::rise:   return { "A volume swell: every note fades in without its attack, then rings out in a hall.",
                                             { "violin-like guitar", "ambient textures" } };
            case Algorithm::billow: return { "Keeps growing after you stop playing, then fades.", { "post-rock", "cinematic swells" } };
            case Algorithm::choir:  return { "Eerie vowel-like voices rise out of the tail.", { "pads", "sound design" } };
            case Algorithm::echo:   return { "A wobbly tape echo melting into a plate.", { "lead lines", "dub", "rhythmic ambience" } };
        }

        return {};
    }();

    return myzel::ui::Tip (text.sound).withTitle (info (a).name).withTag (tips::algorithmTag).withGoodFor (text.goodFor).withManual ("algorithm");
}

myzel::ui::Tip PanelController::characterTip (Algorithm a, bool isParamB)
{
    struct Text
    {
        const char* title;
        const char* text;
    };

    const auto text = [a, isParamB]() -> Text
    {
        switch (a)
        {
            case Algorithm::room:   return isParamB ? Text { "Walls", "Soft walls sound dark and absorbent, hard walls bright and lively." }
                                                    : Text { "Early/Late", "More early reflections for a tight room, more late tail for a bigger one." };
            case Algorithm::hall:   return isParamB ? Text { "Build", "A dense wall of reverb at once, or a hall that swells in slowly." }
                                                    : Text { "Early", "How loud the first reflections are." };
            case Algorithm::plate:  return isParamB ? Text { "Metal", "How much of the plate's bright metallic ring you hear." }
                                                    : Text { "Density", "Grainy or smooth." };
            case Algorithm::spring: return isParamB ? Text { "Drip", "From a subtle drip to full surf splash." }
                                                    : Text { "Springs", "How many springs are in the tank, one to three." };
            case Algorithm::nimbus: return isParamB ? Text { "Distance", "Close, or far away with a slower, softer start." }
                                                    : Text { "Density", "A sparse cloud of echoes, or thick fog." };
            case Algorithm::halo:   return isParamB ? Text { "Amount", "From plain reverb to full shimmer." }
                                                    : Text { "Interval", "How far the shimmer is pitched, in semitones." };
            case Algorithm::rise:   return isParamB ? Text { "Blend", "Swell only the reverb, or your dry note too." }
                                                    : Text { "Rise time", "How slowly each note swells in." };
            case Algorithm::billow: return isParamB ? Text { "Feedback", "From a subtle swell to a huge build." }
                                                    : Text { "Bloom", "How long the reverb keeps growing after the note." };
            case Algorithm::choir:  return isParamB ? Text { "Voices", "From one voice to a choir of four." }
                                                    : Text { "Vowel", "Which vowel the voices sing, morphing from A to U." };
            case Algorithm::echo:   return isParamB ? Text { "Repeats", "From a single echo to near-endless." }
                                                    : Text { "Echo time", "The time between repeats. With Sync on, a note value." };
        }

        return { "", "" };
    }();

    return myzel::ui::Tip (text.text).withTitle (text.title).withTag (juce::String (info (a).name) + " algorithm").withManual (isParamB ? "paramB" : "paramA");
}

juce::String PanelController::algorithmTagline (Algorithm a)
{
    switch (a)
    {
        case Algorithm::room:   return "Natural space";
        case Algorithm::hall:   return "Concert hall";
        case Algorithm::plate:  return "Dense, bright";
        case Algorithm::spring: return "Amp tank";
        case Algorithm::nimbus: return "Ambient cloud";
        case Algorithm::halo:   return "Shimmer";
        case Algorithm::rise:   return "Volume swell";
        case Algorithm::billow: return "Blooming";
        case Algorithm::choir:  return "Vowel voices";
        case Algorithm::echo:   return "Tape into plate";
    }

    return {};
}

} // namespace cerulean::ui
