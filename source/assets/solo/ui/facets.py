"""The menu's own globe made solid: its coast and its turning stay, only large even facets of grey come into it. Nothing but greys."""
import json, math; import numpy as np; from scipy.spatial import ConvexHull; from PIL import Image, ImageDraw
from planet import thin
from planet import vec as _vec
def vec(p): return _vec(p[:, 0], p[:, 1])
def rings(here):                                       # (the coast for the menu and World Tour alike: small islands, the Arctic's ones and small wiggles left out)
    out = []
    for g in json.loads((here / "land.json").read_text())["features"]:
        c = g["geometry"]
        for poly in ([c["coordinates"]] if c["type"] == "Polygon" else c["coordinates"]):
            p = np.array([q[:2] for q in poly[0]], float); k = math.cos(math.radians(p[:, 1].mean())); size = abs(np.dot(p[:-1, 0], p[1:, 1]) - np.dot(p[1:, 0], p[:-1, 1])) / 2 * k
            if size > (60 if p[:, 1].mean() > 64 else 14): i = len(p) // 2; out.append(np.vstack((thin(p[:i + 1], 1.7)[:-1], thin(p[i:], 1.7))))
    return out
def coast(rs):                                         # (as lines, without the map's own edges; long ones in short steps so that they bend with the ball)
    out = []
    for r in rs:
        for a, b in zip(r, r[1:]):
            if max(abs(a[0]), abs(b[0])) > 179.5 and abs(a[0] - b[0]) < .5 or min(a[1], b[1]) < -85: continue
            n = max(1, int(np.hypot(*(b - a)) // 5)); out.append([tuple(a + (b - a) * i / n) for i in range(n + 1)])
    return out
def make(rs, freq=4):
    m = Image.new("L", (1440, 720)); d = ImageDraw.Draw(m)
    for r in rs: d.polygon([((a + 180) * 4, (90 - b) * 4) for a, b in r], fill=1)
    g = (1 + 5 ** .5) / 2; V = np.array([(0, a, b * g) for a in (1, -1) for b in (1, -1)] + [(a, b * g, 0) for a in (1, -1) for b in (1, -1)] + [(b * g, 0, a) for a in (1, -1) for b in (1, -1)]); V /= np.linalg.norm(V[0]); N = []
    for t in ConvexHull(V).simplices:                  # (an icosahedron, each side in freq x freq)
        A, B, C = V[t]; q = lambda i, j: (lambda v: v / np.linalg.norm(v))(A * (freq - i - j) + B * i + C * j)
        for i in range(freq):
            for j in range(freq - i):
                for tri in ([(i, j), (i + 1, j), (i, j + 1)], [(i + 1, j), (i + 1, j + 1), (i, j + 1)]):
                    if sum(tri[1]) > freq: continue
                    a, b, c = (q(*k) for k in tri); n = np.cross(b - a, c - a); n /= np.linalg.norm(n); w = n @ a; N.append((n * np.sign(w), abs(w)))
    return np.asarray(m) > 0, np.array([n for n, _ in N]), np.array([w for _, w in N])
SUN = np.array((-.6, .52, .6)); SUN /= np.linalg.norm(SUN)
STEPS = 8; SEA, LAND = (np.linspace(a, b, STEPS) for a, b in (((190, 187, 179), (232, 228, 219)), ((66, 65, 65), (158, 156, 151))))
def draw(m, globe, spin, at, wide, tilt, t, long, hot, lit=None):  # (t: frames since the one pass began. It goes from the light side to the dark one, each facet lit for a moment, then grey)
    if t <= 0: return m
    land, N, w = globe; cx, cy, r = at; yy, xx = np.mgrid[0:m.height, 0:m.width]; x, y = (xx - cx) / (r * wide), (cy - yy) / r; q = x * x + y * y; on = q < 1; x, y = x[on], y[on]; z = np.sqrt(1 - q[on])
    a = np.array(((math.cos(spin), 0, math.sin(spin)), (0, 1, 0), (-math.sin(spin), 0, math.cos(spin)))); b = np.array(((1, 0, 0), (0, math.cos(tilt), -math.sin(tilt)), (0, math.sin(tilt), math.cos(tilt)))); M = b @ a
    v = np.stack((x, y, z), 1); n = N @ M.T; face = (v @ n.T / w).argmax(1); g = v @ M; lat, lon = np.degrees(np.arcsin(np.clip(g[:, 1], -1, 1))), np.degrees(np.arctan2(g[:, 0], g[:, 2]))
    c0, s0 = math.cos(spin if lit is None else lit), math.sin(spin if lit is None else lit); L = N @ (b @ np.array(((c0, 0, s0), (0, 1, 0), (-s0, 0, c0)))).T   # (lit: the light goes along with small swaying, so that no facet flickers)
    dry = land[np.clip(((90 - lat) * 4).astype(int), 0, 719), np.clip(((lon + 180) % 360 * 4).astype(int), 0, 1439)]
    tone = np.clip(((L @ SUN + .25) / 1.25 * STEPS).astype(int), 0, STEPS - 1)[face]; c = np.where(dry[:, None], LAND[tone], SEA[tone])
    way = (1.05 - (n[:, 0] * -.64 + n[:, 1] * .77)) / 2.1; age = (t - way * long)[face]; c[age < 11] = hot; s = age > 0
    p = np.array(m); k = p[on]; k[s] = c[s].astype("uint8"); p[on] = k; return Image.fromarray(p)
