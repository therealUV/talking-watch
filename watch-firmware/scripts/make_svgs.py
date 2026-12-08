#!/usr/bin/env python3
"""One-time generator for the original artwork in assets/svg/ (all shapes drawn here, nothing copied).

After generation the SVG files are the source of truth: edit them in any SVG editor (or edit this script
and re-run with --force). Character parts share one 200x220 canvas coordinate space; each part's
viewBox is its own bounding box, and scripts/render_assets.py turns the viewBox origin into placement
offsets, so the parts line up when layered on the device.

Palette: purple #7C3AED, skin #FDE2E4, cheeks #F9A8D4, crown #FBBF24, mouth #BE185D,
accents #A78BFA / #F472B6 / #FBBF24, done #22C55E, skip #3F3A4D.
"""
import argparse
import math
from pathlib import Path

OUT = Path(__file__).resolve().parent.parent / "assets" / "svg"

PURPLE, PURPLE_D, LAV = "#7C3AED", "#5B21B6", "#A78BFA"
SKIN, CHEEK, GOLD, GOLD_D = "#FDE2E4", "#F9A8D4", "#FBBF24", "#D97706"
MOUTH, PINK, PINK_L, INK, WHITE = "#BE185D", "#F472B6", "#FBCFE8", "#2A2238", "#FFFFFF"
GREEN, GREY, BLUE, BLUE_L, ORANGE, BROWN = "#22C55E", "#3F3A4D", "#60A5FA", "#BFDBFE", "#FB923C", "#A16207"


def svg(vb, body):
    x, y, w, h = vb
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{x} {y} {w} {h}" width="{w}" height="{h}">\n'
            f'{body}\n</svg>\n')


def star(cx, cy, r_out, r_in, n=5, rot=-90):
    pts = []
    for i in range(2 * n):
        r = r_out if i % 2 == 0 else r_in
        a = math.radians(rot + i * 180 / n)
        pts.append(f"{cx + r * math.cos(a):.1f},{cy + r * math.sin(a):.1f}")
    return " ".join(pts)


def heart_path(cx, cy, s):
    # heart centred at (cx, cy), roughly 2s wide
    return (f"M{cx},{cy + s * 0.9} C{cx - s * 1.6},{cy - s * 0.1} {cx - s * 0.9},{cy - s * 1.3} {cx},{cy - s * 0.45} "
            f"C{cx + s * 0.9},{cy - s * 1.3} {cx + s * 1.6},{cy - s * 0.1} {cx},{cy + s * 0.9}Z")


# ------------------------------------------------------------------ character (canvas 200 x 220)

