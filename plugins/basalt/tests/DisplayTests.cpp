#include "support/ProcessorHelpers.h"

#include "dsp/feed/DisplayFeed.h"
#include "ui/DisplayModel.h"
#include "ui/KeyEqView.h"

#include <catch2/catch_approx.hpp>

#include <cmath>
#include <vector>

using namespace basalt;
using Catch::Approx;

namespace
{

/** Feeds stereo material in blocks of these sizes, cycling; the key is the input, the reductions constant. */
void feedBlocks (dsp::DisplayFeed& feed, const std::vector<float>& x, std::initializer_list<int> blocks, double reductionDb = 3.0)
{
    const std::vector<double> key (x.begin(), x.end()), reductions (x.size(), reductionDb);
    std::vector<int> sizes (blocks);
    size_t at = 0, turn = 0;
    while (at < x.size())
    {
        const auto n = std::min (x.size() - at, (size_t) sizes[turn++ % sizes.size()]);
        const float* audio[] { x.data() + at, x.data() + at };
        const double* k[] { key.data() + at };
        const double* r[] { reductions.data() + at };
        feed.write (audio, audio, 2, k, r, 1, (int) n);
        at += n;
    }
}

std::vector<float> tone (double hz, double rate, double level, size_t n)
{
    std::vector<float> x (n);
    for (size_t i = 0; i < n; ++i)
        x[i] = (float) (level * std::sin (juce::MathConstants<double>::twoPi * hz * (double) i / rate));
    return x;
}

} // namespace

TEST_CASE ("Feed: a column holds its peaks, powers and largest reduction", "[feed]")
{
    auto feed = std::make_unique<dsp::DisplayFeed>();
    feed->prepare (48000.0, 2);
    CHECK (feed->columnSamples() == 32);

    std::vector<float> x (64, 0.5f);
    x[40] = -0.75f;
    feedBlocks (*feed, x, { 64 });
    REQUIRE (feed->columns().count() == 2);

    std::vector<dsp::DisplayColumn> columns (2);
    std::int64_t cursor = 0;
    REQUIRE (feed->columns().read (cursor, columns.data(), 2) == 2);
    CHECK (columns[0].inPeak[0] == Approx (0.5f));
    CHECK (columns[0].inPower[1] == Approx (0.25f));
    CHECK (columns[1].outPeak[0] == Approx (0.75f));
    CHECK (columns[1].keyPeak == Approx (0.75f));
    CHECK (columns[1].keyPower == Approx ((31.0 * 0.25 + 0.5625) / 32.0));
    CHECK (columns[0].reductionDb == Approx (3.0f));
    CHECK (juce::exactlyEqual (columns[0].liftDb, 0.0f));

    auto lifted = std::make_unique<dsp::DisplayFeed>();
    lifted->prepare (48000.0, 2);
    feedBlocks (*lifted, x, { 64 }, -4.0);
    cursor = 0;
    REQUIRE (lifted->columns().read (cursor, columns.data(), 2) == 2);
    CHECK (juce::exactlyEqual (columns[0].reductionDb, 0.0f));
    CHECK (columns[0].liftDb == Approx (4.0f));
}

TEST_CASE ("Feed: the columns do not depend on the block size", "[feed]")
{
    const auto x = tone (437.0, 48000.0, 0.4, 32 * 300);
    auto a = std::make_unique<dsp::DisplayFeed>(), b = std::make_unique<dsp::DisplayFeed>();
    a->prepare (48000.0, 2);
    b->prepare (48000.0, 2);
    feedBlocks (*a, x, { 256 });
    feedBlocks (*b, x, { 1, 7, 100, 33, 256 });
    REQUIRE (a->columns().count() == 300);
    REQUIRE (b->columns().count() == 300);

    std::vector<dsp::DisplayColumn> ca (300), cb (300);
    std::int64_t from = 0;
    a->columns().read (from, ca.data(), 300);
    from = 0;
    b->columns().read (from, cb.data(), 300);
    auto same = true;
    for (size_t i = 0; i < ca.size(); ++i)
        same = same && juce::exactlyEqual (ca[i].inPeak[0], cb[i].inPeak[0]) && std::abs (ca[i].inPower[0] - cb[i].inPower[0]) < 1.0e-6f;
    CHECK (same);
}

