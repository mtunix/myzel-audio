# Spinel: built from the repository root (see ../../CMakeLists.txt), which sets up the dependencies, the
# shared compile settings and the MYZEL_* options. Layout and targets: cmake/MyzelPlugin.cmake.
#   src/dsp/link      the segment leads and doubles share (common/link)
#   src/dsp/analysis  a take's features and where it can be joined
#   src/dsp/net       the network that hears which moments are the same (spinel.net: its weights)
#   src/dsp/match     which moment of the double belongs to which of the lead
#   src/dsp/edit      the joins that move it there
#   src/dsp/play      a double's audio path
#   src/dsp/learn     what a double knows, and its bytes in the session
#   src/plugin        processor, parameters, session state, the worker (NOTES.md)
#   src/ui            the workbench editor (DESIGN.md)
#   tools/align       SpinelAlign: the same, offline, on two WAV files
project(Spinel VERSION 0.1.0 LANGUAGES C CXX)

juce_add_binary_data(SpinelNet NAMESPACE SpinelNet HEADER_NAME SpinelNet.h SOURCES src/dsp/net/spinel.net)
set_target_properties(SpinelNet PROPERTIES POSITION_INDEPENDENT_CODE ON)

# No Standalone: it needs a host's song position. Keyboard focus: the name field.
myzel_add_plugin(Spinel
    PLUGIN_NAME "Spinel"
    CODE Spnl
    VST3_CATEGORIES Fx Tools
    CLAP_FEATURES audio-effect utility mono stereo
    LV2_CLASS UtilityPlugin
    DSP_LIBRARIES MyzelLink SpinelNet
    NO_STANDALONE
    KEYBOARD_FOCUS)

target_link_libraries(SpinelShared INTERFACE MyzelWorkbench)
