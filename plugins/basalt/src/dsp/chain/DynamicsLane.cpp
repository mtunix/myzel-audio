#include "dsp/chain/DynamicsLane.h"

#include "common/dsp/FloatCompare.h"

#include <algorithm>
#include <climits>
#include <cmath>

namespace basalt::dsp
{

using namespace dynamics;

int warmUpSamples (const DynamicsModel& model, const ModelParams& p, double lookahead, double sampleRate) noexcept
{
    return (int) std::ceil (model.settleMs (p) * 0.001 * sampleRate) + (int) std::ceil (lookahead) + 1;
}

double carriedOver (double reductionDb, const DynamicsModel& from, const EngineSettings& a, const DynamicsModel& to, const EngineSettings& b) noexcept
{
    using myzel::dsp::isExactly;

    const auto autoFrom = a.autoGainDb (from), autoTo = b.autoGainDb (to);
    const auto sameWet = reductionDb + (autoTo - autoFrom + (double) (b.gainDb - a.gainDb) + (double) (b.outputDb - a.outputDb));
    if ((isExactly (a.mix, b.mix) && (isExactly (a.mix, 1.0f) || isExactly (a.outputDb, b.outputDb))) || isExactly (b.mix, 0.0f))
        return sameWet;

    // Another Mix: the wet part that gives the same sum with the new dry part. It stops at -20 dB where the
    // dry part alone is louder already, and never asks for more lift than the wet level had.
    constexpr auto quietest = 0.1;
    const auto linear = [] (double db) { return std::pow (10.0, 0.05 * db); };
    const auto sum = (1.0 - a.mix + a.mix * linear (autoFrom + a.gainDb - reductionDb)) * linear ((double) (a.outputDb - b.outputDb));
    const auto wet = std::max ((sum - (1.0 - b.mix)) / b.mix, quietest);
    return std::max (autoTo + b.gainDb - 20.0 * std::log10 (wet), std::min (sameWet, 0.0));
}

void DynamicsLane::install (int engine, std::unique_ptr<DynamicsModel> model)
{
    models[(size_t) engine] = std::move (model);
}

void DynamicsLane::prepare (double sampleRate)
{
    rate = sampleRate;
    for (auto& m : models)
        if (m != nullptr)
            m->prepare (sampleRate);

    fade.setLength (std::max (1, (int) std::lround (fadeSeconds * sampleRate)));
    start (lane, settings);
}

void DynamicsLane::start (const LaneConfig& c, const EngineSettings& s) noexcept
{
    lane = c;
    settings = s;
    stereoLayout = c.layout();
    numDetectors = stereoLayout.detectorChannels;
    heard = models[(size_t) c.engine] != nullptr ? c.engine : 0;
    incoming = warming = -1;
    warmUpLeft = 0;
    fade.jumpTo (false);

    for (auto& m : models)
        if (m != nullptr)
            m->reset();

    last = {};
}

void DynamicsLane::seed (const double* reductionDb) noexcept
{
    models[(size_t) heard]->seed (reductionDb, numDetectors);
    models[(size_t) heard]->curveFade().landMakeup();
    for (int c = 0; c < numDetectors; ++c)
        last[(size_t) c] = reductionDb[c];
}

ModelParams DynamicsLane::paramsFor (const DynamicsModel& model, const EngineSettings& s) const noexcept
{
    auto q = s.params;
    q.linked = stereoLayout.linked;
    q.makeup = { s.autoGainDb (model), s.autoGain };
    return q;
}

KeyBlock DynamicsLane::keyBlock (const double* lookahead, int n) const noexcept
{
    KeyBlock k;
    for (int c = 0; c < maxDetectorChannels; ++c)
        k.channels[(size_t) c] = keys[(size_t) c].data();
    k.numChannels = numDetectors;
    k.numSamples = n;
    k.lookahead = lookahead;
    k.movingSamples = keyMoveSamples;
    return k;
}

void DynamicsLane::follow (const double* lookahead, int n) noexcept
{
    models[(size_t) heard]->follow (paramsFor (*models[(size_t) heard], settings), keyBlock (lookahead, n));
}

int DynamicsLane::samplesToDecision() const noexcept
{
    if (incoming >= 0)
        return std::max (1, fade.remaining());
    if (warming >= 0)
        return std::max (1, warmUpLeft);
    return INT_MAX;
}

void DynamicsLane::request (int engine, const EngineSettings& s, double lookahead) noexcept
{
    const auto wanted = engine >= 0 && engine < maxEngines && models[(size_t) engine] != nullptr ? engine : heard;

    if (incoming >= 0)
    {
        if (wanted == incoming)
            nextSettings = s;
        return;
    }

    if (wanted == heard)
    {
        warming = -1;
        settings = s;
        return;
    }

    nextSettings = s;
    if (wanted != warming)
    {
        // Only the heard engine runs, so a new one starts from rest and follows the key unheard
        // until its key-only states read it (dynamics/NOTES.md, The chain).
        warming = wanted;
        models[(size_t) warming]->reset();
        warmUpLeft = warmUpSamples (*models[(size_t) warming], paramsFor (*models[(size_t) warming], s), lookahead, rate);
    }
    else if (warmUpLeft <= 0)
    {
        incoming = warming;
        warming = -1;
        auto start = last;
        for (auto& r : start)
            r = carriedOver (r, *models[(size_t) heard], settings, *models[(size_t) incoming], nextSettings);
        models[(size_t) incoming]->seed (start.data(), numDetectors);
        models[(size_t) incoming]->curveFade().landMakeup();
        fade.jumpTo (false);
        fade.moveTo (true);
    }
}

void DynamicsLane::run (DynamicsModel& model, const EngineSettings& s, const KeyBlock& key, double* const* reductionDb, double* makeupDb) noexcept
{
    auto& curve = model.curveFade();
    curve.trackMakeup (makeupDb);
    model.process (paramsFor (model, s), key, reductionDb);
    curve.endTrack (makeupDb + key.numSamples);
}

void DynamicsLane::process (const double* lookahead, int n) noexcept
{
    using myzel::dsp::isExactly;

    const auto key = keyBlock (lookahead, n);

    std::array<double*, maxDetectorChannels> out { applied[0].data(), applied[1].data() };
    run (*models[(size_t) heard], settings, key, out.data(), makeup.data());

    if (incoming >= 0)
    {
        std::array<double*, maxDetectorChannels> in { incomingReductions[0].data(), incomingReductions[1].data() };
        run (*models[(size_t) incoming], nextSettings, key, in.data(), incomingMakeup.data());

        for (int i = 0; i < n; ++i)
        {
            incomingWeight[(size_t) i] = fade.next();
            const auto w = (double) incomingWeight[(size_t) i];
            for (int c = 0; c < numDetectors; ++c)
            {
                const auto a = out[(size_t) c][i], b = in[(size_t) c][i];
                if (! isExactly (a, b))
                    out[(size_t) c][i] = a + w * (b - a);
            }
        }

        if (fade.atOne())
        {
            heard = incoming;
            settings = nextSettings;
            incoming = -1;
            fade.jumpTo (false);
        }
    }
    else if (warming >= 0)
    {
        models[(size_t) warming]->follow (paramsFor (*models[(size_t) warming], nextSettings), key);
        warmUpLeft -= n;
    }

    for (int c = 0; c < numDetectors; ++c)
    {
        const auto* r = applied[(size_t) c].data();
        auto* g = gain[(size_t) c].data();
        for (int i = 0; i < n; ++i)
            g[i] = gainFor (r[i]);
        last[(size_t) c] = r[n - 1];
    }
}

} // namespace basalt::dsp
