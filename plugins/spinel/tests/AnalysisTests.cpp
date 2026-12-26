// What a take says about itself, without the plugin around it.

#include "dsp/analysis/Analysis.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cmath>
#include <numbers>

using namespace spinel;

TEST_CASE ("Splices: a held voice can be joined a few periods on, up to 40 ms", "[analysis]")
{
    const auto rate = GENERATE (44100.0, 48000.0, 96000.0);
    const auto period = rate / 110.0;
    std::vector<float> audio (static_cast<std::size_t> (rate));
    for (std::size_t i = 0; i < audio.size(); ++i)
        for (int h = 1; h <= 12; ++h)
            audio[i] += static_cast<float> (0.2 / h * std::sin (2.0 * std::numbers::pi * h * static_cast<double> (i) / period + h * h));

    analysis::TakeAnalysis take (rate, analysis::TakeAnalysis::Kind::dbl);
    take.push (audio.data(), static_cast<int> (audio.size()));
    take.finish();

    constexpr double least[] { 0.0, 0.008, 0.020 }, most[] { 0.0, 0.020, 0.040 };
    for (std::size_t k = 60; k < 130; k += 10)
        for (std::size_t which = 1; which < analysis::numLags; ++which)
        {
            const auto& f = take.spliceFrames()[k];
            const auto periods = f.lag[which] / period;
            INFO ("frame " << k << ", lag " << f.lag[which] << ", " << periods << " periods");
            CHECK (std::abs (periods - std::round (periods)) * period <= 1.0);
            CHECK (f.lag[which] >= least[which] * rate - 1.0);
            CHECK (f.lag[which] <= most[which] * rate + 1.0);
            CHECK (f.match[which] > 245);
        }
}
