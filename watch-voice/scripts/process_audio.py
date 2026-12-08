#!/usr/bin/env python3
"""raw/<path>.mp3 -> device/<path>.mp3 : trim silence (keep ~60 ms), loudness-normalise
(-16 LUFS, peak <= -1 dBTP), MP3 mono 22.05 kHz 32 kbps. raw/ is never modified.

Usage: process_audio.py [--force] [--jobs N]
Skips clips whose device file is newer than the raw file (unless --force).
"""
import argparse
import json
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RAW, DEV = ROOT / "raw", ROOT / "device"

PAD_S = 0.06
TRIM = (
    # trim leading silence, then reverse/trim/reverse for trailing silence
    "silenceremove=start_periods=1:start_threshold=-45dB:start_silence={pad},"
    "areverse,silenceremove=start_periods=1:start_threshold=-45dB:start_silence={pad},areverse"
).format(pad=PAD_S)
LOUDNORM = "loudnorm=I=-16:TP=-1.5:LRA=7"


def measure(src: Path) -> dict:
    """First loudnorm pass: measure, so the second pass can normalise linearly."""
    r = subprocess.run(
        ["ffmpeg", "-hide_banner", "-nostats", "-i", str(src), "-af",
         f"{TRIM},{LOUDNORM}:print_format=json", "-f", "null", "-"],
        capture_output=True, text=True, check=True)
    txt = r.stderr
    return json.loads(txt[txt.rindex("{"): txt.rindex("}") + 1])


def process(src: Path, force: bool) -> str:
    rel = src.relative_to(RAW)
    dst = DEV / rel
    if not force and dst.exists() and dst.stat().st_mtime >= src.stat().st_mtime:
        return "skip"
    dst.parent.mkdir(parents=True, exist_ok=True)
    m = measure(src)
    ln = (f"{LOUDNORM}:measured_I={m['input_i']}:measured_TP={m['input_tp']}:measured_LRA={m['input_lra']}"
          f":measured_thresh={m['input_thresh']}:offset={m['target_offset']}:linear=true")
    # loudnorm upsamples internally; resample to 22.05 kHz at the end. TP -1.5 leaves headroom so the
    # MP3 encode stays <= -1 dBTP.
    subprocess.run(
        ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-i", str(src), "-af", f"{TRIM},{ln}",
         "-ac", "1", "-ar", "22050", "-c:a", "libmp3lame", "-b:a", "32k", "-map_metadata", "-1",
         "-id3v2_version", "0", str(dst)],
        check=True)
    return "ok"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--force", action="store_true")
    ap.add_argument("--jobs", type=int, default=8)
    a = ap.parse_args()
    files = sorted(RAW.rglob("*.mp3"))
    counts = {"ok": 0, "skip": 0, "error": 0}
    with ThreadPoolExecutor(a.jobs) as ex:
        futs = {ex.submit(process, f, a.force): f for f in files}
        for fut, f in futs.items():
            try:
                counts[fut.result()] += 1
            except Exception as e:  # noqa: BLE001
                counts["error"] += 1
                print(f"ERROR {f.relative_to(RAW)}: {e}", file=sys.stderr)
    size = sum(p.stat().st_size for p in DEV.rglob("*.mp3"))
    print(f"processed {counts['ok']}, skipped {counts['skip']}, errors {counts['error']}; "
          f"device/ = {len(list(DEV.rglob('*.mp3')))} files, {size / 1e6:.2f} MB")


if __name__ == "__main__":
    main()
