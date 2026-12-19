// Gate 8 through the engine (PLAN.md, Gates 8; src/dsp/flex/NOTES.md, Gates and Measures), with
// Gate 4's Speed-jump row: Flex voices of both types rendered by the real engine, measured with the
// study's measures ported from `.cache/agate/flex/study/metrics.py` (TLSD, the onset detector and
// its timing), on the synthetic kit, bursts and tones generated here and the committed `egmd-*` and
// `vsco-*` excerpts. Synthetic material at a 48 kHz host; 8a's excerpts at their own 44.1 kHz (file
// rate = host rate), 8c's at 48 kHz against the plain voice's render. 8e, the cost, is flexCost:
// pinned with --cpu, void above a load average of 2.

#include "support/EngineRig.h"
#include "support/MeasureKit.h"

#include "dsp/flex/Flex.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <optional>
#include <random>

#if defined(__linux__)
    #include <pthread.h>
    #include <sched.h>
#endif

namespace agate::measure
{

namespace
{
    constexpr const char* gate = "flex";
    constexpr double hostRate = 48000.0, referenceHz = 4.7e9;
    constexpr int rootNote = 60;
    constexpr auto infinity = std::numeric_limits<double>::infinity();

    using engine::FlexType;
    using myzel::testing::gates::atMost;

    const char* typeName (FlexType t) { return t == FlexType::rhythmic ? "Rhythmic" : "Tonal"; }

    //==========================================================================
    // Material (the study's prep.py: synth_kit, bursts, harmonic), dual mono at 48 kHz.

    struct Input
    {
        std::string name;
        juce::AudioBuffer<float> audio;
        double rate = hostRate;
        bool tonal = false, dualMono = false;
        std::vector<double> onsets;     // seconds, exact; empty when none is known
    };

    juce::AudioBuffer<float> dualMono (const std::vector<double>& x, double scale)
    {
        juce::AudioBuffer<float> b (2, (int) x.size());
        for (int c = 0; c < 2; ++c)
            for (size_t i = 0; i < x.size(); ++i)
                b.setSample (c, (int) i, (float) (x[i] * scale));
        return b;
    }

    Input synthKit()
    {
        std::mt19937 rng (1);
        std::normal_distribution<double> normal;
        const auto sr = hostRate;
        const double beat = 0.5;
        const auto n = (int) (sr * (8 * beat + 0.5));
        std::vector<double> x ((size_t) n, 0.0);
        std::vector<double> onsets;

        auto kick = [&] (int m, int at)
        {
            double phase = 0.0;
            for (int i = 0; i < m; ++i)
            {
                const auto t = i / sr;
                phase += 2.0 * std::numbers::pi * (50.0 + 90.0 * std::exp (-t / 0.03)) / sr;
                x[(size_t) (at + i)] += 0.9 * std::sin (phase) * std::exp (-t / 0.18) + 0.3 * normal (rng) * std::exp (-t / 0.004);
            }
        };
        auto snare = [&] (int m, int at)
        {
            for (int i = 0; i < m; ++i)
            {
                const auto t = i / sr;
                x[(size_t) (at + i)] += 0.5 * std::sin (2.0 * std::numbers::pi * 190.0 * t) * std::exp (-t / 0.06) + 0.45 * normal (rng) * std::exp (-t / 0.09);
            }
        };
        auto hat = [&] (int m, int at)
        {
            double last = 0.0;
            for (int i = 0; i < m; ++i)
            {
                const auto w = normal (rng);
                x[(size_t) (at + i)] += 0.25 * (w - last) * std::exp (-(i / sr) / 0.025);
                last = w;
            }
        };

        for (int b = 0; b < 8; ++b)
        {
            const auto t0 = b * beat;
            std::vector<std::pair<double, int>> hits { { t0, 2 }, { t0 + 0.5 * beat + 0.04, 2 }, { t0, b % 2 == 0 ? 0 : 1 } };
            if (b % 4 == 3)
                hits.push_back ({ t0 + 0.75 * beat, 0 });
            for (const auto& [t, kind] : hits)
            {
                const auto i = (int) std::lround (t * sr);
                const auto m = std::min (n - i, (int) (0.6 * sr));
                if (kind == 0)
                    kick (m, i);
                else if (kind == 1)
                    snare (m, i);
                else
                    hat (m, i);
                onsets.push_back (i / sr);
            }
        }
        std::sort (onsets.begin(), onsets.end());
        onsets.erase (std::unique (onsets.begin(), onsets.end()), onsets.end());

        double peak = 0.0;
        for (const auto v : x)
            peak = std::max (peak, std::abs (v));
        return { "kit", dualMono (x, 0.5 / peak), hostRate, false, true, onsets };
    }

    Input bursts()
    {
        std::mt19937 rng (7);
        std::normal_distribution<double> normal;
        const auto n = (int) (3.0 * hostRate);
        std::vector<double> x ((size_t) n, 0.0);
        std::vector<double> onsets;
        for (int k = 0; k < 12; ++k)
        {
            const auto i = (int) (k * 0.25 * hostRate);
            for (int j = 0; j < (int) (0.12 * hostRate); ++j)
                x[(size_t) (i + j)] += 0.5 * normal (rng) * std::exp (-(j / hostRate) / 0.02);
            onsets.push_back (i / hostRate);
        }
        return { "bursts", dualMono (x, 1.0), hostRate, false, true, onsets };
    }

    Input harmonic (const std::string& name, double f0, double vibCents)
    {
        const auto n = (int) (4.0 * hostRate);
        std::vector<double> x ((size_t) n, 0.0);
        double phase = 0.0;
        int top = 1;
        while ((top + 1) * f0 * std::exp2 (std::abs (vibCents) / 1200.0) <= 0.45 * hostRate / 2.0 && top + 1 < 30)
            ++top;
        double peak = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const auto t = i / hostRate;
            phase += 2.0 * std::numbers::pi * f0 * std::exp2 (vibCents / 1200.0 * std::sin (2.0 * std::numbers::pi * 5.5 * t)) / hostRate;
            for (int k = 1; k <= top; ++k)
                x[(size_t) i] += std::sin (k * phase + 0.7 * k * k) / k;
            peak = std::max (peak, std::abs (x[(size_t) i]));
        }
        const auto last = (n - 1) / hostRate;
        for (int i = 0; i < n; ++i)
            x[(size_t) i] *= std::min (1.0, std::min ((i / hostRate) / 0.01, (last - i / hostRate) / 0.01)) * 0.4 / peak;
        return { name, dualMono (x, 1.0), hostRate, true, true, {} };
    }

