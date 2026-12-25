#pragma once

#include "common/plugin/AbCompare.h"
#include "common/plugin/PresetManager.h"
#include "dsp/ModelInfo.h"

#include <juce_core/juce_core.h>

#include <initializer_list>
#include <vector>

namespace viridian::ui
{

/**
    One factory preset in the model's own units ("60 Hz, +4 dB"), so an entry reads like the panel:
    controls left out sit where they leave the sound alone (gains flat, filters Off).
*/
struct FactoryPreset
{
    /** Hz, dB, Q or 0 ... 10, as the model prints the control; a shape key takes 0 (shelf) or 1 (bell). */
    struct Setting
    {
        Control control;
        float value;
    };

    const char* name = "";
    const char* category = "";
    Model model = Model::inductor;
    std::vector<Setting> settings {};
    bool alt = false;
    float drive = 0.0f;             // dB
    float output = 0.0f;            // dB
    StereoMode stereo = StereoMode::stereo;
    float tolerance = 0.0f;         // percent
    float noise = 0.0f;             // percent
};

/** The built-in presets, compiled into the binary (no external files needed). */
const std::vector<FactoryPreset>& factoryPresets();

/** This plugin's presets: parameter list, file format and the factory presets as snapshots. */
myzel::plugin::PresetFormat presetFormat();

using myzel::plugin::AbCompare;
using myzel::plugin::PresetManager;

} // namespace viridian::ui
