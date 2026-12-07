#include "dsp/chain/AutoGainTables.h"
#include "common/dsp/Loudness.h"
#include "dsp/chain/SaturatorChain.h"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <bit>
#include <random>

using namespace umber;

namespace
{
    /** Pink-ish programme (white noise through a gentle -3 dB/oct approximation), -18 dBFS RMS. */
    std::vector<float> programme (double rate, double seconds)
    {
        std::mt19937 rng (99);
        std::normal_distribution<double> white (0.0, 1.0);
        std::vector<float> out ((size_t) (rate * seconds));

        double b0 = 0, b1 = 0, b2 = 0, sumSq = 0;
        for (auto& v : out)
        {
            const double w = white (rng);
            b0 = 0.99765 * b0 + w * 0.0990460;
            b1 = 0.96300 * b1 + w * 0.2965164;
            b2 = 0.57000 * b2 + w * 1.0526913;
            const double p = b0 + b1 + b2 + w * 0.1848;
            v = (float) p;
            sumSq += p * p;
        }

        const double gain = std::pow (10.0, -18.0 / 20.0) / std::sqrt (sumSq / (double) out.size());
        for (auto& v : out)
            v = (float) (v * gain);
        return out;
    }

    double loudnessDb (const float* x, int n)
    {
        return myzel::dsp::KWeightedLoudness::measureDb (x, n, 0);
    }
}

namespace
{
    constexpr double rate = 48000.0;
    constexpr int block = 512;

    /** Loudness change (dB, K-weighted) of the programme through the chain with Auto gain on. */
    double loudnessChange (const std::vector<float>& input, dsp::ChainSettings s)
    {
        const int skip = (int) (0.5 * rate);
        const auto inputDb = loudnessDb (input.data() + skip, (int) input.size() - skip);

        dsp::SaturatorChain chain;
        chain.prepare (rate, block, 1);
        s.autoGain = true;

        auto signal = input;
        dsp::ChainMeters meters;
        for (size_t start = 0; start < signal.size(); start += block)
        {
            float* ptr = signal.data() + start;
            juce::AudioBuffer<float> view (&ptr, 1, (int) std::min ((size_t) block, signal.size() - start));
            chain.process (view, s, false, meters);
        }

        return loudnessDb (signal.data() + skip, (int) signal.size() - skip) - inputDb;
    }
}

TEST_CASE ("Auto gain tables read as 32 points up to Drive 10 + Slam and as calibrated above", "[chain][autogain]")
{
    using dsp::AutoGain;

    // The lookup the tables had when they ended at Drive 10 + Slam.
    auto lookup32 = [] (const AutoGain::Table& t, float driveDb)
    {
        const float pos = (std::clamp (driveDb, AutoGain::minDriveDb, AutoGain::maxDriveDb) - AutoGain::minDriveDb)
                          / (AutoGain::maxDriveDb - AutoGain::minDriveDb) * (32 - 1);
        const int i = std::min ((int) pos, 32 - 2);
        const float frac = pos - (float) i;
        return t[(size_t) i] + frac * (t[(size_t) i + 1] - t[(size_t) i]);
    };

    for (const auto& model : dsp::autoGainTables)
        for (const auto& emphasis : model)
            for (const auto& row : emphasis)
            {
                for (int k = 0; k <= 6200; ++k)
                {
                    const auto d = AutoGain::minDriveDb + 0.01f * (float) k;
                    REQUIRE (std::bit_cast<uint32_t> (AutoGain::tableLookup (row, d)) == std::bit_cast<uint32_t> (lookup32 (row, d)));
                }

                for (int knob = 0; knob <= 100; ++knob)
                    for (bool slam : { false, true })
                    {
                        const auto d = dsp::SaturatorChain::driveDb (0.1f * (float) knob, slam);
                        REQUIRE (std::bit_cast<uint32_t> (AutoGain::tableLookup (row, d)) == std::bit_cast<uint32_t> (lookup32 (row, d)));
                    }

                for (int i = AutoGain::maxDrivePoint; i < AutoGain::tableSize; ++i)
                    CHECK_THAT (AutoGain::tableLookup (row, AutoGain::minDriveDb + AutoGain::stepDb * (float) i),
                                Catch::Matchers::WithinAbs (row[(size_t) i], 1.0e-4));

                CHECK (std::bit_cast<uint32_t> (AutoGain::tableLookup (row, AutoGain::maxSideDriveDb + 10.0f))
                       == std::bit_cast<uint32_t> (AutoGain::tableLookup (row, AutoGain::maxSideDriveDb)));
            }
}