def character():
    parts = {}
    parts["body"] = ((0, 0, 200, 220), f"""
  <path d="M38,120 C30,60 60,52 100,52 C140,52 170,60 162,120 L170,200 C150,210 50,210 30,200 Z" fill="{PURPLE}"/>
  <path d="M52,220 C52,192 74,180 100,180 C126,180 148,192 148,220 Z" fill="{LAV}"/>
  <path d="M84,178 L100,196 L116,178 Z" fill="{PINK}"/>
  <rect x="90" y="166" width="20" height="18" rx="6" fill="{SKIN}"/>
  <circle cx="100" cy="122" r="54" fill="{SKIN}"/>
  <path d="M46,118 C44,76 70,62 100,62 C130,62 156,76 154,118 C146,96 128,86 112,86 C118,94 116,100 112,104 C104,92 88,86 72,90 C76,96 74,102 70,106 C62,100 54,104 46,118 Z" fill="{PURPLE}"/>
  <path d="M60,82 C70,72 84,68 96,68" stroke="{LAV}" stroke-width="5" fill="none" stroke-linecap="round"/>
  <polygon points="72,64 70,34 86,50 100,26 114,50 130,34 128,64" fill="{GOLD}" stroke="{GOLD_D}" stroke-width="2" stroke-linejoin="round"/>
  <circle cx="70" cy="34" r="4" fill="{GOLD}"/><circle cx="130" cy="34" r="4" fill="{GOLD}"/><circle cx="100" cy="26" r="4" fill="{GOLD}"/>
  <path d="M100,40 L107,50 L100,60 L93,50 Z" fill="{PINK}" stroke="{MOUTH}" stroke-width="1.5"/>
  <ellipse cx="70" cy="142" rx="10" ry="7" fill="{CHEEK}"/>
  <ellipse cx="130" cy="142" rx="10" ry="7" fill="{CHEEK}"/>""")

    ex = (66, 104, 68, 32)
    eye = lambda cx: (f'<ellipse cx="{cx}" cy="120" rx="9" ry="11" fill="{INK}"/>'
                      f'<circle cx="{cx + 3}" cy="115" r="3.5" fill="{WHITE}"/><circle cx="{cx - 3}" cy="124" r="1.6" fill="{WHITE}"/>')
    parts["eyes_open"] = (ex, eye(80) + eye(120))
    parts["eyes_closed"] = (ex, "".join(
        f'<path d="M{cx - 10},120 Q{cx},128 {cx + 10},120" stroke="{INK}" stroke-width="4" fill="none" stroke-linecap="round"/>'
        for cx in (80, 120)))
    parts["eyes_happy"] = (ex, "".join(
        f'<path d="M{cx - 10},124 Q{cx},110 {cx + 10},124" stroke="{INK}" stroke-width="4.5" fill="none" stroke-linecap="round"/>'
        for cx in (80, 120)))
    parts["eyes_sparkle"] = (ex, "".join(
        f'<ellipse cx="{cx}" cy="120" rx="11" ry="13" fill="{INK}"/>'
        f'<polygon points="{star(cx + 2, 117, 7, 2.6, 4, -90)}" fill="{WHITE}"/>'
        f'<circle cx="{cx - 4}" cy="126" r="2" fill="{PINK_L}"/>' for cx in (80, 120)))

    mx = (82, 140, 36, 26)
    parts["mouth_closed"] = (mx, f'<path d="M90,150 Q100,158 110,150" stroke="{MOUTH}" stroke-width="4" fill="none" stroke-linecap="round"/>')
    parts["mouth_half"] = (mx, f'<ellipse cx="100" cy="153" rx="8" ry="5.5" fill="{MOUTH}"/>')
    parts["mouth_open"] = (mx, f'<ellipse cx="100" cy="154" rx="10" ry="9" fill="{MOUTH}"/>'
                               f'<ellipse cx="100" cy="159" rx="6" ry="3.5" fill="{PINK}"/>')
    parts["mouth_smile"] = (mx, f'<path d="M86,148 Q100,150 114,148 Q112,164 100,164 Q88,164 86,148 Z" fill="{MOUTH}"/>'
                                f'<path d="M92,158 Q100,162 108,158 Q104,163 100,163 Q96,163 92,158Z" fill="{PINK}"/>')

    # waving arm (right side of the picture), 3 frames
    for i, ang in enumerate((-20, 0, 20), 1):
        parts[f"arm_wave_{i}"] = ((110, 60, 90, 150), f"""
  <g transform="rotate({ang} 152 196)">
    <path d="M146,200 C150,170 160,140 170,124" stroke="{LAV}" stroke-width="16" fill="none" stroke-linecap="round"/>
    <circle cx="172" cy="118" r="12" fill="{SKIN}"/>
    <rect x="164" y="100" width="6" height="14" rx="3" fill="{SKIN}"/>
    <rect x="171" y="98" width="6" height="15" rx="3" fill="{SKIN}"/>
    <rect x="178" y="102" width="6" height="13" rx="3" fill="{SKIN}"/>
  </g>""")
    parts["arms_shrug"] = ((0, 140, 200, 80), "".join(f"""
  <path d="M{100 + s * 40},210 C{100 + s * 60},200 {100 + s * 70},186 {100 + s * 74},168" stroke="{LAV}" stroke-width="14" fill="none" stroke-linecap="round"/>
  <ellipse cx="{100 + s * 78}" cy="160" rx="13" ry="8" fill="{SKIN}"/>""" for s in (-1, 1)))
    return parts


