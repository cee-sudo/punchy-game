# SPDX-License-Identifier: GPL-3.0-only
# solo: draws the logo of builds without the player's own (original art, made here from strokes on the pixel grid) and writes it as
# cps3recomp/port/solo_logo.inc; has the small letters too (the large ones: letters.py). Run it again after a change: python make_menu_art.py [PREVIEW.png]
import os, sys

# ---- the heavy lettering: wide slanted capitals with round bowls, open counters and level strokes thinner than the upright
# ones, as the stock game's own screens have them (measured on ROUND 1 and the names of character select). Each letter is
# built from strokes and ovals on a fine grid, slanted, then brought down to the picture's pixels in four steps of cover
# (0 none - 3 full): the edge pixels between are what makes the curves read as curves
from PIL import Image, ImageDraw
FINE = 12       # the fine grid's dots to a pixel
SLANT = 0.34    # pixels to the right a line up
class Shape:
    def __init__(s, w, h):
        s.w, s.h, s.m = w, h, 3
        s.im = Image.new('L', (int((w+2*s.m)*FINE), int(h*FINE)), 0); s.d = ImageDraw.Draw(s.im)
    def P(s, x, y): return ((x+s.m)*FINE, y*FINE)
    def rect(s, x0, y0, x1, y1, v=255):
        if x1 > x0 and y1 > y0:
            a, b = s.P(x0, y0), s.P(x1, y1); s.d.rectangle([a[0], a[1], b[0]-1, b[1]-1], fill=v)
    def poly(s, pts, v=255): s.d.polygon([s.P(*q) for q in pts], fill=v)
    def oval(s, x0, y0, x1, y1, v=255):  # a round with its corners cut straight, the two along the lean longer: a blade's edges, not a coin's
        w, h = x1-x0, y1-y0
        if w <= 0 or h <= 0: return
        a, b = min(w*.5, h*.25), min(h*.5, w*.28); c, d = min(w*.5, h*.29), min(h*.5, w*.36)
        s.poly([(x0+c, y0), (x1-a, y0), (x1, y0+b), (x1, y1-d), (x1-c, y1), (x0+a, y1), (x0, y1-b), (x0, y0+d)], v)
    def bowl(s, x0, y0, x1, y1, v, h):  # a closed bowl to the right: square at the left, round at the right
        r = min(x1-x0, (y1-y0)*1.15)
        s.oval(x1-r, y0, x1, y1); s.rect(x0, y0, x1-r/2, y1)
        ri = max(.1, r-2*v)
        s.oval(x1-v-ri, y0+h, x1-v, y1-h, 0); s.rect(x0+v, y0+h, x1-v-ri/2, y1-h, 0)
    def join(s, o):
        from PIL import ImageChops
        s.im = ImageChops.lighter(s.im, o.im); s.d = ImageDraw.Draw(s.im)
