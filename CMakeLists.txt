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
