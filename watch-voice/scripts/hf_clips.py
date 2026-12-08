#!/usr/bin/env python3
"""Helpers for driving Higgsfield generation (jobs are submitted via the Higgsfield MCP connector).

  hf_clips.py next N             -> JSON list of the next N clips still missing from raw/ (tasks first)
  hf_clips.py record ID URL ...  -> download each result URL to raw/<filename>, mark status=done
  hf_clips.py fail ID MESSAGE    -> log a failure to qa/errors.log, bump attempt count
  hf_clips.py status             -> counts by status
Resumable: a clip whose raw file exists is always treated as done.
"""
import csv, json, sys, time, urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MANIFEST, RAW, ERRLOG = ROOT / "manifest.csv", ROOT / "raw", ROOT / "qa" / "errors.log"
FIELDS = ["id", "folder", "filename", "hebrew_text", "status"]


def load():
    with MANIFEST.open(encoding="utf-8") as f:
        return list(csv.DictReader(f))


def save(rows):
    tmp = MANIFEST.with_suffix(".tmp")
    with tmp.open("w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=FIELDS)
        w.writeheader()
        w.writerows(rows)
    tmp.replace(MANIFEST)


def sync(rows):
    for r in rows:
        if (RAW / r["filename"]).is_file() and (RAW / r["filename"]).stat().st_size > 1000:
            r["status"] = "done"
    return rows


def main():
    cmd, args = sys.argv[1], sys.argv[2:]
    rows = sync(load())
    by_id = {r["id"]: r for r in rows}
    if cmd == "next":
        n = int(args[0]) if args else 2
        todo = [r for r in rows if r["status"] != "done" and not r["status"].startswith("failed_3")]
        print(json.dumps([{"id": r["id"], "text": r["hebrew_text"]} for r in todo[:n]], ensure_ascii=False))
    elif cmd == "record":
        for cid, url in zip(args[::2], args[1::2]):
            r = by_id[cid]
            dest = RAW / r["filename"]
            dest.parent.mkdir(parents=True, exist_ok=True)
            for attempt in range(3):
                try:
                    urllib.request.urlretrieve(url, dest)
                    break
                except Exception as e:  # noqa: BLE001
                    if attempt == 2:
                        log(cid, f"download failed: {e}")
                    time.sleep(2 ** attempt)
            if dest.is_file() and dest.stat().st_size > 1000:
                r["status"] = "done"
    elif cmd == "fail":
        cid, msg = args[0], " ".join(args[1:])
        r = by_id[cid]
        n = int(r["status"].split("_")[1]) + 1 if r["status"].startswith("failed_") else 1
        r["status"] = f"failed_{n}"
        log(cid, msg)
    if cmd in ("record", "fail", "status"):
        save(rows)
        counts = {}
        for r in rows:
            counts[r["status"]] = counts.get(r["status"], 0) + 1
        print(json.dumps(counts))


def log(cid, msg):
    ERRLOG.parent.mkdir(exist_ok=True)
    with ERRLOG.open("a", encoding="utf-8") as f:
        f.write(f"{time.strftime('%Y-%m-%d %H:%M:%S')}\t{cid}\t{msg}\n")


if __name__ == "__main__":
    main()
