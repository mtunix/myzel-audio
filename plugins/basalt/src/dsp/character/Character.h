#pragma once

#include "common/dsp/Fades.h"
#include "dsp/Modes.h"
#include "dsp/character/Resampler.h"
#include "dsp/character/ShapeTable.h"

#include <algorithm>
#include <array>

namespace basalt::dsp
{

namespace character
{
    /** Flattens the shapes' three-sample mean to 20 kHz at 176.4 kHz (NOTES.md, C5): two samples of delay. */
    class Compensation
    {
    public:
        void reset() noexcept { past = {}; }

        double process (double x) noexcept
        {
            const auto y = 0.141436 * (x + past[3]) - 0.894272 * (past[0] + past[2]) + 2.505672 * past[1];
            past = { x, past[0], past[1], past[2] };
            return y;
        }

    private:
        std::array<double, 4> past {};
    };
}

/**
    The Character section (NOTES.md): Warm, Iron or Edge on one or two channels, oversampled by the
    host rate, the shapes antialiased with their antiderivatives. Quiet signals pass at unity at
    every Drive; in Normal the whole path is then a pure delay of delaySamples(), which is what
    stands in for it while Character is off. A change of mode crossfades over 30 ms inside, on the
    same oversampled signal; Off is the chain's, which stops running this.
*/
class Character
{
public:
    Character();

    static constexpr double modeFadeSeconds = 0.03;
    static constexpr int restSamples = 4096;

    /** The integer delay in Normal, in host samples; Live's few samples are not reported (PLAN.md, Latency). */
    static int delaySamples (double sampleRate) noexcept { return character::Resampler::delaySamples (sampleRate); }

    void prepare (double sampleRate, LatencyMode) noexcept;

    /** From rest, in a mode other than Off, at a Drive in dB. */
    void start (CharacterMode, double driveDb) noexcept;

    /** In place, any block length. A mode of Off keeps the shape there is. */
    void process (float* const* channels, int numChannels, int numSamples, CharacterMode, double driveDb) noexcept;

    /** Whether silence has stopped it (tests). */
    bool resting() const noexcept { return atRest; }

private:
    using Frame = character::Resampler::Frame;
    static constexpr size_t maxChannels = character::Resampler::channels;

    /** What one channel's shapes keep; the input history is shared, so a mode fading in has it. */
    struct Channel
    {
        double u1 = 0.0, u2 = 0.0;                  // the driven input's last two samples
        double meanSquare = 0.0, envelope = 0.0;    // Warm: the driven input's power, and its slower fall behind the bias
        double bias = 0.0, saturatedBias = 0.0;     // its last value and tanh of it
        double highPass = 0.0;                      // on Warm's residual
        character::Adaa2 warm, edge;
        double flux = 0.0, fluxOut = 0.0;           // Iron: the flux and what the core made of it
        double tilt = 0.0;                          // Edge's shelf
        character::Compensation compensation;
    };

    void rest() noexcept;
    void startShape (Channel&, CharacterMode) const noexcept;
    double shape (Channel&, CharacterMode, double u, double linear, double bias, double saturatedBias, double fluxed) noexcept;
    static double tiltFor (double drive) noexcept;

    character::Resampler resampler;
    std::array<Channel, maxChannels> state;

    CharacterMode mode = CharacterMode::warm, modeBefore = CharacterMode::warm;
    myzel::dsp::Crossfade modeFade;                 // from modeBefore to mode

    double targetDriveDb = 0.0;
    double drive1 = 1.0, drive2 = 1.0, driveTarget = 1.0;   // two poles, so a jump has no corner
    double previousDrive = 1.0;
    double drivePole = 0.0;
    double settledTilt = 0.0;

    double attackPole = 0.0, releasePole = 0.0;
    double highPassGain = 0.0, tiltGain = 0.0;
    double fluxLeak = 0.0, fluxGain = 0.0;

    int quiet = 0;
    bool atRest = true;
};

/**
    What the dry path goes through while Character is on in Live, whose minimum-phase filters no
    plain delay matches: the same path without the shape, so Mix never combs (NOTES.md, The dry path).
*/
class CharacterDry
{
public:
    void prepare (double sampleRate, LatencyMode mode) noexcept
    {
        resampler.setUp (sampleRate, mode);
        reset();
    }

    void reset() noexcept;
    void process (float* const* channels, int numChannels, int numSamples) noexcept;

private:
    static constexpr size_t maxChannels = character::Resampler::channels;

    character::Resampler resampler;
    std::array<std::array<double, 2>, maxChannels> past {};
    std::array<character::Compensation, maxChannels> compensation;
};

/** Character's Drive with Link to Threshold: raising Threshold raises Drive, half a dB a dB, from its default (NOTES.md, Link to Threshold). */
inline double linkedDriveDb (double driveDb, double thresholdDb, bool linked) noexcept
{
    return linked ? std::clamp (driveDb + 0.5 * (thresholdDb + 18.0), 0.0, 24.0) : driveDb;
}

} // namespace basalt::dsp
