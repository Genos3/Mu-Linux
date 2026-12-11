@echo off
rem ============================================================================
rem  make-fast.cmd -- incremental source-only rebuild (no asset fixups).
rem
rem  Use this while iterating on C/C++ changes: it runs the same incremental
rem  mingw32-make dependency build as build-dc.cmd, then repacks the CDI. It
rem  deliberately skips prepare-dc-assets.cmd, which is only needed when
rem  dc_assets\Data changes.
rem ============================================================================

setlocal
cd /d "%~dp0."

set "PATH=C:\games\DreamSDK\mingw64\bin;C:\games\DreamSDK\opt\toolchains\dc\sh-elf\bin;C:\games\DreamSDK\opt\toolchains\dc\kos\utils\build_wrappers;%PATH%"
set "KOS_BASE=C:\games\DreamSDK\opt\toolchains\dc\kos"
set "KOS_PORTS=C:\games\DreamSDK\opt\toolchains\dc\kos-ports"
set "KOS_DEPDIR=.build"

mkdir .build 2>nul

echo [fast] compiling changed sources...
"C:\games\DreamSDK\mingw64\bin\mingw32-make.exe" -f Makefile.kos -j4
if errorlevel 1 goto :fail

echo [fast] packing CDI...
"%~dp0tools\mkdcdisc.exe" -e mu.elf -d "%~dp0dc_assets\Data" -o mu_full.cdi --allow-overwrite
if errorlevel 1 goto :fail

echo [fast] done: %~dp0mu_full.cdi
exit /b 0

:fail
echo.
echo FAST BUILD FAILED
exit /b 1
