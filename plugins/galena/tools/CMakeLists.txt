# Developer tools. Each tool is only built when its sources exist.

# Measurement: the plugin's processor, its controls set through the parameters and the oversampling
# state, against the gates of PLAN.md (Measurement and quality gates) with the methods and limits of
# src/dsp/clip/NOTES.md. The measurements (tests/support) are shared with tests/GateTests.cpp.
file(GLOB GALENA_MEASURE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/measure/*.cpp)
if(GALENA_MEASURE_SOURCES)
    file(GLOB GALENA_GATE_SOURCES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/tests/support/*.cpp)
    add_executable(GalenaMeasure ${GALENA_MEASURE_SOURCES} ${GALENA_GATE_SOURCES})
    target_include_directories(GalenaMeasure PRIVATE ${PROJECT_SOURCE_DIR}/tests)
    target_link_libraries(GalenaMeasure PRIVATE GalenaShared)
    target_compile_definitions(GalenaMeasure PRIVATE
        JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=0
        GALENA_TEST_DATA_DIR="${PROJECT_SOURCE_DIR}/tests")
endif()

# The editor's snapshots: scenes as PNGs, the paint and frame timings, the self-test (src/ui/DESIGN.md,
# Snapshot tool). Opens windows: run it under xvfb-run where there is no display.
file(GLOB GALENA_UI_SNAPSHOT_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/ui_snapshot/*.cpp)
if(GALENA_UI_SNAPSHOT_SOURCES)
    juce_add_console_app(GalenaUiSnapshot PRODUCT_NAME "GalenaUiSnapshot")
    target_sources(GalenaUiSnapshot PRIVATE ${GALENA_UI_SNAPSHOT_SOURCES})
    target_link_libraries(GalenaUiSnapshot PRIVATE GalenaShared)
    target_compile_definitions(GalenaUiSnapshot PRIVATE JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=1)
endif()