TEST_CASE ("Auto gain holds loudness steady across the whole Drive range", "[chain][autogain]")
{
    const auto input = programme (rate, 2.0);

    for (int m = 0; m < numModels; ++m)
    {
        for (auto [knob, slam] : { std::pair { 0.0f, false }, { 3.0f, false }, { 6.0f, false },
                                   { 10.0f, false }, { 5.0f, true }, { 10.0f, true } })
        {
            dsp::ChainSettings s;
            s.model = static_cast<Model> (m);
            s.driveKnob = knob;
            s.slam = slam;

            const auto change = loudnessChange (input, s);
            INFO (params::modelNames()[m] << " drive " << knob << (slam ? " + Slam" : "")
                                         << ": loudness change " << change << " dB");
            // Perceived (K-weighted) loudness stays put. The test programme has a different
            // spectrum from the calibration noise, so allow a little slack.
            CHECK (std::abs (change) < 1.0); // measured: within ±0.7 dB
        }
    }
}

TEST_CASE ("Auto gain holds loudness steady across Bias and Emphasis", "[chain][autogain]")
{
    const auto input = programme (rate, 2.0);

    for (int m = 0; m < numModels; ++m)
        for (float knob : { 4.0f, 8.0f })
            for (auto [bias, emphasis] : { std::pair { -1.0f, 0.0f }, { 1.0f, 0.0f }, { 0.0f, -1.0f }, { 0.0f, 1.0f },
                                           { -0.6f, 0.7f }, { 0.8f, -0.4f }, { 1.0f, 1.0f }, { -1.0f, -1.0f } })
            {
                dsp::ChainSettings s;
                s.model = static_cast<Model> (m);
                s.driveKnob = knob;
                s.bias = bias;
                s.emphasis = emphasis;

                const auto change = loudnessChange (input, s);
                INFO (params::modelNames()[m] << " drive " << knob << ", bias " << bias << ", emphasis " << emphasis
                                             << ": loudness change " << change << " dB");
                CHECK (std::abs (change) < 1.0);
            }
}

namespace
{
    /** The calibration programme (UmberCalibrate's pink noise, -18 dBFS RMS) with another seed per channel. */
    std::vector<float> calibrationNoise (int numSamples, unsigned seed)
    {
        std::mt19937 rng (seed);
        std::normal_distribution<double> white (0.0, 1.0);

        std::vector<float> out ((size_t) numSamples);
        double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0, sumSq = 0.0;

        for (auto& v : out)
        {
            const double w = white (rng);
            b0 = 0.99886 * b0 + w * 0.0555179;
            b1 = 0.99332 * b1 + w * 0.0750759;
            b2 = 0.96900 * b2 + w * 0.1538520;
            b3 = 0.86650 * b3 + w * 0.3104856;
            b4 = 0.55000 * b4 + w * 0.5329522;
            b5 = -0.7616 * b5 - w * 0.0168980;
            const double pink = b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362;
            b6 = w * 0.115926;
            v = (float) pink;
            sumSq += pink * pink;
        }

        const double gain = std::pow (10.0, -18.0 / 20.0) / std::sqrt (sumSq / numSamples);
        for (auto& v : out)
            v = (float) (v * gain);
        return out;
    }

    /** Stereo loudness (BS.1770: the channels' K-weighted powers summed), in dB. */
    double stereoLoudnessDb (const juce::AudioBuffer<float>& b, int skip)
    {
        double power = 0.0;
        for (int ch = 0; ch < 2; ++ch)
            power += std::pow (10.0, loudnessDb (b.getReadPointer (ch) + skip, b.getNumSamples() - skip) / 10.0);
        return 10.0 * std::log10 (power);
    }
}

