# Third-party dependencies, fetched at configure time (pinned versions, release tarballs).
include(FetchContent)

# CMake >= 4 refuses projects declaring cmake_minimum_required < 3.5 (doctest 2.4.11 does).
set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "" FORCE)
set(FETCHCONTENT_QUIET ON)

# nlohmann/json 3.11.3 (MIT) — header only, used by core (LevelLoader, TrackPath) and view.
FetchContent_Declare(nlohmann_json
  URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
  URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
set(JSON_Install OFF CACHE INTERNAL "")
FetchContent_MakeAvailable(nlohmann_json)

if(FARM2_BUILD_VIEW)
  # raylib 5.5 (zlib license).
  FetchContent_Declare(raylib
    URL https://github.com/raysan5/raylib/archive/refs/tags/5.5.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(BUILD_GAMES    OFF CACHE BOOL "" FORCE)
  set(CUSTOMIZE_BUILD OFF CACHE BOOL "" FORCE)
  if(EMSCRIPTEN)  # web build (tools/build_web.sh): WebGL 2, so NPOT textures may have mipmaps
    set(PLATFORM "Web" CACHE STRING "" FORCE)
    set(OPENGL_VERSION "ES 3.0" CACHE STRING "" FORCE)
  endif()
  FetchContent_MakeAvailable(raylib)
endif()

if(FARM2_BUILD_TESTS)
  # doctest 2.4.11 (MIT).
  FetchContent_Declare(doctest
    URL https://github.com/doctest/doctest/archive/refs/tags/v2.4.11.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  set(DOCTEST_WITH_TESTS OFF CACHE BOOL "" FORCE)
  set(DOCTEST_NO_INSTALL ON CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(doctest)
endif()
