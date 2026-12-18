find_package(Qt6 REQUIRED COMPONENTS Gui Qml Quick QuickControls2)

add_executable(lightshow-ui
    main.cpp
    UiViewModel.h
    UiViewModel.cpp
)

target_link_libraries(lightshow-ui PRIVATE
    LightShowCore
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
)

target_compile_definitions(lightshow-ui PRIVATE
    LS_QML_DIR="${CMAKE_CURRENT_SOURCE_DIR}/qml"
)

# 编译后同步部署目录里的 QML 副本：
# 程序启动时优先加载 <程序目录>/qml（部署目录 bin/qml），
# 不同步就会出现「改了 QML 却看不到变化」——界面跑的还是旧副本。
if(NOT DEFINED LS_BIN_DIR)
    set(LS_BIN_DIR "${CMAKE_SOURCE_DIR}/bin")
endif()
file(GLOB_RECURSE LS_UI_QML_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/qml/*.qml")
set(LS_QML_SYNC_STAMP "${CMAKE_CURRENT_BINARY_DIR}/qml_sync.stamp")
add_custom_command(OUTPUT "${LS_QML_SYNC_STAMP}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${LS_BIN_DIR}/qml"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/qml" "${LS_BIN_DIR}/qml"
    COMMAND ${CMAKE_COMMAND} -E touch "${LS_QML_SYNC_STAMP}"
    DEPENDS ${LS_UI_QML_FILES}
    COMMENT "同步 QML 到部署目录 ${LS_BIN_DIR}/qml"
)
add_custom_target(ls_qml_sync ALL DEPENDS "${LS_QML_SYNC_STAMP}")
add_dependencies(lightshow-ui ls_qml_sync)
