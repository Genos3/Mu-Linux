# pc-basic

A minimal, C-like PC client branch. The code comes from the `.43` PC client
(`client/src`); `MU-0.97d-Full/Source/Client/Main/src` is the **style reference**,
not the source. This branch is deliberately separate from `dc/` and `test/`.

## Goal

- **MinGW only.** MSVC projects, `.vcxproj` and MSVC-specific macros are not used.
  Build with `build\build-pc-mingw.cmd` (MSYS2 `mingw64` + CMake + Ninja + SDL3,
  the same toolchain that builds the `.43` PC client).
- **C style for all new/migrated code.** Plain structs, arrays and functions;
  no STL / `std::`, no new classes, templates, virtuals or exceptions. Untouched
  OpenGL backend files from the `.43` snapshot keep their original syntax but
  are closed to new C++ constructs. The 0.97d client is the style reference.
- Keep `.43` gameplay behavior, protocol and assets.
- **Drop port-only additions that were never in the original game:** benchmark
  mode, minidumps, crash diagnostics and debug logging are removed. Do not
  reintroduce them.
- **OpenGL 4.3 only, PNG images only.** The multi-backend/WebGPU abstraction,
  vcpkg/Dawn triplets and backend-selection UI have been removed. Non-PNG image
  codecs (TGA/JPG/OZT/OZJ, stb_image) are obsolete here and will be dropped
  rather than ported to C style.
- **3D format: `BMD`/`SMD` on PC.** The DC `.d3m` format is used only by the
  Dreamcast branch (`dc-basic`); do not convert the PC loaders to it.
- Reduce the 26-folder, 553-file tree to a flat `src/` of small, plain modules,
  as in the 0.97d client (88 files, one `src` folder).
- **Do not carry over the `Zzz` file prefixes.** The 0.97d reference names its
  files `ZzzScene.cpp`, `ZzzInventory.cpp`, ...; here they become `Scene.cpp`,
  `Inventory.cpp`, etc.

## Target module names

| 0.97d reference | this branch |
|---|---|
| `ZzzAI.cpp/.h` | `AI.cpp/.h` |
| `ZzzBMD.cpp/.h` | `BMD.cpp/.h` |
| `ZzzCharacter.cpp/.h` | `Character.cpp/.h` |
| `ZzzEffect*.cpp/.h` | `Effect*.cpp/.h` |
| `ZzzInfomation.cpp/.h` | `Info.cpp/.h` |
| `ZzzInterface.cpp/.h` | `Interface.cpp/.h` |
| `ZzzInventory.cpp/.h` | `Inventory.cpp/.h` |
| `ZzzLodTerrain.cpp/.h` | `Terrain.cpp/.h` |
| `ZzzMathLib.cpp/.h` | `MathLib.cpp/.h` |
| `ZzzObject.cpp/.h` | `Object.cpp/.h` |
| `ZzzOpenData.cpp/.h` | `OpenData.cpp/.h` |
| `ZzzOpenglUtil.cpp/.h` | `OpenGLUtil.cpp/.h` |
| `ZzzScene.cpp/.h` | `Scene.cpp/.h` |
| `ZzzTexture.cpp/.h` | `Texture.cpp/.h` |

The migration is incremental: merge a module's files, strip C++ constructs,
drop anything obsolete under the target stack above, build, then repeat.

## Status

- [x] Snapshot of the `.43` PC client in `src/`
- [x] Module map from the 26 `.43` folders to the flat target names (`MODULE_MAP.md`)
- [x] MinGW-only build script under `build\build-pc-mingw.cmd`
- [x] Verified build of the untouched snapshot (output now `bin/Client/main.exe`)
- [x] Flattened all folders except `Platform/SDL3` (541 flat files)
- [x] Removed Debug and diagnostics additions (Benchmark, MiniDump,
      Win32/PosixDiagnostics, debug.log hook, CRT heap hooks)
- [x] Merged `MathLib`, `Config`, `Misc` in C style
- [x] Verified MinGW build after every step
- [x] Remove WebGPU/multi-backend dispatch; OpenGL-only direct calls
- [x] PNG-only image codec (decode and screenshots); non-PNG codecs removed\n- [x] Convert all OZJ/OZT textures from the original `client/bin/Client/Data`
      (read-only) into `pc-basic/bin/Client/Data` as PNG via `tools/pngconv.cpp`
      (1791 PNGs, OZJ preferred when both OZJ and OZT exist for one texture),
      copying all other assets verbatim. `build\build-pc-mingw.cmd` places
      `main.exe` in `pc-basic/bin/Client/` alongside `Data/` and `Config.ini`.
      Hardcoded `.jpg`/`.tga` strings still work because `Texture_Load` swaps
      the extension to `.png`.
- [x] Smoke test: login, character select, enter game (verified manually)

The flat `src/` layout is final: there is no planned merge into ~24 modules.
"C style only" means zero real `std::` / STL containers / new C++ abstractions
in code; remaining class/template syntax in untouched OpenGL backend files is
left alone rather than rewritten for cosmetic reasons. BMD/SMD stays the PC 3D
format — the Dreamcast `.d3m` format belongs to `dc-basic`, not here.

The Dreamcast port branches from this tree as `branches/dc-basic`, not from `dc/`.
