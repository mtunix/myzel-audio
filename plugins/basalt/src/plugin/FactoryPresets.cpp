#include "plugin/FactoryPresets.h"

#include "dsp/Modes.h"
#include "plugin/Parameters.h"

namespace basalt
{

namespace
{
    /** A factory preset at the parameters' defaults, so an entry lists only what it changes. */
    myzel::plugin::FactorySnapshot preset (const char* category, const char* name,
                                           std::initializer_list<std::pair<const char*, float>> changes = {})
    {
        myzel::plugin::FactorySnapshot s;
        s.name = name;
        s.category = category;
        for (const auto& [id, value] : changes)
            s.values.set (id, value);
        return s;
    }
}

myzel::plugin::PresetFormat presetFormat()
{
    myzel::plugin::PresetFormat f;
    f.pluginName = "Basalt";
    f.presetType = params::presetTag;
    f.version = 1;
    f.parameterIds = params::soundParameterIds();
    f.lockableIds = { params::mix };

    // Thresholds are Learn's for the preset's Target over recordings of that use at -18 LUFS (docs/MANUAL.md,
    // Presets; `BasaltMeasure presets`), not by ear. Choices are indices in the frozen lists.
    using namespace params;
    const auto is = [] (auto choice) { return (float) static_cast<int> (choice); };
    const auto vca = is (Model::vca), fet = is (Model::fet), opto = is (Model::opto), variMu = is (Model::variMu), upward = is (Model::upward);
    const auto rms = is (VcaDetector::rms), warm = is (CharacterMode::warm), iron = is (CharacterMode::iron), edge = is (CharacterMode::edge);
    constexpr float on = 1.0f, off = 0.0f, pre = 0.0f, infinite = ratioInfinity;

    f.factory = {
        preset ("Utility", "Init"),
        preset ("Utility", "Gentle", { { threshold, -17.5f }, { ratio, 2.0f }, { knee, 12.0f }, { attack, 20.0f }, { release, 200.0f }, { gain, 1.5f }, { target, 2.0f }, { autoGain, on } }),
        preset ("Utility", "Firm", { { threshold, -20.5f }, { ratio, 6.0f }, { attack, 5.0f }, { release, 120.0f }, { gain, 4.0f }, { target, 6.0f }, { autoGain, on } }),
        preset ("Utility", "Peak catcher", { { threshold, -12.0f }, { ratio, infinite }, { knee, 2.0f }, { attack, 0.1f }, { release, 60.0f }, { lookahead, 2.0f }, { target, 1.0f } }),
        preset ("Utility", "Side-chain duck", { { threshold, -18.5f }, { ratio, 8.0f }, { attack, 1.0f }, { release, 180.0f }, { autoRelease, off }, { range, 12.0f },
                                                { key, is (KeySource::external) }, { target, 6.0f } }),

        preset ("Vocals", "Lead vocal", { { model, opto }, { threshold, -22.0f }, { ratio, 3.0f }, { attack, 10.0f }, { release, 60.0f }, { keyHpf, 90.0f }, { gain, 2.5f }, { target, 4.0f }, { autoGain, on } }),
        preset ("Vocals", "Rap", { { model, fet }, { threshold, -20.0f }, { ratio, 4.0f }, { attack, 0.4f }, { release, 80.0f }, { keyHpf, 100.0f }, { gain, 5.5f }, { target, 6.0f }, { autoGain, on } }),
        preset ("Vocals", "Soft lead", { { model, variMu }, { threshold, -15.5f }, { ratio, 2.5f }, { knee, 12.0f }, { attack, 5.0f }, { release, 250.0f }, { keyHpf, 90.0f },
                                         { character, warm }, { drive, 4.0f }, { gain, 4.0f }, { target, 3.0f }, { autoGain, on } }),
        preset ("Vocals", "Backing stack", { { model, vca }, { vcaDetector, rms }, { threshold, -22.0f }, { ratio, 4.0f }, { attack, 10.0f }, { release, 80.0f }, { keyHpf, 120.0f },
                                             { gain, 3.0f }, { target, 5.0f }, { autoGain, on } }),
        preset ("Vocals", "Podcast", { { threshold, -24.5f }, { ratio, 3.0f }, { knee, 10.0f }, { attack, 5.0f }, { release, 150.0f }, { range, 12.0f }, { keyHpf, 80.0f },
                                       { gain, 4.0f }, { target, 5.0f }, { autoGain, on } }),

        preset ("Drums", "Kick punch", { { model, vca }, { threshold, -15.0f }, { ratio, 4.0f }, { knee, 3.0f }, { attack, 30.0f }, { release, 80.0f }, { autoRelease, off },
                                         { gain, 3.0f }, { target, 1.5f }, { autoGain, on } }),
        preset ("Drums", "Snare crack", { { model, fet }, { threshold, -16.5f }, { ratio, 4.0f }, { attack, 0.8f }, { release, 60.0f }, { gain, 6.5f }, { target, 1.5f }, { autoGain, on } }),
        preset ("Drums", "Overheads", { { model, variMu }, { threshold, -22.5f }, { ratio, 2.0f }, { knee, 10.0f }, { attack, 10.0f }, { release, 200.0f }, { keyHpf, 150.0f },
                                        { gain, 0.5f }, { target, 2.0f }, { autoGain, on } }),
        preset ("Drums", "Drum bus", { { model, vca }, { threshold, -12.5f }, { ratio, 4.0f }, { attack, 10.0f }, { release, 100.0f }, { keyHpf, 100.0f }, { gain, 3.5f }, { target, 2.5f }, { autoGain, on } }),

        preset ("Bass", "Even bass", { { model, opto }, { threshold, -19.5f }, { ratio, 4.0f }, { attack, 10.0f }, { release, 80.0f }, { gain, 3.0f }, { target, 5.0f }, { autoGain, on } }),
        preset ("Bass", "Picked bass", { { model, fet }, { threshold, -18.5f }, { ratio, 4.0f }, { attack, 0.8f }, { release, 150.0f }, { gain, 5.5f }, { target, 6.0f }, { autoGain, on } }),
        preset ("Bass", "Solid low end", { { model, vca }, { vcaDetector, rms }, { threshold, -18.5f }, { ratio, 5.0f }, { attack, 20.0f }, { release, 120.0f }, { character, iron },
                                           { drive, 8.0f }, { gain, 4.0f }, { target, 5.0f }, { autoGain, on } }),

        preset ("Instruments", "Acoustic guitar", { { model, opto }, { threshold, -21.0f }, { ratio, 3.0f }, { attack, 15.0f }, { release, 80.0f }, { keyHpf, 100.0f }, { gain, 0.5f }, { target, 3.0f },
                                                    { autoGain, on } }),
        preset ("Instruments", "Electric guitar", { { model, vca }, { vcaDetector, rms }, { threshold, -19.0f }, { ratio, 3.0f }, { attack, 15.0f }, { release, 100.0f }, { gain, 1.5f }, { target, 3.0f },
                                                    { autoGain, on } }),
        preset ("Instruments", "Clean picking", { { model, fet }, { threshold, -21.0f }, { ratio, 4.0f }, { attack, 0.5f }, { release, 200.0f }, { gain, 4.0f }, { target, 6.0f }, { autoGain, on } }),
        preset ("Instruments", "Piano", { { model, variMu }, { threshold, -14.5f }, { ratio, 2.0f }, { knee, 12.0f }, { attack, 20.0f }, { release, 300.0f }, { gain, 3.0f }, { target, 2.0f },
                                          { autoGain, on } }),

        preset ("Bus", "Mix glue", { { model, vca }, { threshold, -11.0f }, { ratio, 2.0f }, { attack, 30.0f }, { release, 100.0f }, { keyHpf, 90.0f }, { gain, 2.0f }, { target, 2.0f }, { autoGain, on } }),
        preset ("Bus", "Warm bus", { { model, variMu }, { threshold, -17.5f }, { ratio, 2.0f }, { knee, 10.0f }, { attack, 25.0f }, { release, 300.0f }, { keyHpf, 80.0f },
                                     { character, warm }, { drive, 6.0f }, { gain, 1.5f }, { target, 2.0f }, { autoGain, on } }),
        preset ("Bus", "Centre hold", { { threshold, -18.5f }, { ratio, 2.5f }, { knee, 10.0f }, { attack, 15.0f }, { release, 150.0f }, { stereo, is (StereoMode::mid) }, { keyHpf, 120.0f },
                                        { gain, 1.5f }, { target, 2.0f } }),

        preset ("Master", "Light touch", { { threshold, -15.5f }, { ratio, 1.5f }, { knee, 18.0f }, { attack, 30.0f }, { release, 300.0f }, { keyHpf, 100.0f }, { gain, 0.5f }, { target, 1.0f }, { autoGain, on } }),
        preset ("Master", "Slow glue", { { model, variMu }, { threshold, -18.5f }, { ratio, 1.5f }, { knee, 12.0f }, { attack, 50.0f }, { release, 600.0f }, { keyHpf, 80.0f },
                                         { gain, 1.0f }, { target, 1.5f }, { autoGain, on } }),
        preset ("Master", "Quiet detail", { { model, upward }, { threshold, -15.0f }, { ratio, 1.5f }, { knee, 12.0f }, { attack, 30.0f }, { release, 300.0f }, { range, 4.0f },
                                            { floor, -60.0f }, { gain, -1.0f }, { target, 1.5f } }),

        preset ("Creative", "Room smash", { { model, fet }, { threshold, -36.0f }, { ratio, 20.0f }, { attack, 0.02f }, { release, 50.0f }, { gain, 6.5f }, { target, 6.0f }, { autoGain, on } }),
        preset ("Creative", "Parallel crush", { { model, fet }, { threshold, -32.5f }, { ratio, 20.0f }, { attack, 0.1f }, { release, 100.0f }, { mix, 40.0f }, { output, 2.5f }, { target, 6.0f }, { autoGain, on } }),
        preset ("Creative", "Pump", { { threshold, -19.0f }, { ratio, 10.0f }, { knee, 3.0f }, { attack, 0.5f }, { release, 250.0f }, { autoRelease, off }, { gain, 6.0f }, { target, 7.0f }, { autoGain, on } }),
        preset ("Creative", "Everything up", { { model, upward }, { threshold, -13.0f }, { ratio, 3.0f }, { attack, 10.0f }, { release, 120.0f }, { range, 12.0f }, { floor, -55.0f }, { gain, -3.0f }, { target, 4.0f } }),
        preset ("Creative", "Hot edge", { { threshold, -18.0f }, { ratio, 4.0f }, { attack, 5.0f }, { release, 120.0f }, { character, edge }, { charPost, pre }, { drive, 14.0f },
                                               { driveLink, on }, { gain, 3.5f }, { target, 4.0f }, { autoGain, on } }),
    };
    return f;
}

} // namespace basalt