WIDE = {'I':0, 'M':1.22, 'W':1.42, 'J':.86, 'E':.9, 'F':.88, 'L':.84, 'T':.98, '1':.62, 'S':.96, 'Z':.96, '2':.92,'3':.92,'4':.98,'5':.92,'6':.94,'7':.88,'8':.94,'9':.94,'0':.96}
def form(ch, W, H, v, h):
    W = v if ch == 'I' else W*WIDE.get(ch, 1); g = Shape(W, H); R, O, P = g.rect, g.oval, g.poly
    mid = H*.5; T = H*.30  # (where C's and S's ends are cut)
    def ring(g, y0=0, y1=H, x0=0, x1=W): g.oval(x0, y0, x1, y1); g.oval(x0+v, y0+h, x1-v, y1-h, 0)
    if ch in 'OQ0CG': ring(g)
    if ch == 'Q': P([(W*.52, H*.62), (W*.52+v*1.1, H*.62), (W+.4, H), (W+.4-v*1.25, H)])
    if ch == 'C': R(W*.55, T, W+1, H-T, 0)
    if ch == 'G': R(W*.55, T, W+1, mid-h*.1, 0); R(W-v, mid-h*.1, W, H-h*.4); R(W*.55, mid-h*.1, W, mid+h*.9)
    if ch == 'D': g.bowl(0, 0, W, H, v, h)
    if ch in 'PR': g.bowl(0, 0, W*(.98 if ch=='R' else 1), H*.6, v, h); R(0, 0, v, H)
    if ch == 'R': P([(W*.42, H*.52), (W*.42+v*1.15, H*.52), (W, H), (W-v*1.2, H)])
    if ch == 'B':
        g.bowl(0, 0, W*.95, mid+h*.5, v, h); q = Shape(W, H); q.bowl(0, mid-h*.5, W, H, v, h); g.join(q)
    if ch in 'EFL': R(0, 0, v, H)
    if ch in 'EF': R(0, 0, W, h); R(0, mid-h*.5, W*.92, mid+h*.5)
    if ch in 'EL': R(0, H-h, W, H)
    if ch == 'H': R(0, 0, v, H); R(W-v, 0, W, H); R(0, mid-h*.5, W, mid+h*.5)
    if ch == 'I': R(0, 0, W, H)
    if ch == 'T': R(0, 0, W, h); R((W-v)/2, 0, (W+v)/2, H)
    if ch in 'UJ':
        O(0, H-W*.95 if W*.95 < H else 0, W, H); y = H-min(W*.95, H)/2
        O(v, H-min(W*.95, H)+h, W-v, H-h, 0); R(0, 0, W, y, 0)
        R(W-v, 0, W, y+.1); R(0, 0 if ch == 'U' else H*.62, v, y+.1)
    if ch == 'A':
        P([(0, H), (W*.5-v*.62, 0), (W*.5+v*.62, 0), (W, H), (W-v*1.12, H), (W*.5, h*1.1), (v*1.12, H)]); R(W*.2, H*.62, W*.8, H*.62+h)
    if ch == 'V': P([(0, 0), (v*1.12, 0), (W*.5, H-h*1.2), (W-v*1.12, 0), (W, 0), (W*.5+v*.6, H), (W*.5-v*.6, H)])
    if ch == 'W':
        for o in (0, W*.5-v*.5): 
            w = W*.5+v*.5; P([(o, 0), (o+v, 0), (o+w*.5, H-h*1.6), (o+w-v, 0), (o+w, 0), (o+w*.5+v*.5, H), (o+w*.5-v*.5, H)])
    if ch == 'M': R(0, 0, v*.95, H); R(W-v*.95, 0, W, H); P([(0, 0), (v*1.2, 0), (W*.5, H*.62), (W-v*1.2, 0), (W, 0), (W*.5+v*.5, H), (W*.5-v*.5, H)])
    if ch == 'N': R(0, 0, v*.95, H); R(W-v*.95, 0, W, H); P([(0, 0), (v*1.15, 0), (W, H), (W-v*1.15, H)])
    if ch == 'K': R(0, 0, v, H); P([(W-v*1.35, 0), (W, 0), (v*.9, H*.68), (v*.9, H*.42)]); P([(W*.36, H*.42), (W*.36+v*.9, H*.30), (W+.2, H), (W+.2-v*1.35, H)])
    if ch == 'X': P([(0, 0), (v*1.3, 0), (W, H), (W-v*1.3, H)]); P([(W-v*1.3, 0), (W, 0), (v*1.3, H), (0, H)])
    if ch == 'Y': R((W-v)/2, H*.5, (W+v)/2, H); P([(0, 0), (v*1.2, 0), (W*.5, H*.42), (W-v*1.2, 0), (W, 0), (W*.5+v*.5, H*.6), (W*.5-v*.5, H*.6)])
    if ch == 'Z': R(0, 0, W, h); R(0, H-h, W, H); P([(W-v*1.45, h*.9), (W, h*.9), (v*1.45, H-h*.9), (0, H-h*.9)])
    if ch in 'S5389':
        lo = Shape(W, H); k = mid-h*.5
        if ch == '9': ring(g); R(-1, H*.62, W*.5, H-T*.95, 0); q = Shape(W, H); ring(q, 0, H*.62); g.join(q)
        else:
            if ch in 'S38': ring(g, 0, mid+h*.5, W*.03, W*.97)
            ring(lo, k, H)
            if ch == 'S': R(W*.5, T*.86, W+1, H, 0); lo.rect(-1, 0, W*.5, H-T*.86, 0)
            if ch == '3': R(-1, T*.8, W*.42, H, 0); lo.rect(-1, 0, W*.42, H-T*.8, 0)
            if ch == '5': k2 = H*.38; lo = Shape(W, H); ring(lo, k2, H); lo.rect(-1, 0, W*.4, H-T*.9, 0); R(W*.06, 0, W*.95, h); R(W*.06, 0, W*.06+v*.85, H*.58); lo.rect(W*.06+v*.8, k2, W*.45, k2+h)
            g.join(lo)
    if ch == '6': ring(g); R(W*.5, T*.95, W+1, H*.38, 0); q = Shape(W, H); ring(q, H*.38, H); g.join(q)
    if ch == '2': ring(g, 0, H*.62); R(-1, T*.95, W*.5, H, 0); R(W*.5, H*.42, W+1, H, 0); P([(W-v*1.02, H*.30), (W, H*.30), (W*.93, H*.48), (v*1.5, H-h*.9), (0, H-h*.9), (W*.62, H*.46)]); R(0, H-h, W, H)
    if ch == '7': R(0, 0, W, h); P([(W-v*1.2, h*.9), (W, h*.9), (W*.42+v*.3, H), (W*.42-v*.8, H)])
    if ch == '1': R(W-v, 0, W, H); P([(0, H*.24), (W-v, 0), (W, 0), (W, H*.2), (W-v, H*.36), (0, H*.36)])
    if ch == '4': R(W*.88-v, 0, W*.88, H); R(0, H*.62, W, H*.62+h); P([(W*.88-v*1.05, 0), (W*.88-v*.1, 0), (v*1.05, H*.64), (0, H*.64)])
    if ch in '.,': R(0, H-h*1.25, v, H)
    if ch == ':': R(0, H*.28, v, H*.28+h*1.25); R(0, H-h*1.25, v, H)
    if ch == '-': R(0, mid-h*.5, W*.6, mid+h*.5)
    if ch == '+': R(0, mid-h*.5, W*.8, mid+h*.5); R(W*.4-v*.45, mid-W*.4, W*.4+v*.45, mid+W*.4)
    if ch == '!': P([(0, 0), (v*1.1, 0), (v*.9, H*.68), (v*.2, H*.68)]); R(0, H-h*1.25, v, H)
    if ch == "'": P([(0, 0), (v*.8, 0), (v*.6, H*.34), (v*.15, H*.34)])
    if ch == '/': P([(W*.5, 0), (W*.5+v*.8, 0), (v*.8, H), (0, H)])
    if ch == '?': ring(g, 0, H*.62); R(-1, T*.8, W*.5, H, 0); R(W*.5-v*.5, H*.45, W*.5+v*.5, H*.70); R(W*.5-v*.5, H-h*1.25, W*.5+v*.5, H)
    if ch == '%': ring_ = lambda x, y: (O(x, y, x+W*.42, y+H*.46), O(x+v*.62, y+h*.7, x+W*.42-v*.62, y+H*.46-h*.7, 0)); ring_(0, 0); ring_(W*.6, H*.54); P([(W*.74, 0), (W*.74+v*.6, 0), (W*.26+v*.1, H), (W*.26-v*.5, H)])
    sharpen(g, ch, W, H, v, h)
    return g
