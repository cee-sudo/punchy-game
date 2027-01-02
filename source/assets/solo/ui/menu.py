"""The main menu as the user sketched it (2026-12-28), drawn on the game's own 512 x 224 pixels and stretched to 16:9 as the game is.
  python menu.py still OUT.png [frame]   |   python menu.py film OUT.mp4     a mockup only: nothing of the game"""
import tall
import numpy as np
import cogs, logo, facets, unfold; import json, math, random, subprocess, sys; from pathlib import Path; from PIL import Image, ImageDraw, ImageFont
H = Path(__file__).resolve().parent; F = Path.home() / "Documents/native/sf3comp-3d/assets/solo/fonts"
W, Hh, FPS, N = 512, 224, 60, 2400                     # (40 s: the globe once round)
WIDE = (1920 / 512) and (1080 / 224) / (1920 / 512)    # (a pixel is taller than wide: a circle is drawn this much wider)
PAPER, INK, HOT, GRID, BACK, DOTS = (238, 234, 224), (18, 18, 20), (255, 106, 0), (160, 156, 148), (212, 208, 199), (219, 214, 203)
CODEC, HUD = str(F / "MGS1 Codec.ttf"), str(F / "MGS1 HUD.ttf")
def word(text, font, size, zoom=1, tall=1):                    # (a mask: hard pixels)
    f = ImageFont.truetype(font, size); b = f.getbbox(text); m = Image.new("1", (b[2] - b[0] + 2, b[3] - b[1] + 2)); d = ImageDraw.Draw(m); d.fontmode = "1"; d.text((-b[0], -b[1]), text, font=f, fill=1)
    m = m.crop(m.getbbox()); return m.resize((m.width * zoom, m.height * tall), Image.NEAREST)
HOME = CX, CY, R = 470, 200, 92; TILT = math.radians(22)
def turn(lon, lat, spin, at=None):
    CX, CY, R = at or HOME
    a, b = math.radians(lon) + spin, math.radians(lat); x, y, z = math.cos(b) * math.sin(a), math.sin(b), math.cos(b) * math.cos(a)
    y, z = y * math.cos(TILT) - z * math.sin(TILT), y * math.sin(TILT) + z * math.cos(TILT); return CX + x * R * WIDE, CY - y * R, z
RINGS = facets.rings(H); COAST = facets.coast(RINGS)
LINES = [[(lon, lat) for lat in range(-90, 91, 6)] for lon in range(-180, 180, 20)] + [[(lon, lat) for lon in range(-180, 181, 6)] for lat in range(-60, 61, 20)]
MAPS = [("U.S.A.", -74, 41), ("BRAZIL", -46, -24), ("ENGLAND", 0, 51.5), ("KENYA", 37, -1), ("GERMANY", 10, 51), ("JAPAN", 136, 36), ("HONG KONG", 114, 22), ("RUSSIA", 60, 60)]   # (the country, not the map's name: the user)
def spin(f): return math.radians(48 - 360 * -f / N)    # (the ground goes to the right, as from space)
def shows(k, f): x, y, z = turn(MAPS[k][1], MAPS[k][2], spin(f)); return z > .22 and x < 495 and 52 < y < 212
IN, LAST = 34, 190                                     # (frames: line and name arrive; all of it)
def plan():
    r = random.Random(5); out = []; f = 20
    while f < N - LAST:
        ok = [k for k in range(len(MAPS)) if shows(k, f) and shows(k, f + LAST - 15) and (not out or out[-1][0] != k)]
        if ok: out.append((r.choice(ok), f)); f += LAST + r.randrange(200, 480)   # (3 to 8 quiet seconds between two)
        else: f += 12
    return out
