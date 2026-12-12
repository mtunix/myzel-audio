# JUCE for the tests and tools, compiled once per configuration instead of once per executable.
#
# A JUCE module is an INTERFACE library: every target that links it compiles its sources. Below, each
# module's sources are skipped by a target whose MYZEL_PREBUILT_JUCE property is set; myzel_prebuilt_juce()
# sets it and links that target to a static library holding the modules instead. The library links the
# modules PUBLIC and carries the JUCE settings, so the executable sees the same modules and definitions as
# the library was compiled with; a module the library lacks fails at link time, never silently. Plugins
# keep compiling JUCE themselves, with their own JucePlugin_* settings.

get_property(myzel_juce_modules GLOBAL PROPERTY _juce_module_names)
foreach(module IN LISTS myzel_juce_modules)
    get_target_property(sources ${module} INTERFACE_SOURCES)
    if(NOT sources)
        continue()
    endif()
    set(gated)
    foreach(source IN LISTS sources)
        list(APPEND gated "$<$<NOT:$<BOOL:$<TARGET_PROPERTY:MYZEL_PREBUILT_JUCE>>>:${source}>")
    endforeach()
    set_target_properties(${module} PROPERTIES INTERFACE_SOURCES "${gated}")
endforeach()

# myzel_prebuilt_juce(<target> <variant>)
#   test           an executable with the processor or the UI (tests, measurement tools)
#   console        a juce_add_console_app tool (demo renderers, calibration)
#   console_modal  a juce_add_console_app tool whose self-test pumps the message loop (UI snapshots)
#   dsp            an executable without the processor and UI: juce_dsp, juce_audio_formats, juce_events
# JUCE_* definitions a plugin gives in DSP_DEFINITIONS (MYZEL_JUCE_DEFINITIONS, set by myzel_add_plugin)
# change how the modules compile, so they key a library of their own.
function(myzel_prebuilt_juce target variant)
    if(variant STREQUAL "dsp")
        set(tier dsp)
        set(modules juce::juce_dsp juce::juce_audio_formats juce::juce_events)
    elseif(variant MATCHES "^(test|console|console_modal)$")
        set(tier full)
        set(modules juce::juce_audio_utils juce::juce_dsp juce::juce_gui_extra melatonin_blur)
    else()
        message(FATAL_ERROR "myzel_prebuilt_juce(${target}): unknown variant '${variant}'")
    endif()

    set(definitions JUCE_STANDALONE_APPLICATION=1)
    if(variant STREQUAL "console_modal")
        list(APPEND definitions JUCE_MODAL_LOOPS_PERMITTED=1)
    else()
        list(APPEND definitions JUCE_MODAL_LOOPS_PERMITTED=0)
    endif()
    # juce_add_console_app sets it, and juce_events compiles differently with it.
    if(variant MATCHES "^console" AND CMAKE_SYSTEM_NAME STREQUAL "Windows")
        list(APPEND definitions _CONSOLE=1)
    endif()
    list(APPEND definitions ${MYZEL_JUCE_DEFINITIONS})

    string(MD5 key "${modules};${definitions}")
    string(SUBSTRING "${key}" 0 8 key)
    set(library MyzelJuce_${tier}_${key})
    if(NOT TARGET ${library})
        add_library(${library} STATIC EXCLUDE_FROM_ALL)
        target_link_libraries(${library} PUBLIC MyzelJuceConfig ${modules})
        target_compile_definitions(${library} PUBLIC ${definitions})
    endif()

    set_target_properties(${target} PROPERTIES MYZEL_PREBUILT_JUCE ON)
    target_link_libraries(${target} PRIVATE ${library})
endfunction()
