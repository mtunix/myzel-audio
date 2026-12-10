# Galena: built from the repository root (see ../../CMakeLists.txt), which sets up the
# dependencies, the shared compile settings and the MYZEL_* options. Layout and targets:
# cmake/MyzelPlugin.cmake.
#   src/dsp                 the modes every part shares (Mode, oversampling factor and filter)
#   src/dsp/chain           the signal chain: engines, crossfades, safety clip, Auto Gain, Delta, Bypass
#   src/dsp/clip            the curves, ADAA, pre-filters, curve stage, resamplers (NOTES.md)
#   src/dsp/feed            what the editor's scope and meters read (NOTES.md)
#   src/plugin              processor, parameters, buses, session state, presets (oversampling state)
#   tests                   GalenaTests; tests/support the gates, shared with tools/measure
#   tools/measure           GalenaMeasure: every gate of PLAN.md, the listening kit
project(Galena VERSION 0.1.0 LANGUAGES C CXX)

# GENERIC_EDITOR until Galena has its workbench editor (PLAN.md, M2). Code Glna is frozen with the
# name after the registry screen (PLAN.md, Plugin metadata, Open 1).
myzel_add_plugin(Galena
    TYPE Clipper
    CODE Glna
    VST3_CATEGORIES Fx Dynamics
    CLAP_FEATURES audio-effect limiter mono stereo
    LV2_CLASS LimiterPlugin
    GENERIC_EDITOR
    # JUCE's polyphase IIR snaps its state to zero at every block's end, so Minimum phase would
    # depend on the host's block size; the audio thread runs with denormals flushed instead.
    DSP_DEFINITIONS JUCE_DSP_ENABLE_SNAP_TO_ZERO=0)