CALLS = []                                             # (the user: only the dots on the main menu, no names popping up; plan() made them)
def band(m, d, f):                                     # (the name in blocks, without end)
    d.rectangle((0, 0, W, 31), fill=PAPER); x = -(f * TAPE.width * 2 // N % TAPE.width)
    while x < W: m.paste(TAPE, (x, 0)); x += TAPE.width
    d.rectangle((0, 31, W, 32), fill=INK)
def cog(turned): return cogs.old(turned, 18, 14)              # (Options: the small one; the user likes it better than the larger one drawn by hand)
def rest(i): return 40 if i == 3 else 148              # (how long a bar is at rest; Options is a short box at the very bottom)
def pull(i): return 8 if i == 3 else 24                # (how much further out it goes when chosen)
NOTCH = 3, 2                                           # (a small square out of every bar's bottom right corner, as the user drew it: 3 x 2 dots are square on the screen)
def bar(m, d, i, end, ground=None, text=None, out=0, turned=0):              # (at rest the word is pale, the chosen one is lit)
    y, name, h = (195, cog(turned), 18) if i == 3 else (50 + i * 28, NAMES[i], 18)
    if end > out: c = ground or INK; d.rectangle((-out, y, end - out, y + h - 1 - NOTCH[1]), fill=c); d.rectangle((-out, y, end - out - NOTCH[0], y + h - 1), fill=c); m.paste(text or PAPER, ((end - name.width) // 2 + 1 - out, y + (h - name.height) // 2), name)
def wires(d, s, at, grid, back, coast, hide=None):     # (hide: what the solid ground has already covered)
    CX, CY, R = at
    for front in (False, True):
        for lines, c in ((LINES, grid if front else back), (COAST, coast)):
            if c is None or lines is COAST and not front: continue
            for one in lines:
                p = [turn(a, b, s, at) for a, b in one]; gone = hide(facets.vec(np.array(one, float))) if hide else [False] * len(one)
                for u, v, h, k in zip(p, p[1:], gone, gone[1:]):
                    if (u[2] > 0) == front and (v[2] > 0) == front and not h and not k: d.line((u[0], u[1], v[0], v[1]), fill=c)
    if coast and not hide: d.ellipse((CX - R * WIDE, CY - R, CX + R * WIDE, CY + R), outline=coast, width=2)
    elif coast:
        a = np.radians(np.arange(0, 361, 3)); v = np.stack((np.cos(a), np.sin(a), 0 * a), 1); t, c, e, f = math.cos(TILT), math.sin(TILT), math.cos(s), math.sin(s); M = np.array(((1, 0, 0), (0, t, -c), (0, c, t))) @ np.array(((e, 0, f), (0, 1, 0), (-f, 0, e))); gone = hide(v @ M)
        for i in range(len(a) - 1):
            if not gone[i] and not gone[i + 1]: d.arc((CX - R * WIDE, CY - R, CX + R * WIDE, CY + R), -(i + 1) * 3, -i * 3, fill=coast, width=2)
BEAT = 120                                             # (frames between two pulses: to be the music's beat one day)
LAYOUT, SIZES, REACH, SOFT = "grid", ((3, 2), (2, 2), (2, 1), (1, 1)), 44, (225, 221, 210)     # (a dot's sizes from the globe outwards, in the game's dots; how far they go; their grey: only a hint, the user)
AGAIN = False                                          # (the land's triangles pulsing on every beat once it is filled in: tried, the user wants them to stop with the filling in)
RING = (190, 185, 173)                                 # (the dots in the middle of the pulse's ring: darker, so that the pulse is seen; the user)
def halo(d, at, f=0, spread=1):                        # (the grey print dots belong to the globe: the same round it on the menu and in World Tour, smaller and smaller outwards; a ring of larger ones runs out through them on every beat)
    CX, CY, R = at; beat = f % BEAT / BEAT * (REACH + 26) - 8; n = len(SIZES); spots = []
    if LAYOUT == "rings":
        for k in range(REACH // 8 + 1):
            r = R + 7 + k * 8; m = round(2 * math.pi * r / 8 / 4) * 4
            for i in range(m): t = 2 * math.pi * (i + k % 2 / 2) / m; spots.append((CX + r * WIDE * math.sin(t), CY - r * math.cos(t), k * 8))
    else:
        for b in range(-40, 41):
            for a in range(-45, 46):
                x, y = CX + a * 8 + b % 2 * 4, CY + b * 6; q = math.hypot((x - CX) / WIDE, y - CY) - R - 5
                if q >= 0: spots.append((x, y, q))
    for x, y, q in spots:
        if q > REACH * spread: continue
        k = int(q / (REACH + 1) * n); k = max(0, k - 1) if abs(q - beat) < 7 else k; w, h = SIZES[k]; x, y = round(x - w / 2), round(y - h / 2); n1 = max(0, 1 - abs(q - beat) / 11); n1 = n1 * n1 * (3 - 2 * n1); d.rectangle((x, y, x + w - 1, y + h - 1), fill=tuple(round(a + (b - a) * n1) for a, b in zip(SOFT, RING)))
def page(at, f=0): m = Image.new("RGB", (W, Hh), PAPER); d = ImageDraw.Draw(m); halo(d, at, f); return m, d
def globe(m, d, s, at, solid=0, lit=None):             # (the one globe, on the menu and in World Tour)
    CX, CY, R = at; p = max(0, min(1, solid / LONG)); d.ellipse((CX - R * WIDE, CY - R, CX + R * WIDE, CY + R), fill=PAPER); wires(d, s, at, GRID, BACK, None)
    beat = FROM + PASS + solid; first = -(-(FROM + PASS + LONG) // BEAT) * BEAT; since = beat % BEAT + (0 if beat % BEAT < BEAT - 11 else -BEAT) if AGAIN and beat >= first - 10 else None   # (the land's edges come back in time with the grey dots' rings; they begin to rise 10 frames early)
    if p: lines = Image.new("1", (W, Hh)); wires(ImageDraw.Draw(lines), s, at, 1, None, None); m = unfold.fill(m, EARTH, LAND, s, at, WIDE, TILT, p, s if lit is None else lit, lines, since); d = ImageDraw.Draw(m)
    wires(d, s, at, None, None, INK)
    for k, (_, a, b) in enumerate(MAPS):
        x, y, z = turn(a, b, s, at)
        if z > .05 + .1 * p: d.rectangle((x - 2, y - 1, x + 2, y + 1), fill=INK); d.rectangle((x - 1, y - 1, x + 1, y + 1), fill=HOT)
    return m, d
def frame(f, chosen, before, since):
    s = spin(f); m, d = globe(*page(HOME, f), s, HOME)
    row = 0
    for i, (k, t) in enumerate(CALLS):
        n = f - t
        if not 0 <= n < LAST: continue
        x, y, _ = turn(MAPS[k][1], MAPS[k][2], s); x0, y0, _ = turn(MAPS[k][1], MAPS[k][2], spin(t + LAST // 2)); name = tall.tall(MAPS[k][0])
        ky = max(52 + i % 2 * 24, y0 - 40); kx = min(x0 - (y0 - ky) * WIDE, x0 - 14, CX - WIDE * math.sqrt(max(0, R * R - (CY - ky + 8) ** 2)) - 6 if ky > CY - R - 8 else W); far = kx - name.width - 6
        out = 1 if n < LAST - 12 else (LAST - n) / 12; go = min(1, n / 14) * out
        a = min(1, go / .45); b = max(0, (go - .45) / .55); ex, ey = x + (kx - x) * a, y + (ky - y) * a
        d.line((x, y, ex, ey), fill=HOT, width=2)
        if b: d.rectangle((kx + (far - kx) * b, ky - 1, kx, ky), fill=HOT)
        if n < 24: q = 2 + n / 3; d.rectangle((x - q * WIDE, y - q, x + q * WIDE, y + q), outline=HOT)
        full = max(0, min(1, (n - 12) / 20)) * (out == 1)
        if full: m.paste(INK, (int(far) + 2, int(ky) - 4 - name.height), name.crop((0, 0, max(1, int(name.width * full)), name.height)))
    band(m, d, f)
    # the choices: a bar out of the left edge, the word in its middle; the chosen one gone further left
    for i in range(4):
        k = min(1, since / 7); k = 1 - (1 - k) ** 3; left = k if i == chosen else 1 - k if i == before else 0
        bar(m, d, i, round(rest(i) - pull(i) * left), HOT if BLOCK and i == chosen else INK, INK if BLOCK and i == chosen else tuple(round(p + (q - p) * left) for p, q in zip(PAPER, HOT)), turned=left)
    v = tall.small(VERSION); m.paste(INK, (50, Hh - 17 - v.height), v)
    return m
VERSION = "VER 0.5.10"                                  # (the version this ships as: the user)
SIZE, SMALL, BLOCK = 16, 16, False               # (BLOCK: the other way to show the choice, the whole bar lit)
# Into World Tour: the bars and the band leave, and the same globe, as large, goes to the middle of the same page with a quick spin
# from the angle it has, which dies away into a slow swaying without ever stopping; on the way one pass makes it solid (the user: all of it one move)
TOUR = 816; FROM = 943                                 # (its frames; the menu's frame it begins at: so that a beat falls on PING)
def ease(x): x = max(0, min(1, x)); return x * x * (3 - 2 * x)
GO, SPUN, REST = 24, 136, -50.5                        # (when it sets off, how long the spin takes to die away, the longitude it sways about)
SWAY, PERIOD = 10, 540                                 # (the idle: degrees to each side, frames there and back)
def sway(n): return SWAY * math.sin(2 * math.pi * (n - GO - SPUN) / PERIOD)
def whirl():                                           # (the spin alone, frame by frame: softly up to speed in 14 frames, then a long, even dying away. The idle runs under it from the start and is at its quickest as the spin dies: so it never stands still)
    v = np.array([ease(i / 14) if i < 14 else (1 - (i - 14) / (SPUN - 14)) ** 3 for i in range(SPUN)]); a = 48 + 360 * (FROM + GO) / N - sway(GO); way = (-REST - a) % 360; way += 360 * (way < 180)
    v *= way / v.sum(); return np.radians(a + np.concatenate(((0,), np.cumsum(v)))), v.max()
def tour(n):
    f = FROM + n
    if n < 24: m = frame(f, 0, -1, 99); d = ImageDraw.Draw(m); hit = n // 4 % 2 == 0; bar(m, d, 0, rest(0) - pull(0), HOT if hit else INK, INK if hit else HOT); return m
    go = 1 - (1 - min(1, (n - GO) / 62)) ** 3; go = go * min(1, .25 + (n - GO) / 14); at = (CX + (256 - CX) * go, CY + (112 - CY) * go, R + (SMALLER - R) * go); base = WHIRL[min(SPUN, n - GO)] + math.radians(over(n)); s = base + math.radians(sway(n))
    m, d = page(at, f); m, d = globe(m, d, s, at, n - PASS, base)
    for i in range(4): bar(m, d, i, rest(0) - pull(0) if i == 0 else rest(i), HOT if i == 0 else INK, INK if i == 0 else PAPER, out=round(ease((n - 26 - (3 - i) * 4) / 18) * 170))
    down = round(ease((n - 26) / 26) * 34)             # (the band goes up and out, the version down)
    if down < 33: b = Image.new("RGB", (W, 33)); band(b, ImageDraw.Draw(b), f); m.paste(b, (0, -down)); v = tall.small(VERSION); m.paste(INK, (50, Hh - 17 - v.height + down), v)
    k = min(1, max(0, (n - 62) / 24)); k = 1 - (1 - k) ** 3   # (the title comes in from the left as the globe brakes)
    if k: m.paste(TITLE, (round(12 - (1 - k) * 120), 10))
    now = max(i for i, (c, _) in enumerate(CHOSEN) if c <= n); c, k = CHOSEN[now]; t = n - (c + long(now) - 10 if now else CALL)      # (t: since the place's line set off)
    if now and n - c < 7: k = CHOSEN[now - 1][1]; t = (1 - (n - c) / 7) * 14     # (another one is chosen: the last one's name and line draw back first, quickly)
    x, y, z = turn(MAPS[k][1], MAPS[k][2], s, at)
    if t > 0 and z > 0:
        name = tall.tall(MAPS[k][0]); kx, ky = 152, 76; g = min(1, t / 8); a, b = min(1, g / .5), max(0, (g - .5) / .5); far = kx - name.width - 8
        d.line((x, y, x + (kx - x) * a, y + (ky - y) * a), fill=HOT); q = min(1, max(0, (t - 5) / 9))
        if b: d.rectangle((kx + (far - kx) * b, ky - 1, kx, ky), fill=HOT)
        if q: m.paste(INK, (far + 2, ky - 4 - name.height), name.crop((0, 0, max(1, int(name.width * q)), name.height)))
    q = None                                           # (the ping: blip, blip, quickly, only when the first place shows up; from then on one on every beat)
    for b in BLIPS:
        if 0 <= n - b < 6: q = 3 + (n - b) * 1.6
    if n >= PING + 2 * BEAT and (n - PING) % BEAT < 24 and t > 0: q = 2 + (n - PING) % BEAT / 3
    if q and z > 0:
        d = ImageDraw.Draw(m); d.rectangle((x - q * WIDE, y - q, x + q * WIDE, y + q), outline=HOT)
        if n < CALL: d.rectangle((x - 4, y - 3, x + 4, y + 3), fill=INK); d.rectangle((x - 3, y - 2, x + 3, y + 2), fill=HOT)     # (and the dot itself jumps up)
    return m
SMALLER = 70                                           # (the globe is 92 on the menu)
PING, CALL = 137, 168                                  # (the user: the globe has settled, a little pause, the place goes blip, blip, then its line comes up, then the name)
BLIPS = PING, PING + 8                                 # (blip, blip, fast, a rest, the line a quarter of a beat after the first; the user: "flow matters a lot here")
CHOSEN = (0, 0), (424, 1), (620, 5)                     # (the film's choices: when, which of MAPS. Every later one: the globe turns to it, its line and name come up, no blips; the user)
def there(k): return -(MAPS[k][1] - MAPS[0][1] + REST)  # (the turn that brings a place to where the first one lies)
def way(i): return (there(CHOSEN[i][1]) - there(CHOSEN[i - 1][1]) + 180) % 360 - 180
def quickly(degrees): return round(16 + abs(degrees) * .1)      # (the user, 2026-12-28: "switching from country to country should be faster"; it was 34 + .2)
def long(i): return quickly(way(i))        # (frames the turn takes: the farther the longer)
def over(n): return sum(way(i) * ease((n - CHOSEN[i][0]) / long(i)) for i in range(1, len(CHOSEN)))
PASS, LONG = 40, 100                                 # (when the one pass begins, and how long it takes)
WHIRL, FASTEST = whirl()
def setup():
    global NAMES, TAPE, EARTH, LAND, TITLE; TITLE = logo.stage()
    EARTH = unfold.make(H, MAPS); LAND = unfold.ground(RINGS)
    NAMES = [tall.tall(t) for t in ("WORLD TOUR", "ARCADE", "TRAINING")]
    ls = [l() for l in LOGOS]; TAPE = Image.new("RGB", (sum(l.width + 72 for l in ls), 31), PAPER); d = ImageDraw.Draw(TAPE); x = 12   # (the logos take turns)
    for l in ls: TAPE.paste(l, (x, 3)); x += l.width + 34; d.rectangle((x - 9, 14, x + 13, 15), fill=INK); d.rectangle((x, 11, x + 4, 18), fill=HOT); x += 38
LOGOS = logo.one, logo.two
STEPS = [(0, 0), (240, 1), (480, 2), (720, 3), (1020, 2), (1300, 1), (1600, 0), (1860, 1), (2150, 0)]   # (the first and the last alike: the film loops)
def at(f):
    i = max(n for n, (t, _) in enumerate(STEPS) if t <= f); return frame(f, STEPS[i][1], STEPS[i - 1][1] if i else -1, f - STEPS[i][0] if i else 99)
def raw(f): return (tour(f - N) if f >= N else at(f)).tobytes()
def big(m): return m.resize((W * 8, Hh * 8), Image.NEAREST).resize((1920, 1080), Image.BOX)
if __name__ == "__main__":
    setup(); print([n.size for n in NAMES], TAPE.size, "calls", [(MAPS[k][0], t) for k, t in CALLS])
    if sys.argv[1] == "still": (lambda f: big(tour(f - N) if f >= N else at(f)))(int(sys.argv[3]) if len(sys.argv) > 3 else 80).save(sys.argv[2])
    elif sys.argv[1] == "sheet":
        s = Image.new("RGB", (3 * 650, 3 * 370), "red")
        for i, f in enumerate(map(int, sys.argv[3].split(","))): s.paste(big(tour(f - N) if f >= N else at(f)).resize((640, 360), Image.BOX), (i % 3 * 650, i // 3 * 370))
        s.save(sys.argv[2])
    else:
        from concurrent.futures import ProcessPoolExecutor
        p = subprocess.Popen([(H.parent / "ff.txt").read_text().strip(), "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{Hh}", "-r", str(FPS), "-i", "-", "-vf", "scale=4096:1792:flags=neighbor,scale=1920:1080:flags=area", "-c:v", "libx264", "-preset", "veryfast", "-crf", "14", "-pix_fmt", "yuv420p", "-movflags", "+faststart", sys.argv[2]], stdin=subprocess.PIPE)
        with ProcessPoolExecutor(6, initializer=setup) as pool:
            for b in pool.map(raw, range(N, N + TOUR) if sys.argv[1] == 'tour' else range(N), chunksize=20): p.stdin.write(b)
        p.stdin.close(); print("film", p.wait())
