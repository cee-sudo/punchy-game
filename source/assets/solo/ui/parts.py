"""What the newer menus share (Options, Training, Arcade, picking a map), all after the main menu: titles, small text, rows, the orange triangles,
the fighters and stages out of the user's own game (their pictures stay on this PC)."""
import math, struct, functools; import numpy as np; from pathlib import Path; from PIL import Image, ImageDraw
import menu, logo, tall; from menu import W, Hh, PAPER, INK, HOT, WIDE, ease
from logo import rr, poly, S as Q
NATIVE = Path.home() / "Documents/native"; GREY, SOFT = (124, 122, 117), (206, 202, 190)
# ---- letters the title style and the menu words did not have yet
_old = logo.letter
def letter(c, w, h, s, b, r):
    m = Image.new("L", (round(w * Q), round(h * Q))); d = ImageDraw.Draw(m); q = max(0, r - b); mid = round((h - b) / 2)
    if c == "F": rr(d, 0, 0, w, h, tl=r); rr(d, s, b, w + 1, mid, tl=q, fill=0); rr(d, s, mid + b, w + 1, h + 1, fill=0); rr(d, w - 2, mid, w + 1, mid + b, fill=0)
    elif c == "P": e = round(h * .66); rr(d, 0, 0, w, e, tr=r, br=r); rr(d, s, b, w - s, e - b, tr=q, br=q, fill=0); rr(d, 0, 0, s, h)
    elif c == "V": poly(d, (0, 0), (s, 0), (w / 2, h * .72), (w - s, 0), (w, 0), (w / 2 + s * .55, h), (w / 2 - s * .55, h))
    elif c == "B": rr(d, 0, 0, w, h, tr=r, br=r); rr(d, s, b, w - s, mid, tr=q, fill=0); rr(d, s, mid + b, w - s, h - b, br=q, fill=0)
    elif c == "M": rr(d, 0, 0, w, h, tr=r); x = (w - 3 * s) / 2; rr(d, s, b, s + x, h + 1, fill=0); rr(d, 2 * s + x, b, w - s, h + 1, tr=q, fill=0)
    elif c == "W": rr(d, 0, 0, w, h, br=r, bl=r); x = (w - 3 * s) / 2; rr(d, s, -1, s + x, h - b, bl=q, fill=0); rr(d, 2 * s + x, -1, w - s, h - b, br=q, fill=0)
    elif c == "Q": rr(d, 0, 0, w, h, tl=r, br=0); rr(d, s, b, w - s, h - b, tl=q, fill=0); poly(d, (w - s * 1.8, h - b * 2.2), (w - s * .6, h - b * 2.2), (w, h), (w - s, h))
    elif c == "X": t = s * 1.25; poly(d, (0, 0), (t, 0), (w, h), (w - t, h)); poly(d, (w - t, 0), (w, 0), (t, h), (0, h))
    elif c == "-": rr(d, 0, mid, w, mid + b)
    else: return _old(c, w, h, s, b, r)
    return m
logo.letter = letter
BIG = {"*": 20, "I": 7, "T": 18, "E": 17, "S": 19, "A": 19, "R": 21, "L": 16, "F": 17, "M": 27, "W": 27, "V": 21, "X": 21, "-": 9, "K": 21}
SMALL = {"*": 8, "L": 7, "E": 7, "T": 6, "I": 2, "F": 7, "-": 5, "M": 10, "W": 10}
@functools.lru_cache(None)
def big(text, h=20): return logo.dots(logo.line(text, h, 7 if h > 16 else 5, 4 if h > 16 else 3, 8 if h > 16 else 6, BIG if h > 16 else {k: round(v * .72) for k, v in BIG.items()}, 1, 7))
def small(text, wide):                                 # (spread to exactly `wide`: the gaps take what is left)
    ls = [None if c == " " else logo.dots(logo.letter(c, SMALL.get(c, SMALL["*"]), 8, 2, 2, 2)) for c in text]; ink = sum(l.width for l in ls if l); gaps = len(ls) - 1 + 2 * sum(l is None for l in ls); each = min(2.6, (wide - ink) / gaps)
    m = Image.new("1", (wide, 8)); x = 0.0
    for i, l in enumerate(ls):
        if l is None: x += each * 2
        else: m.paste(1, (round(x), 0), l); x += l.width
        x += each
    if wide - x > 6: ImageDraw.Draw(m).rectangle((round(x) + 3, 3, wide - 1, 4), fill=1)      # (what is left: a line to the end)
    return m
