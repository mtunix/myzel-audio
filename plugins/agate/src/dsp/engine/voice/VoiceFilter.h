#pragma once

#include "dsp/engine/Instrument.h"

#include <array>
#include <cstdint>

// The voice's two filters (../NOTES.md, Filters): Simper's TPT state-variable filter in its twelve
// shapes and the character ladder, serial or parallel with a blend. Double precision, one state set
// per channel; coefficients change once per control tick and the states carry across.

namespace agate::voice
{

inline constexpr int maxChannels = 2;

/** The cutoff range in Hz: 20 Hz to min (20 kHz, 0.45·fs). */
inline constexpr double minimumCutoffHz = 20.0, maximumCutoffHz = 20000.0, maximumCutoffRatio = 0.45;

/** p = 69 + 12·log2 (f/440): cutoffs are semitones on the MIDI scale. */
double hzToSemitones (double hz) noexcept;
double semitonesToHz (double semitones) noexcept;

/**
    Simper's SVF coefficients, computed exactly as myzel::dsp::TptSvf computes them (common/dsp/Filters.h)
    but once for every section and channel of a filter; g from myzel::dsp::prewarp.
*/
struct SvfCoefficients
{
    double g = 0.0, k = 1.0, a1 = 0.0, a2 = 0.0, a3 = 0.0;

    void set (double prewarped, double q) noexcept;

private:
    double kOfQ = 0.0;              // the q that k was made from, once hasK
    bool hasK = false;
};

/** One SVF's state; process() is TptSvf::process to the bit (FilterTests). */
struct SvfState
{
    double ic1 = 0.0, ic2 = 0.0;

    struct Outputs
    {
        double lp, bp, hp;
    };

    Outputs process (double x, const SvfCoefficients& c) noexcept
    {
        const auto v3 = x - ic2;
        const auto v1 = c.a1 * ic1 + c.a2 * v3;
        const auto v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        return { v2, v1, x - c.k * v1 - v2 };
    }
};

/** A filter's structure: its type and slope folded into one choice. */
enum class FilterKind : std::uint8_t
{
    off,
    lowpass12,
    highpass12,
    bandpass12,
    notch12,
    peak12,
    lowpass24,
    highpass24,
    bandpass24,
    notch24,
    peak24,
    ladder
};

FilterKind filterKind (const engine::FilterSettings&) noexcept;

/**
    A slot as the bank's fused loop runs it: none (Off), one or two SVF sections in series that
    output their low-pass, or one or two whose output is the mix (m0·x + m1·bp) + m2·lp, which is
    every other SVF kind to the bit (a zero's sign aside). The ladder runs on its own.
*/
enum class SectionChain : std::uint8_t
{
    none,
    lowpass1,
    lowpass2,
    mixed1,
    mixed2,
    ladder
};

struct SectionCoefficients
{
    double a1 = 0.0, a2 = 0.0, a3 = 0.0, m0 = 0.0, m1 = 0.0, m2 = 1.0;
};

/** One of the voice's two filters. */
class FilterSlot
{
public:
    /** A new kind starts from zero state (the voice crossfades the change, ../NOTES.md, Filters, Updates). */
    void setKind (FilterKind) noexcept;
    FilterKind kind() const noexcept { return current; }
    bool active() const noexcept { return current != FilterKind::off; }

    void reset() noexcept;

    /** Per tick: the cutoff in Hz (clamped by the caller) and the resonance 0…1; unchanged values cost nothing. */
    void setControl (double cutoffHz, double resonance, double sampleRate) noexcept;

    /** In place, n samples of one or two channels (right null for mono), the channels interleaved so their recursions overlap. */
    void process (double* left, double* right, int n) noexcept;

    /** The ladder's resonance factor k = 4.2r, and the SVF sections' coefficients (for tests). */
    double ladderFeedback() const noexcept { return feedback; }
    const SvfCoefficients& first() const noexcept { return c1; }
    const SvfCoefficients& second() const noexcept { return c2; }
    double bandGain() const noexcept { return mix; }

    SectionChain chain() const noexcept;

private:
    friend class FilterBank;

    void updateSections() noexcept;

    template <typename Section>
    void run (double* left, double* right, int n, Section&& section) noexcept;

    void processLadder (double* left, double* right, int n) noexcept;

    FilterKind current = FilterKind::off;
    SvfCoefficients c1, c2;
    double mix = 0.0;               // bp: k (unity peak); peak: k·(A² − 1)
    double ladderG = 0.0, feedback = 0.0, inputGain = 1.0, loopNorm = 1.0;
    std::array<double, 4> stateWeights {};     // G³β, G²β, Gβ, β: the four states' share of y₄
    double lastCutoff = -1.0, lastResonance = -1.0, lastRate = 0.0;
    double warped = 0.0, resonanceTerm = 0.0;      // g of the last cutoff, the kind's Q or peak gain of the last resonance

    std::array<SectionCoefficients, 2> sections {};

    std::array<std::array<SvfState, 2>, maxChannels> svf {};
    std::array<std::array<double, 4>, maxChannels> ladder {};
};

/** Both filters with their routing and blend: serial (1 − b)·F1 + b·F2 (F1), parallel (1 − b)·F1 + b·F2; an Off filter is identity. */
class FilterBank
{
public:
    /** Takes the settings' kinds and routing; a changed slot restarts from zero state. True when anything changed. */
    bool configure (const engine::VoiceSettings&) noexcept;

    bool active() const noexcept { return slots[0].active() || slots[1].active(); }
    void reset() noexcept;

    void setControl (int slot, double cutoffHz, double resonance, double sampleRate) noexcept
    {
        slots[(size_t) slot].setControl (cutoffHz, resonance, sampleRate);
    }

    /**
        In place, n samples of one or two channels (right null for mono); blend holds n values (b per
        sample), each scratch n samples. Serial with F2 Off is F1 itself, not a blend of it with itself.
    */
    void process (double* left, double* right, int n, const double* blend, double* scratchLeft, double* scratchRight) noexcept;

    /**
        process() from floats to floats: each sample widened as it is read and rounded as it is written,
        so the output equals process() between the two conversions to the bit. For mono (inRight null)
        outRight is scratch of n floats. False, with nothing written, where either slot is a ladder.
    */
    bool processFloat (const float* inLeft, const float* inRight, float* outLeft, float* outRight, int n, const double* blend) noexcept;

    const FilterSlot& slot (int i) const noexcept { return slots[(size_t) i]; }

private:
    template <SectionChain First, SectionChain Second, typename In, typename Out>
    void processFused (const In* inLeft, const In* inRight, Out* outLeft, Out* outRight, int n, const double* blend) noexcept;

    void processSlots (double* left, double* right, int n, const double* blend, double* scratchLeft, double* scratchRight) noexcept;

    std::array<FilterSlot, 2> slots;
    engine::FilterRouting routing = engine::FilterRouting::serial;
};

} // namespace agate::voice
