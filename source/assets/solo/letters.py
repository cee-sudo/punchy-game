# SPDX-License-Identifier: GPL-3.0-only
# solo: draws the menus' lettering (original art: blade-cut capitals, made to go with the logo's) and writes it as
# cps3recomp/port/solo_letters.inc. Run it again after a change: python letters.py [PREVIEW.png]
# A letter is polygons on a grid 100 high, y down, as seen on the screen (the picture's pixels are taller than wide: SQ)
import os, sys
from PIL import Image, ImageDraw
from make_menu_art import SMALL, small, esc
def bez(*p,n=10):
    out=[]
    for i in range(n+1):
        t=i/n; q=[tuple(map(float,a)) for a in p]
        while len(q)>1: q=[((1-t)*a[0]+t*b[0],(1-t)*a[1]+t*b[1]) for a,b in zip(q,q[1:])]
        out.append(q[0])
    return out
class G:
    def __init__(s): s.ops=[]
    def add(s,*p): s.ops.append((1,list(p)))
    def cut(s,*p): s.ops.append((0,list(p)))
V=25; H=18  # uprights, level strokes
def stem(g,x,y0=0,y1=100,v=V,top=5,foot=12): g.add((x,y0+top),(x+v,y0),(x+v-1,y1-foot),(x+1,y1))   # an upright: cut to a point at its foot
def bar(g,x0,x1,y,h=H,tip=9,up=4): g.add((x0,y),(x1,y-up),(x1-tip,y+h*.62),(x0,y+h))             # a level stroke: a blade to the right
def bowl(g,x0,x1,y0,y1,v=V,h=H,left=False):
    m=(y0+y1)/2; r=(y1-y0)
    g.add((x0,y0),*bez((x0+(x1-x0)*.35,y0),(x1-4,y0),(x1,y0+r*.22),(x1,m)),*bez((x1,m),(x1-1,y1-r*.2),(x0+(x1-x0)*.75,y1-2),(x0,y1)))
    g.cut((x0-1,y0+h),*bez((x0+(x1-x0)*.3,y0+h),(x1-v,y0+h),(x1-v,y0+h+3),(x1-v,m)),*bez((x1-v,m),(x1-v,y1-h-2),(x0+(x1-x0)*.5,y1-h),(x0-1,y1-h*.9)))
def ring(g,w,v=V,h=H,y0=0,y1=100):
    m=(y0+y1)/2; r=y1-y0
    g.add(*bez((0,m+4),(0,y0+r*.16),(w*.22,y0),(w*.62,y0)),*bez((w*.62,y0),(w*.92,y0),(w,y0+r*.2),(w,m-4)),*bez((w,m-4),(w,y1-r*.16),(w*.78,y1),(w*.38,y1)),*bez((w*.38,y1),(w*.08,y1),(0,y1-r*.2),(0,m+4)))
    g.cut(*bez((v,m+4),(v,y0+h+r*.06),(w*.42,y0+h),(w*.58,y0+h)),*bez((w*.62,y0+h),(w-v,y0+h),(w-v,y0+h+r*.1),(w-v,m-4)),*bez((w-v,m-4),(w-v,y1-h-r*.06),(w*.58,y1-h),(w*.42,y1-h)),*bez((w*.38,y1-h),(v,y1-h),(v,y1-h-r*.1),(v,m+4)))
