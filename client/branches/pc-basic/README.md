# pc-basic

A minimal, C-like PC client branch. The code comes from the `.43` PC client
(`client/src`); `MU-0.97d-Full/Source/Client/Main/src` is the **style reference**,
not the source. This branch is deliberately separate from `dc/` and `test/`.

## Goal

- **MinGW only.** MSVC projects, `.vcxproj` and MSVC-specific macros are not used.
  Build with `build\build-pc-mingw.cmd` (MSYS2 `mingw64` + CMake + Ninja + SDL3,
  the same toolchain that builds the `.43` PC client).
- **C style only.** Plain structs, arrays and functions. No classes, no STL /
  `std::`, no templates, no virtuals, no exceptions, no new C++ abstractions.
  The 0.97d client is the reference for this minimal style, not for the code.
- Keep `.43` behavior, protocol and assets.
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

`src/` currently holds the untouched `.43` tree. The migration is incremental:
map a `.43` folder to one of these modules, move the code with its existing
behavior, build, then repeat. No behavior changes without an explicit request.

## Status

- [x] Snapshot of the `.43` PC client in `src/`
- [x] Module map from the 26 `.43` folders to the flat target names (`MODULE_MAP.md`)
- [x] MinGW-only build script under `build\build-pc-mingw.cmd`
- [x] Verified build of the untouched snapshot (`build/msys2-mingw-x64/main.exe`)
- [x] Flattened all 26 top-level folders (477 files now in `src/` root)
- [x] Verified MinGW build after every migration batch
- [ ] Flatten the remaining nested subdirectories (`Net/Protocol`, `Net/Recv`,
      `Platform/{GL,Posix,SDL3,Win32}`, `Render/Backend`, `Render/Texture`)
- [ ] Merge the flat files into the ~24 target modules and strip remaining
      C++ constructs (classes, STL, templates, exceptions)
- [ ] Smoke test: login, character select, enter game

The future Dreamcast port will branch from this tree, not from `dc/`.
