add_executable(farm_tests
  test_main.cpp
  test_common.cpp
  test_track_path.cpp
  test_sprite_dir.cpp
  test_interp.cpp
  test_refill_radial.cpp
  test_traffic.cpp
  test_layout.cpp
  test_routes.cpp
  test_engine.cpp
  test_snapshot.cpp
  test_controller.cpp
  test_timer.cpp
  test_supply.cpp
  test_stats.cpp
  test_sound_events.cpp
  test_refill_fallback.cpp
)
target_link_libraries(farm_tests PRIVATE farm_core doctest::doctest farm2_warnings)
# view/SpriteDir.h is header-only pure math; tests may include it without raylib.
target_include_directories(farm_tests PRIVATE ${CMAKE_SOURCE_DIR})
target_compile_definitions(farm_tests PRIVATE FARM2_ASSET_DIR="${FARM2_ASSET_DIR}"
                                              FARM2_TEST_DATA_DIR="${CMAKE_SOURCE_DIR}/tests/data")
# Fast suite: validates the baked parking lots instead of regenerating them.
add_test(NAME farm_tests COMMAND farm_tests --test-suite-exclude=slow)
# Slow suite (regenerates the lots, compares with the bake): cmake -DFARM2_SLOW_TESTS=ON, ctest -L slow
option(FARM2_SLOW_TESTS "Register the slow test suite with ctest" OFF)
if(FARM2_SLOW_TESTS)
  add_test(NAME farm_tests_slow COMMAND farm_tests --test-suite=slow)
  set_tests_properties(farm_tests_slow PROPERTIES LABELS slow)
endif()
