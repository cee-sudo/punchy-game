"""The first low-poly planet (planet.py's triangles, which follow the coast) in few soft greys, hardly shaded, without any outline.
It comes up out of the places: from each dot the ground unfolds, triangle by triangle, each hinged to the edge of the one before, till all of the globe is covered."""
import math; import numpy as np; from PIL import Image, ImageDraw; import planet
SUN = planet.SUN; WIDTH = 9                            # (degrees the growing edge is wide)
TONES = {"sea": 207, "ice": 170, "sand": 163, "field": 143, "wood": 131, "taiga": 137, "jungle": 120, "rock": 122}; WARM = np.array((1.0, .985, .95))
KINDS = {"wood": (74, 122, 48), "field": (116, 146, 58), "sand": (208, 170, 92), "rock": (136, 104, 66), "jungle": (40, 96, 40), "ice": (232, 236, 240), "taiga": (62, 98, 66)}
def make(here, places):
    P, T, N, C, _ = planet.make(here); C = C / np.linalg.norm(C, axis=1)[:, None]; names = list(KINDS) + ["sea"]
    K = np.array([KINDS[k] for k in KINDS] + [(34, 70, 158)], float); K /= np.linalg.norm(K, axis=1)[:, None]; kind = (C @ K.T).argmax(1); tone = np.array([TONES[names[k]] for k in kind], float)   # (planet.py's ground, told by its colour)
    D = planet.vec(np.array([p[1] for p in places]), np.array([p[2] for p in places])); far = lambda v: np.degrees(np.arccos(np.clip(v @ D.T, -1, 1))).min(1)
    dv = far(P); o = np.argsort(dv[T], 1); T = np.take_along_axis(T, o, 1); c = P[T].mean(1); c /= np.linalg.norm(c, axis=1)[:, None]; return P, T, c, tone, far(c), far
def front(globe, p): return p * (globe[4].max() + WIDTH)    # (how far from the places it has come, p 0 to 1)
def solid(globe, p, v): return globe[5](v) < front(globe, p) - WIDTH * .9
def draw(d, globe, spin, at, wide, tilt, p, lit):
    if p <= 0: return
    P, T, c, tone, dist, _ = globe; b = np.array(((1, 0, 0), (0, math.cos(tilt), -math.sin(tilt)), (0, math.sin(tilt), math.cos(tilt)))); turn = lambda s: b @ np.array(((math.cos(s), 0, math.sin(s)), (0, 1, 0), (-math.sin(s), 0, math.cos(s))))
    M = turn(spin); g = np.clip((front(globe, p) - dist) / WIDTH, 0, 1); g = 1 - (1 - g) ** 2; q = P[T].copy(); hinge = (q[:, 0] + q[:, 1]) / 2
    q[:, 2] = hinge + (q[:, 2] - hinge) * g[:, None]
    q = q @ M.T; x, y = at[0] + q[..., 0] * at[2] * wide, at[1] - q[..., 1] * at[2]; full = P[T] @ M.T; n = np.cross(full[:, 1] - full[:, 0], full[:, 2] - full[:, 0]); n *= np.sign((n * full.mean(1)).sum(1))[:, None]
    l = np.clip(c @ turn(lit).T @ SUN, 0, 1); shade = .86 + .16 * np.round(l * 4) / 4; k = (1 - g) * .5
    for i in sorted(np.nonzero((n[:, 2] > 0) & (g > 0))[0], key=lambda i: -g[i]):
        t = tone[i] * shade[i]; t += (250 - t) * k[i]; d.polygon([(x[i, j], y[i, j]) for j in range(3)], fill=tuple(int(min(255, t * w)) for w in WARM))
def ground(rings):
    m = Image.new("L", (1440, 720)); d = ImageDraw.Draw(m)
    for r in rings: d.polygon([((a + 180) * 4, (90 - b) * 4) for a, b in r], fill=1)
    return np.asarray(m) > 0
# The land fills in low poly (the user) out of the places, triangle by triangle, their edges light as they land; the edges fade behind the front and leave one
# flat grey; then on every beat they come back as a soft wave, fainter, out of the places. mesh.py's net: every dot of land lies in exactly one triangle: no gaps
FLAT, LINE = (146, 144, 138), (133, 131, 125); FRESH, AGAIN = (206, 203, 195), (182, 180, 173); STEP, FADE, NET = 14, 26, []     # (FADE: degrees behind the front until the edges are gone; AGAIN: the edges at their lightest when they come back)
RISE, FALL, SPEED = 10, 56, 1.2                         # (the wave: degrees it comes up over and dies away over, degrees a frame)
def fill(m, globe, land, spin, at, wide, tilt, p, lit, lines, since=None):     # (since: frames since the last beat, None before the first)
    if p <= 0: return m
    if not NET: import mesh, facets; from pathlib import Path; NET.extend(mesh.build(facets.rings(Path(__file__).parent), land, globe[5]))
    n, dryland, dist = NET; yy, xx = np.mgrid[0:m.height, 0:m.width] + .5; x, y = (xx - at[0]) / (at[2] * wide), (at[1] - yy) / at[2]; q = x * x + y * y; on = q < 1; v = np.stack((x[on], y[on], np.sqrt(1 - q[on])), 1)   # (+ .5: the middle of the dot is what counts)
    b = np.array(((1, 0, 0), (0, math.cos(tilt), -math.sin(tilt)), (0, math.sin(tilt), math.cos(tilt)))); g = v @ (b @ np.array(((math.cos(spin), 0, math.sin(spin)), (0, 1, 0), (-math.sin(spin), 0, math.cos(spin)))))
    dry = land[np.clip(((90 - np.degrees(np.arcsin(np.clip(g[:, 1], -1, 1)))) * 4).astype(int), 0, 719), np.clip(((np.degrees(np.arctan2(g[:, 0], g[:, 2])) + 180) % 360 * 4).astype(int), 0, 1439)]
    g = g[dry]; s = np.einsum("tij,pj->pti", n, g); t = s.min(2).argmax(1); s = s[np.arange(len(t)), t]; first = s[:, 0] / s.sum(1); end = dist[dryland].max() + STEP + FADE
    here = first >= 1 - np.clip((p * end - dist[t]) / STEP, 0, 1); k = np.flatnonzero(on)[np.flatnonzero(dry)]; full = np.full(on.shape, -1); full.flat[k[here]] = t[here]; ok = full >= 0; far = np.zeros(on.shape); far.flat[k] = globe[5](g)
    o = np.array(m, float); o[ok] = FLAT; o[ok & np.asarray(lines)] = LINE; inland = ok & dryland[full]; e = np.zeros(on.shape, bool)
    for ax in (0, 1): e |= inland & np.roll(inland, 1, ax) & (np.roll(full, 1, ax) != full)     # (only between two triangles of land: none along the coast)
    if p < 1: new, c = np.clip(1 - (p * end - dist[full[e]] - STEP) / FADE, 0, 1), FRESH
    elif since is None: return Image.fromarray(o.astype("uint8"))
    else: w = since * SPEED - far[e]; new, c = np.where(w < 0, np.clip(1 + w / RISE, 0, 1), np.clip(1 - w / FALL, 0, 1)), AGAIN; new = new * new * (3 - 2 * new)
    o[e] = o[e] * (1 - new[:, None]) + np.array(c) * new[:, None]; return Image.fromarray(o.astype("uint8"))
