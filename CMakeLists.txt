cmake_minimum_required(VERSION 3.20)
project(BlasphemousLike)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(SFML 3 COMPONENTS System Window Graphics Audio Network REQUIRED)

add_executable(BlasphemousLike main.cpp)

target_link_libraries(BlasphemousLike
        SFML::System
        SFML::Window
        SFML::Graphics
        SFML::Audio
        SFML::Network
)