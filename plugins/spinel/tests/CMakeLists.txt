# Catch2 and include(Catch) come from the root CMakeLists.txt.

file(GLOB SPINEL_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)

add_executable(SpinelTests ${SPINEL_TEST_SOURCES})
target_include_directories(SpinelTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(SpinelTests PRIVATE SpinelShared MyzelAllocations MyzelGates Catch2::Catch2WithMain)
myzel_prebuilt_juce(SpinelTests test)
catch_discover_tests(SpinelTests)
