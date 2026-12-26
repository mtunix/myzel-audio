// One sample that is no signal (infinite, NaN, or far past any level) and what the displays show after it.

#include "common/ui/StudioMeters.h"
#include "plugin/PluginProcessor.h"
#include "ui/SpectrumAnalyser.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

using namespace viridian;
using myzel::ui::StudioMeters;

namespace
{
    constexpr float infinite = std::numeric_limits<float>::infinity(), notANumber = std::numeric_limits<float>::quiet_NaN();
    constexpr float badSamples[] { infinite, -infinite, notANumber, 1.0e25f, -3.0e38f };

    /** Channel by channel: the read-outs' numbers, "In -12.0 dB, Out -11.8 dB". */
    std::vector<float> readouts (const StudioMeters& m)
    {
        std::vector<float> levels;
        for (const auto& part : juce::StringArray::fromTokens (m.getReadoutText(), ",", ""))
            levels.push_back (part.contains (juce::String::fromUTF8 ("\xe2\x88\x9e")) ? -120.0f : part.retainCharacters ("-.0123456789").getFloatValue());
        return levels;
    }

    /** The studio view's displays on a processor, fed as the editor feeds them. */
    struct Displays
    {
        explicit Displays (ViridianProcessor& p)
            : processor (p),
              meters ({ { "IN", [&p] { return p.getMeters().inputRms.load(); }, [&p] { return p.getMeters().inputPeak.exchange (0.0f); } },
                        { "OUT", [&p] { return p.getMeters().outputRms.load(); }, [&p] { return p.getMeters().outputPeak.exchange (0.0f); } } },
                      std::nullopt, juce::String ("Meters"))
        {
            processor.prepareToPlay (48000.0, block);
            processor.getAnalyserFeed().addReader();
        }

        /** Plays a 1 kHz tone, `first` in place of its first sample. */
        void play (double seconds, float first = 0.0f)
        {
            juce::AudioBuffer<float> buffer (2, block);
            juce::MidiBuffer midi;
            for (int n = 0; n < (int) (seconds * 48000.0) / block; ++n)
            {
                for (int i = 0; i < block; ++i, ++clock)
                    for (int ch = 0; ch < 2; ++ch)
                        buffer.setSample (ch, i, 0.25f * (float) std::sin (0.1308996939 * (double) clock));
                if (n == 0)
                    buffer.setSample (0, 0, first);
                processor.processBlock (buffer, midi);
                const auto dt = (float) block / 48000.0f;
                meters.tick (dt);
                analyser.update (processor.getAnalyserFeed(), 48000.0, dt, ui::AnalyserSpeed::medium, true, true);
            }
        }

        static constexpr int block = 512;
        ViridianProcessor& processor;
        StudioMeters meters;
        ui::SpectrumAnalyser analyser;
        std::int64_t clock = 0;
    };
}

TEST_CASE ("Bad sample: the meters and the spectrum are back within four seconds", "[processor][meters][analyser]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    for (const auto bypassed : { false, true })
        for (const auto bad : badSamples)
        {
            ViridianProcessor played, clean;
            for (auto* p : { &played, &clean })
                p->getBypassParameter()->setValueNotifyingHost (bypassed ? 1.0f : 0.0f);
            Displays shown (played), expected (clean);
            for (auto* d : { &shown, &expected })
                d->play (1.0);
            shown.play (4.0, bad);
            expected.play (4.0);

            INFO ("sample " << bad << (bypassed ? ", bypassed" : "") << ": " << shown.meters.getReadoutText() << " against " << expected.meters.getReadoutText());
            const auto levels = readouts (shown.meters), usual = readouts (expected.meters);
            REQUIRE (levels.size() == 2);
            CHECK (std::abs (levels[0] - usual[0]) <= 0.2f);
            CHECK (std::abs (levels[1] - usual[1]) <= 0.2f);
            for (const auto signal : { AnalyserFeed::pre, AnalyserFeed::post })
            {
                const auto &now = shown.analyser.get (signal), &before = expected.analyser.get (signal);
                auto worst = 0.0f;
                for (size_t i = 0; i < now.size(); ++i)
                    worst = std::isfinite (now[i]) ? std::max (worst, std::abs (std::max (now[i], -84.0f) - std::max (before[i], -84.0f))) : infinite;
                INFO ((signal == AnalyserFeed::pre ? "pre" : "post") << ": " << worst << " dB off");
                CHECK (worst <= 1.0f);
            }
        }
}

TEST_CASE ("Bad sample: the shared meter ignores levels that are not finite, and huge ones fall soon", "[ui][meters]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    for (const auto bad : badSamples)
    {
        auto rms = 0.1f, peak = 0.2f;
        StudioMeters meters ({ { "IN", [&] { return rms; }, [&] { return peak; } }, { "WET", [&] { return rms; }, nullptr } },
                             StudioMeters::Reduction { "DUCK", [&] { return rms; } }, juce::String ("Meters"));
        meters.setReductionEnabled (true);
        meters.tick (0.02f);
        rms = peak = bad;
        meters.tick (0.02f);
        rms = 0.1f;
        peak = 0.2f;
        for (int i = 0; i < 300; ++i)       // six seconds
            meters.tick (0.02f);
        const auto levels = readouts (meters);
        INFO (bad << ": " << meters.getReadoutText());
        REQUIRE (levels.size() == 3);
        CHECK (std::abs (levels[0] + 14.0f) <= 0.1f);
        CHECK (std::abs (levels[1] + 20.0f) <= 0.1f);
        CHECK (std::abs (levels[2] - 20.0f) <= 0.1f);
    }

    // What a level can be shows as it is.
    auto level = 31.0f;     // +29.8 dBFS
    StudioMeters meters ({ { "IN", [&] { return level; }, nullptr } }, std::nullopt, juce::String ("Meters"));
    meters.tick (0.02f);
    CHECK (std::abs (readouts (meters)[0] - 29.8f) <= 0.1f);
}
