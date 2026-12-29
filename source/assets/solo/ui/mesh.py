"""The land's low-poly net, after real geography (the user: "more sense ... realistic"): corners on the coast itself, edges along the great mountain
ranges, large even triangles over the plains between. The sea has triangles as well, never drawn, so that every direction lies in exactly one."""
import numpy as np; from scipy.spatial import ConvexHull; from planet import vec
RANGES = {"Rockies": [(-150, 63), (-135, 60), (-124, 53), (-114, 46), (-107, 38), (-104, 29), (-99, 20)], "Appalachians": [(-85, 34), (-78, 40), (-70, 45)], "Andes": [(-75, 6), (-78, -3), (-75, -12), (-68, -19), (-69, -29), (-71, -39), (-72, -48)],
    "Brazil": [(-43, -18), (-46, -9)], "Guiana": [(-62, 4)], "Greenland": [(-40, 76), (-42, 68)], "Atlas": [(-5, 32), (5, 35)], "Sahara": [(6, 23), (18, 20)], "Rift": [(38, 13), (37, 3), (31, -5), (34, -14), (29, -28)], "Scandes": [(9, 61), (17, 67)],
    "Alps": [(8, 46), (22, 46)], "Caucasus": [(44, 42)], "Zagros": [(47, 34), (56, 29)], "Urals": [(61, 66), (58, 56)], "Himalaya": [(71, 36), (80, 31), (90, 28), (99, 28)], "Tien Shan": [(78, 42), (90, 48), (102, 51), (115, 54), (128, 58), (136, 66), (150, 66)],
    "Deccan": [(76, 15)], "Australia": [(146, -20), (149, -32), (133, -24), (120, -24)]}      # (longitude, latitude: about, from the map)
COASTS, PLAINS, SEAS, SURE = 9, 12.5, 17, 5            # (degrees between two corners: along a coast, inland, at sea; the least between any two)
def build(rings, land, places):
    pts = []; gap = lambda v, q: np.degrees(np.arccos(np.clip(np.asarray(q) @ v, -1, 1))).min() if len(q) else 999
    def add(lon, lat, least):
        v = vec(np.array([lon]), np.array([lat]))[0]
        if gap(v, pts) >= least: pts.append(v)
    for r in rings:                                    # (the coast's sharpest corners first, then the rest where there is room)
        r = np.asarray(r)[:-1]; a, b = np.roll(r, 1, 0) - r, np.roll(r, -1, 0) - r; turn = np.abs(np.pi - np.arccos(np.clip((a * b).sum(1) / (np.hypot(*a.T) * np.hypot(*b.T) + 1e-9), -1, 1)))
        for i in np.argsort(-turn): add(*r[i], COASTS * .7)
        for p, q in zip(r, np.roll(r, -1, 0)):         # (a long straight coast gets corners between)
            for t in np.linspace(0, 1, 9)[1:-1]: add(*(p + (q - p) * t), COASTS)
    for line in RANGES.values():
        for p in line: add(*p, SURE)
    lon, lat = np.meshgrid(np.arange(-179, 180, 2.), np.arange(-89, 90, 2.)); keep = np.random.default_rng(1).random(lon.shape) < np.cos(np.radians(lat)); lon, lat = lon[keep], lat[keep]; dry = land[((90 - lat) * 4).astype(int), ((lon + 180) * 4).astype(int)]; V = vec(lon, lat)
    for some, room in ((dry, PLAINS), (~dry, SEAS)):   # (always the spot farthest from every corner so far: even triangles)
        C = V[some]; far = np.degrees(np.arccos(np.clip(C @ np.array(pts).T, -1, 1))).min(1)
        while far.max() > room * .72: v = C[far.argmax()]; pts.append(v); far = np.minimum(far, np.degrees(np.arccos(np.clip(C @ v, -1, 1))))
    P = np.array(pts); T = ConvexHull(P).simplices; T = np.take_along_axis(T, np.argsort(places(P)[T], 1), 1); r = np.random.default_rng(2).dirichlet((1, 1, 1), 40)
    q = np.einsum("kc,tcj->tkj", r, P[T]); q /= np.linalg.norm(q, axis=2)[..., None]; la, lo = np.degrees(np.arcsin(np.clip(q[..., 1], -1, 1))), np.degrees(np.arctan2(q[..., 0], q[..., 2]))
    share = land[np.clip(((90 - la) * 4).astype(int), 0, 719), np.clip((lo + 180) % 360 * 4, 0, 1439).astype(int)].mean(1)
    return np.linalg.inv(np.swapaxes(P[T], 1, 2)), share > .5, places(P)[T[:, 0]]           # (a direction's shares of the corners; is it land; how far from the places)
