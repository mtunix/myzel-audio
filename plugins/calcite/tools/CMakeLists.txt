# Developer tools. Each tool is only built when its sources exist.

# UI snapshot: renders both editors to PNG files and runs the editors' self-test (headless with xvfb-run).
file(GLOB CALCITE_UI_SNAPSHOT_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/ui_snapshot/*.cpp)
if(CALCITE_UI_SNAPSHOT_SOURCES)
    juce_add_console_app(CalciteUiSnapshot PRODUCT_NAME "CalciteUiSnapshot")
    target_sources(CalciteUiSnapshot PRIVATE ${CALCITE_UI_SNAPSHOT_SOURCES})
    target_link_libraries(CalciteUiSnapshot PRIVATE CalciteTapShared CalciteSwitchShared)
    # Modal loops: the self-test pumps the message loop for asynchronous work (menus, dialogs).
    target_compile_definitions(CalciteUiSnapshot PRIVATE JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=1)
endif()
