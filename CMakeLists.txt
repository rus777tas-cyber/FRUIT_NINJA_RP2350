cmake_minimum_required(VERSION 3.16)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(fruit_ninja_rp2350 LANGUAGES CXX)
endif()

# Game module targets consumed by GAME_ENGINE_RP2350.
if(NOT DEFINED GAME_ENGINE_ROOT OR GAME_ENGINE_ROOT STREQUAL "")
    message(FATAL_ERROR "Set GAME_ENGINE_ROOT to the GAME_ENGINE_RP2350 source directory")
endif()

function(add_fruit_ninja_target target_name)
    add_library(${target_name} STATIC src/fruit_ninja.cpp)
    target_include_directories(${target_name}
        PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
        PRIVATE ${GAME_ENGINE_ROOT}/include ${GAME_ENGINE_ROOT}/third_party/pico-fatfs-sd/src
    )
    target_compile_features(${target_name} PRIVATE cxx_std_17)
    target_compile_definitions(${target_name} PRIVATE FRUIT_NINJA_GPKG_ASSETS_ONLY=1)
    if(TARGET pico-fatfs-sd)
        target_link_libraries(${target_name} PRIVATE pico-fatfs-sd)
    endif()
endfunction()

add_fruit_ninja_target(fruit_ninja_rp2350)
add_fruit_ninja_target(fruit_ninja_rp2350_usb_host)
target_compile_definitions(fruit_ninja_rp2350_usb_host PRIVATE GAME_ENGINE_USB_HOST_ENABLED=1)
