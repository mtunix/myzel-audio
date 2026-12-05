# Galena: built from the repository root (see ../../CMakeLists.txt), which sets up the
# dependencies, the shared compile settings and the MYZEL_* options. Layout and targets:
# cmake/MyzelPlugin.cmake.
#   src/dsp                 the modes every part shares (Mode, oversampling factor and filter)
#   src/dsp/chain           the signal chain: Output, Bypass (the clip arrives in M1)
#   src/dsp/clip            the curves, ADAA, oversampling, safety clip, DC blocker (NOTES.md)
#   src/plugin              processor, parameters, buses, session state, presets (oversampling state)
project(Galena VERSION 0.1.0 LANGUAGES C CXX)

# GENERIC_EDITOR until Galena has its workbench editor (PLAN.md, M2). Code Glna is frozen with the
# name after the registry screen (PLAN.md, Plugin metadata, Open 1).
myzel_add_plugin(Galena
    TYPE Clipper
    CODE Glna
    VST3_CATEGORIES Fx Dynamics
    CLAP_FEATURES audio-effect limiter mono stereo
    LV2_CLASS LimiterPlugin
    GENERIC_EDITOR)
