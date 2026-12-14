@echo off
rem Build sunnyworld_viewer.exe natively on Windows (MSVC BuildTools + Ninja SDL3).
rem Prereq: run windows\build-sdl3.bat once (produces build-win\sdl3\SDL3.dll+lib).
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cd /d D:\mine\sim_lab
if not exist build-win\sdl3\SDL3.lib (
  echo SDL3 not built - run windows\build-sdl3.bat first
  exit /b 1
)
set OUT=build-win\viewer
if not exist %OUT% mkdir %OUT%
set INC=/Iinclude /Ithird_party/lang-host/include /Ithird_party/lang-host/ggml/include /Ithird_party/SDL-main/include /Ithird_party/imgui /Ithird_party/imgui/backends
set FILES=src\*.cpp src\render\*.cpp src\render\sdl\*.cpp third_party\imgui\imgui.cpp third_party\imgui\imgui_draw.cpp third_party\imgui\imgui_tables.cpp third_party\imgui\imgui_widgets.cpp third_party\imgui\backends\imgui_impl_sdl3.cpp third_party\imgui\backends\imgui_impl_sdlrenderer3.cpp
cl /nologo /std:c++20 /O2 /MD /EHsc /MP /DUNICODE /D_UNICODE %INC% %FILES% /Fo%OUT%\ /Fe%OUT%\sunnyworld_viewer.exe /link build-win\sdl3\SDL3.lib
if errorlevel 1 exit /b 1
copy /y build-win\sdl3\SDL3.dll %OUT%\ >nul
echo BUILT %OUT%\sunnyworld_viewer.exe
