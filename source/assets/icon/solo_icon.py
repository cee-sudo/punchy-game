# solo: our icon, drawn here: a full square of the menus' ink with a Roman three in their paper (the user, 2026-12-28), dot by dot, never smoothed.
# Writes png/, icon.ico and icon_png.h (Windows and the window/menu icon). icon.svg, icon.icns and the Android icons are still upstream's. Needs Pillow.
from pathlib import Path
from PIL import Image, ImageDraw
HERE = Path(__file__).parent
INK, PAPER = (18, 18, 20, 255), (238, 234, 224, 255)

def icon(n):
    if n == 24:  # (one and a half times 16 does not go into whole dots: its own drawing)
        grid, bars, stems = 24, [(3, 3, 20, 5), (3, 18, 20, 20)], [(4, 6), (10, 13), (17, 19)]
    else:
        grid, bars, stems = 16, [(2, 2, 13, 3), (2, 12, 13, 13)], [(3, 4), (7, 8), (11, 12)]
    im = Image.new("RGBA", (grid, grid), INK); d = ImageDraw.Draw(im)
    for box in bars + [(x0, bars[0][3], x1, bars[1][1]) for x0, x1 in stems]:
        d.rectangle(box, fill=PAPER)
    return im.resize((n, n), Image.NEAREST)

for n in (16, 24, 32, 48, 64, 128, 256, 512, 1024):
    icon(n).save(HERE / "png" / f"icon-{n}.png")
sizes = (16, 24, 32, 48, 64, 128, 256)
icon(256).save(HERE / "icon.ico", sizes=[(n, n) for n in sizes], append_images=[icon(n) for n in sizes[:-1]])
data = (HERE / "png" / "icon-512.png").read_bytes()
rows = "\n".join("    " + " ".join(f"0x{b:02x}," for b in data[i:i + 20]) for i in range(0, len(data), 20))
(HERE / "icon_png.h").write_text("// SPDX-License-Identifier: GPL-3.0-only\n// solo: the icon as a PNG (made by assets/icon/solo_icon.py: do not edit)\n"
    "#pragma once\n#include <cstddef>\n\ninline constexpr unsigned char kIconPng[] = {\n" + rows +
    "\n};\ninline constexpr size_t kIconPngSize = sizeof(kIconPng);\n", encoding="utf-8")
