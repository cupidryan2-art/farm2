add_executable(farm_sim farm_sim/main.cpp farm_sim/Solver.cpp)
target_link_libraries(farm_sim PRIVATE farm_core farm2_warnings)
target_include_directories(farm_sim PRIVATE ${CMAKE_SOURCE_DIR}/tools/farm_sim)
target_compile_definitions(farm_sim PRIVATE FARM2_ASSET_DIR="${FARM2_ASSET_DIR}")
