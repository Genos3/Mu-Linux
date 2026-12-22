@echo off
setlocal
rem MinGW-only build for the pc-basic branch (MSYS2 mingw64 + CMake + Ninja + SDL3).
rem Reuses the already-populated FetchContent sources from the .43 client build.

cd /d "%~dp0.."
set "PATH=C:\games\msys64\mingw64\bin;C:\Windows\System32;C:\Windows"

set DEPS=%~dp0..\..\..\build\msys2-mingw-x64\_deps
set OUT=%~dp0msys2-mingw-x64

cmake -S . -B "%OUT%" -G Ninja ^
  -DCMAKE_C_COMPILER=C:/games/msys64/mingw64/bin/cc.exe ^
  -DCMAKE_CXX_COMPILER=C:/games/msys64/mingw64/bin/c++.exe ^
  -DMU_PLATFORM_BACKEND=SDL3 ^
  -DFETCHCONTENT_SOURCE_DIR_MU_SDL="%DEPS%\mu_sdl-src" ^
  -DFETCHCONTENT_SOURCE_DIR_MU_FREETYPE="%DEPS%\mu_freetype-src" ^
  -DFETCHCONTENT_SOURCE_DIR_MU_HARFBUZZ="%DEPS%\mu_harfbuzz-src" ^
  -DFETCHCONTENT_SOURCE_DIR_MU_SHEENBIDI="%DEPS%\mu_sheenbidi-src" ^
  -DFETCHCONTENT_SOURCE_DIR_MU_MINIAUDIO="%DEPS%\mu_miniaudio-src"
if errorlevel 1 exit /b 1

cmake --build "%OUT%"
exit /b %errorlevel%
