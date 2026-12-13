cmake_minimum_required(VERSION 3.24)
project(match_ai_sandbox VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ---------------------------------------------------------------------------
# Determinism flags, applied to every target.
#  - no FMA contraction: a*b+c must round twice everywhere, or x86 and ARM disagree
#  - no fast-math: keeps IEEE-754 semantics (no reassociation, no reciprocal tricks)
#  - MSVC: /fp:precise (no contraction by default)
# ---------------------------------------------------------------------------
add_library(masim_flags INTERFACE)
if(MSVC)
  target_compile_options(masim_flags INTERFACE /fp:precise /W4 /permissive- /utf-8)
else()
  target_compile_options(masim_flags INTERFACE -ffp-contract=off -fno-fast-math -Wall -Wextra -Wpedantic -Wshadow)
endif()

add_library(masim_core
  src/sim/dmath.cpp
  src/sim/ball.cpp
  src/sim/steering.cpp
  src/sim/formation.cpp
  src/sim/match.cpp
  src/ai/view.cpp
  src/ai/flat_brain.cpp
  src/ai/fsm.cpp
  src/ai/evaluate.cpp
  src/ai/keeper_bt.cpp
  src/ai/utility_brain.cpp
)
target_include_directories(masim_core PUBLIC src)
target_link_libraries(masim_core PUBLIC masim_flags)

add_executable(masim apps/cli/main.cpp)
target_link_libraries(masim PRIVATE masim_core)

# ---------------------------------------------------------------------------
# Debug viewer: SDL2 + OpenGL 3 + Dear ImGui (fetched at configure time)
# ---------------------------------------------------------------------------
option(MASIM_BUILD_VIEWER "Build the Dear ImGui debug viewer (needs SDL2)" ON)
if(MASIM_BUILD_VIEWER)
  include(FetchContent)
  FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.91.6
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(imgui)

  add_library(imgui_lib STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl2.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
  target_include_directories(imgui_lib PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
  if(EMSCRIPTEN)
    target_compile_options(imgui_lib PUBLIC -sUSE_SDL=2)
    target_link_options(imgui_lib PUBLIC -sUSE_SDL=2 -sUSE_WEBGL2=1 -sMIN_WEBGL_VERSION=2 -sFULL_ES3=1)
  else()
    find_package(SDL2 REQUIRED CONFIG)
    find_package(OpenGL REQUIRED)
    target_link_libraries(imgui_lib PUBLIC SDL2::SDL2 OpenGL::GL)
  endif()

  add_executable(masim_viewer apps/viewer/main.cpp apps/viewer/viewer.cpp)
  target_link_libraries(masim_viewer PRIVATE masim_core imgui_lib)
endif()
