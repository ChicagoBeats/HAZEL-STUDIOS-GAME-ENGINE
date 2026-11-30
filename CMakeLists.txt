cmake_minimum_required(VERSION 3.8)
project(chicago_street_racer CXX)
set(CMAKE_CXX_STANDARD 11)

# Personal Mod Tools (Performance Trainer + car customizer). Turn OFF for release builds.
option(MOD_TOOLS "Enable the personal Mod Tools" ON)

find_package(SDL2 REQUIRED CONFIG)   # SDL2 2.0.5 or newer
find_package(OpenGL REQUIRED)        # fixed-function OpenGL, works on old graphics cards
add_executable(racer src/main.cpp)
target_link_libraries(racer PRIVATE SDL2::SDL2 OpenGL::GL)
target_compile_definitions(racer PRIVATE MOD_TOOLS=$<BOOL:${MOD_TOOLS}>)
