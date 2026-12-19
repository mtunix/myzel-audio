// A battery of voice renders written to or compared against a reference file, for refactors that
// must not change the sound. AGATE_VOICE_REFERENCE=<file> AGATE_VOICE_REFERENCE_MODE=write|compare
// AgateTests_voice "[.reference]"

#include "VoiceHarness.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <random>
#include <string>

using namespace agate::voice;
using namespace agate::voice::testing;
using agate::engine::FilterMode;
using agate::engine::FilterRouting;
using agate::engine::ModSource;
using agate::engine::ModTarget;

namespace
{
    struct Case
    {
        std::string name;
        std::function<void (VoiceRig&)> setUp;
        std::function<void (VoiceRig&, int part)> between;      // called between the four parts of the render
    };

    Samples noisySine (double hz, double rate, int n, unsigned seed)
    {
        auto x = sine (hz, 0.4, rate, n);
        std::mt19937 g (seed);
        std::uniform_real_distribution<float> u (-0.1f, 0.1f);
        for (auto& v : x)
            v += u (g);
        return x;
    }

    void modulate (VoiceRig& rig)
    {
        for (int i = 0; i < 4; ++i)
            rig.instrument.voice.lfo[(size_t) i].rateHz = 1.5f + 2.0f * (float) i;
        rig.instrument.voice.lfo[2].shape = agate::engine::LfoShape::triangle;
        rig.addSlot (ModSource::env2, ModTarget::filter1Cutoff, 24.0f);
        rig.addSlot (ModSource::env3, ModTarget::filter2Cutoff, 12.0f);
        rig.addSlot (ModSource::lfo2, ModTarget::filter1Cutoff, 7.0f);
        rig.addSlot (ModSource::lfo1, ModTarget::filter2Resonance, 0.3f);
        rig.addSlot (ModSource::lfo3, ModTarget::pan, 0.1f);
        rig.addSlot (ModSource::lfo4, ModTarget::level, 0.1f);
        rig.addSlot (ModSource::lfo1, ModTarget::blend, 0.3f);
        rig.recompile();
        rig.control.envelopes[1] = { 0.0f, 0.05f, 0.0f, 0.1f, 0.3f, 0.1f };
        rig.control.envelopes[2] = { 0.01f, 0.1f, 0.02f, 0.2f, 0.5f, 0.1f };
    }

