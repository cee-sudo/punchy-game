"""The dancing cat beside World Tour's words on the main menu: a clip (gif) cut out of its room and made pixel art in the menus' own colours, cut where it loops
-> assets/solo/solo_cat.bin (never in git; in the releases: the user, 2026-12-29; without the file there is no cat).
    python assets/solo/ui/cat.py CLIP.gif MASKS.npz [LOOK.png [FROM TO]]      MASKS: "m", what is cat in each picture, 0 to 255 (rembg, isnet-general-use, on each picture four times as large)
FROM TO: the loop's first picture and the one past its last (without them: the best found, all printed)"""
import struct, sys; from pathlib import Path; import numpy as np; from PIL import Image, ImageSequence; from scipy import ndimage as nd
HIGH = 58                                                                        # (the tallest it gets, in the menus' dots)
g = Image.open(sys.argv[1]); every = [(np.asarray(f.convert("RGB")).astype(float), f.info.get("duration", 66)) for f in ImageSequence.Iterator(g)]; masks = np.load(sys.argv[2])["m"]
each = sum(d for _, d in every) / len(every); disc = lambda r: np.hypot(*np.mgrid[-r:r + 1, -r:r + 1]) <= r + .3; cuts = []
room = np.median([f for f, _ in every], 0)
spots = []                                                                       # (the black of its head, followed through the clip: nothing else on it is black but its tail)
for (f, _), m in zip(every, masks):
    f = nd.gaussian_filter(f, (.8, .8, 0)); H, W = m.shape; yy, xx = np.mgrid[:H, :W]; body = nd.binary_opening(m > 150, disc(7)); up = np.where(body.any(1))[0].min()
    black = (f.max(-1) < 75) & (m > 200) & (f[..., 0] - f[..., 2] < 9); x, y = xx[body & (yy < up + 25)].mean(), up + 12.
    for _ in range(8):
        near = black & (abs(xx - x) < 24) & (abs(yy - y) < 15)
        if near.sum() > 30: x, y = xx[near].mean(), yy[near].mean()
    spots.append((x, y))
spots = nd.gaussian_filter1d(nd.median_filter(np.array(spots), (5, 1)), .7, axis=0); print("head", *["%d,%d" % tuple(q) for q in spots[29:95]])
for at, ((f, _), m, (hx, hy)) in enumerate(zip(every, masks, spots)):
    still = nd.gaussian_filter(np.abs(f - room).max(-1), 1.2) < 26; own = nd.gaussian_filter(f, (1.3, 1.3, 0)); own = own[..., 0] - own[..., 2]       # (what never moves; how yellow, without the grain)
    f = nd.gaussian_filter(f, (.5, .5, 0)); r, gr, b = f[..., 0], f[..., 1], f[..., 2]; top = f.max(-1); H, W = top.shape; yy, xx = np.mgrid[:H, :W]
    white = (top > 92) & (b / top.clip(1) > .83) & (gr / top.clip(1) > .92); white[:24] = 0; white &= ~(still & (yy < 72) & (top < 175) & (room.max(-1) > 70))        # (its fur is neutral, the mat yellow, even in shade [measured])
    white = nd.binary_opening(white, disc(1)); sure = nd.binary_opening(m > 150, disc(2)); lab, n = nd.label(sure); sure = lab == 1 + np.argmax(nd.sum(sure, lab, range(1, n + 1)))
    head = np.where((sure & white).sum(1) > 1)[0].min(); cx = xx[nd.binary_opening(sure, disc(7))].mean()
    face = (m > 110) & (top < 110) & (own < 9) & (((xx - hx) / 25) ** 2 + ((yy - hy) / 17) ** 2 < 1)
    fur = (m > 110) & white | (m > 215) & (top > 98) & (b / top.clip(1) > .76) | face                          # (not the shadow at its feet: black fur only on its head)
    lab, n = nd.label(white)
    for q in range(1, n + 1):                                                                      # (an arm the masks have only half, or not at all)
        part = lab == q
        if part.sum() > 40 and (nd.binary_dilation(sure, disc(17)) & part).sum() > 6:
            fur |= part | nd.binary_closing(np.pad(sure | part, 14), disc(10))[14:-14, 14:-14] & nd.binary_dilation(part, disc(7)) & nd.binary_dilation(sure, disc(12)) & (yy < head + 40)
    tail = nd.binary_opening((top < 48) & (yy > head + 48) & (yy > 95) & (xx < cx - 8), disc(2)); lab, n = nd.label(tail)
    tail = np.isin(lab, [q for q in range(1, n + 1) if 30 < (lab == q).sum() < 1200 and nd.binary_dilation(lab == q, disc(8))[fur].any()])
    fur &= ~nd.binary_dilation(still & (room.max(-1) > 70) & (yy < 60) & (top < 175) & ~white, disc(1)) | white | face
    fur = nd.binary_fill_holes(nd.binary_closing(np.pad(fur, 12), disc(3)))[12:-12, 12:-12]; fur &= ~((nd.gaussian_filter(top, .7) < 88) & ~nd.binary_dilation(face, disc(1)))
    if at in (51, 92, 93, 94): fur &= ~((nd.gaussian_filter(top, .7) < 122) & (xx > hx + 20) & (yy < hy + 24) & ~face)            # (looked at: here the room shows through beside the arm)
    fur = nd.binary_opening(fur, disc(2 if at not in (92, 93, 94) else 1))
    lab, n = nd.label(fur); sizes = nd.sum(fur, lab, range(1, n + 1)); main = lab == 1 + np.argmax(sizes); fur = main.copy(); top = top.copy()
    for q in range(1, n + 1):                                                                      # (an arm whose shoulder is lost in the shade is joined on again)
        part = lab == q
        if part[main].any() or sizes[q - 1] < 40 or (white & part).sum() < .3 * sizes[q - 1]: continue
        d, (iy, ix) = nd.distance_transform_edt(~main, return_indices=True); d = np.where(part, d, 999); a = np.array(np.unravel_index(d.argmin(), d.shape))
        if d.min() > 34: continue
        e = np.array([iy[tuple(a)], ix[tuple(a)]]); way = (e - a) / max(1, np.hypot(*(e - a))); a = a - way * 4; e = e + way * 5; t = (((yy - a[0]) * (e - a)[0] + (xx - a[1]) * (e - a)[1]) / ((e - a) ** 2).sum()).clip(0, 1)
        bridge = np.hypot(yy - a[0] - t * (e - a)[0], xx - a[1] - t * (e - a)[1]) < 4.5 + t; fur |= part | bridge; top = np.where(bridge & ~face, np.maximum(top, 150), top)
    all_ = fur | tail; lab, n = nd.label(nd.binary_dilation(all_, disc(8))); all_ &= lab == 1 + np.argmax(nd.sum(all_, lab, range(1, n + 1)))
    ys, xs = np.where(fur); cuts.append((top, all_, nd.binary_dilation(face, disc(1)) | tail, cx, np.percentile(ys, 99.7), ys.max() - head))
