#include "plugin/PluginProcessor.h"
#include "ui/FactoryPresets.h"
#include "ui/MachineFace.h"
#include "ui/PanelController.h"

#include <catch2/catch_test_macros.hpp>

using namespace mulberry;

TEST_CASE ("Machines: each machine's spec agrees with itself, the Circuit sentence and the presets", "[parameters][tips]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    namespace drive = dsp::drive;

    // The part of the Circuit sentence that lists circuit c's machines.
    const auto sentence = ui::driveCircuitsSentence();
    auto machinesOn = [&sentence] (int c)
    {
        const auto start = sentence.indexOf (juce::String (ui::circuitNouns[(size_t) c]) + " on ");
        if (start < 0)
            return juce::String();
        auto end = sentence.length();
        for (const auto* noun : ui::circuitNouns)
            if (const auto i = sentence.indexOf (start + 1, noun); i > start)
                end = std::min (end, i);
        return sentence.substring (start, end);
    };

    for (const auto& spec : machineInfos)
    {
        const auto m = spec.machine;
        const auto& face = ui::machineFace (m);
        INFO (spec.name);
        CHECK (face.machine == m);
        CHECK (juce::String (face.tip).isNotEmpty());

        for (const bool isB : { false, true })
        {
            INFO ((isB ? "Param B" : "Param A"));
            const auto& knob = face.knob (isB);
            const auto steps = isB ? spec.paramBSteps : spec.paramASteps;
            CHECK (juce::String (knob.tip).isNotEmpty());
            REQUIRE (knob.readOut != nullptr);
            REQUIRE (knob.marks.size() >= 2);
            CHECK (ui::scaleText (knob.marks.front()).isNotEmpty());
            CHECK (ui::scaleText (knob.marks.back()).isNotEmpty());

            // Scale marks match steps: a switch ticks its marks, one per position where it steps them.
            if (steps == 0)
                CHECK (knob.scale == ui::ScaleLayout::spread);
            else
                CHECK (knob.scale != ui::ScaleLayout::spread);
            if (knob.scale == ui::ScaleLayout::stepped)
                CHECK ((int) knob.marks.size() == steps);

            // Every step reads out as itself across its share of the travel, and typed back lands on it.
            juce::StringArray texts;
            for (int i = 0; i < steps; ++i)
            {
                const auto text = params::characterText (m, isB, 100.0f * character::stepCentre (i, steps));
                INFO ("step " << i << ": " << text);
                CHECK (text.isNotEmpty());
                CHECK_FALSE (text.endsWith ("%"));
                CHECK (params::characterText (m, isB, 100.0f * ((float) i + 0.05f) / (float) steps) == text);
                CHECK (params::characterText (m, isB, 100.0f * ((float) i + 0.95f) / (float) steps) == text);
                CHECK (character::step (params::characterPercentFromText (m, isB, text) / 100.0f, steps) == i);
                texts.addIfNotAlreadyThere (text);
            }
            CHECK (texts.size() == steps);
        }

        // The Circuit sentence, Circuit's tip and its value name the machine's circuit, and only that one.
        const auto own = drive::circuitFor (m);
        for (int c = 0; c < drive::numCircuits; ++c)
            CHECK (machinesOn (c).contains (spec.name) == (static_cast<drive::Circuit> (c) == own));
        CHECK (ui::PanelController::circuitTip (m).toPlainText().contains (juce::String ("(now: ") + drive::circuitLabel (own) + ")"));
        CHECK (ui::PanelController::circuitText (m, 0) == drive::circuitLabel (own));
    }

    // The factory presets' machines round-trip through the parameter.
    MulberryProcessor p;
    const auto presets = ui::factoryPresets();
    for (int i = 0; i < (int) presets.size(); ++i)
    {
        INFO (presets[(size_t) i].name);
        p.getPresets().load (i);
        CHECK (p.readSettings (120.0).machine == presets[(size_t) i].machine);
    }
}
