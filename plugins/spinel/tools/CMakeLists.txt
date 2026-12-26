# SpinelAlign: one WAV aligned to another with the plugin's own analysis, matcher and planner. JUCE-free.
add_executable(SpinelAlign ${CMAKE_CURRENT_SOURCE_DIR}/align/main.cpp)
target_link_libraries(SpinelAlign PRIVATE SpinelDsp)
