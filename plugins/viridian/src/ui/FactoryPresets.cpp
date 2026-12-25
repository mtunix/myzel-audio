#include "ui/FactoryPresets.h"

#include "dsp/EqParams.h"
#include "plugin/Parameters.h"

namespace viridian::ui
{

namespace
{
    using enum Control;

    constexpr auto passive = Model::passive, inductor = Model::inductor, proportional = Model::proportional,
                   console = Model::console, mastering = Model::mastering;
    constexpr float bell = 1.0f;

    // Output takes back what a curve adds to pink noise (K-weighted), so stepping through compares sounds, not levels.
    std::vector<FactoryPreset> makePresets()
    {
        return {
            // Utility
            { .name = "Init", .category = "Utility" },
            { .name = "Init Passive", .category = "Utility", .model = passive },
            { .name = "Init Proportional", .category = "Utility", .model = proportional },
            { .name = "Init Console", .category = "Utility", .model = console },
            { .name = "Init Mastering", .category = "Utility", .model = mastering },
            { .name = "Rumble Filter", .category = "Utility", .model = mastering, .settings = { { hpfFreq, 30.0f } } },

            // Drums
            { .name = "Kick Weight", .category = "Drums", .model = passive,
              .settings = { { lowFreq, 60.0f }, { lowGain, 7.0f }, { lowQ, 4.0f }, { hmFreq, 5000.0f }, { hmGain, 0.7f }, { hmQ, 3.0f } }, .output = -2.0f },
            { .name = "Kick Knock", .category = "Drums", .model = proportional,
              .settings = { { lowFreq, 50.0f }, { lowGain, 6.0f }, { lowShape, bell }, { lmFreq, 240.0f }, { lmGain, -6.0f },
                            { hmFreq, 3000.0f }, { hmGain, 6.0f } }, .drive = 3.0f, .output = -2.5f },
            { .name = "Snare Crack", .category = "Drums", .model = console,
              .settings = { { hpfFreq, 90.0f }, { lowFreq, 190.0f }, { lowGain, 4.0f }, { lowShape, bell }, { lmFreq, 520.0f }, { lmGain, -4.0f },
                            { lmQ, 1.5f }, { hmFreq, 4500.0f }, { hmGain, 5.0f }, { hmQ, 0.9f }, { highFreq, 9000.0f }, { highGain, 3.0f } }, .output = -4.0f },
            { .name = "Snare Body", .category = "Drums", .model = inductor,
              .settings = { { hpfFreq, 80.0f }, { lowFreq, 220.0f }, { lowGain, 5.0f }, { lmFreq, 4800.0f }, { lmGain, 4.0f }, { highGain, 3.0f } }, .drive = 4.0f, .output = -4.5f },
            { .name = "Overhead Air", .category = "Drums", .model = inductor,
              .settings = { { hpfFreq, 160.0f }, { lmFreq, 700.0f }, { lmGain, -3.0f }, { highGain, 5.0f } }, .output = -2.5f },
            { .name = "Room Smash", .category = "Drums", .model = console,
              .settings = { { hpfFreq, 45.0f }, { lowFreq, 90.0f }, { lowGain, 5.0f }, { lmFreq, 420.0f }, { lmGain, -6.0f }, { lmQ, 0.8f },
                            { hmFreq, 3200.0f }, { hmGain, 4.0f }, { hmQ, 0.7f } }, .alt = true, .drive = 12.0f },
            { .name = "Tom Shape", .category = "Drums", .model = proportional,
              .settings = { { lowFreq, 100.0f }, { lowGain, 6.0f }, { lowShape, bell }, { lmFreq, 500.0f }, { lmGain, -9.0f }, { hmFreq, 5000.0f }, { hmGain, 4.0f } }, .output = -2.0f },

            // Bass
            { .name = "Low End Trick", .category = "Bass", .model = passive,
              .settings = { { lowFreq, 30.0f }, { lowGain, 7.0f }, { lowQ, 6.0f } } },
            { .name = "Bass Growl", .category = "Bass", .model = inductor,
              .settings = { { lowFreq, 60.0f }, { lowGain, 4.0f }, { lmFreq, 700.0f }, { lmGain, 4.0f } }, .drive = 8.0f, .output = -2.0f },
            { .name = "DI Definition", .category = "Bass", .model = proportional,
              .settings = { { lowFreq, 100.0f }, { lowGain, 2.0f }, { lmFreq, 240.0f }, { lmGain, -4.0f }, { hmFreq, 800.0f }, { hmGain, 4.0f },
                            { highFreq, 2500.0f }, { highGain, 4.0f }, { highShape, bell } }, .output = -3.0f },
            { .name = "Bass Slot", .category = "Bass", .model = console,
              .settings = { { hpfFreq, 32.0f }, { lowFreq, 80.0f }, { lowGain, 3.0f }, { lowShape, bell }, { lmFreq, 260.0f }, { lmGain, -5.0f }, { lmQ, 1.4f },
                            { hmFreq, 1500.0f }, { hmGain, 3.0f }, { hmQ, 1.0f } }, .alt = true },
            { .name = "Sub Tidy", .category = "Bass", .model = mastering,
              .settings = { { hpfFreq, 25.0f }, { lowFreq, 45.0f }, { lowGain, 2.0f }, { lowShape, bell }, { lowQ, 0.9f }, { lmFreq, 210.0f }, { lmGain, -2.5f }, { lmQ, 1.0f } } },

            // Vocals
            { .name = "Vocal Presence", .category = "Vocals", .model = inductor,
              .settings = { { hpfFreq, 80.0f }, { lmFreq, 3200.0f }, { lmGain, 4.0f }, { highGain, 4.0f } }, .drive = 3.0f, .output = -5.5f },
            { .name = "Silk Top", .category = "Vocals", .model = passive,
              .settings = { { lowFreq, 100.0f }, { lowQ, 0.7f }, { hmFreq, 16000.0f }, { hmGain, 2.5f }, { hmQ, 3.0f } }, .output = -2.5f },
            { .name = "Box Out", .category = "Vocals", .model = console,
              .settings = { { hpfFreq, 95.0f }, { lmFreq, 380.0f }, { lmGain, -4.0f }, { lmQ, 1.6f }, { hmFreq, 3000.0f }, { hmGain, 2.0f }, { hmQ, 0.8f },
                            { highFreq, 10000.0f }, { highGain, 2.5f } } },
            { .name = "Rap Forward", .category = "Vocals", .model = proportional,
              .settings = { { lowFreq, 200.0f }, { lowGain, -2.0f }, { lmFreq, 500.0f }, { lmGain, -4.0f }, { hmFreq, 3000.0f }, { hmGain, 4.0f },
                            { highFreq, 10000.0f }, { highGain, 4.0f } }, .drive = 4.0f, .output = -2.0f },
            { .name = "Soft Sibilance", .category = "Vocals", .model = mastering,
              .settings = { { hpfFreq, 75.0f }, { hmFreq, 6800.0f }, { hmGain, -3.0f }, { hmQ, 2.2f }, { highFreq, 14000.0f }, { highGain, 1.5f }, { highQ, 0.7f } } },
            { .name = "Telephone", .category = "Vocals", .model = console,
              .settings = { { hpfFreq, 400.0f }, { hmFreq, 1800.0f }, { hmGain, 9.0f }, { hmQ, 1.2f }, { lpfFreq, 3400.0f } }, .alt = true, .drive = 15.0f },

            // Guitars
            { .name = "Crunch Bite", .category = "Guitars", .model = proportional,
              .settings = { { lowFreq, 100.0f }, { lowGain, -2.0f }, { hmFreq, 3000.0f }, { hmGain, 4.0f }, { highFreq, 5000.0f }, { highGain, 2.0f } },
              .alt = true, .drive = 5.0f, .output = -2.5f },
            { .name = "Wall of Guitars", .category = "Guitars", .model = console,
              .settings = { { hpfFreq, 85.0f }, { lmFreq, 300.0f }, { lmGain, -3.0f }, { lmQ, 1.0f }, { hmFreq, 2600.0f }, { hmGain, 3.0f }, { hmQ, 0.8f }, { lpfFreq, 12000.0f } } },
            { .name = "Acoustic Shine", .category = "Guitars", .model = inductor,
              .settings = { { hpfFreq, 80.0f }, { lowFreq, 220.0f }, { lowGain, -3.0f }, { lmFreq, 4800.0f }, { lmGain, 2.0f }, { highGain, 4.0f } }, .output = -4.0f },
            { .name = "Clean Chime", .category = "Guitars", .model = passive,
              .settings = { { lowFreq, 100.0f }, { lowQ, 1.5f }, { lmFreq, 700.0f }, { lmGain, 4.0f }, { hmFreq, 5000.0f }, { hmGain, 1.5f }, { hmQ, 1.0f } }, .output = -1.5f },
            { .name = "Lead Focus", .category = "Guitars", .model = inductor,
              .settings = { { hpfFreq, 160.0f }, { lmFreq, 1600.0f }, { lmGain, 6.0f }, { lpfFreq, 10000.0f } }, .alt = true, .drive = 6.0f, .output = -2.0f },

            // Keys & Synths
            { .name = "Piano Clarity", .category = "Keys & Synths", .model = mastering,
              .settings = { { hpfFreq, 35.0f }, { lmFreq, 320.0f }, { lmGain, -2.0f }, { lmQ, 0.8f }, { hmFreq, 3800.0f }, { hmGain, 1.5f }, { hmQ, 0.7f },
                            { highFreq, 12000.0f }, { highGain, 1.5f }, { highQ, 0.7f } } },
            { .name = "Warm Pad", .category = "Keys & Synths", .model = passive,
              .settings = { { lowFreq, 100.0f }, { lowGain, 4.0f }, { highFreq, 10000.0f }, { highGain, 4.0f } }, .drive = 6.0f, .output = -1.5f },
            { .name = "Synth Edge", .category = "Keys & Synths", .model = proportional,
              .settings = { { lmFreq, 240.0f }, { lmGain, -4.0f }, { hmFreq, 1500.0f }, { hmGain, 6.0f }, { highFreq, 7000.0f }, { highGain, 4.0f } }, .drive = 9.0f, .output = -2.5f },
            { .name = "Organ Drive", .category = "Keys & Synths", .model = inductor,
              .settings = { { lowFreq, 110.0f }, { lowGain, 3.0f }, { lmFreq, 1600.0f }, { lmGain, 4.0f }, { lpfFreq, 8000.0f } }, .drive = 14.0f, .output = -2.0f },

            // Bus & Master
            { .name = "Mix Bus Lift", .category = "Bus & Master", .model = passive,
              .settings = { { lowFreq, 60.0f }, { lowGain, 3.0f }, { lowQ, 2.0f }, { hmFreq, 16000.0f }, { hmGain, 2.5f }, { hmQ, 8.0f } }, .output = -2.5f },
            { .name = "Drum Bus Iron", .category = "Bus & Master", .model = inductor,
              .settings = { { lowFreq, 60.0f }, { lowGain, 3.0f }, { lmFreq, 360.0f }, { lmGain, -3.0f }, { highGain, 3.0f } }, .drive = 7.0f, .output = -1.5f },
            { .name = "Bus Glue Curve", .category = "Bus & Master", .model = console,
              .settings = { { hpfFreq, 22.0f }, { lowFreq, 70.0f }, { lowGain, 1.5f }, { lmFreq, 350.0f }, { lmGain, -1.5f }, { lmQ, 0.6f }, { highFreq, 11000.0f }, { highGain, 1.5f } },
              .drive = 3.0f },
            { .name = "Master Air", .category = "Bus & Master", .model = mastering,
              .settings = { { hpfFreq, 20.0f }, { highFreq, 20000.0f }, { highGain, 2.5f }, { highQ, 0.5f } } },
            { .name = "Gentle Smile", .category = "Bus & Master", .model = mastering,
              .settings = { { lowFreq, 80.0f }, { lowGain, 1.5f }, { lowQ, 0.6f }, { hmFreq, 1200.0f }, { hmGain, -1.0f }, { hmQ, 0.5f }, { highFreq, 10000.0f }, { highGain, 1.5f }, { highQ, 0.6f } } },
            { .name = "Side Air", .category = "Bus & Master", .model = mastering,
              .settings = { { hpfFreq, 110.0f }, { highFreq, 9000.0f }, { highGain, 2.5f }, { highQ, 0.5f } }, .stereo = StereoMode::side },
            { .name = "Centre Mud Cut", .category = "Bus & Master", .model = proportional,
              .settings = { { lmFreq, 240.0f }, { lmGain, -2.0f } }, .stereo = StereoMode::mid },
        };
    }
}

const std::vector<FactoryPreset>& factoryPresets()
{
    static const auto presets = makePresets();
    return presets;
}

myzel::plugin::PresetFormat presetFormat()
{
    myzel::plugin::PresetFormat format;
    format.pluginName = "Viridian";
    format.presetType = params::presetTag;
    format.version = 1;
    format.parameterIds = params::soundParameterIds();

    for (const auto& p : factoryPresets())
    {
        auto positions = flatPositions (p.model);
        for (const auto& [control, value] : p.settings)
        {
            const auto& c = controlInfo (p.model, p.alt, control);
            positions[(size_t) control] = c.kind == Kind::toggle ? value : positionOf (c, value);
        }

        // A switch the preset does not name stands on a mark too. Init is the plugin as it starts.
        if (p.model != Model::inductor || ! p.settings.empty())
            for (int i = 0; i < numControls; ++i)
                positions[(size_t) i] = snap (controlInfo (p.model, p.alt, static_cast<Control> (i)), positions[(size_t) i]);

        myzel::plugin::FactorySnapshot s { p.name, p.category, {} };
        s.values.set (params::model, static_cast<int> (p.model));
        for (int i = 0; i < numControls; ++i)
            s.values.set (params::controlId (static_cast<Control> (i)), positions[(size_t) i]);
        s.values.set (params::alt, p.alt ? 1.0f : 0.0f);
        s.values.set (params::drive, p.drive);
        s.values.set (params::autoGain, 1.0f);
        s.values.set (params::eqIn, 1.0f);
        s.values.set (params::output, p.output);
        s.values.set (params::stereo, static_cast<int> (p.stereo));
        s.values.set (params::tolerance, p.tolerance);
        s.values.set (params::noise, p.noise);
        format.factory.push_back (std::move (s));
    }

    return format;
}

} // namespace viridian::ui
