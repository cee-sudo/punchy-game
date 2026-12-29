"""The sparring bag: a 3D model hung in a small physics simulation, drawn as wire like the globe.
  simulate(): real falling, a loose chain that pulls tight, straps that only pull, a rigid body, a filling that shifts. Worked out once and kept in heavybag.npz (delete it after a change here).
  World: dots, y down, z towards us; x 0 on the bag's axis. Frames count from the button press."""
import math, hashlib
from pathlib import Path
import numpy as np
HERE = Path(__file__).resolve().parent
H, R = 112, 24.5                                       # (the bag's height and half width: a real heavy bag is about twice as high as wide)
TOP, STRAP, MID = 60, 27, .54                          # (its top when it hangs still; the ring above it; where its weight lies)
ANCHOR = np.array((0., -32, 0)); CHAIN = TOP - STRAP + 32 - 1; START, FRAMES = 38, 1100
G = .428                                               # (chosen so that it swings there and back in one beat, 120 frames, by itself)
RIM = [np.array((R * .86 * math.cos(a), -MID * H, R * .86 * math.sin(a))) for a in (math.pi / 4 + i * math.pi / 2 for i in range(4))]
LEAN, KEPT = .045, 2.0                                 # (it drops leaning a little, so the sway comes from the fall itself; it dies down to this many dots at its middle and stays there. Before, a push on the beat started it from a standstill: "like its being blown by the wind", the user)
LINKS = 11
def turnby(M, w, dt):
    a = np.linalg.norm(w) * dt
    if a < 1e-12: return M
    k = w / np.linalg.norm(w); K = np.array(((0, -k[2], k[1]), (k[2], 0, -k[0]), (-k[1], k[0], 0))); return (np.eye(3) + math.sin(a) * K + (1 - math.cos(a)) * K @ K) @ M
def cross(a, b): return np.array((a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]))
def simulate(sub=50):                                  # (the user: the first one, with a spin, a swing towards us and a shifting filling, was "too complicated": heavybag-busy.py. Now: straight down, one bounce, a sway from side to side)
    It, Ia = (3 * R * R + H * H) / 12, R * R / 2; dt = 1 / sub; mh = .04; rest = np.linalg.norm(RIM[0] - np.array((0, -MID * H - STRAP, 0)))
    M = turnby(turnby(np.eye(3), np.array((0, 1., 0)), .3), np.array((0, 0, 1.)), LEAN); hub = np.array((-CHAIN * LEAN, TOP - STRAP - 262, 0)); x = hub + M @ np.array((0, STRAP + MID * H, 0)); v = np.array((0., 2.6, 0)); vh = v.copy(); w = np.zeros(3)
    e = de = 0.; b = np.zeros(2); db = np.zeros(2); psi, last = 0., None; caught = False; nodes = np.linspace(ANCHOR, hub, LINKS + 1); old = nodes - v; out = []; taut = None
    for n in range(FRAMES):
        if n >= START:
            pull = 0.; va = v.copy(); wa = w.copy(); on = min(1, max(0, (n - 74) / 50)); s = 2 * math.pi * n / 120
            for _ in range(sub):
                swing2 = x[0] ** 2 + (v[0] / .0524) ** 2; keep = (1 - KEPT ** 2 / max(swing2, 1e-6)) if taut is not None else 0; F = np.array((0, G, 0)) - .022 * v * (max(keep, -4), .15, 1); Fh = np.array((0, G * mh, 0)); T = np.zeros(3)
                for r in RIM:                          # (the straps: they can pull, not push)
                    r = M @ r; d = x + r - hub; l = math.sqrt(d @ d); u = d / l
                    if l > rest: f = u * max(0, 1.6 * (l - rest) + .25 * ((v + cross(w, r) - vh) @ u)); F = F - f; Fh = Fh + f; T = T - cross(r, f)
                d = hub - ANCHOR; l = math.sqrt(d @ d); u = d / l; caught = caught or d[1] > 0
                if caught and l > CHAIN:               # (the chain on its spring mount)
                    f = max(0, .5 * (l - CHAIN) + 1.25 * (vh @ u)); Fh = Fh - f * u; pull += f * dt
                    if taut is None: taut = n
                ax = M[:, 1]; spin = w @ ax; T = T - ax * (Ia * spin * .02 + Ia * .00095 * psi ) - (w - ax * spin) * It * .07
                v = v + F * dt; vh = vh + Fh / mh * dt; spinT = T @ ax; w = w + (ax * spinT / Ia + (T - ax * spinT) / It) * dt; x = x + v * dt; hub = hub + vh * dt; M = turnby(M, w, dt); psi += (w @ M[:, 1]) * dt
            q, _ = np.linalg.qr(M); M = q * np.sign(np.sum(q * M, 0))
            # the filling: it is thrown down when the chain pulls tight, and sideways when the bag is swung
            low = (v - va) + cross(w - wa, M @ np.array((0, .4 * H, 0))); side = M.T @ low; goal = 0.; tb = np.zeros(2)      # (not used now)
            for _ in range(4): de += (.16 * (goal - e) - .24 * de) / 4; e += de / 4; db += (.12 * (tb - b) - .22 * db) / 4; b = b + db / 4
        # the chain: loose links that only cannot stretch
        for _ in range(3):
            new = nodes + (nodes - old) * .985 + np.array((0, G / 9, 0)); old, nodes = nodes, new
            for _ in range(14):
                nodes[0], nodes[-1] = ANCHOR, hub; d = nodes[1:] - nodes[:-1]; l = np.maximum(1e-6, np.sqrt((d * d).sum(1))); full = max(CHAIN, np.linalg.norm(hub - ANCHOR)) / LINKS
                for k in list(range(0, LINKS, 2)) + list(range(1, LINKS, 2)):
                    p = nodes[k + 1] - nodes[k]; q = math.sqrt(p @ p) + 1e-9; p = p * (1 - full / q) / 2; nodes[k] += p; nodes[k + 1] -= p
            nodes[0], nodes[-1] = ANCHOR, hub
        out.append(np.concatenate((x, M.ravel(), hub, (e,), b, nodes.ravel())))
    return np.array(out), taut
