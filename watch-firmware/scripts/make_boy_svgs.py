#!/usr/bin/env python3
"""One-time generator for the boys' edition artwork in assets/svg/boy/ (original shapes, drawn here).

  character/  Hero Kid: an original kid superhero (blue suit, red cape and mask, gold star emblem).
              Same 200x220 canvas as the princess, eyes and mouth in the same spots, so the parts layer
              the same way. Extra parts: cape_1/cape_2 (flutter frames), arm_fist_up (Happy),
              star (Happy extra), bolt (Excited extra).
  stickers/   24 stickers: 18 shared with the girls' set (copied from assets/svg/stickers) and 6 new:
              rocket, dino, ball, car, robot, planet (replacing crown, unicorn, diamond, butterfly,
              cupcake, flower).

After generation the SVG files are the source of truth. Re-run with --force to overwrite.
"""
import argparse
import math
import shutil
from pathlib import Path

FW = Path(__file__).resolve().parent.parent
OUT = FW / "assets" / "svg" / "boy"
SHARED_STICKERS = FW / "assets" / "svg" / "stickers"
SUIT="#2563EB"; SUIT_D="#1D4ED8"; CAPE="#DC2626"; CAPE_D="#991B1B"; GOLD="#FACC15"; SKIN="#F8D7BC"; HAIR="#3B2314"; INK="#1E293B"; GLOVE="#DC2626"; GLOVE_D="#B91C1C"
def star5(cx,cy,r,ri):
    p=[]
    for i in range(10):
        a=-math.pi/2+i*math.pi/5; rr=r if i%2==0 else ri
        p.append(f"{cx+rr*math.cos(a):.1f},{cy+rr*math.sin(a):.1f}")
    return " ".join(p)
def fist(cx,cy,r=11):
    return (f'<circle cx="{cx}" cy="{cy}" r="{r}" fill="{GLOVE}" stroke="{GLOVE_D}" stroke-width="2"/>'
            f'<path d="M{cx-6},{cy-3} H{cx+6} M{cx-6},{cy+2} H{cx+6}" stroke="{GLOVE_D}" stroke-width="1.8" stroke-linecap="round"/>')
def wave_arm(rot):
    return (f'<g transform="rotate({rot} 152 196)"><path d="M146,202 C150,172 160,144 170,128" stroke="{SUIT}" stroke-width="16" fill="none" stroke-linecap="round"/>'
            f'<rect x="161" y="124" width="20" height="9" rx="3" fill="{GLOVE_D}" transform="rotate(25 171 128)"/>'
            f'<circle cx="172" cy="114" r="11" fill="{GLOVE}" stroke="{GLOVE_D}" stroke-width="2"/><ellipse cx="160" cy="117" rx="5" ry="4" fill="{GLOVE}" stroke="{GLOVE_D}" stroke-width="2"/></g>')
def cape(flare):
    f=flare
    return (f'<path d="M58,180 C40,190 {20-f},204 {6-f},220 L{194+f},220 C{180+f},204 156,192 142,180 Z" fill="{CAPE}"/>'
            f'<path d="M{6-f},220 Q{22-f},{211+f} {40},220 Q56,{212-f} 70,220 M130,220 Q144,{212-f} 158,220 Q{178+f},{211+f} {194+f},220" fill="{CAPE_D}"/>')