def sharpen(g, ch, W, H, v, h):  # strokes that end cut to a point
    P = g.poly; cut = h*1.25; foot = v*.42
    if ch in 'EFTZ57': P([(W+.1, h+.1), (W+.1, 0), (W-cut, h+.1)], 0) if ch in 'EF5' else None
    if ch in 'EF': P([(W*.92+.1, H*.5+h*.5+.1), (W*.92+.1, H*.5-h*.5), (W*.92-cut, H*.5+h*.5+.1)], 0)
    if ch in 'ELZ2': P([(W+.1, H-h-.1), (W+.1, H), (W-cut, H-h-.1)], 0)
    if ch in 'TZ7': P([(-.1, h+.1), (-.1, 0), (cut, h+.1)], 0)
    if ch == 'T': P([(W+.1, h+.1), (W+.1, 0), (W-cut, h+.1)], 0)
    for x, w in {'T':[((W-v)/2, v)], 'I':[(0, v)], 'F':[(0, v)], 'P':[(0, v)], 'H':[(0, v), (W-v, v)], 'R':[(0, v)], 'K':[(0, v)], 'M':[(0, v*.95), (W-v*.95, v*.95)], 'N':[(0, v*.95)], 'Y':[((W-v)/2, v)], '1':[(W-v, v)], '4':[(W*.88-v, v)]}.get(ch, []):
        P([(x+w+.1, H+.1), (x+w+.1, H-foot), (x, H+.1)], 0)  # (an upright's foot, up to the right)
def advance(ch, W, H, v):
    if ch == ' ': return W*.55
    if ch in ".,:": return v
    return {'I':v, '!':v*1.1, "'":v*.8, '-':W*.6, '+':W*.8, '/':W*.5+v*.8, '%':W*1.02}.get(ch, W*WIDE.get(ch, 1))
