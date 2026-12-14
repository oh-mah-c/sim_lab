# sim_lab — Sunnyworld Open-ended Evolution Engine
#
# CMake is currently used for two things:
#   1. compile_commands.json for clangd/LSP (configure with
#      -DCMAKE_EXPORT_COMPILE_COMMANDS=ON — done automatically below)
#   2. an optional native build of the test suite + SDL viewer on platforms
#      where the vendored/packaged SDL3 is available.
#
# The canonical builds remain `make` (Linux engine+viewer) and
# `windows/build-native.sh` (Windows zig c++). On Windows, point SDL3_DIR at
# the mingw devel package, e.g.:
#   cmake -B build -DSDL3_DIR=D:/tools/sdl3-mingw/SDL3-3.4.22/x86_64-w64-mingw32/lib/cmake/SDL3
cmake_minimum_required(VERSION 3.20)
project(sim_lab CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

file(GLOB ENGINE_SRC CONFIGURE_DEPENDS src/*.cpp)
file(GLOB RENDER_CORE_SRC CONFIGURE_DEPENDS src/render/*.cpp)
file(GLOB SDECLIPSE_SRC CONFIGURE_DEPENDS src/render/sdl/*.cpp)
set(IMGUI_DIR third_party/imgui)
set(IMGUI_SRC
    ${IMGUI_DIR}/imgui.cpp ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdlrenderer3.cpp)

set(SIMLAB_INCLUDES
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/third_party/lang-host/include
    ${CMAKE_SOURCE_DIR}/third_party/lang-host/ggml/include
    ${CMAKE_SOURCE_DIR}/third_party/imgui
    ${CMAKE_SOURCE_DIR}/third_party/imgui/backends)

# ---- SDL3 -----------------------------------------------------------------
# Preferred: installed/vendored CMake package (SDL3::SDL3). Fallback: the
# static build produced by `make viewer` on Linux (third_party/sdl3-build).
find_package(SDL3 QUIET)
if(NOT SDL3_FOUND AND EXISTS ${CMAKE_SOURCE_DIR}/third_party/sdl3-build/libSDL3.a)
    add_library(SDL3_static STATIC IMPORTED)
    set_target_properties(SDL3_static PROPERTIES
        IMPORTED_LOCATION ${CMAKE_SOURCE_DIR}/third_party/sdl3-build/libSDL3.a
        INTERFACE_INCLUDE_DIRECTORIES ${CMAKE_SOURCE_DIR}/third_party/SDL-main/include)
    add_library(SDL3::SDL3 ALIAS SDL3_static)
    set(SDL3_FOUND TRUE)
endif()

# ---- test suite (SDL-free) -------------------------------------------------
add_executable(sunnyworld_tests
    ${ENGINE_SRC} ${RENDER_CORE_SRC} tests/test_main.cpp)
target_include_directories(sunnyworld_tests PRIVATE ${SIMLAB_INCLUDES})
if(UNIX)
    target_link_libraries(sunnyworld_tests PRIVATE ${CMAKE_DL_LIBS} pthread m)
endif()

# ---- SDL3 + ImGui viewer ----------------------------------------------------
if(SDL3_FOUND)
    add_executable(sunnyworld_viewer
        ${ENGINE_SRC} ${RENDER_CORE_SRC} ${SDECLIPSE_SRC} ${IMGUI_SRC})
    target_include_directories(sunnyworld_viewer PRIVATE ${SIMLAB_INCLUDES})
    target_link_libraries(sunnyworld_viewer PRIVATE SDL3::SDL3)
    if(UNIX)
        target_link_libraries(sunnyworld_viewer PRIVATE ${CMAKE_DL_LIBS} pthread m)
    endif()
else()
    message(STATUS "SDL3 not found — skipping sunnyworld_viewer target "
                   "(configure with -DSDL3_DIR=<sdl3-cmake-dir> to enable)")
endif()
