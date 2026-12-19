#include "dsp/engine/voice/VoiceFilter.h"

#include "dsp/engine/voice/Pair.h"

#include "common/dsp/Filters.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <utility>

namespace agate::voice
{

namespace
{
    // Butterworth at r = 0 (Q = 1/√2; the 24 dB pair 1/(2 cos π/8) and 1/(2 cos 3π/8)), Q = 20 at r = 1.
    const double q12 = 1.0 / std::numbers::sqrt2;
    const double q24First = 0.5 / std::cos (std::numbers::pi / 8.0);
    const double q24Second = 0.5 / std::cos (3.0 * std::numbers::pi / 8.0);
    constexpr double qTop = 20.0;

    // k = 4 is the linear ladder's edge, where the tanh's compression makes a ring die away slowly;
    // past it the tanh holds a steady oscillation, so the top of the range self-oscillates.
    constexpr double ladderFeedbackTop = 4.2;
    constexpr double peakQ = 2.0;

    double resonantQ (double base, double r) noexcept { return base * std::pow (qTop / base, r); }
} // namespace

double hzToSemitones (double hz) noexcept { return 69.0 + 12.0 * std::log2 (hz / 440.0); }
double semitonesToHz (double semitones) noexcept { return 440.0 * std::exp2 ((semitones - 69.0) / 12.0); }

void SvfCoefficients::set (double prewarped, double q) noexcept
{
    g = prewarped;

    // q holds still while a cutoff moves (an LP 24's first section never changes it): the division runs only for a new q.
    if (! hasK || std::bit_cast<std::uint64_t> (q) != std::bit_cast<std::uint64_t> (kOfQ))
    {
        kOfQ = q;
        hasK = true;
        k = 1.0 / std::max (q, 0.05);
    }

    a1 = 1.0 / (1.0 + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
}

FilterKind filterKind (const engine::FilterSettings& s) noexcept
{
    using engine::FilterMode;

    switch (s.mode)
    {
        case FilterMode::off:       return FilterKind::off;
        case FilterMode::lowpass:   return s.slope24 ? FilterKind::lowpass24 : FilterKind::lowpass12;
        case FilterMode::highpass:  return s.slope24 ? FilterKind::highpass24 : FilterKind::highpass12;
        case FilterMode::bandpass:  return s.slope24 ? FilterKind::bandpass24 : FilterKind::bandpass12;
        case FilterMode::notch:     return s.slope24 ? FilterKind::notch24 : FilterKind::notch12;
        case FilterMode::peak:      return s.slope24 ? FilterKind::peak24 : FilterKind::peak12;
        case FilterMode::ladder:    return FilterKind::ladder;
    }

    return FilterKind::off;
}

//==============================================================================
void FilterSlot::setKind (FilterKind k) noexcept
{
    if (k == current)
        return;

    current = k;
    reset();
    lastCutoff = lastResonance = -1.0;
}

void FilterSlot::reset() noexcept
{
    svf = {};
    ladder = {};
}

void FilterSlot::setControl (double cutoffHz, double resonance, double sampleRate) noexcept
{
    const auto cutoffMoved = ! juce::exactlyEqual (cutoffHz, lastCutoff) || ! juce::exactlyEqual (sampleRate, lastRate);
    const auto resonanceMoved = ! juce::exactlyEqual (resonance, lastResonance);

    if (! cutoffMoved && ! resonanceMoved)
        return;

    lastCutoff = cutoffHz;
    lastResonance = resonance;
    lastRate = sampleRate;

    // A modulated cutoff with a still resonance (the common case) pays for the tan only, not the pow too.
    if (cutoffMoved)
        warped = myzel::dsp::prewarp (cutoffHz, sampleRate);

    const auto g = warped;
    const auto r = std::clamp (resonance, 0.0, 1.0);

    if (resonanceMoved)
    {
        switch (current)
        {
            case FilterKind::lowpass12:
            case FilterKind::highpass12:
            case FilterKind::bandpass12:
            case FilterKind::notch12:
            case FilterKind::bandpass24:
            case FilterKind::notch24:       resonanceTerm = resonantQ (q12, r); break;
            case FilterKind::lowpass24:
            case FilterKind::highpass24:    resonanceTerm = resonantQ (q24Second, r); break;
            case FilterKind::peak12:        resonanceTerm = std::pow (10.0, 24.0 * r / 20.0) - 1.0; break;
            case FilterKind::peak24:        resonanceTerm = std::pow (10.0, 12.0 * r / 20.0) - 1.0; break;
            case FilterKind::off:
            case FilterKind::ladder:        break;
        }
    }

    switch (current)
    {
        case FilterKind::off:
            break;

        case FilterKind::lowpass12:
        case FilterKind::highpass12:
        case FilterKind::bandpass12:
        case FilterKind::notch12:
        case FilterKind::bandpass24:
        case FilterKind::notch24:
            c1.set (g, resonanceTerm);
            mix = c1.k;
            break;

        case FilterKind::lowpass24:
        case FilterKind::highpass24:
            c1.set (g, q24First);
            c2.set (g, resonanceTerm);
            break;

        case FilterKind::peak12:
        case FilterKind::peak24:
            c1.set (g, peakQ);
            mix = c1.k * resonanceTerm;
            break;

        case FilterKind::ladder:
        {
            const auto G = g / (1.0 + g), beta = 1.0 / (1.0 + g);
            ladderG = G;
            feedback = ladderFeedbackTop * r;
            inputGain = 1.0 + 0.5 * feedback;
            loopNorm = 1.0 / (1.0 + feedback * G * G * G * G);
            stateWeights = { G * G * G * beta, G * G * beta, G * beta, beta };
            break;
        }
    }

    updateSections();
}

SectionChain FilterSlot::chain() const noexcept
{
    switch (current)
    {
        case FilterKind::off:           return SectionChain::none;
        case FilterKind::lowpass12:     return SectionChain::lowpass1;
        case FilterKind::lowpass24:     return SectionChain::lowpass2;
        case FilterKind::highpass12:
        case FilterKind::bandpass12:
        case FilterKind::notch12:
        case FilterKind::peak12:        return SectionChain::mixed1;
        case FilterKind::highpass24:
        case FilterKind::bandpass24:
        case FilterKind::notch24:
        case FilterKind::peak24:        return SectionChain::mixed2;
        case FilterKind::ladder:        return SectionChain::ladder;
    }

    return SectionChain::none;
}

// The mixes reproduce process()'s outputs to the bit: x − k·bp − lp is (1·x + (−k)·bp) + (−1)·lp,
// and a zero weight adds a zero, which can only change the sign of a zero result.
void FilterSlot::updateSections() noexcept
{
    auto set = [this] (size_t i, const SvfCoefficients& c, double m0, double m1, double m2)
    {
        sections[i] = { c.a1, c.a2, c.a3, m0, m1, m2 };
    };

    switch (current)
    {
        case FilterKind::lowpass12:     set (0, c1, 0.0, 0.0, 1.0); break;
        case FilterKind::highpass12:    set (0, c1, 1.0, -c1.k, -1.0); break;
        case FilterKind::bandpass12:    set (0, c1, 0.0, mix, 0.0); break;
        case FilterKind::notch12:       set (0, c1, 1.0, -c1.k, 0.0); break;
        case FilterKind::peak12:        set (0, c1, 1.0, mix, 0.0); break;

        case FilterKind::lowpass24:
            set (0, c1, 0.0, 0.0, 1.0);
            set (1, c2, 0.0, 0.0, 1.0);
            break;

        case FilterKind::highpass24:
            set (0, c1, 1.0, -c1.k, -1.0);
            set (1, c2, 1.0, -c2.k, -1.0);
            break;

        case FilterKind::bandpass24:
            set (0, c1, 0.0, mix, 0.0);
            set (1, c1, 0.0, mix, 0.0);
            break;

        case FilterKind::notch24:
            set (0, c1, 1.0, -c1.k, 0.0);
            set (1, c1, 1.0, -c1.k, 0.0);
            break;

        case FilterKind::peak24:
            set (0, c1, 1.0, mix, 0.0);
            set (1, c1, 1.0, mix, 0.0);
            break;

        case FilterKind::off:
        case FilterKind::ladder:
            break;
    }
}

// The states are copied into locals for the loop: the samples are doubles too, so through a
// reference every store to them could alias the state and force a reload each sample.
template <typename Section>
void FilterSlot::run (double* left, double* right, int n, Section&& section) noexcept
{
    auto l = svf[0];

    if (right == nullptr)
    {
        for (int i = 0; i < n; ++i)
            left[i] = section (left[i], l);
    }
    else
    {
        auto r = svf[1];

        for (int i = 0; i < n; ++i)
        {
            left[i] = section (left[i], l);
            right[i] = section (right[i], r);
        }

        svf[1] = r;
    }

    svf[0] = l;
}

void FilterSlot::process (double* left, double* right, int n) noexcept
{
    using States = std::array<SvfState, 2>;
    const auto a = c1;           // copies, for the same reason as the states
    const auto b = c2;
    const auto m = mix;

    switch (current)
    {
        case FilterKind::off:
            break;

        case FilterKind::lowpass12:
            run (left, right, n, [&a] (double x, States& s) { return s[0].process (x, a).lp; });
            break;

        case FilterKind::highpass12:
            run (left, right, n, [&a] (double x, States& s) { return s[0].process (x, a).hp; });
            break;

        case FilterKind::bandpass12:
            run (left, right, n, [&a, m] (double x, States& s) { return m * s[0].process (x, a).bp; });
            break;

        case FilterKind::notch12:
            run (left, right, n, [&a] (double x, States& s) { return x - a.k * s[0].process (x, a).bp; });
            break;

        case FilterKind::peak12:
            run (left, right, n, [&a, m] (double x, States& s) { return x + m * s[0].process (x, a).bp; });
            break;

        case FilterKind::lowpass24:
            run (left, right, n, [&a, &b] (double x, States& s) { return s[1].process (s[0].process (x, a).lp, b).lp; });
            break;

        case FilterKind::highpass24:
            run (left, right, n, [&a, &b] (double x, States& s) { return s[1].process (s[0].process (x, a).hp, b).hp; });
            break;

        case FilterKind::bandpass24:
            run (left, right, n, [&a, m] (double x, States& s) { return m * s[1].process (m * s[0].process (x, a).bp, a).bp; });
            break;

        case FilterKind::notch24:
            run (left, right, n, [&a] (double x, States& s)
            {
                const auto y = x - a.k * s[0].process (x, a).bp;
                return y - a.k * s[1].process (y, a).bp;
            });
            break;

        case FilterKind::peak24:
            run (left, right, n, [&a, m] (double x, States& s)
            {
                const auto y = x + m * s[0].process (x, a).bp;
                return y + m * s[1].process (y, a).bp;
            });
            break;

        case FilterKind::ladder:
            processLadder (left, right, n);
            break;
    }
}

// Four TPT one-poles under zero-delay feedback, the linear loop solved and passed through one tanh
// (../NOTES.md, Filters, The ladder): y₄ = G⁴·u + S, u = tanh ((x' − k·S)/(1 + k·G⁴)).
void FilterSlot::processLadder (double* left, double* right, int n) noexcept
{
    const auto G = ladderG, k = feedback, gain = inputGain, norm = loopNorm;
    const auto w = stateWeights;

    auto step = [&] (double x, std::array<double, 4>& s)
    {
        const auto S = w[0] * s[0] + w[1] * s[1] + w[2] * s[2] + w[3] * s[3];
        auto y = std::tanh ((gain * x - k * S) * norm);

        for (auto& state : s)
        {
            const auto v = (y - state) * G;
            y = v + state;
            state = y + v;
        }

        return y;
    };

    auto l = ladder[0];

    if (right == nullptr)
    {
        for (int i = 0; i < n; ++i)
            left[i] = step (left[i], l);
    }
    else
    {
        auto r = ladder[1];

        for (int i = 0; i < n; ++i)
        {
            left[i] = step (left[i], l);
            right[i] = step (right[i], r);
        }

        ladder[1] = r;
    }

    ladder[0] = l;
}

//==============================================================================
bool FilterBank::configure (const engine::VoiceSettings& settings) noexcept
{
    auto changed = settings.routing != routing;
    routing = settings.routing;

    for (size_t i = 0; i < slots.size(); ++i)
    {
        const auto k = filterKind (settings.filters[i]);
        changed = changed || k != slots[i].kind();
        slots[i].setKind (k);
    }

    return changed;
}

void FilterBank::reset() noexcept
{
    for (auto& s : slots)
        s.reset();
}

namespace
{
    struct PairSection
    {
        Pair a1, a2, a3, m0, m1, m2;
    };

    constexpr int sectionCount (SectionChain c) noexcept
    {
        return c == SectionChain::lowpass2 || c == SectionChain::mixed2 ? 2 : (c == SectionChain::none ? 0 : 1);
    }

    // SvfState::process on both channels at once, the same operations in the same order (v + v is 2·v to the bit).
    template <bool lowpass>
    inline Pair svfStep (Pair x, const PairSection& c, Pair& ic1, Pair& ic2) noexcept
    {
        const auto v3 = x - ic2;
        const auto v1 = c.a1 * ic1 + c.a2 * v3;
        const auto v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
        ic1 = v1 + v1 - ic1;
        ic2 = v2 + v2 - ic2;

        if constexpr (lowpass)
            return v2;
        else
            return c.m0 * x + c.m1 * v1 + c.m2 * v2;
    }

    template <SectionChain chain>
    inline Pair runChain (Pair x, const PairSection* c, Pair* ic1, Pair* ic2) noexcept
    {
        constexpr auto lowpass = chain == SectionChain::lowpass1 || chain == SectionChain::lowpass2;

        for (int s = 0; s < sectionCount (chain); ++s)
            x = svfStep<lowpass> (x, c[s], ic1[s], ic2[s]);

        return x;
    }
} // namespace

// Both slots in one loop and both channels in one Pair: the four sections' recursions overlap,
// where slot by slot each waited on its own (NOTES.md, Cost). A mono voice runs its channel twice
// and keeps the left lane (the right one goes to scratch). In and out may be the same doubles.
template <SectionChain First, SectionChain Second, typename In, typename Out>
void FilterBank::processFused (const In* inLeft, const In* inRight, Out* outLeft, Out* outRight, int n, const double* blend) noexcept
{
    constexpr int n1 = sectionCount (First), n2 = sectionCount (Second);
    std::array<PairSection, 4> c;
    std::array<Pair, 4> ic1, ic2;

    auto load = [&] (const FilterSlot& slot, int first, int count)
    {
        for (int s = 0; s < count; ++s)
        {
            const auto& k = slot.sections[(size_t) s];
            c[(size_t) (first + s)] = { Pair::splat (k.a1), Pair::splat (k.a2), Pair::splat (k.a3),
                                        Pair::splat (k.m0), Pair::splat (k.m1), Pair::splat (k.m2) };
            ic1[(size_t) (first + s)] = Pair::of (slot.svf[0][(size_t) s].ic1, slot.svf[1][(size_t) s].ic1);
            ic2[(size_t) (first + s)] = Pair::of (slot.svf[0][(size_t) s].ic2, slot.svf[1][(size_t) s].ic2);
        }
    };

    auto store = [&] (FilterSlot& slot, int first, int count)
    {
        for (int s = 0; s < count; ++s)
        {
            const auto i = (size_t) (first + s);
            slot.svf[0][(size_t) s] = { ic1[i].left(), ic2[i].left() };
            slot.svf[1][(size_t) s] = { ic1[i].right(), ic2[i].right() };
        }
    };

    load (slots[0], 0, n1);
    load (slots[1], n1, n2);

    const auto serial = routing == engine::FilterRouting::serial;
    const auto one = Pair::splat (1.0);

    for (int i = 0; i < n; ++i)
    {
        const auto x = Pair::of ((double) inLeft[i], (double) inRight[i]);
        const auto y1 = runChain<First> (x, c.data(), ic1.data(), ic2.data());
        Pair y;

        if constexpr (Second == SectionChain::none)
        {
            if (serial)
            {
                y = y1;
            }
            else
            {
                const auto b = Pair::splat (blend[i]);
                y = (one - b) * y1 + b * x;
            }
        }
        else
        {
            const auto y2 = runChain<Second> (serial ? y1 : x, c.data() + n1, ic1.data() + n1, ic2.data() + n1);
            const auto b = Pair::splat (blend[i]);
            y = (one - b) * y1 + b * y2;
        }

        outLeft[i] = (Out) y.left();
        outRight[i] = (Out) y.right();
    }

    store (slots[0], 0, n1);
    store (slots[1], n1, n2);
}

void FilterBank::process (double* left, double* right, int n, const double* blend, double* scratchLeft,
                          double* scratchRight) noexcept
{
    using Fused = void (FilterBank::*) (const double*, const double*, double*, double*, int, const double*) noexcept;

    static constexpr auto table = [] <size_t... i> (std::index_sequence<i...>)
    {
        return std::array<Fused, sizeof... (i)> { &FilterBank::processFused<(SectionChain) (i / 5), (SectionChain) (i % 5), double, double>... };
    } (std::make_index_sequence<25>());

    const auto a = slots[0].chain(), b = slots[1].chain();

    if (a == SectionChain::ladder || b == SectionChain::ladder)
        processSlots (left, right, n, blend, scratchLeft, scratchRight);
    else if (right != nullptr)
        (this->*table[(size_t) a * 5 + (size_t) b]) (left, right, left, right, n, blend);
    else
        (this->*table[(size_t) a * 5 + (size_t) b]) (left, left, left, scratchLeft, n, blend);
}

bool FilterBank::processFloat (const float* inLeft, const float* inRight, float* outLeft, float* outRight, int n, const double* blend) noexcept
{
    using Fused = void (FilterBank::*) (const float*, const float*, float*, float*, int, const double*) noexcept;

    static constexpr auto table = [] <size_t... i> (std::index_sequence<i...>)
    {
        return std::array<Fused, sizeof... (i)> { &FilterBank::processFused<(SectionChain) (i / 5), (SectionChain) (i % 5), float, float>... };
    } (std::make_index_sequence<25>());

    const auto a = slots[0].chain(), b = slots[1].chain();

    if (a == SectionChain::ladder || b == SectionChain::ladder)
        return false;

    (this->*table[(size_t) a * 5 + (size_t) b]) (inLeft, inRight != nullptr ? inRight : inLeft, outLeft, outRight, n, blend);
    return true;
}

void FilterBank::processSlots (double* left, double* right, int n, const double* blend, double* scratchLeft,
                               double* scratchRight) noexcept
{
    auto& f1 = slots[0];
    auto& f2 = slots[1];
    auto* sr = right != nullptr ? scratchRight : nullptr;

    auto keep = [&]
    {
        std::copy (left, left + n, scratchLeft);
        if (right != nullptr)
            std::copy (right, right + n, scratchRight);
    };

    if (! f2.active())
    {
        if (routing == engine::FilterRouting::serial)
        {
            f1.process (left, right, n);
            return;
        }

        // Parallel with F2 Off: F2 is the dry signal.
        keep();
        f1.process (left, right, n);
    }
    else if (routing == engine::FilterRouting::serial)
    {
        f1.process (left, right, n);
        keep();
        f2.process (scratchLeft, sr, n);
    }
    else
    {
        keep();
        f1.process (left, right, n);
        f2.process (scratchLeft, sr, n);
    }

    for (int i = 0; i < n; ++i)
        left[i] = (1.0 - blend[i]) * left[i] + blend[i] * scratchLeft[i];

    if (right != nullptr)
        for (int i = 0; i < n; ++i)
            right[i] = (1.0 - blend[i]) * right[i] + blend[i] * scratchRight[i];
}

} // namespace agate::voice
