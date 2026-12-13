@echo off
rem ============================================================================
rem  prepare-dc-assets.cmd -- leave dc_assets\Data ready to be packed.
rem
rem  The DC client loads pre-converted .dt textures, aligned .d3m models, and
rem  pre-decrypted Terrain*.bin object streams. The PC tree (bin\Client\Data)
rem  still boots but every texture load fails at runtime ("DTFAIL" in
rem  serial.log): untextured terrain, blank HUD, no map objects.
rem
rem  Called by build-dc.cmd (and therefore by make-cdi.cmd).
rem ============================================================================

setlocal EnableDelayedExpansion
cd /d "%~dp0."

set "ASSETS=%~dp0dc_assets"

rem First run (or a wiped dc_assets): full conversion, ~2000 files, slow.
if not exist "%ASSETS%\Data\World1\TileGrass01.dt" (
    echo [assets] dc_assets\Data missing - converting PC assets ^(first run, slow^)...
    call "%~dp0convert-assets.cmd"
    if errorlevel 1 goto :fail
)

rem The fixups are deterministic: only re-run them when dc_assets changed, so
rem a source-only rebuild goes straight to compiling.
rem NOTE: python here is MSYS2's, which cannot open absolute "C:\..." arguments;
rem pass relative forward-slash paths (the script already cd'd to this folder).
set "RUN_FIXUPS=1"
for /f %%F in ('python tools/check_fixups.py dc_assets') do set "RUN_FIXUPS=%%F"
if not "!RUN_FIXUPS!"=="1" (
    echo [assets] dc_assets\Data up to date.
    exit /b 0
)

echo [assets] running DC asset fixups...
rem Convert every model before generating the login-specific trimmed player.
python tools/convert_models.py ../../../bin/Client/Data dc_assets/Data
if errorlevel 1 goto :fail
rem Login preview needs a trimmed player model to fit the 16 MB heap.
python tools/make_login_player.py ../../../bin/Client/Data/Player/player.bmd dc_assets/Data/Player/player_login.d3m
if errorlevel 1 goto :fail
rem Alpha-preserving .dt variants for the ship rigging (.tga/.OZT sources).
python tools/make_tga_variants.py
if errorlevel 1 goto :fail
rem Asset index for the DC ring-buffer streaming cache.
python tools/gen_manifest.py dc_assets/Data
if errorlevel 1 goto :fail
rem Pre-decrypted, aligned binary map objects (no runtime decryption on DC).
python tools/make_obj_bin.py dc_assets/Data
if errorlevel 1 goto :fail
echo. > "%ASSETS%\.fixups_done"
echo [assets] dc_assets\Data ready.
exit /b 0

:fail
echo.
echo ASSET PREPARATION FAILED - the CDI would have no usable textures.
echo   Convert from scratch: convert-assets.cmd
exit /b 1
