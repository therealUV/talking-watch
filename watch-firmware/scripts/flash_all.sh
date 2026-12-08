#!/usr/bin/env bash
# Build firmware + filesystem image and flash both. Usage: scripts/flash_all.sh [PORT]
set -euo pipefail
cd "$(dirname "$0")/.."
python3 scripts/build_fs.py
. "${IDF_PATH:-$HOME/esp/esp-idf-v5.5.6}/export.sh" >/dev/null
PORT="${1:-$(ls /dev/cu.usbmodem* 2>/dev/null | head -1)}"
idf.py -p "$PORT" build flash
