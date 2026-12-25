// Presets (PLAN.md, Presets): the factory set loads, each preset sets every stored parameter and nothing
// else, in one undo step; a user preset round-trips through its file; every preset sounds sane.

#include "support/Corpus.h"
#include "support/ProcessorHelpers.h"

#include "plugin/FactoryPresets.h"

#include <catch2/catch_approx.hpp>

#include <set>

using namespace basalt;
using namespace basalt::testing;
using Catch::Approx;

namespace
{
    constexpr double rate = 48000.0;

    /** The plain value a factory preset asks for: its own, else the parameter's default. */
    float wanted (const myzel::plugin::FactorySnapshot& preset, juce::RangedAudioParameter& p)
    {
        const auto id = juce::Identifier (p.getParameterID());
        const auto v = preset.values.contains (id) ? (float) preset.values[id] : p.convertFrom0to1 (p.getDefaultValue());
        return p.convertFrom0to1 (p.convertTo0to1 (v));
    }
}

TEST_CASE ("Presets: about 30 factory presets in the plan's categories, Init first, every name once", "[presets]")
{
    const auto format = presetFormat();
    const juce::StringArray categories { "Utility", "Vocals", "Drums", "Bass", "Instruments", "Bus", "Master", "Creative" };

    CHECK (format.factory.size() >= 28);
    CHECK (format.factory.size() <= 34);
    REQUIRE_FALSE (format.factory.empty());
    CHECK (format.factory.front().name == "Init");
    CHECK (format.factory.front().values.isEmpty());

    std::set<juce::String> names, used;
    std::set<int> models;
    auto category = 0;
    for (const auto& preset : format.factory)
    {
        INFO (preset.name);
        CHECK (names.insert (preset.name).second);
        used.insert (preset.category);
        const auto at = categories.indexOf (preset.category);
        CHECK (at >= category);
        category = std::max (category, at);
        for (const auto& v : preset.values)
            CHECK (format.parameterIds.contains (v.name.toString()));

        const auto model = preset.values.contains (params::model) ? juce::roundToInt ((float) preset.values[params::model]) : 0;
        CHECK (model < numOfferedModels);
        models.insert (model);
    }
    CHECK ((int) used.size() == categories.size());
    CHECK ((int) models.size() == numOfferedModels);
}

TEST_CASE ("Presets: every factory preset sets each stored parameter as written, one undo step, and leaves Bypass, Listen and latency alone",
           "[presets]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    BasaltProcessor p;
    p.prepareToPlay (rate, 512);
    auto& pm = p.getPresets();
    const auto format = presetFormat();

    std::set<std::vector<float>> sounds;
    for (int i = 0; i < (int) format.factory.size(); ++i)
    {
        const auto& preset = format.factory[(size_t) i];
        INFO (preset.name);

        // A state far from every preset, monitoring on, Live latency.
        for (const auto& id : params::soundParameterIds())
            setParam (p, id.toRawUTF8(), p.getState().getParameter (id)->convertFrom0to1 (0.37f));
        setParam (p, params::bypass, 1.0f);
        setParam (p, params::listen, 2.0f);
        p.setLatencyMode (LatencyMode::live);
        p.getUndoManager().clearUndoHistory();
        const auto before = pm.capture();

        pm.load (i);

        std::vector<float> sound;
        for (const auto& id : params::soundParameterIds())
        {
            INFO (id);
            auto* param = p.getState().getParameter (id);
            CHECK (plainValue (p, id.toRawUTF8()) == Approx (wanted (preset, *param)).margin (1.0e-3));
            sound.push_back (plainValue (p, id.toRawUTF8()));
        }
        CHECK (sounds.insert (sound).second);       // no two presets are the same sound
        CHECK (plainValue (p, params::bypass) > 0.5f);
        CHECK (plainValue (p, params::listen) == Approx (2.0f));
        CHECK (p.getLatencyMode() == LatencyMode::live);
        CHECK (pm.getCurrentName() == preset.name);
        CHECK (pm.getCurrentCategory() == preset.category);
        CHECK_FALSE (pm.isModified());

        // One undo step brings back everything it changed.
        REQUIRE (p.getUndoManager().canUndo());
        p.getUndoManager().undo();
        CHECK_FALSE (p.getUndoManager().canUndo());
        for (const auto& id : params::soundParameterIds())
        {
            INFO (id);
            CHECK (plainValue (p, id.toRawUTF8()) == Approx ((float) before[juce::Identifier (id)]).margin (1.0e-3));
        }
    }
}

