// Golden renders: every Hiss type at fixed settings, input, seed and song position, stored in
// tests/modules/hiss/golden/<type>.f32 (interleaved stereo float32, 0.5 s at 48 kHz). A refactor that
// changes the sound fails here. After an intended sound change, re-record (and say so in the commit):
//
//     INKCAP_UPDATE_GOLDEN=1 build/plugins/inkcap/tests/InkcapTests_hiss "[golden]"

#include "dsp/modules/hiss/HissModule.h"

#include "support/Golden.h"
#include "support/ModuleHarness.h"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace inkcap;
using namespace inkcap::dsp;
using namespace inkcap::testing;

namespace
{
    constexpr std::array<const char*, 3> typeKeys { "vinyl", "tape", "hum" };

    HissSettings goldenSettings (int type)
    {
        HissSettings s;
        s.on = true;
        s.amount = 1.0f;
        s.type = (HissType) type;
        s.tone = 0.3f;
        s.follow = -0.4f;
        return s;
    }

    analysis::Stereo goldenInput (size_t n)
    {
        // Programme at -12 dB under the noise's Follow, from bar 5.
        auto in = analysis::programme (48000.0, (double) n / 48000.0, 42);
        for (auto* channel : { &in.left, &in.right })
            for (auto& x : *channel)
                x *= 0.25f;
        return in;
    }

    constexpr Macros goldenMacros { 0.8f, 0.4f, 0x4393'0A3Du };
}

TEST_CASE ("Hiss: every type matches its golden render", "[hiss][golden]")
{
    constexpr double fs = 48000.0;
    const auto n = (size_t) (0.5 * fs);

    for (int type = 0; type < (int) typeKeys.size(); ++type)
    {
        INFO (typeKeys[(size_t) type]);
        HissModule module;
        module.prepare ({ fs, 256, 2 });
        const auto out = renderModule (module, goldenSettings (type), goldenMacros, goldenInput (n), 256, fs, { true, 16.0, 120.0 });

        // Error energy, not the worst sample: libms round differently. Any real change lands far above -60 dB.
        checkGolden (std::string ("modules/hiss/golden/") + typeKeys[(size_t) type] + ".f32", out, -60.0);
    }
}