    std::optional<Input> excerpt (const std::string& corpus, const std::string& name, bool tonal)
    {
        const auto file = juce::File (corpus).getChildFile (juce::String (name) + ".flac");
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        if (reader == nullptr)
            return std::nullopt;
        Input in;
        in.name = name;
        in.rate = reader->sampleRate;
        in.tonal = tonal;
        in.audio.setSize ((int) std::min<unsigned int> (reader->numChannels, 2), (int) reader->lengthInSamples);
        reader->read (&in.audio, 0, in.audio.getNumSamples(), 0, true, true);
        return in;
    }

    const std::vector<std::string> egmd { "egmd-1_funk-groove1_138_beat_4-4_53-eda000", "egmd-11_rock_100_beat_4-4_56-dea9cc",
                                          "egmd-117_rock_95_beat_4-4_8-36a6e8" };
    const std::vector<std::string> vsco { "vsco-LLVln_ArcoVib_G4_f", "vsco-PSBassoon_A#1_v2_1", "vsco-Sum_SHTrumpet_sus_C3_v1_rr1",
                                          "vsco-Sum_SHTrumpet_sus_C3_v3_rr1", "vsco-UR1_C3_f_RR2", "vsco-ViolaEns_susvib_B2_v2_1" };

    //==========================================================================
    // Rendering: one held note through the real engine.

    struct Take
    {
        std::vector<double> mono;           // (L + R) / 2
        long lrDiffer = 0;                  // samples where L ≠ R
        std::int64_t frames = 0;
    };

    engine::FlexSettings flexOf (FlexType type, double speed)
    {
        engine::FlexSettings f;
        f.enabled = true;
        f.type = type;
        f.speed = (float) speed;
        return f;
    }

    // --dump DIR: every render and every input as a 32-bit float WAV, to check a row by hand or listen to it.
    std::string dumpTo;

    void dump (const std::string& name, const juce::AudioBuffer<float>& audio, double rate)
    {
        if (dumpTo.empty())
            return;
        const auto file = juce::File (dumpTo).getChildFile (juce::String (name).replaceCharacters ("/ #", "__s") + ".wav");
        file.deleteFile();
        std::unique_ptr<juce::OutputStream> stream (file.createOutputStream().release());
        juce::WavAudioFormat wav;
        const auto options = juce::AudioFormatWriterOptions {}
                                 .withSampleRate (rate)
                                 .withNumChannels (audio.getNumChannels())
                                 .withBitsPerSample (32)
                                 .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
        if (auto writer = wav.createWriterFor (stream, options))
            writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
    }

    std::string labelOf (const Input& in, const std::optional<engine::FlexSettings>& flex, int semitones)
    {
        if (! flex)
            return kit::format ("%s plain %+d st", in.name.c_str(), semitones);
        return kit::format ("%s %s Speed %g %+d st", in.name.c_str(), flex->type == FlexType::rhythmic ? "Rhythmic" : "Tonal", (double) flex->speed, semitones);
    }

    Take render (const Input& in, double rate, std::optional<engine::FlexSettings> flex, int semitones, std::int64_t frames)
    {
        MemoryFiles files;
        const auto path = files.add ("in", in.audio, in.rate);
        RigSetup setup;
        setup.hostRate = rate;
        setup.readers = files.source();
        EngineRig rig (setup);

        auto instrument = bareInstrument();
        instrument.samples.push_back (sampleOf ("s00000001", path));
        auto zone = wholeZone ("z00000001", "s00000001", rootNote);
        zone.flex = flex;
        instrument.groups[0].zones.push_back (zone);
        if (! rig.load (instrument))
            return {};

        const auto r = rig.render ({ events::on (0, rootNote + semitones) }, frames);
        Take t;
        t.frames = frames;
        t.mono.resize ((size_t) frames);
        for (std::int64_t i = 0; i < frames; ++i)
        {
            const auto l = r.main (0)[(size_t) i], rr = r.main (1)[(size_t) i];
            t.mono[(size_t) i] = 0.5 * ((double) l + (double) rr);
            t.lrDiffer += juce::exactlyEqual (l, rr) ? 0 : 1;
        }

        if (! dumpTo.empty())
        {
            juce::AudioBuffer<float> out (2, (int) frames);
            for (int ch = 0; ch < 2; ++ch)
                std::copy_n (r.main (ch).data(), frames, out.getWritePointer (ch));
            dump (labelOf (in, flex, semitones) + (juce::exactlyEqual (rate, hostRate) ? "" : " at " + kit::rateName (rate) + " host"), out, rate);
        }
        return t;
    }

    /** For listening: a held note whose Speed jumps from ½× to 2× (the mod wheel on Flex speed) at 2 s and back at 4 s. */
    void dumpSpeedJumps (const Input& in, FlexType type)
    {
        MemoryFiles files;
        const auto path = files.add ("in", in.audio, in.rate);
        RigSetup setup;
        setup.readers = files.source();
        EngineRig rig (setup);
        auto instrument = bareInstrument();
        instrument.samples.push_back (sampleOf ("s00000001", path));
        auto zone = wholeZone ("z00000001", "s00000001", rootNote);
        zone.flex = flexOf (type, 0.5);
        zone.loop.mode = engine::LoopMode::forward;
        instrument.groups[0].zones.push_back (zone);
        engine::MatrixSlot wheel;
        wheel.source.source = engine::ModSource::modWheel;
        wheel.target = engine::ModTarget::flexSpeed;
        wheel.amount = 2.0f;
        instrument.matrix.push_back (wheel);
        if (! rig.load (instrument))
            return;
        const auto frames = (std::int64_t) (7.0 * hostRate);
        const auto r = rig.render ({ events::cc (0, 1, 0), events::on (0, rootNote), events::cc ((std::int64_t) (2.0 * hostRate), 1, 127),
                                     events::cc ((std::int64_t) (4.0 * hostRate), 1, 0) },
                                   frames);
        juce::AudioBuffer<float> out (2, (int) frames);
        for (int ch = 0; ch < 2; ++ch)
            std::copy_n (r.main (ch).data(), frames, out.getWritePointer (ch));
        dump (kit::format ("%s %s Speed jumps 0.5 2 0.5", in.name.c_str(), typeName (type)), out, hostRate);
    }

