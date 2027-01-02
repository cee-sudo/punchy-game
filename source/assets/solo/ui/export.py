"""The menus' drawn data for the game: letters, titles, logos, the globe's land and net, the sparring bag's motion -> cps3recomp/port/solo_ui_data.inc
(all our own drawing, the coast from Natural Earth, public domain); and, with `stages`, pictures of the stages out of the player's own game ->
assets/solo/solo_stages.bin (never in git: *.bin).      python assets/solo/ui/export.py [stages]
The other files here are the mockup the menus were designed in (2026-12-28); port/solo_ui.cpp draws the same live."""
import struct, sys, math; from pathlib import Path; import numpy as np
import menu, parts, tall, logo, cogs, unfold, mesh, facets, heavybag; from PIL import Image, ImageDraw
H = Path(__file__).resolve().parent; ROOT = H.parents[2]; o = ["// made by assets/solo/ui/export.py: do not edit"]
menu.setup()
def rows(m):                                           # (a picture as lines of . # o: nothing, ink, orange)
    if m.mode == "1": a = np.asarray(m).astype(int)
    else: q = np.asarray(m.convert("RGB")).astype(int); a = np.argmin([np.abs(q - np.array(c)).sum(2) for c in (menu.PAPER, menu.INK, menu.HOT)], 0)
    return ["".join(".#o"[v] for v in r) for r in a]