def extras():
    return {
        "heart": ((0, 0, 40, 40), f'<path d="{heart_path(20, 20, 13)}" fill="{PINK}"/>'),
        "sparkle": ((0, 0, 32, 32), f'<polygon points="{star(16, 16, 15, 4, 4, -90)}" fill="{GOLD}"/>'),
        "zzz": ((0, 0, 40, 40), f'<path d="M8,10 H32 L8,32 H32" stroke="{LAV}" stroke-width="6" fill="none" stroke-linejoin="round" stroke-linecap="round"/>'),
        "confetti": ((0, 0, 16, 16), f'<rect x="2" y="5" width="12" height="6" rx="2" fill="{GOLD}"/>'),
    }


# ------------------------------------------------------------------ task icons (canvas 120 x 120)

def icons():
    v = (0, 0, 120, 120)
    return {
        "toothbrush": (v, f"""
  <rect x="50" y="40" width="16" height="74" rx="8" fill="{LAV}" transform="rotate(-30 58 77)"/>
  <rect x="36" y="10" width="26" height="40" rx="7" fill="{WHITE}" transform="rotate(-30 49 30)"/>
  <g fill="{BLUE}" transform="rotate(-30 49 30)"><rect x="38" y="12" width="5" height="22" rx="2"/><rect x="46" y="12" width="5" height="22" rx="2"/><rect x="54" y="12" width="5" height="22" rx="2"/></g>
  <circle cx="86" cy="26" r="9" fill="{BLUE_L}"/><circle cx="98" cy="44" r="6" fill="{BLUE_L}"/><circle cx="78" cy="46" r="5" fill="{BLUE_L}"/>"""),
        "shirt": (v, f"""
  <path d="M40,18 L20,30 L8,54 L28,64 L32,56 L32,108 L88,108 L88,56 L92,64 L112,54 L100,30 L80,18 C76,30 44,30 40,18 Z" fill="{PINK}"/>
  <path d="M40,18 C46,34 74,34 80,18" stroke="{MOUTH}" stroke-width="5" fill="none"/>
  <polygon points="{star(60, 72, 14, 6)}" fill="{GOLD}"/>"""),
        "shoes": (v, f"""
  <path d="M8,82 C8,64 16,52 30,52 L44,52 C48,64 60,70 76,72 C96,74 112,80 112,92 L112,98 L8,98 Z" fill="{PURPLE}"/>
  <rect x="6" y="96" width="108" height="12" rx="6" fill="{LAV}"/>
  <path d="M46,60 L56,56 M52,66 L62,62 M58,70 L68,67" stroke="{WHITE}" stroke-width="4" stroke-linecap="round"/>
  <circle cx="26" cy="74" r="6" fill="{GOLD}"/>"""),
        "plate": (v, f"""
  <circle cx="60" cy="62" r="50" fill="{WHITE}"/><circle cx="60" cy="62" r="38" fill="{PINK_L}"/>
  <path d="M38,58 C34,40 54,32 64,42 C74,30 92,44 84,60 C90,76 70,86 60,78 C46,86 30,74 38,58 Z" fill="{WHITE}"/>
  <circle cx="62" cy="60" r="12" fill="{GOLD}"/>"""),
        "backpack": (v, f"""
  <path d="M44,22 C44,8 76,8 76,22" stroke="{PURPLE_D}" stroke-width="7" fill="none"/>
  <rect x="22" y="20" width="76" height="92" rx="24" fill="{PURPLE}"/>
  <rect x="34" y="64" width="52" height="34" rx="10" fill="{LAV}"/>
  <rect x="54" y="60" width="12" height="10" rx="3" fill="{GOLD}"/>
  <circle cx="60" cy="40" r="8" fill="{PINK}"/>"""),
        "toybox": (v, f"""
  <circle cx="40" cy="38" r="16" fill="{PINK}"/><rect x="58" y="16" width="30" height="30" rx="6" fill="{GOLD}" transform="rotate(12 73 31)"/>
  <polygon points="{star(92, 40, 14, 6)}" fill="{LAV}"/>
  <rect x="10" y="50" width="100" height="60" rx="12" fill="{PURPLE}"/>
  <rect x="6" y="46" width="108" height="16" rx="8" fill="{PURPLE_D}"/>
  <path d="M{60 - 12},86 L60,74 L{60 + 12},86" stroke="{GOLD}" stroke-width="6" fill="none" stroke-linecap="round"/>"""),
        "dinner": (v, f"""
  <circle cx="60" cy="62" r="44" fill="{WHITE}"/><circle cx="60" cy="62" r="32" fill="{LAV}"/>
  <circle cx="50" cy="58" r="10" fill="{GREEN}"/><circle cx="70" cy="56" r="9" fill="{ORANGE}"/><rect x="48" y="68" width="26" height="10" rx="5" fill="{GOLD}"/>
  <rect x="6" y="24" width="7" height="76" rx="3.5" fill="{GREY}"/><path d="M2,24 V44 C2,50 17,50 17,44 V24" stroke="{GREY}" stroke-width="4" fill="none"/>
  <rect x="107" y="44" width="7" height="58" rx="3.5" fill="{GREY}"/><ellipse cx="110" cy="34" rx="8" ry="14" fill="{GREY}"/>"""),
        "bathtub": (v, f"""
  <circle cx="34" cy="34" r="10" fill="{BLUE_L}"/><circle cx="56" cy="24" r="13" fill="{WHITE}"/><circle cx="80" cy="34" r="9" fill="{BLUE_L}"/>
  <rect x="8" y="50" width="104" height="14" rx="7" fill="{LAV}"/>
  <path d="M14,62 H106 C106,88 90,100 60,100 C30,100 14,88 14,62 Z" fill="{PURPLE}"/>
  <rect x="26" y="98" width="10" height="14" rx="4" fill="{PURPLE_D}"/><rect x="84" y="98" width="10" height="14" rx="4" fill="{PURPLE_D}"/>
  <path d="M28,72 C40,78 52,70 64,76 C76,82 88,74 96,78" stroke="{BLUE_L}" stroke-width="4" fill="none" stroke-linecap="round"/>"""),
        "pajamas": (v, f"""
  <path d="M38,12 L16,24 L6,48 L24,56 L28,48 L28,104 L92,104 L92,48 L96,56 L114,48 L104,24 L82,12 L60,28 Z" fill="{BLUE}"/>
  <path d="M60,28 V104" stroke="{BLUE_L}" stroke-width="3"/>
  <circle cx="60" cy="50" r="3.5" fill="{WHITE}"/><circle cx="60" cy="68" r="3.5" fill="{WHITE}"/><circle cx="60" cy="86" r="3.5" fill="{WHITE}"/>
  <path d="M40,64 A9,9 0 1,0 48,52 A7,7 0 1,1 40,64 Z" fill="{GOLD}"/>
  <polygon points="{star(80, 74, 7, 3)}" fill="{GOLD}"/>"""),
        "book": (v, f"""
  <path d="M60,26 C46,16 22,14 8,18 V98 C22,94 46,96 60,106 Z" fill="{PINK}"/>
  <path d="M60,26 C74,16 98,14 112,18 V98 C98,94 74,96 60,106 Z" fill="{PURPLE}"/>
  <path d="M60,26 V106" stroke="{WHITE}" stroke-width="3"/>
  <path d="M20,40 C32,38 42,40 50,44 M20,56 C32,54 42,56 50,60 M70,44 C78,40 88,38 100,40 M70,60 C78,56 88,54 100,56" stroke="{WHITE}" stroke-width="3.5" fill="none" stroke-linecap="round"/>"""),
        "moon": (v, f"""
  <path d="M74,12 A48,48 0 1,0 108,84 A40,40 0 1,1 74,12 Z" fill="{GOLD}"/>
  <polygon points="{star(92, 30, 9, 4)}" fill="{LAV}"/><polygon points="{star(106, 56, 6, 2.5)}" fill="{LAV}"/>
  <path d="M36,58 Q42,64 48,58" stroke="{GOLD_D}" stroke-width="3.5" fill="none" stroke-linecap="round"/>"""),
    }


