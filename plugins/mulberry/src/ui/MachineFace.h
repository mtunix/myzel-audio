#pragma once

#include "dsp/MachineInfo.h"
#include "dsp/drive/DriveFit.h"

#include <juce_core/juce_core.h>

#include <span>

namespace mulberry::ui
{

/** How a character knob's scale prints its marks (MainPanel). */
enum class ScaleLayout
{
    spread,     // marks evenly from one end of the travel to the other, over the knob's own ticks
    ticked,     // the same, with a tick at each mark instead
    stepped     // one mark per position, at its centre, a tick at each; an empty mark prints nothing
};

/** Param A or B on one machine, as the views show it. */
struct KnobFace
{
    const char* tip = "";
    ScaleLayout scale = ScaleLayout::spread;
    std::span<const char* const> marks;                 // printed upper case, "+" as "·"
    bool centreDetent = false;
    juce::String (*readOut) (float x01, float percent) = nullptr;
    bool exactEnds = false;                             // the read-outs at 0 and 100 %, typed, set exactly those
};

/**
    The UI's half of a machine's spec (the other is MachineInfo, JUCE-free): its tip, and its
    Param A and B's scale, read-out and tip. Indexed by Machine.
*/
struct MachineFace
{
    Machine machine = Machine::clean;
    const char* tip = "";                               // what it sounds like (machineTip)
    KnobFace a, b;

    const KnobFace& knob (bool isParamB) const noexcept { return isParamB ? b : a; }
};

namespace face
{
    inline juce::String percent (float percent) { return juce::String (juce::roundToInt (percent)) + " %"; }

    /** Between the snapped ends, never 0 % or 100 %. */
    inline juce::String innerPercent (float percent) { return juce::String (juce::jlimit (1, 99, juce::roundToInt (percent))) + " %"; }

