#!/usr/bin/env python3
"""QA for device/ clips.

- qa/report.csv: id, path, duration_s, size_bytes, status, flags
  flags: missing | short (<0.8 s) | long (>4.5 s) | outlier (>2x median of its group)
  groups: time clips per minute-word pattern (:00, :01, :02, 3-19, tens, compound) and task soon/now
- qa/spotcheck/: all :00 :01 :02 :11 clips for hours 1, 2, 11, 12 + 4 random task clips
- --stt: transcribe every clip with a local Whisper (mlx-whisper on Apple Silicon) and flag mismatches
  in qa/stt.csv (numbers are where mistakes happen).
"""
import argparse
import csv
import random
import re
import shutil
import statistics
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEV, QA = ROOT / "device", ROOT / "qa"


def duration(p: Path) -> float:
    r = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", str(p)],
                       capture_output=True, text=True, check=True)
    return float(r.stdout.strip())


def group(cid: str) -> str:
    m = re.match(r"h\d\d_m(\d\d)", cid)
    if not m:
        return "task_" + cid.rsplit("_", 1)[1]
    mm = int(m.group(1))
    if mm <= 2:
        return f"time_m{mm:02d}"
    if mm < 20:
        return "time_3_19"
    return "time_tens" if mm % 10 == 0 else "time_compound"


def normalise(s: str) -> str:
    s = re.sub(r"[֑-ׇ]", "", s)  # niqqud
    s = re.sub(r"[^א-ת ]", " ", s)
    s = s.replace("שתיים עשרה", "שתים עשרה")
    return " ".join(s.split())


# Hebrew number words (both genders: Whisper may write either) -> value
UNITS = {"אחת": 1, "אחד": 1, "שתיים": 2, "שתים": 2, "שתי": 2, "שניים": 2, "שני": 2, "שלוש": 3, "שלושה": 3,
         "ארבע": 4, "ארבעה": 4, "חמש": 5, "חמישה": 5, "שש": 6, "שישה": 6, "שבע": 7, "שבעה": 7, "שמונה": 8,
         "תשע": 9, "תשעה": 9}
TENS = {"עשרים": 20, "שלושים": 30, "ארבעים": 40, "חמישים": 50}
TEEN = {"עשרה", "עשר"}


def numbers(text: str) -> list:
    """Spoken numbers in order, from Hebrew words or digits ('1.11', '1:42' -> [1, 11] / [1, 42])."""
    text = re.sub(r"[֑-ׇ]", "", text)
    out = []
    for tok in re.findall(r"\d+|[א-ת']+", text):
        if tok.isdigit():
            out.append(int(tok))
            continue
        vav = tok.startswith("ו") and tok[1:] in {**UNITS, **TENS, "עשר": 1, "דקה": 1}
        w = tok[1:] if vav else tok
        if w == "דקה":  # "ודקה אחת" -> 1 minute
            continue
        if w in TEEN and not vav and out and out[-1] < 10:
            out[-1] += 10
        elif w in TEEN:
            out.append(10)
        elif w in TENS:
            out.append(TENS[w])
        elif w in UNITS:
            if vav and out and out[-1] in TENS.values():
                out[-1] += UNITS[w]
            else:
                out.append(UNITS[w])
    return out


def stt_match(expected: str, heard: str) -> bool:
    if numbers(expected):
        return numbers(expected) == numbers(heard)
    return normalise(expected) == normalise(heard)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--stt", action="store_true")
    a = ap.parse_args()
    rows = list(csv.DictReader((ROOT / "manifest.csv").open(encoding="utf-8")))
    out = []
    for r in rows:
        p = DEV / r["filename"]
        d = duration(p) if p.exists() else 0.0
        out.append({"id": r["id"], "path": r["filename"], "text": r["hebrew_text"], "duration_s": round(d, 3),
                    "size_bytes": p.stat().st_size if p.exists() else 0, "status": r["status"], "group": group(r["id"])})
    med = {}
    for g in {o["group"] for o in out}:
        ds = [o["duration_s"] for o in out if o["group"] == g and o["duration_s"] > 0]
        med[g] = statistics.median(ds) if ds else 0
    for o in out:
        f = []
        if o["duration_s"] == 0:
            f.append("missing")
        else:
            if o["duration_s"] < 0.8:
                f.append("short")
            if o["duration_s"] > 4.5:
                f.append("long")
            if med[o["group"]] and o["duration_s"] > 2 * med[o["group"]]:
                f.append("outlier")
        o["flags"] = " ".join(f)
    QA.mkdir(exist_ok=True)
    with (QA / "report.csv").open("w", encoding="utf-8", newline="") as fh:
        w = csv.DictWriter(fh, fieldnames=["id", "path", "duration_s", "size_bytes", "status", "group", "flags"],
                           extrasaction="ignore")
        w.writeheader()
        w.writerows(out)

    # spot-check set
    sc = QA / "spotcheck"
    shutil.rmtree(sc, ignore_errors=True)
    sc.mkdir()
    picks = [f"time/h{h:02d}_m{m:02d}.mp3" for h in (1, 2, 11, 12) for m in (0, 1, 2, 11)]
    tasks = sorted(p.relative_to(DEV).as_posix() for p in (DEV / "task").glob("*.mp3"))
    picks += random.Random(7).sample(tasks, min(4, len(tasks)))
    for i, rel in enumerate(picks, 1):
        src = DEV / rel
        if src.exists():
            shutil.copy(src, sc / f"{i:02d}_{Path(rel).name}")

    stt_bad = []
    if a.stt:
        import mlx_whisper  # pip install mlx-whisper

        with (QA / "stt.csv").open("w", encoding="utf-8", newline="") as fh:
            w = csv.writer(fh)
            w.writerow(["id", "expected", "heard", "match"])
            for o in out:
                if o["duration_s"] == 0:
                    continue
                heard = mlx_whisper.transcribe(str(DEV / o["path"]), language="he",
                                               path_or_hf_repo="mlx-community/whisper-large-v3-turbo")["text"]
                ok = stt_match(o["text"], heard)
                if not ok:  # Whisper often writes "1 20 3" as "21.23": retry, nudged towards number words
                    heard = mlx_whisper.transcribe(str(DEV / o["path"]), language="he",
                                                   path_or_hf_repo="mlx-community/whisper-large-v3-turbo",
                                                   initial_prompt="השעה שתים עשרה וחמישים ושבע דקות. השעה שלוש ועשרים ואחת דקות.")["text"]
                    ok = stt_match(o["text"], heard)
                w.writerow([o["id"], o["text"], heard.strip(), "yes" if ok else "NO"])
                if not ok:
                    stt_bad.append(o["id"])

    flagged = [o for o in out if o["flags"]]
    size = sum(o["size_bytes"] for o in out)
    print(f"clips: {sum(1 for o in out if o['duration_s'] > 0)}/{len(out)} present, device/ = {size / 1e6:.2f} MB")
    print(f"flagged by duration: {len(flagged)}" + (f" -> {', '.join(o['id'] + '(' + o['flags'] + ')' for o in flagged[:30])}" if flagged else ""))
    print(f"failed in manifest: {sum(1 for o in out if o['status'].startswith('failed'))}")
    if a.stt:
        print(f"STT mismatches: {len(stt_bad)} (see qa/stt.csv)")
    print(f"spotcheck: {len(list(sc.iterdir()))} files in qa/spotcheck/")


if __name__ == "__main__":
    main()
