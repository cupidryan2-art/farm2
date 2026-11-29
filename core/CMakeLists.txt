# farm_core: pure C++17 gameplay core. It must not see raylib (CLAUDE.md rule 1):
# it links only nlohmann_json, so an accidental #include <raylib.h> fails to compile,
# and tools/check_core_deps.sh (ctest) catches it textually as well.
add_library(farm_core STATIC
  common/Assert.cpp
  common/Rng.cpp
  board/TrackPath.cpp
  board/RingLayout.cpp
  board/BoardModel.cpp
  board/RefillPlanner.cpp
  parking/ParkingLot.cpp
  parking/ParkingGenerator.cpp
  game/LayoutConfig.cpp
  game/LevelConfig.cpp
  game/LevelLot.cpp
  game/RouteNetwork.cpp
  game/SlotManager.cpp
  game/World.cpp
  game/RuleEngine.cpp
  game/Snapshot.cpp
  controller/GameController.cpp
)
target_include_directories(farm_core PUBLIC ${CMAKE_SOURCE_DIR})
target_link_libraries(farm_core PUBLIC nlohmann_json::nlohmann_json PRIVATE farm2_warnings)
