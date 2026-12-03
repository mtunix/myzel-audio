// Sessions saved by earlier versions: each fixture in tests/state/ is a stored processor state and
// the render it produced in the version that saved it. Loading it now must give the same settings
// and the same sound.
//
// The fixtures were recorded before the M/S stereo mode existed and must never be re-recorded
// (UMBER_RECORD_STATE_FIXTURES=1 only writes missing ones).

#include "plugin/PluginProcessor.h"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <juce_core/juce_core.h>

#ifndef UMBER_TEST_DATA_DIR
 #error "UMBER_TEST_DATA_DIR must point at tests/"
#endif

using namespace umber;

namespace
{
    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 512;
    constexpr int numFrames = 6144;

    struct Fixture
    {
        const char* name;
        int stereoMode;
        int model;
        float drive, bias, emphasis;
    };

    const Fixture fixtures[] = {
        { "stereo-lr", 0, 1, 5.0f, -3.0f, 0.0f },
        { "stereo-mid", 1, 3, 6.0f, 0.0f, 0.0f },
        { "stereo-side", 2, 2, 7.0f, 0.0f, 3.0f },
    };

    void setParam (UmberProcessor& p, const char* id, float plainValue)
    {
        auto* rp = p.getState().getParameter (id);
        REQUIRE (rp != nullptr);
        rp->setValueNotifyingHost (rp->convertTo0to1 (plainValue));
    }

    /** Different tones left and right, so Mid and Side both carry signal. */
    juce::AudioBuffer<float> stimulus()
    {
        juce::AudioBuffer<float> b (2, numFrames);
        const auto twoPi = juce::MathConstants<double>::twoPi;

        for (int i = 0; i < numFrames; ++i)
        {
            const double t = i / sampleRate;
            const double burst = std::exp (-(double) (i % 2048) / 400.0) * std::sin (twoPi * 70.0 * t);
            b.setSample (0, i, (float) (0.35 * std::sin (twoPi * 220.0 * t) + 0.3 * burst));
            b.setSample (1, i, (float) (0.25 * std::sin (twoPi * 330.0 * t) + 0.3 * burst));
        }

        return b;
    }

    juce::AudioBuffer<float> render (UmberProcessor& p)
    {
        p.setPlayConfigDetails (2, 2, sampleRate, blockSize);
        p.prepareToPlay (sampleRate, blockSize);

        auto buffer = stimulus();
        juce::MidiBuffer midi;

        for (int start = 0; start < numFrames; start += blockSize)
        {
            juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(), 2, start, std::min (blockSize, numFrames - start));
            p.processBlock (view, midi);
        }

        return buffer;
    }

    juce::File fixtureFile (const Fixture& f, const char* extension)
    {
        return juce::File (UMBER_TEST_DATA_DIR).getChildFile ("state").getChildFile (juce::String (f.name) + extension);
    }

    void record (const Fixture& f)
    {
        UmberProcessor p;
        setParam (p, params::stereoMode, (float) f.stereoMode);
        setParam (p, params::model, (float) f.model);
        setParam (p, params::drive, f.drive);
        setParam (p, params::bias, f.bias);
        setParam (p, params::emphasis, f.emphasis);

        juce::MemoryBlock state;
        p.getStateInformation (state);
        const auto output = render (p);

        juce::MemoryBlock audio;
        for (int ch = 0; ch < 2; ++ch)
            audio.append (output.getReadPointer (ch), (size_t) numFrames * sizeof (float));

        fixtureFile (f, ".state").getParentDirectory().createDirectory();
        REQUIRE (fixtureFile (f, ".state").replaceWithData (state.getData(), state.getSize()));
        REQUIRE (fixtureFile (f, ".f32").replaceWithData (audio.getData(), audio.getSize()));
    }
}

TEST_CASE ("Sessions saved before M/S load with the same Stereo mode and sound", "[processor][state]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    const bool recordMissing = juce::SystemStats::getEnvironmentVariable ("UMBER_RECORD_STATE_FIXTURES", {}).isNotEmpty();

    for (const auto& f : fixtures)
    {
        INFO (f.name);

        if (recordMissing && ! fixtureFile (f, ".state").existsAsFile())
        {
            record (f);
            continue;
        }

        juce::MemoryBlock state, audio;
        REQUIRE (fixtureFile (f, ".state").loadFileAsData (state));
        REQUIRE (fixtureFile (f, ".f32").loadFileAsData (audio));
        REQUIRE (audio.getSize() == 2 * (size_t) numFrames * sizeof (float));

        // An instance whose Side Drive was moved: a session without Side Drive resets it to 0 dB,
        // as a preset that predates it would.
        UmberProcessor p;
        setParam (p, params::sideDrive, 7.0f);
        p.setStateInformation (state.getData(), (int) state.getSize());

        auto value = [&] (const char* id) { return p.getState().getRawParameterValue (id)->load(); };
        CHECK (juce::roundToInt (value (params::stereoMode)) == f.stereoMode);
        CHECK (params::stereoModeNames()[juce::roundToInt (value (params::stereoMode))]
               == juce::StringArray { "Stereo", "Mid", "Side" }[f.stereoMode]);
        CHECK (juce::roundToInt (value (params::model)) == f.model);
        CHECK (std::abs (value (params::sideDrive)) < 1.0e-6f);

        const auto output = render (p);
        const auto* reference = static_cast<const float*> (audio.getData());
        double errorSq = 0.0, signalSq = 0.0;

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < numFrames; ++i)
            {
                const double r = reference[ch * numFrames + i];
                const double e = (double) output.getSample (ch, i) - r;
                errorSq += e * e;
                signalSq += r * r;
            }

        const auto errorDb = 10.0 * std::log10 ((errorSq + 1.0e-30) / (signalSq + 1.0e-30));
        INFO ("difference " << errorDb << " dB relative to the stored render");
        CHECK (signalSq > 1.0);
        CHECK (errorDb < -100.0);
    }
}