    std::vector<Case> cases()
    {
        std::vector<Case> all;
        const auto none = [] (VoiceRig&, int) {};

        all.push_back ({ "neutral", [] (VoiceRig&) {}, none });
        all.push_back ({ "env1 adsr", [] (VoiceRig& r) { r.control.envelopes[0] = { 0.0f, 0.02f, 0.0f, 0.05f, 0.6f, 0.04f }; },
                         [] (VoiceRig& r, int p) { if (p == 2) r.voice.release(); } });

        const std::pair<FilterMode, bool> kinds[] = {
            { FilterMode::lowpass, false }, { FilterMode::highpass, false }, { FilterMode::bandpass, false },
            { FilterMode::notch, false },   { FilterMode::peak, false },     { FilterMode::lowpass, true },
            { FilterMode::highpass, true }, { FilterMode::bandpass, true },  { FilterMode::notch, true },
            { FilterMode::peak, true },     { FilterMode::ladder, false },
        };

        for (const auto& [mode, slope] : kinds)
            for (auto res : { 0.0f, 0.5f, 0.95f })
            {
                const auto name = "f1 " + std::to_string ((int) mode) + (slope ? "/24" : "/12") + " r" + std::to_string (res);
                all.push_back ({ name, [mode, slope, res] (VoiceRig& r)
                                 {
                                     r.instrument.voice.filters[0] = { mode, slope, 0.0f, 60 };
                                     r.control.cutoffSt = { 84.0f, 100.0f };
                                     r.control.resonance = { res, 0.0f };
                                 },
                                 [] (VoiceRig& r, int p) { r.control.cutoffSt[0] = 70.0f + 12.0f * (float) p; } });
            }

        for (auto routing : { FilterRouting::serial, FilterRouting::parallel })
            for (auto second : { FilterMode::lowpass, FilterMode::ladder, FilterMode::bandpass, FilterMode::off })
                for (auto blend : { 1.0f, 0.4f })
                {
                    const auto name = std::string (routing == FilterRouting::serial ? "serial " : "parallel ") + std::to_string ((int) second)
                                      + " b" + std::to_string (blend);
                    all.push_back ({ name + " modulated", [=] (VoiceRig& r)
                                     {
                                         r.instrument.voice.filters[0] = { FilterMode::lowpass, true, 0.0f, 60 };
                                         r.instrument.voice.filters[1] = { second, true, 0.0f, 60 };
                                         r.instrument.voice.routing = routing;
                                         r.instrument.voice.blend = blend;
                                         r.control.blend = blend;
                                         r.control.cutoffSt = { 90.0f, 105.0f };
                                         r.control.resonance = { 0.3f, 0.6f };
                                         modulate (r);
                                     },
                                     none });
                }

        all.push_back ({ "two lp24 three envelopes", [] (VoiceRig& r)
                         {
                             r.instrument.voice.filters[0] = { FilterMode::lowpass, true, 0.0f, 60 };
                             r.instrument.voice.filters[1] = { FilterMode::lowpass, true, 0.0f, 60 };
                             r.control.cutoffSt = { 100.0f, 110.0f };
                             r.control.resonance = { 0.3f, 0.3f };
                             r.control.envelopes[1] = { 0.0f, 0.5f, 0.0f, 0.5f, 0.5f, 0.2f };
                             r.control.envelopes[2] = { 0.0f, 1.0f, 0.0f, 0.5f, 0.5f, 0.2f };
                         },
                         none });

        for (auto d : { 0.3f, 0.9f })
            all.push_back ({ "drive " + std::to_string (d), [d] (VoiceRig& r)
                             {
                                 r.control.drive = d;
                                 r.instrument.voice.filters[0] = { FilterMode::lowpass, true, 0.0f, 60 };
                                 r.control.cutoffSt = { 100.0f, 110.0f };
                                 modulate (r);
                                 r.addSlot (ModSource::lfo2, ModTarget::drive, 0.2f);
                                 r.recompile();
                             },
                             none });

        all.push_back ({ "drive switches", [] (VoiceRig&) {}, [] (VoiceRig& r, int p) { r.control.drive = p == 1 ? 0.5f : (p == 2 ? 0.0f : 0.2f); } });
        all.push_back ({ "gains and kill", [] (VoiceRig& r) { r.gainLeft = 0.5f; r.gainRight = 0.8f; },
                         [] (VoiceRig& r, int p)
                         {
                             r.gainLeft = 0.2f * (float) p + 0.1f;
                             if (p == 3)
                                 r.voice.fadeOut (300);
                         } });
        all.push_back ({ "type change", [] (VoiceRig& r)
                         {
                             r.instrument.voice.filters[0] = { FilterMode::lowpass, false, 0.0f, 60 };
                             r.control.cutoffSt = { 90.0f, 100.0f };
                             r.control.resonance = { 0.5f, 0.0f };
                         },
                         [] (VoiceRig& r, int p)
                         {
                             r.instrument.voice.filters[0].mode = p == 1 ? FilterMode::highpass : (p == 2 ? FilterMode::ladder : FilterMode::bandpass);
                             r.instrument.voice.filters[1].mode = p == 2 ? FilterMode::peak : FilterMode::off;
                             r.voice.remap (r.instrument.voice, 0);
                         } });
        all.push_back ({ "everything", [] (VoiceRig& r)
                         {
                             r.instrument.voice.filters[0] = { FilterMode::lowpass, true, 0.0f, 60 };
                             r.instrument.voice.filters[1] = { FilterMode::ladder, false, 0.0f, 60 };
                             r.instrument.voice.blend = 0.7f;
                             r.control.blend = 0.7f;
                             r.control.cutoffSt = { 95.0f, 100.0f };
                             r.control.resonance = { 0.4f, 0.7f };
                             r.control.drive = 0.4f;
                             r.control.envelopes[0] = { 0.0f, 0.01f, 0.0f, 0.1f, 0.7f, 0.05f };
                             modulate (r);
                         },
                         [] (VoiceRig& r, int p) { if (p == 3) r.voice.release(); } });

        return all;
    }
} // namespace

