cmake_minimum_required(VERSION 3.25)

# Myzel Audio: every plugin in one build. Each plugin lives in plugins/<name>/ and
# brings its own project() (name and version); dependencies and compile settings
# shared by all plugins are set up here once.
project(MyzelAudio LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(MYZEL_ALL_PLUGINS agate basalt calcite cerulean galena halite inkcap mulberry spinel umber viridian)
set(MYZEL_PLUGINS "${MYZEL_ALL_PLUGINS}" CACHE STRING
    "Plugins to build, semicolon-separated (default: all of ${MYZEL_ALL_PLUGINS})")

option(MYZEL_BUILD_TESTS "Build the Catch2 test suites" ON)
option(MYZEL_BUILD_TOOLS "Build developer tools (measurement, calibration, UI snapshot)" ON)
option(MYZEL_ENABLE_LTO "Link-time optimisation (slow links; for release builds)" ON)
option(MYZEL_COPY_PLUGINS "Install built plugins into ~/.vst3, ~/.lv2, ~/.clap after building" OFF)
option(MYZEL_BUILD_DEMOS "Build the website's audio demo renderers (tools/demos)" OFF)
option(MYZEL_STATIC_RUNTIME "Link libstdc++ and libgcc statically (Linux release builds)" OFF)
option(MYZEL_CCACHE "Compile through ccache when it is installed" ON)
option(MYZEL_LOG_TRACK_INFO "Diagnostic build: log what CLAP hosts report about the track to ~/myzel-track-info.log" OFF)

if(MYZEL_LOG_TRACK_INFO)
    message(WARNING "MYZEL_LOG_TRACK_INFO is ON: this diagnostic build writes ~/myzel-track-info.log. Never release it.")
endif()

# Vendor identity, used by every plugin's juce_add_plugin().
set(MYZEL_COMPANY_NAME "Myzel Audio")
set(MYZEL_ID_PREFIX "com.myzelaudio")  # bundle and CLAP IDs: com.myzelaudio.<plugin>
set(MYZEL_LV2_PREFIX "urn:myzelaudio")  # LV2 URIs: urn:myzelaudio:<plugin>
set(MYZEL_MANUFACTURER_CODE Myzl)
set(MYZEL_REPOSITORY_URL "https://github.com/mtunix/myzel-audio")  # the manuals online: <url>/blob/<ref>/plugins/<plugin>/docs/MANUAL.md

# release.yml sets release-<suite>, so an installed plugin opens the manual it was built with.
set(MYZEL_MANUAL_REF dev CACHE STRING "Branch or tag the plugins' manual links read (release builds: release-<suite version>)")
if(NOT MYZEL_MANUAL_REF MATCHES "^[A-Za-z0-9._/-]+$")
    message(FATAL_ERROR "MYZEL_MANUAL_REF '${MYZEL_MANUAL_REF}' is no branch or tag name (letters, digits, . _ / -)")
endif()

foreach(plugin IN LISTS MYZEL_PLUGINS)
    if(NOT plugin IN_LIST MYZEL_ALL_PLUGINS)
        message(FATAL_ERROR "Unknown plugin '${plugin}' in MYZEL_PLUGINS (known: ${MYZEL_ALL_PLUGINS})")
    endif()
endforeach()

# Before any target exists: a target takes its launcher when it is created. Ninja and Makefiles only.
if(MYZEL_CCACHE AND NOT CMAKE_CXX_COMPILER_LAUNCHER)
    find_program(MYZEL_CCACHE_PROGRAM ccache)
    if(MYZEL_CCACHE_PROGRAM)
        set(CMAKE_C_COMPILER_LAUNCHER ${MYZEL_CCACHE_PROGRAM})
        set(CMAKE_CXX_COMPILER_LAUNCHER ${MYZEL_CCACHE_PROGRAM})
    endif()
endif()

# Dependencies ----------------------------------------------------------------
# Set CPM_SOURCE_CACHE (e.g. ~/.cache/CPM) to share downloads between build dirs.
include(cmake/CPM.cmake)

# juce-lv2-wrapper.patch: the LV2 wrapper reset the bypass parameter from lv2:enabled on every block (#39; still in
# JUCE's develop), on Linux it created and deleted the plugin on the host's thread while the message
# thread was at work on it (#118), it never answered patch:Get, so REAPER showed 0 for every untouched
# parameter, it told the plugin no song position, and activate() kept what had played before.
# juce-x11-host-keys.patch, for Linux: an embedded editor kept every key after a click, so the host's own (Space for the
# transport) did nothing; those the editor has no use for go on to the host.
# CPM keys the patched copy by the patches' paths, not their contents: a changed patch takes a new file name.
set(juce_patch ${CMAKE_CURRENT_SOURCE_DIR}/cmake/patches/juce-lv2-wrapper.patch)
if(CMAKE_HOST_WIN32)
    # Git for Windows' patch first: Strawberry Perl's 2.5.9, often earlier on PATH, crashes on it.
    # --binary keeps the patch's CRLF lines; without it Windows patch strips them and every hunk fails.
    find_package(Git QUIET)
    if(GIT_EXECUTABLE)
        get_filename_component(git_dir "${GIT_EXECUTABLE}" DIRECTORY)
        find_program(PATCH_EXECUTABLE patch
            HINTS "${git_dir}/../usr/bin" "${git_dir}/../../usr/bin"
            NO_DEFAULT_PATH)
    endif()
    find_program(PATCH_EXECUTABLE patch REQUIRED)
    set(juce_patch_args PATCH_COMMAND "${PATCH_EXECUTABLE}" -p1 --binary -i "${juce_patch}")
else()
    set(juce_patch_args PATCHES "${juce_patch}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/patches/juce-x11-host-keys.patch")
endif()

CPMAddPackage(
    NAME JUCE
    GITHUB_REPOSITORY juce-framework/JUCE
    GIT_TAG 9.0.5
    GIT_SHALLOW ON
    ${juce_patch_args})

CPMAddPackage(
    NAME clap-juce-extensions
    GITHUB_REPOSITORY free-audio/clap-juce-extensions
    GIT_TAG 6bde108329ff9fc24404b79b8b397261a75cf6a8
    GIT_SUBMODULES "clap-libs/clap" "clap-libs/clap-helpers")

CPMAddPackage(
    NAME melatonin_blur
    GITHUB_REPOSITORY sudara/melatonin_blur
    GIT_TAG fcc18578d9db3f9400c74ee1bb2eb1070ee959f9
    DOWNLOAD_ONLY YES)

if("umber" IN_LIST MYZEL_PLUGINS)
    CPMAddPackage(
        NAME chowdsp_wdf
        GITHUB_REPOSITORY Chowdhury-DSP/chowdsp_wdf
        GIT_TAG 43bcd295e8403de913f9966f4fd7ff9d17c9f1a5)
endif()

if(MYZEL_BUILD_TESTS)
    CPMAddPackage(
        NAME Catch2
        GITHUB_REPOSITORY catchorg/Catch2
        VERSION 3.16.1
        GIT_SHALLOW ON)

    list(APPEND CMAKE_MODULE_PATH ${Catch2_SOURCE_DIR}/extras)
    include(Catch)
    enable_testing()
endif()

# JUCE derives a module's name from its directory, but the CPM cache uses hashed
# directory names, so expose the module under its real name.
set(MYZEL_MODULES_DIR ${CMAKE_BINARY_DIR}/juce_modules)
file(MAKE_DIRECTORY ${MYZEL_MODULES_DIR})
file(CREATE_LINK ${melatonin_blur_SOURCE_DIR} ${MYZEL_MODULES_DIR}/melatonin_blur SYMBOLIC COPY_ON_ERROR)
juce_add_module(${MYZEL_MODULES_DIR}/melatonin_blur)

# Compile settings shared by every plugin ----------------------------------------
add_library(MyzelJuceConfig INTERFACE)

target_compile_definitions(MyzelJuceConfig INTERFACE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

if(UNIX AND NOT APPLE)
    target_compile_definitions(MyzelJuceConfig INTERFACE JUCE_JACK=1 JUCE_ALSA=1)
endif()

target_link_libraries(MyzelJuceConfig INTERFACE
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)

# Clang fuses a * b + c into FMAs by default on arm64, which breaks the bit-exact identity tests and
# rounds differently from GCC on x86-64 and MSVC; every target below (plugins, tests, tools) rounds
# each operation.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    add_compile_options(-ffp-contract=off)
endif()

# GCC 13 at -O3 clears doubles through an MMX register and leaves the x87 stack marked in use, so the
# host's next long double or fmod can come out NaN. SSE2 covers everything MMX did.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
    add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:-mno-mmx>)
endif()

# The Linux release runs on distros older than its compiler: it carries its own C++ runtime, with the
# symbols hidden so a host that loads its own libstdc++ cannot bind to ours (installer/PLAN.md).
if(MYZEL_STATIC_RUNTIME)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        message(FATAL_ERROR "MYZEL_STATIC_RUNTIME needs Linux with GCC or Clang")
    endif()
    add_link_options(-static-libstdc++ -static-libgcc LINKER:--exclude-libs,ALL)
endif()

if(MYZEL_ENABLE_LTO)
    target_link_libraries(MyzelJuceConfig INTERFACE juce::juce_recommended_lto_flags)
endif()

include(cmake/MyzelJuce.cmake)

# Shared code -----------------------------------------------------------------
add_subdirectory(common)
include(cmake/MyzelPlugin.cmake)

# Each plugin's "<Name> LV2 bypass", "LV2 values" and "LV2 transport" tests, and Mulberry's and Umber's "LV2 lifecycle", load the LV2 binary with dlopen (Linux).
if(MYZEL_BUILD_TESTS AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_subdirectory(tools/lv2host)
    set(MYZEL_LV2_LIFECYCLE_PLUGINS Mulberry Umber)
    set(MYZEL_LV2_NO_PARAMETERS CalciteTap)
    # A Tap plays nothing out, and a sampler nothing without a sample: no sound to compare.
    set(MYZEL_LV2_SILENT_PLUGINS CalciteTap Agate)
    # What makes a plugin's sound follow the song position.
    set(MYZEL_LV2_POSITION_Inkcap damage=100 chaos=100 glitchOn=1 glitchAmount=100)
    set(MYZEL_LV2_POSITION_Mulberry machine=0 sync=1 paramB=100 mix=100)
endif()

# Plugins ---------------------------------------------------------------------
foreach(plugin IN LISTS MYZEL_PLUGINS)
    add_subdirectory(plugins/${plugin})
endforeach()

# Catch test and section names stay ASCII (common/DESIGN.md): Windows re-encodes the rest between ctest
# and Catch, so the test matches nothing there. Checked here so a Linux run catches it.
if(MYZEL_BUILD_TESTS)
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        list(TRANSFORM MYZEL_PLUGINS PREPEND plugins/ OUTPUT_VARIABLE myzel_test_name_dirs)
        add_test(NAME "test names are ASCII"
                 COMMAND ${Python3_EXECUTABLE} tools/check_test_names.py common ${myzel_test_name_dirs}
                 WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
        # release.py check's manual links (docs/MANUALS.md): its fixtures, and the repository's maps.
        add_test(NAME "release.py manual links"
                 COMMAND ${Python3_EXECUTABLE} -B tools/release_test.py
                 WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
    else()
        message(STATUS "Python 3 not found: the ASCII test-name check and release.py's manual-link tests are skipped")
    endif()
endif()

if(MYZEL_BUILD_DEMOS)
    add_subdirectory(tools/demos)
endif()
