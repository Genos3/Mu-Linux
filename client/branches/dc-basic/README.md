# dc-basic

Dreamcast port branch derived from `branches/pc-basic`: plain C-style code
(plain structs, arrays, functions; no STL / `std::`, classes, templates or
exceptions), OpenGL 4.3 core baseline on PC, PNG-only converted assets.

The goal is to migrate the DC-specific code from `branches/dc` into this
simplified codebase, keeping the C-like style of `pc-basic` and the existing
DC asset pipeline (`.dt` PVR textures, `.d3m` models, `.bin` terrain object
streams, pre-baked font glyphs).

## Layout

- `src/` — copied from `pc-basic` (migration in progress)
- `build/` — DC build/asset scripts copied from `branches/dc/build`
  (`build-dc.cmd`, `make-cdi.cmd`, `convert-assets.cmd`, `Makefile.kos`, ...)
  plus `build.cmd` / `rebuild.cmd` for a MinGW PC check build
- `tools/`, `lib/`, `cmake/`, `tests/` — from `pc-basic`
- `bin/Client/Data/` — empty for now; DC uses pre-converted assets in
  `build/dc_assets/Data` produced by `convert-assets.cmd`

## Style rules

- C-like only: plain structs, arrays, functions; zero real `std::` in `src/`.
- Keep the `pc-basic` simplification: PNG-only on PC, GDI text on Windows,
  no HarfBuzz/SDLFont runtime stack; on DC use the pre-baked glyph atlas
  (`DCFontBaked.cpp`) and `.dt` textures.
- Reference implementation for DC-specific behaviour: `branches/dc`.
