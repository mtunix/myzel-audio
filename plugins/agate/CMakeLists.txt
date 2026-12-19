# Agate: built from the repository root (see ../../CMakeLists.txt), which sets up the
# dependencies, the shared compile settings and the MYZEL_* options. Layout and targets:
# cmake/MyzelPlugin.cmake.
#   src/dsp/player          the sample player and its interpolation tiers (NOTES.md)
#   src/dsp/stream          the preloaded heads, the loader pool and its rings (NOTES.md)
#   src/dsp/engine          groups, zones, voices, filters, envelopes, LFOs, the matrix (NOTES.md)
#   src/dsp/flex            time-stretch per zone and slice (NOTES.md)
#   src/dsp/analysis        root key, loudness, auto-loop, onsets: worker-thread jobs (NOTES.md)
#   src/formats             .agate, .agatepack and the importers and exporters (NOTES.md)
#   src/plugin              processor, parameters, buses, session state; the hosting notes (NOTES.md)
#   src/ui                  the workbench editor; src/ui/views/<view> one folder per view (DESIGN.md)
#   tools/ui_snapshot       AgateUiSnapshot: the editor's scenes, timings and self-test
project(Agate VERSION 0.1.0 LANGUAGES C CXX)

# The audio and the file formats both build into AgateDsp (no GUI), so the tests and tools reach them
# without the processor.
file(GLOB_RECURSE AGATE_DSP_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/dsp/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/formats/*.cpp)

# Code Agte is provisional until the name screen (PLAN.md, Open 1). KEYBOARD_FOCUS: the browser's search, typed
# values and the keyboard strip take keys (src/ui/DESIGN.md, Accessibility and focus).
myzel_add_plugin(Agate
    TYPE Sampler
    CODE Agte
    INSTRUMENT
    KEYBOARD_FOCUS
    VST3_CATEGORIES Instrument Sampler
    CLAP_FEATURES instrument sampler stereo
    DSP_SOURCES ${AGATE_DSP_SOURCES}
    DSP_LIBRARIES AgateBungee)

# The tools lane's workbench kit (common/ui/workbench): the editor's widgets, header and theme.
target_link_libraries(AgateShared INTERFACE MyzelWorkbench)

# The processor marks the Record input as not main for CLAP (src/plugin/NOTES.md, Buses), which needs
# the extensions' interface in the processor, its tests and its tools as well as in the CLAP target.
target_link_libraries(AgateShared INTERFACE clap_juce_extensions)

# Bungee, Flex's time-stretcher (src/dsp/flex/NOTES.md, Build): its own CMake builds a shared library
# and needs CMake 3.30, so Agate compiles the sources as a static target. Only Eigen of its
# submodules; cxxopts is for Bungee's command line. PFFFT comes from Bungee's org mirror at the
# submodule's commit: this commit's submodule URL points at a deactivated Bitbucket workspace.
CPMAddPackage(
    NAME bungee
    GITHUB_REPOSITORY bungee-audio-stretch/bungee
    GIT_TAG 61f52bf34be577d189d388772ddfa3696dee77d8
    GIT_SUBMODULES "submodules/eigen"
    DOWNLOAD_ONLY YES)
CPMAddPackage(
    NAME pffft
    GITHUB_REPOSITORY bungee-audio-stretch/pffft
    GIT_TAG 02fe7715a5bf8bfd914681c53429600f94e0f536
    DOWNLOAD_ONLY YES)

add_library(AgatePffft STATIC
    ${pffft_SOURCE_DIR}/pffft.c
    ${pffft_SOURCE_DIR}/fftpack.c)
target_compile_options(AgatePffft PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang,AppleClang>:-ffast-math -fno-finite-math-only>
    $<$<C_COMPILER_ID:MSVC>:/fp:fast>)
# MSVC's math.h declares M_PI only with this.
target_compile_definitions(AgatePffft PRIVATE $<$<C_COMPILER_ID:MSVC>:_USE_MATH_DEFINES>)

file(GLOB AGATE_BUNGEE_SOURCES ${bungee_SOURCE_DIR}/src/*.cpp)
add_library(AgateBungee STATIC ${AGATE_BUNGEE_SOURCES})
target_compile_features(AgateBungee PUBLIC cxx_std_20)
target_include_directories(AgateBungee
    PUBLIC ${bungee_SOURCE_DIR}
    PRIVATE ${bungee_SOURCE_DIR}/submodules/eigen ${pffft_SOURCE_DIR})
# Empty BUNGEE_VISIBILITY: static, so no export attribute; the users of Bungee.h see the same.
target_compile_definitions(AgateBungee
    PUBLIC BUNGEE_VISIBILITY=
    PRIVATE BUNGEE_SELF_TEST=0 eigen_assert=BUNGEE_ASSERT1 EIGEN_DONT_PARALLELIZE=1 EIGEN_MPL2_ONLY)
set_source_files_properties(${bungee_SOURCE_DIR}/src/version.cpp PROPERTIES COMPILE_DEFINITIONS BUNGEE_VERSION="61f52bf")
target_compile_options(AgateBungee PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-fwrapv>
    $<$<CXX_COMPILER_ID:MSVC>:/permissive- /Zc:preprocessor>)
target_link_libraries(AgateBungee PRIVATE AgatePffft)
