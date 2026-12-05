#include "ui/PanelController.h"

#include "dsp/NoteValues.h"
#include "plugin/PluginProcessor.h"
#include "ui/Texts.h"

namespace mulberry::ui
{

namespace
{
    /** One end of a machine change in the undo history: undo and redo write Machine, A and B bracketed too. */
    class MachineChangeBracket final : public juce::UndoableAction
    {
    public:
        MachineChangeBracket (MulberryProcessor& p, bool opens) : processor (p), opening (opens) {}

        bool perform() override { mark (opening); return true; }
        bool undo() override { mark (! opening); return true; }
        int getSizeInUnits() override { return (int) sizeof (*this); }

    private:
        void mark (bool begin) { begin ? processor.beginMachineChange() : processor.endMachineChange(); }

        MulberryProcessor& processor;
        const bool opening;
    };

    void setAsGesture (juce::RangedAudioParameter& p, float value01)
    {
        p.beginChangeGesture();
        p.setValueNotifyingHost (value01);
        p.endChangeGesture();
    }
}

PanelController::PanelController (MulberryProcessor& p)
    : EditorController (p, p.getPresets()),
      processor (p)
{
}

Meanings PanelController::readMeanings() const
{
    Meanings m;
    m.machine = static_cast<Machine> (juce::jlimit (0, numMachines - 1, choice (params::machine)));
    m.mode = static_cast<Mode> (juce::jlimit (0, numModes - 1, choice (params::mode)));
    m.synced = flag (params::sync);
    m.holdMode = choice (params::holdMode) == (int) HoldMode::momentary ? HoldMode::momentary : HoldMode::latch;
    return m;
}

const char* PanelController::timeParameterId (const Meanings& m) noexcept
{
    return m.synced ? params::note : params::time;
}

const char* PanelController::modeAmountParameterId (const Meanings& m) noexcept
{
    switch (m.mode)
    {
        case Mode::dual:    return m.synced ? params::noteRight : params::timeRight;
        case Mode::pattern: return params::steps;
        case Mode::single:
        case Mode::pingPong: break;
    }
    return params::width;
}

juce::String PanelController::modeAmountLegend (Mode m)
{
    switch (m)
    {
        case Mode::dual:    return "RIGHT TIME";
        case Mode::pattern: return "STEPS";
        case Mode::single:
        case Mode::pingPong: break;
    }
    return "WIDTH";
}

juce::String PanelController::characterLegend (Machine m, bool isParamB)
{
    return isParamB ? info (m).paramB : info (m).paramA;
}

int PanelController::characterSteps (Machine m, bool isParamB) noexcept
{
    return isParamB ? info (m).paramBSteps : info (m).paramASteps;
}

juce::String PanelController::characterText (const Meanings& m, bool isParamB, float value01) const
{
    return params::characterText (m.machine, isParamB, value01 * 100.0f);
}

juce::String PanelController::noteText (int noteIndex) const
{
    const auto note = juce::jlimit (0, notes::count - 1, noteIndex);
    const auto folded = notes::fold (notes::lengthMs (note, currentBpm()), (double) maps::maxTimeMs);
    auto text = noteName (note) + "  " + params::formatMs (folded.ms);
    if (folded.octaves > 0)
        text << juce::String::fromUTF8 (" \xc2\xb7 folded");
    return text;
}

juce::String PanelController::noteName (int noteIndex)
{
    return notes::names[(size_t) juce::jlimit (0, notes::count - 1, noteIndex)];
}

juce::String PanelController::noteLengthText (int noteIndex) const
{
    const auto bpm = juce::jlimit (20.0, 999.0, currentBpm());
    const auto folded = notes::fold (notes::lengthMs (juce::jlimit (0, notes::count - 1, noteIndex), bpm), (double) maps::maxTimeMs);
    const auto wholeBpm = std::abs (bpm - std::round (bpm)) < 0.05;
    auto text = params::formatMs (folded.ms) + " at " + juce::String (bpm, wholeBpm ? 0 : 1) + " BPM";
    if (folded.octaves > 0)
        text << ", folded " << folded.octaves << (folded.octaves == 1 ? " octave" : " octaves");
    return text;
}

int PanelController::noteIndexFromText (const juce::String& text)
{
    const auto token = text.trim().upToFirstOccurrenceOf (" ", false, false).trim();
    for (int i = 0; i < notes::count; ++i)
        if (token.equalsIgnoreCase (notes::names[(size_t) i]))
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

EchoShape PanelController::currentShape() const
{
    const auto cs = processor.readSettings (currentBpm());
    EchoShape s;
    s.machine = cs.machine;
    s.plan = cs.plan;
    setMachineHeads (s.plan, cs.machine, cs.paramA, cs.paramB);
    s.timeMs = cs.timeMs;
    s.feedback = cs.feedback;
    s.synced = flag (params::sync);
    s.bpm = currentBpm();
    s.hold = cs.hold;
    s.bypassed = cs.bypass;
    s.foldedOctaves = processor.getMeters().foldedOctaves.load (std::memory_order_relaxed);
    return s;
}

bool PanelController::tap (double now)
{
    if (! taps.empty() && now - taps.back() > 2.0)
        taps.clear();
    taps.push_back (now);
    if (taps.size() > 5)
        taps.erase (taps.begin());
    if (taps.size() < 2)
        return false;

    const auto ms = (taps.back() - taps.front()) / (double) (taps.size() - 1) * 1000.0;
    auto& time = parameter (params::time);
    auto& sync = parameter (params::sync);
    time.beginChangeGesture();
    time.setValueNotifyingHost (time.convertTo0to1 ((float) juce::jlimit ((double) maps::minTimeMs, (double) maps::maxTimeMs, ms)));
    time.endChangeGesture();
    if (sync.getValue() > 0.5f)
    {
        sync.beginChangeGesture();
        sync.setValueNotifyingHost (0.0f);
        sync.endChangeGesture();
    }
    return true;
}

void PanelController::setSynced (bool shouldBeSynced)
{
    auto& sync = parameter (params::sync);
    if (shouldBeSynced == (sync.getValue() >= 0.5f))
        return;

    getUndoManager().beginNewTransaction();

    // The times and Feel go first, so the processor never reads Sync off with stale values.
    if (! shouldBeSynced)
    {
        const auto bpm = syncTempo();
        const auto setFreeTime = [this, bpm] (const char* timeId, const char* noteId)
        {
            auto& time = parameter (timeId);
            time.beginChangeGesture();
            time.setValueNotifyingHost (time.convertTo0to1 (freeTimeForNote (choice (noteId), bpm)));
            time.endChangeGesture();
        };
        setFreeTime (params::time, params::note);
        if (readMeanings().mode == Mode::dual)
            setFreeTime (params::timeRight, params::noteRight);

        auto& feel = parameter (params::feel);
        const auto freeFeel = feel.convertTo0to1 (freeFeelForSynced (feel.convertFrom0to1 (feel.getValue()), bpm));
        if (! juce::exactlyEqual (freeFeel, feel.getValue()))
        {
            feel.beginChangeGesture();
            feel.setValueNotifyingHost (freeFeel);
            feel.endChangeGesture();
        }
    }

    sync.beginChangeGesture();
    sync.setValueNotifyingHost (shouldBeSynced ? 1.0f : 0.0f);
    sync.endChangeGesture();
}

void PanelController::setMachine (Machine m)
{
    if (choice (params::machine) == (int) m)
        return;

    auto& um = getUndoManager();
    um.beginNewTransaction();
    um.perform (new MachineChangeBracket (processor, true));

    auto& machine = parameter (params::machine);
    auto& a = parameter (params::paramA);
    auto& b = parameter (params::paramB);
    setAsGesture (machine, machine.convertTo0to1 ((float) (int) m));
    setAsGesture (a, a.convertTo0to1 (100.0f * info (m).defaultA));
    setAsGesture (b, b.convertTo0to1 (100.0f * info (m).defaultB));

    um.perform (new MachineChangeBracket (processor, false));
}

float PanelController::freeTimeForNote (int noteIndex, double bpm) noexcept
{
    const auto folded = notes::fold (notes::lengthMs (juce::jlimit (0, notes::count - 1, noteIndex), bpm), (double) maps::maxTimeMs);
    return (float) juce::jlimit ((double) maps::minTimeMs, (double) maps::maxTimeMs, folded.ms);
}

float PanelController::freeFeelForSynced (float syncedFeel, double bpm) noexcept
{
    const auto ms = (double) syncedFeel / params::feelMaxMs * notes::lengthMs (notes::index1_64, bpm);
    return (float) juce::jlimit ((double) -params::feelMaxMs, (double) params::feelMaxMs, ms);
}

double PanelController::syncTempo() const
{
    if (hostHasTempo())
        return currentBpm();

    auto& bpm = parameter (params::bpm);
    return (double) bpm.convertFrom0to1 (bpm.getValue());
}

juce::String PanelController::machineDescription (Machine m)
{
    const auto sentence = [m]() -> const char*
    {
        switch (m)
        {
            case Machine::clean:  return "Clean: a perfect digital memory, every repeat exactly like the first. "
                                         "Glide sets what a Time change does.";
            case Machine::rack:   return "Rack: an early digital rack delay, grainy, with a limited top end. "
                                         "A Time change crossfades, with no pitch glide.";
            case Machine::bucket: return "Bucket: an analogue bucket-brigade chip, darker at long times. "
                                         "Its clock follows Time, so the pitch glides.";
            case Machine::oilCan: return "Oil Can: a drum spinning in oil, warbly and smeared, softer at longer times.";
            case Machine::loop:   return "Loop: a tape loop with three playback heads; a Time change bends every echo on the tape.";
            case Machine::reel:   return "Reel: a studio tape deck. Time slides the head, so the tone stays the same.";
            case Machine::drum:   return "Drum: a magnetic drum with four heads spread across Time, for multi-tap rhythms.";
        }
        return "";
    };

    const auto kind = info (m).kind == MachineKind::electronic ? tips::electronic : tips::mechanical;
    return juce::String (tips::machine) + " " + kind + " " + sentence();
}

juce::String PanelController::modeDescription (Mode m)
{
    switch (m)
    {
        case Mode::single:   return "Each side echoes itself. Width sets the spread; 0 is a mono echo.";
        case Mode::dual:     return "Two separate echoes: Time sets the left one and Right the right one. Cross-feed is on the Stereo card.";
        case Mode::pingPong: return "Echoes bounce between left and right; Width sets how far.";
        case Mode::pattern:  return "A rhythm of up to 16 echoes across Time, each with its own level: drag the steps in the echo graph. "
                                    "Steps and Pan are on the Stereo card, Groove on the Time card.";
    }
    return {};
}

juce::String PanelController::characterDescription (Machine m, bool isParamB)
{
    switch (m)
    {
        case Machine::clean:  return isParamB ? "Shift: each repeat climbs or falls in pitch, up to an octave."
                                              : "Glide: what a Time change sounds like, from a clean crossfade to a tape-style pitch glide.";
        case Machine::rack:   return isParamB ? "Rate: the unit's clock, shown as its bandwidth: how much top end the echoes keep."
                                              : "Bits: from 8-bit grain to clean 16-bit.";
        case Machine::bucket: return isParamB ? "Compander: the chip's noise reduction. At full it breathes and pumps a little, like the real ones."
                                              : "Chip: a shorter chip sounds darker and grittier at long times.";
        case Machine::oilCan: return isParamB ? "Oil: from new to old. Old oil is softer and leakier, with more belt slip."
                                              : "Brushes: one clean pickup, or a smeared cluster of five.";
        case Machine::loop:   return isParamB ? "Wear: from new to worn tape, with dropouts, ghosts of old passes and more wow."
                                              : "Heads: which playback heads play, at Time, 2x and 3x Time.";
        case Machine::reel:   return isParamB ? "Bias: how the tape is recorded. Under is brighter and distorts early; over is duller and cleaner."
                                              : "Speed: 7.5 ips is darker and fatter, 30 ips brighter and cleaner.";
        case Machine::drum:   return isParamB ? "Swell: every head feeds back, so the repeats pile up into a dense, swelling sustain."
                                              : "Heads: which of the four heads play. With Sync on, this picks a rhythm.";
    }
    return {};
}

juce::String PanelController::timeDescription (Mode m)
{
    switch (m)
    {
        case Mode::single:
        case Mode::pingPong: return tips::time;
        case Mode::dual:     return tips::timeDual;
        case Mode::pattern:  return tips::timePattern;
    }
    return {};
}

juce::String PanelController::modeAmountDescription (Mode m)
{
    switch (m)
    {
        case Mode::single:
        case Mode::pingPong: return tips::width;
        case Mode::dual:     return tips::rightTime;
        case Mode::pattern:  return tips::steps;
    }
    return {};
}

} // namespace mulberry::ui
