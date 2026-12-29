"""Gill for our character select: his large picture (only on the page after a fight he won) and his small one (on the life bar), out of the player's own game, put
after the other fighters in assets/solo/solo_fighters.bin (never in git).      python assets/solo/ui/gill.py KEPT.raw FIGHT.png [LOOK.png]
KEPT.raw: SOLO_KEEP_WINNER=KEPT.raw SOLO_KEEP_PRIORITY=72 SOLO_WIN=1 tools/stage3d/select.py OUT.png s 3150 3250 50 "700:d,720:d,740:d,760:r,820:d,870:p,1060:p,1300:p,1500:p"
FIGHT.png: a picture of the window in that fight, 796 x 448 (its frame 1960)"""
import struct, sys; from pathlib import Path; import numpy as np; from PIL import Image
F = Path(__file__).resolve().parents[1] / "solo_fighters.bin"; W, H, FW, FH = 512, 288, 36, 27
a = np.fromfile(sys.argv[1], np.uint32).reshape(H, W)[32:240]                   # (the picture's own lines; the others are 208 tall too)
xs = np.flatnonzero(a.any(0)); a = a[:, xs[0]:xs[-1] + 1][:, ::-1]              # (to the right, as the others)
colours = [0] + [int(c) for c in np.unique(a) if c]; assert len(colours) <= 256; dots = np.searchsorted(np.array(colours, np.uint32), a).astype(np.uint8)
pic = Image.open(sys.argv[2]).convert("RGB"); g = np.asarray(pic).astype(int); sx, sy = pic.width / 512, pic.height / 224
get = np.array([[g[int((y + .5) * sy), int((x + .5) * sx)] for x in range(6, 42)] for y in range(13, 34)])                        # (its place on the bar)
r, gr, b = get[..., 0], get[..., 1], get[..., 2]
plate = (r > 185) & (gr > 200) & (b > 205); wall = (r < 95) & (gr < 75) & (b < 60)                                                   # (the bar's plate, and the stage showing through)
seen = np.zeros(plate.shape, bool); todo = [(y, x) for y in range(plate.shape[0]) for x in range(plate.shape[1]) if (y in (0, plate.shape[0] - 1) or x in (0, plate.shape[1] - 1)) and (plate | wall)[y, x]]
while todo:
    y, x = todo.pop()
    if 0 <= y < plate.shape[0] and 0 <= x < plate.shape[1] and not seen[y, x] and (plate | wall)[y, x]: seen[y, x] = True; todo += [(y + 1, x), (y - 1, x), (y, x + 1), (y, x - 1)]
face = np.zeros((FH, FW), np.uint32); keep = ~seen; at = 4
face[at:at + get.shape[0]][keep] = (0xFF000000 | b[keep].astype(np.uint32) << 16 | gr[keep].astype(np.uint32) << 8 | r[keep].astype(np.uint32))
yy, xx = np.mgrid[:FH, :FW]; q = [face >> k & 255 for k in (0, 8, 16)]          # (inside its round; none of the bar's white edge and red frame)
face[(((xx - 17.5) / 17.6) ** 2 + ((yy - 13.5) / 12.6) ** 2 > 1) | ((q[0] > 185) & (q[1] > 185) & (q[2] > 185)) | ((q[0] > 100) & (q[1] < 45) & (q[2] < 45))] = 0
data = F.read_bytes(); n = struct.unpack("<I", data[8:12])[0]; out, p = [], 12
for _ in range(n):
    key = data[p:p + 8].rstrip(b"\0"); w, h = struct.unpack("<HH", data[p + 8:p + 12]); size = 12 + 1024 + w * h + FW * FH * 4
    if key != b"gill": out.append(data[p:p + size])
    p += size
pal = np.zeros(256, np.uint32); pal[:len(colours)] = colours
out.append(b"gill".ljust(8, b"\0") + struct.pack("<HH", dots.shape[1], dots.shape[0]) + pal.tobytes() + dots.tobytes() + face.tobytes())
F.write_bytes(data[:8] + struct.pack("<I", len(out)) + b"".join(out)); print(len(out), "fighters; gill", dots.shape[::-1], len(colours), "colours")
if len(sys.argv) > 3:
    m = Image.new("RGB", (FW, FH), "black"); m.putdata([(int(c) & 255, int(c) >> 8 & 255, int(c) >> 16 & 255) for c in face.ravel()]); m.resize((FW * 12, FH * 15), 0).save(sys.argv[3])