PARTS = {
 "cape_1": ("-4 170 208 50", cape(0)),
 "cape_2": ("-10 170 220 50", cape(5)),
 "body": ("0 0 200 220", f'''<path d="M40,220 C40,188 66,174 100,174 C134,174 160,188 160,220 Z" fill="{SUIT}"/><path d="M60,220 C60,204 64,194 70,188 M140,220 C140,204 136,194 130,188" stroke="{SUIT_D}" stroke-width="3" fill="none" stroke-linecap="round"/><rect x="89" y="164" width="22" height="16" rx="6" fill="#F2C4A0"/><path d="M84,176 Q100,186 116,176" stroke="{SUIT_D}" stroke-width="5" fill="none" stroke-linecap="round"/><circle cx="100" cy="203" r="14" fill="{GOLD}" stroke="#EAB308" stroke-width="2"/><polygon points="{star5(100,204,10,4.2)}" fill="{CAPE}"/><circle cx="64" cy="186" r="5" fill="{GOLD}"/><circle cx="136" cy="186" r="5" fill="{GOLD}"/><circle cx="51" cy="126" r="9" fill="#F2C4A0"/><circle cx="149" cy="126" r="9" fill="#F2C4A0"/><circle cx="100" cy="122" r="50" fill="{SKIN}"/><polygon points="66,80 68,52 84,68 94,42 106,64 122,46 124,70 140,60 136,86" fill="{HAIR}"/><path d="M52,116 C48,82 70,66 100,66 C130,66 152,82 148,116 C146,106 140,100 132,98 L134,88 L121,93 L118,82 L107,91 L100,80 L93,91 L82,83 L80,94 L67,89 L68,100 C60,104 55,109 52,116 Z" fill="{HAIR}"/><path d="M78,74 C86,70 94,69 102,70" stroke="#5C3A24" stroke-width="4" fill="none" stroke-linecap="round"/><path d="M50,118 Q54,104 80,106 Q100,110 120,106 Q146,104 150,118 Q152,132 136,135 Q120,137 108,129 Q100,125 92,129 Q80,137 64,135 Q48,132 50,118 Z" fill="{CAPE}"/><path d="M52,114 L40,108 L44,118 L36,124 L51,124 Z" fill="{CAPE}"/><ellipse cx="80" cy="121" rx="12.5" ry="13" fill="#FFFFFF"/><ellipse cx="120" cy="121" rx="12.5" ry="13" fill="#FFFFFF"/><ellipse cx="68" cy="148" rx="9" ry="5.5" fill="#FB7185" opacity=".35"/><ellipse cx="132" cy="148" rx="9" ry="5.5" fill="#FB7185" opacity=".35"/>'''),
 "eyes_open": ("66 104 68 32", f'<ellipse cx="80" cy="121" rx="8" ry="10" fill="{INK}"/><circle cx="83" cy="116" r="3.3" fill="#FFFFFF"/><circle cx="77" cy="125" r="1.5" fill="#FFFFFF"/><ellipse cx="120" cy="121" rx="8" ry="10" fill="{INK}"/><circle cx="123" cy="116" r="3.3" fill="#FFFFFF"/><circle cx="117" cy="125" r="1.5" fill="#FFFFFF"/>'),
 "eyes_closed": ("64 104 72 32", f'<ellipse cx="80" cy="121" rx="14" ry="14.5" fill="{CAPE}"/><ellipse cx="120" cy="121" rx="14" ry="14.5" fill="{CAPE}"/><path d="M70,122 Q80,129 90,122" stroke="#FFFFFF" stroke-width="4" fill="none" stroke-linecap="round"/><path d="M110,122 Q120,129 130,122" stroke="#FFFFFF" stroke-width="4" fill="none" stroke-linecap="round"/>'),
 "eyes_happy": ("66 104 68 32", f'<path d="M71,126 Q80,113 89,126" stroke="{INK}" stroke-width="4.5" fill="none" stroke-linecap="round"/><path d="M111,126 Q120,113 129,126" stroke="{INK}" stroke-width="4.5" fill="none" stroke-linecap="round"/>'),
 "eyes_sparkle": ("66 104 68 32", f'<ellipse cx="80" cy="121" rx="9" ry="11" fill="{INK}"/><polygon points="81,112 82.8,117.2 88,119 82.8,120.8 81,126 79.2,120.8 74,119 79.2,117.2" fill="#FFFFFF"/><ellipse cx="120" cy="121" rx="9" ry="11" fill="{INK}"/><polygon points="121,112 122.8,117.2 128,119 122.8,120.8 121,126 119.2,120.8 114,119 119.2,117.2" fill="#FFFFFF"/>'),
 "mouth_closed": ("82 140 36 26", '<path d="M90,150 Q100,158 110,150" stroke="#9A3412" stroke-width="3.5" fill="none" stroke-linecap="round"/>'),
 "mouth_half": ("82 140 36 26", '<ellipse cx="100" cy="153" rx="6.5" ry="4.5" fill="#7F1D1D"/><ellipse cx="100" cy="155.5" rx="3.5" ry="1.8" fill="#F87171"/>'),
 "mouth_open": ("82 140 36 26", '<ellipse cx="100" cy="153" rx="8" ry="8.5" fill="#7F1D1D"/><ellipse cx="100" cy="158" rx="5" ry="3" fill="#F87171"/>'),
 "mouth_smile": ("82 140 36 26", '<path d="M86,146 Q100,149 114,146 Q112,163 100,163 Q88,163 86,146 Z" fill="#7F1D1D"/><path d="M88,147 Q100,150 112,147 L111,151 Q100,153 89,151 Z" fill="#FFFFFF"/><path d="M93,159 Q100,155 107,159 Q104,162.5 100,162.5 Q96,162.5 93,159 Z" fill="#F87171"/>'),
 "arm_wave_1": ("110 56 104 154", wave_arm(-2)),
 "arm_wave_2": ("110 56 104 154", wave_arm(8)),
 "arm_wave_3": ("110 56 104 154", wave_arm(18)),
 "arms_shrug": ("0 140 200 80", f'<path d="M60,210 C40,200 30,186 26,170" stroke="{SUIT}" stroke-width="14" fill="none" stroke-linecap="round"/><ellipse cx="22" cy="161" rx="13" ry="8" fill="{GLOVE}" stroke="{GLOVE_D}" stroke-width="2"/><path d="M140,210 C160,200 170,186 174,170" stroke="{SUIT}" stroke-width="14" fill="none" stroke-linecap="round"/><ellipse cx="178" cy="161" rx="13" ry="8" fill="{GLOVE}" stroke="{GLOVE_D}" stroke-width="2"/>'),
 "arm_fist_up": ("120 30 80 190", f'<path d="M146,208 C160,190 166,150 166,74" stroke="{SUIT}" stroke-width="16" fill="none" stroke-linecap="round"/><rect x="155" y="70" width="22" height="9" rx="3" fill="{GLOVE_D}"/>' + fist(166,58,13)),
 "star": ("0 0 40 40", f'<polygon points="{star5(20,21,17,7.5)}" fill="{GOLD}" stroke="#EAB308" stroke-width="2" stroke-linejoin="round"/><circle cx="16" cy="18" r="2" fill="#FFFFFF" opacity=".8"/>'),
 "bolt": ("0 0 40 40", f'<polygon points="23,2 8,22 18,22 14,38 32,15 21,15 27,2" fill="{GOLD}" stroke="#EAB308" stroke-width="2" stroke-linejoin="round"/>'),
 "zzz": ("0 0 40 40", '<path d="M8,10 H32 L8,32 H32" stroke="#93C5FD" stroke-width="6" fill="none" stroke-linejoin="round" stroke-linecap="round"/>'),
 "confetti": ("0 0 16 16", f'<rect x="2" y="5" width="12" height="6" rx="2" fill="{CAPE}"/>'),
}