@functools.lru_cache(None)
def title(a, b):                                       # (as World Tour's: orange, small, over the big word, both exactly as wide)
    t = big(b); w = max(t.width, sum(SMALL.get(c, 8) + 2 for c in a if c != " ") + 6 * a.count(" ")); o = Image.new("RGB", (w, 30), PAPER); o.paste(HOT, (0, 0), small(a, w)); o.paste(INK, (0, 10), t); return o
O, C, L, F, E = tall.o, tall.c, tall.l, tall.f, tall.e
tall.T.update({"F": [F, F, *[L] * 3, E, E, *[L] * 5], "Q": [C, F, *[O] * 7, "###.####", F, ".####.##"], "V": [*["###...###"] * 7, ".###.###.", ".###.###.", "..#####..", "..#####..", "...###..."],
    "X": ["###...###"] * 3 + [".###.###.", ".#######.", "..#####..", "..#####..", ".#######.", ".###.###."] + ["###...###"] * 3, "-": ["....."] * 5 + ["#####"] * 2 + ["....."] * 5, "'": ["###"] * 4 + ["..."] * 8, ":": ["..."] * 3 + ["###"] * 2 + ["..."] * 3 + ["###"] * 2 + ["..."] * 2,
    "0": [C, F, *[O] * 8, F, C], "1": ["..###.", ".####.", "#####.", "#####."] + ["..###."] * 6 + ["######"] * 2, "2": [C, F, O, ".....###", ".....###", "....####", "...####.", "..####..", ".####...", "####....", F, F], "3": [C, F, O, ".....###", "..#####.", "..#####.", ".....###", ".....###", ".....###", O, F, C],
    "4": [O, O, O, O, O, F, F, *[".....###"] * 5], "5": [F, F, L, L, E, F, ".....###", ".....###", ".....###", O, F, C], "6": [C, F, O, L, E, F, O, O, O, O, F, C], "7": [F, F, ".....###", ".....###", "....###.", "....###.", *["...###.."] * 6], "8": [C, F, O, O, C, C, O, O, O, O, F, C], "9": [C, F, O, O, O, F, ".#######", ".....###", ".....###", O, F, C],
    "%": ["###...##", "###..###", "###..##.", "....###.", "....##..", "...###..", "...##...", "..###...", "..##....", ".###.###", ".##..###", "##...###"]})
def words(text, room=999):                             # (a menu word; a long one closer together, so that it fits)
    m = tall.write(text, tall.T, 2); return m if m.width <= room else tall.write(text, tall.T, 1)
@functools.lru_cache(None)
def tiny(text):                                        # (the small print: MGS1 HUD, with our thin numbers)
    ls = []
    for c in text.upper():
        if c.isdigit(): ls.append(tall.write(c, tall.S, 0))
        elif c == " ": ls.append(None)
        else: m = menu.word("H" + c + "H", menu.HUD, 16); h = menu.word("H", menu.HUD, 16).width; full = Image.new("1", (m.width, 9)); full.paste(m, (0, 0 if m.height > 5 else 0)); ls.append(m.crop((h, 0, m.width - h, m.height)))
    out = Image.new("1", (sum(4 if l is None else l.crop(l.getbbox()).width + 1 if l.getbbox() else 3 for l in ls), 8)); x = 0
    for l in ls:
        if l is None: x += 4; continue
        b = l.getbbox()
        if not b: x += 3; continue
        l = l.crop((b[0], 0, b[2], l.height)); out.paste(1, (x, 0), l); x += l.width + 1
    return out
def put(m, xy, mask, colour): m.paste(colour, (round(xy[0]), round(xy[1])), mask)
def tri(d, x, y, way, colour=HOT, n=5):                # (a triangle beside what can be changed: way -1 left, 1 right; y its middle)
    for i in range(n): q = x + (i if way < 0 else -i); h = i; d.rectangle((q, y - h, q, y + h), fill=colour)
def plate(d, x0, y0, x1, y1, colour):                  # (a bar with the buttons' notch)
    if x1 - x0 < 5: return
    a, b = menu.NOTCH; d.rectangle((x0, y0, x1, y1 - b), fill=colour); d.rectangle((x0, y0, x1 - a, y1), fill=colour)
