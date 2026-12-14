#!/usr/bin/env python3
"""Convert Webzen MU 0.97k Data/ assets into Dreamcast-friendly formats.

Runs entirely inside branches/dc/build. Outputs the complete DC asset tree
(default: dc_assets/Data), ready for mkdcdisc via make-cdi.cmd.

Formats (verified against the reconstruction's loaders):
  *.BMD  = decrypt + split into 32-byte-aligned D3M mesh blocks on DC
  *.OZJ  = 24-byte Webzen prefix + JPEG      -> strip prefix -> JPEG -> pvrtex
  *.OZT  = 4-byte  Webzen prefix + 32bpp TGA -> strip prefix -> TGA   -> pvrtex
  *.WAV  = PCM                              -> wav2adpcm -t (AICA ADPCM)
  other  (.ini/.txt/...)                    -> copied verbatim
  terrain cells                             -> baked from TerrainHeight/OZJ

Usage:
  python tools/convert_assets.py [--if-needed] [--limit N]
                                 [--no-textures] [--no-sounds]
"""
import argparse
import hashlib
import pathlib
import shutil
import subprocess
import sys

# MSYS Python hands us mixed separators in __file__ ("tools\\convert_assets.py"),
# so normalize before pathlib computes parents.
BUILD = pathlib.Path(__file__.replace("\\", "/")).resolve().parent.parent
LOCAL_BIN = BUILD / "tools" / "bin"
KOS = pathlib.Path("C:/games/DreamSDK/opt/toolchains/dc/kos/utils")


def pick_tool(local, fallback):
    """Prefer the copy shipped in build/tools/bin; fall back to KOS utils."""
    return local if local.is_file() else fallback


PVRTEX = pick_tool(LOCAL_BIN / "pvrtex.exe", KOS / "pvrtex" / "pvrtex.exe")
WAV2ADPCM = pick_tool(LOCAL_BIN / "wav2adpcm.exe", KOS / "wav2adpcm" / "wav2adpcm.exe")
DEFAULT_SRC = BUILD.parents[2] / "bin" / "Client" / "Data"
BAKER = BUILD / "tools" / "bake_terrain_light.exe"
BAKER_SOURCES = [
    BUILD / "tools" / "bake_terrain_light.cpp",
    BUILD.parent / "src" / "Render" / "Texture" / "ImageCodec.cpp",
    BUILD.parent / "src" / "Render" / "Texture" / "ImageCodec.h",
]


def run(cmd, log):
    log.write("+ " + " ".join(str(c) for c in cmd) + "\n")
    result = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    log.write(result.stdout.decode("utf-8", "replace"))
    return result.returncode == 0


def strip_prefixes(src, raw, log):
    """OZJ: skip 24 bytes (small JFIF header; real JPEG SOI is at offset 24).
    OZT: skip 4 bytes. Keep the rest byte-identical."""
    counts = {"ozj": 0, "ozt": 0}
    files = [p for p in sorted(src.rglob("*"))
             if p.is_file() and p.suffix.lower() in (".ozj", ".ozt")]
    # When both .OZJ (detailed JPEG) and .OZT (tiny TGA) exist for the same
    # texture, the .OZT would overwrite the .dt during conversion. Prefer the
    # OZJ so ship sails/decorations keep their real detail.
    ozj_bases = {p.with_suffix("") for p in files if p.suffix.lower() == ".ozj"}
    for path in files:
        ext = path.suffix.lower()
        skip = 24 if ext == ".ozj" else 4
        data = path.read_bytes()
        if len(data) <= skip:
            log.write(f"SKIP short {path}\n")
            continue
        if ext == ".ozt" and path.with_suffix("") in ozj_bases:
            # El .dt base lo gana el OZJ (más detalle), pero el OZT suele llevar
            # el alfa que necesitan los billboards (p.ej. el pasto del terreno y
            # las jarcias de los barcos). Emitirlo como "<base>_t.tga" para que
            # convert_textures cree "<base>_t.dt" y DC_ResolveDtPath lo use en
            # las cargas .tga/.ozt en lugar de caer a la textura del suelo.
            rel = path.relative_to(src).with_suffix("")
            dest = raw / rel.parent / (rel.name + "_t.tga")
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(data[skip:])
            counts["ozt"] += 1
            log.write(f"OZT alpha-variant {dest}\n")
            continue
        out_ext = ".jpg" if ext == ".ozj" else ".tga"
        rel = path.relative_to(src).with_suffix(out_ext)
        dest = raw / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data[skip:])
        counts[ext[1:]] += 1
    return counts


