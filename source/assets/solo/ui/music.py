"""The main menu's music: a loop cut out of a recording of the user's own -> assets/solo/solo_music.bin (never in git: *.bin; all the user's own, so it goes in the releases: the user, 2026-12-29).
    python assets/solo/ui/music.py MIX.wav MIN:SEC SAMPLES BEATS [BEATS-LATER [BARS-EARLIER]]
SAMPLES: the loop's length at the recording's own rate, exactly so many BEATS (found by laying the recording over itself: docs/HANDOFF.md); BEATS-LATER: how far after
MIN:SEC the first beat of a bar falls, in beats: the loop begins there, so that the menu's pulse (every four beats) is on it; BARS-EARLIER: it comes in that many
bars before, on the loop's last ones (loop 1's drums stop for a beat in every odd bar: it comes in on its 16th, which goes on, for the menu's launch)"""
import struct, sys, wave; from pathlib import Path; import numpy as np; from scipy.signal import resample; from board import board, STORED
at, length, beats, late = sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), float(sys.argv[5]) if len(sys.argv) > 5 else 0
w = wave.open(sys.argv[1]); r = w.getframerate(); m, s = at.split(":"); start = round((int(m) * 60 + float(s)) * r + late * length / beats); fade = r // 50
w.setpos(start - fade); a = np.frombuffer(w.readframes(length + fade), "<i2").reshape(-1, 2) / 32768; k = np.linspace(0, 1, fade)[:, None]
x = a[fade:].copy(); x[-fade:] = x[-fade:] * np.sqrt(1 - k) + a[:fade] * np.sqrt(k)      # (its end runs into what came before its beginning)
n = round(length * 48000 / r); x = board(resample(x, n), 48000, STORED); x *= 10 ** (-24 / 20) / np.sqrt((x ** 2).mean()); peak = np.abs(x).max(); x *= min(1, .9 / peak)  # (-20 before: "a little quieter", the user, 2026-12-28)
x = np.roll(x, round(int(sys.argv[6]) * 4 * n / beats) if len(sys.argv) > 6 else 0, 0)
(Path(__file__).resolve().parents[1] / "solo_music.bin").write_bytes(b"SMUS" + struct.pack("<II", n, beats) + (x * 32767).round().astype("<i2").tobytes())
print(f"{n / 48000:.2f} s, {beats} beats, {beats * 60 * 48000 / n:.2f} a minute, peak {20 * np.log10(np.abs(x).max()):.1f} dB, loudness {10 * np.log10((x ** 2).mean()):.1f} dB")
