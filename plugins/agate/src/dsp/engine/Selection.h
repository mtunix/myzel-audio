#pragma once

#include "dsp/engine/EngineSnapshot.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

// Note-on decisions that need no engine state (NOTES.md, Selection rules, Crossfades, Envelopes:
// velocity): pure functions, so the tests can check each rule against its definition.

namespace agate::engine
{

/** A level in dB as a gain: exactly 1 at 0 dB, exactly 0 at or below −96 dB. */
inline float gainOfDb (float db) noexcept
{
    if (db <= silenceDb)
        return 0.0f;

    if (juce::exactlyEqual (db, 0.0f))
        return 1.0f;

    return std::pow (10.0f, db / 20.0f);
}

/** A cutoff in Hz on the MIDI semitone scale: p = 69 + 12·log2 (f/440). */
inline float semitonesOfHz (float hz) noexcept
{
    return 69.0f + 12.0f * std::log2 (std::max (hz, 1.0f) / 440.0f);
}

/** One side of a crossfade (NOTES.md, Crossfades): c the coordinate, [lo, hi] the range, w the width. */
inline float fadeIn (float c, int lo, int width) noexcept
{
    return width > 0 ? std::clamp ((c - (float) lo + 1.0f) / (float) (width + 1), 0.0f, 1.0f) : 1.0f;
}

inline float fadeOut (float c, int hi, int width) noexcept
{
    return width > 0 ? std::clamp (((float) hi - c + 1.0f) / (float) (width + 1), 0.0f, 1.0f) : 1.0f;
}

/** f → gain by the group's curve; exactly 1 at f = 1 for every curve (Gate 1). */
inline float crossfadeGain (CrossfadeCurve curve, float f) noexcept
{
    if (f >= 1.0f)
        return 1.0f;

    if (f <= 0.0f)
        return 0.0f;

    switch (curve)
    {
        case CrossfadeCurve::linearGain: return f;
        case CrossfadeCurve::equalPower: return std::sin (f * std::numbers::pi_v<float> * 0.5f);
        case CrossfadeCurve::linearDb:   return std::pow (10.0f, -60.0f * (1.0f - f) / 20.0f);
    }

    return f;
}

/**
    The zone's crossfade gain g(fInKey)·g(fOutKey)·g(fInVel)·g(fOutVel). With a CC or macro source,
    c outside [velLo, velHi] gives 0: the zone runs silent (NOTES.md, Crossfades, Crossfade source).
*/
inline float zoneCrossfade (const SnapshotZone& z, CrossfadeCurve curve, float key, float c, bool continuousSource) noexcept
{
    if (continuousSource && (c < (float) z.velLo || c > (float) z.velHi))
        return 0.0f;

    if (z.keyFadeIn == 0 && z.keyFadeOut == 0 && z.velFadeIn == 0 && z.velFadeOut == 0)
        return 1.0f;

    return crossfadeGain (curve, fadeIn (key, z.keyLo, z.keyFadeIn)) * crossfadeGain (curve, fadeOut (key, z.keyHi, z.keyFadeOut))
         * crossfadeGain (curve, fadeIn (c, z.velLo, z.velFadeIn)) * crossfadeGain (curve, fadeOut (c, z.velHi, z.velFadeOut));
}

/** The selection velocity of a note: round (v·127) plus Sample select, clamped to 1…127. */
inline int selectionVelocity (float velocity, float sampleSelect) noexcept
{
    return std::clamp ((int) std::lround (velocity * 127.0f + sampleSelect), 1, 127);
}

/**
    The instrument's amplitude curve per MIDI velocity 0…127 (NOTES.md, Envelopes, velocity). The
    SF2 default modulator by the specification's concave transform, 960 cB: 40·log10 (v/127) dB,
    floored at −96 dB, which is `square` for every velocity from 1 (formats/NOTES.md, M3, checks
    whether importers need the E-mu 0.4 attenuation factor instead).
*/
inline std::array<float, numKeys> velocityCurveTable (const VelocityCurve& curve)
{
    std::array<float, numKeys> table {};

    for (int v = 1; v < numKeys; ++v)
    {
        const auto x = (float) v / 127.0f;
        auto g = x * x;

        if (! curve.points.empty())
        {
            const auto& p = curve.points;
            if ((float) v <= p.front().first)
                g = p.front().second;
            else if ((float) v >= p.back().first)
                g = p.back().second;
            else
                for (size_t i = 1; i < p.size(); ++i)
                    if ((float) v <= p[i].first)
                    {
                        const auto span = p[i].first - p[i - 1].first;
                        const auto t = span > 0.0f ? ((float) v - p[i - 1].first) / span : 1.0f;
                        g = p[i - 1].second + t * (p[i].second - p[i - 1].second);
                        break;
                    }

            g = std::max (g, 0.0f);
        }
        else if (curve.preset == VelocityPreset::linear)
        {
            g = x;
        }
        else if (curve.preset == VelocityPreset::sf2Concave)
        {
            const auto concave = std::min (1.0f, -(40.0f / 96.0f) * std::log10 (x));
            g = std::pow (10.0f, -96.0f * concave / 20.0f);
        }

        table[(size_t) v] = g;
    }

    return table;
}

/** What a group's rules are evaluated against at a note-on or a release (NOTES.md, Selection rules). */
struct RuleContext
{
    int key = 60;
    int channel = 1;                        // 1…16, an MPE member already mapped to its master
    int lastKeySwitch = -1;                 // the latched key switch, −1 none
    int previousKey = -1;                   // the note-on before this one, −1 none
    const std::array<std::uint8_t, numKeys>* keysDown = nullptr;    // held count per key
    const std::array<std::uint8_t, numCcs>* cc = nullptr;           // raw 7-bit values
    int articulation = 0;
    float bend = 0.0f;                      // −1…+1, raw
    double tempo = 120.0;
};

inline bool anyKeyDown (const std::array<std::uint8_t, numKeys>& keys, int lo, int hi) noexcept
{
    for (int k = std::max (lo, 0); k <= std::min (hi, numKeys - 1); ++k)
        if (keys[(size_t) k] != 0)
            return true;

    return false;
}

/** Every rule but round robin and the trigger, combined with AND. */
inline bool rulesPass (const Rules& r, const RuleContext& c) noexcept
{
    if (r.keySwitch)
    {
        const auto& ks = *r.keySwitch;
        auto in = [&ks] (int k) { return k >= ks.lo && k <= ks.hi; };
        bool pass = false;

        switch (ks.mode)
        {
            case KeySwitchMode::last:     pass = in (c.lastKeySwitch); break;
            case KeySwitchMode::down:     pass = c.keysDown != nullptr && anyKeyDown (*c.keysDown, ks.lo, ks.hi); break;
            case KeySwitchMode::up:       pass = c.keysDown == nullptr || ! anyKeyDown (*c.keysDown, ks.lo, ks.hi); break;
            case KeySwitchMode::previous: pass = in (c.previousKey); break;
        }

        if (! pass)
            return false;
    }

    for (const auto& rule : r.cc)
    {
        const auto v = c.cc != nullptr ? (int) (*c.cc)[(size_t) std::clamp (rule.cc, 0, numCcs - 1)] : 0;
        if (v < rule.lo || v > rule.hi)
            return false;
    }

    if (r.articulation && (c.articulation < r.articulation->lo || c.articulation > r.articulation->hi))
        return false;

    if (r.channel && (c.channel < r.channel->lo || c.channel > r.channel->hi))
        return false;

    if (r.bend && (c.bend < r.bend->lo || c.bend > r.bend->hi))
        return false;

    if (r.tempo && (c.tempo < (double) r.tempo->lo || c.tempo > (double) r.tempo->hi))
        return false;

    return true;
}

/** A position 1…length drawn without repeating `last` (when length ≥ 2): a multiply-shift, no modulo bias to speak of. */
inline int drawWithoutRepeat (std::uint32_t random, int length, int last) noexcept
{
    if (length < 2 || last < 1 || last > length)
        return 1 + (int) (((std::uint64_t) random * (std::uint64_t) length) >> 32);

    auto p = 1 + (int) (((std::uint64_t) random * (std::uint64_t) (length - 1)) >> 32);
    if (p >= last)
        ++p;

    return p;
}

} // namespace agate::engine