def quick(x): x = max(0, min(1, x)); return 1 - (1 - x) ** 3
# ---- the fighters: portraits and faces
@functools.lru_cache(None)
def fighters():
    b = (NATIVE / "sf3comp-3d/assets/solo/solo_fighters.bin").read_bytes(); n, = struct.unpack_from("<I", b, 8); at, out = 12, {}
    for _ in range(n):
        key = b[at:at + 8].rstrip(b"\0").decode(); w, h = struct.unpack_from("<HH", b, at + 8); pal = np.frombuffer(b, np.uint8, 1024, at + 12).reshape(256, 4).copy(); pal[1:, 3] = 255; pal[0] = 0; dots = np.frombuffer(b, np.uint8, w * h, at + 1036).reshape(h, w); at += 1036 + w * h
        face = np.frombuffer(b, np.uint8, 36 * 27 * 4, at).reshape(27, 36, 4); at += 36 * 27 * 4; out[key] = Image.fromarray(pal[dots], "RGBA"), Image.fromarray(face.copy(), "RGBA")
    assert at == len(b), (at, len(b)); return out
def tones(im, steps):                                  # (a picture in a few tones of ours)
    a = np.asarray(im.convert("RGBA")).astype(float); g = (a[..., :3] @ (.3, .59, .11)) / 255; g = np.clip((g - .06) / .84, 0, 1) ** .8; k = np.clip((g * len(steps)).astype(int), 0, len(steps) - 1); o = np.zeros(a.shape, np.uint8); o[..., :3] = np.array(steps)[k]; o[..., 3] = a[..., 3]; return Image.fromarray(o, "RGBA")
GREYS = [INK, (70, 69, 68), (124, 122, 117), (172, 169, 160), (208, 204, 193), (228, 224, 213)]; ORANGES = [INK, (120, 48, 4), (214, 88, 0), HOT, (255, 170, 104), (255, 226, 200)]
@functools.lru_cache(None)
def look(key, face, kind): im = fighters()[key][face]; return im if kind == "own" else tones(im, GREYS if kind == "grey" else ORANGES)
# ---- the stages. Names and times: the original's own, off its "first stage" screens (seen in pictures 2026-12-28); None: not seen yet
STAGES = {"U.S.A.": [("SUBWAY STATION", "1:31 AM", 1), ("SUBWAY STATION", None, 11)], "JAPAN": [("A ROAD IN KYOTO", "5:51 PM", 7), ("RINDO-KAN DOJO", "6:15 AM", 17), ("CASTLE ROOF", None, 2)], "BRAZIL": [("SANTOS HARBOR", "11:18 AM", 12), ("SANTOS HARBOR", "4:48 PM", 9)],
    "HONG KONG": [("SHOPPING DISTRICT", "7:45 PM", 3), ("SHOPPING DISTRICT", "10:22 PM", 10)], "RUSSIA": [("MOSQUE", "5:15 PM", 5), ("MOSQUE", "12:50 PM", 19)], "ENGLAND": [("MAIN STREET", "11:05 AM", 4)], "CHINA": [("CHINESE RESTAURANT", "2:00 PM", 16)], "FRANCE": [("CLUB METRO", "11:29 PM", 20)], "KENYA": [("SAVANNA", None, 8)], "GERMANY": [("GREEN HOUSE", None, 6)]}
CUT = {8: (156, 0, 458, 128), 2: (92, 0, 442, 148), 1: (42, 0, 382, 148), 11: (42, 0, 382, 148), 20: (345, 0, 575, 98), 17: (250, 0, 575, 138), 12: (82, 0, 440, 152), 9: (82, 0, 440, 152)}
REMADE = {1: ("subway", (23, 242, 591, 482))}          # (World Tour shows a stage made again in 3D as it is now; everywhere else it is the original's, as in the fights: the user, 2026-12-30; show.py's whole_new.png, and which part of it)
@functools.lru_cache(None)
def view(s, w=128, h=54, tour=False):
    if tour: return Image.open(NATIVE / "stages" / REMADE[s][0] / "whole_new.png").convert("RGB").crop(REMADE[s][1]).resize((w, h), Image.LANCZOS)
    m = Image.open(NATIVE / "stages/study/sheet_all.png").convert("RGB"); x, y = s % 3 * 620, s // 3 * 170; a, b, c, e = CUT.get(s, (44, 0, 402, 152)); return m.crop((x + a, y + b, x + c, y + e)).resize((w, h), Image.LANCZOS)
