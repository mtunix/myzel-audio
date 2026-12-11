// Presets (PLAN.md, Presets; Settled 16, 28): no factory presets, the list holds Default; a user preset
// stores the sound parameters and the oversampling state, never Delta or Bypass; a load is one undo step.

#include "support/ProcessorHelpers.h"

#include "common/plugin/AbCompare.h"
#include "plugin/Presets.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace galena;
using namespace galena::testing;
using Catch::Matchers::WithinAbs;

namespace
{
    /** Every stored control away from its default, Delta and Bypass on. */
    void setAwayFromDefaults (GalenaProcessor& p)
    {
        setParam (p, params::input, 7.6f);
        setParam (p, params::ceiling, -8.4f);
        setParam (p, params::mode, 3.0f);
        setParam (p, params::autoGain, 0.0f);
        setParam (p, params::output, -1.7f);
        setParam (p, params::delta, 1.0f);
        setParam (p, params::bypass, 1.0f);
        p.getOversampling().setLive (1);
        p.getOversampling().setRender (5);
        p.getOversampling().setFilter (OversamplingFilter::minimum);
    }

    int indexOf (myzel::plugin::PresetManager& pm, const juce::String& name, bool isUser)
    {
        for (int i = 0; i < (int) pm.getEntries().size(); ++i)
            if (pm.getEntries()[(size_t) i].name == name && pm.getEntries()[(size_t) i].isFactory != isUser)
                return i;
        return -1;
    }
}

TEST_CASE ("Presets: no factory presets, the list holds Default", "[presets]")
{
    const auto format = presetFormat();
    CHECK (format.pluginName == "Galena");
    CHECK (format.presetType.toString() == "GalenaPreset");
    CHECK (format.parameterIds == juce::StringArray { "input", "ceiling", "mode", "autoGain", "output" });
    CHECK (format.lockableIds.isEmpty());

    REQUIRE (format.factory.size() == 1);
    CHECK (format.factory.front().name == "Default");
    CHECK (format.factory.front().values.isEmpty());

    REQUIRE (format.stateProperties.size() == 3);
    CHECK (format.stateProperties[0].id.toString() == "osLive");
    CHECK (format.stateProperties[1].id.toString() == "osRender");
    CHECK (format.stateProperties[2].id.toString() == "osFilter");
    CHECK ((int) format.stateProperties[0].defaultValue == 2);
    CHECK ((int) format.stateProperties[1].defaultValue == 4);
    CHECK ((int) format.stateProperties[2].defaultValue == 0);
    for (const auto& s : format.stateProperties)
        CHECK_FALSE (s.lockId.isValid());
}

TEST_CASE ("Presets: Default sets the sound and the oversampling to their defaults in one undo step, Delta and Bypass stay",
           "[presets]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    GalenaProcessor p;
    auto& pm = p.getPresets();
    REQUIRE (pm.getEntries().size() == 1);

    setAwayFromDefaults (p);
    p.getUndoManager().clearUndoHistory();
    CHECK (pm.isModified());

    pm.load (0);
    CHECK (juce::exactlyEqual (plainValue (p, params::input), 0.0f));
    CHECK (juce::exactlyEqual (plainValue (p, params::ceiling), 0.0f));
    CHECK (juce::exactlyEqual (plainValue (p, params::mode), 1.0f));
    CHECK (plainValue (p, params::autoGain) > 0.5f);
    CHECK (juce::exactlyEqual (plainValue (p, params::output), 0.0f));
    CHECK (plainValue (p, params::delta) > 0.5f);
    CHECK (plainValue (p, params::bypass) > 0.5f);
    CHECK (p.getOversampling().current().live == 2);
    CHECK (p.getOversampling().current().render == 4);
    CHECK (p.getOversampling().current().filter == OversamplingFilter::linear);
    CHECK (pm.getCurrentName() == "Default");
    CHECK_FALSE (pm.isCurrentUserPreset());
    CHECK_FALSE (pm.isModified());

    // One undo step brings back everything it changed.
    REQUIRE (p.getUndoManager().canUndo());
    p.getUndoManager().undo();
    CHECK_FALSE (p.getUndoManager().canUndo());
    CHECK_THAT (plainValue (p, params::input), WithinAbs (7.6, 1.0e-5));
    CHECK_THAT (plainValue (p, params::ceiling), WithinAbs (-8.4, 1.0e-5));
    CHECK (juce::exactlyEqual (plainValue (p, params::mode), 3.0f));
    CHECK (plainValue (p, params::autoGain) < 0.5f);
    CHECK_THAT (plainValue (p, params::output), WithinAbs (-1.7, 1.0e-5));
    CHECK (p.getOversampling().current().live == 1);
    CHECK (p.getOversampling().current().render == 5);
    CHECK (p.getOversampling().current().filter == OversamplingFilter::minimum);

    // The oversampling alone marks the sound as modified.
    pm.load (0);
    CHECK_FALSE (pm.isModified());
    p.getOversampling().setRender (3);
    CHECK (pm.isModified());
}

