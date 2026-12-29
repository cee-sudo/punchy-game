"""The launcher's own pictures and the globe's coast, made from the menus' (assets/solo/ui): logo98.png, icon16.png, globe.txt in look/.   python solo_launcher/look98.py"""
import sys, pathlib; HERE = pathlib.Path(__file__).resolve().parent; sys.path.insert(0, str(HERE.parent / "assets/solo/ui"))
import logo, menu; from PIL import Image, ImageDraw
S, k = logo.S, 1.5
def hard(m): return m.resize((round(m.width / S * k * logo.A), round(m.height / S * k)), Image.BOX).point(lambda v: 255 * (v >= 128)).convert("1")
a = hard(logo.line("3RD", 24, 9, 5, 10, {"*": 22, "R": 25}, 1)); b = hard(logo.line("STRIKE", 14, 6, 3, 5, {"*": 16, "I": 6, "R": 20, "K": 19, "E": 14}, 1)); c = hard(logo.line("SOLO EDITION", 8, 2, 2, 2, {"*": 8, "L": 7, "E": 7, "I": 2, "T": 6}, 2, 4))
x = a.width + 5; o = Image.new("RGBA", (x + b.width, round(24 * k))); o.paste((*logo.INK, 255), (0, 0), a); o.paste((*logo.INK, 255), (x, 0), b); o.paste((*logo.HOT, 255), (x, round(16 * k)), c); o.save(HERE / "look/logo98.png")
m = Image.new("RGBA", (24, 24), (*logo.INK, 255)); d = ImageDraw.Draw(m); [d.rectangle(q, fill=(*logo.PAPER, 255)) for q in ((3, 4, 20, 5), (3, 18, 20, 19), (5, 6, 6, 17), (11, 6, 12, 17), (17, 6, 18, 17))]; m.save(HERE / "look/icon16.png")
(HERE / "look/globe.txt").write_text(f"{menu.TILT:.5f}\n" + "\n".join(" ".join(f"{p:.1f},{q:.1f}" for p, q in one) for one in menu.COAST) + "\n", newline="\n")
print("PAPER", logo.PAPER, "INK", logo.INK, "HOT", logo.HOT, o.size, len(menu.COAST))
