"""Our sounds as the arcade board would play them (the user, 2026-12-28: "process our audio to match the sound quality of the tracks that play in the stages").
What the board does [measured, all 49 songs, 25 s each]: 8-bit recordings, about half of all that is heard stored at 11652 samples a second (most between 7300 and
17500), each sample held until the next one, unsmoothed, at the chip's own rate: a fine grain over everything above half the stored rate."""
import numpy as np; from scipy.signal import resample
CHIP = 42954545 / 3 / 384; STORED = 15557       # (one of the board's own rates, and the nearest: from 1600 Hz up our menu music is .9 dB beside the middle one of its songs; before, 26 dB too dull at the top)
def board(x, rate, stored, full=None):
    """x: samples by sides at `rate`, going round (a loop stays one); stored: at how many samples a second; full: what 8 bits' whole range is (its peak)"""
    n = len(x); k = round(n * stored / rate); c = round(n * CHIP / rate); full = full or np.abs(x).max()
    y = np.round(np.clip(resample(x, k) / full, -1, 127 / 128) * 128) / 128 * full                  # (fewer samples, 8 bits)
    return resample(y[np.arange(c) * k // c], n)                                                    # (held, at the chip's rate; then to ours)