# ------------------------------------------------------------------ stickers (canvas 100 x 100)

def animal_face(fill, ears, extra=""):
    return f"""{ears}
  <circle cx="50" cy="56" r="34" fill="{fill}"/>
  <circle cx="38" cy="52" r="5" fill="{INK}"/><circle cx="62" cy="52" r="5" fill="{INK}"/>
  <circle cx="39.5" cy="50.5" r="1.6" fill="{WHITE}"/><circle cx="63.5" cy="50.5" r="1.6" fill="{WHITE}"/>
  <ellipse cx="30" cy="64" rx="6" ry="4" fill="{CHEEK}"/><ellipse cx="70" cy="64" rx="6" ry="4" fill="{CHEEK}"/>
  {extra}"""


def stickers():
    v = (0, 0, 100, 100)
    smile = f'<path d="M43,66 Q50,72 57,66" stroke="{INK}" stroke-width="3" fill="none" stroke-linecap="round"/>'
    s = {
        "star": f'<polygon points="{star(50, 52, 46, 20)}" fill="{GOLD}" stroke="{GOLD_D}" stroke-width="3" stroke-linejoin="round"/>',
        "heart": f'<path d="{heart_path(50, 50, 34)}" fill="{PINK}"/><ellipse cx="34" cy="36" rx="7" ry="4" fill="{PINK_L}" transform="rotate(-30 34 36)"/>',
        "moon": f'<path d="M62,6 A44,44 0 1,0 94,76 A36,36 0 1,1 62,6 Z" fill="{GOLD}"/>',
        "sun": "".join(f'<rect x="47" y="2" width="6" height="16" rx="3" fill="{ORANGE}" transform="rotate({a} 50 50)"/>' for a in range(0, 360, 45))
               + f'<circle cx="50" cy="50" r="28" fill="{GOLD}"/>' + smile,
        "rainbow": "".join(f'<path d="M{8 + i * 8},80 A{42 - i * 8},{42 - i * 8} 0 0,1 {92 - i * 8},80" stroke="{c}" stroke-width="8" fill="none"/>'
                           for i, c in enumerate((PINK, ORANGE, GOLD, GREEN, LAV)))
                   + f'<circle cx="14" cy="82" r="10" fill="{WHITE}"/><circle cx="86" cy="82" r="10" fill="{WHITE}"/>',
        "flower": "".join(f'<ellipse cx="50" cy="26" rx="14" ry="20" fill="{PINK}" transform="rotate({a} 50 50)"/>' for a in range(0, 360, 60))
                  + f'<circle cx="50" cy="50" r="14" fill="{GOLD}"/>',
        "butterfly": f'<ellipse cx="30" cy="38" rx="22" ry="20" fill="{LAV}"/><ellipse cx="70" cy="38" rx="22" ry="20" fill="{LAV}"/>'
                     f'<ellipse cx="32" cy="68" rx="16" ry="14" fill="{PINK}"/><ellipse cx="68" cy="68" rx="16" ry="14" fill="{PINK}"/>'
                     f'<rect x="45" y="26" width="10" height="56" rx="5" fill="{PURPLE_D}"/>'
                     f'<path d="M48,28 L40,12 M52,28 L60,12" stroke="{PURPLE_D}" stroke-width="3" stroke-linecap="round"/>',
        "cat": animal_face(LAV, f'<polygon points="22,40 26,8 48,28" fill="{LAV}"/><polygon points="78,40 74,8 52,28" fill="{LAV}"/>',
                           smile + f'<path d="M14,60 H28 M14,68 H28 M72,60 H86 M72,68 H86" stroke="{PURPLE_D}" stroke-width="2"/>'),
        "bunny": animal_face(WHITE, f'<ellipse cx="36" cy="18" rx="9" ry="24" fill="{WHITE}"/><ellipse cx="64" cy="18" rx="9" ry="24" fill="{WHITE}"/>'
                                    f'<ellipse cx="36" cy="18" rx="4" ry="16" fill="{PINK_L}"/><ellipse cx="64" cy="18" rx="4" ry="16" fill="{PINK_L}"/>', smile),
        "bear": animal_face(BROWN, f'<circle cx="22" cy="28" r="12" fill="{BROWN}"/><circle cx="78" cy="28" r="12" fill="{BROWN}"/>',
                            f'<ellipse cx="50" cy="68" rx="14" ry="10" fill="#FDE68A"/><circle cx="50" cy="64" r="4" fill="{INK}"/>'),
        "fish": f'<polygon points="70,50 96,30 96,70" fill="{ORANGE}"/><ellipse cx="44" cy="50" rx="36" ry="26" fill="{GOLD}"/>'
                f'<circle cx="28" cy="44" r="5" fill="{INK}"/><path d="M48,36 Q56,50 48,64" stroke="{ORANGE}" stroke-width="4" fill="none"/>',
        "unicorn": animal_face(WHITE, f'<polygon points="50,0 44,28 56,28" fill="{GOLD}"/>'
                                      f'<path d="M24,30 C10,40 14,60 18,70 C26,56 28,44 36,30 Z" fill="{LAV}"/><path d="M76,30 C90,40 86,60 82,70 C74,56 72,44 64,30 Z" fill="{PINK}"/>', smile),
        "bird": f'<circle cx="50" cy="54" r="34" fill="{BLUE}"/><ellipse cx="58" cy="66" rx="18" ry="12" fill="{BLUE_L}"/>'
                f'<polygon points="80,48 98,54 80,60" fill="{ORANGE}"/><circle cx="64" cy="44" r="5" fill="{INK}"/>'
                f'<path d="M40,22 Q44,8 54,18" stroke="{BLUE}" stroke-width="6" fill="none" stroke-linecap="round"/>',
        "ladybug": f'<circle cx="50" cy="56" r="36" fill="#EF4444"/><path d="M50,20 V92" stroke="{INK}" stroke-width="4"/>'
                   f'<circle cx="50" cy="22" r="16" fill="{INK}"/>' + "".join(f'<circle cx="{x}" cy="{y}" r="7" fill="{INK}"/>' for x, y in ((32, 48), (68, 48), (30, 72), (70, 72))),
        "cupcake": f'<path d="M24,58 H76 L68,94 H32 Z" fill="{LAV}"/><path d="M34,58 L38,94 M50,58 V94 M66,58 L62,94" stroke="{PURPLE}" stroke-width="3"/>'
                   f'<path d="M18,60 C14,44 30,34 38,38 C40,22 62,22 64,36 C74,32 88,44 82,60 Z" fill="{PINK}"/><circle cx="50" cy="20" r="8" fill="#EF4444"/>',
        "icecream": f'<polygon points="30,52 70,52 50,98" fill="{GOLD}"/><path d="M36,62 L60,86 M64,62 L42,84" stroke="{GOLD_D}" stroke-width="2.5"/>'
                    f'<circle cx="38" cy="46" r="16" fill="{PINK}"/><circle cx="62" cy="46" r="16" fill="{LAV}"/><circle cx="50" cy="30" r="16" fill="{WHITE}"/>',
        "balloon": f'<ellipse cx="50" cy="40" rx="30" ry="36" fill="{PINK}"/><polygon points="46,76 54,76 50,82" fill="{PINK}"/>'
                   f'<path d="M50,82 C42,90 58,94 50,100" stroke="{GREY}" stroke-width="2.5" fill="none"/><ellipse cx="38" cy="26" rx="6" ry="10" fill="{PINK_L}"/>',
        "crown": f'<polygon points="12,80 8,26 32,50 50,16 68,50 92,26 88,80" fill="{GOLD}" stroke="{GOLD_D}" stroke-width="3" stroke-linejoin="round"/>'
                 f'<rect x="12" y="78" width="76" height="12" rx="4" fill="{GOLD_D}"/><circle cx="50" cy="60" r="8" fill="{PINK}"/>',
        "diamond": f'<polygon points="22,36 36,16 64,16 78,36 50,90" fill="{BLUE_L}"/><polygon points="22,36 78,36 50,90" fill="{BLUE}"/>'
                   f'<polygon points="36,16 50,36 64,16" fill="{WHITE}"/>',
        "cloud": f'<circle cx="34" cy="56" r="20" fill="{WHITE}"/><circle cx="56" cy="44" r="24" fill="{WHITE}"/><circle cx="74" cy="60" r="18" fill="{WHITE}"/>'
                 f'<rect x="20" y="56" width="66" height="22" rx="11" fill="{WHITE}"/>' + smile.replace("66", "64").replace("72", "70"),
        "apple": f'<path d="M50,30 C30,16 8,32 14,60 C20,86 40,94 50,88 C60,94 80,86 86,60 C92,32 70,16 50,30 Z" fill="#EF4444"/>'
                 f'<path d="M50,30 C50,20 52,12 58,6" stroke="{BROWN}" stroke-width="4" fill="none"/><ellipse cx="66" cy="16" rx="12" ry="6" fill="{GREEN}" transform="rotate(-25 66 16)"/>',
        "strawberry": f'<path d="M50,94 C24,74 14,46 26,32 C36,22 64,22 74,32 C86,46 76,74 50,94 Z" fill="#EF4444"/>'
                      f'<polygon points="{star(50, 26, 18, 7, 5)}" fill="{GREEN}"/>'
                      + "".join(f'<ellipse cx="{x}" cy="{y}" rx="2" ry="3" fill="{GOLD}"/>' for x, y in ((38, 46), (60, 46), (48, 58), (36, 66), (62, 66), (50, 76))),
        "turtle": f'<circle cx="86" cy="58" r="11" fill="{GREEN}"/><circle cx="90" cy="55" r="2.5" fill="{INK}"/>'
                  f'<ellipse cx="26" cy="78" rx="9" ry="7" fill="{GREEN}"/><ellipse cx="70" cy="78" rx="9" ry="7" fill="{GREEN}"/>'
                  f'<path d="M10,72 C10,36 86,36 86,72 Z" fill="#15803D"/>'
                  f'<polygon points="{star(48, 56, 12, 9, 6)}" fill="{GREEN}"/>',
        "owl": f'<ellipse cx="50" cy="56" rx="34" ry="38" fill="{BROWN}"/><polygon points="20,26 28,6 40,24" fill="{BROWN}"/><polygon points="80,26 72,6 60,24" fill="{BROWN}"/>'
               f'<circle cx="36" cy="46" r="13" fill="{WHITE}"/><circle cx="64" cy="46" r="13" fill="{WHITE}"/>'
               f'<circle cx="36" cy="46" r="6" fill="{INK}"/><circle cx="64" cy="46" r="6" fill="{INK}"/>'
               f'<polygon points="50,54 44,62 56,62" fill="{ORANGE}"/><ellipse cx="50" cy="78" rx="18" ry="12" fill="#FDE68A"/>',
    }
    return {k: (v, b) for k, b in s.items()}


