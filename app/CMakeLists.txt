add_executable(farm2 main.cpp)
target_link_libraries(farm2 PRIVATE farm_view farm_core farm2_warnings)
target_compile_definitions(farm2 PRIVATE FARM2_ASSET_DIR="${FARM2_ASSET_DIR}")
if(NOT EMSCRIPTEN)
  # app/Platform.h chains raylib's GLFW mouse-button callback (quick trackpad taps, step 5)
  target_include_directories(farm2 PRIVATE ${raylib_SOURCE_DIR}/src/external/glfw/include)
endif()

if(EMSCRIPTEN)
  # Web build -> <repo>/web/index.{html,js,wasm,data}: a folder that can be zipped and uploaded
  # to itch.io as an HTML5 game. assets/ is packed into index.data (served as /assets).
  set_target_properties(farm2 PROPERTIES
    OUTPUT_NAME index
    SUFFIX ".html"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/web")
  target_link_options(farm2 PRIVATE
    "--shell-file=${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html"
    "--preload-file=${CMAKE_SOURCE_DIR}/assets@/assets"
    "-sALLOW_MEMORY_GROWTH=1"
    "-sINITIAL_MEMORY=128MB"
    "-sSTACK_SIZE=1MB"
    "-sEXPORTED_FUNCTIONS=_main,_malloc,_free"
    # raylib's miniaudio reads Module.HEAPF32 in its Web Audio callback; recent Emscripten no
    # longer exports it by default (the callback would throw on every audio block)
    "-sEXPORTED_RUNTIME_METHODS=HEAPF32"
    "-sENVIRONMENT=web")
  set_property(TARGET farm2 APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html")
endif()