def convert_textures(raw, out, limit, log):
    images = sorted(p for p in raw.rglob("*") if p.suffix.lower() in (".jpg", ".tga"))
    if limit:
        images = images[:limit]
    ok = 0
    for image in images:
        rel = image.relative_to(raw).with_suffix(".dt")
        dest = out / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        # VQ-compressed, dithered, resized to a valid PVR size. AUTO picks
        # RGB565 / ARGB1555 / ARGB4444 depending on the source alpha.
        cmd = [PVRTEX, "-i", image, "-o", dest,
               "-f", "auto", "-d", "-r", "near"]
        if run(cmd, log):
            ok += 1
    return ok, len(images)


def convert_sounds(src, out, limit, log):
    import wave
    sounds = sorted(p for p in src.rglob("*") if p.suffix.lower() == ".wav")
    if limit:
        sounds = sounds[:limit]
    ok = 0
    raw = BUILD / "raw_assets" / "sound16"
    raw.mkdir(parents=True, exist_ok=True)
    for sound in sounds:
        rel = sound.relative_to(src).with_suffix(".adpcm.wav")
        dest = out / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        # wav2adpcm only accepts 16-bit input; normalize 8-bit WAVs first.
        source = sound
        try:
            with wave.open(str(sound), "rb") as wav:
                if wav.getsampwidth() == 1:
                    with wave.open(str(raw / sound.name), "wb") as fixed:
                        fixed.setnchannels(wav.getnchannels())
                        fixed.setsampwidth(2)
                        fixed.setframerate(wav.getframerate())
                        frames = wav.readframes(wav.getnframes())
                        fixed.writeframes(b"".join(
                            bytes((0, (b - 128) & 0xFF)) for b in frames))
                    source = raw / sound.name
        except Exception as exc:
            log.write(f"WAV normalize failed {sound}: {exc}\n")
        if run([WAV2ADPCM, "-t", source, dest], log):
            ok += 1
    return ok, len(sounds)


def copy_other(src, out, log):
    count = 0
    for path in sorted(src.rglob("*")):
        if not path.is_file():
            continue
        ext = path.suffix.lower()
        # TerrainLight.OZJ is not a display texture: OpenJpegBuffer decodes it
        # into the per-vertex terrain light table, so keep the original file.
        if ext in (".wav", ".bmp") or (ext in (".ozj", ".ozt")
                                       and not path.stem.startswith("TerrainLight")):
            continue
        rel = path.relative_to(src)
        dest = out / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(path, dest)
        count += 1
    return count


