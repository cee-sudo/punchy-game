# SPDX-License-Identifier: GPL-3.0-only
# solo: takes the player's own logo pictures (never committed) into cps3recomp/port/solo_logo_own.inc (never committed either), which
# the main menu shows in place of solo_logo.inc's. The large one (assets/solo/solo_logo_hd.png) is brought down to the menus'
# pixels, each the colour most of it has, of the colours of the pixel art one (assets/solo/solo_logo.png); specks of white in the
# title go, and dots alone in the ring. The menus' pixels are taller than wide: the picture is made wider to suit.
# python own_logo.py [PREVIEW.png]
import os, sys
import numpy as np
from PIL import Image
from scipy import ndimage as N
HIGH = 78  # (lines, with the ring's foot, which is left out below)
here = os.path.dirname(os.path.abspath(__file__))
small = np.array(Image.open(here+'/solo_logo.png').convert('RGBA'))
pal = np.unique(small[small[..., 3] > 127][:, :3], axis=0).astype(int)
def lab(c):
    c = np.asarray(c, float)/255; c = np.where(c > .04045, ((c+.055)/1.055)**2.4, c/12.92)
    l = np.cbrt(np.maximum(c@np.array([[.4122,.5363,.0515],[.2119,.6807,.1074],[.0883,.2817,.63]]).T, 0))
    return l@np.array([[.2105,.7936,-.0041],[1.978,-2.4286,.4506],[.0259,.7828,-.8087]]).T
big = Image.open(here+'/solo_logo_hd.png').convert('RGBA'); big = big.crop(big.getchannel('A').getbbox())
H = HIGH; W = round(H*big.width/big.height*9/7); K = 12
a = np.array(big.resize((W*K, H*K), Image.BOX)).astype(float)
q = ((lab(a[..., :3])[..., None, :]-lab(pal))**2).sum(-1).argmin(-1); q[a[..., 3] < 128] = -1
cells = q.reshape(H, K, W, K).transpose(0, 2, 1, 3).reshape(H, W, -1)
count = np.stack([(cells == i).sum(-1) for i in range(-1, len(pal))], -1)
o = (count*np.array([1.]+[1. if sum(c) < 200 else 1.25 for c in pal])).argmax(-1)-1  # (the bright count a little more than the black round them: thin strokes hold)
at = lambda h: next(i for i, c in enumerate(pal) if '%02x%02x%02x' % tuple(c) == h)
ys = np.mgrid[0:H, 0:W][0]
title = ys < H*.56
o[title & np.isin(o, [at('efede9'), at('bcc0cb')])] = at('fbd86c')
dark = [at(c) for c in ('260707', '550301', '830a01')]
for _ in range(2):  # (a dot with none of its own colour beside it takes what is round it: black's own and clear stay)
    new = o.copy()
    for y in range(1, H-1):
        for x in range(1, W-1):
            n = np.concatenate([o[y-1, x-1:x+2], o[y, [x-1, x+1]], o[y+1, x-1:x+2]])
            if o[y, x] in dark and (n == o[y, x]).sum() < 2:
                v, c = np.unique(n, return_counts=True); new[y, x] = v[c.argmax()]
    o = new
# The outline: white, one dot, round the whole. The ring's nearly black foot goes (the bars' foot ends the logo), and the black
# round the letters is made smooth first, or the line would have every hair of it
bars = np.nonzero((np.isin(o, [at('fbc308'), at('fa9408'), at('fbd86c')])).sum(1) > W*.4)[0]
foot = bars.max() + 2; head = bars.min()
o = o[:foot+1]; H = foot+1
# (the ring's arc shows over the bars only, not among the letters beside them: the user, 2026-12-26)
sides = np.zeros_like(o, bool); sides[head:, :int(W*.24)] = sides[head:, int(W*.716):] = True
o[sides & np.isin(o, dark)] = at('030001')
black = at('030001'); lit = (o >= 0) & (o != black)
near = N.binary_dilation(lit, np.ones((3, 3)))
even = N.gaussian_filter((o >= 0).astype(float), (.9, 1.2)) >= .5
shape = lit | (near & (o >= 0)) | N.binary_opening(even, np.ones((3, 3)))
shape[foot-1:] = near[foot-1:]
shape = N.binary_closing(np.pad(shape, 8), np.ones((7, 9)))[8:-8, 8:-8] | shape  # (narrow gaps between the spikes: a line on both sides would fill them)
shape = lit | N.binary_opening(N.binary_fill_holes(shape), np.ones((3, 4)))
l, k = N.label(shape); shape = l == 1+np.argmax(N.sum(shape, l, range(1, k+1)))
o = np.pad(np.where(shape, np.where(o < 0, black, o), -1), 1, constant_values=-1); shape = np.pad(shape, 1)
line = N.binary_dilation(shape, N.generate_binary_structure(2, 1)) & ~shape
o[line] = len(pal); pal = np.vstack([pal, [0xF4, 0xF0, 0xEA]]); H, W = o.shape
KEYS = ''.join(chr(c) for c in range(48, 127) if chr(c) not in '\\?')
used = sorted(set(o[o >= 0].tolist()))
with open(os.path.join(here, '..', '..', 'cps3recomp', 'port', 'solo_logo_own.inc'), 'w', newline='\n') as f:
    f.write('// Made by assets/solo/own_logo.py from the player\'s own pictures: not to be committed\n#define SOLO_OWN_LOGO 1\n')
    f.write(f'constexpr int kLogoWidth = {W}, kLogoHeight = {H};\nconstexpr uint32_t kLogoColours[] = {{' + ', '.join('0x%02X%02X%02X' % tuple(pal[i]) for i in used) + '};\n')
    f.write('constexpr char kLogoKeys[] = "' + KEYS[:len(used)] + '";\nconstexpr const char *kLogo[] = {\n')
    for row in o: f.write('    "' + ''.join('.' if v < 0 else KEYS[used.index(v)] for v in row) + '",\n')
    f.write('};\n')
print('logo', W, 'x', H, len(used), 'colours')
if len(sys.argv) > 1:
    im = np.zeros((H, W, 3), 'uint8'); im[:] = (10, 3, 4); im[o >= 0] = pal[o[o >= 0]]
    Image.fromarray(im).resize((int(W*7/9*8), H*8), 0).save(sys.argv[1])
