# Calcite: a pair of plugins, Tap and Switch, built from the repository root (see
# ../../CMakeLists.txt), which sets up the dependencies, the shared compile settings and the MYZEL_*
# options. Layout and targets: cmake/MyzelPlugin.cmake.
#   src/dsp      what both plugins share: the link (segment, slots, rings), loudness, Switch's path
#   src/tap      Calcite Tap: processor, session state (name, link ID)
#   src/switch   Calcite Switch: processor, parameters, session state
project(Calcite VERSION 0.1.0 LANGUAGES C CXX)

# GENERIC_EDITOR until the workbench editors (PLAN.md, M2). No Standalone: the pair only works in a
# host (PLAN.md, Agreed 10). Codes ClTp and ClSw are frozen with the name (PLAN.md, Open 1).
myzel_add_plugin(CalciteTap
    PLUGIN_NAME "Calcite Tap"
    CODE ClTp
    PLUGIN_DIR src/tap
    UI_DIR src/ui/tap
    VST3_CATEGORIES Fx Tools
    CLAP_FEATURES audio-effect utility mono stereo
    LV2_CLASS UtilityPlugin
    NO_STANDALONE
    GENERIC_EDITOR)

myzel_add_plugin(CalciteSwitch
    PLUGIN_NAME "Calcite Switch"
    CODE ClSw
    PLUGIN_DIR src/switch
    UI_DIR src/ui/switch
    VST3_CATEGORIES Fx Tools
    CLAP_FEATURES audio-effect utility mono stereo
    LV2_CLASS UtilityPlugin
    NO_STANDALONE
    GENERIC_EDITOR)
