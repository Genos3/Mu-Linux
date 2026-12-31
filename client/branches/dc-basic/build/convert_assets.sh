#!/usr/bin/env bash
# Convert all PC assets to DC formats, D3M models, and baked terrain data.
#   ./convert_assets.sh [--if-needed] [--limit N] [--no-sounds]
set -euo pipefail
cd "$(dirname "$0")"
python3 tools/convert_assets.py "$@"
