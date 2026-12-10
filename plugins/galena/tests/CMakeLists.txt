# Catch2 and include(Catch) come from the root CMakeLists.txt.

# Non-plugin JUCE executables: no JucePlugin_* defines exist here, which keeps
# the processor/DSP code honest about not depending on them.
set(GALENA_TEST_DEFINITIONS JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=0)

# Whole-plugin tests: tests/*.cpp. The gate measurements (support/*.cpp) are shared with tools/measure.
file(GLOB GALENA_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
file(GLOB GALENA_SUPPORT_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/support/*.cpp)

add_executable(GalenaTests ${GALENA_TEST_SOURCES} ${GALENA_SUPPORT_SOURCES})
target_include_directories(GalenaTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(GalenaTests PRIVATE GalenaShared MyzelAllocations Catch2::Catch2WithMain)
target_compile_definitions(GalenaTests PRIVATE
    ${GALENA_TEST_DEFINITIONS}
    GALENA_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
catch_discover_tests(GalenaTests)
