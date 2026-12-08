#!/usr/bin/env python3
"""Build manifest.csv: 720 time clips + 22 task clips. Preserves existing status values on rebuild."""
import csv, json
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MANIFEST = ROOT / "manifest.csv"
FIELDS = ["id", "folder", "filename", "hebrew_text", "status"]

# Feminine cardinals 1-19 (used for hours and for minutes, since דקה is feminine)
FEM = {
    1: "אחת", 2: "שתיים", 3: "שלוש", 4: "ארבע", 5: "חמש", 6: "שש", 7: "שבע",
    8: "שמונה", 9: "תשע", 10: "עשר", 11: "אחת עשרה", 12: "שתים עשרה",
    13: "שלוש עשרה", 14: "ארבע עשרה", 15: "חמש עשרה", 16: "שש עשרה",
    17: "שבע עשרה", 18: "שמונה עשרה", 19: "תשע עשרה",
}
TENS = {20: "עשרים", 30: "שלושים", 40: "ארבעים", 50: "חמישים"}


def minutes_words(m: int) -> str:
    """Feminine number words for 3..59."""
    if m < 20:
        return FEM[m]
    tens, units = (m // 10) * 10, m % 10
    return TENS[tens] if units == 0 else f"{TENS[tens]} ו{FEM[units]}"


def time_sentence(h: int, m: int) -> str:
    hour = FEM[h]
    if m == 0:
        return f"השעה {hour}."
    if m == 1:
        return f"השעה {hour} ודקה אחת."
    if m == 2:
        return f"השעה {hour} ושתי דקות."
    return f"השעה {hour} ו{minutes_words(m)} דקות."


def rows():
    tasks = json.loads((ROOT / "scripts" / "tasks.json").read_text("utf-8"))["tasks"]
    for t in tasks:  # tasks first (generation order)
        yield (f"{t['id']}_soon", "task", f"task/{t['id']}_soon.mp3", f"עוד מעט זמן {t['he']}.")
        yield (f"{t['id']}_now", "task", f"task/{t['id']}_now.mp3", f"הגיע הזמן {t['he']}.")
    for h in range(1, 13):
        for m in range(60):
            yield (f"h{h:02d}_m{m:02d}", "time", f"time/h{h:02d}_m{m:02d}.mp3", time_sentence(h, m))


def main():
    old = {}
    if MANIFEST.exists():
        with MANIFEST.open(encoding="utf-8") as f:
            old = {r["id"]: r for r in csv.DictReader(f)}
    out = []
    for cid, folder, fn, text in rows():
        prev = old.get(cid)
        # keep status only if the text is unchanged; changed text must be regenerated
        status = prev["status"] if prev and prev["hebrew_text"] == text else "pending"
        out.append(dict(id=cid, folder=folder, filename=fn, hebrew_text=text, status=status))
    with MANIFEST.open("w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=FIELDS)
        w.writeheader()
        w.writerows(out)
    print(f"wrote {len(out)} rows -> {MANIFEST}")


if __name__ == "__main__":
    main()
