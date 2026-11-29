add_executable(farm2 main.cpp LayoutPreview.cpp)
target_link_libraries(farm2 PRIVATE farm_view farm_core farm2_warnings)
target_compile_definitions(farm2 PRIVATE FARM2_ASSET_DIR="${FARM2_ASSET_DIR}")
