# Catch2 and include(Catch) come from the root CMakeLists.txt.

# Non-plugin JUCE executables on the prebuilt JUCE (myzel_prebuilt_juce, cmake/MyzelJuce.cmake): no
# JucePlugin_* defines exist here, which keeps the processor/DSP code honest about not depending on them.

# Whole-plugin tests: tests/*.cpp. The gate measurements (support/*.cpp) are shared with tools/measure.
file(GLOB GALENA_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
file(GLOB GALENA_SUPPORT_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/support/*.cpp)

add_executable(GalenaTests ${GALENA_TEST_SOURCES} ${GALENA_SUPPORT_SOURCES})
target_include_directories(GalenaTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(GalenaTests PRIVATE GalenaShared MyzelAllocations MyzelGates Catch2::Catch2WithMain)
myzel_prebuilt_juce(GalenaTests test)
target_compile_definitions(GalenaTests PRIVATE
    GALENA_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
catch_discover_tests(GalenaTests)