TEST_CASE ("Presets: a user preset round-trips through its file, with the oversampling state, without Delta or Bypass", "[presets]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    GalenaProcessor p;
    auto& pm = p.getPresets();

    setAwayFromDefaults (p);
    REQUIRE (pm.saveUserPreset ("Round trip").wasOk());

    const auto file = scratch.dir.getChildFile ("Round trip.xml");
    REQUIRE (file.existsAsFile());
    const auto xml = juce::XmlDocument::parse (file);
    REQUIRE (xml != nullptr);
    CHECK (xml->hasTagName ("GalenaPreset"));
    CHECK_THAT (xml->getDoubleAttribute ("input"), WithinAbs (7.6, 1.0e-5));
    CHECK_THAT (xml->getDoubleAttribute ("ceiling"), WithinAbs (-8.4, 1.0e-5));
    CHECK (xml->getIntAttribute ("mode") == 3);
    CHECK (xml->getIntAttribute ("autoGain", -1) == 0);
    CHECK_THAT (xml->getDoubleAttribute ("output"), WithinAbs (-1.7, 1.0e-5));
    CHECK (xml->getIntAttribute ("osLive") == 1);
    CHECK (xml->getIntAttribute ("osRender") == 5);
    CHECK (xml->getIntAttribute ("osFilter") == 1);
    CHECK_FALSE (xml->hasAttribute ("delta"));
    CHECK_FALSE (xml->hasAttribute ("bypass"));

    pm.load (0);    // Default
    setParam (p, params::delta, 0.0f);
    setParam (p, params::bypass, 0.0f);
    REQUIRE (p.getOversampling().current().live == 2);

    // A fresh instance reads the folder, as a new session would.
    GalenaProcessor q;
    auto& qm = q.getPresets();
    const auto index = indexOf (qm, "Round trip", true);
    REQUIRE (index >= 0);
    CHECK (qm.getEntries()[(size_t) index].category == "User");
    q.getUndoManager().clearUndoHistory();
    qm.load (index);

    CHECK_THAT (plainValue (q, params::input), WithinAbs (7.6, 1.0e-5));
    CHECK_THAT (plainValue (q, params::ceiling), WithinAbs (-8.4, 1.0e-5));
    CHECK (juce::exactlyEqual (plainValue (q, params::mode), 3.0f));
    CHECK (plainValue (q, params::autoGain) < 0.5f);
    CHECK_THAT (plainValue (q, params::output), WithinAbs (-1.7, 1.0e-5));
    CHECK (plainValue (q, params::delta) < 0.5f);
    CHECK (plainValue (q, params::bypass) < 0.5f);
    CHECK (q.getOversampling().current().live == 1);
    CHECK (q.getOversampling().current().render == 5);
    CHECK (q.getOversampling().current().filter == OversamplingFilter::minimum);
    CHECK (q.readSettings().oversampling.render == 5);
    CHECK (qm.isCurrentUserPreset());
    CHECK_FALSE (qm.isModified());

    // One undo step, the oversampling included.
    q.getUndoManager().undo();
    CHECK_FALSE (q.getUndoManager().canUndo());
    CHECK (q.getOversampling().current().live == 2);
    CHECK (q.getOversampling().current().filter == OversamplingFilter::linear);
    CHECK (juce::exactlyEqual (plainValue (q, params::ceiling), 0.0f));
}

