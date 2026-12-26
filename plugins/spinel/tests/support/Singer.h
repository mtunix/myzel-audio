#pragma once

#include "common/testing/PortableRandom.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace spinel::testing
{

struct Syllable
{
    double start, length;       // seconds
    int vowel;
    double pitch;               // Hz
};

/** A line of syllables, 0.18 to 0.42 s each, some joined and some with a breath between. */
inline std::vector<Syllable> makeLine (double from, double to, unsigned seed)
{
    myzel::testing::PortableRandom rng (seed);
    std::vector<Syllable> line;
    for (auto t = from; t < to - 0.5;)
    {
        const auto length = 0.18 + 0.24 * rng.uniformFloat (0.0f, 1.0f);
        line.push_back ({ t, length, static_cast<int> (rng.uniformFloat (0.0f, 4.99f)), 140.0 + 90.0 * rng.uniformFloat (0.0f, 1.0f) });
        t += length + (rng.uniformFloat (0.0f, 1.0f) < 0.4f ? 0.12 + 0.2 * rng.uniformFloat (0.0f, 1.0f) : 0.03);
    }
    return line;
}

/** Sings it: a pulse train through three resonances per vowel, each syllable begun with a puff of noise. */
inline std::vector<float> sing (const std::vector<Syllable>& line, double seconds, double rate, float gain = 0.5f)
{
    static constexpr double formants[5][3] { { 730, 1090, 2440 }, { 270, 2290, 3010 }, { 300, 870, 2240 }, { 530, 1840, 2480 }, { 570, 840, 2410 } };
    const auto pi = std::acos (-1.0);
    std::vector<float> out (static_cast<std::size_t> (seconds * rate), 0.0f);
    myzel::testing::PortableRandom rng (77);
    for (const auto& s : line)
    {
        double y[3][2] {}, phase = 0.0;
        const auto begin = static_cast<long> (std::lround (s.start * rate)), count = static_cast<long> (s.length * rate);
        for (long i = 0; i < count && begin + i < static_cast<long> (out.size()); ++i)
        {
            const auto t = static_cast<double> (i) / rate, left = s.length - t;
            const auto pitch = s.pitch * (1.0 + 0.01 * std::sin (2.0 * pi * 5.0 * t));
            phase += pitch / rate;
            auto x = 0.0;
            if (phase >= 1.0)
            {
                phase -= 1.0;
                x = 1.0;
            }
            x += (t < 0.03 ? 0.15 : 0.002) * rng.uniformFloat (-1.0f, 1.0f);
            auto sum = 0.0;
            for (int f = 0; f < 3; ++f)
            {
                const auto r = std::exp (-pi * 90.0 / rate), w = 2.0 * pi * formants[s.vowel][f] / rate;
                const auto v = x + 2.0 * r * std::cos (w) * y[f][0] - r * r * y[f][1];
                y[f][1] = y[f][0];
                y[f][0] = v;
                sum += v * std::sin (w) / (f + 1.0);
            }
            const auto shape = std::min ({ 1.0, t / 0.012, left / 0.03 });
            if (begin + i >= 0)
                out[static_cast<std::size_t> (begin + i)] += static_cast<float> (gain * 0.25 * shape * sum);
        }
    }
    return out;
}

/** The same line sung less tightly: each syllable late (or early) by a wandering amount up to `most` seconds. */
inline std::vector<Syllable> loosen (std::vector<Syllable> line, double most, unsigned seed)
{
    myzel::testing::PortableRandom rng (seed);
    auto late = 0.0;
    for (std::size_t i = 0; i < line.size(); ++i)
    {
        late = std::clamp (0.5 * late + 0.8 * most * rng.uniformFloat (-1.0f, 1.0f), -most, most);
        line[i].start += late;
        if (i > 0)
            line[i].start = std::max (line[i].start, line[i - 1].start + line[i - 1].length + 0.01);
    }
    return line;
}

} // namespace spinel::testing
