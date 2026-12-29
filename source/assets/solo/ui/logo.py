"""Our own logo, three ways: every letter drawn here, none from a font. Heavy strokes, one big round corner a letter, square holes.
Sizes are the game's own dots (a dot is 1.286 times taller than wide).   python logo.py OUT.png : all three to look at"""
import sys; from PIL import Image, ImageDraw, ImageChops
S = 16; PAPER, INK, HOT = (238, 234, 224), (18, 18, 20), (255, 106, 0); A = 1.286
def rr(d, x0, y0, x1, y1, tl=0, tr=0, br=0, bl=0, fill=255):       # (a box; each corner its own radius, in dots of height)
    p = []; import math
    for (cx, cy, sx, sy, r, a) in ((x0, y0, 1, 1, tl, 180), (x1, y0, -1, 1, tr, 270), (x1, y1, -1, -1, br, 0), (x0, y1, 1, -1, bl, 90)):
        rx, ry = r * A, r
        for k in range(17 if r else 1): t = math.radians(a + 90 * k / 16); p.append((cx + sx * rx + rx * math.cos(t), cy + sy * ry + ry * math.sin(t)) if r else (cx, cy))
    d.polygon([(round(x * S), round(y * S)) for x, y in p], fill=fill)
def poly(d, *p, fill=255): d.polygon([(round(x * S), round(y * S)) for x, y in p], fill=fill)
def letter(c, w, h, s, b, r):                                      # (width, height, upright stroke, level stroke, the big corner)
    m = Image.new("L", (round(w * S), round(h * S))); d = ImageDraw.Draw(m); q = max(0, r - b); mid = round((h - b) / 2)
    if c == "T": rr(d, 0, 0, w, b); x = (w - s) // 2; rr(d, x, 0, x + s, h)
    elif c == "H": rr(d, 0, 0, s, h); rr(d, w - s, 0, w, h); rr(d, 0, mid, w, mid + b)
    elif c == "I": rr(d, 0, 0, w, h)
    elif c == "R":
        e = round(h * .62); rr(d, 0, 0, w, e, tr=r); rr(d, s, b, w - s, e - b, tr=q, fill=0); rr(d, 0, 0, s, h)
        t = s * 1.15; poly(d, (s, e - 1), (s + t, e - 1), (w, h), (w - t, h))
    elif c == "D": rr(d, 0, 0, w, h, tr=r, br=r); rr(d, s, b, w - s, h - b, tr=q, br=q, fill=0)
    elif c == "O": rr(d, 0, 0, w, h, tl=r, br=r); rr(d, s, b, w - s, h - b, tl=q, br=q, fill=0)
    elif c == "S": rr(d, 0, 0, w, h, tl=r, br=r); rr(d, s, b, w + 1, mid, tl=q, fill=0); rr(d, -1, mid + b, w - s, h - b, br=q, fill=0)
    elif c == "3": rr(d, 0, 0, w, h, tr=r, br=r); rr(d, -1, b, w - s, mid, tr=q, fill=0); rr(d, -1, mid + b, w - s, h - b, br=q, fill=0); rr(d, -1, mid, s * .55, mid + b, fill=0)
    elif c == "E": rr(d, 0, 0, w, h, tl=r); rr(d, s, b, w + 1, mid, tl=q, fill=0); rr(d, s, mid + b, w + 1, h - b, fill=0); rr(d, w - 2, mid, w + 1, mid + b, fill=0)
    elif c == "L": rr(d, 0, 0, s, h); rr(d, 0, h - b, w, h)
    elif c == "N": rr(d, 0, 0, s, h); rr(d, w - s, 0, w, h); poly(d, (0, 0), (s, 0), (w, h), (w - s, h))
    elif c == "K": rr(d, 0, 0, s, h); t = s * 1.2; poly(d, (w - t, 0), (w, 0), (s + t * .75, h / 2), (w, h), (w - t, h), (s, h * .58), (s, h * .42))
    elif c == "A": rr(d, 0, 0, w, h, tr=r); rr(d, s, b, w - s, mid, tr=q, fill=0); rr(d, s, mid + b, w - s, h + 1, fill=0)
    elif c == "C": rr(d, 0, 0, w, h, tl=r, bl=r); rr(d, s, b, w + 1, h - b, tl=q, bl=q, fill=0)
    elif c == "G": rr(d, 0, 0, w, h, tl=r, br=r); rr(d, s, b, w + 1, mid, tl=q, fill=0); rr(d, s, mid, w - s, h - b, fill=0); rr(d, w - s - 3, mid, w - s, mid + b)
    elif c == "U": rr(d, 0, 0, w, h, br=r); rr(d, s, -1, w - s, h - b, br=q, fill=0)
    elif c == "Y": x = (w - s) // 2; rr(d, 0, 0, s, mid + b, bl=q); rr(d, w - s, 0, w, mid + b, br=q); rr(d, 1, mid, w - 1, mid + b); rr(d, x, mid, x + s, h)
    return m
