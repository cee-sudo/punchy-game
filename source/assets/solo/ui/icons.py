"""The pause menus' small symbols, a row's name -> its picture (the user, 2026-12-31: "human beings recognize symbols and color way better than text ... symbols
should accompany them").  python assets/solo/ui/icons.py [PICTURE.png]   writes cps3recomp/port/solo_icons.inc
15 x 12 dots at most (a menu's dot is taller than wide: 15 x 12 looks square). W paper, K dark, - grey, R red, O orange, Y yellow, G green, B blue.
Blue is you, green is the partner, as the rings round the chosen fighters are."""
import sys; from pathlib import Path
A = {}
def icon(names, art, **swap):
    rows = art.split(); w = max(map(len, rows)); assert w <= 15 and len(rows) <= 12, (names, w, len(rows)); rows = [(r.ljust(w, ".")).center(15, ".") if w < 15 else r.ljust(15, ".") for r in rows]
    t = (12 - len(rows)) // 2; rows = ["." * 15] * t + rows + ["." * 15] * (12 - len(rows) - t)
    for n in names.split("|"): A[n] = ["".join(swap.get(c, c) for c in r) for r in rows]
icon("RESET|RESTART MATCH", "....YYYYYY.Y... ...YY....YYYY.. ..YY......YYY.. ..Y......YYYY.. .YY............ .YY............ .YY..........YY ..Y..........YY ..YY........YY. ...YY......YY.. ....YYYYYYYY... ......YYYY.....")
icon("MOVE LIST", "WWWWWWWWWWW WWWWWWWWWWW WRRWKKKKKWW WRRWWWWWWWW WWWWWWWWWWW WBBWKKKKKWW WBBWWWWWWWW WWWWWWWWWWW WYYWKKKKKWW WYYWWWWWWWW WWWWWWWWWWW")
icon("SPEED", "....GGYYYOO.... ..GGG.....OOO.. .GG.........RR. .G.......W...R. GG......WW...RR GG.....WW....RR G.....WWW.....R G.....WWW.....R")
R = [".......#......#", ".....###....###", "...#####..#####", ".######.######.", "...#####..#####", ".....###....###", ".......#......#"]
icon("REWIND", " ".join(R).replace("#", "B")); icon("SKIP THE WAIT", "G......G.....WW GGG....GGG...WW GGGGG..GGGGG.WW GGGGGG.GGGGGGWW GGGGG..GGGGG.WW GGG....GGG...WW G......G.....WW")
icon("SAVE A SPOT", "..RRRRRRR.. .RRRRRRRRR. .RRRWWWRRR. .RRRWWWRRR. .RRRWWWRRR. .RRRRRRRRR. ..RRRRRRR.. ...RRRRR... ....RRR.... .....R..... ..-------..")
icon("CHANGE FIGHTERS", "...BBB...GGG... ...BBB...GGG... ...BBB...GGG... ..BBBBB.GGGGG.. .BBBBBB.GGGGGG. .BBBBBB.GGGGGG. ............... ..W.........W.. .WWWWWWWWWWWWW. ..W.........W..")
icon("OPTIONS", "......---...... ..--..---..--.. ..-----------.. ...---------... ...---...---... .----.....----. .----.....----. ...---...---... ...---------... ..-----------.. ..--..---..--.. ......---......")
icon("MAIN MENU", ".......O....... .....OOOOO..... ...OOOOOOOOO... .OOOOOOOOOOOOO. ...WWWWWWWWW... ...WWWWWWWWW... ...WWWKKKWWW... ...WWWKKKWWW... ...WWWKKKWWW...")
icon("BACK TO THE MAP", "....BBBBBBB.... ..BBBGGGBBBBB.. .BBBGGGGGBBBBB. .BBGGGGGBBGGBB. .BBBGGGBBGGGGB. .BBBBGGBBGGGBB. .BBBBBGBBBGBBB. ..BBBBGGBBBBB.. ....BBBBBBB....")
icon("SHOW ME", ".....WWWWW..... ...WWWWWWWWW... ..WWWWBBBWWWW.. .WWWWBBKBBWWWW. .WWWWBKKKBWWWW. .WWWWBBKBBWWWW. ..WWWWBBBWWWW.. ...WWWWWWWWW... .....WWWWW.....")
icon("DRILL", "....RRRRRRR.... ..RRRWWWWWRRR.. ..RWWWWWWWWWR.. .RRWWRRRRRWWRR. .RWWWRRRRRWWWR. .RWWWRRRRRWWWR. .RRWWRRRRRWWRR. ..RWWWWWWWWWR.. ..RRRWWWWWRRR.. ....RRRRRRR....")
icon("ACTION", "...GGG... ...GGG... ...GGG... .GGGGGGG. GGGGGGGGG GG.GGG.GG GG.GGG.GG ...GGG... ..GG.GG.. ..GG.GG.. .GG...GG. .GG...GG.")
icon("LEVEL", "............RR ............RR ........OO..RR ........OO..RR ....YY..OO..RR ....YY..OO..RR GG..YY..OO..RR GG..YY..OO..RR")
SHIELD = "WWWWWWWWWWW WBBBBBBBBBW WBBBBBBBBBW WBBBBBBBBBW WBBBBBBBBBW WBBBBBBBBBW .WBBBBBBBW. .WBBBBBBBW. ..WBBBBBW.. ...WBBBW... ....WWW...."
icon("BLOCK", SHIELD); icon("BLOCK INFO", "WWWWWWWWWWW WBBBBBBBBBW WBBBYYYBBBW WBBBBBBBBBW WBBBYYYBBBW WBBBYYYBBBW .WBBYYYBBW. .WBBYYYBBW. ..WBBBBBW.. ...WBBBW... ....WWW....")
FLASH = ".......B....... .B.....B.....B. ..BB..BBB..BB.. ...BBBBWBBBB... ....BBWWWBB.... .BBBBWWWWWBBBB. ....BBWWWBB.... ...BBBBWBBBB... ..BB..BBB..BB.. .B.....B.....B. .......B......."
icon("PARRY", FLASH); icon("RED PARRY", FLASH, B="R")
icon("GET UP", "......G...... ....GGGGG.... ..GGGGGGGGG.. .....GGG..... .....GGG..... .....GGG..... ............. WW.WWWWWWWWWW WW.WWWWWWWWWW")
icon("ESCAPE THROWS", "..WWWWW........ .WW...WW..Y.... .W.....W.Y..Y.. .W.....W...Y... .WW............ ..WWW.....WWW.. ............WW. ...Y...W.....W. ..Y..Y.W.....W. ....Y..WW...WW. ........WWWWW..")
icon("WHEN DIZZY|THEIR STUN", ".....Y......... .....Y.......Y. ...YYYYY....YYY ....YYY......Y. ...YY.YY....... ............... .Y.......Y..... YYY......Y..... .Y.....YYYYY... ........YYY.... .......YY.YY...")
icon("COUNT TRIES", ".WW.WW.WW.WW.OO .WW.WW.WW.WWOO. .WW.WW.WW.OOO.. .WW.WW.WWOOW... .WW.WW.OOOWW... .WW.WWOOW.WW... .WW.OOOWW.WW... .WWOOW.WW.WW... .OOOWW.WW.WW... OOW.WW.WW.WW...")
icon("HIT BACK", "....R.......... ...RR.......... ..RRRRRRRRRR... .RRRRRRRRRRRR.. ..RRRRRRRRRRRR. ...RR......RRR. ....R.......RR. ............RR. ...........RRR. ...RRRRRRRRRR.. ...RRRRRRRRR...")
icon("MOVE", ".......O....... ......OO....... ......OOO..O... ...O..OOOO.OO.. ...OO.OOOOOOO.. ..OOOOOOYOOOOO. ..OOOOOYYYOOOO. ..OOOOYYYYYOOO. ..OOOOYYWYYOOO. ...OOOYWWWYOO.. ....OOOWWWOO... ......OOOO.....")
icon("STRENGTH", "..RR.......RR.. ..RR.......RR.. RRRR.......RRRR RRRRWWWWWWWRRRR RRRRWWWWWWWRRRR RRRR.......RRRR ..RR.......RR.. ..RR.......RR..")
icon("DELAY|PAUSE BETWEEN", "WWWWWWWWWWW .W.......W. .WYYYYYYYW. ..WYYYYYW.. ...WYYYW... ....WYW.... ...W.Y.W... ..W..Y..W.. .W..YYY..W. .WYYYYYYYW. WWWWWWWWWWW")
icon("HOW OFTEN", "WWWWWWWWWWW WWWWWWWWWWW WKKWWWWWKKW WKKWWWWWKKW WWWWWWWWWWW WWWWRRRWWWW WWWWRRRWWWW WWWWWWWWWWW WKKWWWWWKKW WKKWWWWWKKW WWWWWWWWWWW")
icon("RECORD|RECORD AGAIN", "....RRRRR.... ..RRRRRRRRR.. .RRRRRRRRRRR. RRRRRRRRRRRRR RRRRRRRRRRRRR RRRRRRRRRRRRR RRRRRRRRRRRRR .RRRRRRRRRRR. ..RRRRRRRRR.. ....RRRRR....")
icon("SLOT", "WWWWWWWWWWWWW WOOOOOOOOOOOW WOOOOOOOOOOOW WWWWWWWWWWWWW WWKKKWWWKKKWW WWK.KWWWK.KWW WWKKKWWWKKKWW WWWWWWWWWWWWW WWW-------WWW")
icon("PLAY", "GG......... GGGG....... GGGGGG..... GGGGGGGG... GGGGGGGGGG. GGGGGGGGGG. GGGGGGGG... GGGGGG..... GGGG....... GG.........")
icon("ERASE SLOT", "...RRRRR... RRRRRRRRRRR ........... .RRRRRRRRR. .RKRKRKRKR. .RKRKRKRKR. .RKRKRKRKR. .RKRKRKRKR. .RKRKRKRKR. .RRRRRRRRR.")
HEART = ".RRRR...RRRR. RRRRRR.RRRRRR RRRRRRRRRRRRR RRRRRRRRRRRRR RRRRRRRRRRRRR RRRRRRRRRRRRR .RRRRRRRRRRR. ..RRRRRRRRR.. ...RRRRRRR... ....RRRRR.... .....RRR..... ......R......"
icon("YOUR HEALTH", HEART, R="B"); icon("THEIR HEALTH", HEART, R="G")
icon("REFILL HEALTH", ".RRRR...RRRR. RRRRRR.RRRRRR RRRRRWWWRRRRR RRRRRWWWRRRRR RRRWWWWWWWRRR RRRWWWWWWWRRR .RRRRWWWRRRR. ..RRRWWWRRR.. ...RRRRRRR... ....RRRRR.... .....RRR..... ......R......")
icon("DAMAGE", ".RRRR...RRRR. RRRRRK.RRRRRR RRRRRRKRRRRRR RRRRRKKRRRRRR RRRRKKRRRRRRR RRRRRKKRRRRRR .RRRRRKKRRRR. ..RRRRKRRRR.. ...RRKKRRR... ....RRKRR.... .....RRR..... ......R......")
BOLT = ".....BBBB ....BBBB. ...BBBB.. ..BBBB... .BBBBBBBB BBBBBBBB. ....BBB.. ...BBB... ..BBB.... .BB...... .B......."
icon("YOUR SUPER", BOLT); icon("THEIR SUPER", BOLT, B="G")
icon("ENDLESS SUPER", "..YYYY...YYYY.. .YYYYYY.YYYYYY. YYY..YYYYY..YYY YY.....Y.....YY YY.....Y.....YY YYY..YYYYY..YYY .YYYYYY.YYYYYY. ..YYYY...YYYY..")
icon("YOUR BUTTONS", "..WWW....RRRRR. ..WWW...RRRRRRR WWWWWWW.RRRRRRR WWWWWWW.RRRRRRR WWWWWWW.RRRRRRR ..WWW...RRRRRRR ..WWW....RRRRR.")
icon("HIT BOXES", "RRRRRRRRR...... R.......R...... R.......R...... R....BBBBBBBBBB R....B..R.....B R....B..R.....B RRRRRBRRR.....B .....B........B .....B........B .....BBBBBBBBBB")
icon("BAR NUMBERS", ".WW...WWW..WWW. ..W.....W....W. ..W...WWW..WWW. ..W...W......W. .WWW..WWW..WWW. ............... WWWWWWWWWWWWWWW WGGGGGGGGGKKKKW WGGGGGGGGGKKKKW WWWWWWWWWWWWWWW")
icon("CHARGE TIMER", "WWWWWWWWWWWWW.. WKKKKKKKKKKKW.. WKGGKGGKGGKKWWW WKGGKGGKGGKKWWW WKGGKGGKGGKKWWW WKGGKGGKGGKKWWW WKKKKKKKKKKKW.. WWWWWWWWWWWWW..")
icon("PARRY TIMING", "....WWW.... .....W..... ..WWWWWWW.. .WWKKKKKWW. WWKKKBKKKWW WKKKKBKKKKW WKKKKBKKKKW WKKKKBBBKKW WWKKKKKKKWW .WWKKKKKWW. ..WWWWWWW..")
icon("MOVE TIMELINE", "GGGG.RRR.BBBBBB GGGG.RRR.BBBBBB GGGG.RRR.BBBBBB GGGG.RRR.BBBBBB ............... GGGGGGG.RR.BBBB GGGGGGG.RR.BBBB GGGGGGG.RR.BBBB GGGGGGG.RR.BBBB")
icon("MOVE SPEED", "........O..... .WWW....OO.... ....OOOOOOO... WWW.OOOOOOOO.. ....OOOOOOOOO. WWW.OOOOOOOO.. ....OOOOOOO... .WWW....OO.... ........O.....")
if __name__ == "__main__":
    out = Path(__file__).resolve().parents[3] / "cps3recomp/port/solo_icons.inc"
    out.write_text("// solo: the pause menus' symbols. Made by assets/solo/ui/icons.py: not edited by hand\n" + "".join('{"%s", {%s}},\n' % (n, ", ".join('"%s"' % r for r in a)) for n, a in A.items()), encoding="utf8", newline="\n"); print(len(A), "symbols")
