file(GLOB_RECURSE LS_CORE_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp
)
file(GLOB_RECURSE LS_CORE_HEADERS CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/include/*.h
)

add_library(LightShowCore STATIC ${LS_CORE_SOURCES} ${LS_CORE_HEADERS})

target_include_directories(LightShowCore PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(LightShowCore PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Network
    Qt6::SerialBus
    Qt6::WebSockets
)

if(LS_HAS_MQTT)
    target_link_libraries(LightShowCore PUBLIC Qt6::Mqtt)
    target_compile_definitions(LightShowCore PUBLIC LS_HAS_MQTT=1)
endif()
