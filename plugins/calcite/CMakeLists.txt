# Calcite: a pair of plugins, Tap and Switch, built from the repository root (see
# ../../CMakeLists.txt), which sets up the dependencies, the shared compile settings and the MYZEL_*
# options. Layout and targets: cmake/MyzelPlugin.cmake.
#   src/dsp      what both plugins share: the link (segment, slots, rings), loudness, Switch's path
#   src/tap      Calcite Tap: processor, session state (name, link ID)
#   src/switch   Calcite Switch: processor, parameters, session state
#   src/ui       the editors: common/ (brand, header, theme), tap/, switch/
project(Calcite VERSION 0.2.0 LANGUAGES C CXX)

# No Standalone: the pair only works in a host (PLAN.md, Agreed 10). Keyboard focus: Tap's name field and
# Switch's typed Trim and arrow keys (src/ui/DESIGN.md). Codes ClTp and ClSw are frozen with the name (PLAN.md, Open 1).
myzel_add_plugin(CalciteTap
    PLUGIN_NAME "Calcite Tap"
    CODE ClTp
    PLUGIN_DIR src/tap
    UI_DIR src/ui/tap
    VST3_CATEGORIES Fx Tools
    CLAP_FEATURES audio-effect utility mono stereo
    LV2_CLASS UtilityPlugin
    DSP_LIBRARIES MyzelLink
    NO_STANDALONE
    KEYBOARD_FOCUS)

myzel_add_plugin(CalciteSwitch
    PLUGIN_NAME "Calcite Switch"
    CODE ClSw
    PLUGIN_DIR src/switch
    UI_DIR src/ui/switch
    VST3_CATEGORIES Fx Tools
    CLAP_FEATURES audio-effect utility mono stereo
    LV2_CLASS UtilityPlugin
    DSP_LIBRARIES MyzelLink
    NO_STANDALONE
    KEYBOARD_FOCUS)

# Both editors are workbench editors with one brand() (src/ui/common): a source both targets list, which
# CMake compiles once where CalciteTests links both.
file(GLOB CALCITE_UI_COMMON_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/ui/common/*.cpp)
foreach(target CalciteTapShared CalciteSwitchShared)
    target_sources(${target} INTERFACE ${CALCITE_UI_COMMON_SOURCES})
    target_link_libraries(${target} INTERFACE MyzelWorkbench)
endforeach()