    inline constexpr std::array<const char*, 2> fadeGlide { "FADE", "GLIDE" };
    inline constexpr std::array<const char*, 3> bits { "8", "12", "16" };
    inline constexpr std::array<const char*, 4> chips { "1K", "2K", "4K", "8K" };
    inline constexpr std::array<const char*, 2> brushes { "1", "5" };
    inline constexpr std::array<const char*, 3> speeds { "7.5", "15", "30" };
    // Fifteen positions: head 1, head 4 (the last single), all four heads.
    inline constexpr std::array<const char*, 15> drumHeads { "1", "", "", "4", "", "", "", "", "", "", "", "", "", "", "ALL" };
    inline constexpr std::array<const char*, 2> offFull { "OFF", "FULL" };
    inline constexpr std::array<const char*, 2> rates { "6K", "20K" };
    inline constexpr std::array<const char*, 2> newOld { "NEW", "OLD" };
    inline constexpr std::array<const char*, 2> newWorn { "NEW", "WORN" };
    inline constexpr std::array<const char*, 3> bias { "UNDER", "NOM", "OVER" };
    inline constexpr std::array<const char*, 2> adapt { "SYL", "INST" };
}

inline constexpr std::array<MachineFace, numMachines> machineFaces { {
    { .machine = Machine::clean,
      .tip = "A perfect digital memory, every repeat exactly like the first. Glide sets what a Time change does.",
      .a = { .tip = "What a Time change sounds like, from a clean crossfade to a tape-style pitch glide.",
             .marks = face::fadeGlide,
             .readOut = [] (float x, float pct) -> juce::String
             {
                 if (x < 0.02f) return "Crossfade";
                 if (x > 0.98f) return "Glide";
                 return face::percent (pct);
             } },
      .b = { .tip = "Each repeat plays backwards. Part way, the echo and its reverse play together.",
             .marks = face::offFull,
             // Off and Reverse are where the DSP snaps to exactly forward and exactly reversed.
             .readOut = [] (float x, float pct) -> juce::String
             {
                 const auto r = character::reverse (x);
                 if (r <= 0.0f) return "Off";
                 if (r >= 1.0f) return "Reverse";
                 return face::innerPercent (pct);
             },
             .exactEnds = true } },

    { .machine = Machine::rack,
      .tip = "An early digital rack delay, grainy, with a limited top end. A Time change crossfades, with no pitch glide.",
      .a = { .tip = "From 8-bit grain to clean 16-bit.",
             .scale = ScaleLayout::ticked, .marks = face::bits,
             .readOut = [] (float x, float) { return juce::String (character::bits (x)) + " bits"; } },
      .b = { .tip = "The unit's clock, shown as its bandwidth: how much top end the echoes keep.",
             .marks = face::rates,
             .readOut = [] (float x, float) { return juce::String (character::rateHz (x) / 1000.0f, 1) + " kHz"; } } },

    { .machine = Machine::bucket,
      .tip = "An analogue bucket-brigade chip, darker at long times. Its clock follows Time, so the pitch glides.",
      .a = { .tip = "A shorter chip sounds darker and grittier at long times.",
             .scale = ScaleLayout::stepped, .marks = face::chips,
             .readOut = [] (float x, float) { return juce::String (character::chipStages (x)) + " stages"; } },
      .b = { .tip = "The chip's noise reduction. At full it breathes and pumps a little, like the real ones.",
             .marks = face::offFull,
             .readOut = [] (float x, float pct) { return x < 0.02f ? juce::String ("Off") : face::percent (pct); } } },

    { .machine = Machine::oilCan,
      .tip = "A drum spinning in oil, warbly and smeared, softer at longer times.",
      .a = { .tip = "One clean pickup, or a smeared cluster of five.",
             .marks = face::brushes,
             .readOut = [] (float x, float pct) { return x < 0.02f ? juce::String ("One") : face::percent (pct); } },
      .b = { .tip = "From new to old. Old oil is softer and leakier, with more belt slip.",
             .marks = face::newOld,
             .readOut = [] (float x, float pct) -> juce::String
             {
                 if (x < 0.02f) return "Fresh";
                 if (x > 0.98f) return "Old";
                 return face::percent (pct);
             } } },

    { .machine = Machine::loop,
      .tip = "A tape loop with three playback heads; a Time change bends every echo on the tape.",
      .a = { .tip = "Which playback heads play, at Time, 2x and 3x Time.",
             .scale = ScaleLayout::stepped, .marks = character::headNames,
             .readOut = [] (float x, float) { return juce::String (character::headNames[(size_t) character::step (x, 7)]); } },
      .b = { .tip = "From new to worn tape, with dropouts, ghosts of old passes and more wow.",
             .marks = face::newWorn,
             .readOut = [] (float x, float pct) { return x < 0.02f ? juce::String ("New") : face::percent (pct); } } },

    { .machine = Machine::reel,
      .tip = "A studio tape deck. Time slides the head, so the tone stays the same.",
      .a = { .tip = "7.5 ips is darker and fatter, 30 ips brighter and cleaner.",
             .scale = ScaleLayout::stepped, .marks = face::speeds,
             .readOut = [] (float x, float)
             {
                 const auto ips = character::speedIps (x);
                 return (ips < 10.0f ? juce::String (ips, 1) : juce::String (juce::roundToInt (ips))) + " ips";
             } },
      .b = { .tip = "How the tape is recorded. Under is brighter and distorts early; over is duller and cleaner.",
             .marks = face::bias, .centreDetent = true,
             .readOut = [] (float x, float) -> juce::String
             {
                 const auto b = character::bias (x);
                 if (std::abs (b) < 0.02f) return "Nominal";
                 return (b < 0.0f ? "Under " : "Over ") + juce::String (juce::roundToInt (std::abs (b) * 100.0f));
             } } },

    { .machine = Machine::drum,
      .tip = "A magnetic drum with four heads spread across Time, for multi-tap rhythms.",
      .a = { .tip = "Which of the four heads play. With Sync on, this picks a rhythm.",
             .scale = ScaleLayout::stepped, .marks = face::drumHeads,
             .readOut = [] (float x, float) { return juce::String (character::drumHeadNames[(size_t) character::step (x, 15)]); } },
      .b = { .tip = "Every head feeds back, so the repeats pile up into a dense, swelling sustain.",
             .marks = face::offFull,
             .readOut = [] (float x, float pct) { return x < 0.02f ? juce::String ("Off") : face::percent (pct); } } },

    { .machine = Machine::delta,
      .tip = "A 1-bit codec, grainy at long times; loud highs break up. Its clock follows Time, so the pitch glides.",
      .a = { .tip = "Less memory clocks slower for the same Time: grainier, and loud highs break up sooner.",
             .scale = ScaleLayout::stepped, .marks = character::memoryNames,
             // No unit: "512k bits" does not fit beside MEMORY in a studio card's row.
             .readOut = [] (float x, float) { return juce::String (character::memoryNames[(size_t) character::step (x, 4)]); } },
      .b = { .tip = "How the step follows the sound: syllabic breathes with the playing, instant crackles on every attack.",
             .marks = face::adapt,
             // Syllabic and Instant are where the DSP snaps to exactly one step generator.
             .readOut = [] (float x, float pct) -> juce::String
             {
                 const auto a = character::adapt (x);
                 if (a <= 0.0f) return "Syllabic";
                 if (a >= 1.0f) return "Instant";
                 return face::innerPercent (pct);
             } } },
} };

namespace face
{
    constexpr bool indexedByMachine() noexcept
    {
        for (int i = 0; i < numMachines; ++i)
            if ((int) machineFaces[(size_t) i].machine != i)
                return false;
        return true;
    }
}

static_assert (face::indexedByMachine(), "machineFaces lists the machines in the enum's order");

inline const MachineFace& machineFace (Machine m) noexcept
{
    return machineFaces[(size_t) std::clamp ((int) m, 0, numMachines - 1)];
}

/** A scale mark as printed: upper case, heads joined by a middle dot ("1·2"). */
inline juce::String scaleText (const char* mark)
{
    return juce::String (mark).toUpperCase().replace ("+", juce::String::fromUTF8 ("\xc2\xb7"));
}

/** What each Drive circuit is, in driveCircuitsSentence. */
inline constexpr std::array<const char*, dsp::drive::numCircuits> circuitNouns { "a console", "a transistor stage", "a valve" };

/** "A, B and C". */
inline juce::String listed (const juce::StringArray& items)
{
    if (items.size() < 2)
        return items.joinIntoString ({});
    return items.joinIntoString (", ", 0, items.size() - 1) + " and " + items[items.size() - 1];
}

/** Drive's context: each circuit and the machines that record through it (drive::circuitFor), in panel order. */
inline juce::String driveCircuitsSentence()
{
    juce::StringArray parts;
    for (int c = 0; c < dsp::drive::numCircuits; ++c)
    {
        juce::StringArray names;
        for (const auto m : machineOrder)
            if (dsp::drive::circuitFor (m) == static_cast<dsp::drive::Circuit> (c))
                names.add (info (m).name);
        if (! names.isEmpty())
            parts.add (juce::String (circuitNouns[(size_t) c]) + " on " + listed (names));
    }
    return "Each machine has its own circuit: " + parts.joinIntoString (", ") + ".";
}

} // namespace mulberry::ui
