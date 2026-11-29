cmake_minimum_required(VERSION 3.20)
project(farm2 VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(FARM2_BUILD_VIEW  "Build the raylib view layer and the game app" ON)
option(FARM2_BUILD_TESTS "Build doctest unit tests" ON)

include(cmake/Dependencies.cmake)

# Warnings for our own targets only (third-party code is built with its own flags).
add_library(farm2_warnings INTERFACE)
target_compile_options(farm2_warnings INTERFACE
  $<$<CXX_COMPILER_ID:Clang,AppleClang,GNU>:-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion>
  $<$<CXX_COMPILER_ID:MSVC>:/W4 /utf-8>)

set(FARM2_ASSET_DIR "${CMAKE_SOURCE_DIR}/assets")

add_subdirectory(core)
add_subdirectory(tools)
if(FARM2_BUILD_VIEW)
  add_subdirectory(view)
  add_subdirectory(app)
endif()

if(FARM2_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
  # Rule 1 of CLAUDE.md: core must never include raylib / engine headers.
  # Every shipped level must be solvable by the headless solver (small budget: finds a solution,
  # does not try to prove it shortest).
  add_test(NAME levels_are_solvable COMMAND farm_sim --all --solve --budget 60000 --max-resends 12)
  if(FARM2_BUILD_VIEW)
    # The playable scene (hidden window) plays the L1 solution through the click path
    # (hit testing + GameController) and must reach the win screen.
    add_test(NAME gamescene_plays_L1
             COMMAND farm2 --level L1 --replay ${CMAKE_SOURCE_DIR}/tests/data/L1_solution.json --via-taps
                     --expect win --shot end+60:${CMAKE_BINARY_DIR}/gamescene_L1_win.png
                     --save-replay ${CMAKE_BINARY_DIR}/gamescene_L1_recorded.json)
    set_tests_properties(gamescene_plays_L1 PROPERTIES FIXTURES_SETUP recorded_L1)
    # D19: the input recorded while playing (above) replays to the same win.
    add_test(NAME recorded_replay_reproduces_L1
             COMMAND farm2 --level L1 --replay ${CMAKE_BINARY_DIR}/gamescene_L1_recorded.json --expect win
                     --shot end:${CMAKE_BINARY_DIR}/recorded_L1_end.png)
    set_tests_properties(recorded_replay_reproduces_L1 PROPERTIES FIXTURES_REQUIRED recorded_L1)
  endif()
  add_test(NAME core_has_no_engine_includes
           COMMAND ${CMAKE_SOURCE_DIR}/tools/check_core_deps.sh ${CMAKE_SOURCE_DIR}/core)
endif()
