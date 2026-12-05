cmake_minimum_required(VERSION 3.16)
project(aquarium_sim LANGUAGES CXX)

find_package(SDL2 CONFIG REQUIRED)
set(SCENE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../lib/AquariumScene/src")
add_executable(aquarium-sim main.cpp "${SCENE_DIR}/aquarium_scene.cpp")
target_include_directories(aquarium-sim PRIVATE "${SCENE_DIR}")
target_compile_features(aquarium-sim PRIVATE cxx_std_11)
target_link_libraries(aquarium-sim PRIVATE SDL2::SDL2)