    std::vector<double> monoOf (const juce::AudioBuffer<float>& b)
    {
        std::vector<double> m ((size_t) b.getNumSamples(), 0.0);
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = 0; i < b.getNumSamples(); ++i)
                m[(size_t) i] += (double) b.getSample (c, i) / b.getNumChannels();
        return m;
    }

    //==========================================================================
    // TLSD (metrics.py, tlsd), at Speed 1 and pitch 0: output frame t against input frame t.

    struct Tlsd
    {
        double mean = std::numeric_limits<double>::quiet_NaN(), offset = 0.0;
    };

    std::vector<double> bandEdges (double lo, double hi, double perOctave, int nfft, double rate)
    {
        const auto df = rate / nfft;
        std::vector<double> edges { lo };
        while (edges.back() < hi)
            edges.push_back (std::min (std::max (edges.back() * std::exp2 (1.0 / perOctave), edges.back() + 3.0 * df), hi));
        return edges;
    }

    /** Band powers of the Hann frame of x centred on c (zeros outside x). */
    void bandPowers (const std::vector<double>& x, std::int64_t c, int order, const std::vector<double>& edges, double rate, std::vector<double>& out,
                     juce::dsp::FFT& fft, std::vector<float>& buffer)
    {
        const auto n = 1 << order;
        std::fill (buffer.begin(), buffer.end(), 0.0f);
        for (int i = 0; i < n; ++i)
        {
            const auto k = c - n / 2 + i;
            if (k >= 0 && k < (std::int64_t) x.size())
                buffer[(size_t) i] = (float) (x[(size_t) k] * (0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * i / n)));
        }
        fft.performFrequencyOnlyForwardTransform (buffer.data(), true);

        out.assign (edges.size() - 1, 0.0);
        for (int bin = 0; bin <= n / 2; ++bin)
        {
            const auto f = bin * rate / n;
            const auto it = std::upper_bound (edges.begin(), edges.end(), f);
            const auto b = (int) (it - edges.begin()) - 1;
            if (b >= 0 && b < (int) out.size())
                out[(size_t) b] += (double) buffer[(size_t) bin] * (double) buffer[(size_t) bin];
        }
    }

    Tlsd tlsd (const std::vector<double>& a, const std::vector<double>& b, double rate, double perOctave, int order, int hop)
    {
        const auto n = 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<float> buffer ((size_t) (2 * n));
        const auto edges = bandEdges (50.0, 16000.0, perOctave, n, rate);

        std::vector<std::vector<double>> dIn, dOut;
        std::vector<double> total, pIn, pOut;
        for (std::int64_t c = n / 2; c < (std::int64_t) b.size() - n / 2 && c < (std::int64_t) a.size() - n / 2; c += hop)
        {
            bandPowers (a, c, order, edges, rate, pIn, fft, buffer);
            bandPowers (b, c, order, edges, rate, pOut, fft, buffer);
            const auto floor = *std::max_element (pIn.begin(), pIn.end()) * 1.0e-6;
            std::vector<double> i1, o1;
            double sum = 0.0;
            for (size_t k = 0; k < pIn.size(); ++k)
            {
                i1.push_back (10.0 * std::log10 (std::max (pIn[k], floor) + 1.0e-300));
                o1.push_back (10.0 * std::log10 (std::max (pOut[k], floor) + 1.0e-300));
                sum += pIn[k];
            }
            dIn.push_back (i1);
            dOut.push_back (o1);
            total.push_back (10.0 * std::log10 (sum + 1.0e-30));
        }
        if (total.empty())
            return {};

        // Frames 50 dB under the loudest are skipped; the level offset comes out before the distance (NOTES.md, Measures).
        const auto loudest = *std::max_element (total.begin(), total.end());
        double offset = 0.0;
        long count = 0;
        for (size_t f = 0; f < total.size(); ++f)
            if (total[f] > loudest - 50.0)
                for (size_t k = 0; k < dIn[f].size(); ++k, ++count)
                    offset += dOut[f][k] - dIn[f][k];
        offset /= (double) std::max (1L, count);

        double sum = 0.0;
        long frames = 0;
        for (size_t f = 0; f < total.size(); ++f)
            if (total[f] > loudest - 50.0)
            {
                double s = 0.0;
                for (size_t k = 0; k < dIn[f].size(); ++k)
                {
                    const auto d = dOut[f][k] - dIn[f][k] - offset;
                    s += d * d;
                }
                sum += std::sqrt (s / (double) dIn[f].size());
                ++frames;
            }
        return { sum / (double) frames, offset };
    }

    double snrDb (const std::vector<double>& a, const std::vector<double>& b, std::int64_t n)
    {
        double s = 0.0, e = 0.0;
        for (std::int64_t i = 0; i < n; ++i)
        {
            s += a[(size_t) i] * a[(size_t) i];
            const auto d = a[(size_t) i] - b[(size_t) i];
            e += d * d;
        }
        return 10.0 * std::log10 (s / std::max (e, 1.0e-30));
    }

    //==========================================================================
    // The onset detector (metrics.py, onsets and onset_timing; NOTES.md, Measures).

    struct Onset
    {
        double time = 0.0, peak = 0.0;
    };

    /** A centred moving average of width n, as numpy's convolve (…, mode="same") with ones(n) / n. */
    std::vector<double> movingMean (const std::vector<double>& x, int n)
    {
        std::vector<double> prefix (x.size() + 1, 0.0);
        for (size_t i = 0; i < x.size(); ++i)
            prefix[i + 1] = prefix[i] + x[i];
        std::vector<double> out (x.size());
        const auto before = n / 2, after = n - 1 - n / 2;
        for (std::int64_t i = 0; i < (std::int64_t) x.size(); ++i)
        {
            const auto lo = std::max<std::int64_t> (0, i - before), hi = std::min<std::int64_t> ((std::int64_t) x.size(), i + after + 1);
            out[(size_t) i] = (prefix[(size_t) hi] - prefix[(size_t) lo]) / n;
        }
        return out;
    }

    /** The 2nd-order Butterworth high-pass at 150 Hz forward and backward (zero phase); the signal carries silence at both ends. */
    std::vector<double> highPass (std::vector<double> x, double rate)
    {
        const auto k = std::tan (std::numbers::pi * 150.0 / rate);
        const auto norm = 1.0 / (1.0 + std::numbers::sqrt2 * k + k * k);
        const auto b0 = norm, b1 = -2.0 * norm, b2 = norm;
        const auto a1 = 2.0 * (k * k - 1.0) * norm, a2 = (1.0 - std::numbers::sqrt2 * k + k * k) * norm;
        auto pass = [&] (auto begin, auto end)
        {
            double z1 = 0.0, z2 = 0.0;
            for (auto it = begin; it != end; ++it)
            {
                const auto in = *it;
                const auto y = b0 * in + z1;
                z1 = b1 * in - a1 * y + z2;
                z2 = b2 * in - a2 * y;
                *it = y;
            }
        };
        pass (x.begin(), x.end());
        pass (x.rbegin(), x.rend());
        return x;
    }

    /** scipy's find_peaks (d, height, distance): local maxima (a plateau's middle), at least `height`, the higher kept within `distance`. */
    std::vector<int> findPeaks (const std::vector<double>& d, double height, int distance)
    {
        std::vector<int> peaks;
        for (int i = 1; i + 1 < (int) d.size(); ++i)
        {
            if (! (d[(size_t) i - 1] < d[(size_t) i]))
                continue;
            auto j = i;
            while (j + 1 < (int) d.size() && juce::exactlyEqual (d[(size_t) j + 1], d[(size_t) i]))
                ++j;
            if (j + 1 < (int) d.size() && d[(size_t) j + 1] < d[(size_t) i] && d[(size_t) i] >= height)
                peaks.push_back ((i + j) / 2);
            i = j;
        }

        std::vector<int> order (peaks.size());
        for (size_t i = 0; i < order.size(); ++i)
            order[i] = (int) i;
        std::stable_sort (order.begin(), order.end(), [&] (int a, int b) { return d[(size_t) peaks[(size_t) a]] > d[(size_t) peaks[(size_t) b]]; });
        std::vector<bool> keep (peaks.size(), true);
        for (const auto i : order)
        {
            if (! keep[(size_t) i])
                continue;
            for (size_t k = 0; k < peaks.size(); ++k)
                if ((int) k != i && keep[k] && std::abs (peaks[k] - peaks[(size_t) i]) < distance)
                    keep[k] = false;
        }
        std::vector<int> out;
        for (size_t i = 0; i < peaks.size(); ++i)
            if (keep[i])
                out.push_back (peaks[i]);
        return out;
    }

    std::vector<Onset> detectOnsets (const std::vector<double>& signal, double rate, double minGapMs)
    {
        const auto lead = (std::int64_t) (0.05 * rate);
        std::vector<double> m ((size_t) lead, 0.0);
        m.insert (m.end(), signal.begin(), signal.end());
        m.resize (m.size() + (size_t) lead, 0.0);

        auto h = highPass (m, rate);
        for (auto& v : h)
            v *= v;
        auto env = movingMean (h, std::max (1, (int) (1.0e-3 * rate)));
        for (auto& v : env)
            v = std::sqrt (std::max (v, 0.0));

        auto squared = env;
        for (auto& v : squared)
            v *= v;
        auto env10 = movingMean (squared, (int) (0.01 * rate));
        std::vector<double> lg (env10.size());
        double top = -1.0e300;
        for (size_t i = 0; i < lg.size(); ++i)
        {
            lg[i] = 20.0 * std::log10 (std::sqrt (std::max (env10[i], 0.0)) + 1.0e-9);
            top = std::max (top, lg[i]);
        }
        for (auto& v : lg)
            v = std::max (v, top - 50.0);

        const auto step = (int) std::lround (rate / 1000.0);
        std::vector<double> d;
        for (size_t i = (size_t) step; i < lg.size(); i += (size_t) step)
            d.push_back (std::max (0.0, lg[i] - lg[i - (size_t) step]));

        const auto peaks = findPeaks (d, 1.0, std::max (1, (int) minGapMs));
        const auto gmax = *std::max_element (env.begin(), env.end());
        std::vector<Onset> out;
        for (const auto p : peaks)
        {
            const auto i0 = (std::int64_t) p * step;
            const auto segEnd = std::min<std::int64_t> ((std::int64_t) env.size(), i0 + (std::int64_t) (0.04 * rate));
            if (segEnd <= i0)
                continue;
            const auto j = (std::int64_t) (std::max_element (env.begin() + i0, env.begin() + segEnd) - env.begin());
            const auto peak = env[(size_t) j];
            if (20.0 * std::log10 (peak / gmax + 1.0e-12) < -30.0)
                continue;
            const auto lo = std::max<std::int64_t> (0, std::min (i0 - (std::int64_t) (0.02 * rate), j - (std::int64_t) (0.04 * rate)));
            std::int64_t first = -1;
            for (auto k = lo; k <= j; ++k)
                if (env[(size_t) k] >= 0.5 * peak)
                {
                    first = k - lo;
                    break;
                }
            if (first <= 0)
                continue;
            const auto k = lo + first - 1;
            const auto t = (double) k + (0.5 * peak - env[(size_t) k]) / std::max (env[(size_t) k + 1] - env[(size_t) k], 1.0e-12);
            out.push_back ({ (t - (double) lead) / rate, peak });
        }

        std::vector<Onset> merged;
        for (const auto& o : out)
        {
            if (! merged.empty() && std::abs (o.time - merged.back().time) < 0.02)
            {
                if (o.peak > merged.back().peak)
                    merged.back() = o;
                continue;
            }
            merged.push_back (o);
        }
        return merged;
    }

    struct Timing
    {
        int references = 0, found = 0, within5 = 0;
        double worst = 0.0;                 // the largest |error| of a matched onset, ms

        double fraction() const { return references > 0 ? (double) within5 / references : 0.0; }
        /** Every reference found and its error: +inf when one is missed. */
        double worstOrMissed() const { return found < references ? infinity : worst; }
    };

    Timing timing (const std::vector<double>& references, const std::vector<double>& output, double rate, double speed)
    {
        const auto detected = detectOnsets (output, rate, 60.0 / std::max (speed, 1.0));
        Timing t;
        for (const auto r : references)
        {
            ++t.references;
            const auto expected = r / speed;
            double best = infinity;
            for (const auto& d : detected)
                if (std::abs (d.time - expected) < std::abs (best))
                    best = d.time - expected;
            if (std::abs (best) < 0.03)
            {
                ++t.found;
                t.worst = std::max (t.worst, std::abs (best) * 1.0e3);
                if (std::abs (best) * 1.0e3 <= 5.0)
                    ++t.within5;
            }
        }
        return t;
    }

    /** E-GMD's strong, isolated references: within 12 dB of the loudest detected onset, no other within 80 ms. */
    std::vector<double> strongReferences (const std::vector<Onset>& all)
    {
        double loudest = 0.0;
        for (const auto& o : all)
            loudest = std::max (loudest, o.peak);
        std::vector<double> out;
        for (size_t i = 0; i < all.size(); ++i)
        {
            const auto clear = (i == 0 || all[i].time - all[i - 1].time >= 0.08) && (i + 1 == all.size() || all[i + 1].time - all[i].time >= 0.08);
            if (clear && all[i].peak >= loudest * std::pow (10.0, -12.0 / 20.0))
                out.push_back (all[i].time);
        }
        return out;
    }

    std::vector<double> timesOf (const std::vector<Onset>& o)
    {
        std::vector<double> t;
        for (const auto& x : o)
            t.push_back (x.time);
        return t;
    }

    std::int64_t lengthAt (const Input& in, double speed) { return (std::int64_t) ((double) in.audio.getNumSamples() * hostRate / in.rate / speed) + 24000; }

    //==========================================================================
    std::vector<Row> transparencyRows (const Input& in, FlexType type)
    {
        const auto group = kit::format ("8a transparency, %s", typeName (type));
        const auto frames = (std::int64_t) in.audio.getNumSamples();
        const auto take = render (in, in.rate, flexOf (type, 1.0), 0, frames);
        if (take.frames == 0)
            return { kit::gated (gate, group, in.name + ": load", 1.0, 0.0, 0.0, 0.0, "") };

        const auto input = monoOf (in.audio);
        std::vector<Row> rows;
        const auto t = tlsd (input, take.mono, in.rate, 6.0, 11, (int) std::lround (480.0 * in.rate / hostRate));
        const auto limit = type == FlexType::rhythmic ? 0.8 : 0.2;
        rows.push_back (atMost (gate, group, in.name + ": TLSD", t.mean, limit, "dB", kit::format ("level offset %+.3f dB", t.offset)));
        if (in.tonal)
        {
            const auto fine = tlsd (input, take.mono, in.rate, 24.0, 13, (int) std::lround (1920.0 * in.rate / hostRate));
            if (type == FlexType::tonal)
                rows.push_back (atMost (gate, group, in.name + ": fine TLSD", fine.mean, 0.4, "dB"));
            else
                rows.push_back (kit::reported (gate, group, in.name + ": fine TLSD", fine.mean, "dB"));
        }
        const auto snr = snrDb (input, take.mono, std::min<std::int64_t> (frames, (std::int64_t) (3.0 * in.rate)));
        rows.push_back (kit::gated (gate, group, in.name + ": SNR at lag 0", snr, 50.0, 50.0, infinity, "dB"));
        if (in.dualMono)
            rows.push_back (kit::gated (gate, group, in.name + ": dual mono, L - R", (double) take.lrDiffer, 0.0, 0.0, 0.0, "samples"));
        return rows;
    }

    std::vector<Row> truthRows (const Input& in, FlexType type)
    {
        std::vector<Row> rows;
        const auto group = kit::format ("8b onsets, truth, %s", typeName (type));
        for (const auto speed : { 0.75, 1.0, 1.25, 1.5 })
        {
            const auto t = timing (in.onsets, render (in, hostRate, flexOf (type, speed), 0, lengthAt (in, speed)).mono, hostRate, speed);
            rows.push_back (atMost (gate, group, kit::format ("%s, Speed %g", in.name.c_str(), speed), t.worstOrMissed(), 5.0, "ms",
                                         kit::format ("%d of %d found", t.found, t.references)));
        }
        for (const auto st : { -12, -7, 7, 12 })
        {
            const auto t = timing (in.onsets, render (in, hostRate, flexOf (type, 1.0), st, lengthAt (in, 1.0)).mono, hostRate, 1.0);
            const auto item = kit::format ("%s, %+d st", in.name.c_str(), st);
            const auto note = kit::format ("%d of %d found", t.found, t.references);
            rows.push_back (type == FlexType::rhythmic ? atMost (gate, group, item, t.worstOrMissed(), 5.0, "ms", note)
                                                        : kit::reported (gate, group, item, t.worstOrMissed(), "ms", note));
        }
        return rows;
    }

    std::vector<Row> loopRows (const Input& in, FlexType type)
    {
        std::vector<Row> rows;
        const auto group = kit::format ("8c onsets, loops, %s", typeName (type));
        const auto plain = render (in, hostRate, std::nullopt, 0, lengthAt (in, 1.0));
        const auto all = detectOnsets (plain.mono, hostRate, 60.0);
        const auto strong = strongReferences (all);
        const auto everyOnset = timesOf (all);

        for (const auto speed : { 0.75, 1.25, 1.5, 0.5, 2.0 })
        {
            const auto out = render (in, hostRate, flexOf (type, speed), 0, lengthAt (in, speed)).mono;
            const auto t = timing (strong, out, hostRate, speed);
            const auto a = timing (everyOnset, out, hostRate, speed);
            const auto item = kit::format ("%s, Speed %g", in.name.c_str(), speed);
            const auto note = kit::format ("%d strong references, %d found, worst %.2f ms; every onset (%d): %.1f %% within 5 ms", t.references, t.found, t.worst,
                                           a.references, 100.0 * a.fraction());
            if (type == FlexType::rhythmic && speed >= 0.75 && speed <= 1.5)
            {
                rows.push_back (kit::gated (gate, group, item + ": within 5 ms", 100.0 * t.fraction(), 90.0, 90.0, infinity, "%", note));
                // None beyond 10 ms (PLAN.md, Gate 8c): a reference missed entirely counts as beyond, as in 8b.
                rows.push_back (atMost (gate, group, item + ": worst", t.worstOrMissed(), 10.0, "ms",
                                        kit::format ("%d of %d found", t.found, t.references)));
            }
            else
            {
                rows.push_back (kit::reported (gate, group, item + ": within 5 ms", 100.0 * t.fraction(), "%", note));
            }
        }
        for (const auto st : { -12, -7, 7, 12 })
        {
            const auto t = timing (strong, render (in, hostRate, flexOf (type, 1.0), st, lengthAt (in, 1.0)).mono, hostRate, 1.0);
            rows.push_back (kit::reported (gate, group, kit::format ("%s, %+d st: within 5 ms", in.name.c_str(), st), 100.0 * t.fraction(), "%",
                                           kit::format ("worst %.2f ms", t.worst)));
        }
        return rows;
    }

    std::vector<Row> startRows (const Input& in, FlexType type)
    {
        std::vector<Row> rows;
        const auto group = kit::format ("8d starts on time, %s", typeName (type));
        auto firstOnset = [&] (const Take& t)
        {
            const auto o = detectOnsets (t.mono, hostRate, 60.0);
            return o.empty() ? infinity : o.front().time * 1.0e3;
        };

        struct Case
        {
            double speed;
            int st;
        };
        for (const auto c : { Case { 0.75, 0 }, Case { 1.0, 0 }, Case { 1.25, 0 }, Case { 1.5, 0 }, Case { 2.0, 0 }, Case { 0.5, 0 }, Case { 1.0, -12 },
                              Case { 1.0, -7 }, Case { 1.0, 7 }, Case { 1.0, 12 } })
        {
            const auto plain = firstOnset (render (in, hostRate, std::nullopt, c.st, 24000));
            const auto flex = firstOnset (render (in, hostRate, flexOf (type, c.speed), c.st, 24000));
            const auto difference = std::abs (flex - plain);
            const auto item = c.st == 0 ? kit::format ("Speed %g", c.speed) : kit::format ("%+d st", c.st);
            const auto note = kit::format ("Flex %.3f ms, plain %.3f ms", flex, plain);
            if (juce::exactlyEqual (c.speed, 0.5))
                rows.push_back (kit::reported (gate, group, item, difference, "ms", note));
            else
                rows.push_back (atMost (gate, group, item, difference, type == FlexType::tonal && c.st == 12 ? 2.0 : 1.0, "ms", note));
        }
        return rows;
    }

    /** Gate 4: a Speed jump from ½× to 2× by the mod wheel adds no event above the steady state's worst window. */
    std::vector<Row> speedJumpRows (FlexType type)
    {
        const auto group = kit::format ("4 Speed jump, %s", typeName (type));
        constexpr double amplitude = 0.5;
        const auto sine = sineBuffer (220.0, hostRate, (std::int64_t) (10.0 * hostRate), 1, amplitude);
        MemoryFiles files;
        const auto path = files.add ("sine", sine, hostRate);
        RigSetup setup;
        setup.readers = files.source();
        EngineRig rig (setup);

        auto instrument = bareInstrument();
        instrument.samples.push_back (sampleOf ("s00000001", path));
        auto zone = wholeZone ("z00000001", "s00000001", rootNote);
        zone.flex = flexOf (type, 0.5);
        instrument.groups[0].zones.push_back (zone);
        engine::MatrixSlot wheel;
        wheel.source.source = engine::ModSource::modWheel;
        wheel.target = engine::ModTarget::flexSpeed;
        wheel.amount = 2.0f;
        instrument.matrix.push_back (wheel);
        if (! rig.load (instrument))
            return { kit::gated (gate, group, "load", 1.0, 0.0, 0.0, 0.0, "") };

        const auto jump = (std::int64_t) (2.0 * hostRate);
        const auto r = rig.render ({ events::cc (0, 1, 0), events::on (0, rootNote), events::cc (jump, 1, 127) }, (std::int64_t) (4.0 * hostRate));
        if (! dumpTo.empty())
        {
            juce::AudioBuffer<float> out (2, (int) r.frames);
            for (int ch = 0; ch < 2; ++ch)
                std::copy_n (r.main (ch).data(), r.frames, out.getWritePointer (ch));
            dump (kit::format ("sine %s Speed jump 0.5 to 2", typeName (type)), out, hostRate);
        }

        const auto window = (std::int64_t) (0.105 * hostRate);
        const auto reference = amplitude / std::sqrt (2.0);

        double steady = -infinity, around = -infinity;
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto& y = r.main (ch);
            for (const auto& [from, to] : { std::pair { 0.5, 1.9 }, std::pair { 2.5, 3.9 } })
                for (auto at = (std::int64_t) (from * hostRate); at + window <= (std::int64_t) (to * hostRate); at += window / 4)
                    steady = std::max (steady, clickCrestDb (y, at, at + window, reference));
            around = std::max (around, clickCrestDb (y, jump - (std::int64_t) (0.005 * hostRate), jump - (std::int64_t) (0.005 * hostRate) + window, reference));
        }
        return { atMost (gate, group, "crest around the jump over the steady state's worst", around - steady, 0.0, "dB",
                              kit::format ("around %.1f dB, steady worst %.1f dB", around, steady)) };
    }

    //==========================================================================
    // 8e: cycles.

    struct PinnedThread
    {
        explicit PinnedThread (int cpu)
        {
#if defined(__linux__)
            if (cpu < 0 || pthread_getaffinity_np (pthread_self(), sizeof (previous), &previous) != 0)
                return;
            cpu_set_t one;
            CPU_ZERO (&one);
            CPU_SET ((size_t) cpu, &one);
            pinned = pthread_setaffinity_np (pthread_self(), sizeof (one), &one) == 0;
#else
            juce::ignoreUnused (cpu);
#endif
        }

        ~PinnedThread()
        {
#if defined(__linux__)
            if (pinned)
                pthread_setaffinity_np (pthread_self(), sizeof (previous), &previous);
#endif
        }

        bool pinned = false;
#if defined(__linux__)
        cpu_set_t previous {};
#endif
    };

    double secondsOf (const Rendered& r) { return r.cyclesAreCycles ? (double) r.cycles / referenceHz : (double) r.cycles * 1.0e-9; }

    struct CostRig
    {
        MemoryFiles files;
        std::unique_ptr<EngineRig> rig;

        CostRig (const juce::AudioBuffer<float>& audio, double fileRate, std::optional<engine::FlexSettings> flex, int block)
        {
            const auto path = files.add ("in", audio, fileRate);
            RigSetup setup;
            setup.hostRate = hostRate;
            setup.maxBlock = block;
            setup.readers = files.source();
            rig = std::make_unique<EngineRig> (setup);
            auto instrument = bareInstrument();
            instrument.voice.polyphony = 64;
            instrument.samples.push_back (sampleOf ("s00000001", path));
            auto zone = wholeZone ("z00000001", "s00000001", rootNote);
            zone.flex = flex;
            instrument.groups[0].zones.push_back (zone);
            rig->load (instrument);
        }

        /**
            Seconds of the engine per output second with `voices` notes at `key`, the least of `runs`: the
            held notes after `settle` frames (the note-on's grains have their own row), and `withNoteOn`
            the same from the note-on, as M2 measured it.
        */
        double load (int voices, int key, int runs, std::int64_t frames, int block, double* withNoteOn = nullptr)
        {
            double best = infinity, bestFromNoteOn = infinity;
            const auto settle = (std::int64_t) (0.1 * hostRate) / block * block;
            for (int run = 0; run < runs; ++run)
            {
                rig->engine().reset();
                std::vector<engine::Event> notes;
                for (int v = 0; v < voices; ++v)
                    notes.push_back (events::on (0, key, 1.0f, v % 16, -1));
                const auto start = rig->render (notes, settle, { block, 0u, false, false });
                const auto held = rig->render ({}, frames, { block, 0u, false, false });
                best = std::min (best, secondsOf (held) / ((double) frames / hostRate));
                bestFromNoteOn = std::min (bestFromNoteOn, (secondsOf (start) + secondsOf (held)) / ((double) (settle + frames) / hostRate));
            }
            if (withNoteOn != nullptr)
                *withNoteOn = bestFromNoteOn;
            return best;
        }
    };
} // namespace

