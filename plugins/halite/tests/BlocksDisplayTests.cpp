// The block view's mappings (src/ui/DisplayScales.h): song time onto pixels, the time axis, a cut's shape as drawn. The
// view under a pointer is checked by the UI snapshot tool's self-test.

#include "dsp/blocks/Blocks.h"
#include "ui/DisplayScales.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace halite;
using namespace halite::ui::scales;
using Catch::Approx;

TEST_CASE ("Blocks view: song time lands on whole pixels and comes back", "[display][blocksview]")
{
    for (const auto scale : { 1.0f, 1.5f, 2.0f })
        for (const auto span : { 0.5, 6.0, 240.0 })
        {
            const auto m = SongMap::make (12.34, span, 892.0f, scale);
            CHECK (m.pixels == juce::roundToInt (892.0f * scale));
            // The left edge is the start, to half a pixel; the right one the span away.
            CHECK (std::abs (m.secondsAt (0.0f) - 12.34) <= 0.5 * m.secondsPerPixel + 1.0e-9);
            CHECK (m.secondsAt (892.0f) - m.secondsAt (0.0f) == Approx (span).epsilon (1.0e-3));
            for (const auto x : { 0.0f, 17.25f, 445.5f, 891.0f })
                CHECK (m.xOf (m.secondsAt (x)) == Approx (x).margin (1.0e-2));

            // Scrolled, a place in the song keeps its pixels' phase, so the waveform is sampled alike.
            const auto scrolled = SongMap::make (12.34 + 0.1 * span, span, 892.0f, scale);
            CHECK (scrolled.secondsPerPixel == Approx (m.secondsPerPixel));
            const auto moved = (m.xOf (20.0) - scrolled.xOf (20.0)) * scale;
            CHECK (moved == Approx (std::round (moved)).margin (2.0e-2));
        }
}

TEST_CASE ("Blocks view: the time axis's marks keep apart and read as song positions", "[display][blocksview]")
{
    for (auto pps = 0.02; pps < 3000.0; pps *= 1.7)
        CHECK ((timeStep (pps, 64.0f) * pps >= 64.0 || timeStep (pps, 64.0f) >= 1.0e6));
    CHECK (timeStep (1784.0, 64.0f) == Approx (0.1));
    CHECK (timeStep (148.7, 64.0f) == Approx (0.5));
    CHECK (timeStep (3.7, 64.0f) == Approx (30.0));

    CHECK (songTimeLabel (72.0, 1.0) == "1:12");
    CHECK (songTimeLabel (72.5, 0.5) == "1:12.5");
    CHECK (songTimeLabel (0.0, 30.0) == "0:00");
    CHECK (songTimeLabel (-1.0, 1.0) == juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92")) + "0:01");
    CHECK (clockText (72.349) == "1:12.34");
    CHECK (clockText (0.0) == "0:00.00");
}

TEST_CASE ("Blocks view: a cut is drawn with its true fades", "[display][blocksview]")
{
    constexpr auto length = 0.1;
    std::vector<dsp::blocks::Block> list (1);
    list[0].end = length;
    for (const auto curve : { dsp::blocks::FadeCurve::smooth, dsp::blocks::FadeCurve::linear })
        for (const auto ms : { 5, 10, 50 })
        {
            const auto half = 0.0005 * ms;
            const auto at = [&] (double t) { return dsp::blocks::shareOf (list[0], dsp::blocks::fadesOf (list, 0, ms), curve, t); };
            CHECK (at (-half) == Approx (0.0).margin (1.0e-9));
            CHECK (at (0.0) == Approx (0.5));
            CHECK (at (0.5 * half) == Approx (curve == dsp::blocks::FadeCurve::linear ? 0.75 : 0.8535534));
            CHECK (at (half) == Approx (1.0));
            CHECK (at (0.5 * length) == Approx (1.0));
            CHECK (at (length) == Approx (0.5));
            CHECK (at (length + half) == Approx (0.0).margin (1.0e-9));
        }

    // A crossfade between two copies of the audio: linear in gain, so half way to -6 dB is -2.5 dB, not -3.
    CHECK (fadedCutDb (6.0f, 0.5) == Approx (2.499f).margin (0.01));
    CHECK (fadedCutDb (6.0f, 1.0) == Approx (6.0f));
    CHECK (fadedCutDb (6.0f, 0.0) == Approx (0.0f));
    CHECK (fadedCutDb (0.0f, 0.5) == Approx (0.0f));
}

TEST_CASE ("Blocks view: the overview gives way in a low view, the plot keeps the Timeline's shape", "[display][blocksview]")
{
    for (auto h = 48.0f; h < 1200.0f; h += 11.0f)
    {
        const auto g = BlocksGeometry::forBounds ({ 0.0f, 0.0f, 892.0f, h }, Detection::voice);
        CHECK (g.overview.isEmpty() == (h < BlocksGeometry::lowest));
        CHECK (g.timeline.plot.getY() >= g.overview.getBottom());
        CHECK (g.timeline.plot.getHeight() > 0.0f);
        if (! g.overview.isEmpty())
            CHECK ((g.overview.getHeight() >= 16.0f && g.overview.getHeight() <= 32.0f));
    }
}
