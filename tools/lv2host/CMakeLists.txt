# A minimal LV2 host for the per-plugin "<Name> LV2 bypass" tests (myzel_add_plugin); built on JUCE's
# bundled LV2 headers.
add_executable(MyzelLv2Bypass main.cpp)
target_include_directories(MyzelLv2Bypass SYSTEM PRIVATE
    ${JUCE_SOURCE_DIR}/modules/juce_audio_processors_headless/format_types/LV2_SDK/lv2)
target_link_libraries(MyzelLv2Bypass PRIVATE ${CMAKE_DL_LIBS})
