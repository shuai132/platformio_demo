cmake_minimum_required(VERSION 3.16)
project(M1sDockAquarium LANGUAGES NONE)

find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)

get_filename_component(AQUARIUM_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(M1S_DOCK_FIRMWARE_DIR "${AQUARIUM_SOURCE_DIR}/.pio/m1s/build"
    CACHE PATH "Output directory for M1s Dock firmware")
get_filename_component(M1S_DOCK_OUTPUT_DIR "${M1S_DOCK_FIRMWARE_DIR}" ABSOLUTE
    BASE_DIR "${CMAKE_CURRENT_BINARY_DIR}")

add_custom_target(firmware ALL
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/build.py"
            --build-dir "${M1S_DOCK_OUTPUT_DIR}"
    BYPRODUCTS "${M1S_DOCK_OUTPUT_DIR}/d0fw.bin"
    SOURCES
        "${AQUARIUM_SOURCE_DIR}/src/main.cpp"
        "${AQUARIUM_SOURCE_DIR}/lib/AquariumScene/src/aquarium_scene.cpp"
        "${AQUARIUM_SOURCE_DIR}/lib/AquariumScene/src/aquarium_scene.h"
        aquarium/dock_frame.h
        aquarium/dock_runtime.c
        aquarium/bouffalo.mk
        Makefile
        proj_config.mk
        build.py
    USES_TERMINAL
    VERBATIM
)