def glyph(ch, W, H, v, h):  # its width to the next letter, and lines of 0-3, set as it stands (slanted: it reaches past its width)
    adv = int(advance(ch, W, H, v)+.5)
    if ch == ' ': return adv, [[0]]*H
    g = form(ch, W, H, v, h).im; w, hh = g.size; out_w = adv+int(H*SLANT)+3
    im = g.transform((out_w*FINE, hh), Image.AFFINE, (1, SLANT, (3-H*SLANT)*FINE, 0, 1, 0), Image.BILINEAR)
    im = im.resize((out_w, H), Image.BOX); px = im.load(); rows = []
    for y in range(H): rows.append([0 if px[x, y] < 58 else 1 if px[x, y] < 112 else 2 if px[x, y] < 178 else 3 for x in range(out_w)])
    while len(rows[0]) > 1 and all(r[-1] == 0 for r in rows): rows = [r[:-1] for r in rows]
    return adv, rows

SMALL = {  # the help lines: 7 lines above the baseline, 2 below; one-pixel strokes, each letter its own width
'a':'.../.../###./...#/.###/#..#/.###','b':'#.../#.../###./#..#/#..#/#..#/###.','c':'.../.../.##/#../#../#../.##','d':'...#/...#/.###/#..#/#..#/#..#/.###',
'e':'..../..../.##./#..#/####/#.../.###','f':'.##/#../###/#../#../#../#..','g':'..../..../.###/#..#/#..#/#..#/.###/...#/.##.','h':'#.../#.../###./#..#/#..#/#..#/#..#',
'i':'#/./#/#/#/#/#','j':'.#/../.#/.#/.#/.#/.#/.#/#.','k':'#.../#.../#..#/#.#./##../#.#./#..#','l':'#/#/#/#/#/#/#','m':'...../...../####./#.#.#/#.#.#/#.#.#/#.#.#',
'n':'..../..../###./#..#/#..#/#..#/#..#','o':'..../..../.##./#..#/#..#/#..#/.##.','p':'..../..../###./#..#/#..#/#..#/###./#.../#...','q':'..../..../.###/#..#/#..#/#..#/.###/...#/...#',
'r':'.../.../#.#/##./#../#../#..','s':'..../..../.###/#.../.##./...#/###.','t':'#../#../###/#../#../#../.##','u':'..../..../#..#/#..#/#..#/#..#/.###','v':'...../...../#...#/#...#/.#.#./.#.#./..#..',
'w':'...../...../#.#.#/#.#.#/#.#.#/#.#.#/.#.#.','x':'..../..../#..#/#..#/.##./#..#/#..#','y':'..../..../#..#/#..#/#..#/#..#/.###/...#/.##.','z':'..../..../####/...#/.##./#.../####',
'A':'.###./#...#/#...#/#####/#...#/#...#/#...#','B':'####./#...#/#...#/####./#...#/#...#/####.','C':'.###/#.../#.../#.../#.../#.../.###','D':'####./#...#/#...#/#...#/#...#/#...#/####.',
'E':'####/#.../#.../###./#.../#.../####','F':'####/#.../#.../###./#.../#.../#...','G':'.####/#..../#..../#..##/#...#/#...#/.####','H':'#...#/#...#/#...#/#####/#...#/#...#/#...#',
'I':'#/#/#/#/#/#/#','J':'...#/...#/...#/...#/...#/#..#/.##.','K':'#..#/#..#/#.#./##../#.#./#..#/#..#','L':'#.../#.../#.../#.../#.../#.../####','M':'#...#/##.##/#.#.#/#.#.#/#...#/#...#/#...#',
'N':'#...#/##..#/##..#/#.#.#/#..##/#..##/#...#','O':'.###./#...#/#...#/#...#/#...#/#...#/.###.','P':'####./#...#/#...#/####./#..../#..../#....','Q':'.###./#...#/#...#/#...#/#.#.#/#..#./.##.#',
'R':'####./#...#/#...#/####./#.#../#..#./#...#','S':'.####/#..../#..../.###./....#/....#/####.','T':'#####/..#../..#../..#../..#../..#../..#..','U':'#...#/#...#/#...#/#...#/#...#/#...#/.###.',
'V':'#...#/#...#/#...#/#...#/.#.#./.#.#./..#..','W':'#...#/#...#/#...#/#.#.#/#.#.#/##.##/#...#','X':'#...#/#...#/.#.#./..#../.#.#./#...#/#...#','Y':'#...#/#...#/.#.#./..#../..#../..#../..#..','Z':'#####/....#/...#./..#../.#.../#..../#####',
'0':'.##./#..#/#..#/#..#/#..#/#..#/.##.','1':'.#/##/.#/.#/.#/.#/.#','2':'###./...#/...#/.##./#.../#.../####','3':'###./...#/...#/.##./...#/...#/###.','4':'#..#/#..#/#..#/####/...#/...#/...#',
'5':'####/#.../###./...#/...#/...#/###.','6':'.##./#.../#.../###./#..#/#..#/.##.','7':'####/...#/..#./..#./.#../.#../.#..','8':'.##./#..#/#..#/.##./#..#/#..#/.##.','9':'.##./#..#/#..#/.###/...#/...#/.##.',
'.':'./././././././#',',':'../../../../../../.#/#.',':':'././#/./././#',"'":'#/#/./././.','-':'.../.../.../###','+':'...../..#../..#../#####/..#../..#..','%':'##..#/##.#./...#./..#../.#.../.#.##/#..##',
'(':'.#/#./#./#./#./#./.#',')':'#./.#/.#/.#/.#/.#/#.','/':'..#/..#/.#./.#./.#./#../#..','!':'#/#/#/#/#/./#','?':'###./...#/...#/.##./.#../..../.#..','<':'.../..#/.#./#../.#./..#','>':'.../#../.#./..#/.#./#..',
'&':'.##../#..#./#.#../.#.../#.#.#/#..#./.##.#','"':'#.#/#.#',' ':'.../...'}
SMALL['.']='./././././././'[:12]+'#'
def small(ch):
    rows=SMALL[ch].split('/'); w=max(map(len,rows)); rows=[r.ljust(w,'.') for r in rows]+['.'*w]*(9-len(rows))
    return [[int(c=='#') for c in r] for r in rows[:9]]

