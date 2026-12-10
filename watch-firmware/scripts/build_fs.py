#!/usr/bin/env python3
"""Stage the LittleFS image contents into fs_image/ (flashed by `idf.py flash`):
  fs_image/audio/  <- ../watch-voice/device/   (time/hHH_mMM.mp3, task/<id>_{soon,now}.mp3, sfx/*.mp3)
  fs_image/img/    <- assets/img/              (LVGL binary images from scripts/render_assets.py)
  fs_image/www/    <- www/                     (parent web page)
  fs_image/data/tasks.json <- ../watch-voice/scripts/tasks.json (shared task ids)
"""
import json
import shutil
import sys
from pathlib import Path

FW = Path(__file__).resolve().parent.parent
VOICE = FW.parent / "watch-voice"
OUT = FW / "fs_image"
PART_BYTES = 0x17E0000  # partitions.csv "storage"


def copy_tree(src: Path, dst: Path, pattern="*"):
    n = 0
    if not src.exists():
        return 0
    for f in sorted(src.rglob(pattern)):
        if f.is_file() and not f.name.startswith("."):
            t = dst / f.relative_to(src)
            t.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(f, t)
            n += 1
    return n


def main():
    shutil.rmtree(OUT, ignore_errors=True)
    (OUT / "data").mkdir(parents=True)
    tasks = json.loads((VOICE / "scripts" / "tasks.json").read_text("utf-8"))
    (OUT / "data" / "tasks.json").write_text(json.dumps(tasks, ensure_ascii=False), "utf-8")
    n_audio = copy_tree(VOICE / "device", OUT / "audio", "*.mp3")
    n_img = copy_tree(FW / "assets" / "img", OUT / "img")
    n_www = copy_tree(FW / "www", OUT / "www")
    n_www += copy_tree(FW / "assets" / "svg" / "icons", OUT / "www" / "icons", "*.svg")  # parent page pictures
    n_www += copy_tree(FW / "assets" / "svg" / "stickers", OUT / "www" / "stickers", "*.svg")
    missing = [f"time/h{h:02d}_m{m:02d}.mp3" for h in range(1, 13) for m in range(60)
               if not (OUT / "audio" / f"time/h{h:02d}_m{m:02d}.mp3").exists()]
    missing += [f"task/{t['id']}_{k}.mp3" for t in tasks["tasks"] for k in ("soon", "now")
                if not (OUT / "audio" / f"task/{t['id']}_{k}.mp3").exists()]
    size = sum(f.stat().st_size for f in OUT.rglob("*") if f.is_file())
    print(f"fs_image: {n_audio} audio, {n_img} images, {n_www} web files, {size / 1e6:.2f} MB "
          f"of {PART_BYTES / 1e6:.1f} MB partition")
    if missing:
        print(f"WARNING: {len(missing)} of 742 clips missing (e.g. {missing[0]}); those taps stay silent")
    if size > PART_BYTES * 0.9:
        sys.exit("fs_image too large for the storage partition")


if __name__ == "__main__":
    main()
