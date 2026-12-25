# Developer tools. Each tool is only built when its sources exist.

# Measurement: the plugin's processor, its controls set through the parameters, against the gates of
# PLAN.md (Measurement and quality gates) and the NOTES' rows. The measurements (tests/support) are
# shared with tests/GateTests.cpp.
file(GLOB BASALT_MEASURE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/measure/*.cpp)
if(BASALT_MEASURE_SOURCES)
    file(GLOB BASALT_GATE_SOURCES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/tests/support/*.cpp)
    add_executable(BasaltMeasure ${BASALT_MEASURE_SOURCES} ${BASALT_GATE_SOURCES})
    target_include_directories(BasaltMeasure PRIVATE ${PROJECT_SOURCE_DIR}/tests)
    target_link_libraries(BasaltMeasure PRIVATE BasaltShared MyzelGates)
    myzel_prebuilt_juce(BasaltMeasure test)
    target_compile_definitions(BasaltMeasure PRIVATE
        BASALT_TEST_DATA_DIR="${PROJECT_SOURCE_DIR}/tests")
endif()

# The editor's snapshots: scenes as PNGs, the paint and frame timings, the self-test (src/ui/DESIGN.md,
# Snapshot tool). Opens windows: run it under xvfb-run where there is no display.
file(GLOB BASALT_UI_SNAPSHOT_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/ui_snapshot/*.cpp)
if(BASALT_UI_SNAPSHOT_SOURCES)
    juce_add_console_app(BasaltUiSnapshot PRODUCT_NAME "BasaltUiSnapshot")
    target_sources(BasaltUiSnapshot PRIVATE ${BASALT_UI_SNAPSHOT_SOURCES})
    target_link_libraries(BasaltUiSnapshot PRIVATE BasaltShared)
    myzel_prebuilt_juce(BasaltUiSnapshot console_modal)
endif()
