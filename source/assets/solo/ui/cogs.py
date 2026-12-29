"""The cog for Options, on the game's own dots, the same in all four quarters: hand() at rest, cog() for the few frames in which it turns."""
import math; import numpy as np; from PIL import Image, ImageDraw
A = (1080 / 224) / (1920 / 512); S = 24
def cog(w, h, teeth, body, tip, foot, top, hole, hub=0, slot=0, turned=0, first=0, rnd=0):
    m = Image.new("L", (w * S, h * S)); d = ImageDraw.Draw(m); X = lambda q, t: ((w / 2 + q * A * math.sin(t)) * S, (h / 2 - q * math.cos(t)) * S)
    def disc(q, c): d.ellipse(((w / 2 - q * A) * S, (h / 2 - q) * S, (w / 2 + q * A) * S, (h / 2 + q) * S), fill=c)
    for k in range(teeth):                             # (a tooth: foot and top are half widths in dots of height, not angles, so that the sides are nearly straight)
        t = 2 * math.pi * (k + turned + first) / teeth; c, s = math.cos(t), math.sin(t); P = lambda u, v: ((w / 2 + (u * c + v * s) * A) * S, (h / 2 - (v * c - u * s)) * S)
        d.polygon([P(-foot, body - 1.5), P(-top, tip - rnd), P(-top + rnd, tip), P(top - rnd, tip), P(top, tip - rnd), P(foot, body - 1.5)], fill=255)
    disc(body, 255)
    if slot: disc(slot, 0)
    if hub: disc(hub, 255)
    if hole: disc(hole, 0)
    a = np.asarray(m.resize((w, h), Image.BOX)).astype(int)
    if turned in (0, 1): a = (a + a[::-1] + a[:, ::-1] + a[::-1, ::-1]) // 4
    return Image.fromarray(((a >= 128) * 255).astype("uint8")).convert("1")
def old(turned, w=24, h=18):                                       # (the one in use: 8 teeth, 24 x 18)
    S = 16; m = Image.new("L", (w * S, h * S)); d = ImageDraw.Draw(m); a, b = .34, .2; body, tip, hole = (q * h / 18 for q in (5.9, 9.0, 2.9)); X = lambda q, t: ((w / 2 + q * A * math.sin(t)) * S, (h / 2 - q * math.cos(t)) * S)
    def disc(q, c): d.ellipse(((w / 2 - q * A) * S, (h / 2 - q) * S, (w / 2 + q * A) * S, (h / 2 + q) * S), fill=c)
    for k in range(8): t = math.radians(k * 45 + 45 * turned); d.polygon([X(body - 1, t - a), X(tip, t - b), X(tip, t + b), X(body - 1, t + a)], fill=255)
    disc(body, 255); disc(hole, 0)
    return m.resize((w, h), Image.BOX).point(lambda v: 255 * (v >= 128)).convert("1")
# drawn by hand, a quarter each (the upper left one), mirrored to the other three
HAND = {
"A": """...........###
...........###
....###....###
...#####..####
...###########
....##########
.....#########
.....######...
....######....
#########.....
#########.....""",
"B": """..........####
..........####
...###....####
..######.#####
..############
...###########
....#########.
....######....
###########...
##########....
##########....""",
"C": """...........###
...........###
....###....###
...#####..####
...###########
....######....
.....###......
.....##.......
....###....###
#######...####
#######...####"""}
def hand(k): q = np.array([[c == "#" for c in r] for r in HAND[k].split("\n")]); q = np.hstack((q, q[:, ::-1])); return Image.fromarray((np.vstack((q, q[::-1])) * 255).astype("uint8")).convert("1")
if __name__ == "__main__":
    import sys; o = Image.new("RGB", (3 * 42, 30), (18, 18, 20))
    for i, k in enumerate(HAND): o.paste((238, 234, 224), (i * 42 + 7, 4), hand(k))
    o.resize((o.width * 12, round(o.height * 12 * A)), 0).save(sys.argv[1])