def line(text, h, s, b, r, wide, gap, space=5):                    # (one word or two, as a mask on the game's dots)
    ls = [None if c == " " else letter(c, wide.get(c, wide["*"]), h, s, b, r) for c in text]; w = sum(space if l is None else l.width // S + gap for l in ls) - gap
    m = Image.new("L", (w * S, h * S)); x = 0
    for l in ls:
        if l is None: x += space
        else: m.paste(255, (x * S, 0), l); x += l.width // S + gap
    return m
def dots(m): return m.resize((m.width // S, m.height // S), Image.BOX).point(lambda v: 255 if v >= 128 else 0).convert("1")
def cut(m, x, w, lean):                                            # (a slash taken out of it, all the way through)
    d = ImageDraw.Draw(m); h = m.height / S; poly(d, (x + lean, -1), (x + lean + w, -1), (x + w, h + 1), (x, h + 1), fill=0); return m
SMALL = {"*": 7, "I": 2, "E": 6, "T": 6, "L": 6, "N": 7}
def small(text, h, gap=2): return dots(line(text, h, 2, 2, 2, SMALL, gap, 4))
BIG = {"*": 18, "I": 7, "R": 22, "D": 20, "K": 21, "E": 16, "S": 19}
def one(ground=PAPER, ink=INK, hot=HOT):                           # 1: one long solid block, SOLO EDITION as its end plate, a slash through it
    m = line("THIRD STRIKE", 24, 7, 5, 8, BIG, 1, 14); w = dots(m); a, b = dots(line("SOLO", 9, 2, 2, 2, {"*": 11, "L": 10}, 2)), small("EDITION", 9); W = w.width + 5 + b.width + 9
    o = Image.new("RGB", (W, 24), ground); o.paste(ink, (0, 0), w); k = Image.new("L", (W * S, 24 * S)); g = 5 * 1 + 18 + 18 + 7 + 22 + 20; poly(ImageDraw.Draw(k), (g + 9, 0), (g + 13, 0), (g + 4, 24), (g, 24)); o.paste(hot, (0, 0), dots(k)); d = ImageDraw.Draw(o); x = w.width + 5; d.rectangle((x, 0, W, 23), fill=hot); o.paste(ground, (x + 5, 2), a); o.paste(ink, (x + 5, 13), b)
    return o
def two(ground=PAPER, ink=INK, hot=HOT):                           # 2: a big 3RD, STRIKE over SOLO EDITION, both exactly as wide
    a = dots(line("3RD", 24, 9, 5, 10, {"*": 22, "R": 25}, 1)); t = {"*": 16, "I": 6, "R": 20, "K": 19, "E": 14}; b = dots(line("STRIKE", 14, 6, 3, 5, t, 1)); c = dots(line("SOLO EDITION", 8, 2, 2, 2, {"*": 8, "L": 7, "E": 7, "I": 2, "T": 6}, 2, 4)); assert c.width == b.width
    W = a.width + 3 + b.width; o = Image.new("RGB", (W, 24), ground); o.paste(ink, (0, 0), a); o.paste(ink, (a.width + 3, 0), b); d = ImageDraw.Draw(o); x = a.width + 3
    o.paste(hot, (x, 16), c); return o
def three(ground=PAPER, ink=INK, hot=HOT):                         # 3: a plate, the letters taken out of it, three bars for III
    m = dots(line("THIRD STRIKE", 16, 5, 3, 6, {"*": 14, "I": 5, "R": 17, "D": 15, "K": 16, "E": 12}, 2, 5)); p, c = small("SOLO", 8), small("EDITION", 8)
    W = m.width + 46 + c.width + 6; o = Image.new("RGB", (W, 24), ground); d = ImageDraw.Draw(o); h = Image.new("L", (W * S, 24 * S)); k = ImageDraw.Draw(h); rr(k, 0, 0, W, 24, tl=9, br=9); o.paste(ink, (0, 0), dots(h)); o.paste(ground, (36, 4), m); o.paste(hot, (36 + m.width + 7, 3), p); o.paste(hot, (36 + m.width + 7, 13), c)
    for i in range(3): k = Image.new("L", (W * S, 24 * S)); poly(ImageDraw.Draw(k), (12 + i * 7, 4), (16 + i * 7, 4), (12 + i * 7, 20), (8 + i * 7, 20)); o.paste(hot, (0, 0), dots(k))
    return o
def stage(ground=PAPER, ink=INK, hot=HOT):                         # World Tour's title, built like the second logo: SELECT YOUR over a big STAGE, both exactly as wide
    b = dots(line("STAGE", 20, 7, 4, 8, {"*": 20, "T": 18, "E": 17, "S": 19, "A": 19}, 1)); a = dots(line("SELECT YOUR", 8, 2, 2, 2, {"*": 8, "L": 7, "E": 7, "T": 6}, 2, 4)); assert a.width == b.width
    o = Image.new("RGB", (max(a.width, b.width), 30), ground); o.paste(hot, (0, 0), a); o.paste(ink, (0, 10), b); return o
if __name__ == "__main__":
    o = Image.new("RGB", (330, 150), PAPER)
    for i, f in enumerate((one, two, three)): l = f(); print(l.size); o.paste(l, (12, 14 + i * 46))
    o.resize((330 * 8, 150 * 8), Image.NEAREST).resize((1238, 723), Image.BOX).save(sys.argv[1])
