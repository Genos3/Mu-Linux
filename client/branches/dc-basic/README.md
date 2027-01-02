# dc-basic

Dreamcast port branch derived from `branches/pc-basic`: plain C-style code
(plain structs, arrays, functions; no STL / `std::`, classes, templates or
exceptions), OpenGL 4.3 core baseline on PC, PNG-only converted assets.

The goal is to migrate the DC-specific code from `branches/dc` into this
simplified codebase, keeping the C-like style of `pc-basic` and the existing
DC asset pipeline (`.dt` PVR textures, `.d3m` models, `.bin` terrain object
streams, pre-baked font glyphs).

## Layout

- `src/` — `pc-basic` flat core plus `__DREAMCAST__` guards and DC backend:
  - `DCPVR.cpp` — PVR2 backend (`GfxDevice::*`, `BufferedDraw::Backend`,
    `TerrainRendererGL::*`, `.dt` uploads, SH4ZAM direct rendering)
  - `DCGlue.cpp` — `ImageCodec`, `OpenPNG`, `MeshDraw::Draw` (CPU skinning
    geometry via `MeshTopology`), `Skinning` stubs
  - `SoundDC.cpp` — `CSound`, `LoadWaveFile`/`PlayBuffer`/`Sound_StopBuffer`,
    `Music_*`, `EmoteSound_*`, chat/notice timers, sprite pool
  - `DCAudio.cpp` — AICA `sfxmgr` backend (SFX only; music streaming pending)
  - `FontFrontendDC.cpp` + `DCFontBaked.cpp` — baked glyph coverage, no FreeType
  - `DCPlatform.h`, `DCFileSystem.cpp`, `DCInput.cpp`, `DCSocket.cpp`,
    `DCTimer.cpp`, `DCWindow.cpp`, `DCPresent.cpp`, `DCDebugOverlay.cpp`,
    `DCAssetCache.cpp`, `DCInit.cpp`, `DCIdentity.cpp`, `DCNativeBridge.cpp`
- `build/` — DC build/asset scripts copied from `branches/dc/build`
  (`build-dc.cmd`, `make-cdi.cmd`, `convert-assets.cmd`, `Makefile.kos`, ...)
  plus `build.cmd` / `rebuild.cmd` for a MinGW PC check build
- `tools/`, `lib/`, `cmake/`, `tests/` — from `pc-basic`
- `bin/Client/Data/` — empty for now; DC uses pre-converted assets in
  `build/dc_assets/Data` produced by `convert-assets.cmd`

## Build

- Dreamcast build: `build\build-dc.cmd` or `mingw32-make -f Makefile.kos -j4`
  in `build/` (DreamSDK KOS toolchain), producing `build/mu.elf`.
- Disc image: `build\make-cdi.cmd` → `build/mu_full.cdi` (uses `build/dc_assets/Data`).
- Assets: `build\convert-assets.cmd` (offline conversion of `client/bin/Client/Data`).

## Status

- [x] Shared `pc-basic` core compiles under KOS (`__DREAMCAST__` guards)
- [x] DC platform, PVR rendering, AICA SFX, baked fonts and asset cache migrated
- [x] `mu.elf` and `mu_full.cdi` build cleanly; zero `std::` in `src/`
- [x] DC-sized globals + 3x3 streamed `TerrainLightCache` (pre-baked
      `TerrainLightCells.bin`) replace PC-sized static terrain arrays
- [ ] Port `Scene_ObjectsStreaming` + `ModelRing` (3x3 cell object streaming,
      bounded model ring) from `branches/dc`
- [ ] Verify boot on Flycast / hardware
- [ ] AICA music/emote-voice streaming backend (currently stubbed)

## Style rules

- C-like only: plain structs, arrays, functions; zero real `std::` in `src/`.
- Keep the `pc-basic` simplification: PNG-only on PC, GDI text on Windows,
  no HarfBuzz/SDLFont runtime stack; on DC use the pre-baked glyph atlas
  (`DCFontBaked.cpp`) and `.dt` textures.
- Reference implementation for DC-specific behaviour: `branches/dc`.