# ------------------------------------------------------------------ stickers (canvas 100 x 100)
INK2, WHITE, GREEN, BLUE, BLUE_L, ORANGE, GREY = "#2A2238", "#FFFFFF", "#22C55E", "#60A5FA", "#BFDBFE", "#FB923C", "#94A3B8"
SHARED = ["apple", "balloon", "bear", "bird", "bunny", "cat", "cloud", "fish", "heart", "icecream", "ladybug",
          "moon", "owl", "rainbow", "star", "strawberry", "sun", "turtle"]


def _ball():
    def pent(cx, cy, r, rot):
        return " ".join(f"{cx + r * math.cos(math.radians(rot + 72 * i)):.1f},{cy + r * math.sin(math.radians(rot + 72 * i)):.1f}"
                        for i in range(5))
    def pt(r, ang):
        return f"{50 + r * math.cos(math.radians(ang)):.1f},{50 + r * math.sin(math.radians(ang)):.1f}"
    outer = "".join(f'<polygon points="{pent(50 + 44 * math.cos(math.radians(a)), 50 + 44 * math.sin(math.radians(a)), 14, a + 180)}" fill="{INK2}"/>'
                    for a in range(-54, 306, 72))
    spokes = "".join(f'<path d="M{pt(14, a)} L{pt(30, a)}" stroke="{INK2}" stroke-width="3" stroke-linecap="round"/>'
                     for a in range(-90, 270, 72))
    return (f'<clipPath id="ballclip"><circle cx="50" cy="50" r="44"/></clipPath>'
            f'<circle cx="50" cy="50" r="44" fill="{WHITE}"/><g clip-path="url(#ballclip)">{outer}</g>'
            f'<polygon points="{pent(50, 50, 15, -90)}" fill="{INK2}"/>{spokes}'
            f'<circle cx="50" cy="50" r="44" fill="none" stroke="{INK2}" stroke-width="3"/>')