def load():
    key = hashlib.md5(Path(__file__).read_text(encoding="utf8").split("# ---- drawing")[0].encode()).hexdigest(); f = HERE / "heavybag.npz"
    if f.exists():
        z = np.load(f)
        if str(z["key"]) == key: return z["a"], int(z["taut"])
    a, taut = simulate(); np.savez(f, a=a, taut=taut, key=key); return a, taut
# ---- drawing
from PIL import Image, ImageDraw
from parts import INK, PAPER, HOT, GREY, menu, WIDE
SOFT, BACK, GRID = menu.SOFT, menu.BACK, menu.GRID; BEAT = menu.BEAT
CX, EYE, FAR = 424, -14, 380                           # (where it hangs; the camera: just above the bag's top, this far away)
def cam(p): k = FAR / (FAR - p[..., 2]); return np.stack((CX + p[..., 0] * k * WIDE, EYE + (p[..., 1] - EYE) * k), -1)
SHAPE = ((0, .86), (.012, .94), (.035, 1), (.3, 1.01), (.62, 1.035), (.86, 1), (.92, .95), (.965, .84), (1, .62))      # (its outline: a rounded shoulder, a little fuller below where the filling sits, a rounded foot)
def girth(v): return np.interp(v, *zip(*SHAPE))
def draw(m, n, f, state, taut):
    s = state[min(n, len(state) - 1)]; x, M, hub, e, b, nodes = s[:3], s[3:12].reshape(3, 3), s[12:15], s[15], s[16:18], s[18:].reshape(-1, 3)
    long = 1 + e
    def at(v, a, r=1.):                                # (a place on the leather: v from the top down, a round it)
        v, a = np.broadcast_arrays(np.asarray(v, float), np.asarray(a, float)); g = R * r * girth(v) * (1 - .5 * e + max(0, e) * 1.6 * (v - .35)); c = (v - .15) ** 2 * (v > .15) * 1.4
        p = np.stack((g * np.cos(a) + b[0] * c, (v * long - MID) * H, g * np.sin(a) + b[1] * c), -1); return p @ M.T + x
    def front(v, a):                                   # (does the leather face us there?)
        v, a = np.broadcast_arrays(np.asarray(v, float), np.asarray(a, float)); slope = (girth(np.minimum(1, v + .01)) - girth(np.maximum(0, v - .01))) * R / (.02 * H); k = np.stack((np.cos(a), -slope, np.sin(a)), -1) @ M.T; return ((np.array((0, EYE, FAR)) - at(v, a)) * k).sum(-1) > 0
    vs = np.linspace(0, 1, 41); rs = np.linspace(0, 2 * math.pi, 49); allp = cam(at(vs[:, None], rs[None, :])).reshape(-1, 2); ring3 = cam(hub[None])[0]
    pts = [tuple(p) for p in allp]; body = Image.new("1", m.size); ImageDraw.Draw(body).polygon(hull(pts), fill=1); d = ImageDraw.Draw(m)
    cn = cam(nodes); spread = 1 - (1 - min(1, max(0, (n - taut) / 34))) ** 3
    if n > taut: aura(d, f, hull(pts + [tuple(ring3)]), cn, spread)
    def ribbon(i, col, d):                             # (a strap: webbing from the ring to the rim, hanging in a curve when it is loose)
        a = math.pi / 4 + i * math.pi / 2; A, B = at(0, a - .13), at(0, a + .13); mid = (A + B) / 2; l = np.linalg.norm(mid - hub); full = math.hypot(R * .86, STRAP); sag = math.sqrt(max(0, full * full - l * l)) * .45; t = np.linspace(0, 1, 9)[:, None]
        drop = 4 * t * (1 - t) * np.array((0, sag, 0)); L = cam(hub + (A - hub) * t + drop); Rr = cam(hub + (B - hub) * t + drop); q = [tuple(p) for p in L] + [tuple(p) for p in Rr[::-1]]; d.polygon(q, fill=col, outline=col)
    near = [(M @ np.array((math.cos(math.pi / 4 + i * math.pi / 2), 0, math.sin(math.pi / 4 + i * math.pi / 2))))[2] > 0 for i in range(4)]
    for i in range(4):
        if not near[i]: ribbon(i, (150, 147, 140), d)
    p = Image.new("RGB", m.size, PAPER); q = ImageDraw.Draw(p)
    def wire(v, a, side, col):
        P = cam(at(v, a)); F = front(v, a)
        for i in range(len(P) - 1):
            if bool(F[i] and F[i + 1]) == side: q.line((*P[i], *P[i + 1]), fill=col)
    def patch(v0, v1, a0, a1, col, k=24):              # (a piece of the leather in one flat colour, only where it faces us)
        aa = np.linspace(a0, a1, k + 1); P0, P1 = cam(at(v0, aa)), cam(at(v1, aa)); F = front((v0 + v1) / 2, (aa[1:] + aa[:-1]) / 2)
        for i in range(k):
            if F[i]: q.polygon([tuple(P0[i]), tuple(P0[i + 1]), tuple(P1[i + 1]), tuple(P1[i])], fill=col, outline=col)
    rings = (.2, .29, .38, .47, .56, .65, .74); spokes = [i * math.pi / 8 for i in range(16)]; down = np.linspace(0, 1, 31)
    for v in rings + (.93, 1): wire(v, rs, False, BACK)
    for a in spokes: wire(down, a, False, BACK)
    patch(.47, .56, 0, 2 * math.pi, SOFT, 48)          # (tape round the middle)
    for a in spokes: wire(down, a, True, GRID)
    for v in rings + (.93,): wire(v, rs, True, GRID)
    for i in range(4): a = math.pi / 4 + i * math.pi / 2; patch(0, .27, a - .13, a + .13, INK, 3)      # (the straps are sewn on down the side: one sees it turn)
    patch(.075, .125, 0, 2 * math.pi, INK, 48); patch(.83, .88, 0, 2 * math.pi, INK, 48)
    lid = [tuple(t) for t in cam(at(0, rs))]; q.line(lid, fill=INK)
    E = np.asarray(body); inner = E.copy()
    for ax, by in ((0, 1), (0, -1), (1, 1), (1, -1), (1, 2), (1, -2)): inner &= np.roll(E, by, ax)
    p.paste(INK, (0, 0), Image.fromarray(E & ~inner)); m.paste(p, (0, 0), body); d = ImageDraw.Draw(m)
    for i in range(4):
        if near[i]: ribbon(i, INK, d)
    for i in range(LINKS):                             # (the chain: a link flat to us, a link on its edge)
        A, B = cn[i], cn[i + 1]
        if max(A[1], B[1]) < -6: continue
        u = B - A; l = np.hypot(*u) + 1e-6; u = u / l; o = np.array((-u[1], u[0])) * (2.1, 1.7)
        if i % 2: d.line((*(A - u), *(B + u)), fill=INK, width=2 if abs(u[1]) > .7 else 1)
        else: d.line([tuple(A - u), tuple(A + u * 1.2 + o), tuple(B - u * 1.2 + o), tuple(B + u), tuple(B - u * 1.2 - o), tuple(A + u * 1.2 - o), tuple(A - u)], fill=INK)
    X, Y = ring3; d.ellipse((X - 4, Y - 3, X + 4, Y + 3), fill=INK); d.ellipse((X - 1, Y - 1, X + 1, Y + 1), fill=PAPER)
