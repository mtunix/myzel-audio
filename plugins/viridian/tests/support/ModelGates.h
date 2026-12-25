#pragma once

#include "support/GateRows.h"

#include <string>
#include <vector>

/**
    The gates of ChainGates.h for any model, driven by its slot tables: what every model must hold
    whatever its circuit. The Console keeps its own, larger grids beside these.
*/
namespace viridian::gates
{

inline dsp::ChainSettings modelFlat (Model m, bool alt)
{
    dsp::ChainSettings s;
    s.model = m;
    s.alt = alt;
    s.positions = flatPositions (m);
    return s;
}

/** Whether a control does something on this model. */
inline bool isActive (Model m, bool alt, Control c)
{
    const auto kind = controlInfo (m, alt, c).kind;
    return kind != Kind::dim && kind != Kind::fixed;
}

inline bool isGain (Model m, bool alt, Control c) { return isActive (m, alt, c) && controlInfo (m, alt, c).flat >= 0.0f; }

/** Every band at work, filters in: consoleWorking()'s knobs on another model, one per band where a band is 0 ... 10. */
inline dsp::ChainSettings modelWorking (Model m, bool alt)
{
    auto s = consoleWorking (alt);
    s.model = m;
    return s;
}

/**
    A model's comparison grid: flat; every active control over its travel (every detent, or five
    points) with every gain up, and with every gain down where the model cuts; and seeded random
    settings.
*/
inline std::vector<NamedSettings> modelGrid (Model m, bool alt, int randomSettings = 24)
{
    std::vector<NamedSettings> grid { { "flat", modelFlat (m, alt) } };
    auto up = modelFlat (m, alt), down = up;
    for (int i = 0; i < numControls; ++i)
        if (const auto c = static_cast<Control> (i); isGain (m, alt, c))
        {
            const auto flat = controlInfo (m, alt, c).flat;
            up.positions[(size_t) i] = 1.0f;
            down.positions[(size_t) i] = flat > 0.0f ? 0.0f : 0.5f;
        }
    grid.push_back ({ "every gain up", up });
    grid.push_back ({ "every gain down", down });

    for (int i = 0; i < numControls; ++i)
    {
        const auto c = static_cast<Control> (i);
        if (! isActive (m, alt, c))
            continue;
        const auto n = std::max (numPositions (controlInfo (m, alt, c)), 0);
        const auto points = n > 1 ? n : 5;
        for (int k = 0; k < points; ++k)
            for (const auto* base : { &up, &down })
            {
                // One band at a time: the control's own slot at the base's gains, the others flat.
                auto s = modelFlat (m, alt);
                for (int j = 0; j < numControls; ++j)
                    if (slotOf (static_cast<Control> (j)) == slotOf (c))
                        s.positions[(size_t) j] = base->positions[(size_t) j];
                s.positions[(size_t) i] = (float) k / (float) (points - 1);
                grid.push_back ({ kit::format ("control %d at %d/%d, %s", i, k, points - 1, base == &up ? "up" : "down"), s });
            }
    }
    std::mt19937 rng (77u + (unsigned) m * 2u + (alt ? 1u : 0u));
    std::uniform_real_distribution<float> uniform (0.0f, 1.0f);
    for (int k = 0; k < randomSettings; ++k)
    {
        auto s = modelFlat (m, alt);
        for (auto& p : s.positions)
            p = uniform (rng);
        grid.push_back ({ "random " + std::to_string (k + 1), s });
    }
    return grid;
}

/**
    Worst dB over the grid: the network as heard against its realised response, and against the
    circuit's H(s); and the whole plugin against the editor's curve (network and iron).
*/
struct CurveGate
{
    double display = 0.0, circuit = 0.0, whole = 0.0;
    std::string displayAt, circuitAt, wholeAt;
    int points = 0;
    bool finite = true;
};

/**
    The network as heard is the chain with EQ In over the chain without, from an impulse at
    -60 dBFS (`seconds` long). Where the response is more than 60 dB down (a filter's stop band) the
    difference is not heard and the DFT's floor shows: left out.
*/
inline CurveGate modelCurves (Model m, bool alt, double fs, const std::vector<NamedSettings>& grid, double seconds = 1.5)
{
    CurveGate worst;
    dsp::EqChain chain;
    chain.prepare (fs, 512, 2, modelFlat (m, alt));
    std::vector<double> hz;
    for (int k = 0; k <= 60; ++k)
        hz.push_back (20.0 * std::pow (10.0, k / 20.0));

    auto measure = [&] (const dsp::ChainSettings& s)
    {
        chain.rebuild (s);
        auto x = Stereo::silence ((size_t) (seconds * fs));
        x.left[0] = x.right[0] = (float) responseLevel;
        const auto y = render (chain, s, std::move (x));
        std::vector<Complex> h;
        for (const auto f : hz)
            h.push_back (dft (y.left, f, fs) / responseLevel);
        return h;
    };
    auto off = modelFlat (m, alt);
    off.eqIn = false;
    const auto amps = measure (off);

    for (const auto& [name, s] : grid)
    {
        const auto h = measure (s);
        const auto& model = chain.model (m);
        for (size_t k = 0; k < hz.size(); ++k)
        {
            const auto heard = toDb (std::abs (h[k] / amps[k]));
            const auto circuit = toDb (std::abs (model.networkAnalogResponse (hz[k])));
            if (circuit < -60.0)
                continue;
            const auto t = std::abs (toDb (std::abs (h[k])) - toDb (std::abs (model.networkResponse (hz[k]) * model.ironResponse (hz[k]))));
            const auto d = std::abs (heard - toDb (std::abs (model.networkResponse (hz[k]))));
            const auto a = std::abs (heard - circuit);
            ++worst.points;
            worst.finite = worst.finite && std::isfinite (t) && std::isfinite (d) && std::isfinite (a);
            if (t > worst.whole)
                worst.whole = t, worst.wholeAt = name + kit::format (" at %.0f Hz", hz[k]);
            if (d > worst.display)
                worst.display = d, worst.displayAt = name + kit::format (" at %.0f Hz", hz[k]);
            if (a > worst.circuit)
                worst.circuit = a, worst.circuitAt = name + kit::format (" at %.0f Hz", hz[k]);
        }
    }
    return worst;
}

} // namespace viridian::gates
