# Catch2 and include(Catch) come from the root CMakeLists.txt.

# Non-plugin JUCE executables on the prebuilt JUCE (myzel_prebuilt_juce, cmake/MyzelJuce.cmake): no
# JucePlugin_* defines exist here, which keeps the processor/DSP code honest about not depending on them.

# Whole-plugin tests: tests/*.cpp -------------------------------------------
file(GLOB MULBERRY_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)

add_executable(MulberryTests ${MULBERRY_TEST_SOURCES})
target_include_directories(MulberryTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(MulberryTests PRIVATE MulberryShared MyzelAllocations MyzelGates Catch2::Catch2WithMain)
myzel_prebuilt_juce(MulberryTests test)
target_compile_definitions(MulberryTests PRIVATE
    MULBERRY_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
catch_discover_tests(MulberryTests)

# Per-machine tests: tests/machines/<m>/*.cpp ----------------------------------
# Each machine's tests build with Mulberry's DSP only (no JUCE at all), so they build and run
# fast and can be run on their own while a machine is voiced.
file(GLOB_RECURSE MULBERRY_DSP_FRAME_SOURCES CONFIGURE_DEPENDS
    ${PROJECT_SOURCE_DIR}/src/dsp/common/*.cpp
    ${PROJECT_SOURCE_DIR}/src/dsp/chain/*.cpp
    ${PROJECT_SOURCE_DIR}/src/dsp/*.cpp)
file(GLOB_RECURSE MULBERRY_MACHINE_SOURCES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/src/dsp/machines/*.cpp)

foreach(machine clean rack bucket oilcan loop reel drum delta)
    file(GLOB_RECURSE machine_tests CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/machines/${machine}/*.cpp)
    if(NOT machine_tests)
        continue()
    endif()

    set(target MulberryTests_${machine})
    add_executable(${target} ${machine_tests} ${MULBERRY_DSP_FRAME_SOURCES} ${MULBERRY_MACHINE_SOURCES})
    target_include_directories(${target} PRIVATE ${PROJECT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR})
    target_link_libraries(${target} PRIVATE
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
        MyzelGates
        Catch2::Catch2WithMain)
    target_compile_definitions(${target} PRIVATE MULBERRY_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    catch_discover_tests(${target} TEST_PREFIX "${machine}: ")
endforeach()

# Delta's independent Python reference against the C++ core, where Python 3 has NumPy (skipped otherwise).
find_package(Python3 COMPONENTS Interpreter)
if(TARGET MulberryTests_delta AND Python3_Interpreter_FOUND)
    execute_process(COMMAND ${Python3_EXECUTABLE} -c "import numpy" RESULT_VARIABLE MULBERRY_NUMPY_MISSING
                    OUTPUT_QUIET ERROR_QUIET)
    if(MULBERRY_NUMPY_MISSING EQUAL 0)
        set(reference_dir ${CMAKE_CURRENT_SOURCE_DIR}/machines/delta/validation)
        add_test(NAME "delta: the machine core matches delta_reference.py"
                 COMMAND ${CMAKE_COMMAND}
                         -DTESTS=$<TARGET_FILE:MulberryTests_delta>
                         -DPYTHON=${Python3_EXECUTABLE}
                         -DSCRIPT=${reference_dir}/delta_reference.py
                         -DDUMP_DIR=${CMAKE_CURRENT_BINARY_DIR}/delta_reference
                         -P ${reference_dir}/run_reference.cmake)
    else()
        message(STATUS "Mulberry: NumPy not found, Delta's Python reference test is skipped")
    endif()
endif()

# Drive stage tests: tests/drive/*.cpp, the stage alone (no JUCE).
file(GLOB MULBERRY_DRIVE_TESTS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/drive/*.cpp)
if(MULBERRY_DRIVE_TESTS)
    add_executable(MulberryTests_drive ${MULBERRY_DRIVE_TESTS} ${MULBERRY_DSP_FRAME_SOURCES} ${MULBERRY_MACHINE_SOURCES})
    target_include_directories(MulberryTests_drive PRIVATE ${PROJECT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR})
    target_link_libraries(MulberryTests_drive PRIVATE
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
        MyzelGates
        Catch2::Catch2WithMain)
    catch_discover_tests(MulberryTests_drive TEST_PREFIX "drive: ")
endif()
