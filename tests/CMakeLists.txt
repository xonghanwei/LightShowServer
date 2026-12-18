add_executable(tst_core tst_core.cpp)
target_link_libraries(tst_core PRIVATE LightShowCore Qt6::Test Qt6::Core Qt6::Network)
target_compile_definitions(tst_core PRIVATE
    LS_STANDARD_PLUGIN_PATH="$<TARGET_FILE:ls_points_standard>"
    LS_DEMO_PLUGIN_PATH="$<TARGET_FILE:ls_points_demo>"
    LS_EVENT_PLUGIN_PATH="$<TARGET_FILE:ls_events_demo>"
    LS_QUEUE_PLUGIN_PATH="$<TARGET_FILE:ls_queues_demo>"
    LS_AV_PLAYBACK_PLUGIN_PATH="$<TARGET_FILE:ls_events_av_playback>"
)
add_dependencies(tst_core
    ls_points_standard ls_points_demo ls_events_demo ls_queues_demo ls_events_av_playback)
add_test(NAME tst_core COMMAND tst_core)

add_executable(tst_viewmodel
    tst_viewmodel.cpp
    ${CMAKE_SOURCE_DIR}/ui/UiViewModel.cpp
    ${CMAKE_SOURCE_DIR}/ui/UiViewModel.h
)
target_include_directories(tst_viewmodel PRIVATE ${CMAKE_SOURCE_DIR}/ui)
target_compile_definitions(tst_viewmodel PRIVATE
    LS_AV_PLAYBACK_PLUGIN_PATH="$<TARGET_FILE:ls_events_av_playback>")
target_link_libraries(tst_viewmodel PRIVATE LightShowCore Qt6::Test Qt6::Core)
add_dependencies(tst_viewmodel ls_events_av_playback)
add_test(NAME tst_viewmodel COMMAND tst_viewmodel)

if(Qt6Qml_FOUND AND Qt6Quick_FOUND AND Qt6QuickControls2_FOUND)
    add_executable(tst_ui
        tst_ui.cpp
        ${CMAKE_SOURCE_DIR}/ui/UiViewModel.cpp
        ${CMAKE_SOURCE_DIR}/ui/UiViewModel.h
    )
    target_include_directories(tst_ui PRIVATE ${CMAKE_SOURCE_DIR}/ui)
    target_compile_definitions(tst_ui PRIVATE LS_QML_DIR="${CMAKE_SOURCE_DIR}/ui/qml"
                                            LS_AV_PLAYBACK_PLUGIN_PATH="$<TARGET_FILE:ls_events_av_playback>")
    add_dependencies(tst_ui ls_events_av_playback)
    target_link_libraries(tst_ui PRIVATE
        LightShowCore Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2)
    add_test(NAME tst_ui COMMAND tst_ui)
endif()