std::vector<Row> flexGate (const Options& o)
{
    std::vector<Input> inputs { synthKit(), bursts(), harmonic ("tone", 220.0, 0.0), harmonic ("vibtone", 220.0, 25.0) };
    std::vector<Row> rows;
    const auto corpus = kit::corpusDir (o);
    std::vector<Input> loops;
    for (const auto& name : egmd)
    {
        if (auto in = excerpt (corpus, name, false))
            loops.push_back (std::move (*in));
        else
            rows.push_back (kit::gated (gate, "material", name, 1.0, 0.0, 0.0, 0.0, "", "missing"));
    }
    std::vector<Input> sustained;
    for (const auto& name : vsco)
    {
        if (auto in = excerpt (corpus, name, true))
            sustained.push_back (std::move (*in));
        else
            rows.push_back (kit::gated (gate, "material", name, 1.0, 0.0, 0.0, 0.0, "", "missing"));
    }

    std::vector<kit::Job> jobs;
    for (const auto type : { FlexType::rhythmic, FlexType::tonal })
    {
        for (const auto* list : { &inputs, &loops, &sustained })
            for (const auto& in : *list)
                jobs.push_back ([&in, type] { return transparencyRows (in, type); });
        for (size_t i = 0; i < 2; ++i)
            jobs.push_back ([&inputs, i, type] { return truthRows (inputs[i], type); });
        for (const auto& in : loops)
            jobs.push_back ([&in, type] { return loopRows (in, type); });
        jobs.push_back ([&inputs, type] { return startRows (inputs[1], type); });
        jobs.push_back ([type] { return speedJumpRows (type); });
    }

    dumpTo = o.dumpDir;
    if (! dumpTo.empty())
    {
        juce::File (dumpTo).createDirectory();
        for (const auto* list : { &inputs, &loops, &sustained })
            for (const auto& in : *list)
                dump (in.name + " input", in.audio, in.rate);
    }

    // With --dump, the listening set too (src/dsp/flex/NOTES.md, Listening): the loops at Speed 1 on a 48 kHz host, the sustained notes pitched.
    if (! dumpTo.empty())
    {
        for (const auto& in : loops)
            jobs.push_back ([&in]
            {
                render (in, hostRate, flexOf (FlexType::rhythmic, 1.0), 0, lengthAt (in, 1.0));
                dumpSpeedJumps (in, FlexType::rhythmic);
                return std::vector<Row> {};
            });
        for (const auto& in : sustained)
            jobs.push_back ([&in]
            {
                for (const auto st : { -12, -7, 7, 12 })
                {
                    render (in, hostRate, flexOf (FlexType::tonal, 1.0), st, lengthAt (in, 1.0));
                    render (in, hostRate, std::nullopt, st, lengthAt (in, 1.0));
                }
                return std::vector<Row> {};
            });
    }

    auto measured = kit::runJobs (jobs, std::max (1, o.jobs));
    rows.insert (rows.end(), measured.begin(), measured.end());
    return rows;
}

