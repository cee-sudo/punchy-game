"""The menus' sounds: a gadget of about 2000 (the user: "should be y2k inspired"), one voice: the clean beeps of one instrument, cut out of recordings
(the user's rule: none are made up) and set beside each other -> assets/solo/solo_sounds.bin (never in git: Sonniss' licence lets them be in a game, not given
away as files).      python assets/solo/ui/sounds.py [WAV: all of them one after another, to listen to]
From the Sonniss GDC bundles in native/trailer/library; the beeps' places: native/ui-study/sounds/beeps.py."""
import struct, sys; from pathlib import Path; import numpy as np
sys.path.insert(0, str(Path.home() / "Documents/native/stages/subway/sound")); from isolate import get, cut, R; from board import board, STORED
# (the user, 2026-12-28: all of them made of the double blip was a step back: "the old button sounds were perfectly fine"; the double blip is only the globe's first square's)
B = "Beeps - Clean - 002"; LOW, MID, HIGH, TOP, GRIT = (B, 27.684, .060), (B, 155.190, .038), (B, 8.352, .046), (B, 140.556, .058), (B, 78.516, .032)     # 665, 864, 2000, 2912, 2110 Hz
LONG = (B, 9.202, .098)                                # 2000 Hz, longer
# The bag's fall (the user on the lone chain before it: "pitiful"), in step with heavybag.py's motion, from tick 40 on: the chain runs out, at tick 67 the whole
# weight is caught (body punch, a deep thump, steel, the chain), at 82 the bounce, at 104 and 167 it creaks at the ends of its swing
FENCE, HIT = "Chain Link Fence 04", "4 x Punch, Body 02"; TAUT, BOUNCE = 27 / 60, 42 / 60
BAG = [((FENCE, .402, .46, .30), 0, .20), ((HIT, 1.150, .42), TAUT, 1), (("Metal Hit Thud Thump Low", .003, 1.6), TAUT, .75), (("Quick Heavy Weapon Swing To Thud", 6.119, .45), TAUT, .6), (("clink1_0", .027, .14), TAUT + .008, .22),
       ((FENCE, .402, .85), TAUT + .01, .30), (("Carabiner On Rope", .920, .36), TAUT + .03, .25), ((HIT, .188, .28), BOUNCE, .42), (("clink2", .036, .12), BOUNCE + .012, .10), ((FENCE, .75, .5), BOUNCE + .01, .13),
       (("Creaky Seat", .225, .16), 64 / 60, .13), (("Creaky Seat", 2.095, .20), 127 / 60, .08)]
# (port/solo_ui.h, Sound; its variations, each of pieces: (recording, from, long), when it starts, how loud beside the others; highs off above, lows below; its peak in dB)
ALL = [("Move", [[(MID, 0, 1)]], 6000, 200, -27), ("Change", [[(GRIT, 0, 1)]], 6000, 200, -29),
       ("Choose", [[(MID, 0, .8), (HIGH, .052, 1)]], 7000, 200, -24), ("Back", [[(MID, 0, .8), (LOW, .052, 1)]], 5000, 200, -24),
       ("Start", [[(LOW, 0, .8), (MID, .066, .9), (HIGH, .114, 1), (LONG, .172, 1)]], 7000, 200, -21),
       ("Turn", [], 5000, 120, -26),                   # (nothing: the globe turns in silence, the user, 2026-12-28)
       ("Cog", [[(("Tinkering Antique Lock", at, long), 0, 1)] for at, long in ((3.310, .050), (3.364, .058), (3.426, .075))], 12000, 150, -27),      # (an old lock's own wheels: the user heard the beeps cut short here as made up)
       ("Dot", [[(TOP, 0, 1)]], 6000, 300, -31),
       ("Slide", [[(("StartSelect,UI,set57", .104, .48), 0, 1)]], 6500, 120, -21),("Chain", [BAG], 9000, 35, -15),
       # (the main menu's own buttons, the user: "a more impactful sound when clicking these buttons": a deep latch thrown, a thud and a body blow under it, and the old rising beeps over them)
       ("Enter", [[(("Click Deep Mechanism Latch Button", .010, .16), 0, 1), (("thud3.wav", .010, .22), 0, .55), ((HIT, .188, .34), .004, .7), (LOW, .050, .16), (MID, .098, .18), (LONG, .146, .20)]], 9000, 35, -15),
       # (the program's beginning, on a beat of the menu's music: the name's band lands)
       # (each as long as it rings by itself: cut at .16 s it fell 14 dB at once, "cuts off too early", the user, 2026-12-28)
       # (each from its own strike on, so that all of them strike at once: before, its loudest moment was 136 ms after its beginning)
       ("Land", [[(("Click Deep Mechanism Latch Button", .013, .16), 0, .7), (("thud3.wav", .024, .36), 0, .8), ((HIT, 1.178, .52), 0, 1), (("Metal Hit Thud Thump Low", .082, 2.6), 0, .55)]], 9000, 30, -15)]
