# 插件按类型分目录管理：pointtable / event / queue / gateway / ...
# 新增插件类型时：在此注册一个 add_<kind>_plugin 包装函数，并建立对应子目录的 CMakeLists.txt。

function(add_ls_plugin kind target source)
    add_library(${target} MODULE ${source})
    target_link_libraries(${target} PRIVATE LightShowCore Qt6::Core)
    set_target_properties(${target} PROPERTIES
        FOLDER "Plugins/${kind}"
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
        LIBRARY_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/plugins"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/plugins"
        LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/plugins"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/plugins"
    )
endfunction()

function(add_point_table_plugin target source)
    add_ls_plugin("PointTable" ${target} ${source})
endfunction()

function(add_event_plugin target source)
    add_ls_plugin("Event" ${target} ${source})
endfunction()

function(add_queue_plugin target source)
    add_ls_plugin("Queue" ${target} ${source})
endfunction()

# 预留：网关插件接口/加载器实现后可直接在 gateway/ 目录中使用该函数。
function(add_gateway_plugin target source)
    add_ls_plugin("Gateway" ${target} ${source})
endfunction()

add_subdirectory(pointtable)
add_subdirectory(event)
add_subdirectory(queue)
add_subdirectory(gateway)
