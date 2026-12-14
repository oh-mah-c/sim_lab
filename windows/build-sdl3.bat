@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cd /d D:\mine\sim_lab
if not exist build-win\sdl3\build.ninja (
  cmake -S third_party/SDL-main -B build-win/sdl3 -G Ninja -DCMAKE_BUILD_TYPE=Release ^
    -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF -DSDL_INSTALL=OFF ^
    -DSDL_VULKAN=OFF -DSDL_RENDER_VULKAN=OFF -DSDL_GPU=OFF -DSDL_RENDER_GPU=OFF ^
    -DSDL_HIDAPI=OFF -DSDL_AUDIO=OFF || exit /b 1
)
cmake --build build-win/sdl3 -j || exit /b 1
echo SDL3_DONE
