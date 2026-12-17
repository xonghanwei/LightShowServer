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
