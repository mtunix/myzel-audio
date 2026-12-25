#include "dsp/character/Character.h"

#include <cmath>
#include <numbers>

namespace basalt::dsp
{

using myzel::dsp::isExactly;

namespace
{
    // Drive 6 puts full scale at the curves' knee.
    constexpr double driveOffsetDb = -6.0;
    constexpr double driveSmoothingMs = 10.0;       // each of two poles

    // Warm: the bias rides on the input's RMS, as a grid that charges fast and leaks slowly.
    constexpr double biasAtRest = 0.25, biasPerLevel = 0.35, biasMax = 0.9;
    constexpr double biasCorner = 0.008;            // an RMS well under this leaves the bias, so the quiet level, alone
    constexpr double biasAttackMs = 10.0, biasReleaseMs = 200.0;
    constexpr double residualHighPassHz = 20.0;

    // Iron: the flux equals the input at fluxHz, leaks below leakHz, and the core keeps 1 - coreDepth of its slope.
    constexpr double fluxHz = 120.0, leakHz = 10.0, coreDepth = 0.5;

    // Edge: a shelf after the clip, Drive / 8 dB of it.
    constexpr double tiltHz = 4000.0, tiltPerDrive = 1.0 / 8.0;

    const double restSlope = std::cosh (biasAtRest) * std::cosh (biasAtRest);     // 1 / tanh's slope there
    const double fullScaleAtKnee = std::pow (10.0, -driveOffsetDb / 20.0);

    constexpr double biasSettled = 1.0e-5;          // quiet signals within 0.0001 dB of their level at rest

    constexpr double inaudible = 1.0e-7;            // -140 dB
    constexpr double wildest = 1.0e6;               // as the key's: a NaN or an infinity would stay in the states for good