LOUDER = 12                                            # (dB, all of them: "menu sounds are really quiet", the user, 2026-12-28)
cache = {}
def piece(who, at, long, rise, rate, low, high):                # (rise: how long it takes to come up)
    x = cache.setdefault(who, get(who))[max(0, round((at - .05) * R)):round((at + long + .1) * R)]; a = round(min(at, .05) * R); x = cut(x, low, high, 2)[a:a + round(long * R)].copy(); x /= np.abs(x).max()
    if rate != 1: x = np.stack([np.interp(np.arange(0, len(x) - 1, rate), np.arange(len(x)), c) for c in x.T], 1)      # (slower and so lower: never faster, nothing folds)
    k = round(rise * R); x[:k] *= np.linspace(0, 1, k)[:, None]; e = round(len(x) * (.45 if long > .2 else .3)); x[-e:] *= (.5 + .5 * np.cos(np.linspace(0, np.pi, e)))[:, None]; return x
out, reel = b"SSND" + struct.pack("<I", sum(len(v) for _, v, *_ in ALL)), []
for i, (name, takes, low, high, peak) in enumerate(ALL):
    peak += LOUDER
    for take in takes:
        n = max(round((at + p[2] / (p[4] if len(p) > 4 else 1)) * R) for p, at, _ in take) + 2; x = np.zeros((n, 2))
        for p, at, loud in take: y = piece(*(p + (.0015, 1)[len(p) - 3:]), low, high) * loud; a = round(at * R); x[a:a + len(y)] += y[:n - a]
        x = board(np.pad(x, ((2400, 2400), (0, 0))), R, STORED)[2400:-2400]                  # (as the arcade board plays its own)
        x *= 10 ** (peak / 20) / np.abs(x).max(); s = np.abs(np.fft.rfft(x.mean(1))) ** 2; f = np.fft.rfftfreq(n, 1 / R)
        print(f"{name:7} {n / R * 1000:4.0f} ms  peak {peak} dB  loudness {10 * np.log10((x ** 2).mean()):.0f} dB  strongest {f[s.argmax()]:.0f} Hz  below 200 Hz {10 * np.log10(s[f < 200].sum() / s.sum() + 1e-9):.0f} dB  ends {20 * np.log10(np.abs(x[-24:]).max() + 1e-9):.0f} dB")
        out += struct.pack("<II", i, n) + (np.clip(x, -1, 1) * 32767).round().astype("<i2").tobytes(); reel += [x, np.zeros((round(.6 * R), 2))]
(Path(__file__).resolve().parents[1] / "solo_sounds.bin").write_bytes(out); print(len(out) // 1024, "KB")
if len(sys.argv) > 1: from scipy.io import wavfile; wavfile.write(sys.argv[1], R, (np.concatenate(reel) * 32767).astype("<i2"))
