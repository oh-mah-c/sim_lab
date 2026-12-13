#!/usr/bin/env bash
# Cross-build sunnyworld_viewer.exe for Windows x86_64 via zig c++
# (bundled clang + MinGW-w64 headers/libs — no Windows machine needed).
#
#   ./build.sh
#
# Produces windows-build/sunnyworld_viewer.exe. Runtime deps that must ship
# next to the exe: SDL3.dll (from SDL3-devel-*-mingw) and optionally the
# llama.cpp DLLs + GGUF under third_party/ (see package script).
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
ZIG=${ZIG:-/tmp/zig-linux-x86_64-0.13.0/zig}
[ -x "$ZIG" ] || ZIG=$(command -v zig || true)
[ -n "$ZIG" ] || { echo "zig not found (set ZIG=...)"; exit 1; }

SDL_PREFIX=${SDL_PREFIX:-/tmp/sdl3-mingw/SDL3-3.4.22/x86_64-w64-mingw32}
[ -d "$SDL_PREFIX/include/SDL3" ] || {
    echo "SDL3 mingw devel not found at $SDL_PREFIX"; echo "download SDL3-devel-*-mingw.zip and extract"; exit 1; }

OUT=$ROOT/windows-build
OBJ=$OUT/obj
mkdir -p "$OBJ"

CXX="$ZIG c++ -target x86_64-windows-gnu -std=c++20 -O2 -DUNICODE -D_UNICODE"
INC="-I$ROOT/include -I$ROOT/third_party/lang-host/include \
     -I$ROOT/third_party/lang-host/ggml/include \
     -I$SDL_PREFIX/include \
     -I$ROOT/third_party/imgui -I$ROOT/third_party/imgui/backends"

compile() {  # $1 = source, $2 = object
    $CXX $INC -c "$1" -o "$2"
}

# engine + SDL-free render core
mapfile -t SRCS < <(ls "$ROOT"/src/*.cpp "$ROOT"/src/render/*.cpp)
OBJS=()
for s in "${SRCS[@]}"; do
    o="$OBJ/$(echo "${s#$ROOT/}" | tr '/' '_').o"
    if [ ! -f "$o" ] || [ "$s" -nt "$o" ]; then compile "$s" "$o"; fi
    OBJS+=("$o")
done

# Dear ImGui
for s in imgui.cpp imgui_draw.cpp imgui_tables.cpp imgui_widgets.cpp; do
    o="$OBJ/imgui_$s.o"
    if [ ! -f "$o" ] || [ "$ROOT/third_party/imgui/$s" -nt "$o" ]; then
        compile "$ROOT/third_party/imgui/$s" "$o"; fi
    OBJS+=("$o")
done
for s in imgui_impl_sdl3.cpp imgui_impl_sdlrenderer3.cpp; do
    o="$OBJ/$s.o"
    if [ ! -f "$o" ] || [ "$ROOT/third_party/imgui/backends/$s" -nt "$o" ]; then
        compile "$ROOT/third_party/imgui/backends/$s" "$o"; fi
    OBJS+=("$o")
done

# viewer
mapfile -t VSRC < <(ls "$ROOT"/src/render/sdl/*.cpp)
for s in "${VSRC[@]}"; do
    o="$OBJ/$(echo "${s#$ROOT/}" | tr '/' '_').o"
    if [ ! -f "$o" ] || [ "$s" -nt "$o" ]; then compile "$s" "$o"; fi
    OBJS+=("$o")
done

$CXX "${OBJS[@]}" "$SDL_PREFIX/lib/libSDL3.dll.a" \
    -lwinmm -limm32 -lole32 -loleaut32 -lversion -luuid -lsetupapi \
    -lshell32 -luser32 -lgdi32 \
    -o "$OUT/sunnyworld_viewer.exe"
echo "==> built $OUT/sunnyworld_viewer.exe"
