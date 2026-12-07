# Developer tools. Each tool is only built when its sources exist.

# Measurement: Agate's real engine, and its processor where a gate says so, against the gates of
# PLAN.md (Gates 1-7 and 12) and the area NOTES' rows. The measurements (tests/support) are shared
# with tests/GateTests.cpp.
file(GLOB AGATE_MEASURE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/measure/*.cpp)
if(AGATE_MEASURE_SOURCES)
    file(GLOB AGATE_GATE_SOURCES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/tests/support/*.cpp)
    add_executable(AgateMeasure ${AGATE_MEASURE_SOURCES} ${AGATE_GATE_SOURCES})
    target_include_directories(AgateMeasure PRIVATE ${PROJECT_SOURCE_DIR}/tests)
    target_link_libraries(AgateMeasure PRIVATE AgateShared MyzelAllocations)
    target_compile_definitions(AgateMeasure PRIVATE
        JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=0
        AGATE_TEST_DATA_DIR="${PROJECT_SOURCE_DIR}/tests")
endif()
