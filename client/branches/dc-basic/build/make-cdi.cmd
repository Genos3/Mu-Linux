@echo off
rem ============================================================================
rem  make-cdi.cmd -- build mu.elf + mu_full.cdi in this folder.
rem
rem  The disc is always packed from dc_assets\Data: the DC client only loads
rem  pre-converted .dt PVR textures, baked terrain light, and pre-decrypted
rem  Terrain*.bin object streams. build-dc.cmd prepares that tree when needed.
rem ============================================================================

setlocal
cd /d "%~dp0."

call "%~dp0build-dc.cmd"
if errorlevel 1 exit /b 1

set "DATA=%~dp0dc_assets\Data"

rem Defensive: never pack a tree the console cannot render.
if not exist "%DATA%\World1\TileGrass01.dt" (
  echo [ERROR] "%DATA%" is not a DC asset tree: no World1\TileGrass01.dt.
  echo         Run convert-assets.cmd to regenerate the complete DC asset tree.
  exit /b 1
)

echo Packing CDI from %DATA% ...
"%~dp0tools\mkdcdisc.exe" -e mu.elf -d "%DATA%" -o mu_full.cdi --allow-overwrite
if errorlevel 1 exit /b 1
echo CDI: %~dp0mu_full.cdi
