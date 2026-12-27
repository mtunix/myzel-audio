# myzel_add_plugin(<Name>
#     TYPE <type>                         # hosts show "<Name> <type>", e.g. Cerulean Reverb
#     | PLUGIN_NAME <name>                # or exactly this name, e.g. "Calcite Tap" for target CalciteTap
#     CODE <four characters>              # PLUGIN_CODE: never change it, hosts identify the plugin by it
#     VST3_CATEGORIES <categories...>
#     CLAP_FEATURES <features...>
#     [LV2_CLASS <class>]                 # lv2:<class> in the manifest, e.g. DynamicsPlugin (default: JUCE's lv2:Plugin)
#     [DSP_SOURCES <files...>]            # default: every src/dsp/**/*.cpp
#     [DSP_LIBRARIES <targets...>]
#     [DSP_DEFINITIONS <definitions...>]
#     [PLUGIN_DIR <dir>]                  # processor sources and PluginEntry.cpp (default: src/plugin)
#     [UI_DIR <dir>]                      # editor sources (default: src/ui)
#     [INSTRUMENT]                        # an instrument: MIDI in, VST3 Instrument, LV2 InstrumentPlugin, AU aumu
#     [NO_STANDALONE]                     # VST3, LV2, CLAP (and AU) only
#     [KEYBOARD_FOCUS]                    # the editor takes keys from the host (typing, a key bound in it)
#     [GENERIC_EDITOR])                   # JUCE's generic editor: no kit UI (it needs the plugin's ui/Theme.cpp)
#
# INSTRUMENT sets IS_SYNTH and NEEDS_MIDI_INPUT; JUCE then puts Instrument first in the VST3
# categories, makes the LV2 class InstrumentPlugin unless LV2_CLASS names another, and registers the
# AU as aumu (an effect is aufx). CLAP takes its type from CLAP_FEATURES, which for an instrument
# start with `instrument`. Extra output buses are the processor's (BusesProperties), not the CMake's.
#
# TYPE goes into PLUGIN_NAME, the name hosts show ("<Name> <type>"); <Name> stays PRODUCT_NAME, so file
# names, IDs, the JACK and ALSA MIDI clients and the Standalone's settings file keep it. tools/stage.sh
# records PLUGIN_NAME from the built VST3 for the installers' display names.
#
# Called from a plugin's CMakeLists.txt after its project(), which sets the name and version. A folder
# that holds two plugins (Calcite's Tap and Switch) calls it once for each, with its own PLUGIN_DIR;
# src/dsp is then compiled into both, and tests/ and tools/ are added once, by the first call.
# Creates, for a plugin in plugins/<name>/:
#   <Name>JuceConfig  compile settings, with <NAME>_VERSION_STRING
#   <Name>Dsp         src/dsp (no GUI)
#   <Name>Shared      processor + DSP + UI (PLUGIN_DIR, UI_DIR, the common/ kit) and the manual, for the
#                     plugin, its tests and its tools
#   <Project>Manual   the folder's docs/MANUAL.md and src/ui/ManualMap.tsv, embedded (none without a manual),
#                     with MYZEL_MANUAL_REF for the online link (common/DESIGN.md, Manual); each format's
#                     binary keeps it through MyzelManualKeep
#   <Name>            the plugin: VST3, LV2, CLAP and Standalone (plus AU on Apple), vendor IDs from the
#                     root CMakeLists.txt
# and adds tools/ and tests/ when MYZEL_BUILD_TOOLS / MYZEL_BUILD_TESTS ask for them. Their executables
# link JUCE with myzel_prebuilt_juce() (cmake/MyzelJuce.cmake) rather than compiling it each.
function(myzel_add_plugin name)
    cmake_parse_arguments (ARG "GENERIC_EDITOR;INSTRUMENT;NO_STANDALONE;KEYBOARD_FOCUS" "TYPE;PLUGIN_NAME;CODE;LV2_CLASS;PLUGIN_DIR;UI_DIR" "VST3_CATEGORIES;CLAP_FEATURES;DSP_SOURCES;DSP_LIBRARIES;DSP_DEFINITIONS" ${ARGN})
    if(ARG_TYPE AND ARG_PLUGIN_NAME)
        message(FATAL_ERROR "myzel_add_plugin(${name}): TYPE or PLUGIN_NAME, not both")
    elseif(ARG_TYPE)
        set(plugin_name "${name} ${ARG_TYPE}")
    elseif(ARG_PLUGIN_NAME)
        set(plugin_name "${ARG_PLUGIN_NAME}")
    else()
        message(FATAL_ERROR "myzel_add_plugin(${name}): TYPE is required (hosts show \"${name} <type>\")")
    endif()
    if(NOT ARG_PLUGIN_DIR)
        set(ARG_PLUGIN_DIR src/plugin)
    endif()
    if(NOT ARG_UI_DIR)
        set(ARG_UI_DIR src/ui)
    endif()

    string(TOUPPER "${name}" upper)
    string(TOLOWER "${name}" lower)
    set(dir ${CMAKE_CURRENT_SOURCE_DIR})

    add_library(${name}JuceConfig INTERFACE)
    target_compile_definitions(${name}JuceConfig INTERFACE ${upper}_VERSION_STRING="${PROJECT_VERSION}")
    target_link_libraries(${name}JuceConfig INTERFACE MyzelJuceConfig)

    # DSP (no GUI)
    if(NOT ARG_DSP_SOURCES)
        file(GLOB_RECURSE ARG_DSP_SOURCES CONFIGURE_DEPENDS ${dir}/src/dsp/*.cpp)
    endif()

    add_library(${name}Dsp INTERFACE)
    target_sources(${name}Dsp INTERFACE ${ARG_DSP_SOURCES})
    target_include_directories(${name}Dsp INTERFACE ${dir}/src)
    target_link_libraries(${name}Dsp INTERFACE ${name}JuceConfig MyzelDsp juce::juce_dsp ${ARG_DSP_LIBRARIES})
    target_compile_definitions(${name}Dsp INTERFACE ${ARG_DSP_DEFINITIONS})

    # Processor + DSP + UI
    file(GLOB_RECURSE ui_sources CONFIGURE_DEPENDS ${dir}/${ARG_UI_DIR}/*.cpp)
    file(GLOB plugin_sources CONFIGURE_DEPENDS ${dir}/${ARG_PLUGIN_DIR}/*.cpp)
    list(REMOVE_ITEM plugin_sources ${dir}/${ARG_PLUGIN_DIR}/PluginEntry.cpp)   # plugin targets only

    # The manual (common/DESIGN.md, Manual): docs/MANUAL.md and src/ui/ManualMap.tsv, once per folder.
    set(manual ${PROJECT_NAME}Manual)
    if(NOT TARGET ${manual})
        get_filename_component(MANUAL_PLUGIN ${dir} NAME)
        set(map ${dir}/src/ui/ManualMap.tsv)
        # Globbed so that a manual or a map added later reconfigures the build.
        file(GLOB manual_md CONFIGURE_DEPENDS ${dir}/docs/MANUAL.md)
        file(GLOB manual_map CONFIGURE_DEPENDS ${map})
        if(manual_md)
            if(NOT manual_map)
                message(FATAL_ERROR "${dir}/docs/MANUAL.md needs ${map} (docs/MANUALS.md)")
            endif()
            # A namespace of its own, beside the kit's fonts and the plugin's own binary data.
            juce_add_binary_data(${manual}Data
                HEADER_NAME ${manual}Data.h
                NAMESPACE ${manual}Data
                SOURCES ${dir}/docs/MANUAL.md ${map})
            set(MANUAL_INCLUDE "#include <${manual}Data.h>")
            set(MANUAL_MARKDOWN "{ ${manual}Data::MANUAL_md, (std::size_t) ${manual}Data::MANUAL_mdSize }")
            set(MANUAL_MAP "{ ${manual}Data::ManualMap_tsv, (std::size_t) ${manual}Data::ManualMap_tsvSize }")
        else()
            set(MANUAL_INCLUDE "")
            set(MANUAL_MARKDOWN "{}")
            set(MANUAL_MAP "{}")
        endif()
        configure_file(${CMAKE_SOURCE_DIR}/cmake/ManualEmbedded.cpp.in ${CMAKE_CURRENT_BINARY_DIR}/${manual}.cpp @ONLY)
        add_library(${manual} STATIC ${CMAKE_CURRENT_BINARY_DIR}/${manual}.cpp)
        target_include_directories(${manual} PRIVATE ${CMAKE_SOURCE_DIR})
        target_compile_features(${manual} PRIVATE cxx_std_20)
        if(TARGET ${manual}Data)
            target_link_libraries(${manual} PRIVATE ${manual}Data)
        endif()
    endif()

    add_library(${name}Shared INTERFACE)
    target_sources(${name}Shared INTERFACE ${plugin_sources} ${ui_sources})
    target_link_libraries(${name}Shared INTERFACE ${manual} MyzelManual)
    if(ARG_GENERIC_EDITOR)
        target_link_libraries(${name}Shared INTERFACE ${name}Dsp MyzelPlugin juce::juce_audio_utils)
    else()
        target_link_libraries(${name}Shared INTERFACE ${name}Dsp MyzelPlugin MyzelUi juce::juce_audio_utils melatonin_blur)
    endif()

    # The plugin
    set(lv2_class)
    if(ARG_LV2_CLASS)
        set(lv2_class LV2_PLUGIN_CLASS ${ARG_LV2_CLASS})
    endif()

    # Without it JUCE's macOS wrappers refuse the editor keys (a text field, a key bound in the editor).
    set(keyboard_focus FALSE)
    if(ARG_KEYBOARD_FOCUS)
        set(keyboard_focus TRUE)
    endif()

    set(is_instrument FALSE)
    if(ARG_INSTRUMENT)
        set(is_instrument TRUE)
    endif()

    # AU identity is PLUGIN_MANUFACTURER_CODE + PLUGIN_CODE; effects register as aufx, instruments as aumu
    # (JUCE's defaults).
    set(formats VST3 LV2)
    if(NOT ARG_NO_STANDALONE)
        list(APPEND formats Standalone)
    endif()
    if(APPLE)
        list(APPEND formats AU)
    endif()

    juce_add_plugin(${name}
        PRODUCT_NAME "${name}"
        PLUGIN_NAME "${plugin_name}"
        COMPANY_NAME "${MYZEL_COMPANY_NAME}"
        BUNDLE_ID "${MYZEL_ID_PREFIX}.${lower}"
        PLUGIN_MANUFACTURER_CODE ${MYZEL_MANUFACTURER_CODE}
        PLUGIN_CODE ${ARG_CODE}
        FORMATS ${formats}
        LV2URI "${MYZEL_LV2_PREFIX}:${lower}"
        IS_SYNTH ${is_instrument}
        NEEDS_MIDI_INPUT ${is_instrument}
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS ${keyboard_focus}
        VST3_CATEGORIES ${ARG_VST3_CATEGORIES}
        ${lv2_class}
        COPY_PLUGIN_AFTER_BUILD ${MYZEL_COPY_PLUGINS})

    target_sources(${name} PRIVATE ${dir}/${ARG_PLUGIN_DIR}/PluginEntry.cpp)
    target_link_libraries(${name} PRIVATE ${name}Shared)

    # JUCE would name the JACK client, the ALSA MIDI client and the Standalone's settings file after
    # PLUGIN_NAME; they keep the short name, so patchbay and MIDI connections and the Standalone's
    # audio setup and last state survive. JUCE writes `return JUCE_ALSA_MIDI_NAME` with no semicolon.
    if(NOT ARG_NO_STANDALONE)
        target_compile_definitions(${name} PRIVATE JUCE_JACK_CLIENT_NAME="${name}")
        if(UNIX AND NOT APPLE)
            target_compile_definitions(${name} PRIVATE "JUCE_ALSA_MIDI_NAME=\"${name}\"\;")
        endif()
        target_link_libraries(${name}_Standalone PRIVATE MyzelStandalone)
        target_compile_definitions(${name}_Standalone PRIVATE MYZEL_PRODUCT_NAME="${name}")
    endif()

    clap_juce_extensions_plugin(TARGET ${name}
        CLAP_ID "${MYZEL_ID_PREFIX}.${lower}"
        CLAP_FEATURES ${ARG_CLAP_FEATURES}
        CLAP_PROCESS_EVENTS_RESOLUTION_SAMPLES 64)

    # Each format's binary links MyzelManualKeep's object itself: the shared code is an archive, and nothing in
    # it calls the manual until an editor shows it, so the linker would leave the manual out.
    get_target_property(formats_built ${name} JUCE_ACTIVE_PLUGIN_TARGETS)
    foreach(format_target IN LISTS formats_built ITEMS ${name}_CLAP)
        target_sources(${format_target} PRIVATE $<TARGET_OBJECTS:MyzelManualKeep>)
    endforeach()

    if(MYZEL_COPY_PLUGINS)
        add_custom_command(TARGET ${name}_CLAP POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "$ENV{HOME}/.clap"
            COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:${name}_CLAP>" "$ENV{HOME}/.clap/"
            VERBATIM)
    endif()

    if(TARGET MyzelLv2Bypass)
        add_test(NAME "${name} LV2 bypass" COMMAND MyzelLv2Bypass "$<TARGET_FILE:${name}_LV2>")
        set_tests_properties("${name} LV2 bypass" PROPERTIES SKIP_RETURN_CODE 77)

        add_test(NAME "${name} LV2 values" COMMAND MyzelLv2Bypass --values "$<TARGET_FILE:${name}_LV2>")
        if(name IN_LIST MYZEL_LV2_NO_PARAMETERS)
            set_tests_properties("${name} LV2 values" PROPERTIES SKIP_RETURN_CODE 77)
        endif()

        if(DEFINED MYZEL_LV2_POSITION_${name})
            add_test(NAME "${name} LV2 transport" COMMAND MyzelLv2Bypass --position "$<TARGET_FILE:${name}_LV2>" ${MYZEL_LV2_POSITION_${name}})
        else()
            add_test(NAME "${name} LV2 transport" COMMAND MyzelLv2Bypass --transport "$<TARGET_FILE:${name}_LV2>")
        endif()
        if(name IN_LIST MYZEL_LV2_SILENT_PLUGINS)
            set_tests_properties("${name} LV2 transport" PROPERTIES SKIP_RETURN_CODE 77)
        endif()

        # Instances that find each other through shared memory (Spinel, Calcite) must not meet another test's.
        set_tests_properties("${name} LV2 bypass" "${name} LV2 values" "${name} LV2 transport" PROPERTIES RESOURCE_LOCK "${PROJECT_NAME} LV2")

        # JUCE's wrapper is the same in every plugin: two of them are enough.
        if(name IN_LIST MYZEL_LV2_LIFECYCLE_PLUGINS)
            add_test(NAME "${name} LV2 lifecycle" COMMAND MyzelLv2Bypass --lifecycle "$<TARGET_FILE:${name}_LV2>")
            set_tests_properties("${name} LV2 lifecycle" PROPERTIES TIMEOUT 150)
        endif()
    endif()

    # Tools and tests may compile the DSP sources on their own (e.g. a measurement tool).
    set(${upper}_DSP_SOURCES ${ARG_DSP_SOURCES})

    # They change how JUCE compiles: the tests' and tools' prebuilt JUCE takes them (cmake/MyzelJuce.cmake).
    set(MYZEL_JUCE_DEFINITIONS ${ARG_DSP_DEFINITIONS})
    list(FILTER MYZEL_JUCE_DEFINITIONS INCLUDE REGEX "^JUCE_")

    get_directory_property(subdirs_added MYZEL_SUBDIRS_ADDED)
    if(subdirs_added)
        return()
    endif()
    set_directory_properties(PROPERTIES MYZEL_SUBDIRS_ADDED TRUE)

    if(MYZEL_BUILD_TOOLS AND EXISTS ${dir}/tools/CMakeLists.txt)
        add_subdirectory(${dir}/tools ${CMAKE_CURRENT_BINARY_DIR}/tools)
    endif()

    if(MYZEL_BUILD_TESTS AND EXISTS ${dir}/tests/CMakeLists.txt)
        add_subdirectory(${dir}/tests ${CMAKE_CURRENT_BINARY_DIR}/tests)
    endif()
endfunction()
