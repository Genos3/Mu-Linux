@echo off
rem ============================================================================
rem  build-dc.cmd -- prepare DC assets + compile the "dc" branch -> mu.elf
rem
rem  dc_assets\Data is ALWAYS the asset tree used by the Dreamcast build; the
rem  PC tree (bin\Client\Data) has no .dt textures and cannot be rendered by
rem  the console. See convert-assets.cmd.
rem ============================================================================

setlocal
cd /d "%~dp0."

rem -- DreamSDK / KOS toolchain ----------------------------------------------
set "PATH=C:\games\DreamSDK\mingw64\bin;C:\games\DreamSDK\opt\toolchains\dc\sh-elf\bin;C:\games\DreamSDK\opt\toolchains\dc\kos\utils\build_wrappers;%PATH%"
set "KOS_BASE=C:\games\DreamSDK\opt\toolchains\dc\kos"
set "KOS_PORTS=C:\games\DreamSDK\opt\toolchains\dc\kos-ports"
set "KOS_LOADER=dc-tool-ip -t 127.0.0.1"

echo [1/3] Preparing DC assets (dc_assets\Data)...
call "%~dp0convert-assets.cmd" --if-needed
if errorlevel 1 goto :fail

echo [2/3] Building mu.elf (KOS at %KOS_BASE%)...
set KOS_DEPDIR=.build
mkdir .build 2>nul

"C:\games\DreamSDK\mingw64\bin\mingw32-make.exe" -f Makefile.kos -j4
if errorlevel 1 goto :fail

echo [3/3] Done.
echo   Output: %~dp0mu.elf
echo   Disc:   make-cdi.cmd  -^> %~dp0mu_full.cdi
echo   Run:    %KOS_LOADER% -x mu.elf
echo   See:    %~dp0..\src\Platform\Dreamcast\README.md
exit /b 0

:fail
echo.
echo BUILD FAILED (see messages above).
exit /b 1