std::vector<Row> flexCost (const Options& o)
{
    std::vector<Row> rows;
    constexpr const char* costGate = "flexperf";
    const auto load = kit::loadAverage();
    const auto loaded = ! (load <= 2.0);
    rows.push_back (kit::reported (costGate, "machine", "load average (1 min)", load, "",
                                   o.cpu >= 0 ? kit::format ("measuring thread on core %d; a run above 2 is void", o.cpu)
                                              : std::string ("unpinned: pin a P-core with --cpu; a run above 2 is void")));

    // A gated row under load is shown with its figure and set aside: the gate is void (PLAN.md, Gates 8e).
    auto costRow = [&] (const std::string& group, const std::string& item, double measured, double limit, const std::string& unit, const std::string& note)
    {
        if (loaded)
            return kit::reported (costGate, group, item, measured, limit, unit, kit::format ("VOID, load average %.2f > 2; %s", load, note.c_str()));
        return atMost (costGate, group, item, measured, limit, unit, note);
    };

    const auto runs = o.quick ? 3 : 5;
    const auto seconds = o.seconds > 0.0 ? o.seconds : (o.quick ? 0.5 : 1.0);
    const auto frames = (std::int64_t) (seconds * hostRate);
    constexpr int voices = 8, block = 256;
    const auto stereo = sineBuffer (220.0, hostRate, (std::int64_t) (12.0 * hostRate), 2, 0.4);

    for (const auto type : { FlexType::rhythmic, FlexType::tonal })
    {
        const auto group = kit::format ("8e one voice, %s", typeName (type));
        CostRig plain (stereo, hostRate, std::nullopt, block);
        const PinnedThread pin (o.cpu);

        for (const auto speed : { 0.5, 0.75, 1.0, 2.0 })
        {
            CostRig flexRig (stereo, hostRate, flexOf (type, speed), block);
            for (const auto st : { 0, 1, -12, 12, 24 })
            {
                if (st != 0 && ! juce::exactlyEqual (speed, 1.0))
                    continue;
                double baseFromNoteOn = 0.0, allFromNoteOn = 0.0;
                const auto base = plain.load (voices, rootNote + st, runs, frames, block, &baseFromNoteOn);
                const auto all = flexRig.load (voices, rootNote + st, runs, frames, block, &allFromNoteOn);
                const auto perVoice = 100.0 * (all - base) / voices;
                const auto r = std::exp2 (st / 12.0);
                const auto item = kit::format ("Speed %g, r %g", speed, r);
                const auto note = kit::format ("held notes from 0.1 s; %d Flex voices %.2f %%, %d plain %.2f %% of a core; from the note-on %.4f %%", voices,
                                               100.0 * all, voices, 100.0 * base, 100.0 * (allFromNoteOn - baseFromNoteOn) / voices);
                // At the root the voice is on the player's copy path and skips the half-band; off it the half-band runs,
                // and the budget scales with r (src/dsp/flex/NOTES.md, Budget and cap).
                if (st == 0)
                    rows.push_back (costRow (group, item, perVoice, speed > 1.0 ? 1.2 : 1.0, "% of a core", "copy path; " + note));
                else
                    rows.push_back (costRow (group, item, perVoice, std::max (1.0, r), "% of a core", "half-band included; " + note));
            }
        }

        for (const auto fileRate : { 44100.0, 96000.0 })
        {
            const auto audio = sineBuffer (220.0, fileRate, (std::int64_t) (12.0 * fileRate), 2, 0.4);
            CostRig p (audio, fileRate, std::nullopt, block), f (audio, fileRate, flexOf (type, 1.0), block);
            const auto perVoice = 100.0 * (f.load (voices, rootNote, runs, frames, block) - p.load (voices, rootNote, runs, frames, block)) / voices;
            rows.push_back (costRow (group, kit::format ("%s file, root key, Speed 1", kit::rateName (fileRate).c_str()), perVoice,
                                     std::max (1.0, fileRate / hostRate), "% of a core", kit::format ("r %g, half-band included", fileRate / hostRate)));
        }
    }

    // Sixteen voices at once, block 128: the note-on block, and the worst block after it (the stagger).
    for (const auto type : { FlexType::rhythmic, FlexType::tonal })
    {
        const auto group = kit::format ("8e sixteen voices, %s", typeName (type));
        constexpr int small = 128;
        CostRig flexRig (stereo, hostRate, flexOf (type, 1.0), small), plain (stereo, hostRate, std::nullopt, small);
        const PinnedThread pin (o.cpu);

        double noteOn = infinity, plainNoteOn = infinity, worst = infinity;
        for (int run = 0; run < runs; ++run)
        {
            std::vector<engine::Event> notes;
            for (int v = 0; v < 16; ++v)
                notes.push_back (events::on (0, rootNote, 1.0f, v, -1));

            plain.rig->engine().reset();
            plainNoteOn = std::min (plainNoteOn, secondsOf (plain.rig->render (notes, small, { small, 0u, false, false })));

            flexRig.rig->engine().reset();
            noteOn = std::min (noteOn, secondsOf (flexRig.rig->render (notes, small, { small, 0u, false, false })));
            double runWorst = 0.0;
            for (std::int64_t at = small; at < frames; at += small)
                runWorst = std::max (runWorst, secondsOf (flexRig.rig->render ({}, small, { small, 0u, false, false })));
            worst = std::min (worst, runWorst);
        }

        const auto blockSeconds = small / hostRate;
        const auto noteOnNote = kit::format ("the note-on block; 16 plain voices' %.3f ms", plainNoteOn * 1.0e3);
        if (type == FlexType::rhythmic)
            rows.push_back (costRow (group, "note-on", noteOn * 1.0e3, 1.5, "ms", noteOnNote));
        else
            rows.push_back (kit::reported (costGate, group, "note-on", noteOn * 1.0e3, "ms", noteOnNote));
        rows.push_back (costRow (group, "worst block after it, block 128", 100.0 * worst / blockSeconds, 50.0, "% of the block",
                                 kit::format ("least over %d runs of the worst block in %.1f s", runs, seconds)));
    }

    // Memory: a pool for one config, stereo 48 kHz, of the cap and the slots for fading voices, as a snapshot builds it.
    const auto factory = flex::makeFactory();
    for (const auto type : { FlexType::rhythmic, FlexType::tonal })
    {
        const flex::Config config { type, 2, hostRate };
        const auto slots = 16 + flex::overflowSlots;
        const auto pool = factory->makePool (std::span (&config, 1), slots, {});
        const auto bytes = (double) pool->memoryBytes();
        rows.push_back (atMost (costGate, kit::format ("8e memory, %s", typeName (type)), "sixteen stereo slots", bytes * 16.0 / slots / 1.0e6,
                                type == FlexType::rhythmic ? 16.0 : 32.0, "MB",
                                       kit::format ("%d slots (the cap and %d for fading voices) %.1f MB", slots, flex::overflowSlots, bytes / 1.0e6)));
    }
    return rows;
}

} // namespace agate::measure