TEST_CASE ("Presets: a preset file with missing or unreadable oversampling values loads their defaults", "[presets]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;

    juce::XmlElement older ("GalenaPreset");
    older.setAttribute ("presetVersion", 1);
    older.setAttribute ("name", "Older");
    older.setAttribute ("ceiling", -3.0);
    older.setAttribute ("osRender", "sixteen");
    older.setAttribute ("osFilter", 7);
    REQUIRE (older.writeTo (scratch.dir.getChildFile ("Older.xml")));

    GalenaProcessor p;
    auto& pm = p.getPresets();
    setParam (p, params::input, 12.0f);     // a preset from before Input sets it to 0 dB
    p.getOversampling().setLive (0);
    p.getOversampling().setRender (0);
    p.getOversampling().setFilter (OversamplingFilter::minimum);
    p.getUndoManager().clearUndoHistory();

    const auto index = indexOf (pm, "Older", true);
    REQUIRE (index >= 0);
    pm.load (index);

    CHECK_THAT (plainValue (p, params::ceiling), WithinAbs (-3.0, 1.0e-5));
    CHECK (juce::exactlyEqual (plainValue (p, params::input), 0.0f));
    CHECK (juce::exactlyEqual (plainValue (p, params::mode), 1.0f));
    CHECK (p.getOversampling().current().live == 2);
    CHECK (p.getOversampling().current().render == 4);
    CHECK (p.getOversampling().current().filter == OversamplingFilter::linear);
    const auto state = p.getState().state;
    CHECK ((int) state["osRender"] == 4);
    CHECK ((int) state["osFilter"] == 0);

    // The repair is part of the load's undo step.
    p.getUndoManager().undo();
    CHECK_FALSE (p.getUndoManager().canUndo());
    CHECK (p.getOversampling().current().live == 0);
    CHECK (p.getOversampling().current().render == 0);
    CHECK (p.getOversampling().current().filter == OversamplingFilter::minimum);
    CHECK_THAT (plainValue (p, params::input), WithinAbs (12.0, 1.0e-5));
}

TEST_CASE ("Presets: A/B carries the oversampling state, not Delta or Bypass", "[presets]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    ScratchPresets scratch;
    GalenaProcessor p;
    myzel::plugin::AbCompare ab (p, p.getPresets());

    p.getOversampling().setLive (3);
    setParam (p, params::ceiling, -5.0f);
    ab.selectSlot (1);      // B starts as a copy of A

    p.getOversampling().setLive (0);
    p.getOversampling().setFilter (OversamplingFilter::minimum);
    setParam (p, params::ceiling, -12.0f);
    setParam (p, params::delta, 1.0f);
    setParam (p, params::bypass, 1.0f);

    ab.selectSlot (0);
    CHECK (p.getOversampling().current().live == 3);
    CHECK (p.getOversampling().current().filter == OversamplingFilter::linear);
    CHECK_THAT (plainValue (p, params::ceiling), WithinAbs (-5.0, 1.0e-5));
    CHECK (plainValue (p, params::delta) > 0.5f);
    CHECK (plainValue (p, params::bypass) > 0.5f);

    ab.selectSlot (1);
    CHECK (p.getOversampling().current().live == 0);
    CHECK (p.getOversampling().current().filter == OversamplingFilter::minimum);
    CHECK_THAT (plainValue (p, params::ceiling), WithinAbs (-12.0, 1.0e-5));
    CHECK (plainValue (p, params::delta) > 0.5f);
    CHECK (plainValue (p, params::bypass) > 0.5f);

    setParam (p, params::bypass, 0.0f);
    ab.selectSlot (0);
    CHECK (plainValue (p, params::bypass) < 0.5f);
}
