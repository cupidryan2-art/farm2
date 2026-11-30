# farm_view: raylib presentation layer. Reads core, never the other way round.
add_library(farm_view STATIC
  Viewport.cpp
  ResourceManager.cpp
  TextUtil.cpp
  DrawUtil.cpp
  BoardView.cpp
  VehicleView.cpp
  FxView.cpp
  HudView.cpp
  Skin.cpp
  StartScreen.cpp
  GameScene.cpp
  AudioView.cpp
)
target_include_directories(farm_view PUBLIC ${CMAKE_SOURCE_DIR})
target_link_libraries(farm_view PUBLIC farm_core raylib PRIVATE farm2_warnings)
