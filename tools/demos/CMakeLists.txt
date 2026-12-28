# The website's audio demos: <Name>Demo renders a plugin's demo versions through its processor
# (tools/demos/README.md). One executable per plugin that has a demo spec.
foreach(plugin IN LISTS MYZEL_PLUGINS)
    if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/${plugin}.json)
        continue()
    endif()

    string(SUBSTRING ${plugin} 0 1 first)
    string(SUBSTRING ${plugin} 1 -1 rest)
    string(TOUPPER ${first} first)
    set(name ${first}${rest})

    juce_add_console_app(${name}Demo PRODUCT_NAME "${name}Demo" VERSION 1.0.0)
    # A plugin with a renderer of its own; the rest are plain effects.
    set(renderer Effect.cpp)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/${name}.cpp)
        set(renderer ${name}.cpp)
    endif()
    target_sources(${name}Demo PRIVATE Main.cpp ${renderer})
    target_link_libraries(${name}Demo PRIVATE ${name}Shared)
    myzel_prebuilt_juce(${name}Demo console)
    target_compile_definitions(${name}Demo PRIVATE
        DEMO_PROCESSOR_HEADER="plugin/PluginProcessor.h"
        DEMO_PROCESSOR=${plugin}::${name}Processor)
endforeach()