def ui():
    return {
        "gift_box": ((0, 0, 160, 120), f"""
  <rect x="14" y="6" width="132" height="110" rx="12" fill="{PURPLE}"/>
  <rect x="70" y="6" width="20" height="110" fill="{GOLD}"/>"""),
        "gift_lid": ((0, 0, 176, 80), f"""
  <path d="M88,38 C70,4 40,10 52,32 C60,44 80,40 88,38 Z" fill="{PINK}"/>
  <path d="M88,38 C106,4 136,10 124,32 C116,44 96,40 88,38 Z" fill="{PINK}"/>
  <rect x="4" y="36" width="168" height="40" rx="10" fill="{LAV}"/>
  <rect x="76" y="36" width="24" height="40" fill="{GOLD}"/>"""),
        "check": ((0, 0, 100, 100), f'<path d="M24,52 L44,72 L78,30" stroke="{WHITE}" stroke-width="12" fill="none" stroke-linecap="round" stroke-linejoin="round"/>'),
        "skip": ((0, 0, 100, 100), f'<polygon points="22,26 52,50 22,74" fill="{WHITE}"/><polygon points="50,26 80,50 50,74" fill="{WHITE}"/>'
                                   f'<rect x="78" y="26" width="8" height="48" rx="3" fill="{WHITE}"/>'),
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--force", action="store_true", help="overwrite existing SVGs")
    a = ap.parse_args()
    groups = {"character": {**character(), **extras()}, "icons": icons(), "stickers": stickers(), "ui": ui()}
    n = 0
    for g, items in groups.items():
        d = OUT / g
        d.mkdir(parents=True, exist_ok=True)
        for name, (vb, body) in items.items():
            p = d / f"{name}.svg"
            if p.exists() and not a.force:
                continue
            p.write_text(svg(vb, body), encoding="utf-8")
            n += 1
    print(f"wrote {n} SVG files under {OUT}")


if __name__ == "__main__":
    main()
