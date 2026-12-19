#pragma once

// Test signals and corpus access for the pitch-side analysis (src/dsp/analysis/NOTES.md, Measured,
// Tests, Gates). Header-only: AgateTests_analysis and AgateMeasure both include it.

#include "common/testing/PortableRandom.h"
#include "dsp/analysis/AudioFile.h"

#include <juce_core/juce_core.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

namespace agate::analysis::kit
{

enum class ToneKind { harmonic, vibrato, noise, weakFundamental, stretched };

inline const char* toneName (ToneKind k)
{
    switch (k)
    {
        case ToneKind::harmonic: return "harmonic";
        case ToneKind::vibrato: return "vibrato";
        case ToneKind::noise: return "noise";
        case ToneKind::weakFundamental: return "weak fundamental";
        case ToneKind::stretched: return "stretched";
    }
    return "";
}

/**
    The fine-tune gate's tones (NOTES.md, Measured): 2 s, 10 ms attack, decay exp (−t / 3), partial k at
    1/k up to 0.45 fs with random phases; vibrato ±30 cents at 5.5 Hz; white noise at −20 dB re the
    tone; a weak fundamental at −20 dB; stretched partials with B = 4·10⁻⁴.
*/
inline std::vector<float> tone (ToneKind kind, double f0, double fs, myzel::testing::PortableRandom& rng)
{
    const auto n = (std::size_t) (2.0 * fs);
    std::vector<double> x (n, 0.0);
    const auto b = kind == ToneKind::stretched ? 4e-4 : 0.0;
    const auto depth = f0 * (std::pow (2.0, 30.0 / 1200.0) - 1.0) / 5.5;
    for (int k = 1; k < 40; ++k)
    {
        const auto stretch = std::sqrt (1.0 + b * k * k);
        const auto fk = k * f0 * stretch;
        if (fk > 0.45 * fs)
            break;
        const auto a = (kind == ToneKind::weakFundamental && k == 1) ? 0.1 : 1.0 / k;
        const auto phase = rng.uniform (0.0, 2.0 * std::numbers::pi);
        for (std::size_t i = 0; i < n; ++i)
        {
            const auto t = (double) i / fs;
            auto ph = 2.0 * std::numbers::pi * f0 * t;
            if (kind == ToneKind::vibrato)
                ph += depth * std::sin (2.0 * std::numbers::pi * 5.5 * t);
            x[i] += a * std::sin (ph * k * stretch + phase);
        }
    }
    double energy = 0.0;
    for (std::size_t i = 0; i < n; ++i)
    {
        const auto t = (double) i / fs;
        x[i] *= std::min (1.0, t / 0.01) * std::exp (-t / 3.0);
        energy += x[i] * x[i];
    }
    if (kind == ToneKind::noise)
    {
        const auto rms = std::sqrt (energy / (double) n);
        for (auto& v : x)
            v += rng.gaussian() * rms * 0.1;
    }
    // Peak at −1 dBFS, as a recorded sample would sit.
    double peak = 0.0;
    for (auto v : x)
        peak = std::max (peak, std::abs (v));
    std::vector<float> out (n);
    for (std::size_t i = 0; i < n; ++i)
        out[i] = (float) (x[i] / peak * 0.89);
    return out;
}

/**
    Crop's click measure (NOTES.md, Crop and fades): the cropped region between silences, the
    second-difference energy in 1 ms windows centred within 1 ms of each end, over the 99th
    percentile of the same windows inside the body (the fades and 5 ms beside them left out).
*/
struct CropSteps
{
    double start = std::numeric_limits<double>::quiet_NaN();
    double end = std::numeric_limits<double>::quiet_NaN();
};

inline CropSteps cropStepRatio (const std::vector<std::vector<float>>& cropped, double fs)
{
    if (cropped.empty() || cropped[0].size() < 8)
        return {};
    const auto n = cropped[0].size();
    const auto w = std::max<std::size_t> (2, (std::size_t) (0.001 * fs));
    const auto guard = (std::size_t) (0.005 * fs);
    const auto pad = w + guard;
    std::vector<double> m (n + 2 * pad, 0.0);
    for (const auto& ch : cropped)
        for (std::size_t i = 0; i < n; ++i)
            m[pad + i] += ch[i] / (double) cropped.size();
    std::vector<double> d2 (m.size() - 2);
    for (std::size_t i = 0; i < d2.size(); ++i)
    {
        const auto d = m[i + 2] - 2.0 * m[i + 1] + m[i];
        d2[i] = d * d;
    }
    // e[k]: the window d2[k, k + w), centred near sample k + 1 + w/2 of m.
    std::vector<double> e (d2.size() - w + 1, 0.0);
    double acc = 0.0;
    for (std::size_t i = 0; i < d2.size(); ++i)
    {
        acc += d2[i];
        if (i >= w)
            acc -= d2[i - w];
        if (i + 1 >= w)
            e[i + 1 - w] = acc;
    }
    auto windowAt = [&] (std::size_t centre) { return centre >= 1 + w / 2 ? std::min (centre - 1 - w / 2, e.size() - 1) : 0; };
    auto seamAt = [&] (std::size_t boundary)
    {
        double seam = 0.0;
        for (auto c = boundary - std::min (boundary, w); c <= boundary + w; ++c)
            seam = std::max (seam, e[windowAt (c)]);
        return seam;
    };
    std::vector<double> body;
    const auto fade = (std::size_t) std::nearbyint (0.001 * fs);
    for (auto c = pad + fade + guard + w; c + fade + guard + w < pad + n; ++c)
        body.push_back (e[windowAt (c)]);
    if (body.empty())
        return {};
    std::sort (body.begin(), body.end());
    const auto rank = 0.99 * (double) (body.size() - 1);
    const auto lo = (std::size_t) rank;
    const auto p99 = body[lo] + (rank - (double) lo) * (body[std::min (lo + 1, body.size() - 1)] - body[lo]);
    const auto floor = std::max (p99, 1e-30);
    return { seamAt (pad) / floor, seamAt (pad + n) / floor };
}

/** plugins/agate/tests (the committed excerpts are in corpus/). */
inline juce::File testDataDir() { return juce::File (AGATE_TEST_DATA_DIR); }

inline std::optional<Audio> loadFile (const juce::File& file)
{
    FileInfo info;
    juce::String why;
    return readAudio (file, 0, -1, info, why);
}

inline std::optional<Audio> loadExcerpt (const juce::String& name)
{
    return loadFile (testDataDir().getChildFile ("corpus").getChildFile (name + ".flac"));
}

/** A manifest TSV as rows of column → value. */
inline std::vector<std::map<std::string, std::string>> readTsv (const juce::File& file)
{
    std::vector<std::map<std::string, std::string>> rows;
    juce::StringArray lines;
    lines.addLines (file.loadFileAsString());
    if (lines.isEmpty())
        return rows;
    juce::StringArray header;
    header.addTokens (lines[0], "\t", "");
    for (int i = 1; i < lines.size(); ++i)
    {
        if (lines[i].trim().isEmpty())
            continue;
        juce::StringArray cells;
        cells.addTokens (lines[i], "\t", "");
        std::map<std::string, std::string> row;
        for (int c = 0; c < header.size(); ++c)
            row[header[c].toStdString()] = cells[c].toStdString();
        rows.push_back (std::move (row));
    }
    return rows;
}

} // namespace agate::analysis::kit
