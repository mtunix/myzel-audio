# SpinelAlign: one WAV aligned to another with the plugin's own analysis, matcher and planner. JUCE-free.
add_executable(SpinelAlign ${CMAKE_CURRENT_SOURCE_DIR}/align/main.cpp)
target_link_libraries(SpinelAlign PRIVATE SpinelDsp)

# UI snapshot: renders the editor to PNG files and runs its self-test (headless with xvfb-run).
file(GLOB SPINEL_UI_SNAPSHOT_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/ui_snapshot/*.cpp)
juce_add_console_app(SpinelUiSnapshot PRODUCT_NAME "SpinelUiSnapshot")
target_sources(SpinelUiSnapshot PRIVATE ${SPINEL_UI_SNAPSHOT_SOURCES})
target_include_directories(SpinelUiSnapshot PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../tests)
target_link_libraries(SpinelUiSnapshot PRIVATE SpinelShared)
myzel_prebuilt_juce(SpinelUiSnapshot console_modal)
