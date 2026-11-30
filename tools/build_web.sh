#!/bin/zsh
# Web build (Emscripten / WebAssembly, raylib PLATFORM_WEB, WebGL 2) -> web/
#   tools/build_web.sh            build
#   tools/build_web.sh serve      build, then serve web/ on http://localhost:8080 (and the LAN, no cache)
#   tools/build_web.sh zip        build, then pack web/ into farm2-web.zip (index.html at the zip root: itch.io)
# Needs emsdk in ~/emsdk (or EMSDK set): git clone https://github.com/emscripten-core/emsdk.git ~/emsdk
#   && cd ~/emsdk && ./emsdk install latest && ./emsdk activate latest
set -e
cd "$(dirname "$0")/.."
source "${EMSDK:-$HOME/emsdk}/emsdk_env.sh" >/dev/null 2>&1
emcmake cmake -S . -B build-web -DCMAKE_BUILD_TYPE=Release -DFARM2_BUILD_TESTS=OFF >/dev/null
cmake --build build-web -j
ls -lh web/index.*
if [[ "$1" == "zip" ]]; then
  rm -f farm2-web.zip
  (cd web && zip -q -9 ../farm2-web.zip index.html index.js index.wasm index.data)
  ls -lh farm2-web.zip
fi
if [[ "$1" == "serve" ]]; then
  python3 tools/serve_web.py  # no-cache local server, prints the computer and phone URLs
fi
