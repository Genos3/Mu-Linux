# Building the Dreamcast port

All commands run from this folder (`client/branches/dc/build`). Double-click the
`.cmd` files or run them from a command prompt.

## Normal build

```
make-cdi.cmd
```

This:
1. prepares `dc_assets\Data` (`prepare-dc-assets.cmd`): converts the PC assets
   on the very first run, then runs the small Python fixups (login player trim,
   `.dt` TGA variants, asset manifest, pre-decrypted object binaries)
2. compiles `mu.elf` (KOS/DreamSDK toolchain)
3. packs `mu_full.cdi` from `dc_assets\Data`

For source-only edits this one command is enough. The conversion and the four
fixups are skipped when `dc_assets` is unchanged; only the CDI repack runs every
time (~712 MB).

## Why always `dc_assets`

The console client only loads pre-converted `.dt` PVR textures and the
pre-decrypted `Terrain*.bin` object streams. Packing the PC tree
(`bin\Client\Data`, which holds `.OZJ/.OZT/.tga/.jpg`) still boots, but every
texture load fails at runtime:

```
DTFAIL open Data\World1/TileGrass01.dt
WORLD: tiles: slot35=0 slot36=0 slot37=0 slot40=0
OBJSTREAM: open failed Data/World1/Terrain1.bin
```

The result looks like a renderer regression (untextured brown terrain, blank
HUD, no map objects) but it is the disc contents. `make-cdi.cmd` therefore has
no "PC data" mode and refuses to pack a tree without `World1\TileGrass01.dt`.

## Other commands

| Command | Purpose |
|---|---|
| `build-dc.cmd` | prepare assets + compile `mu.elf` (no CDI) |
| `prepare-dc-assets.cmd` | convert (if missing) + run the Python fixups |
| `convert-assets.cmd` | force a full re-conversion of `dc_assets\Data` (~2000 files, slow) |
| `rebuild.cmd` | clean full `-j4` rebuild of `mu.elf`; needed after editing shared headers |
| `run-flycast.cmd` | launch `mu_full.cdi` in the current Flycast |
| `snapshot-src-dc.cmd` | commit a local git backup of `..\src` before risky edits |

`mu.elf`, `*.cdi`, `*.log` and generated folders are gitignored here.

## Linux

The same flow works from shell scripts:

```
export KOS_BASE=/path/to/KallistiOS       # default: $HOME/dreamsdk/kos
export KOS_PORTS=/path/to/kos-ports       # default: $HOME/dreamsdk/kos-ports
./convert_assets.sh                       # first time only
./build_dc.sh                             # ELF + fixups + mu_full.cdi
```

The scripts create symlinks instead of Windows junctions. CDI packing needs
either a native `mkdcdisc` on `PATH` or `wine` with `tools/mkdcdisc.exe`.

The same shell scripts work on **x86 macOS**: install GNU make (`brew install
make`) - the script picks `gmake` automatically on Darwin. Linux/macOS users
also need an sh-elf KOS toolchain at `KOS_BASE`.

## Test scene

The DC build is compiled with `MU_TEST_SCENE_MAP` (in `src\globals.cpp`), so it
boots straight into Lorencia at grid (125,125) - no login/server needed.

That test-display mode skips `OpenWorldModels`/`Scene_LoadWorldAssets`, so static
map props come from the object stream (`Data/World1/Terrain1.bin`); monsters and
item meshes are not loaded. Serial output goes to Flycast's `bin\serial.log`
(look for `SCENE: 5 -> INGAME/MAP`).
