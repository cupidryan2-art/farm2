add_executable(farm_tests
  test_main.cpp
  test_common.cpp
  test_track_path.cpp
  test_sprite_dir.cpp
  test_layout.cpp
  test_routes.cpp
  test_engine.cpp
  test_snapshot.cpp
  test_controller.cpp
)
target_link_libraries(farm_tests PRIVATE farm_core doctest::doctest farm2_warnings)
# view/SpriteDir.h is header-only pure math; tests may include it without raylib.
target_include_directories(farm_tests PRIVATE ${CMAKE_SOURCE_DIR})
target_compile_definitions(farm_tests PRIVATE FARM2_ASSET_DIR="${FARM2_ASSET_DIR}")
add_test(NAME farm_tests COMMAND farm_tests)
