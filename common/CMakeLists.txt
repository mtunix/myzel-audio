# Code shared by every plugin. All targets are source-only (INTERFACE): each plugin compiles
# them with its own JUCE configuration, the same way it compiles its own sources, so JUCE is
# never linked twice. Includes read "common/<area>/<File>.h".

add_library(MyzelCommon INTERFACE)
target_include_directories(MyzelCommon INTERFACE ${PROJECT_SOURCE_DIR})
target_link_libraries(MyzelCommon INTERFACE MyzelJuceConfig)

# DSP building blocks (header-only, no JUCE).
add_library(MyzelDsp INTERFACE)
target_link_libraries(MyzelDsp INTERFACE MyzelCommon)

# Shared memory between plugin instances (Calcite's and Spinel's links). JUCE-free.
add_library(MyzelLink INTERFACE)
target_sources(MyzelLink INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/link/SharedMemory.cpp)
target_link_libraries(MyzelLink INTERFACE MyzelCommon)

# Plugin infrastructure: undo, presets, A/B, the user's settings, Start Wet (whose CLAP track query
# needs clap-juce-extensions in every format's build, not only the CLAP target's).
file(GLOB MYZEL_PLUGIN_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/plugin/*.cpp)
add_library(MyzelPlugin INTERFACE)
target_sources(MyzelPlugin INTERFACE ${MYZEL_PLUGIN_SOURCES})
target_link_libraries(MyzelPlugin INTERFACE MyzelCommon juce::juce_audio_processors clap_juce_extensions)
if(MYZEL_LOG_TRACK_INFO)
    target_compile_definitions(MyzelPlugin INTERFACE MYZEL_LOG_TRACK_INFO=1)
endif()

# The plugin's manual: sections and table rows by anchor, a section as the help card's blocks, the controls' map,
# the online link. JUCE-free.
# Its embedded text comes from <Project>Manual (cmake/MyzelPlugin.cmake), which every <Name>Shared links.
add_library(MyzelManual INTERFACE)
target_sources(MyzelManual INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/manual/Markdown.cpp ${CMAKE_CURRENT_SOURCE_DIR}/manual/Blocks.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/manual/Manual.cpp)
target_link_libraries(MyzelManual INTERFACE MyzelCommon)

# Linked straight into each format's binary (myzel_add_plugin): a load-time read of the embedded manual, so the
# plugins carry it before any editor calls it, through the linker's and LTO's dead-code removal.
add_library(MyzelManualKeep OBJECT ${CMAKE_CURRENT_SOURCE_DIR}/manual/Keep.cpp)
target_include_directories(MyzelManualKeep PRIVATE ${PROJECT_SOURCE_DIR})
target_compile_features(MyzelManualKeep PRIVATE cxx_std_20)

# The tests' allocation counter (testing/Allocations.h). It replaces the global operator new, so
# only executables link it, each once. JUCE-free.
add_library(MyzelAllocations INTERFACE)
target_sources(MyzelAllocations INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/testing/Allocations.cpp)
target_include_directories(MyzelAllocations INTERFACE ${PROJECT_SOURCE_DIR})

# The gate kit: the measurement tools' gate rows (testing/Gates.h), the click metric and the golden
# check (testing/Signals.h). Linked by each <Name>Measure and each test executable that uses it. JUCE-free.
add_library(MyzelGates INTERFACE)
target_sources(MyzelGates INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/testing/Gates.cpp ${CMAKE_CURRENT_SOURCE_DIR}/testing/Signals.cpp)
target_include_directories(MyzelGates INTERFACE ${PROJECT_SOURCE_DIR})

# The Standalone app (each plugin's <Name>_Standalone only): JUCE's, with the settings file kept
# under the short name while the window shows the full one.
add_library(MyzelStandalone INTERFACE)
target_sources(MyzelStandalone INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/standalone/StandaloneApp.cpp)
target_compile_definitions(MyzelStandalone INTERFACE JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)

# The bundled typefaces (SIL OFL 1.1, see ui/assets/fonts/OFL.txt): Inter, and JetBrains Mono Regular for code and
# values, one copy for every kit (the family's manual card, the workbench, Inkcap's display). Everything else in the
# UI is drawn procedurally.
juce_add_binary_data(MyzelUiAssets
    HEADER_NAME MyzelAssets.h
    NAMESPACE MyzelAssets
    SOURCES
        ${CMAKE_CURRENT_SOURCE_DIR}/ui/assets/fonts/Inter-Medium.otf
        ${CMAKE_CURRENT_SOURCE_DIR}/ui/assets/fonts/Inter-SemiBold.otf
        ${CMAKE_CURRENT_SOURCE_DIR}/ui/assets/fonts/InterDisplay-Black.otf
        ${CMAKE_CURRENT_SOURCE_DIR}/ui/assets/fonts/JetBrainsMono-Regular.ttf)
set_target_properties(MyzelUiAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

# The UI kit: theme, fonts and the shared widgets.
file(GLOB MYZEL_UI_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/ui/*.cpp)
add_library(MyzelUi INTERFACE)
target_sources(MyzelUi INTERFACE ${MYZEL_UI_SOURCES})
target_link_libraries(MyzelUi INTERFACE
    MyzelCommon
    MyzelPlugin
    MyzelManual
    MyzelUiAssets
    juce::juce_gui_extra
    melatonin_blur)

# The tools lane's workbench kit (ui/workbench): Navy theme, widgets, header, status line, dialog, settings,
# with Inter and JetBrains Mono Medium (SIL OFL 1.1, ui/workbench/assets/fonts/ATTRIBUTION.md; Regular is MyzelUiAssets'). Linked by the
# workbench plugins only; each defines myzel::workbench::brand() (its name and accent).
juce_add_binary_data(MyzelWorkbenchAssets
    HEADER_NAME WorkbenchAssets.h
    NAMESPACE WorkbenchAssets
    SOURCES
        ${CMAKE_CURRENT_SOURCE_DIR}/ui/workbench/assets/fonts/Inter-Regular.ttf
        ${CMAKE_CURRENT_SOURCE_DIR}/ui/workbench/assets/fonts/Inter-Medium.ttf
        ${CMAKE_CURRENT_SOURCE_DIR}/ui/workbench/assets/fonts/Inter-SemiBold.ttf
        ${CMAKE_CURRENT_SOURCE_DIR}/ui/workbench/assets/fonts/JetBrainsMono-Medium.ttf)
set_target_properties(MyzelWorkbenchAssets PROPERTIES POSITION_INDEPENDENT_CODE ON EXCLUDE_FROM_ALL ON)

file(GLOB MYZEL_WORKBENCH_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/ui/workbench/*.cpp)
add_library(MyzelWorkbench INTERFACE)
target_sources(MyzelWorkbench INTERFACE ${MYZEL_WORKBENCH_SOURCES})
target_link_libraries(MyzelWorkbench INTERFACE MyzelUi MyzelWorkbenchAssets)
