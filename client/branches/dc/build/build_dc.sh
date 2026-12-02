#!/usr/bin/env bash
# Linux/macOS build for the Dreamcast branch: mu.elf + mu_full.cdi.
# The disc is always packed from dc_assets/Data (pre-converted .dt textures);
# the PC Data tree cannot be rendered by the console.
#   ./convert_assets.sh   first time only (creates dc_assets/Data)
#   ./build_dc.sh         ELF + asset fixups + mu_full.cdi
# Environment:
#   KOS_BASE   path to KallistiOS (default: $HOME/dreamsdk/kos)
#   KOS_PORTS  path to kos-ports  (default: $HOME/dreamsdk/kos-ports)
set -euo pipefail
cd "$(dirname "$0")"

# macOS ships BSD make; KOS Makefile needs GNU make (brew install make).
case "$(uname -s)" in
    Darwin) MAKE="${MAKE:-gmake}" ;;
    *)      MAKE="${MAKE:-make}" ;;
esac
: "${KOS_BASE:="$HOME/dreamsdk/kos"}"
: "${KOS_PORTS:="$HOME/dreamsdk/kos-ports"}"
export KOS_BASE KOS_PORTS
export PATH="$KOS_BASE/utils/build_wrappers:$PATH"

if [ ! -d "$KOS_BASE" ]; then
    echo "ERROR: KOS_BASE not found: $KOS_BASE (set KOS_BASE to your KallistiOS tree)" >&2
    exit 1
fi

# Same layout build-dc.cmd creates with mklink /J, using symlinks.
mkdir -p .build
ln -sfn ../src src
ln -sfn ../../../cmake cmake
ln -sfn ../../../lib lib
ln -sfn ../../../lib ../../lib
ln -sfn ../lib ../lib

echo "[1/2] Building mu.elf (KOS at $KOS_BASE, using $MAKE) ..."
"$MAKE" -f Makefile.kos -j4

if [ ! -d dc_assets/Data ]; then
    echo "ERROR: dc_assets/Data missing - run ./convert_assets.sh first" >&2
    exit 1
fi

echo "[2/2] Preparing DC assets ..."
if [ "$(python3 tools/check_fixups.py dc_assets)" = "1" ]; then
    python3 tools/make_login_player.py dc_assets/Data/Player/player.bmd dc_assets/Data/Player/player_login.bmd
    python3 tools/make_tga_variants.py
    python3 tools/gen_manifest.py dc_assets/Data
    python3 tools/make_obj_bin.py dc_assets/Data
    : > dc_assets/.fixups_done
else
    echo "dc_assets unchanged - skipping asset fixups."
fi
DATA="dc_assets/Data"

# mkdcdisc is a Windows binary; use a native build if available, else Wine.
if command -v mkdcdisc >/dev/null 2>&1; then
    PACK=(mkdcdisc)
elif command -v wine >/dev/null 2>&1 && [ -f tools/mkdcdisc.exe ]; then
    PACK=(wine tools/mkdcdisc.exe)
else
    echo "ERROR: no CDI packer found. Install mkdcdisc on PATH, or wine + tools/mkdcdisc.exe" >&2
    exit 1
fi

echo "Packing CDI from $DATA ..."
"${PACK[@]}" -e mu.elf -d "$DATA" -o mu_full.cdi --allow-overwrite
echo "CDI: $(pwd)/mu_full.cdi"