def boy_stickers():
    return {
        "rocket": '<path d="M38,78 Q50,104 62,78 Z" fill="#F97316"/><path d="M44,78 Q50,94 56,78 Z" fill="#FACC15"/>'
                  '<path d="M34,54 L16,82 L36,74 Z" fill="#EF4444"/><path d="M66,54 L84,82 L64,74 Z" fill="#EF4444"/>'
                  '<path d="M50,4 C68,20 70,50 66,78 L34,78 C30,50 32,20 50,4 Z" fill="#F8FAFC" stroke="#94A3B8" stroke-width="3"/>'
                  '<path d="M50,4 C58,11 63,19 66,28 L34,28 C37,19 42,11 50,4 Z" fill="#EF4444"/>'
                  '<circle cx="50" cy="46" r="10" fill="#38BDF8" stroke="#1E3A8A" stroke-width="3"/><circle cx="46" cy="42" r="3" fill="#FFFFFF"/>',
        "dino": f'<path d="M14,80 C8,66 20,60 30,64 L30,44 C30,28 42,18 58,18 C74,18 84,28 84,40 C84,50 76,54 66,54 L62,54 L62,82 Z" fill="{GREEN}"/>'
                f'<path d="M30,64 C20,70 12,78 6,72 C12,80 22,82 32,78 Z" fill="{GREEN}"/>'
                f'<rect x="34" y="76" width="10" height="16" rx="4" fill="#16A34A"/><rect x="52" y="76" width="10" height="16" rx="4" fill="#16A34A"/>'
                f'<polygon points="36,26 30,14 44,20" fill="#F97316"/><polygon points="48,18 46,4 58,14" fill="#F97316"/><polygon points="62,18 66,6 72,18" fill="#F97316"/>'
                f'<circle cx="68" cy="34" r="5" fill="{INK2}"/><circle cx="69.5" cy="32.5" r="1.6" fill="{WHITE}"/>'
                f'<path d="M70,46 Q76,48 80,44" stroke="{INK2}" stroke-width="3" fill="none" stroke-linecap="round"/>'
                f'<ellipse cx="44" cy="58" rx="9" ry="12" fill="#BBF7D0"/>',
        "ball": _ball(),
        "car": f'<path d="M8,66 C8,56 14,52 22,50 L32,32 C34,28 38,26 42,26 L64,26 C68,26 72,28 74,32 L82,50 C90,52 94,56 94,66 L94,72 L8,72 Z" fill="#EF4444"/>'
               f'<path d="M36,48 L42,34 L52,34 L52,48 Z M58,48 L58,34 L66,34 L72,48 Z" fill="{BLUE_L}"/>'
               f'<rect x="8" y="60" width="10" height="6" rx="2" fill="#FACC15"/><rect x="84" y="58" width="10" height="6" rx="2" fill="#FDE68A"/>'
               f'<circle cx="28" cy="74" r="12" fill="{INK2}"/><circle cx="28" cy="74" r="5" fill="{GREY}"/>'
               f'<circle cx="74" cy="74" r="12" fill="{INK2}"/><circle cx="74" cy="74" r="5" fill="{GREY}"/>'
               f'<path d="M40,58 H60" stroke="{WHITE}" stroke-width="4" stroke-linecap="round"/>',
        "robot": f'<line x1="50" y1="14" x2="50" y2="4" stroke="{GREY}" stroke-width="4"/><circle cx="50" cy="6" r="5" fill="#EF4444"/>'
                 f'<rect x="20" y="14" width="60" height="44" rx="12" fill="#CBD5E1"/><rect x="12" y="28" width="8" height="16" rx="3" fill="{GREY}"/><rect x="80" y="28" width="8" height="16" rx="3" fill="{GREY}"/>'
                 f'<circle cx="38" cy="34" r="8" fill="{WHITE}"/><circle cx="62" cy="34" r="8" fill="{WHITE}"/><circle cx="38" cy="34" r="4" fill="#2563EB"/><circle cx="62" cy="34" r="4" fill="#2563EB"/>'
                 f'<rect x="38" y="46" width="24" height="5" rx="2.5" fill="{INK2}"/>'
                 f'<rect x="26" y="62" width="48" height="32" rx="8" fill="#94A3B8"/><circle cx="50" cy="76" r="6" fill="#FACC15"/>'
                 f'<rect x="30" y="66" width="8" height="4" rx="2" fill="#22C55E"/><rect x="62" y="66" width="8" height="4" rx="2" fill="#EF4444"/>',
        "planet": '<ellipse cx="50" cy="52" rx="46" ry="12" fill="none" stroke="#CA8A04" stroke-width="5" transform="rotate(-15 50 52)"/>'
                  '<circle cx="50" cy="50" r="28" fill="#A78BFA"/><path d="M26,42 Q50,36 74,44" stroke="#8B5CF6" stroke-width="5" fill="none"/>'
                  '<path d="M24,58 Q50,52 76,60" stroke="#8B5CF6" stroke-width="4" fill="none"/>'
                  '<clipPath id="ringfront"><rect x="-10" y="52" width="120" height="40" transform="rotate(-15 50 52)"/></clipPath>'
                  '<ellipse cx="50" cy="52" rx="46" ry="12" fill="none" stroke="#FACC15" stroke-width="5" transform="rotate(-15 50 52)" clip-path="url(#ringfront)"/>'
                  '<circle cx="16" cy="18" r="3" fill="#FACC15"/><circle cx="86" cy="84" r="2.5" fill="#FACC15"/><circle cx="84" cy="16" r="2" fill="#FFFFFF"/>',
    }


def write(path, vb, content):
    x, y, w, h = vb.split()
    path.write_text(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{vb}" width="{w}" height="{h}">\n{content}\n</svg>\n',
                    encoding="utf-8")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--force", action="store_true", help="overwrite existing SVGs")
    a = ap.parse_args()
    n = 0
    (OUT / "character").mkdir(parents=True, exist_ok=True)
    (OUT / "stickers").mkdir(parents=True, exist_ok=True)
    for name, (vb, content) in PARTS.items():
        p = OUT / "character" / f"{name}.svg"
        if a.force or not p.exists():
            write(p, vb, content)
            n += 1
    for name in SHARED:
        p = OUT / "stickers" / f"{name}.svg"
        if a.force or not p.exists():
            shutil.copy2(SHARED_STICKERS / f"{name}.svg", p)
            n += 1
    for name, content in boy_stickers().items():
        p = OUT / "stickers" / f"{name}.svg"
        if a.force or not p.exists():
            write(p, "0 0 100 100", content)
            n += 1
    print(f"wrote {n} SVG files under {OUT}")


if __name__ == "__main__":
    main()
