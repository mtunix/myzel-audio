# Catch2 and include(Catch) come from the root CMakeLists.txt.
# Test names stay ASCII: on Windows ctest hands them to the executable through the ANSI code page.

# Non-plugin JUCE executables on the prebuilt JUCE (myzel_prebuilt_juce, cmake/MyzelJuce.cmake): no
# JucePlugin_* defines exist here, which keeps the processor/DSP code honest about not depending on them.

# Tests tagged [paced] keep time with the wall clock and run alone: beside the other suites on a
# runner with few cores (macOS: three) they underrun. The label lets CI run them apart (ci.yml).
# Only for executables that have such tests.
function(agate_discover_paced_tests target)
    catch_discover_tests(${target} TEST_SPEC "~[paced]" ${ARGN})
    catch_discover_tests(${target} TEST_SPEC "[paced]" ${ARGN} PROPERTIES RUN_SERIAL TRUE LABELS paced)
endfunction()

# Whole-plugin tests: tests/*.cpp, with the helpers in support/.
file(GLOB AGATE_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
file(GLOB AGATE_SUPPORT_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/support/*.cpp)

# Every test executable keeps the user's folders in a temporary folder of its own (env/UserFolders.cpp).
set(AGATE_TEST_ENV ${CMAKE_CURRENT_SOURCE_DIR}/env/UserFolders.cpp)

add_executable(AgateTests ${AGATE_TEST_SOURCES} ${AGATE_SUPPORT_SOURCES} ${AGATE_TEST_ENV})
target_include_directories(AgateTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(AgateTests PRIVATE AgateShared MyzelAllocations MyzelGates Catch2::Catch2WithMain)
myzel_prebuilt_juce(AgateTests test)
target_compile_definitions(AgateTests PRIVATE
    AGATE_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
agate_discover_paced_tests(AgateTests)

# The shared preset kit (common/plugin) alone, without an Agate source: its parameter-only output
# against the golden text recorded before the file-backed kind, and that kind on a stand-in codec.
add_executable(AgateTests_presetkit ${CMAKE_CURRENT_SOURCE_DIR}/kit/PresetKitTests.cpp ${AGATE_TEST_ENV})
target_include_directories(AgateTests_presetkit PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(AgateTests_presetkit PRIVATE AgateJuceConfig MyzelPlugin Catch2::Catch2WithMain)
myzel_prebuilt_juce(AgateTests_presetkit test)
target_compile_definitions(AgateTests_presetkit PRIVATE
    AGATE_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
catch_discover_tests(AgateTests_presetkit TEST_PREFIX "presetkit: ")

# Per-area tests: tests/<area>/*.cpp against that area's own .cpp files only, without the processor.
# Areas meet through header-only contracts and interfaces (src/dsp/engine/INTERFACES.md), so no area
# target compiles another area's sources and a half-written area breaks only its own target; what
# needs the areas together runs in AgateTests and AgateMeasure. A target appears once its test
# folder has sources (reconfigure after adding the first file). `interfaces` has no sources: it
# compiles each contract header alone.
set(AGATE_AREAS interfaces player stream voice engine formats flex analysis build)

function(agate_area_sources area out)
    set(src ${PROJECT_SOURCE_DIR}/src)
    set(files)
    if(area STREQUAL "engine")
        # Engine control: src/dsp/engine without the voice DSP (its own area) and the instrument data,
        # whose .cpp files are the instrument area's and build with formats.
        file(GLOB_RECURSE files CONFIGURE_DEPENDS ${src}/dsp/engine/*.cpp)
        list(FILTER files EXCLUDE REGEX "/dsp/engine/voice/")
        list(FILTER files EXCLUDE REGEX "/dsp/engine/Instrument[^/]*\\.cpp$")
    elseif(area STREQUAL "voice")
        file(GLOB_RECURSE files CONFIGURE_DEPENDS ${src}/dsp/engine/voice/*.cpp)
    elseif(area STREQUAL "formats")
        file(GLOB_RECURSE files CONFIGURE_DEPENDS ${src}/formats/*.cpp ${src}/dsp/engine/Instrument*.cpp)
        # The browser's back end reads names, WAV and AIFF headers and the cache key the analysis area's way.
        list(APPEND files ${src}/dsp/analysis/Names.cpp ${src}/dsp/analysis/Cache.cpp ${src}/dsp/analysis/AudioFile.cpp)
    elseif(area STREQUAL "build")
        # The instrument-building operations over the instrument data and the document; the drop targets
        # and the slicing call the analysis area's steps and are tested in AgateTests (src/dsp/build/NOTES.md).
        file(GLOB_RECURSE files CONFIGURE_DEPENDS ${src}/dsp/build/*.cpp ${src}/formats/*.cpp ${src}/dsp/engine/Instrument*.cpp)
        list(FILTER files EXCLUDE REGEX "/dsp/build/(Drop|QuickSlicing|ClientPort|ZoneAnalysis|FlexRender)\\.cpp$")
        list(FILTER files EXCLUDE REGEX "/formats/Browser[^/]*\\.cpp$")
    elseif(area STREQUAL "flex")
        # The FIFO's plane O is the loader's half-band (src/dsp/flex/NOTES.md, The Flex voice).
        file(GLOB_RECURSE files CONFIGURE_DEPENDS ${src}/dsp/flex/*.cpp)
        list(APPEND files ${src}/dsp/stream/HalfBand.cpp)
    elseif(area STREQUAL "stream")
        # The file reader opens zip entries and SoundFont samples in place (src/formats/NOTES.md, `.agatepack`, SF2 and SF3).
        file(GLOB_RECURSE files CONFIGURE_DEPENDS ${src}/dsp/stream/*.cpp)
        list(APPEND files ${src}/formats/PackZip.cpp ${src}/formats/Fingerprint.cpp ${src}/formats/SoundFontReader.cpp
                          ${src}/formats/SoundFont.cpp ${src}/dsp/engine/InstrumentModel.cpp)
    elseif(NOT area STREQUAL "interfaces")
        file(GLOB_RECURSE files CONFIGURE_DEPENDS ${src}/dsp/${area}/*.cpp)
    endif()
    set(${out} ${files} PARENT_SCOPE)
endfunction()

foreach(area IN LISTS AGATE_AREAS)
    file(GLOB area_tests CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${area}/*.cpp)
    if(NOT area_tests)
        continue()
    endif()

    agate_area_sources(${area} area_sources)
    add_executable(AgateTests_${area} ${area_tests} ${area_sources} ${AGATE_TEST_ENV})
    target_include_directories(AgateTests_${area} PRIVATE
        ${PROJECT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR})
    target_link_libraries(AgateTests_${area} PRIVATE
        AgateJuceConfig MyzelDsp juce::juce_audio_formats juce::juce_dsp Catch2::Catch2WithMain)
    myzel_prebuilt_juce(AgateTests_${area} dsp)
    target_compile_definitions(AgateTests_${area} PRIVATE
        AGATE_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    if(area STREQUAL "stream")
        # The sample store hands finished loads to the message thread (MessageManager::callAsync).
        target_link_libraries(AgateTests_stream PRIVATE juce::juce_events)
    endif()
    if(area STREQUAL "build")
        # The operations' mailbox posts to the message thread; the recorder's tests count allocations.
        target_link_libraries(AgateTests_build PRIVATE juce::juce_events MyzelAllocations)
    endif()
    if(area STREQUAL "flex")
        target_link_libraries(AgateTests_flex PRIVATE AgateBungee MyzelAllocations)
    endif()
    if(area STREQUAL "stream" OR area STREQUAL "engine" OR area STREQUAL "formats")
        target_link_libraries(AgateTests_${area} PRIVATE MyzelAllocations)
    endif()
    if(area STREQUAL "voice")
        target_link_libraries(AgateTests_voice PRIVATE MyzelGates)
    endif()
    if(area STREQUAL "stream" OR area STREQUAL "analysis")
        agate_discover_paced_tests(AgateTests_${area} TEST_PREFIX "${area}: ")
    else()
        catch_discover_tests(AgateTests_${area} TEST_PREFIX "${area}: ")
    endif()
endforeach()