ALL='ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789'; MARKS=".,:-!'+%/? "
FONTS={'Huge':(23,28,6.5,4),'Large':(15.5,16,4,2),'Bold':(9.6,10,2.5,2)}  # how wide a letter is, how tall, its upright strokes, its level ones
def font(name): return {ch:glyph(ch,*FONTS[name]) for ch in ALL+MARKS}

# ---- the logo: THIRD over STRIKE in gold, SOLO EDITION on a band under them; each narrower than STRIKE and exactly on the picture's middle ----
LOGO={'black':'0B0618','key':'FFFFFF','band':('A678F5','6D35C9','5B2AAE','3E1A80'),'text':'FFFFFF',  # (the menus' palette: solo_look.ini)
      'third':('FFFFFF','FFFFFF','E6E0FA','B9ACE6'),'strike':('FFFBD8','FFF08A','FFD83A','FFB41E','FF8A1C','F2601E')}
def rgb(s): return tuple(int(s[i:i+2],16) for i in (0,2,4))
def logo(look=LOGO):
    W,H=206,86; img={}
    def word(text,x,y,size,gap):  # {pixel: cover 1-3}
        px={}
        for ch in text:
            adv,rows=glyph(ch,*size)
            for j,r in enumerate(rows):
                for i,c in enumerate(r):
                    if c: px[(x+i,y+j)]=max(c,px.get((x+i,y+j),0))
            x+=adv+gap
        return px,x-gap
    def mix(a,b,t): return tuple(int(p+(q-p)*t+.5) for p,q in zip(a,b))
    def grow(s,near): return s|{(x+dx,y+dy) for x,y in s for dx,dy in near}
    near4=((1,0),(-1,0),(0,1),(0,-1)); near8=near4+((1,1),(-1,1),(1,-1),(-1,-1))
    black,red,white=rgb(look['black']),rgb(look['band'][1]),rgb(look['text'])
    def centred(text,y,size,gap):  # (by what is drawn of it: as much picture left of its first pixel as right of its last)
        px,_=word(text,0,y,size,gap); xs=[x for x,_ in px]; by=(W-1-min(xs)-max(xs)+1)//2
        return {(x+by,y_):c for (x,y_),c in px.items()},0
    small,sr=centred('THIRD',4,(19,18,4.8,3),7)
    big,br=centred('STRIKE',28,(28,36,8,5),5)
    for face,y0,h_,shades in ((small,4,18,look['third']),(big,28,36,look['strike'])):
        solid=set(face); line=grow(solid,near8); key=grow(line,near4) if face is big else set()
        for n in range(1,4 if face is big else 3):
            for x,y in (key or line): img[(x+n,y+n)]=black
        for q in key: img[q]=rgb(look['key'])
        for q in line: img[q]=black
        cs=[rgb(c) for c in shades]
        for (x,y),c in face.items():
            t=(y-y0)*len(cs)/h_; k=min(int(t),len(cs)-1)
            if k and int((y-1-y0)*len(cs)/h_)<k and x&1: k-=1
            img[(x,y)]=mix(black,cs[k],(0,.36,.68,1)[c])
        if face is big:
            for (x,y),c in face.items():
                if c==3 and (x,y-1) not in face: img[(x,y)]=rgb('FFFBEA')
    # SOLO EDITION on its band
    face,_=centred('SOLO EDITION',72,(6.6,8,2,1.6),2); xs=[x for x,_ in face]; tall=14; ty=69; side=4
    lean=lambda y: int((tall-1-y)*SLANT); wide=max(xs)-min(xs)+1+2*side; tx=(W-wide-lean(0)+1)//2
    for dark in (1,0):
        for y in range(tall):
            for x in range(wide):
                q=(tx+x+lean(y),ty+y)
                if dark: img[(q[0]+2,q[1]+2)]=black
                else: img[q]=rgb(look['band'][0]) if y==0 else rgb(look['band'][3]) if y==tall-1 else red if y<9 or (y==9 and q[0]&1) else rgb(look['band'][2])
    for q,c in face.items(): img[q]=mix(red,white,(0,.36,.68,1)[c])
    return W,H,{p:c for p,c in img.items() if 0<=p[0]<W and 0<=p[1]<H}

