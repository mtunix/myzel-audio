# Code shared by every plugin. All targets are source-only (INTERFACE): each plugin compiles
# them with its own JUCE configuration, the same way it compiles its own sources, so JUCE is
# never linked twice. Includes read "common/<area>/<File>.h".

add_library(MyzelCommon INTERFACE)
target_include_directories(MyzelCommon INTERFACE ${PROJECT_SOURCE_DIR})
target_link_libraries(MyzelCommon INTERFACE MyzelJuceConfig)

# DSP building blocks (header-only, no JUCE).
add_library(MyzelDsp INTERFACE)
target_link_libraries(MyzelDsp INTERFACE MyzelCommon)

# Plugin infrastructure: undo, presets, A/B.
file(GLOB MYZEL_PLUGIN_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/plugin/*.cpp)
add_library(MyzelPlugin INTERFACE)
target_sources(MyzelPlugin INTERFACE ${MYZEL_PLUGIN_SOURCES})
target_link_libraries(MyzelPlugin INTERFACE MyzelCommon juce::juce_audio_processors)

# The tests' allocation counter (testing/Allocations.h). It replaces the global operator new, so
# only executables link it, each once. JUCE-free.
add_library(MyzelAllocations INTERFACE)
target_sources(MyzelAllocations INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/testing/Allocations.cpp)
target_include_directories(MyzelAllocations INTERFACE ${PROJECT_SOURCE_DIR})

# The Standalone app (each plugin's <Name>_Standalone only): JUCE's, with the settings file kept
# under the short name while the window shows the full one.
add_library(MyzelStandalone INTERFACE)
target_sources(MyzelStandalone INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/standalone/StandaloneApp.cpp)
target_compile_definitions(MyzelStandalone INTERFACE JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)

# The bundled Inter typeface (SIL OFL 1.1, see ui/assets/fonts/OFL.txt). Everything else in
# the UI is drawn procedurally.
juce_add_binary_data(MyzelUiAssets
    HEADER_NAME MyzelAssets.h
    NAMESPACE MyzelAssets
    SOURCES
        ${CMAKE_CURRENT_SOURCE_DIR}/ui/assets/fonts/Inter-Medium.otf
        ${CMAKE_CURRENT_SOURCE_DIR}/ui/assets/fonts/Inter-SemiBold.otf
        ${CMAKE_CURRENT_SOURCE_DIR}/ui/assets/fonts/InterDisplay-Black.otf)
set_target_properties(MyzelUiAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

# The UI kit: theme, fonts and the shared widgets.
file(GLOB MYZEL_UI_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/ui/*.cpp)
add_library(MyzelUi INTERFACE)
target_sources(MyzelUi INTERFACE ${MYZEL_UI_SOURCES})
target_link_libraries(MyzelUi INTERFACE
    MyzelCommon
    MyzelPlugin
    MyzelUiAssets
    juce::juce_gui_extra
    melatonin_blur)