def hull(ps):                                          # (the smallest rounded-out shape holding all the points)
    ps = sorted(set(ps)); out = []
    for run in (ps, ps[::-1]):
        h = []
        for q in run:
            while len(h) > 1 and (h[-1][0] - h[-2][0]) * (q[1] - h[-2][1]) - (h[-1][1] - h[-2][1]) * (q[0] - h[-2][0]) <= 0: h.pop()
            h.append(q)
        out += h[:-1]
    return out
def aura(d, f, shape, chain, spread=1):                # (the globe's grey dots, measured from the bag's outline anew in every frame)
    N = len(menu.SIZES); beat = f % BEAT / BEAT * (menu.REACH + 26) - 8; xy = np.array([(CX + a * 8 + b % 2 * 4, 108 + b * 6) for b in range(-28, 29) for a in range(-26, 27)], float); xy = xy[(xy[:, 0] > 280) & (xy[:, 1] > -4)]
    P = xy / (WIDE, 1); Q = np.array(shape) / (WIDE, 1); best = np.full(len(P), 1e9); inside = np.ones(len(P), bool)
    def far(p, q): v = q - p; k = np.clip(((P - p) @ v) / max(1e-9, v @ v), 0, 1); return np.hypot(*(P - p - k[:, None] * v).T)
    for p, q in zip(Q, np.roll(Q, -1, 0)): best = np.minimum(best, far(p, q)); inside &= (q[0] - p[0]) * (P[:, 1] - p[1]) - (q[1] - p[1]) * (P[:, 0] - p[0]) >= 0
    clear = np.min([far(a / (WIDE, 1), b / (WIDE, 1)) for a, b in zip(chain, chain[1:])], 0)
    for (x, y), q, c in zip(xy, np.where(inside, -1, best) - 5, clear):
        if not 0 <= q <= menu.REACH * spread or c < 5: continue
        k = int(q / (menu.REACH + 1) * N); k = max(0, k - 1) if abs(q - beat) < 7 else k
        if q < 2.5: k = max(k, 3 if q < 1.2 else 2)    # (right at the outline a dot grows in, small first)
        w, h = menu.SIZES[k]; x, y = round(x - w / 2), round(y - h / 2); g = max(0, 1 - abs(q - beat) / 11); g = g * g * (3 - 2 * g); d.rectangle((x, y, x + w - 1, y + h - 1), fill=tuple(round(a + (b - a) * g) for a, b in zip(SOFT, menu.RING)))
if __name__ == "__main__":
    a, taut = load(); print("taut at", taut); up = a[:, 12:15]
    foot = np.array([s[:3] + s[3:12].reshape(3, 3) @ (0, .46 * H, 0) for s in a])
    for n in list(range(40, 130, 5)) + list(range(140, 1100, 80)): print(n, "ring y %.1f" % up[n][1], "foot %.1f %.1f %.1f" % tuple(foot[n]), "stretch %.3f" % a[n][15], "bend %.1f %.1f" % tuple(a[n][16:18]))
