# Basalt: built from the repository root (see ../../CMakeLists.txt), which sets up the
# dependencies, the shared compile settings and the MYZEL_* options. Layout and targets:
# cmake/MyzelPlugin.cmake.
#   src/dsp                 the modes every part shares (Model, VCA detector, Character, Stereo, Key, Listen, Latency)
#   src/dsp/chain           the signal chain: key path, lanes and model dispatch, delays, Mix, Listen, Output, Bypass
#   src/dsp/models/<m>      one directory per model (NOTES.md)
#   src/dsp/dynamics        the dynamics core: detector, gain computer, ballistics (NOTES.md)
#   src/dsp/character       Warm, Iron, Edge and their oversampling (NOTES.md)
#   src/dsp/learn           Learn: the key capture and the search for the Threshold (NOTES.md)
#   src/dsp/feed            what the editor's display and meters read (NOTES.md)
#   src/plugin              processor, parameters, buses, session state (latency mode), presets, Learn
#   src/ui                  the workbench editor on one dB ruler (DESIGN.md)
#   tests                   BasaltTests and one executable per part; tests/support the gates, shared with tools/measure
#   tools/measure           BasaltMeasure: every gate of PLAN.md
#   tools/ui_snapshot       BasaltUiSnapshot: the editor's scenes, timings and self-test
project(Basalt VERSION 0.1.0 LANGUAGES C CXX)

# Code Bslt is provisional until the name screen and frozen in M0 after it (PLAN.md, Plugin metadata).
myzel_add_plugin(Basalt
    TYPE Compressor
    CODE Bslt
    VST3_CATEGORIES Fx Dynamics
    CLAP_FEATURES audio-effect compressor mono stereo
    LV2_CLASS CompressorPlugin)

# The tools lane's workbench kit (common/ui/workbench): the editor's widgets, header and theme.
target_link_libraries(BasaltShared INTERFACE MyzelWorkbench)
