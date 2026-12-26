# solo: our icon, drawn here: the logo's three bars (III), gold-edged, red to orange, with black between (the user, 2026-12-26). Writes png/,
# icon.ico and icon_png.h (Windows and the window/menu icon). icon.svg, icon.icns and the Android icons are still upstream's. Needs Pillow.
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter
HERE = Path(__file__).parent
GOLD = ((0.0, (255, 226, 92)), (0.5, (255, 190, 20)), (1.0, (250, 140, 16)))  # (top to bottom)
FIRE = ((0.0, (70, 4, 4)), (0.25, (200, 18, 4)), (0.62, (255, 134, 16)), (1.0, (240, 40, 4)))

def shade(stops, t):
    for (a, x), (b, y) in zip(stops, stops[1:]):
        if t <= b:
            k = (t - a) / (b - a)
            return tuple(round(p + (q - p) * k) for p, q in zip(x, y)) + (255,)
    return stops[-1][1] + (255,)

def body(inset):  # (32 units each way: a bar along the top and the foot, the sides curving in between them)
    def corner(x, y, dx, dy):  # (from the bar's end to the side, a quarter turn)
        steps = [k / 12 for k in range(13)]
        return [(x + dx * (1 - (1 - s * s) ** 0.5 if s < 1 else 1), y + dy * s) for s in steps]
    left, side, top, bar = 1.2 + inset * 2.2, 6.2 + inset, 2.8 + inset, 1.9 - inset * 0.6
    one = [(left, top), (left, top + bar)]
    # a curve from under the bar's end in to the side
    n = 14
    one += [(left + (side - left) * (1 - (1 - (k / n)) ** 2.6), top + bar + 5.4 * (k / n) ** 2.2) for k in range(1, n + 1)]
    half = one + [(x, 32 - y) for x, y in reversed(one)]
    return half + [(32 - x, y) for x, y in reversed(half)]

def icon(n):
    s = 16 if n <= 256 else 4  # (drawn large, scaled down: smooth edges)
    size = n * s; u = size / 32; small = n < 40
    im = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    def ground(stops):
        g = Image.new("RGBA", (1, size))
        for y in range(size):
            g.putpixel((0, y), shade(stops, min(1.0, max(0.0, (y / u - 2.8) / 26.4))))
        return g.resize((size, size))
    def shape(points):
        m = Image.new("L", (size, size), 0); ImageDraw.Draw(m).polygon([(x * u, y * u) for x, y in points], fill=255)
        return m
    box = lambda x0, y0, x1, y1: [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    line = 1.3 if small else 1.0
    whole = shape(body(0))
    im.paste((0, 0, 0, 255), (0, 0), whole.resize((max(1, size // 4),) * 2).filter(ImageFilter.MaxFilter(max(3, int(u / 4 * 1.0) * 2 + 1))).resize((size, size)))
    im.paste(ground(GOLD), (0, 0), whole)
    inside = shape(body(line))  # (the bars at the top and the foot stay gold from end to end)
    for y0, y1 in ((0, 2.8 + 1.7), (32 - 2.8 - 1.7, 32)):
        ImageDraw.Draw(inside).rectangle([0, y0 * u, size, y1 * u], fill=0)
    im.paste(ground(FIRE), (0, 0), inside)
    for x in (10.3, 17.3):  # (between the bars)
        if not small:
            im.paste(ground(GOLD), (0, 0), shape(box(x, 6.2, x + 4.4, 25.8)))
        k = 0.5 if small else 0.9
        im.paste((0, 0, 0, 255), (0, 0), shape(box(x + k, 6.2 + k, x + 4.4 - k, 25.8 - k)))
    return im.resize((n, n), Image.LANCZOS)

for n in (16, 24, 32, 48, 64, 128, 256, 512, 1024):
    icon(n).save(HERE / "png" / f"icon-{n}.png")
sizes = (16, 24, 32, 48, 64, 128, 256)
icon(256).save(HERE / "icon.ico", sizes=[(n, n) for n in sizes], append_images=[icon(n) for n in sizes[:-1]])
data = (HERE / "png" / "icon-512.png").read_bytes()
rows = "\n".join("    " + " ".join(f"0x{b:02x}," for b in data[i:i + 20]) for i in range(0, len(data), 20))
(HERE / "icon_png.h").write_text("// SPDX-License-Identifier: GPL-3.0-only\n// solo: the icon as a PNG (made by assets/icon/solo_icon.py: do not edit)\n"
    "#pragma once\n#include <cstddef>\n\ninline constexpr unsigned char kIconPng[] = {\n" + rows +
    "\n};\ninline constexpr size_t kIconPngSize = sizeof(kIconPng);\n", encoding="utf-8")
