#include "ui/ScopeModel.h"

#include "dsp/clip/Curves.h"

#include <cmath>

namespace galena::ui
{

namespace
{
    float toDb (double linear)
    {
        return linear > 1.0e-5 ? (float) (20.0 * std::log10 (linear)) : ScopeModel::floorDb;
    }
}

ScopeModel::ScopeModel (const dsp::ScopeFeed& f)
    : feed (f), records ((size_t) capacity), buffer (1024)
{
}

bool ScopeModel::overKnee (float inputExtreme, float ceiling, double kneeStart) noexcept
{
    return (double) inputExtreme > kneeStart * (double) ceiling;
}

float ScopeModel::clipDbOf (const dsp::ScopeColumn& c, Mode mode)
{
    const auto shape = dsp::clip::shapeOf (mode);
    auto reached = false;
    for (size_t ch = 0; ch < 2; ++ch)
        reached = reached || overKnee (c.inputMax[ch], c.ceiling, shape.pos.t) || overKnee (-c.inputMin[ch], c.ceiling, shape.neg.t);
    return reached ? dsp::ScopeFeed::clipDb (c) : 0.0f;
}

void ScopeModel::restart()
{
    // Numbers continue from wherever the feed is: the scope shows nothing older than this.
    firstHeld = written = cursor;
    audible = firstHeld - 1;
    ++restarts;
}

void ScopeModel::update (double dt, Mode mode, bool bypassed)
{
    const auto& ring = feed.columns();
    const auto shape = dsp::clip::shapeOf (mode);

    if (! started || feed.epoch() != epoch)
    {
        // An editor opens on what the feed holds (as much as the mirror keeps); a new rate starts again from 0.
        epoch = feed.epoch();
        cursor = std::max<std::int64_t> (ring.oldest(), ring.count() - capacity);
        started = true;
        restart();
        clipShown = 0.0f;
        resetClipHold();
        resetOutHold();
    }

    const auto rate = feed.sampleRate();
    perSecond = rate > 0.0 ? rate / feed.columnSamples() : 1500.0;
    channelCount = feed.channels();

    auto frameClip = 0.0f;
    std::array<float, 2> framePeak { 0.0f, 0.0f };
    std::array<double, 2> framePower {};
    auto columns = 0;

    for (;;)
    {
        const auto expected = cursor;
        const auto n = ring.read (cursor, buffer.data(), (int) buffer.size());
        if (n <= 0)
            break;

        // The reader fell further behind than the feed holds: what it missed is gone, so the history starts again.
        if (cursor - n != expected)
        {
            cursor -= n;
            restart();
            cursor += n;
        }

        for (int i = 0; i < n; ++i)
        {
            const auto& c = buffer[(size_t) i];
            auto& r = records[(size_t) (written & (capacity - 1))];
            r.inTop = std::max (c.inputMax[0], c.inputMax[1]);
            r.inBottom = std::min (c.inputMin[0], c.inputMin[1]);
            r.keptTop = std::max (c.keptMax[0], c.keptMax[1]);
            r.keptBottom = std::min (c.keptMin[0], c.keptMin[1]);
            r.keptRms = std::max (c.keptRms[0], c.keptRms[1]);
            r.ceiling = c.ceiling;
            r.cutTop = overKnee (r.inTop, r.ceiling, shape.pos.t);
            r.cutBottom = overKnee (-r.inBottom, r.ceiling, shape.neg.t);
            r.bypassed = bypassed;
            if (std::max (std::max (r.inTop, -r.inBottom), std::max (r.keptTop, -r.keptBottom)) > silentBelow)
                audible = written;
            ++written;

            frameClip = std::max (frameClip, clipDbOf (c, mode));
            for (size_t ch = 0; ch < 2; ++ch)
            {
                framePeak[ch] = std::max (framePeak[ch], c.outputPeak[ch]);
                framePower[ch] += (double) c.outputRms[ch] * c.outputRms[ch];
            }
            ++columns;
        }
    }

    const auto t = (float) dt;
    clipShown = std::max (frameClip, clipShown - clipReleaseDbPerSecond * t);
    clipShown = std::max (0.0f, clipShown);
    clipHold = std::max (clipHold, frameClip);

    sinceColumns = columns > 0 ? 0.0 : sinceColumns + dt;
    const auto rmsCoefficient = 1.0 - std::exp (-dt / rmsSeconds);

    for (size_t ch = 0; ch < 2; ++ch)
    {
        const auto peak = columns > 0 ? toDb (framePeak[ch]) : floorDb;
        outPeak[ch] = std::max (peak, std::max (floorDb, outPeak[ch] - peakFallDbPerSecond * t));
        outHold[ch] = std::max (outHold[ch], peak);

        // A host block longer than a frame leaves frames without columns; only a longer silence counts as nothing.
        if (columns > 0 || sinceColumns > 0.1)
        {
            const auto power = columns > 0 ? framePower[ch] / columns : 0.0;
            outPower[ch] += (power - outPower[ch]) * rmsCoefficient;
        }
        outRms[ch] = toDb (std::sqrt (std::max (0.0, outPower[ch])));
    }
}

} // namespace galena::ui