k = 150 / HIGH; X = nd.gaussian_filter1d([c[3] for c in cuts], 5); Y = nd.gaussian_filter1d([c[4] for c in cuts], 3); out = []; WIDE = 58      # (it stays where it stands: its feet on one line)
for (top, m, inky, *_), x, y in zip(cuts, X, Y):
    x0, y0 = x - WIDE / 2 * k * 1.2857, y - HIGH * k
    small = lambda a: np.asarray(Image.fromarray(a.astype(np.float32)).transform((WIDE, HIGH + 2), Image.AFFINE, (k * 1.2857, 0, x0, 0, k, y0), Image.BILINEAR))    # (dots wider than high)
    soft = lambda a: nd.uniform_filter(a.astype(np.float32), (3, 3)); on = small(soft(m)) > .5; grey = np.where(on, small(soft(top * m)) / small(soft(m)).clip(.05), 0)
    grey = np.where(on & (small(soft(inky)) < .3), np.maximum(grey, 90), grey)                      # (black only where it is black)
    dots = np.where(grey > 172, 1, np.where(grey > 132, 2, np.where(grey > 84, 3, 4))) * on
    lab, q = nd.label(dots > 0, np.ones((3, 3))); size = nd.sum(dots > 0, lab, range(1, q + 1)); dots = dots * np.isin(lab, [z + 1 for z in range(q) if size[z] == size.max() or (size[z] > 9 and dots[lab == z + 1].mean() > 3.7 and np.where(lab == z + 1)[1].mean() < WIDE * .45)]); dots = np.pad(dots, 1); on = dots > 0      # 1 white, 2 pale, 3 grey, 4 ink; no loose specks (its black tail may stand apart)
    lab, q = nd.label(~on); tall = np.where(on.any(1))[0].min()
    for z in range(1, q + 1):                                                                      # (no pinholes between arm and head; between its legs they stay)
        if (lab == z).sum() < 7 and np.where(lab == z)[0].mean() < tall + 24: dots[lab == z] = 3
    on = dots > 0; dots[nd.binary_dilation(on) & ~on] = 4; out.append(dots.astype(np.uint8))
A = np.array(out); soft = nd.gaussian_filter((np.array([0, 1, .85, .6, .35])[A]).astype(np.float32), (0, 1.5, 1.5)); n = len(A)
far = lambda i, j: np.sqrt(((soft[i] - soft[j]) ** 2).mean()); step = np.mean([far(i, i + 1) for i in range(n - 1)])
best = sorted((np.mean([far(i + d, j + d) for d in (-1, 0, 1) if i + d >= 0 and j + d < n]) / step, i, j) for i in range(n) for j in range(i + 22, n))
print("loops (how far apart its ends are, in steps from one picture to the next):", *["%.1f: %d-%d %.2f s" % (q, i, j, (j - i) * each / 1000) for q, i, j in best[:12]], sep="\n  ")
for lo in (40, 54, 66): q = min(b for b in best if b[2] - b[1] >= lo); print("  at least", lo, "%.1f: %d-%d" % q)
i, j = (int(sys.argv[4]), int(sys.argv[5])) if len(sys.argv) > 5 else best[0][1:]; A = A[i:j]; used = A.any((0, 1)); a, b = np.where(used)[0][[0, -1]]; a = min(a, len(used) - 1 - b); b = len(used) - 1 - a; A = A[:, :, a:b + 1]; rows = np.where(A.any((0, 2)))[0]; A = A[:, rows[0]:rows[-1] + 1]
n, h, w = A.shape; Path(__file__).resolve().parents[1].joinpath("solo_cat.bin").write_bytes(b"SCAT" + struct.pack("<IIII", n, w, h, round(n * each)) + A.tobytes()); print(n, "pictures of", w, "x", h, f"{n * each / 1000:.2f} s")
if len(sys.argv) > 3:
    P = np.array([(238, 234, 223), (252, 252, 250), (206, 202, 192), (140, 138, 132), (17, 17, 19)], np.uint8); s = Image.new("RGB", (10 * (w * 4 + 6), 4 * (h * 3 + 6)))
    for q, z in enumerate(np.linspace(0, n - 1, 40).astype(int)): s.paste(Image.fromarray(P[A[z]]).resize((w * 4, h * 3), 0), (q % 10 * (w * 4 + 6), q // 10 * (h * 3 + 6)))
    s.save(sys.argv[3])
