cmake_minimum_required(VERSION 3.20)

project(LightShowServer VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# 工具链策略：Windows 以 MinGW-w64 为主（默认构建与验收环境），MSVC 仅为可选兼容目标；Linux 使用 GCC/Clang。
set(LS_PRIMARY_TOOLCHAIN "MinGW-w64" CACHE STRING "主编译器说明（Windows 默认 MinGW-w64）")
if(MINGW)
    message(STATUS "LightShowServer: 主编译器 = MinGW-w64 ${CMAKE_CXX_COMPILER_VERSION} (Windows)")
elseif(MSVC)
    message(STATUS "LightShowServer: 当前为 MSVC（可选兼容）；主编译器仍为 MinGW-w64")
else()
    message(STATUS "LightShowServer: 当前为 ${CMAKE_CXX_COMPILER_ID} (Linux/Unix)；Windows 主编译器为 MinGW-w64")
endif()

if(MSVC)
    add_compile_options(/utf-8 /W3)
else()
    add_compile_options(-Wall -Wextra)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network SerialBus WebSockets)
find_package(Qt6 QUIET COMPONENTS Mqtt)
find_package(Qt6 QUIET COMPONENTS Qml Quick QuickControls2)
find_package(Qt6 REQUIRED COMPONENTS Test)

set(LS_HAS_MQTT OFF)
if(Qt6Mqtt_FOUND)
    set(LS_HAS_MQTT ON)
endif()
message(STATUS "LightShowServer: Qt ${Qt6_VERSION}, MQTT support = ${LS_HAS_MQTT}")

include(CTest)
enable_testing()

add_subdirectory(core)
add_subdirectory(plugins)
add_subdirectory(app)
if(Qt6Qml_FOUND AND Qt6Quick_FOUND AND Qt6QuickControls2_FOUND)
    add_subdirectory(ui)
else()
    message(STATUS "LightShowServer: Qt Quick 模块缺失，跳过 QML UI 目标")
endif()
add_subdirectory(tests)

# 运行目录部署：把可执行文件、插件、QML 与 Qt/MinGW 运行时集中到源码树 bin/。
if(WIN32)
    set(LS_BIN_DIR "${CMAKE_SOURCE_DIR}/bin")
    get_filename_component(_ls_qt_root "${Qt6Core_DIR}/../../.." ABSOLUTE)
    find_program(LS_WINDEPLOYQT NAMES windeployqt.exe windeployqt
                 HINTS "${_ls_qt_root}/bin" "${QT_HOST_BINS}")
    get_filename_component(_ls_compiler_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)

    set(_ls_deploy_cmds
        COMMAND ${CMAKE_COMMAND} -E make_directory "${LS_BIN_DIR}/plugins"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${LS_BIN_DIR}/platforms"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_FILE:lightshow-server> "${LS_BIN_DIR}/lightshow-server.exe"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_FILE:ls_points_standard> "${LS_BIN_DIR}/plugins/"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_FILE:ls_points_demo> "${LS_BIN_DIR}/plugins/"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_FILE:ls_events_demo> "${LS_BIN_DIR}/plugins/"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_FILE:ls_events_av_playback> "${LS_BIN_DIR}/plugins/"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_FILE:ls_queues_demo> "${LS_BIN_DIR}/plugins/"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_SOURCE_DIR}/examples/demo.json" "${LS_BIN_DIR}/demo.json"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_SOURCE_DIR}/examples/demo-gateway.json" "${LS_BIN_DIR}/demo-gateway.json"
    )
    set(_ls_deploy_deps
        lightshow-server ls_points_standard ls_points_demo ls_events_demo ls_events_av_playback
        ls_queues_demo)

    if(TARGET lightshow-ui)
        list(APPEND _ls_deploy_deps lightshow-ui)
        list(APPEND _ls_deploy_cmds
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    $<TARGET_FILE:lightshow-ui> "${LS_BIN_DIR}/lightshow-ui.exe"
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                    "${CMAKE_SOURCE_DIR}/ui/qml" "${LS_BIN_DIR}/qml"
        )
    endif()

    # windeployqt 不复制 MinGW 运行时；从编译器目录显式带上。
    foreach(_dll libgcc_s_seh-1.dll libstdc++-6.dll libwinpthread-1.dll)
        if(EXISTS "${_ls_compiler_bin}/${_dll}")
            list(APPEND _ls_deploy_cmds
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${_ls_compiler_bin}/${_dll}" "${LS_BIN_DIR}/${_dll}")
        endif()
    endforeach()
    if(EXISTS "${_ls_qt_root}/bin/Qt6Mqtt.dll")
        list(APPEND _ls_deploy_cmds
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${_ls_qt_root}/bin/Qt6Mqtt.dll" "${LS_BIN_DIR}/Qt6Mqtt.dll")
    endif()
    # windeployqt 默认只带 qwindows；补上 offscreen/minimal 供无人值守冒烟测试。
    foreach(_platform_plugin qoffscreen.dll qminimal.dll)
        if(EXISTS "${_ls_qt_root}/plugins/platforms/${_platform_plugin}")
            list(APPEND _ls_deploy_cmds
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${_ls_qt_root}/plugins/platforms/${_platform_plugin}"
                        "${LS_BIN_DIR}/platforms/${_platform_plugin}")
        endif()
    endforeach()

    if(LS_WINDEPLOYQT)
        if(TARGET lightshow-ui)
            list(APPEND _ls_deploy_cmds
                COMMAND "${LS_WINDEPLOYQT}" --release --no-translations
                        --qmldir "${CMAKE_SOURCE_DIR}/ui/qml" --dir "${LS_BIN_DIR}"
                        "${LS_BIN_DIR}/lightshow-ui.exe" "${LS_BIN_DIR}/lightshow-server.exe")
        else()
            list(APPEND _ls_deploy_cmds
                COMMAND "${LS_WINDEPLOYQT}" --release --no-translations
                        --dir "${LS_BIN_DIR}" "${LS_BIN_DIR}/lightshow-server.exe")
        endif()
    else()
        message(STATUS "LightShowServer: 未找到 windeployqt，deploy-runtime 只复制程序与插件")
    endif()

    add_custom_target(deploy-runtime ${_ls_deploy_cmds} DEPENDS ${_ls_deploy_deps})
    message(STATUS "LightShowServer: 运行目录 = ${LS_BIN_DIR}（目标 deploy-runtime）")
endif()
