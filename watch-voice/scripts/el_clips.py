#!/usr/bin/env python3
"""Record every manifest clip with an ElevenLabs voice, then process it for the watch.

  el_clips.py VOICE_DIR [--only ID,ID] [--force] [--dry-run]

VOICE_DIR (e.g. voices/hero) holds voice.json:
  {"voice_id": "...", "model_id": "eleven_v3", "language_code": "he",
   "stability": 0.5, "similarity_boost": 0.75, "tempo": 0.85}
Writes VOICE_DIR/raw/<filename> (as received, git-ignored) and VOICE_DIR/device/<filename>
(slowed by `tempo` with pitch kept, then the same trim/loudness/MP3 steps as process_audio.py).
Resumable: a clip whose raw file exists is not recorded again. The API key is read from
watch-voice/.env (ELEVENLABS_API_KEY) and never printed.
"""
import argparse
import csv
import json
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(Path(__file__).resolve().parent))
import process_audio as pa  # noqa: E402

API = "https://api.elevenlabs.io"
CONCURRENCY = 3  # Starter plan limit


def api_key() -> str:
    for line in (ROOT / ".env").read_text().splitlines():
        if line.startswith("ELEVENLABS_API_KEY="):
            k = line.split("=", 1)[1].strip()
            if k:
                return k
    sys.exit("ELEVENLABS_API_KEY missing in watch-voice/.env")


KEY = api_key()


def call(path, body=None):
    req = urllib.request.Request(API + path, data=json.dumps(body).encode() if body else None,
                                 headers={"xi-api-key": KEY, "Content-Type": "application/json"},
                                 method="POST" if body else "GET")
    with urllib.request.urlopen(req, timeout=120) as f:
        return f.read()


def credits_left() -> int:
    s = json.loads(call("/v1/user/subscription"))
    return s["character_limit"] - s["character_count"]


def record(row, cfg, raw: Path):
    body = {"text": row["hebrew_text"], "model_id": cfg["model_id"], "language_code": cfg["language_code"],
            "voice_settings": {"stability": cfg["stability"], "similarity_boost": cfg["similarity_boost"]}}
    for attempt in range(6):
        try:
            data = call(f"/v1/text-to-speech/{cfg['voice_id']}?output_format=mp3_44100_128", body)
            if len(data) < 1000:
                raise RuntimeError(f"tiny response ({len(data)} bytes)")
            raw.parent.mkdir(parents=True, exist_ok=True)
            tmp = raw.with_suffix(".part")
            tmp.write_bytes(data)
            tmp.replace(raw)
            return
        except urllib.error.HTTPError as e:
            if e.code not in (429, 500, 502, 503, 504):
                raise RuntimeError(f"HTTP {e.code}: {e.read().decode()[:200]}") from None
        except (urllib.error.URLError, TimeoutError):
            pass
        time.sleep(2 * (attempt + 1))
    raise RuntimeError("gave up after retries")


def process(raw: Path, dst: Path, tempo: float):
    dst.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as td:
        slow = Path(td) / "slow.wav"
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", str(raw), "-filter:a", f"atempo={tempo}", str(slow)],
                       check=True)
        m = pa.measure(slow)
        ln = (f"{pa.LOUDNORM}:measured_I={m['input_i']}:measured_TP={m['input_tp']}:measured_LRA={m['input_lra']}"
              f":measured_thresh={m['input_thresh']}:offset={m['target_offset']}:linear=true")
        subprocess.run(["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-i", str(slow), "-af",
                        f"{pa.TRIM},{ln}", "-ac", "1", "-ar", "22050", "-c:a", "libmp3lame", "-b:a", "32k",
                        "-map_metadata", "-1", "-id3v2_version", "0", str(dst)], check=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("voice_dir")
    ap.add_argument("--only", help="comma-separated clip ids")
    ap.add_argument("--force", action="store_true", help="record again even if the raw file exists")
    ap.add_argument("--dry-run", action="store_true")
    a = ap.parse_args()

    vdir = (ROOT / a.voice_dir).resolve()
    cfg = json.loads((vdir / "voice.json").read_text())
    with (ROOT / "manifest.csv").open(encoding="utf-8") as f:
        rows = list(csv.DictReader(f))
    rows.sort(key=lambda r: r["folder"] != "task")  # tasks first
    if a.only:
        ids = set(a.only.split(","))
        rows = [r for r in rows if r["id"] in ids]
    todo = [r for r in rows if a.force or not (vdir / "raw" / r["filename"]).is_file()]
    chars = sum(len(r["hebrew_text"]) for r in todo)
    left = credits_left()
    print(f"{len(todo)} clips to record ({chars} characters); {left} credits left")
    if chars > left:
        sys.exit("not enough credits")
    if a.dry_run:
        return

    errlog = vdir / "errors.log"
    done = 0

    def work(r):
        raw, dst = vdir / "raw" / r["filename"], vdir / "device" / r["filename"]
        if r in todo:
            record(r, cfg, raw)
        if a.force or not dst.is_file() or dst.stat().st_mtime < raw.stat().st_mtime:
            process(raw, dst, cfg["tempo"])

    errors = 0
    with ThreadPoolExecutor(CONCURRENCY) as ex:
        futs = [(r, ex.submit(work, r)) for r in rows]
        for r, fut in futs:
            try:
                fut.result()
                done += 1
                if done % 50 == 0:
                    print(f"  {done}/{len(rows)}", flush=True)
            except Exception as e:  # noqa: BLE001
                errors += 1
                msg = f"{time.strftime('%F %T')} {r['id']}: {e}"
                print("ERROR", msg, file=sys.stderr)
                with errlog.open("a") as f:
                    f.write(msg + "\n")
    n = len(list((vdir / "device").rglob("*.mp3")))
    print(f"done {done}, errors {errors}; device/ has {n} files; {credits_left()} credits left")


if __name__ == "__main__":
    main()
