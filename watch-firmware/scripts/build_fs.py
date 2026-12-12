#!/usr/bin/env python3
"""Stage the LittleFS image contents (flashed by `idf.py flash`).

  build_fs.py [--edition girl|boy]
    girl (default) -> fs_image/       voice ../watch-voice/device/,          images assets/img/
    boy            -> fs_image_boy/   voice ../watch-voice/voices/hero/device/, images assets/img_boy/
  OUT/audio/  <- voice clips (time/hHH_mMM.mp3, task/<id>_{soon,now}.mp3); sfx/ always from ../watch-voice/device/sfx
  OUT/img/    <- LVGL binary images from scripts/render_assets.py --edition
  OUT/www/    <- www/ plus icon and sticker SVGs for the parent page
  OUT/data/tasks.json <- ../watch-voice/scripts/tasks.json (shared task ids)
"""
import argparse
import json
import shutil
import sys
from pathlib import Path

FW = Path(__file__).resolve().parent.parent
VOICE = FW.parent / "watch-voice"
EDITIONS = {
    # edition: (output, voice clips, rendered images, sticker SVGs)
    "girl": (FW / "fs_image", VOICE / "device", FW / "assets" / "img", FW / "assets" / "svg" / "stickers"),
    "boy": (FW / "fs_image_boy", VOICE / "voices" / "hero" / "device", FW / "assets" / "img_boy",
            FW / "assets" / "svg" / "boy" / "stickers"),
}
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
    ap = argparse.ArgumentParser()
    ap.add_argument("--edition", choices=EDITIONS, default="girl")
    edition = ap.parse_args().edition
    OUT, voice, img, stickers = EDITIONS[edition]
    shutil.rmtree(OUT, ignore_errors=True)
    (OUT / "data").mkdir(parents=True)
    tasks = json.loads((VOICE / "scripts" / "tasks.json").read_text("utf-8"))
    (OUT / "data" / "tasks.json").write_text(json.dumps(tasks, ensure_ascii=False), "utf-8")
    n_audio = copy_tree(voice / "time", OUT / "audio" / "time", "*.mp3")
    n_audio += copy_tree(voice / "task", OUT / "audio" / "task", "*.mp3")
    n_audio += copy_tree(VOICE / "device" / "sfx", OUT / "audio" / "sfx", "*.mp3")  # sound effects: shared
    n_img = copy_tree(img, OUT / "img")
    n_www = copy_tree(FW / "www", OUT / "www")
    n_www += copy_tree(FW / "assets" / "svg" / "icons", OUT / "www" / "icons", "*.svg")  # parent page pictures
    n_www += copy_tree(stickers, OUT / "www" / "stickers", "*.svg")
    missing = [f"time/h{h:02d}_m{m:02d}.mp3" for h in range(1, 13) for m in range(60)
               if not (OUT / "audio" / f"time/h{h:02d}_m{m:02d}.mp3").exists()]
    missing += [f"task/{t['id']}_{k}.mp3" for t in tasks["tasks"] for k in ("soon", "now")
                if not (OUT / "audio" / f"task/{t['id']}_{k}.mp3").exists()]
    size = sum(f.stat().st_size for f in OUT.rglob("*") if f.is_file())
    print(f"{OUT.name} ({edition}): {n_audio} audio, {n_img} images, {n_www} web files, {size / 1e6:.2f} MB "
          f"of {PART_BYTES / 1e6:.1f} MB partition")
    if missing:
        print(f"WARNING: {len(missing)} of 742 clips missing (e.g. {missing[0]}); those taps stay silent")
    if size > PART_BYTES * 0.9:
        sys.exit("fs_image too large for the storage partition")


if __name__ == "__main__":
    main()
