# solo: the two fonts of all our own text (the user's pick, 2026-12-28; the game's own lettering stays the game's): "MGS1 Codec" and "MGS1 HUD" by
# Andrew Gleeson (https://gleeson.itch.io/mgs1-fonts, CC BY-SA 4.0: fonts/LICENSE.txt), dot for dot, as tables the program has in it:
#   Codec, the bold one -> cps3recomp/port/solo_letters.inc      titles, rows, names
#   HUD, the thin one   -> the same, and recomp-common/text.h's kFont (5 x 7 dots): readouts, messages, all the rest
# Both have capitals only: small letters are drawn as capitals.      python assets/solo/fonts.py
import re
from pathlib import Path
from PIL import ImageFont
HERE = Path(__file__).resolve().parent; CODE = HERE.parents[1] / "cps3recomp"
SIZE, ROWS = 16, 8  # (at 16 each dot of theirs is one pixel: measured)


def letters(name, top):  # {character: (width with its gap, its lines)}, `top`: the font's line a capital begins on
    font = ImageFont.truetype(str(HERE / "fonts" / name), SIZE); out = {}
    for n in range(32, 127):
        c = chr(n).upper(); wide = round(font.getlength(c)); mask, (x0, y0) = font.getmask2(c, mode="L", anchor="ls"); w, h = mask.size; base = font.getmetrics()[0]
        dots = {(x + x0, y + y0 + base - top) for y in range(h) for x in range(w) if mask.getpixel((x, y)) > 127}
        dots = {q for q in dots if q[1] >= 0}  # (the dollar sign's top)
        assert all(0 <= y < ROWS and x >= 0 for x, y in dots), (name, c, dots)
        out[chr(n)] = (wide, ["".join("#" if (x, y) in dots else "." for x in range(max([wide] + [q[0] + 1 for q in dots]))) for y in range(ROWS)])
    return out


codec, hud = letters("MGS1 Codec.ttf", 2), letters("MGS1 HUD.ttf", 1)
lit = lambda c: {"'": "'\\''", "\\": "'\\\\'"}.get(c, f"'{c}'")
table = lambda name, all_: f"constexpr Letter {name}[] = {{\n" + "".join(f"    {{{lit(c)}, {w}, {{" + ", ".join(f'"{l}"' for l in lines) + "}},\n" for c, (w, lines) in all_.items() if not c.islower()) + "};\n"
(CODE / "port/solo_letters.inc").write_text("""// SPDX-License-Identifier: CC-BY-SA-4.0
// solo: "MGS1 Codec" and "MGS1 HUD" by Andrew Gleeson, https://gleeson.itch.io/mgs1-fonts, CC BY-SA 4.0 (assets/solo/fonts/LICENSE.txt); changed:
// their dots written out as tables. Made by assets/solo/fonts.py. A letter: how far on the next one is, and its lines
struct Letter { char c; uint8_t width; const char *lines[8]; };
""" + table("kCodec", codec) + table("kHud", hud), encoding="utf8", newline="\n")
far = {c: max((x for l in v[1] for x, q in enumerate(l) if q == "#"), default=0) + 1 for c, v in hud.items()}
print("HUD letters wider than 5 dots:", {c: w for c, w in far.items() if w > 5}, "Codec up to", max(len(v[1][0]) for v in codec.values()))
cell = []
for c, (w, lines) in hud.items():
    by = max(0, (5 - far[c]) // 2)  # (a cell is always 5 wide here: the narrow ones in its middle)
    cell.append("{" + ",".join(f"0x{sum(1 << (y + 1) for y in range(ROWS - 1) if x - by >= 0 and x - by < len(lines[y]) and lines[y][x - by] == '#'):02X}" for x in range(5)) + "}")
p = CODE / "recomp-common/text.h"; s = p.read_text(encoding="utf8"); a = s.index("inline constexpr uint8_t kFont[95][5] = {"); b = s.index("};\n", a)
s = s[:a] + "inline constexpr uint8_t kFont[95][5] = {\n" + "".join("  " + ", ".join(cell[i:i + 4]) + ",\n" for i in range(0, 95, 4)) + s[b:]
s = re.sub(r"// The classic 5x7 dot matrix font.*?\n// lower\)\n", "// solo: \"MGS1 HUD\" by Andrew Gleeson (CC BY-SA 4.0, assets/solo/fonts), put in here by assets/solo/fonts.py; ASCII 32-126, a column per byte (bit 0 on top)\n", s, flags=re.S)
p.write_text(s, encoding="utf8", newline="\n")
