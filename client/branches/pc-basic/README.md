# pc-basic

A minimal, C-like PC client branch. The code comes from the `.43` PC client
(`client/src`); `MU-0.97d-Full/Source/Client/Main/src` is the **style reference**,
not the source. This branch is deliberately separate from `dc/` and `test/`.

## Goal

- Keep `.43` behavior, protocol and assets.
- Reduce the 26-folder, 553-file tree to a flat `src/` of small, plain modules,
  as in the 0.97d client (88 files, one `src` folder).
- Use simple C-style structures and functions. No new C++ abstractions.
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
- [ ] Module map from the 26 `.43` folders to the flat target names
- [ ] Migrate modules one at a time, keeping a working build
- [ ] MinGW build scripts under `build/`
- [ ] Smoke test: login, character select, enter game

The future Dreamcast port will branch from this tree, not from `dc/`.
