# Catch2 and include(Catch) come from the root CMakeLists.txt.

# Non-plugin JUCE executables: no JucePlugin_* defines exist here, which keeps
# the processor/DSP code honest about not depending on them.
set(CALCITE_TEST_DEFINITIONS JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=0)

# Both plugins in one executable, as a host has them: tests/*.cpp, helpers in tests/support.
file(GLOB CALCITE_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)

add_executable(CalciteTests ${CALCITE_TEST_SOURCES})
target_include_directories(CalciteTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(CalciteTests PRIVATE CalciteTapShared CalciteSwitchShared MyzelAllocations Catch2::Catch2WithMain)
target_compile_definitions(CalciteTests PRIVATE
    ${CALCITE_TEST_DEFINITIONS}
    CALCITE_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
catch_discover_tests(CalciteTests)