TEST_CASE ("Voice reference renders", "[.reference]")
{
    const auto* path = std::getenv ("AGATE_VOICE_REFERENCE");
    const auto* mode = std::getenv ("AGATE_VOICE_REFERENCE_MODE");
    REQUIRE (path != nullptr);
    REQUIRE (mode != nullptr);
    const bool writing = std::string (mode) == "write";

    std::vector<float> rendered;
    std::vector<std::string> names;
    std::vector<std::pair<size_t, size_t>> spans;

    const juce::ScopedNoDenormals noDenormals;

    for (auto rate : { 44100.0, 48000.0, 96000.0 })
        for (auto channels : { 1, 2 })
            for (auto segment : { 16, 7 })
                for (const auto& c : cases())
                {
                    const auto n = (int) (rate * 0.25);
                    VoiceRig rig (rate);
                    c.setUp (rig);
                    rig.recompile();
                    rig.start (channels, c.name == "neutral" ? 0 : 96);

                    const auto inL = noisySine (220.0, rate, n, 1), inR = noisySine (331.0, rate, n, 2);
                    Samples l ((size_t) n), r ((size_t) n);

                    for (int part = 0; part < 4; ++part)
                    {
                        if (part > 0)
                            c.between (rig, part);

                        const auto from = part * n / 4, to = (part + 1) * n / 4;
                        const float* in[2] = { inL.data() + from, inR.data() + from };
                        rig.run (in, l.data() + from, r.data() + from, to - from, true, segment);
                    }

                    names.push_back (c.name + " @" + std::to_string ((int) rate) + " ch" + std::to_string (channels) + " seg" + std::to_string (segment));
                    spans.emplace_back (rendered.size(), (size_t) 2 * (size_t) n);
                    rendered.insert (rendered.end(), l.begin(), l.end());
                    rendered.insert (rendered.end(), r.begin(), r.end());
                }

    if (writing)
    {
        std::ofstream out (path, std::ios::binary);
        out.write (reinterpret_cast<const char*> (rendered.data()), (std::streamsize) (rendered.size() * sizeof (float)));
        std::printf ("Wrote %zu renders, %zu samples\n", names.size(), rendered.size());
        SUCCEED();
        return;
    }

    std::ifstream in (path, std::ios::binary);
    std::vector<float> reference (rendered.size());
    in.read (reinterpret_cast<char*> (reference.data()), (std::streamsize) (reference.size() * sizeof (float)));
    REQUIRE (in.gcount() == (std::streamsize) (reference.size() * sizeof (float)));

    int exact = 0;
    double worst = 0.0;
    std::string worstName;

    for (size_t k = 0; k < names.size(); ++k)
    {
        const auto [first, count] = spans[k];
        double peak = 0.0, diff = 0.0;
        bool same = true;

        for (size_t i = first; i < first + count; ++i)
        {
            peak = std::max (peak, (double) std::abs (reference[i]));
            diff = std::max (diff, (double) std::abs (reference[i] - rendered[i]));
            same = same && std::memcmp (&reference[i], &rendered[i], sizeof (float)) == 0;
        }

        const auto relative = diff / std::max (peak, 1.0e-30);
        exact += same ? 1 : 0;
        if (relative > worst)
        {
            worst = relative;
            worstName = names[k];
        }
        if (relative > 1.0e-6)
            std::printf ("over 1e-6: %-48s %.3e (peak %.3f)\n", names[k].c_str(), relative, peak);
    }

    std::printf ("%d of %zu renders bit-exact; worst difference %.3e of the render's peak (%s)\n", exact, names.size(), worst,
                 worstName.c_str());
    // Settled 31: a refactor of the voice is bit-exact on every render; the 1e-6 figure is the diagnostic.
    CHECK (exact == (int) names.size());
}
