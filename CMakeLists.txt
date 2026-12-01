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
if(EMSCRIPTEN)  # the web build is the game only (tools/build_web.sh)
  set(FARM2_BUILD_TESTS OFF CACHE BOOL "" FORCE)
endif()

include(cmake/Dependencies.cmake)

# Warnings for our own targets only (third-party code is built with its own flags).
add_library(farm2_warnings INTERFACE)
target_compile_options(farm2_warnings INTERFACE
  $<$<CXX_COMPILER_ID:Clang,AppleClang,GNU>:-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion>
  $<$<CXX_COMPILER_ID:MSVC>:/W4 /utf-8>)

set(FARM2_ASSET_DIR "${CMAKE_SOURCE_DIR}/assets")

add_subdirectory(core)
if(NOT EMSCRIPTEN)
  add_subdirectory(tools)
endif()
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
  # (D48: L3 with the supply pool is beyond the solver's budget; its solvability is proved
  # constructively instead: a winning game within the time limit is kept in
  # tests/data/L3_fast_win.json and gamescene_plays_L3 replays it through the click path;
  # levels_winnable_in_time also checks that the fast policy still wins L3.)
  add_test(NAME levels_are_solvable COMMAND farm_sim --level L1 --level L2 --solve --budget 60000 --max-resends 12)
  # D40: the solver proves the lot can be cleared (without the clock); this proves each timed
  # level (L2, L3; L1 has no limit, D46) can also be won within its time limit (the fast policy
  # at the standard 1 s reaction wins games, levels/<id>.json timeLimit)
  add_test(NAME levels_winnable_in_time COMMAND farm_sim --level L2 --level L3 --random 50 --policy fast --require-win)
  if(FARM2_BUILD_VIEW)
    # The playable scene (hidden window) plays a winning L1 game through the click path
    # (D40: a fast-policy win from farm_sim, within the time limit; the solver's solutions act
    # only at rest and run out of time)
    # (hit testing + GameController) and must reach the win screen.
    add_test(NAME gamescene_plays_L1
             COMMAND farm2 --level L1 --replay ${CMAKE_SOURCE_DIR}/tests/data/L1_fast_win.json --via-taps
                     --expect win --shot end+60:${CMAKE_BINARY_DIR}/gamescene_L1_win.png
                     --save-replay ${CMAKE_BINARY_DIR}/gamescene_L1_recorded.json)
    set_tests_properties(gamescene_plays_L1 PROPERTIES FIXTURES_SETUP recorded_L1)
    # D19: the input recorded while playing (above) replays to the same win.
    add_test(NAME recorded_replay_reproduces_L1
             COMMAND farm2 --level L1 --replay ${CMAKE_BINARY_DIR}/gamescene_L1_recorded.json --expect win
                     --shot end:${CMAKE_BINARY_DIR}/recorded_L1_end.png)
    set_tests_properties(recorded_replay_reproduces_L1 PROPERTIES FIXTURES_REQUIRED recorded_L1)
    # L2 / L3: a fast-policy win wins through the click path; a recorded losing game fails.
    add_test(NAME gamescene_plays_L2
             COMMAND farm2 --level L2 --replay ${CMAKE_SOURCE_DIR}/tests/data/L2_fast_win.json --via-taps --expect win)
    add_test(NAME gamescene_fails_L2
             COMMAND farm2 --level L2 --replay ${CMAKE_SOURCE_DIR}/docs/replays/L2_fail.json --expect fail-deadlock)
    add_test(NAME gamescene_plays_L3
             COMMAND farm2 --level L3 --replay ${CMAKE_SOURCE_DIR}/tests/data/L3_fast_win.json --via-taps --expect win)
    add_test(NAME gamescene_fails_L3
             COMMAND farm2 --level L3 --replay ${CMAKE_SOURCE_DIR}/docs/replays/L3_fail.json --expect fail-deadlock)
    # D40 time limit (L1 has none, D46): a heuristic+1 L2 game (it acts only when everything is
    # at rest, about 3x slower than the fast policy) runs out of time through the click path.
    add_test(NAME gamescene_fails_timeout_L2
             COMMAND farm2 --level L2 --replay ${CMAKE_SOURCE_DIR}/docs/replays/L2_timeout.json --via-taps
                     --expect fail-timeout)
    # Soak test: 2 minutes of random play through the click path (props, pause, save / load,
    # level changes), rendering every frame; the 15-minute run is `farm2 --monkey 900`.
    add_test(NAME monkey_soak_2min COMMAND farm2 --monkey 120)
    set_tests_properties(monkey_soak_2min PROPERTIES PASS_REGULAR_EXPRESSION "no crash, no lock-up")
    # D42 x2: the same soak through the real-time path at two logic ticks per frame (and the
    # x1 / x2 button tapped now and then)
    add_test(NAME monkey_soak_x2_2min COMMAND farm2 --monkey 120 --speed 2)
    set_tests_properties(monkey_soak_x2_2min PROPERTIES PASS_REGULAR_EXPRESSION "no crash, no lock-up")
    # D42: the rules never see the speed: a replay played through update() at x1 and at x2 has
    # the same state hash at every tick both reach and the same outcome tick
    foreach(lv L1 L2 L3)
      add_test(NAME speed_x1_x2_identical_${lv}
               COMMAND farm2 --level ${lv} --replay ${CMAKE_SOURCE_DIR}/tests/data/${lv}_fast_win.json --speed-check)
      set_tests_properties(speed_x1_x2_identical_${lv} PROPERTIES PASS_REGULAR_EXPRESSION "x1 and x2 identical")
    endforeach()
    # D44: every sound file decodes, and every event of a win / a timeout / a deadlock (plus the
    # props and the UI events) has its sound
    add_test(NAME sound_check_L2_win COMMAND farm2 --level L2 --replay ${CMAKE_SOURCE_DIR}/tests/data/L2_fast_win.json --sound-check)
    add_test(NAME sound_check_L2_timeout COMMAND farm2 --level L2 --replay ${CMAKE_SOURCE_DIR}/docs/replays/L2_timeout.json --sound-check)
    add_test(NAME sound_check_L3_deadlock COMMAND farm2 --level L3 --replay ${CMAKE_SOURCE_DIR}/docs/replays/L3_fail.json --sound-check)
    set_tests_properties(sound_check_L2_win sound_check_L2_timeout sound_check_L3_deadlock
                         PROPERTIES PASS_REGULAR_EXPRESSION "0 missing -> all sounds present")
    # Step 5: one input recording rendered twice -> the same pixels in every frame (frame hashes)
    add_test(NAME render_twice_identical
             COMMAND ${CMAKE_COMMAND} -DFARM2=$<TARGET_FILE:farm2> -DINPUT=${CMAKE_SOURCE_DIR}/docs/video/sample_input.json
                     -DWORK=${CMAKE_BINARY_DIR} -P ${CMAKE_SOURCE_DIR}/tests/render_twice.cmake)
    set_tests_properties(render_twice_identical PROPERTIES PASS_REGULAR_EXPRESSION "every frame hash identical")
    # Step 5: a live recording (the end state is stored in the file) rendered offline reaches the
    # same level, tick and state hash on its last frame
    add_test(NAME render_matches_recording_L1
             COMMAND farm2 --render ${CMAKE_SOURCE_DIR}/tests/data/take_L1_t0.json - --render-tail 0)
    set_tests_properties(render_matches_recording_L1 PROPERTIES PASS_REGULAR_EXPRESSION "-> matches the recording")
    # a live recording with two real clicks on lot cars (one press+release back to back): the
    # render must match it and play the car sounds (cars dispatched)
    add_test(NAME render_recorded_clicks_dispatch_L1
             COMMAND farm2 --render ${CMAKE_SOURCE_DIR}/tests/data/take_L1_clicks.json - --render-tail 0)
    set_tests_properties(render_recorded_clicks_dispatch_L1 PROPERTIES PASS_REGULAR_EXPRESSION "matches the recording.*\n.*[1-9][0-9]* sound cues")
    # The interactive game (window, input, audio) starts, runs 2 s on the frame clock and exits
    # cleanly; on a machine without an audio device (CI) the sound falls back to silence
    add_test(NAME interactive_runs_and_exits
             COMMAND farm2 --level L1 --record-input ${CMAKE_BINARY_DIR}/interactive_take.json --record-seconds 2
                     --save-replay ${CMAKE_BINARY_DIR}/interactive_replay.json)
    set_tests_properties(interactive_runs_and_exits PROPERTIES PASS_REGULAR_EXPRESSION "end of recording \\(frame 120\\)")
    # Phase 3 recording mode: one PNG per logic tick (ticks 0..59 = 60 frames).
    add_test(NAME record_mode_writes_frames
             COMMAND farm2 --level L1 --replay ${CMAKE_SOURCE_DIR}/tests/data/L1_fast_win.json
                     --record ${CMAKE_BINARY_DIR}/record_test --record-until 59 --record-scale 0.25)
    set_tests_properties(record_mode_writes_frames PROPERTIES PASS_REGULAR_EXPRESSION "recorded 60 frames")
    # Pause: the pause button (tap at its centre) stops the game clock; 300 frames later the
    # game is still at tick 600.
    add_test(NAME pause_freezes_game
             COMMAND farm2 --level L1 --replay ${CMAKE_SOURCE_DIR}/tests/data/L1_fast_win.json
                     --tap 600:64,42 --shot 900:${CMAKE_BINARY_DIR}/pause_L1.png)
    set_tests_properties(pause_freezes_game PROPERTIES PASS_REGULAR_EXPRESSION "frame 900, tick 600,")
    # Save / load: save mid-game, start a new run from the save, continue the same input -> the
    # same win; the continued run's recording is the full input again (replayed by the 3rd test).
    add_test(NAME save_state_L1
             COMMAND farm2 --level L1 --replay ${CMAKE_SOURCE_DIR}/tests/data/L1_fast_win.json
                     --save-state 900:${CMAKE_BINARY_DIR}/quick_L1.json --expect win)
    set_tests_properties(save_state_L1 PROPERTIES FIXTURES_SETUP saved_L1)
    add_test(NAME load_state_continues_L1
             COMMAND farm2 --load-state ${CMAKE_BINARY_DIR}/quick_L1.json
                     --replay ${CMAKE_SOURCE_DIR}/tests/data/L1_fast_win.json --expect win
                     --save-replay ${CMAKE_BINARY_DIR}/after_load_L1.json)
    set_tests_properties(load_state_continues_L1 PROPERTIES FIXTURES_REQUIRED saved_L1 FIXTURES_SETUP loaded_L1)
    add_test(NAME loaded_game_recording_replays_L1
             COMMAND farm2 --level L1 --replay ${CMAKE_BINARY_DIR}/after_load_L1.json --expect win)
    set_tests_properties(loaded_game_recording_replays_L1 PROPERTIES FIXTURES_REQUIRED loaded_L1)
    # Every test above runs the game binary, which opens a (hidden) window with an OpenGL context:
    # label "gui". Machines without OpenGL (GitHub's macOS runners have no GPU and no software
    # renderer) run `ctest -LE gui`; Ubuntu CI runs them all under a virtual X server.
    set_tests_properties(gamescene_plays_L1 recorded_replay_reproduces_L1 gamescene_plays_L2 gamescene_fails_L2
                         gamescene_plays_L3 gamescene_fails_L3 gamescene_fails_timeout_L2 monkey_soak_2min
                         monkey_soak_x2_2min speed_x1_x2_identical_L1 speed_x1_x2_identical_L2 speed_x1_x2_identical_L3
                         sound_check_L2_win sound_check_L2_timeout sound_check_L3_deadlock render_twice_identical
                         render_matches_recording_L1 render_recorded_clicks_dispatch_L1 interactive_runs_and_exits
                         record_mode_writes_frames pause_freezes_game save_state_L1 load_state_continues_L1
                         loaded_game_recording_replays_L1
                         PROPERTIES LABELS gui)
  endif()
  add_test(NAME core_has_no_engine_includes
           COMMAND ${CMAKE_SOURCE_DIR}/tools/check_core_deps.sh ${CMAKE_SOURCE_DIR}/core)
endif()