def convert_models(src, out, log):
    """Build aligned D3M assets; retain only non-model BMD data tables."""
    tool = BUILD / "tools" / "convert_models.py"
    result = subprocess.run([sys.executable, str(tool), str(src), str(out)],
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    log.write(result.stdout.decode("utf-8", "replace"))
    if result.returncode != 0:
        raise RuntimeError("D3M model conversion failed")


def run_tool(script, args, log):
    cmd = [sys.executable, str(BUILD / "tools" / script)]
    cmd.extend(str(arg) for arg in args)
    if not run(cmd, log):
        raise RuntimeError(f"{script} failed")


def terrain_compiler():
    compiler = pathlib.Path("C:/games/DreamSDK/mingw64/bin/g++.exe")
    if not compiler.is_file():
        compiler = pathlib.Path(shutil.which("g++") or "g++")
    return compiler


def bake_terrain_light(out, log):
    if not all(path.is_file() for path in BAKER_SOURCES):
        missing = [str(path) for path in BAKER_SOURCES if not path.is_file()]
        raise RuntimeError("Missing terrain baker source: " + ", ".join(missing))

    compiler = terrain_compiler()
    if (not BAKER.is_file()
            or any(path.stat().st_mtime > BAKER.stat().st_mtime
                   for path in BAKER_SOURCES)
            or (compiler.is_file() and compiler.stat().st_mtime > BAKER.stat().st_mtime)):
        cmd = [
            str(compiler), "-std=c++17", "-O2",
            "-I", str(BUILD.parent / "src"),
            str(BAKER_SOURCES[0]), str(BAKER_SOURCES[1]),
            "-o", str(BAKER),
        ]
        if not run(cmd, log):
            raise RuntimeError("Terrain light baker compilation failed")

    if not run([str(BAKER), str(out)], log):
        raise RuntimeError("Terrain light baking failed")


def asset_fingerprint(src, out):
    dependencies = [path for path in src.rglob("*") if path.is_file()]
    dependencies.extend([
        BUILD / "tools" / "convert_assets.py",
        BUILD / "tools" / "convert_models.py",
        BUILD / "tools" / "make_login_player.py",
        BUILD / "tools" / "gen_manifest.py",
        BUILD / "tools" / "make_obj_bin.py",
        *BAKER_SOURCES,
        BAKER,
        terrain_compiler(),
        PVRTEX,
        WAV2ADPCM,
    ])
    input_rows = []
    for path in sorted(set(dependencies), key=str):
        if path.is_file():
            stat = path.stat()
            input_rows.append(
                f"I|{path.resolve()}|{stat.st_size}|{stat.st_mtime_ns}"
            )
    output_rows = []
    for path in sorted(out.rglob("*")):
        if path.is_file():
            output_rows.append(
                f"O|{path.relative_to(out).as_posix()}|{path.stat().st_size}"
            )
    rows = "\n".join(input_rows + output_rows).encode("utf-8")
    return hashlib.sha256(rows).hexdigest()


def assets_are_current(src, out):
    stamp = out.parent / ".assets_ready"
    required = [
        out / "World1" / "TileGrass01.dt",
        out / "Player" / "player_login.d3m",
        out / "assets.manifest",
    ]
    required.extend(out / f"World{world}" / "TerrainLightCells.bin"
                    for world in range(1, 13))
    required.extend(out / f"World{world}" / f"Terrain{world}.bin"
                    for world in range(1, 13))
    if not stamp.is_file() or any(not path.is_file() for path in required):
        return False
    if sum(1 for path in out.rglob("*.d3m") if path.is_file()) < 1000:
        return False
    return stamp.read_text(encoding="ascii").strip() == asset_fingerprint(src, out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--src", type=pathlib.Path, default=DEFAULT_SRC)
    ap.add_argument("--out", type=pathlib.Path, default=BUILD / "dc_assets" / "Data")
    ap.add_argument("--if-needed", action="store_true",
                    help="skip the full conversion when inputs and outputs are current")
    ap.add_argument("--limit", type=int, default=0, help="only first N images/sounds (test)")
    ap.add_argument("--no-textures", action="store_true")
    ap.add_argument("--no-sounds", action="store_true")
    ap.add_argument("--sounds-only", action="store_true", help="only redo the ADPCM sounds")
    args = ap.parse_args()

    if args.if_needed:
        if args.limit or args.no_textures or args.no_sounds or args.sounds_only:
            ap.error("--if-needed cannot be combined with partial-conversion options")
        if assets_are_current(args.src, args.out):
            print("DC assets are current; skipping conversion and terrain bake.")
            return 0

    stamp = args.out.parent / ".assets_ready"
    if stamp.exists():
        stamp.unlink()

    raw = BUILD / "raw_assets"
    if raw.exists():
        shutil.rmtree(raw)
    raw.mkdir(parents=True, exist_ok=True)
    args.out.mkdir(parents=True, exist_ok=True)
    logfile = BUILD / "tools" / "convert.log"
    with logfile.open("w", encoding="utf-8") as log:
        log.write(f"src={args.src}\nout={args.out}\n")
        if not args.sounds_only:
            stripped = strip_prefixes(args.src, raw, log)
            log.write(f"stripped: {stripped}\n")
            copied = copy_other(args.src, args.out, log)
            log.write(f"copied unchanged: {copied}\n")
            convert_models(args.src, args.out, log)
        if not args.no_textures and not args.sounds_only:
            ok, total = convert_textures(raw, args.out, args.limit, log)
            log.write(f"pvrtex: {ok}/{total}\n")
        if not args.no_sounds:
            ok, total = convert_sounds(args.src, args.out, args.limit, log)
            log.write(f"wav2adpcm: {ok}/{total}\n")

        if args.sounds_only:
            print(f"Done. Log: {logfile}")
            return 0

        run_tool("make_login_player.py", [
            args.src / "Player" / "player.bmd",
            args.out / "Player" / "player_login.d3m",
        ], log)
        run_tool("gen_manifest.py", [args.out], log)
        run_tool("make_obj_bin.py", [args.out], log)
        bake_terrain_light(args.out, log)

        complete_conversion = (args.limit == 0 and not args.no_textures
                               and not args.no_sounds)
        if complete_conversion:
            stamp.parent.mkdir(parents=True, exist_ok=True)
            stamp.write_text(asset_fingerprint(args.src, args.out) + "\n",
                             encoding="ascii")
            if not assets_are_current(args.src, args.out):
                stamp.unlink()
                raise RuntimeError("Asset conversion finished without all expected outputs")

    print(f"Done. Log: {logfile}")


if __name__ == "__main__":
    sys.exit(main())
