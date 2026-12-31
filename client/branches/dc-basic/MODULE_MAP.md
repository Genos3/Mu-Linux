# Module map: `.43` folders -> flat `src/`

Counts are from the snapshot (553 files across 26 folders). The target keeps the
0.97d client's flat layout but **drops every `Zzz` prefix**. Names describe the
module, not the original file. This is a migration plan; no code has moved yet.

| `.43` folder (files) | target flat module(s) |
|---|---|
| `Combat` (12) | `Combat.cpp/.h`, `Skills.cpp/.h` |
| `Config` (6) | `Config.cpp/.h`, `UserSettings.cpp/.h`, `ServerConfig.cpp/.h` |
| `Core` (13) | `Runtime.cpp/.h`, `ResourceLimits.cpp/.h` |
| `Debug` (3) | **removed** — benchmark/diagnostics were not in the original game |
| `Entity` (26) | `Object.cpp/.h`, `Character.cpp/.h`, `CharacterEffect.cpp/.h` |
| `Game` (36) | `Game.cpp/.h`, `Map.cpp/.h`, `Timer.cpp/.h` |
| `GameGuard` (3) | `GameGuard.cpp/.h` |
| `Input` (6) | `Input.cpp/.h`, `Cursor.cpp/.h` |
| `Item` (37) | `Inventory.cpp/.h`, `Item.cpp/.h`, `Info.cpp/.h` |
| `Local` (3) | `ClientText.cpp/.h` |
| `Math` (3) | `MathLib.cpp/.h` |
| `Model` (12) | `BMD.cpp/.h`, `Model.cpp/.h` |
| `Monster` (3) | `Monster.cpp/.h` |
| `Net` (27) | `Network.cpp/.h`, `Crypto.cpp/.h` |
| `Party` (2) | `Party.cpp/.h` |
| `Path` (2) | `Path.cpp/.h` |
| `Physics` (2) | `Cloth.cpp/.h` |
| `Platform` (24) | `Platform.cpp/.h`, `OpenGLUtil.cpp/.h`, `Window.cpp/.h` |
| `Render` (133) | `Render.cpp/.h`, `Camera.cpp/.h`, `Effect.cpp/.h`, `EffectParticle.cpp/.h`, `Sprite.cpp/.h`, `HUD.cpp/.h`, `Mesh.cpp/.h` |
| `Scene` (29) | `Scene.cpp/.h`, `OpenData.cpp/.h` |
| `Sound` (9) | `Sound.cpp/.h` |
| `Terrain` (11) | `Terrain.cpp/.h`, `TerrainRender.cpp/.h` |
| `Text` (8) | `Text.cpp/.h`, `TextAtlas.cpp/.h` |
| `Trade` (2) | `Trade.cpp/.h` |
| `UI` (52) | `Interface.cpp/.h`, `Chat.cpp/.h`, `UIState.cpp/.h` |
| `Util` (3) | `Misc.cpp/.h` |

## Migration order

1. **Foundation** (no gameplay deps): `MathLib`, `Platform`, `OpenGLUtil`, `Config`,
   `Debug`, `Misc`, `Text`.
2. **Data**: `Info`, `BMD`, `Model`, `Sound`, `Terrain`, `OpenData`.
3. **World**: `Object`, `Character`, `Monster`, `Render`, `Camera`, `HUD`, `Scene`.
4. **Gameplay**: `Combat`, `Skills`, `Inventory`, `Item`, `Trade`, `Party`, `Path`.
5. **Net / UI**: `Network`, `Crypto`, `Interface`, `Chat`, `GameGuard`, `Game`.

After each step the branch must still build with the existing `.43` CMake setup
(pointed at `branches/pc-basic/src`). Do not change behavior while moving code —
only relocate, rename and simplify structure. Behavior changes are a separate,
explicit request.
