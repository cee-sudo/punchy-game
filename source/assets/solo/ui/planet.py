"""The low-poly planet: one flat colour a facet, after the globe of the first X-COM. The coast is Natural Earth's (public domain) with
only its big corners kept; every facet is a triangle between such corners, or points strewn over land and sea."""
import json, math; import numpy as np; from scipy.spatial import ConvexHull; from PIL import Image, ImageDraw
def vec(lon, lat): a, b = np.radians(lon), np.radians(lat); return np.stack((np.cos(b) * np.sin(a), np.sin(b), np.cos(b) * np.cos(a)), -1)
def thin(p, t):                                        # (Douglas-Peucker: the corners that matter)
    if len(p) < 3: return p
    a, b = p[0], p[-1]; n = b - a; l = np.hypot(*n); q = np.abs(n[0] * (p[:, 1] - a[1]) - n[1] * (p[:, 0] - a[0])) / l if l > 1e-9 else np.hypot(*(p - a).T); i = int(q.argmax())
    return np.vstack((thin(p[:i + 1], t)[:-1], thin(p[i:], t))) if q[i] > t else np.array((a, b))
def make(here):
    w, h = 1440, 720; m = Image.new("L", (w, h)); d = ImageDraw.Draw(m); pts = []; r = np.random.default_rng(4)
    for g in json.loads((here / "land.json").read_text())["features"]:
        c = g["geometry"]
        for poly in ([c["coordinates"]] if c["type"] == "Polygon" else c["coordinates"]):
            p = np.array([q[:2] for q in poly[0]], float); k = math.cos(math.radians(p[:, 1].mean())); size = abs(np.dot(p[:-1, 0], p[1:, 1]) - np.dot(p[1:, 0], p[:-1, 1])) / 2 * k
            if size < (60 if p[:, 1].mean() > 64 else 14): continue                      # (small islands go)
            i = len(p) // 2; t = np.vstack((thin(p[:i + 1], 1.7)[:-1], thin(p[i:], 1.7))); d.polygon([((a + 180) * 4, (90 - b) * 4) for a, b in t], fill=255)
            for u, v in zip(t, t[1:]):                 # (long sides get points between, so that the facets keep to the coast)
                n = max(1, int(np.hypot((v - u)[0] * math.cos(math.radians(u[1])), (v - u)[1]) // 6)); pts += [u + (v - u) * j / n for j in range(n)]
    land = np.asarray(m) > 127
    def dry(lon, lat): return land[np.clip(((90 - np.asarray(lat)) * 4).astype(int), 0, h - 1), np.clip(((np.asarray(lon) + 180) % 360 * 4).astype(int), 0, w - 1)]
    coast = vec(*np.array(pts).T); keep = []
    for v in coast:
        if all(np.dot(v, u) < math.cos(math.radians(1.3)) for u in keep): keep.append(v)
    n = 1500; i = np.arange(n) + .5; y = 1 - 2 * i / n; a = i * math.pi * (3 - math.sqrt(5)); q = np.sqrt(1 - y * y); more = np.stack((q * np.sin(a), y, q * np.cos(a)), -1) + r.normal(0, .018, (n, 3)); more /= np.linalg.norm(more, axis=1)[:, None]
    for v in more:
        lat, lon = math.degrees(math.asin(v[1])), math.degrees(math.atan2(v[0], v[2])); near = 5.2 if dry(lon, lat) else 9.5
        if all(np.dot(v, u) < math.cos(math.radians(near)) for u in keep): keep.append(v)
    P = np.array(keep); T = ConvexHull(P).simplices; c = P[T].mean(1); N = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]); N /= np.linalg.norm(N, axis=1)[:, None]; N *= np.sign((N * c).sum(1))[:, None]
    lat, lon = np.degrees(np.arcsin(c[:, 1] / np.linalg.norm(c, axis=1))), np.degrees(np.arctan2(c[:, 0], c[:, 2])); d3 = dry(lon, lat); f = r.random(len(T))
    def box(*b): return np.any([(lon > x0) & (lon < x1) & (lat > y0) & (lat < y1) for x0, x1, y0, y1 in b], 0)
    C = np.zeros((len(T), 3)); wood, field, sand, rock, jungle, ice, taiga = (74, 122, 48), (116, 146, 58), (208, 170, 92), (136, 104, 66), (40, 96, 40), (232, 236, 240), (62, 98, 66)
    C[:] = np.where((f < .55)[:, None], wood, field); C[(lat > 52) | (lat < -52)] = taiga
    C[box((-80, -44, -16, 8), (8, 32, -8, 7), (92, 155, -10, 22), (-94, -76, 8, 18))] = jungle
    C[box((-18, 36, 15, 33), (34, 62, 13, 34), (50, 78, 26, 44), (78, 110, 38, 46), (114, 144, -31, -18), (12, 26, -30, -17), (-118, -102, 24, 38))] = sand
    C[box((-126, -106, 38, 58), (-80, -67, -40, -5), (74, 102, 28, 38), (6, 16, 44, 48), (36, 48, 5, 14))] = rock
    C[(lat > 72) | (lat < -62) | ((lon > -58) & (lon < -18) & (lat > 60) & ~((lon > -26) & (lat < 68)))] = ice
    rough = .8 + .36 * r.random(len(T)); C *= rough[:, None]; sea = np.array((34, 70, 158)) * (.9 + .16 * r.random(len(T)))[:, None]; C = np.where(d3[:, None], C, sea)
    N = np.where(d3[:, None], N + r.normal(0, .1, N.shape), N); N /= np.linalg.norm(N, axis=1)[:, None]
    return P, T, N, C, (90 - lat) / 158 + r.uniform(-.035, .035, len(T))
SUN = np.array((-.55, .5, .67)); SUN /= np.linalg.norm(SUN)
def draw(d, planet, spin, at, wide, tilt, t, long, hot, pale):     # (t: frames since the pass began; each facet comes on its own: its edge, a flash, its colour)
    if t <= 0: return
    P, T, N, C, order = planet; a = np.array(((math.cos(spin), 0, math.sin(spin)), (0, 1, 0), (-math.sin(spin), 0, math.cos(spin)))); b = np.array(((1, 0, 0), (0, math.cos(tilt), -math.sin(tilt)), (0, math.sin(tilt), math.cos(tilt)))); M = b @ a
    p, n = P @ M.T, N @ M.T; x, y = at[0] + p[:, 0] * at[2] * wide, at[1] - p[:, 1] * at[2]; q = p[T]; flat = np.cross(q[:, 1] - q[:, 0], q[:, 2] - q[:, 0]); flat *= np.sign((flat * q.mean(1)).sum(1))[:, None]
    lit = np.clip(n @ SUN, 0, 1) + .2; age = t - np.clip(order, 0, 1) * long
    for i in np.nonzero((flat[:, 2] > 0) & (age > 0))[0]:
        e = [(x[k], y[k]) for k in T[i]]; g = age[i]
        if g < 7: d.polygon(e, outline=hot); continue
        c = C[i] * lit[i]; k = max(0, 1 - (g - 7) / 14); d.polygon(e, fill=tuple(int(min(255, u + (v - u) * k)) for u, v in zip(c, pale)))