TEST_CASE ("Feed: columns last about as long at every rate, and a new rate restarts them", "[feed]")
{
    for (const auto rate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {
        const auto perSecond = rate / dsp::DisplayFeed::columnSamplesFor (rate);
        CAPTURE (rate, perSecond);
        CHECK (perSecond >= 1300.0);
        CHECK (perSecond <= 1562.5);
    }

    auto feed = std::make_unique<dsp::DisplayFeed>();
    feed->prepare (48000.0, 2);
    feedBlocks (*feed, std::vector<float> (640, 0.1f), { 64 });
    const auto epoch = feed->epoch();
    feed->prepare (48000.0, 1);
    CHECK (feed->epoch() == epoch);
    CHECK (feed->columns().count() == 20);
    CHECK (feed->channels() == 1);
    feed->prepare (96000.0, 2);
    CHECK (feed->epoch() != epoch);
    CHECK (feed->columns().count() == 0);
}

TEST_CASE ("Feed: the chain writes what it hears, takes and sends", "[feed]")
{
    BasaltProcessor p;
    basalt::testing::setParam (p, params::threshold, -30.0f);
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> b (2, 512);
    for (int block = 0; block < 200; ++block)
    {
        for (int i = 0; i < 512; ++i)
        {
            const auto v = 0.25f * (float) std::sin (juce::MathConstants<double>::twoPi * 1500.0 * (block * 512 + i) / 48000.0);
            b.setSample (0, i, v);
            b.setSample (1, i, v);
        }
        p.processBlock (b, midi);
    }

    const auto& feed = p.getChain().feed();
    std::vector<dsp::DisplayColumn> newest (4);
    auto cursor = feed.columns().count() - 4;
    REQUIRE (feed.columns().read (cursor, newest.data(), 4) == 4);
    const auto& last = newest.back();

    // −12.04 dBFS over −30 dB at 4:1 : 13.47 dB.
    CHECK (last.reductionDb == Approx (13.47).margin (0.15));
    CHECK (ui::toDb (last.inPeak[0]) == Approx (-12.04).margin (0.05));
    CHECK (ui::toDb (last.outPeak[0]) == Approx (-12.04 - last.reductionDb).margin (0.1));
    CHECK (ui::powerToDb (2.0 * last.keyPower) == Approx (-12.04).margin (0.4));
    CHECK (feed.keySamples().count() == 0);

    p.getChain().feed().setKeyWanted (true);
    p.processBlock (b, midi);
    CHECK (feed.keySamples().count() == 512);
}

TEST_CASE ("Display: the ruler gives every level one height and a dB one length", "[display]")
{
    const auto r = ui::Ruler::forHeight (430.0f);
    CHECK (r.yOf (0.0f) == Approx (10.0f));
    CHECK (r.yOf (-60.0f) == Approx (410.0f));
    CHECK (r.yOf (-30.0f) - r.yOf (-24.0f) == Approx (6.0f * r.pxPerDb()));
    for (const auto db : { 0.0f, -3.0f, -17.5f, -60.0f })
        CHECK (r.dbAt (r.yOf (db)) == Approx (db).margin (1.0e-4));
    CHECK (r.yOf (-90.0f) == Approx (410.0f));
    CHECK (r.yOf (30.0f) == Approx (0.0f));
    CHECK (juce::exactlyEqual (r.dbAt (-5.0f), 0.0f));
}

TEST_CASE ("Display: a pixel column holds the same records however it is reached", "[display]")
{
    for (const auto columns : { 97, 586, 1172 })
    {
        const auto m = ui::ColumnMap::make (6.0f, 1500.0, columns);
        for (std::int64_t c = -5; c < 3 * columns; ++c)
        {
            const auto [a, b] = m.recordsOf (c);
            REQUIRE (b == m.firstRecordOf (c + 1));
            REQUIRE (b - a >= m.minRecords);
            REQUIRE (m.columnOf (m.firstRecordOf (c)) == c);
        }
        CHECK (m.firstRecordOf (columns) - m.firstRecordOf (0) == m.span);
    }
}

TEST_CASE ("Display: the histogram holds the last 30 seconds in 1 dB bins", "[display]")
{
    auto feed = std::make_unique<dsp::DisplayFeed>();
    feed->prepare (48000.0, 2);
    ui::DisplayModel model (*feed);

    CHECK (ui::DisplayModel::binOf (-60.5f) == -1);
    CHECK (ui::DisplayModel::binOf (-60.0f) == 0);
    CHECK (ui::DisplayModel::binOf (-0.5f) == 59);
    CHECK (ui::DisplayModel::binOf (6.0f) == 59);

    // A sine reads its peak: −20.5 dBFS lands in the bin that starts at −21.
    const auto second = tone (1500.0, 48000.0, std::pow (10.0, -20.5 / 20.0), 48000);
    const auto total = [&] { auto n = 0; for (const auto b : model.histogram()) n += b; return n; };
    for (int s = 0; s < 40; ++s)
    {
        feedBlocks (*feed, second, { 256 });
        model.update (1.0, false);
    }
    CHECK (model.histogram()[39] == total());
    CHECK (total() == 45000);

    // A steady bass is one level, not its cycle.
    for (int s = 0; s < 31; ++s)
    {
        feedBlocks (*feed, tone (50.0, 48000.0, 0.1, 48000), { 256 });
        model.update (1.0, false);
    }
    auto within = 0;
    for (int bin = 37; bin <= 42; ++bin)
        within += model.histogram()[(size_t) bin];
    CHECK (within > 0.98 * total());

    // Thirty seconds of silence push it all out.
    for (int s = 0; s < 31; ++s)
    {
        feedBlocks (*feed, std::vector<float> (48000, 0.0f), { 256 }, 0.0);
        model.update (1.0, false);
    }
    CHECK (total() == 0);
}

TEST_CASE ("Display: Freeze holds the timeline while the meters go on", "[display]")
{
    auto feed = std::make_unique<dsp::DisplayFeed>();
    feed->prepare (48000.0, 2);
    ui::DisplayModel model (*feed);
    feedBlocks (*feed, std::vector<float> (4800, 0.1f), { 256 });
    model.update (0.1, false);
    const auto newest = model.newest();
    CHECK (newest == 149);

    model.setFrozen (true);
    feedBlocks (*feed, std::vector<float> (4800, 0.5f), { 256 });
    model.update (0.1, false);
    CHECK (model.newest() == newest);
    CHECK (model.in().peak[0] == Approx (-6.02).margin (0.01));
    model.setFrozen (false);
    CHECK (model.newest() == 299);

    // A new rate starts the history again.
    const auto generation = model.generation();
    feed->prepare (44100.0, 2);
    model.update (0.1, false);
    CHECK (model.generation() != generation);
    CHECK (model.newest() == -1);
}

TEST_CASE ("Display: a reader the feed has overtaken starts its history again", "[display]")
{
    auto feed = std::make_unique<dsp::DisplayFeed>();
    feed->prepare (48000.0, 2);
    ui::DisplayModel model (*feed);
    model.update (0.1, false);
    const std::vector<float> second (48000, 0.25f);
    feedBlocks (*feed, second, { 256 });
    model.update (0.1, false);
    const auto generation = model.generation();
    for (int s = 0; s < 30; ++s)
        feedBlocks (*feed, second, { 256 });
    model.update (0.1, false);
    CHECK (model.generation() != generation);
    CHECK (model.newest() == feed->columns().count() - 1);
    CHECK (model.oldest() > 1500);
    auto counted = 0;
    for (const auto b : model.histogram())
        counted += b;
    CHECK (counted == model.newest() + 1 - model.oldest());
}

TEST_CASE ("Display: the meters fall, hold and give a mono bus one level", "[display]")
{
    auto feed = std::make_unique<dsp::DisplayFeed>();
    feed->prepare (48000.0, 2);
    ui::DisplayModel model (*feed);
    model.update (0.0, false);
    feedBlocks (*feed, std::vector<float> (48000, 0.5f), { 480 }, 6.0);
    model.update (1.0, false);
    CHECK (model.in().peak[0] == Approx (-6.02).margin (0.01));
    CHECK (model.in().rms[0] == Approx (-6.02).margin (0.4));
    CHECK (model.reductionDb() == Approx (6.0));

    feedBlocks (*feed, std::vector<float> (4800, 0.0f), { 480 }, 0.0);
    model.update (0.1, false);
    CHECK (model.in().peak[0] == Approx (-6.02 - 0.1 * ui::DisplayModel::peakFallDbPerSecond).margin (0.02));
    CHECK (model.in().holdMax() == Approx (-6.02).margin (0.01));
    CHECK (model.reductionDb() == Approx (0.0));
    CHECK (model.reductionHoldDb() == Approx (6.0));
    model.in().resetHold();
    model.resetReductionHold();
    CHECK (model.in().holdMax() < -90.0f);
    CHECK (juce::exactlyEqual (model.reductionHoldDb(), 0.0f));
}

TEST_CASE ("Display: the key's spectrum reads a sine at its level", "[display]")
{
    for (const auto rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        auto feed = std::make_unique<dsp::DisplayFeed>();
        feed->prepare (rate, 2);
        feed->setKeyWanted (true);
        const auto x = tone (1000.0, rate, 0.1, 1 << 15);
        const std::vector<double> key (x.begin(), x.end());
        const double* channels[] { key.data(), key.data() };
        feed->writeKey (channels, 2, (int) key.size());

        ui::KeySpectrum spectrum;
        REQUIRE (spectrum.update (*feed));
        const auto highest = std::max_element (spectrum.levels().begin(), spectrum.levels().end());
        const auto hz = ui::KeySpectrum::hzAt ((double) std::distance (spectrum.levels().begin(), highest) / (ui::KeySpectrum::numPoints - 1));
        CAPTURE (rate, *highest, hz);
        CHECK (*highest == Approx (-20.0).margin (0.3));
        CHECK (hz == Approx (1000.0).epsilon (0.07));
        CHECK_FALSE (spectrum.update (*feed));
    }
}