TEST_CASE ("Presets: a user preset round-trips through its file, the sound only", "[presets]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    BasaltProcessor p;
    auto& pm = p.getPresets();

    setParam (p, params::threshold, -21.5f);
    setParam (p, params::model, 3.0f);
    setParam (p, params::ratio, 21.0f);
    setParam (p, params::release, 370.0f);
    setParam (p, params::autoRelease, 0.0f);
    setParam (p, params::character, 2.0f);
    setParam (p, params::keyBellFreq, 2400.0f);
    setParam (p, params::target, 7.5f);
    setParam (p, params::output, -2.5f);
    setParam (p, params::listen, 1.0f);
    setParam (p, params::bypass, 1.0f);
    const auto saved = pm.capture();

    REQUIRE (pm.saveUserPreset ("Round trip").wasOk());
    const auto file = scratch.dir.getChildFile ("Round trip.xml");
    REQUIRE (file.existsAsFile());
    const auto xml = juce::XmlDocument::parse (file);
    REQUIRE (xml != nullptr);
    CHECK (xml->hasTagName (params::presetTag));
    CHECK_FALSE (xml->hasAttribute (params::bypass));
    CHECK_FALSE (xml->hasAttribute (params::listen));
    CHECK_FALSE (xml->hasAttribute ("latencyMode"));

    pm.load (0);    // Init
    CHECK (plainValue (p, params::threshold) == Approx (params::thresholdDefaultDb));
    CHECK (plainValue (p, params::listen) == Approx (1.0f));

    // A fresh manager reads the folder again, as a new instance would.
    pm.scanUserPresets();
    int index = -1;
    for (int i = 0; i < (int) pm.getEntries().size(); ++i)
        if (pm.getEntries()[(size_t) i].name == "Round trip" && ! pm.getEntries()[(size_t) i].isFactory)
            index = i;
    REQUIRE (index >= 0);
    pm.load (index);

    for (const auto& id : params::soundParameterIds())
    {
        INFO (id);
        CHECK (plainValue (p, id.toRawUTF8()) == Approx ((float) saved[juce::Identifier (id)]).margin (1.0e-3));
    }
    CHECK (pm.isCurrentUserPreset());
    CHECK_FALSE (pm.isModified());
}

TEST_CASE ("Presets: every factory preset sounds sane on a voice, a mix and drums", "[presets]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    const auto dir = measure::defaultCorpusDir();
    std::set<std::string> heard;
    for (const auto& name : measure::excerptNames (dir))
    {
        const auto e = measure::loadExcerpt (dir, name);
        REQUIRE (e);
        if (e->category != "vocal" && e->category != "mix-dense" && e->category != "snare")
            continue;
        if (! heard.insert (e->category).second)
            continue;

        // Four seconds at -6 dBFS peak.
        const auto n = (int) std::min (e->audio[0].size(), (size_t) (4.0 * e->rate));
        juce::AudioBuffer<float> in (2, n);
        for (int ch = 0; ch < 2; ++ch)
            in.copyFrom (ch, 0, e->audio[(size_t) std::min (ch, (int) e->audio.size() - 1)].data(), n);
        in.applyGain (0.5f / std::max (1.0e-6f, in.getMagnitude (0, n)));

        const auto format = presetFormat();
        for (int i = 0; i < (int) format.factory.size(); ++i)
        {
            INFO (name << ", " << format.factory[(size_t) i].name);
            BasaltProcessor p;
            p.setPlayConfigDetails (2, 2, e->rate, 512);
            p.prepareToPlay (e->rate, 512);
            p.getPresets().load (i);
            const auto out = run (p, in, { 512 });

            auto finite = true;
            for (int ch = 0; ch < 2; ++ch)
                for (int k = 0; k < n; ++k)
                    finite = finite && std::isfinite (out.getSample (ch, k));
            CHECK (finite);
            CHECK (out.getMagnitude (0, n) < 2.0f);
            CHECK (out.getRMSLevel (0, 0, n) > 0.05f * in.getRMSLevel (0, 0, n));
        }
    }
    CHECK (heard.size() == 3);
}
