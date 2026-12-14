DREAMCAST BUILD TOOLS
=====================

All asset/format conversion tools live in this folder. Nothing under build/
is tracked by git; this is a scratch build tree.

Scripts (this folder)
---------------------
  convert_assets.py    Webzen Data/ assets -> dc_assets/Data.
                       OZJ (24-byte prefix + JPEG) and OZT (4-byte prefix +
                       32bpp TGA) -> pvrtex .dt. Prefers OZJ when both exist
                       for the same basename (ship sails need the detail).
                       WAV -> AICA ADPCM via wav2adpcm. BMD models become
                       aligned D3M v1; other files are copied.
                       Usage: python tools/convert_assets.py [--if-needed]
                                  [--limit N]
                                  [--no-textures] [--no-sounds]
                       Also trims the login player, generates the asset
                       manifest and object streams, and bakes terrain light.

  convert_models.py    Decrypt and validate models, split geometry into
                       32-byte-aligned blocks, and write D3M mesh descriptors
                       plus the animation/bone tail. Non-model BMD tables stay
                       in the original format.

  make_login_player.py Decrypt player.bmd and trim keyframes for all actions
                       except the login preview set. Writes aligned
                       player_login.d3m in the same model format.
                       Called automatically by convert_assets.py.

  make_obj_bin.py      Decrypt EncTerrain*.obj and write DOBJ v2 files with
                       records grouped by the offline 16x16 object grid.
                       Called automatically by convert_assets.py.

  gen_manifest.py      Scan dc_assets/Data for .dt files and write
                       Data/assets.manifest (offline asset index for the
                       streaming cache). Called automatically by convert_assets.py.

  mkdcdisc.exe         Sega Dreamcast disc image generator v0.0.4.
                       Packs dc_assets/Data into mu_full.cdi.

raw_assets/ (one level up from tools/)
-------------------------------------
Stripped raw source files extracted from the PC client's Data/ tree. Folder
names mirror the original PC Data folders (Object1, Logo, Player, ...), and
file names are the original asset names with the Webzen prefix removed.
A BMD texture name can be looked up directly, e.g. Ship01.bmd references
"ship05.tga" -> raw_assets/Object1/ship05.tga. No decoding needed.
The "_t.tga" variants are the alpha TGA sources used for the ship rigging
.dt files.

  tga_preview.py   Create desktop-previewable PNG copies of every stripped
                   TGA in raw_assets, preserving the folder layout:
                   raw_assets/Object1/ship05.tga -> tga_previews/Object1/ship05.png
                   Useful when an image viewer won't open 32bpp TGA directly.
                   Run: python tools\tga_preview.py

A combined, desktop-browsable copy of every source image (JPG + TGA-as-PNG)
is kept at:
    ..\..\..\..\guide\references\asset previews\
Same folder layout and names as raw_assets, with TGA converted to PNG.

Binaries (bin/)
---------------
  bin/pvrtex.exe       KOS texture converter (RGB565 / ARGB4444 -> .dt).
  bin/wav2adpcm.exe    PCM WAV -> 4-bit AICA ADPCM.

  convert_assets.py prefers these local copies and falls back to the
  DreamSDK KOS utils folder if they are missing.

Other files
-----------
  convert.log              Output of the last asset conversion run.
  mkdcdisc-v0.51.exe.bak   Previous mkdcdisc version (kept as a backup).

Typical workflow (from branches\dc\build)
-----------------------------------------
  1. make-cdi.cmd
       - runs the complete asset conversion only when inputs/outputs are stale
       - rebuilds mu.elf
       - generates player_login.d3m / alpha .dt variants / assets.manifest /
         the Terrain*.bin object streams (when inputs/tools change)
       - packs mu_full.cdi from dc_assets/Data
  2. Open mu_full.cdi in Flycast (close Flycast when done).

Notes
-----
- Only .dt textures are shipped/consumed on DC. No raw JPG/TGA decoding.
- Do not flip V for offline .dt assets; keep the screen-space Y flip.