TEST_CASE ("Auto gain holds loudness steady in M/S at any Side Drive", "[chain][autogain][ms]")
{
    // Mid and Side are each the calibration programme, so each circuit sees what it was
    // calibrated on: L = M + S, R = M - S.
    const int n = (int) (2.0 * rate), skip = (int) (0.5 * rate);
    const auto mid = calibrationNoise (n, 20261110);
    const auto side = calibrationNoise (n, 20261203);

    juce::AudioBuffer<float> input (2, n);
    for (int i = 0; i < n; ++i)
    {
        input.setSample (0, i, mid[(size_t) i] + side[(size_t) i]);
        input.setSample (1, i, mid[(size_t) i] - side[(size_t) i]);
    }
    const auto inputDb = stereoLoudnessDb (input, 0);

    double worst[numModels] {}, worstCorner[numModels] {};

    auto check = [&] (dsp::ChainSettings s, bool corner)
    {
        dsp::SaturatorChain chain;
        chain.prepare (rate, block, 2);
        s.autoGain = true;
        s.stereoMode = StereoMode::midSide;

        auto signal = input;
        dsp::ChainMeters meters;
        for (int start = 0; start < n; start += block)
        {
            juce::AudioBuffer<float> view (signal.getArrayOfWritePointers(), 2, start, std::min (block, n - start));
            chain.process (view, s, false, meters);
        }

        const auto change = stereoLoudnessDb (signal, skip) - inputDb;
        auto& w = corner ? worstCorner[(int) s.model] : worst[(int) s.model];
        w = std::max (w, std::abs (change));
        INFO (params::modelNames()[(int) s.model] << " drive " << s.driveKnob << (s.slam ? " + Slam" : "") << ", Side Drive "
                                                  << s.sideDriveDb << ", bias " << s.bias << ", emphasis " << s.emphasis
                                                  << ": loudness change " << change << " dB");
        CHECK (std::abs (change) < 0.7);
    };

    for (int m = 0; m < numModels; ++m)
    {
        for (auto [knob, slam] : { std::pair { 0.0f, false }, { 3.0f, false }, { 6.0f, false },
                                   { 10.0f, false }, { 5.0f, true }, { 10.0f, true } })
            for (float sideDrive : { -12.0f, -6.0f, 0.0f, 6.0f, 12.0f })
            {
                dsp::ChainSettings s;
                s.model = static_cast<Model> (m);
                s.driveKnob = knob;
                s.slam = slam;
                s.sideDriveDb = sideDrive;
                check (s, false);
            }

        for (auto [bias, emphasis] : { std::pair { -1.0f, 1.0f }, { 1.0f, -1.0f }, { 0.5f, 0.5f } })
            for (float sideDrive : { -12.0f, 12.0f })
            {
                dsp::ChainSettings s;
                s.model = static_cast<Model> (m);
                s.driveKnob = 6.0f;
                s.bias = bias;
                s.emphasis = emphasis;
                s.sideDriveDb = sideDrive;
                check (s, false);
            }

        // The Bias/Emphasis corners at Drive 10 + Slam, where the side path runs furthest past the table.
        for (auto [bias, emphasis] : { std::pair { -1.0f, 1.0f }, { 1.0f, -1.0f }, { -1.0f, -1.0f }, { 1.0f, 1.0f } })
            for (float sideDrive : { -12.0f, 0.0f, 6.0f, 12.0f })
            {
                dsp::ChainSettings s;
                s.model = static_cast<Model> (m);
                s.driveKnob = 10.0f;
                s.slam = true;
                s.bias = bias;
                s.emphasis = emphasis;
                s.sideDriveDb = sideDrive;
                check (s, true);
            }

        WARN (params::modelNames()[m] << ": worst loudness change in M/S " << worst[m] << " dB, at the full-drive corners "
                                      << worstCorner[m] << " dB");
    }
}
