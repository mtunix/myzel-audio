/*
    A sample that is not a number, or infinite (issue #85): it reads as 0, so the render is the one with a 0 in its
    place, in every module and type; and a NaN born inside the chain ends with its chunk.
*/

#include "dsp/chain/InkcapChain.h"

#include "support/ChainGates.h"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <limits>
#include <string>

using namespace inkcap;
using namespace inkcap::dsp;
using namespace inkcap::gates;

namespace
{
    constexpr double fs = 48000.0;
    constexpr auto notANumber = std::numeric_limits<float>::quiet_NaN();
    constexpr auto infinity = std::numeric_limits<float>::infinity();

    /** One module alone (numModules: all six) at full Damage and Chaos. */
    ChainSettings only (int module, int type)
    {
        auto s = everyModule (1.0f, 1.0f, 1.0f, type);
        const std::array<bool*, (size_t) numModules> on { &s.glitch.on, &s.warble.on, &s.crush.on, &s.bits.on, &s.hiss.on, &s.room.on };
        for (int m = 0; m < numModules; ++m)
            *on[(size_t) m] = module == numModules || m == module;
        s.hiss.follow = 1.0f;       // Follow and Duck read the input's level
        s.room.duck = 0.5f;
        return s;
    }

    int typesOf (int module) { return module == numModules ? 5 : (int) moduleInfo ((Module) module).types.size(); }

    std::string nameOf (int module, int type)
    {
        return module == numModules ? "every module, type " + std::to_string (type)
                                    : std::string (moduleInfo ((Module) module).name) + " " + moduleInfo ((Module) module).types[(size_t) type];
    }

    bool isFinite (const Stereo& s, size_t from = 0)
    {
        auto finite = true;
        for (size_t i = from; i < s.size(); ++i)
            finite = finite && std::isfinite (s.left[i]) && std::isfinite (s.right[i]);
        return finite;
    }
}

TEST_CASE ("Chain: NaN and infinity at the input read as 0, in every module and type", "[chain][badsample]")
{
    const auto in = analysis::programme (fs, 0.25, 31);
    constexpr size_t at = 5000;

    const auto check = [&] (const ChainSettings& s)
    {
        auto zero = in;
        zero.left[at] = zero.right[at + 3] = 0.0f;
        const auto expected = render (s, zero, 64, fs);
        REQUIRE (isFinite (expected));

        for (const auto bad : { notANumber, infinity, -infinity })
        {
            auto damaged = in;
            damaged.left[at] = damaged.right[at + 3] = bad;
            InkcapChain chain;
            chain.prepare (fs, 64, 2);
            const auto out = render (s, damaged, 64, fs, {}, {}, &chain);
            INFO ("the sample: " << bad);
            CHECK (isFinite (out));
            CHECK (analysis::identical (out.left, expected.left));
            CHECK (analysis::identical (out.right, expected.right));
            CHECK (std::isfinite (chain.telemetry().inputPeak[0].load()));
            CHECK (std::isfinite (chain.telemetry().outputPeak[0].load()));
        }
    };

    for (int module = 0; module <= numModules; ++module)
        for (int type = 0; type < typesOf (module); ++type)
        {
            INFO (nameOf (module, type));
            check (only (module, type));
        }

    // The dry paths carry the input too: Mix's, Bypass's, and Damage 0's.
    auto s = everyModule (1.0f, 1.0f);
    s.mix = 0.5f;
    check (s);
    s.bypass = true;
    check (s);
    s = everyModule (0.0f, 1.0f);
    check (s);
}

TEST_CASE ("Chain: a sample past +60 dBFS reads as that, so no sum in the chain overflows", "[chain][badsample]")
{
    auto s = everyModule (1.0f, 1.0f);
    s.mix = 0.5f;
    for (const auto sign : { 1.0f, -1.0f })
    {
        auto limited = analysis::programme (fs, 0.25, 33);
        auto wild = limited;
        limited.left[5000] = sign * InkcapChain::maxInput;
        wild.left[5000] = sign * std::numeric_limits<float>::max();
        const auto expected = render (s, limited, 64, fs), out = render (s, wild, 64, fs);
        CHECK (isFinite (out));
        CHECK (analysis::identical (out.left, expected.left));
        CHECK (analysis::identical (out.right, expected.right));
    }
}

TEST_CASE ("Chain: a NaN born inside a module ends with its chunk", "[chain][badsample]")
{
    // A control that is not a number for one block stands in for a stage that diverges: the module's glide keeps it.
    const auto in = analysis::programme (fs, 0.5, 32);
    constexpr int block = 64;
    constexpr int64_t from = 100 * block;

    const auto check = [&] (int module, int type, auto&& damage)
    {
        const auto out = render (only (module, type), in, block, fs, {}, [&] (int64_t start, ChainSettings& s)
        {
            s = only (module, type);
            if (start == from)
                damage (s);
        });
        INFO (nameOf (module, type));
        CHECK (isFinite (out));

        double after = 0.0;
        for (size_t i = (size_t) from + 4800; i < out.size(); ++i)
            after = std::max (after, (double) std::abs (out.left[i]));
        CHECK (after > 0.01);       // and it plays on
    };

    for (int type = 0; type < typesOf ((int) Module::crush); ++type)
        check ((int) Module::crush, type, [] (ChainSettings& s) { s.crush.drive = notANumber; });
    for (int type = 0; type < typesOf ((int) Module::bits); ++type)
        check ((int) Module::bits, type, [] (ChainSettings& s) { s.bits.depth = notANumber; });
    for (int type = 0; type < typesOf ((int) Module::hiss); ++type)
        check ((int) Module::hiss, type, [] (ChainSettings& s) { s.hiss.follow = notANumber; });
    check ((int) Module::room, (int) RoomType::hall, [] (ChainSettings& s) { s.room.duck = notANumber; });
}