def esc(c): return "\\'" if c=="'" else c
def write(port):
    w,h,img=logo(); pal=sorted(set(img.values())); KEYS=''.join(chr(c) for c in range(48,127) if chr(c) not in '\\?'); assert len(pal) <= len(KEYS), len(pal)
    with open(os.path.join(port,'solo_logo.inc'),'w',newline='\n') as f:
        f.write("// SPDX-License-Identifier: GPL-3.0-only\n// solo: the Solo Edition's logo (original art). Made by assets/solo/make_menu_art.py: change it there. '.' clear, else a colour by its place in kLogoKeys\n")
        f.write(f'constexpr int kLogoWidth = {w}, kLogoHeight = {h};\nconstexpr uint32_t kLogoColours[] = {{'+', '.join('0x%02X%02X%02X'%c for c in pal)+'};\nconstexpr char kLogoKeys[] = "'+KEYS[:len(pal)]+'";\nconstexpr const char *kLogo[] = {\n')
        for y in range(h): f.write('    "'+''.join(KEYS[pal.index(img[(x,y)])] if (x,y) in img else '.' for x in range(w))+'",\n')
        f.write('};\n')
if __name__=='__main__':
    here=os.path.dirname(os.path.abspath(__file__)); write(os.path.join(here,'..','..','cps3recomp','port'))
    if len(sys.argv)>1:
        from PIL import Image
        im=Image.new('RGB',(400,290),(44,18,8))
        w,h,l=logo()
        for (x,y),c in l.items(): im.putpixel((x+4,y+4),c)
        def say(gl,text,x,y,gap):
            for c in text:
                adv,rows=gl[c]
                for j,r in enumerate(rows):
                    for i,b in enumerate(r):
                        if b and x+i<400:
                            o=im.getpixel((x+i,y+j)); t=(0,.36,.68,1)[b]; im.putpixel((x+i,y+j),tuple(int(p+(255-p)*t) for p in o))
                x+=adv+gap
        L,B,S=font('Large'),font('Bold'),{c:(len(small(c)[0]),[[3*b for b in r] for r in small(c)]) for c in SMALL}
        for i,t in enumerate(('ABCDEFGHIJKLMNOPQRS','TUVWXYZ0123456789','ARCADE TRAINING QUIT','OPTIONS .,:-!\'+%/?')): say(L,t,4,104+i*20,2)
        for i,t in enumerate(('ABCDEFGHIJKLMNOPQRSTUVWXYZ .,:-!\'+%/?','0123456789 SCREEN LOOK FULL SCREEN 80%','LEAVE THIS FIGHT? MOVE LIST CHARACTER')): say(B,t,4,190+i*14,1)
        for i,t in enumerate(('Practice with no clock, on a partner who does what you say.','Shown facing right: turn left and right around when you face left.')): say(S,t,4,240+i*12,1)
        im.resize((1600,1160),Image.NEAREST).save(sys.argv[1])
