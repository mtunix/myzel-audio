# Developer tools. Each tool is only built when its sources exist.

# Measurement: Agate's real engine, and its processor where a gate says so, against the gates of
# PLAN.md (Gates 1-7 and 12) and the area NOTES' rows. The measurements (tests/support) are shared
# with tests/GateTests.cpp.
file(GLOB AGATE_MEASURE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/measure/*.cpp)
if(AGATE_MEASURE_SOURCES)
    file(GLOB AGATE_GATE_SOURCES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/tests/support/*.cpp)
    add_executable(AgateMeasure ${AGATE_MEASURE_SOURCES} ${AGATE_GATE_SOURCES})
    target_include_directories(AgateMeasure PRIVATE ${PROJECT_SOURCE_DIR}/tests)
    target_link_libraries(AgateMeasure PRIVATE AgateShared MyzelAllocations MyzelGates)
    myzel_prebuilt_juce(AgateMeasure test)
    target_compile_definitions(AgateMeasure PRIVATE
        AGATE_TEST_DATA_DIR="${PROJECT_SOURCE_DIR}/tests")
endif()

# The editor's snapshots: scenes as PNGs, the paint and frame timings, the self-test (src/ui/DESIGN.md,
# Snapshot tool). Each view adds its scenes and checks from ui_snapshot/views/<view>/ (recursive glob).
# Opens windows: run it under xvfb-run where there is no display.
file(GLOB_RECURSE AGATE_UI_SNAPSHOT_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/ui_snapshot/*.cpp)
if(AGATE_UI_SNAPSHOT_SOURCES)
    juce_add_console_app(AgateUiSnapshot PRODUCT_NAME "AgateUiSnapshot")
    target_sources(AgateUiSnapshot PRIVATE ${AGATE_UI_SNAPSHOT_SOURCES})
    target_include_directories(AgateUiSnapshot PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/ui_snapshot ${PROJECT_SOURCE_DIR}/tests)
    target_link_libraries(AgateUiSnapshot PRIVATE AgateShared)
    myzel_prebuilt_juce(AgateUiSnapshot console_modal)
    target_compile_definitions(AgateUiSnapshot PRIVATE
        AGATE_TEST_DATA_DIR="${PROJECT_SOURCE_DIR}/tests")
endif()

# The factory content pack (content/README.md): builds, packs and checks the instruments content/factory.py
# specifies, through Agate's analysis, document and pack writers and processor. Built with the tools, run by hand.
file(GLOB AGATE_CONTENT_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/content/*.cpp)
if(AGATE_CONTENT_SOURCES)
    add_executable(AgateContent ${AGATE_CONTENT_SOURCES}
        ${PROJECT_SOURCE_DIR}/tests/support/Analysis.cpp ${PROJECT_SOURCE_DIR}/tests/support/MeasureKit.cpp)
    target_include_directories(AgateContent PRIVATE ${PROJECT_SOURCE_DIR}/tests)
    target_link_libraries(AgateContent PRIVATE AgateShared MyzelGates)
    myzel_prebuilt_juce(AgateContent test)
    target_compile_definitions(AgateContent PRIVATE AGATE_TEST_DATA_DIR="${PROJECT_SOURCE_DIR}/tests")
endif()
