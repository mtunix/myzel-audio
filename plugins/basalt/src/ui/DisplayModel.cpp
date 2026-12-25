#include "ui/DisplayModel.h"

#include <cmath>

namespace basalt::ui
{

namespace
{
    // Under this nothing shows on a plot that ends at −60 dBFS.
    constexpr float silentBelow = 1.0e-3f;

    float sane (float x) noexcept { return std::isfinite (x) ? std::min (x, 1.0e6f) : 0.0f; }

    constexpr double levelSeconds = 0.010;
}

DisplayModel::DisplayModel (const dsp::DisplayFeed& f)
    : feed (f), records ((size_t) capacity), buffer (1024)
{
}

void DisplayModel::follow (double& smoothed, double meanSquare, double seconds) noexcept
{
    smoothed += (meanSquare - smoothed) * (1.0 - std::exp (-seconds / levelSeconds));
}

// The detectors' scale (dynamics/NOTES.md, Conventions).
float DisplayModel::levelOf (double meanSquare) noexcept { return powerToDb (2.0 * meanSquare); }

int DisplayModel::binOf (float levelDb) noexcept
{
    return levelDb < Ruler::lowDb ? -1 : std::min ((int) (levelDb - Ruler::lowDb), numBins - 1);
}

void DisplayModel::restart()
{
    firstHeld = written = counted = cursor;
    if (! frozen)
        shownWritten = written;
    audible = firstHeld - 1;
    bins = {};
    level = 0.0;
    ++restarts;
}

void DisplayModel::setFrozen (bool shouldFreeze)
{
    if (shouldFreeze == frozen)
        return;
    if (shouldFreeze)
        held = { records, oldestLive(), audible };
    frozen = shouldFreeze;
    if (! frozen)
        shownWritten = written;
}

void DisplayModel::forgetHistogram()
{
    const auto keep = std::max (firstHeld, written - (std::int64_t) std::llround (histogramSeconds * perSecond));
    for (; counted < keep; ++counted)
        if (const auto bin = binOf (records[slot (counted)].levelDb); bin >= 0)
            --bins[(size_t) bin];
}

void DisplayModel::moveMeter (LevelMeter& m, const std::array<float, 2>& peaks, const std::array<double, 2>& powers, int columns, double dt)
{
    const auto coefficient = 1.0 - std::exp (-dt / rmsSeconds);
    for (size_t c = 0; c < 2; ++c)
    {
        const auto peak = columns > 0 ? toDb (peaks[c]) : floorDb;
        m.peak[c] = std::max (peak, std::max (floorDb, m.peak[c] - peakFallDbPerSecond * (float) dt));
        m.hold[c] = std::max (m.hold[c], peak);

        // A host block longer than a frame leaves frames without columns; only a longer silence counts as nothing.
        if (columns > 0 || sinceColumns > 0.1)
            m.power[c] += ((columns > 0 ? powers[c] / columns : 0.0) - m.power[c]) * coefficient;
        m.rms[c] = powerToDb (m.power[c]);
    }
}

void DisplayModel::update (double dt, bool bypassed)
{
    const auto& ring = feed.columns();

    if (! started || feed.epoch() != epoch)
    {
        // An editor opens on what the feed holds; a new rate starts again from 0.
        epoch = feed.epoch();
        cursor = std::max<std::int64_t> (ring.oldest(), ring.count() - capacity);
        started = true;
        frozen = false;
        restart();
        input = output = {};
        reduction = lift = 0.0f;
        resetReductionHold();
        dots = {};
    }

    const auto rate = feed.sampleRate();
    perSecond = rate > 0.0 ? rate / feed.columnSamples() : 1500.0;
    channelCount = feed.channels();

    std::array<float, 2> inPeak {}, outPeak {};
    std::array<double, 2> inPower {}, outPower {};
    auto frameReduction = 0.0f, frameLift = 0.0f, dotReduction = 0.0f;
    auto keyPower = 0.0;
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
            Record r;
            r.inPeak = std::max (sane (c.inPeak[0]), sane (c.inPeak[1]));
            r.inPower = std::max (sane (c.inPower[0]), sane (c.inPower[1]));
            r.outPeak = std::max (sane (c.outPeak[0]), sane (c.outPeak[1]));
            r.keyPeak = sane (c.keyPeak);
            r.keyPower = sane (c.keyPower);
            r.reductionDb = sane (c.reductionDb);
            r.liftDb = sane (c.liftDb);
            follow (level, r.keyPower, 1.0 / perSecond);
            r.levelDb = levelOf (level);
            r.bypassed = bypassed;
            records[slot (written)] = r;
            if (std::max ({ r.inPeak, r.outPeak, r.keyPeak }) > silentBelow || r.reductionDb > 0.05f || r.liftDb > 0.05f)
                audible = written;
            if (const auto bin = binOf (r.levelDb); bin >= 0)
                ++bins[(size_t) bin];
            ++written;

            for (size_t ch = 0; ch < 2; ++ch)
            {
                inPeak[ch] = std::max (inPeak[ch], sane (c.inPeak[ch]));
                outPeak[ch] = std::max (outPeak[ch], sane (c.outPeak[ch]));
                inPower[ch] += sane (c.inPower[ch]);
                outPower[ch] += sane (c.outPower[ch]);
            }
            frameReduction = std::max (frameReduction, r.reductionDb);
            frameLift = std::max (frameLift, r.liftDb);
            dotReduction += r.reductionDb - r.liftDb;
            keyPower += r.keyPower;
            ++columns;
        }
        forgetHistogram();
    }
    if (! frozen)
        shownWritten = written;

    sinceColumns = columns > 0 ? 0.0 : sinceColumns + dt;
    moveMeter (input, inPeak, inPower, columns, dt);
    moveMeter (output, outPeak, outPower, columns, dt);

    const auto fall = reductionFallDbPerSecond * (float) dt;
    reduction = std::max ({ frameReduction, reduction - fall, 0.0f });
    lift = std::max ({ frameLift, lift - fall, 0.0f });
    reductionHold = std::max (reductionHold, frameReduction);
    liftHold = std::max (liftHold, frameLift);

    // The dot moves sixty times a second at most, whatever the display runs at.
    sinceDot += dt;
    if ((columns > 0 || sinceColumns > 0.1) && sinceDot >= 1.0 / 60.0 - 0.002)
    {
        sinceDot = 0.0;
        std::rotate (dots.begin(), dots.begin() + 1, dots.end());
        dots.back() = columns > 0 ? Dot { levelOf (keyPower / columns), levelOf (keyPower / columns) - dotReduction / (float) columns } : Dot {};
    }
}

} // namespace basalt::ui
