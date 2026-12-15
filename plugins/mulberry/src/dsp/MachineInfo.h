#pragma once

#include "dsp/Machines.h"
#include "dsp/TapPlan.h"
#include "dsp/drive/Circuit.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace mulberry
{

/** Mappings from the shared Param A / Param B (0..1) to each machine's physical settings. */
namespace character
{
    /** The normalised value at the centre of a step (what a stepped knob snaps to). */
    constexpr float stepCentre (int index, int steps) noexcept
    {
        return ((float) std::clamp (index, 0, steps - 1) + 0.5f) / (float) steps;
    }

    inline float clamp01 (float x) noexcept { return std::clamp (x, 0.0f, 1.0f); }

    /** A stepped control: 0..1 -> 0 .. steps-1, equal shares of the knob travel. */
    inline int step (float x01, int steps) noexcept
    {
        return std::clamp ((int) std::floor (clamp01 (x01) * (float) steps), 0, steps - 1);
    }

    // Clean
    inline float glide (float a) noexcept { return clamp01 (a); }
    // 0 forward .. 1 every repeat reversed; the read-out's Off and Reverse are exactly that (B glides, so the snap is smooth).
    inline float reverse (float b) noexcept { return b < 0.005f ? 0.0f : (b > 0.995f ? 1.0f : clamp01 (b)); }

    // Rack
    inline int bits (float a) noexcept { return 8 + step (a, 9); }
    inline float rateHz (float b) noexcept { return 6000.0f * std::pow (20.0f / 6.0f, clamp01 (b)); }

    // Bucket
    inline int chipStages (float a) noexcept { return 1024 << step (a, 4); }
    inline float compander (float b) noexcept { return clamp01 (b); }

    // Oil Can
    inline float brushes (float a) noexcept { return clamp01 (a); }
    inline float oil (float b) noexcept { return clamp01 (b); }

    // Loop: the classic seven head combinations, as a bit mask of heads 1..3.
    inline constexpr std::array<int, 7> headMasks { 0b001, 0b010, 0b100, 0b011, 0b110, 0b101, 0b111 };
    inline constexpr std::array<const char*, 7> headNames { "1", "2", "3", "1+2", "2+3", "1+3", "1+2+3" };
    inline int headMask (float a) noexcept { return headMasks[(size_t) step (a, 7)]; }
    inline float wear (float b) noexcept { return clamp01 (b); }

    // Reel
    inline constexpr std::array<float, 3> speedsIps { 7.5f, 15.0f, 30.0f };
    inline float speedIps (float a) noexcept { return speedsIps[(size_t) step (a, 3)]; }
    inline float bias (float b) noexcept { return 2.0f * clamp01 (b) - 1.0f; }   // -1 under .. +1 over

    // Drum: every combination of its four heads (1/4 .. 4/4 of Time), singles first.
    inline constexpr std::array<int, 15> drumHeadMasks { 0b0001, 0b0010, 0b0100, 0b1000, 0b0011, 0b0110, 0b1100, 0b0101,
                                                         0b1010, 0b1001, 0b0111, 0b1110, 0b1011, 0b1101, 0b1111 };
    inline constexpr std::array<const char*, 15> drumHeadNames { "1", "2", "3", "4", "1+2", "2+3", "3+4", "1+3",
                                                                 "2+4", "1+4", "1+2+3", "2+3+4", "1+2+4", "1+3+4", "1+2+3+4" };
    inline int drumHeadMask (float a) noexcept { return drumHeadMasks[(size_t) step (a, 15)]; }
    inline float swell (float b) noexcept { return clamp01 (b); }

    // Delta: the bit memory, and the step adaptation from syllabic (CVSD, 0) to instant (Jayant, 1).
    inline constexpr std::array<const char*, 4> memoryNames { "64k", "128k", "256k", "512k" };
    inline int memoryBits (float a) noexcept { return 65536 << step (a, 4); }
    // The read-out's Syllabic and Instant are exactly the two codecs (ADAPT glides, so the snap is smooth).
    inline float adapt (float b) noexcept { return b < 0.005f ? 0.0f : (b > 0.995f ? 1.0f : clamp01 (b)); }
}

/** Electronic: a circuit holds the sound. Mechanical: a moving medium does (PLAN.md, The machines). */
enum class MachineKind
{
    electronic,
    mechanical
};

/**
    What a machine is, for everything but constructing its DSP (MachineFactory): parameter text,
    the Drive circuit, the tap plan's heads, the UI and the tests. Header-only and JUCE-free; the
    UI's half (scale marks, read-outs, tips) is ui/MachineFace.h.
*/
struct MachineInfo
{
    Machine machine = Machine::clean;
    const char* name = "";          // display name, also the Machine choice parameter's strings
    const char* key = "";           // lower case: golden files and MulberryMeasure names
    const char* tagline = "";       // a few words on its character (studio list)
    const char* paramA = "";        // front-panel legend of Param A on this machine
    const char* paramB = "";
    int paramASteps = 0;            // > 0: Param A is a switch with this many positions
    int paramBSteps = 0;
    float cpuBudgetPercent = 2.0f;  // PLAN.md, 48 kHz stereo, Single mode
    MachineKind kind = MachineKind::electronic;
    float defaultA = 0.5f;          // Param A / B (0..1) where an editor machine change sets them
    float defaultB = 0.5f;
    dsp::drive::Circuit driveCircuit = dsp::drive::Circuit::desk;   // what Drive saturates on By machine
    float passDb = 0.0f;            // nominal loss per pass at 1 kHz, for the echo map's picture
    int (*heads) (float paramA) noexcept = nullptr;      // Param A picks the machine's own heads (a bit mask)
    float headUnit = 1.0f;          // the heads' spacing, a fraction of Time
    int swellHeads = 0;             // > 0: Param B (Swell) feeds back from this many heads
    float (*reverse) (float paramB) noexcept = nullptr;  // Param B reverses the repeats (0 forward .. 1)
};

inline constexpr std::array<MachineInfo, numMachines> machineInfos { {
    // Defaults: the gates' settings (PLAN.md, Measured status), stepped controls on a position's centre.
    { .machine = Machine::clean, .name = "Clean", .key = "clean", .tagline = "Ideal memory", .paramA = "GLIDE", .paramB = "REVERSE",
      .cpuBudgetPercent = 2.0f, .kind = MachineKind::electronic,
      .defaultA = 0.5f, .defaultB = 0.0f,                                 // half glide, no reverse
      .driveCircuit = dsp::drive::Circuit::desk, .passDb = 0.0f, .reverse = character::reverse },
    { .machine = Machine::rack, .name = "Rack", .key = "rack", .tagline = "Early digital", .paramA = "BITS", .paramB = "RATE",
      .paramASteps = 9, .cpuBudgetPercent = 3.0f, .kind = MachineKind::electronic,
      .defaultA = character::stepCentre (8, 9), .defaultB = 0.5f,         // 16 bits, 11 kHz
      .driveCircuit = dsp::drive::Circuit::desk, .passDb = -0.05f },
    { .machine = Machine::bucket, .name = "Bucket", .key = "bucket", .tagline = "BBD chip", .paramA = "CHIP", .paramB = "COMPANDER",
      .paramASteps = 4, .cpuBudgetPercent = 4.0f, .kind = MachineKind::electronic,
      .defaultA = character::stepCentre (3, 4), .defaultB = 0.0f,         // 8192 stages, no compander
      .driveCircuit = dsp::drive::Circuit::classA, .passDb = -0.4f },
    { .machine = Machine::oilCan, .name = "Oil Can", .key = "oilcan", .tagline = "Oil drum", .paramA = "BRUSHES", .paramB = "OIL",
      .cpuBudgetPercent = 4.0f, .kind = MachineKind::mechanical,
      .defaultA = 0.0f, .defaultB = 0.5f,                                 // one pickup, oil half worn
      .driveCircuit = dsp::drive::Circuit::valve, .passDb = -0.5f },
    { .machine = Machine::loop, .name = "Loop", .key = "loop", .tagline = "Tape loop", .paramA = "HEADS", .paramB = "WEAR",
      .paramASteps = 7, .cpuBudgetPercent = 5.0f, .kind = MachineKind::mechanical,
      .defaultA = character::stepCentre (0, 7), .defaultB = 0.0f,         // head 1, new tape
      .driveCircuit = dsp::drive::Circuit::classA, .passDb = -0.6f, .heads = character::headMask },
    { .machine = Machine::reel, .name = "Reel", .key = "reel", .tagline = "Tape deck", .paramA = "SPEED", .paramB = "BIAS",
      .paramASteps = 3, .cpuBudgetPercent = 6.0f, .kind = MachineKind::mechanical,
      .defaultA = character::stepCentre (1, 3), .defaultB = 0.5f,         // 15 ips, nominal bias
      .driveCircuit = dsp::drive::Circuit::desk, .passDb = -0.4f },
    { .machine = Machine::drum, .name = "Drum", .key = "drum", .tagline = "Magnetic drum", .paramA = "HEADS", .paramB = "SWELL",
      .paramASteps = 15, .cpuBudgetPercent = 5.0f, .kind = MachineKind::mechanical,
      .defaultA = character::stepCentre (3, 15), .defaultB = 0.0f,        // head 4 alone, no swell
      .driveCircuit = dsp::drive::Circuit::valve, .passDb = -0.5f, .heads = character::drumHeadMask, .headUnit = 0.25f, .swellHeads = 4 },
    { .machine = Machine::delta, .name = "Delta", .key = "delta", .tagline = "1-bit codec", .paramA = "MEMORY", .paramB = "ADAPT",
      .paramASteps = 4, .cpuBudgetPercent = 3.0f, .kind = MachineKind::electronic,
      .defaultA = character::stepCentre (2, 4), .defaultB = 0.5f,         // 256k bits, both step generators at half
      .driveCircuit = dsp::drive::Circuit::desk, .passDb = -0.15f },
} };

namespace detail
{
    constexpr bool indexedByMachine() noexcept
    {
        for (int i = 0; i < numMachines; ++i)
            if ((int) machineInfos[(size_t) i].machine != i)
                return false;
        return true;
    }
}

static_assert (detail::indexedByMachine(), "machineInfos lists the machines in the enum's order");

/** The machines in panel and list order: the electronic machines, then the mechanical ones. */
inline constexpr std::array<Machine, numMachines> machineOrder { Machine::clean, Machine::rack, Machine::bucket, Machine::delta,
                                                                 Machine::oilCan, Machine::drum, Machine::loop, Machine::reel };

namespace detail
{
    constexpr int countElectronic() noexcept
    {
        int n = 0;
        for (const auto& m : machineInfos)
            n += m.kind == MachineKind::electronic ? 1 : 0;
        return n;
    }

    constexpr bool electronicFirst() noexcept
    {
        for (int i = 0; i < numMachines; ++i)
            if ((machineInfos[(size_t) machineOrder[(size_t) i]].kind == MachineKind::electronic) != (i < countElectronic()))
                return false;
        return true;
    }
}

// The panel's top row holds the electronic machines, four keys wide (src/ui/DESIGN.md).
static_assert (detail::countElectronic() == 4, "the panel's top row has four keys: exactly four electronic machines");
static_assert (detail::electronicFirst(), "machineOrder lists every electronic machine before every mechanical one");

inline const MachineInfo& info (Machine m) noexcept
{
    return machineInfos[(size_t) std::clamp ((int) m, 0, numMachines - 1)];
}

/**
    The machine's own heads in the tap plan (MachineInfo::heads, headUnit, swellHeads): Loop's
    three, Drum's four with its Swell. Pattern mode replaces the heads; Swell still spreads the feedback.
*/
inline void setMachineHeads (dsp::TapPlanInput& in, Machine m, float paramA, float paramB) noexcept
{
    const auto& spec = info (m);
    in.headMask = spec.heads != nullptr && in.mode != Mode::pattern ? spec.heads (paramA) : 1;
    in.headUnit = spec.headUnit;
    in.swellHeads = spec.swellHeads;
    in.swell = spec.swellHeads > 0 ? character::swell (paramB) : 0.0f;
}

/** Global mappings shared by the parameters, the DSP and the UI. */
namespace maps
{
    inline constexpr float minTimeMs = 1.0f;
    inline constexpr float maxTimeMs = 4000.0f;
    inline constexpr float maxFeedback = 1.2f;
    inline constexpr float ringingFeedbackCap = 0.95f;   // a slot ringing out never runs away

    /** Wobble knob 0..1 -> multiple of the machine's nominal instability (0.5 = nominal, 1 = 4x). */
    inline float wobbleScale (float w01) noexcept
    {
        const auto w = std::clamp (w01, 0.0f, 1.0f);
        return w <= 0.5f ? 2.0f * w : 1.0f + 6.0f * (w - 0.5f);
    }

    /** Groove 0.5..0.75 (swing) -> the plan's g: odd echoes land at Time * (1 + g). */
    inline float grooveOffset (float swing) noexcept { return 2.0f * (std::clamp (swing, 0.5f, 0.75f) - 0.5f); }

    /** Pedal-law mix: the dry stays full to 50 %, then fades; the wet is full from 50 %. */
    inline float dryGain (float mix01) noexcept { const auto m = std::clamp (mix01, 0.0f, 1.0f); return m <= 0.5f ? 1.0f : 2.0f * (1.0f - m); }
    inline float wetGain (float mix01) noexcept { return std::min (1.0f, 2.0f * std::clamp (mix01, 0.0f, 1.0f)); }
}

} // namespace mulberry
