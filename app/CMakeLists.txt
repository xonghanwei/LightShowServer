add_executable(lightshow-server main.cpp)

target_link_libraries(lightshow-server PRIVATE LightShowCore Qt6::Core Qt6::Network)
