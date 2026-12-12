#!/usr/bin/env bash
# Build firmware + filesystem image and flash both.
# Usage: scripts/flash_all.sh [--edition girl|boy] [--build-only] [PORT]
#   girl (default): the princess; build/ and sdkconfig, as before
#   boy:            Hero Kid; build_boy/ with its own sdkconfig (sdkconfig.defaults + sdkconfig.defaults.boy)
#   --build-only:   build everything, flash nothing
set -euo pipefail
cd "$(dirname "$0")/.."

EDITION=girl
FLASH=1
PORT=""
while [ $# -gt 0 ]; do
    case "$1" in
        --edition) EDITION="$2"; shift 2 ;;
        --build-only) FLASH=0; shift ;;
        *) PORT="$1"; shift ;;
    esac
done
case "$EDITION" in girl|boy) ;; *) echo "unknown edition: $EDITION (girl|boy)" >&2; exit 1 ;; esac

PY=python3
[ -x .venv/bin/python ] && PY=.venv/bin/python
"$PY" scripts/render_assets.py --edition "$EDITION"
python3 scripts/build_fs.py --edition "$EDITION"
. "${IDF_PATH:-$HOME/esp/esp-idf-v5.5.6}/export.sh" >/dev/null

if [ "$EDITION" = boy ]; then
    IDF=(idf.py -B build_boy -D SDKCONFIG=build_boy/sdkconfig -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.defaults.boy")
else
    IDF=(idf.py)
fi

if [ "$FLASH" = 0 ]; then
    "${IDF[@]}" build
    exit 0
fi
PORT="${PORT:-$(ls /dev/cu.usbmodem* 2>/dev/null | head -1)}"
"${IDF[@]}" -p "$PORT" build flash