def sprite(name, m): r = rows(m); o.append(f'    {{"{name}", {m.width}, {m.height}, "' + '"\n     "'.join(r) + '"},')
tall.T["?"] = [tall.c, tall.f, tall.o, ".....###", "....####", "...####.", "...###..", "...###..", "........", "........", "...###..", "...###.."]
tall.T["+"] = ["........", "........", "........", "...##...", "...##...", ".######.", ".######.", "...##...", "...##...", "........", "........", "........"]
tall.T[","] = ["..."] * 9 + ["###", "###", ".#."]
tall.T["!"] = ["###"] * 8 + ["..."] * 2 + ["###"] * 2
def low(g, rows):                                      # (a tall letter made lower: of its stem's equal rows some are left out, so its corners and lines stay whole; for the names in World Tour's talks)
    g = list(g)
    for _ in range(rows): same = [i for i in range(1, len(g) - 1) if g[i] == g[i - 1]]; g.pop(min(same, key=lambda i: abs(i - len(g) / 2)) if same else len(g) // 2)
    return g
def stamp(text, turn=12):                              # (World Tour, a fight won: a rubber stamp's print, turned, its ink missing here and there; the user's pick, 2026-12-31: tools/worldtour/menus_mock.py)
    g = parts.words(text); w, h = g.width + 10, g.height + 8; Z = 4; big = Image.new("L", (w, h)); ImageDraw.Draw(big).rectangle((0, 0, w - 1, h - 1), outline=255, width=2); big.paste(255, (5, 4), g)
    big = big.resize((w * Z, h * Z), 0).rotate(turn, Image.BICUBIC, expand=True); a = np.asarray(big.resize((big.width // Z, big.height // Z), Image.BOX)) > 120
    return Image.fromarray(a & ~(np.random.default_rng(len(text)).random(a.shape) < .05))
o.append("constexpr Sprite kTall[] = { // (the menu's letters, 12 dots tall)")
for c, r in sorted(tall.T.items()):
    if c != " ": o.append(f'    {{"{c}", {len(r[0])}, 12, "' + "".join(r) + '"},')
o.append("};\nconstexpr Sprite kLow[] = { // (the same, 9 dots tall: the names in World Tour's talks)")
LOW = {k: low(v, 3) for k, v in tall.T.items() if k.isalpha()}; LOW["S"] = [".#####.", "#######", "##.....", "######.", "#######", ".######", ".....##", "#######", "######."]
for c, r in sorted(LOW.items()): o.append(f'    {{"{c}", {len(r[0])}, 9, "' + "".join(r) + '"},')
o.append("};\nconstexpr Sprite kThin[] = { // (the version's line)")
for c, r in tall.S.items():
    if c != " ": o.append(f'    {{"{c}", {len(r[0])}, 5, "' + "".join(r) + '"},')
o.append("};\nconstexpr Sprite kTiny[] = { // (the small print)")
for c in "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,'!?:-()%/+":
    m = parts.tiny(c); b = m.getbbox()
    if b: m = m.crop((0, 0, b[2], 8)); o.append(f'    {{"{c}", {m.width}, 8, "' + "".join(rows(m)) + '"},')
o.append("};\nconstexpr Sprite kTitles[] = {"); sprite("TAPE", menu.TAPE); sprite("STAGE", menu.TITLE)
for a, b in (("CHANGE YOUR", "OPTIONS"), ("SELECT YOUR", "TRAINING"), ("SET UP YOUR", "SPARRING"), ("SET UP YOUR", "PRACTICE"), ("PICK YOUR", "DRILLS"), ("CLOSE THE", "GAME"), ("SET YOUR", "BUTTONS"), ("SET YOUR", "DIRECTIONS"), ("SET IT UP", "ADVANCED"), ("SET UP THE", "PICTURE"), ("SET UP THE", "COLOR"), ("SET UP THE", "FIGHT SCREEN"), ("SET UP THE", "SOUND"), ("SET UP YOUR", "PRACTICE TOOLS"), ("SET UP THE", "ARCADE MACHINE"), ("THIS ONE IS", "FOR FUN"), ("THE FIGHT IS", "PAUSED"), ("HOW TO DO THE", "MOVES"), ("SET UP YOUR", "PARTNER"), ("MAKE A", "RECORDING"), ("YOUR PARTNER", "ANSWERS"), ("HEALTH AND", "SUPER"), ("THE MATCH IS", "OVER"), ("TRY IT", "AGAIN"), ("ARE YOU", "SURE")): sprite(b, parts.title(a, b))
o.append("};\nconstexpr Sprite kBig[] = { // (names and the banners at character select)")
for n in "RYU KEN CHUN-LI ALEX YUN YANG MAKOTO DUDLEY IBUKI ELENA AKUMA URIEN SEAN HUGO NECRO Q ORO REMY TWELVE GILL".split() + ["SHIN AKUMA", "FIGHTER", "COLOR", "SUPER ART", "OPPONENT", "PARTNER", "FIRST STAGE", "NEXT STAGE", "BONUS STAGE", "FINAL STAGE", "RANDOM", "WINNER"]: sprite(n, parts.big(n))
sprite("VS", parts.logo.dots(parts.logo.line("VS", 44, 15, 8, 14, {k: round(v * 2.1) for k, v in parts.BIG.items()}, 1, 7))); [sprite("GRADE " + g, parts.logo.dots(parts.logo.line(g, 44, 14, 8, 14, {k: round(v * 2) for k, v in parts.BIG.items()}, 1, 7))) for g in "GFEDCBAS"]; sprite("SELECT YOUR", parts.small("SELECT YOUR", 92)); sprite("SELECT THEIR", parts.small("SELECT THEIR", 98)); [sprite(t, parts.small(t, w)) for t, w in (("YOU BEAT", 70), ("YOU LOST TO", 92))]; [sprite(t, stamp(t)) for t in ("NICE!", "GREAT!", "PERFECT!")]; o.append("};\nconstexpr Sprite kCogs[] = {")
for i in range(8): sprite(str(i), cogs.old(i / 7, 18, 14))
o.append("};")
# the coast, as lines
o.append("constexpr int16_t kCoast[] = { // (longitude and latitude in hundredths of a degree, a line after another, each ended by 32767)")
for one in menu.COAST: o.append("    " + "".join(f"{round(a * 100)}, {round(b * 100)}, " for a, b in one) + "32767,")
# the land's net: which triangle each quarter of a degree is in (0: sea), in runs
def world(places):
    return unfold.make(H, places)
PLACES = menu.MAPS + [("CHINA", 116, 38), ("FRANCE", 3, 45.5)]
earth = world(PLACES); n, dryland, dist = mesh.build(menu.RINGS, menu.LAND, earth[5]); ids = np.zeros((720, 1440), int)
for y in range(720):
    la = math.radians(90 - (y + .5) / 4); lo = np.radians((np.arange(1440) + .5) / 4 - 180); v = np.stack((np.cos(la) * np.sin(lo), np.full(1440, np.sin(la)), np.cos(la) * np.cos(lo)), 1)
    ids[y] = np.where(menu.LAND[y], np.einsum("tij,pj->pti", n, v).min(2).argmax(1) + 1, 0)
used = np.unique(ids); used = used[used > 0]; new = np.zeros(ids.max() + 1, int); new[used] = np.arange(1, len(used) + 1); ids = new[ids]; used = used - 1; flat = ids.ravel(); cut = np.flatnonzero(np.diff(flat)) + 1; at = np.concatenate(((0,), cut)); long = np.diff(np.concatenate((at, (flat.size,))))
o.append("constexpr uint16_t kNet[] = { // (a triangle's number and for how many quarter degrees it goes on, row by row from the north)"); run = []
for v, l in zip(flat[at], long):
    while l > 0: k = min(l, 60000); run += [str(v), str(k)]; l -= k
for i in range(0, len(run), 40): o.append(",".join(run[i:i + 40]) + ",")
o.append("};\nstruct Facet {\n    float m[9], far; // (a direction's shares of its corners; degrees from the nearest place)\n    bool inland;\n};\nconstexpr Facet kFacets[] = {")
for i in used: o.append("    {{" + ", ".join(f"{q:.5f}f" for q in n[i].ravel()) + f"}}, {dist[i]:.2f}f, {str(bool(dryland[i])).lower()}}},")
o.append("};")
# the bag: frames 38 on; the last 120 repeat for ever
a, taut = heavybag.load(); END = next(s for s in range(400, 980, 10) if np.abs(a[s, :15] - a[s + 120, :15]).max() < .12) + 120; print("bag to", END)
o.append(f"constexpr int kBagFrom = {heavybag.START}, kBagTaut = {taut}, kBagLoop = 120;\nconstexpr int16_t kBag[][51] = {{ // (its middle x 50, its turn x 16000, the ring x 50, the chain's twelve joints x 50)")
for s in a[heavybag.START:END]: o.append("    {" + ",".join(str(int(round(max(-32000, min(32000, v))))) for v in np.concatenate((s[:3] * 50, s[3:12] * 16000, s[12:15] * 50, s[18:] * 50))) + "},")
o.append("};")
text = "\n".join(o).replace("kCoast[] = {", "kCoast[] = {", 1); i = text.index("constexpr uint16_t kNet"); text = text[:i] + "};\n" + text[i:]
(ROOT / "cps3recomp/port/solo_ui_data.inc").write_text(text + "\n", encoding="ascii"); print("data", len(text) // 1024, "KB", len(used), "triangles", len(run) // 2, "runs")
if "stages" in sys.argv:
    b = b"SSTG" + struct.pack("<I", 21); all_ = list(range(21))
    for s in all_:
        b += struct.pack("<I", s + 1)
        for w, h in ((232, 98), (128, 54), (84, 40)): b += parts.view(s, w, h).tobytes()
    for s in parts.REMADE: # (the 3D pictures, World Tour's: solo_ui.cpp, kRemadeFrom)
        b += struct.pack("<I", 101 + s)
        for w, h in ((232, 98), (128, 54), (84, 40)): b += parts.view(s, w, h, True).tobytes()
    (ROOT / "assets/solo/solo_stages.bin").write_bytes(b); print("stages", len(b) // 1024, "KB")
    sheet = Image.new("RGB", (5 * 240, 5 * 104), "red")
    for s in all_: sheet.paste(parts.view(s, 232, 98), (s % 5 * 240, s // 5 * 104))
    sheet.save(sys.argv[-1])
