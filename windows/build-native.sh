#!/usr/bin/env bash
# Native Windows x64 build via zig c++ (clang -> GNU extensions OK, no MSVC
# porting needed). Produces windows-build/sunnyworld_viewer.exe.
#
#   ZIG=/d/tools/zig-windows-x86_64-0.13.0/zig.exe ./build-native.sh
#
# SDL3 comes from the official mingw devel package (SDL_PREFIX below); the
# matching SDL3.dll must sit next to the exe at runtime.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"

ZIG=${ZIG:-/d/tools/zig-windows-x86_64-0.13.0/zig.exe}
SDL_PREFIX=${SDL_PREFIX:-D:/tools/sdl3-mingw/SDL3-3.4.22/x86_64-w64-mingw32}
[ -x "$ZIG" ] || ZIG=$(command -v zig || true)
[ -n "$ZIG" ] || { echo "zig not found (set ZIG=...)"; exit 1; }
[ -f "$SDL_PREFIX/lib/libSDL3.dll.a" ] || {
    echo "SDL3 mingw devel not found at $SDL_PREFIX"; exit 1; }

OUT=$ROOT/windows-build
mkdir -p "$OUT"

INC="-Iinclude -Ithird_party/lang-host/include -Ithird_party/lang-host/ggml/include"
INC="$INC -I$SDL_PREFIX/include -Ithird_party/imgui -Ithird_party/imgui/backends"

SRCS=$(ls src/*.cpp src/render/*.cpp src/render/sdl/*.cpp \
       third_party/imgui/imgui.cpp third_party/imgui/imgui_draw.cpp \
       third_party/imgui/imgui_tables.cpp third_party/imgui/imgui_widgets.cpp \
       third_party/imgui/backends/imgui_impl_sdl3.cpp \
       third_party/imgui/backends/imgui_impl_sdlrenderer3.cpp)

"$ZIG" c++ -target x86_64-windows-gnu -std=c++20 -O2 -DUNICODE -D_UNICODE \
    $INC $SRCS "$SDL_PREFIX/lib/libSDL3.dll.a" \
    -lwinmm -limm32 -lole32 -loleaut32 -lversion -luuid -lsetupapi \
    -lshell32 -luser32 -lgdi32 \
    -o "$OUT/sunnyworld_viewer.exe"

cp -f "$SDL_PREFIX/bin/SDL3.dll" "$OUT/SDL3.dll"

# llama.cpp CPU backend variants (ggml-cpu-*.dll) are discovered by ggml's
# ggml_backend_load_all() via the EXE directory or CWD only — copy them next
# to the exe so the LLM works regardless of launch directory. The main
# llama.dll/ggml*.dll deps are preloaded by NarrativeHost from
# third_party/llama-build/bin instead.
LLAMA_BIN=$ROOT/third_party/llama-build/bin
if ls "$LLAMA_BIN"/ggml-cpu-*.dll >/dev/null 2>&1; then
    cp -f "$LLAMA_BIN"/ggml-cpu-*.dll "$OUT/"
fi
echo "==> built $OUT/sunnyworld_viewer.exe"
