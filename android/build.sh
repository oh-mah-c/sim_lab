#!/usr/bin/env bash
# Build all native components for Android (arm64-v8a) and stage the .so
# files into app/src/main/jniLibs/arm64-v8a/ for the Gradle APK build.
#
#   ./build.sh            # everything
#   ANDROID_ABI=x86_64 ./build.sh
#
# Requires: Android SDK+NDK (~/android-sdk by default), cmake (CMAKE env or
# /tmp/cmake-*/bin/cmake), and the vendored sources under third_party/.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
export PATH="$HOME/toolchain/bin:$PATH"   # g++/make live here (no system toolchain)
SDK=${ANDROID_HOME:-$HOME/android-sdk}
NDK=${ANDROID_NDK_HOME:-$SDK/ndk/27.2.12479018}
CMAKE=${CMAKE:-}
if [ -z "$CMAKE" ]; then
    for c in /tmp/cmake-*/bin/cmake cmake; do
        if command -v "$c" >/dev/null 2>&1; then CMAKE=$c; break; fi
    done
fi
[ -n "$CMAKE" ] || { echo "cmake not found (set CMAKE=...)"; exit 1; }

ABI=${ANDROID_ABI:-arm64-v8a}
PLATFORM=${ANDROID_PLATFORM:-android-24}
BUILD=$ROOT/android-build
OUT=$ROOT/android/app/src/main/jniLibs/$ABI
JOBS=${JOBS:-$(nproc)}

TC=$NDK/build/cmake/android.toolchain.cmake
CMAKE_ARGS=(-DCMAKE_TOOLCHAIN_FILE=$TC -DANDROID_ABI=$ABI
            -DANDROID_PLATFORM=$PLATFORM -DCMAKE_BUILD_TYPE=Release)

echo "==> NDK $NDK  ABI $ABI  platform $PLATFORM"

# ---- 1. llama.cpp -> libllama.so + libggml*.so -------------------------------
if [ ! -f "$BUILD/llama-stamp" ]; then
    echo "==> building llama.cpp"
    "$CMAKE" -S "$ROOT/third_party/llama.cpp" -B "$BUILD/llama" "${CMAKE_ARGS[@]}" \
        -DBUILD_SHARED_LIBS=ON \
        -DLLAMA_BUILD_TESTS=OFF -DLLAMA_BUILD_TOOLS=OFF \
        -DLLAMA_BUILD_EXAMPLES=OFF -DLLAMA_BUILD_SERVER=OFF \
        -DLLAMA_BUILD_APP=OFF -DLLAMA_OPENSSL=OFF -DLLAMA_CURL=OFF \
        -DGGML_OPENMP=OFF -DGGML_NATIVE=OFF
    "$CMAKE" --build "$BUILD/llama" -j"$JOBS"
    touch "$BUILD/llama-stamp"
fi

# ---- 2. SDL3 -> libSDL3.so ----------------------------------------------------
if [ ! -f "$BUILD/sdl3-stamp" ]; then
    echo "==> building SDL3"
    "$CMAKE" -S "$ROOT/third_party/SDL-main" -B "$BUILD/sdl3" "${CMAKE_ARGS[@]}" \
        -DSDL_SHARED=ON -DSDL_STATIC=OFF \
        -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF -DSDL_INSTALL=OFF \
        -DSDL_VULKAN=OFF -DSDL_RENDER_VULKAN=OFF -DSDL_GPU=OFF \
        -DSDL_RENDER_GPU=OFF -DSDL_HIDAPI=OFF
    "$CMAKE" --build "$BUILD/sdl3" -j"$JOBS"
    touch "$BUILD/sdl3-stamp"
fi

# ---- 3. libmain.so: simlab engine + viewer + imgui ---------------------------
echo "==> building libmain.so"
TRIPLE=$(case "$ABI" in arm64-v8a) echo aarch64;; armeabi-v7a) echo armv7a;; x86) echo i686;; x86_64) echo x86_64;; *) echo "$ABI";; esac)
APILVL=${PLATFORM#android-}
CXX=$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/$TRIPLE-linux-android$APILVL-clang++
OBJ=$BUILD/app-obj
mkdir -p "$OBJ" "$OUT"

INC="-I$ROOT/include -I$ROOT/third_party/lang-host/include \
     -I$ROOT/third_party/lang-host/ggml/include \
     -I$ROOT/third_party/SDL-main/include \
     -I$ROOT/third_party/imgui -I$ROOT/third_party/imgui/backends"
FLAGS="-std=c++20 -O2 -fPIC -DANDROID"

compile() {  # $1 = source, $2 = object
    "$CXX" $FLAGS $INC -c "$1" -o "$2"
}

mapfile -t SRCS < <(ls "$ROOT"/src/*.cpp "$ROOT"/src/render/*.cpp "$ROOT"/src/render/sdl/*.cpp)
OBJS=()
for s in "${SRCS[@]}"; do
    o="$OBJ/$(echo "${s#$ROOT/}" | tr '/' '_').o"
    if [ ! -f "$o" ] || [ "$s" -nt "$o" ]; then compile "$s" "$o"; fi
    OBJS+=("$o")
done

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

LLAMA_LIB=$BUILD/llama/bin
SDL_LIB=$BUILD/sdl3
"$CXX" -shared -o "$OUT/libmain.so" "${OBJS[@]}" \
    -L"$SDL_LIB" -lSDL3 -L"$LLAMA_LIB" -lllama \
    -static-libstdc++ -ldl -llog -landroid -lm

# ---- stage runtime libs ------------------------------------------------------
cp -f "$SDL_LIB"/libSDL3.so "$OUT/"
for f in "$LLAMA_LIB"/libllama.so* "$LLAMA_LIB"/libggml*.so*; do
    [ -e "$f" ] && cp -f "$f" "$OUT/"
done
# strip soname-versioned duplicates down to what the linker recorded
ls -la "$OUT"
echo "==> done. Next: cd android && ./gradlew assembleDebug"