    double sane (float x) noexcept { return std::isfinite (x) ? std::clamp ((double) x, -wildest, wildest) : 0.0; }
    double poleFor (double ms, double rate) noexcept { return 1.0 - std::exp (-1000.0 / (ms * rate)); }
    double gainOf (double db) noexcept { return std::pow (10.0, db / 20.0); }
}

Character::Character()
{
    // Built here, so the audio thread never builds them.
    character::warmTable();
    character::edgeTable();
}

void Character::prepare (double sampleRate, LatencyMode latency) noexcept
{
    resampler.setUp (sampleRate, latency);
    const auto shapeRate = sampleRate * resampler.factor();

    modeFade.setLength (std::max (1, (int) std::lround (modeFadeSeconds * sampleRate)));
    drivePole = poleFor (driveSmoothingMs, sampleRate);
    attackPole = poleFor (biasAttackMs, sampleRate);
    releasePole = poleFor (biasReleaseMs, sampleRate);

    const auto onePole = [] (double hz, double rate)
    {
        const auto g = std::tan (std::numbers::pi * hz / rate);
        return g / (1.0 + g);
    };
    highPassGain = onePole (residualHighPassHz, shapeRate);
    tiltGain = onePole (tiltHz, sampleRate);
    fluxLeak = std::exp (-2.0 * std::numbers::pi * leakHz / shapeRate);
    fluxGain = 2.0 * std::numbers::pi * fluxHz / shapeRate;
    start (mode, 0.0);
}

void Character::rest() noexcept
{
    resampler.reset();
    for (auto& s : state)
    {
        s = {};
        s.bias = biasAtRest;
        s.saturatedBias = std::tanh (biasAtRest);
        startShape (s, CharacterMode::warm);
        startShape (s, CharacterMode::iron);
        startShape (s, CharacterMode::edge);
    }
    quiet = 0;
    atRest = true;
}

void Character::start (CharacterMode wanted, double driveDb) noexcept
{
    if (wanted != CharacterMode::off)
        mode = modeBefore = wanted;
    modeFade.jumpTo (true);

    targetDriveDb = driveDb;
    driveTarget = drive1 = drive2 = previousDrive = gainOf (driveDb + driveOffsetDb);
    settledTilt = isExactly (driveDb, 0.0) ? 0.0 : gainOf (driveDb * tiltPerDrive) - 1.0;
    rest();
}

/** Takes up the input's history where it is; the residual's high-pass, the flux and the shelf start empty. */
void Character::startShape (Channel& s, CharacterMode m) const noexcept
{
    switch (m)
    {
        case CharacterMode::warm:
            s.warm.start (character::warmTable(), s.u1 + s.bias, s.u2 + s.bias);
            s.highPass = 0.0;
            break;
        case CharacterMode::edge:
            s.edge.start (character::edgeTable(), s.u1, s.u2);
            s.tilt = 0.0;
            break;
        case CharacterMode::iron:
            s.flux = s.fluxOut = 0.0;
            break;
        case CharacterMode::off:
            break;
    }
}

/** Edge's shelf gain less 1, from the smoothed drive: (d · 10^(6/20))^(1/8). */
double Character::tiltFor (double drive) noexcept
{
    static_assert (tiltPerDrive > 0.1249 && tiltPerDrive < 0.1251);
    return std::sqrt (std::sqrt (std::sqrt (drive * fullScaleAtKnee))) - 1.0;
}

/** One oversampled sample through a mode's shape, one sample late and, for small signals, equal to `linear`. */
double Character::shape (Channel& s, CharacterMode m, double u, double linear, double bias, double saturatedBias, double fluxed) noexcept
{
    switch (m)
    {
        case CharacterMode::warm:
        {
            const auto driven = s.warm.process (character::warmTable(), u + bias) - saturatedBias;
            const auto residual = restSlope * driven - linear;
            const auto v = (residual - s.highPass) * highPassGain;
            const auto low = v + s.highPass;
            s.highPass = low + v;
            return linear + residual - low;
        }
        case CharacterMode::edge:
            return s.edge.process (character::edgeTable(), u);
        case CharacterMode::iron:
            return fluxed;
        case CharacterMode::off:
            break;
    }
    return linear;
}

void Character::process (float* const* channels, int numChannels, int numSamples, CharacterMode wanted, double driveDb) noexcept
{
    const auto used = (size_t) std::clamp (numChannels, 0, (int) maxChannels);

    if (! isExactly (driveDb, targetDriveDb))
    {
        targetDriveDb = driveDb;
        driveTarget = gainOf (driveDb + driveOffsetDb);
        settledTilt = isExactly (driveDb, 0.0) ? 0.0 : gainOf (driveDb * tiltPerDrive) - 1.0;
    }

    const auto factor = resampler.factor();
    const auto share = 1.0 / factor;
    character::Resampler::Frames up {};

    for (int i = 0; i < numSamples; ++i)
    {
        // Per sample: a change waiting for the last fade to end starts there whatever the blocks.
        if (wanted != CharacterMode::off && wanted != mode && ! modeFade.moving())
        {
            modeBefore = mode;
            mode = wanted;
            for (auto& s : state)
                startShape (s, mode);
            modeFade.jumpTo (false);
            modeFade.moveTo (true);
        }

        Frame x {};
        auto silent = true;
        for (size_t c = 0; c < used; ++c)
        {
            x[c] = sane (channels[c][i]);
            silent = silent && isExactly (x[c], 0.0);
        }

        const auto driveMoves = ! isExactly (drive2, driveTarget);
        if (driveMoves)
        {
            drive1 += (driveTarget - drive1) * drivePole;
            drive2 += (drive1 - drive2) * drivePole;
            if (std::abs (driveTarget - drive1) <= 1.0e-7 * driveTarget && std::abs (driveTarget - drive2) <= 1.0e-7 * driveTarget)
                drive1 = drive2 = driveTarget;
        }

        // How far the incoming mode is in, for this host sample.
        const auto fading = modeFade.moving();
        const auto w = fading ? (double) modeFade.next() : 1.0;

        if (atRest)
        {
            if (silent)
            {
                previousDrive = drive2;
                for (size_t c = 0; c < used; ++c)
                    channels[c][i] = 0.0f;
                continue;
            }
            atRest = false;
        }

        resampler.up (x, up);

        for (size_t c = 0; c < used; ++c)
        {
            auto& s = state[c];

            // Averaged first, then held on its way down: one pole with two speeds would read above the RMS.
            s.meanSquare += (x[c] * drive2 * x[c] * drive2 - s.meanSquare) * attackPole;
            s.envelope += (s.meanSquare - s.envelope) * (s.meanSquare > s.envelope ? 1.0 : releasePole);
            const auto biasFrom = s.bias;
            const auto saturatedFrom = s.saturatedBias;
            const auto biasTo = std::min (biasAtRest + biasPerLevel * (std::sqrt (s.envelope + biasCorner * biasCorner) - biasCorner), biasMax);
            const auto saturatedTo = isExactly (biasTo, biasFrom) ? saturatedFrom : std::tanh (biasTo);
            auto saturatedBefore = saturatedFrom;
            auto driveBefore = previousDrive;

            for (int k = 0; k < factor; ++k)
            {
                const auto along = (k + 1) * share;
                const auto drive = previousDrive + (drive2 - previousDrive) * along;
                const auto bias = biasFrom + (biasTo - biasFrom) * along;
                const auto u = up[(size_t) k][c] * drive;
                const auto linear = (u + s.u1 + s.u2) * (1.0 / 3.0);
                s.u2 = s.u1;
                s.u1 = u;

                auto fluxed = 0.0;
                if (mode == CharacterMode::iron || (fading && modeBefore == CharacterMode::iron))
                {
                    s.flux = fluxLeak * s.flux + fluxGain * linear;
                    const auto core = character::warmTable().value (s.flux);
                    fluxed = (1.0 - coreDepth) * linear + coreDepth * (core - fluxLeak * s.fluxOut) / fluxGain;
                    s.fluxOut = core;
                }

                auto y = shape (s, mode, u, linear, bias, saturatedBefore, fluxed);
                if (fading)
                {
                    const auto before = shape (s, modeBefore, u, linear, bias, saturatedBefore, fluxed);
                    y = before + w * (y - before);
                }

                // The shape is one sample late, so it takes back the drive of a sample ago: a moving Drive leaves quiet signals alone.
                up[(size_t) k][c] = s.compensation.process (y / driveBefore);
                driveBefore = drive;
                saturatedBefore = saturatedFrom + (saturatedTo - saturatedFrom) * along;
            }

            s.bias = biasTo;
            s.saturatedBias = saturatedTo;
        }

        previousDrive = drive2;

        Frame y {};
        resampler.down (up, y);

        const auto edgeShare = (mode == CharacterMode::edge ? w : 0.0) + (fading && modeBefore == CharacterMode::edge ? 1.0 - w : 0.0);
        if (edgeShare > 0.0)
        {
            const auto lift = edgeShare * (driveMoves ? tiltFor (drive2) : settledTilt);
            for (size_t c = 0; c < used; ++c)
            {
                auto& s = state[c];
                const auto v = (y[c] - s.tilt) * tiltGain;
                const auto low = v + s.tilt;
                s.tilt = low + v;
                y[c] += lift * (y[c] - low);
            }
        }

        auto audible = false;
        for (size_t c = 0; c < used; ++c)
        {
            channels[c][i] = (float) y[c];
            audible = audible || std::abs (y[c]) >= inaudible;
        }

        // The flux only approaches its rest, so long silence ends the computing, but not before Warm's
        // bias is back: what follows a pause would otherwise depend on the pause's length.
        auto settled = silent && ! audible;
        for (size_t c = 0; c < used; ++c)
            settled = settled && state[c].bias - biasAtRest <= biasSettled;
        quiet = settled ? quiet + 1 : 0;
        if (quiet >= restSamples)
            rest();
    }
}

//==============================================================================
void CharacterDry::reset() noexcept
{
    resampler.reset();
    past = {};
    for (auto& c : compensation)
        c.reset();
}

void CharacterDry::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    const auto used = (size_t) std::clamp (numChannels, 0, (int) maxChannels);
    const auto factor = (size_t) resampler.factor();
    character::Resampler::Frames up {};

    for (int i = 0; i < numSamples; ++i)
    {
        character::Resampler::Frame x {}, y {};
        for (size_t c = 0; c < used; ++c)
            x[c] = sane (channels[c][i]);

        resampler.up (x, up);
        for (size_t k = 0; k < factor; ++k)
            for (size_t c = 0; c < used; ++c)
            {
                const auto u = up[k][c];
                up[k][c] = compensation[c].process ((u + past[c][0] + past[c][1]) * (1.0 / 3.0));
                past[c] = { u, past[c][0] };
            }
        resampler.down (up, y);

        for (size_t c = 0; c < used; ++c)
            channels[c][i] = (float) y[c];
    }
}

} // namespace basalt::dsp
