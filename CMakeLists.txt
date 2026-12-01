cmake_minimum_required(VERSION 3.25)

project(IronlineOps
    VERSION 0.1.0
    DESCRIPTION "Ironline Ops - Cross-Platform 3D Tactical FPS/TPS Engine & Game"
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(GAME_ENABLE_TESTS "Build C++ unit and integration tests" ON)
option(GAME_BUILD_CLIENT "Build client application" ON)
option(GAME_BUILD_SERVER "Build dedicated headless server" ON)
option(GAME_ENABLE_OZZ "Fetch and link ozz-animation runtime" ON)

# Normalize output directories
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

# Compiler warnings helper
function(game_set_warnings target_name)
    if(MSVC)
        target_compile_options(${target_name} PRIVATE /W4 /permissive- /Zc:__cplusplus /utf-8)
    else()
        target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

# Dependencies
find_package(SDL3 CONFIG REQUIRED)
find_package(bgfx CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(Stb REQUIRED)
find_package(EnTT CONFIG REQUIRED)
find_package(Jolt CONFIG REQUIRED)
find_package(recastnavigation CONFIG REQUIRED)
if(NOT EMSCRIPTEN)
    find_package(unofficial-enet CONFIG REQUIRED)
endif()

find_path(CGLTF_INCLUDE_DIR NAMES cgltf.h REQUIRED)
add_library(cgltf::cgltf INTERFACE IMPORTED)
target_include_directories(cgltf::cgltf INTERFACE "${CGLTF_INCLUDE_DIR}")

find_path(MINIAUDIO_INCLUDE_DIR NAMES miniaudio.h REQUIRED)

if(GAME_ENABLE_OZZ)
    include(FetchContent)
    set(ozz_build_tools OFF CACHE BOOL "" FORCE)
    set(ozz_build_fbx OFF CACHE BOOL "" FORCE)
    set(ozz_build_gltf OFF CACHE BOOL "" FORCE)
    set(ozz_build_samples OFF CACHE BOOL "" FORCE)
    set(ozz_build_howtos OFF CACHE BOOL "" FORCE)
    set(ozz_build_tests OFF CACHE BOOL "" FORCE)
    set(ozz_build_msvc_rt_dll ON CACHE BOOL "" FORCE)
    FetchContent_Declare(
        ozz_animation_pkg
        GIT_REPOSITORY https://github.com/guillaumeblanc/ozz-animation.git
        GIT_TAG 0.17.0
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(ozz_animation_pkg)
endif()

# Locate host shaderc tool (prebuilt tools/bin or bgfx[tools])
find_program(BGFX_SHADERC
    NAMES shaderc shaderc.exe
    HINTS
        "${CMAKE_SOURCE_DIR}/tools/bin/windows"
        "${CMAKE_SOURCE_DIR}/tools/bin/linux"
        "${VCPKG_INSTALLED_DIR}/${VCPKG_HOST_TRIPLET}/tools/bgfx"
        "${CMAKE_PREFIX_PATH}/tools/bgfx"
    PATH_SUFFIXES tools/bgfx bin
    NO_CMAKE_FIND_ROOT_PATH
)
if(NOT BGFX_SHADERC)
    message(FATAL_ERROR "Could not locate bgfx shaderc tool (bgfx[tools] host dependency).")
endif()
message(STATUS "Found bgfx shaderc: ${BGFX_SHADERC}")

find_path(BGFX_SHADER_INCLUDE_DIR
    NAMES bgfx_shader.sh
    HINTS
        "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/include/bgfx"
        "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/include"
        "${CMAKE_PREFIX_PATH}/include/bgfx"
        "${CMAKE_PREFIX_PATH}/include"
)
if(NOT BGFX_SHADER_INCLUDE_DIR)
    message(FATAL_ERROR "Could not locate bgfx_shader.sh include directory.")
endif()
message(STATUS "Found bgfx shader include: ${BGFX_SHADER_INCLUDE_DIR}")

# Shader compilation helper
include(cmake/CompileShaders.cmake)

# Engine, gameplay & application modules
add_subdirectory(game/engine)
add_subdirectory(game/gameplay)

if(GAME_BUILD_CLIENT)
    add_subdirectory(game/app)
endif()

if(GAME_BUILD_SERVER AND NOT ANDROID AND NOT EMSCRIPTEN)
    add_subdirectory(game/servers/dedicated_server)
endif()

if(GAME_ENABLE_TESTS)
    enable_testing()
    find_package(Catch2 CONFIG REQUIRED)
    add_subdirectory(tests)
endif()