def letter(c):
    g=G(); W=66
    if c=='A':
        W=74; g.add((0,100),(33,0),(57,-2),(27,84)); g.add((34,0),(58,-2),(76,88),(51,100)); bar(g,20,62,58,16,0,2)
    elif c=='B': stem(g,0); bowl(g,10,62,0,54); bowl(g,10,67,44,97); W=67
    elif c=='C':
        W=66; ring(g,70); g.cut((44,20),(90,10),(90,84),(44,79)); g.add((38,0),(70,-3),(60,21),(40,18)); g.add((38,82),(68,74),(62,92),(40,100))
    elif c=='D': stem(g,0); bowl(g,8,70,0,97); W=70
    elif c=='E': stem(g,0); bar(g,8,66,0,18); bar(g,8,56,41,17); bar(g,8,66,82,18); W=62
    elif c=='F': stem(g,0,foot=16); bar(g,8,66,0,18); bar(g,8,56,42,17); W=58
    elif c=='G':
        W=70; ring(g,72); g.cut((46,20),(90,12),(90,48),(46,48)); g.add((40,0),(72,-3),(62,21),(42,18)); g.add((40,46),(74,44),(71,86),(60,96),(47,84),(48,62),(38,62))
    elif c=='H': stem(g,0); stem(g,47); bar(g,10,60,41,18,0,2); W=72
    elif c=='I': stem(g,0); W=25
    elif c=='J': 
        W=56; g.add((31,4),(56,0),*bez((55,60),(54,100),(30,100),(18,100)),*bez((18,100),(0,100),(-2,84),(0,66)),(22,60),*bez((22,72),(22,82),(31,86),(31,64)))
    elif c=='K': stem(g,0); g.add((46,2),(76,-4),(40,46),(22,60),(20,40)); g.add((24,46),(44,36),(76,96),(48,100)); W=70
    elif c=='L': stem(g,0,foot=0); bar(g,8,64,81,19); W=58
    elif c=='M': g.add((0,100),(6,4),(30,0),(23,88)); g.add((8,2),(32,0),(50,56),(44,84)); g.add((66,2),(90,-2),(52,84),(44,60)); g.add((64,4),(90,-2),(93,88),(69,100)); W=92
    elif c=='N': g.add((0,100),(0,5),(24,0),(23,88)); g.add((2,4),(27,0),(74,96),(50,100)); g.add((50,4),(75,0),(74,97),(51,80)); W=74
    elif c=='O': W=74; ring(g,74)
    elif c=='P': stem(g,0,foot=16); bowl(g,10,66,0,62); W=64
    elif c=='Q': W=76; ring(g,74); g.add((36,62),(58,62),(84,103),(56,97))
    elif c=='R': stem(g,0); bowl(g,10,66,0,58); g.add((24,52),(50,50),(78,102),(50,96)); W=68
    elif c=='S':
        W=64; g.add((70,-4),(58,20),*bez((44,18),(26,17),(24,30),(40,36)),*bez((40,36),(70,46),(74,66),(56,84)),*bez((56,84),(40,100),(16,100),(-6,106)),(6,80),*bez((24,80),(40,82),(46,70),(30,62)),*bez((30,62),(2,52),(-4,34),(12,16)),*bez((12,16),(26,2),(48,0),(70,-4)))
    elif c=='T': g.add((-4,4),(74,-4),(62,16),(-6,21)); g.add((21,8),(47,4),(44,88),(23,100)); W=66
    elif c=='U': g.add((0,4),(25,0),*bez((25,56),(25,78),(30,83),(38,83)),*bez((38,83),(48,83),(48,74),(48,56)),(48,4),(73,0),*bez((73,60),(73,92),(56,100),(36,100)),*bez((36,100),(8,100),(0,90),(0,60))); W=73
    elif c=='V': g.add((-2,5),(23,0),(42,68),(34,104)); g.add((52,2),(78,-4),(34,104),(28,72)); W=70
    elif c=='W': g.add((-2,5),(22,0),(31,64),(24,100)); g.add((40,20),(56,16),(24,100),(24,66)); g.add((40,20),(58,14),(65,64),(56,100)); g.add((78,2),(104,-4),(56,100),(54,64)); W=97
    elif c=='X': g.add((0,4),(28,0),(76,96),(48,100)); g.add((48,4),(78,-4),(24,96),(-4,104)); W=72
    elif c=='Y': g.add((-2,5),(24,0),(46,46),(34,66)); g.add((50,2),(78,-4),(44,64),(22,60)); g.add((23,48),(47,44),(46,88),(24,100)); W=70
    elif c=='Z': g.add((2,3),(70,-3),(68,14),(34,82),(6,82),(40,20),(0,21)); g.add((2,82),(68,78),(58,98),(-4,100)); W=66
    elif c=='0': W=64; ring(g,64)
    elif c=='1': g.add((2,14),(22,0),(38,-2),(37,88),(13,100),(13,24),(-2,30)); W=38
    elif c=='2': W=64; g.add((0,24),*bez((6,4),(24,0),(36,0)),*bez((36,0),(68,0),(68,34),(48,54)),(26,80),(68,78),(58,98),(-4,100),(-2,84),*bez((32,52),(44,38),(44,19),(32,19)),*bez((32,19),(24,19),(22,24),(20,32)))
    elif c=='3': W=63; g.add((2,2),(64,-3),(62,14),(42,38),*bez((66,40),(74,72),(56,88),),*bez((56,88),(42,102),(16,100),(-3,96)),(4,78),*bez((22,82),(40,80),(41,68)),*bez((41,68),(41,56),(30,54),(16,55)),(16,42),(34,19),(0,20))
    elif c=='4': W=68; g.add((34,2),(60,-3),(26,58),(74,55),(64,74),(-2,77),(-2,60)); g.add((38,34),(62,28),(61,88),(38,100))
    elif c=='5': W=64; g.add((8,2),(66,-3),(56,16),(29,19),(28,34),*bez((60,30),(74,56),(58,82)),*bez((58,82),(46,100),(18,100),(-3,97)),(4,78),*bez((24,82),(42,80),(42,64)),*bez((42,64),(42,50),(22,50),(4,56)))
    elif c=='6': W=65; ring(g,65,y0=36); g.add((44,-3),(60,8),*bez((36,18),(26,30),(25,66)),(0,66),*bez((0,36),(10,8),(44,-3)))
    elif c=='7': W=62; g.add((0,3),(68,-3),(66,14),(34,88),(8,100),(40,20),(-2,22))
    elif c=='8': W=65; ring(g,60,y0=0,y1=54); g2=letter('6o')[0]; g.ops=[(k,[(x+2,y) for x,y in p]) for k,p in g.ops]+g2.ops
    elif c=='6o': ring(g,65,y0=42)
    elif c=='9': W=65; a,_=letter('6'); g.ops=[(k,[(65-x,97-y) for x,y in p]) for k,p in a.ops]
    elif c=='.': g.add((0,78),(24,76),(22,96),(0,100)); W=24
    elif c==',': g.add((4,70),(28,68),(20,88),(-4,104)); W=24
    elif c==':': g.add((0,26),(24,24),(22,46),(0,48)); g.add((0,78),(24,76),(22,96),(0,100)); W=24
    elif c=='-': bar(g,0,44,42,19,8,3); W=40
    elif c=='+': g.add((0,42),(56,40),(56,58),(0,60)); g.add((19,20),(38,18),(38,80),(19,82)); W=56
    elif c=='!': g.add((2,3),(30,-3),(20,66),(4,68)); g.add((0,79),(23,77),(21,97),(-1,100)); W=26
    elif c=="'": g.add((2,2),(24,-2),(12,36),(2,38)); W=20
    elif c=='/': g.add((36,0),(56,-2),(18,100),(-2,102)); W=50
    elif c=='?': W=60; g.add((0,24),*bez((6,4),(24,0),(34,0)),*bez((34,0),(68,0),(68,36),(46,48)),(42,68),(20,70),(22,46),*bez((42,38),(42,19),(30,19)),*bez((30,19),(22,19),(22,24),(20,33))); g.add((17,79),(40,77),(38,97),(16,100))
    elif c=='%': W=90; ring(g,38,14,12,0,46); r=G(); ring(r,38,14,12,52,98); g.ops+= [(k,[(x+52,y) for x,y in p]) for k,p in r.ops]; g.add((62,0),(78,-2),(30,100),(14,102))
    elif c==' ': W=34
    return g,W
