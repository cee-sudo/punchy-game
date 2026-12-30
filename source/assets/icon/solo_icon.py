# solo: our icon, drawn here: a full square of the menus' ink with a Roman three in their paper (the user, 2026-12-28), dot by dot, never smoothed.
# Writes png/, icon.ico and icon_png.h (Windows and the window/menu icon). icon.svg, icon.icns and the Android icons are still upstream's. Needs Pillow.
from pathlib import Path
from PIL import Image, ImageDraw
HERE = Path(__file__).parent
INK, PAPER = (18, 18, 20, 255), (238, 234, 224, 255)

# (the user, 2026-12-30: "isn't that pixelated. It should be": stepped feet and arches, so its dots are seen, and every size Windows asks for at 100 to 200%
# is here as whole dots, or Windows smooths the nearest one)
GRIDS = {16: ((2, 13), 2, [(3, 4), (7, 8), (11, 12)]), 20: ((3, 16), 2, [(4, 5), (9, 10), (14, 15)]),
         24: ((3, 20), 3, [(4, 6), (10, 13), (17, 19)]), 32: ((4, 27), 4, [(6, 9), (14, 17), (22, 25)])}  # (ends, a bar's height, the stems)
def icon(n):
    g = next(g for g in (32, 24, 20, 16) if n % g == 0)
    (a, b), high, stems = GRIDS[g]
    im = Image.new("RGBA", (g, g), INK); d = ImageDraw.Draw(im)
    for x0, x1 in stems: d.rectangle((x0, a, x1, b), fill=PAPER)
    for top in (a, b - high + 1): d.rectangle((a, top, b, top + high - 1), fill=PAPER)
    for y in (a, b):  # (the bars' outer corners off)
        for x in (a, b): im.putpixel((x, y), INK)
    if g > 16:  # (a step where a stem meets a bar)
        for x0, x1 in stems:
            for y in (a + high, b - high):
                im.putpixel((x0 - 1, y), PAPER); im.putpixel((x1 + 1, y), PAPER)
    return im.resize((n, n), Image.NEAREST)

for n in (16, 24, 32, 48, 64, 128, 256, 512, 1024):
    icon(n).save(HERE / "png" / f"icon-{n}.png")
sizes = (16, 20, 24, 32, 40, 48, 60, 64, 72, 80, 96, 128, 256)
icon(256).save(HERE / "icon.ico", sizes=[(n, n) for n in sizes], append_images=[icon(n) for n in sizes[:-1]])
data = (HERE / "png" / "icon-512.png").read_bytes()
rows = "\n".join("    " + " ".join(f"0x{b:02x}," for b in data[i:i + 20]) for i in range(0, len(data), 20))
(HERE / "icon_png.h").write_text("// SPDX-License-Identifier: GPL-3.0-only\n// solo: the icon as a PNG (made by assets/icon/solo_icon.py: do not edit)\n"
    "#pragma once\n#include <cstddef>\n\ninline constexpr unsigned char kIconPng[] = {\n" + rows +
    "\n};\ninline constexpr size_t kIconPngSize = sizeof(kIconPng);\n", encoding="utf-8")