ALL="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,:-!'+%/? "
SQ=9/7; SLANT=.26; OVER=5  # (OVER: how far letters reach over the top of their 100, and under its foot)
FACES={'Huge':(28,1.0),'Large':(17,1.0),'Bold':(11,1.0)}  # lines, how wide
def glyph(c,tall,wide,ss=16):  # how far on the next one is, and its lines of 0-3; a letter begins one pixel in
    from PIL import ImageChops
    g,W=letter(c); k=tall/(100+OVER*1.6); sx=k*SQ*wide; w=int(W*sx+tall*SLANT*SQ)+6
    im=Image.new('L',(w*ss,tall*ss),0)
    def P(p): return [((1+x*sx+(100-y)*k*SLANT*SQ)*ss,(OVER+y)*k*ss) for x,y in p]
    group=Image.new('L',im.size,0); d=ImageDraw.Draw(group)  # (a stroke with its own holes: one's hole is not in another)
    for kind,p in g.ops:
        if kind: im=ImageChops.lighter(im,group); group=Image.new('L',im.size,0); d=ImageDraw.Draw(group); d.polygon(P(p),fill=255)
        else:
            d.polygon(P(p),fill=0)
            if c in 'CG': ImageDraw.Draw(im).polygon(P(p),fill=0)
    im=ImageChops.lighter(im,group).resize((w,tall),Image.BOX); px=im.load()
    rows=[[0 if px[x,y]<50 else 1 if px[x,y]<108 else 2 if px[x,y]<172 else 3 for x in range(w)] for y in range(tall)]
    while len(rows[0])>1 and all(r[-1]==0 for r in rows): rows=[r[:-1] for r in rows]
    return round(W*sx),rows
if __name__=='__main__':
    here=os.path.dirname(os.path.abspath(__file__)); fonts={n:{c:glyph(c,*f) for c in ALL} for n,f in FACES.items()}
    fonts['Small']={c:(len(small(c)[0]),[[3*b for b in r] for r in small(c)]) for c in SMALL}
    with open(os.path.join(here,'..','..','cps3recomp','port','solo_letters.inc'),'w',newline='\n') as f:
        f.write("// SPDX-License-Identifier: GPL-3.0-only\n// solo: the menus' own lettering. Made by assets/solo/letters.py: change it there. A letter: how far on the next one is, and\n// its lines: 0 clear to 3 full (1 and 2: the edges of its curves)\n")
        f.write('struct Letter { char c; uint8_t width; const char *lines[28]; };\n')
        for n,glyphs in fonts.items():
            f.write(f'constexpr Letter k{n}[] = {{\n')
            for c,(adv,d) in sorted(glyphs.items()): f.write("    {'%s', %d, {%s}},\n"%(esc(c),adv,', '.join('"%s"'%''.join(map(str,r)) for r in d)))
            f.write('};\n')
