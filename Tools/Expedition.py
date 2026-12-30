"""後半14面の地形を、固定飛行軸から独立した断面で構築する。座標は x, y, +s。"""
import math
import random
import re
from pathlib import Path

from FlightDatum import HEIGHT


ROUTE = Path(__file__).resolve().parents[1] / "Assets/Source/Native/Expedition.h"


def build(model, stage):
    data = ROUTE.read_text(encoding="utf8").split(f"k_relief{stage}[]", 1)[1].split("};", 1)[0]
    knots = [tuple(map(int, p)) for p in re.findall(r"\{\s*(-?\d+),\s*(-?\d+),\s*(\d+)\s*\}", data)]
    length = knots[-1][2]
    rng = random.Random(6100 + stage)

    def terrain(s):
        for (x, y, z), (u, v, w) in zip(knots, knots[1:]):
            if s <= w:
                t = max(0, (s-z)/(w-z))
                a = t*t*(3-2*t)
                return x+(u-x)*a, HEIGHT+y+(v-y)*a
        return knots[-1][0], HEIGHT+knots[-1][1]

    def face(mat, *points):
        model.face(mat, *((x, y, -s) for x, y, s in points))

    def box(mat, x, y, s, w, h, d, tilt=0):
        # 機体の進行方向から見た面を起点に外周を張る
        c, r = math.cos(tilt), math.sin(tilt)
        def section(z):
            return [(x+u*c-v*r, y+v*c+u*r, z) for u, v in
                    ((-w/2, -h/2), (w/2, -h/2), (w/2, h/2), (-w/2, h/2))]
        a, b = section(s-d/2), section(s+d/2)
        face(mat, *a)
        face(mat, *reversed(b))
        for i in range(4):
            face(mat, a[i-1], b[i-1], b[i], a[i])

    def cone(x, s, levels, n=9):
        # 半径・高さ・上段の材質の一覧。火口や氷峰、レーダー受け皿に共用する
        last = None
        for radius, y, mat in levels:
            ring = [(x+radius*math.cos(i*math.tau/n), y, s+radius*math.sin(i*math.tau/n)) for i in range(n)]
            if last:
                for i in range(n):
                    face(mat, last[i-1], last[i], ring[i], ring[i-1])
            last = ring
        face(mat, *ring)

    def ribbon(stations, profile, mats):
        # 断面の頂点は機首から見て反時計回り。法線を飛行路側に向ける
        prev = None
        for s in stations:
            x, y = terrain(s)
            row = [(x+u, y+v, s) for u, v in profile(s)]
            if prev:
                for i, mat in enumerate(mats):
                    if mat:
                        face(mat, prev[i], prev[i+1], row[i+1], row[i])
            prev = row

    def sea(mat="Sea", start=0, end=length):
        # 成層圏と空中要塞では眼下の雲海を遠ざけ、機体を昇降させずに高度を表現する
        def surface(s):
            t = max(0, min(1, (s-240)/1950 if stage == 10 else (length-s-240)/1950))
            if stage in (10,12):
                return -380*t*t*(3-2*t)
            if stage == 14:
                return -180*math.sin(math.pi*s/length)**2
            return 0
        for a in range(start,end,64):
            b = min(a+64,end)
            face(mat, (-2500,surface(a),a), (2500,surface(a),a),
                 (2500,surface(b),b), (-2500,surface(b),b))
        for s in range(start+23, end-8, 23):
            x = terrain(s)[0]+rng.uniform(-350,350)
            box("Orange" if stage == 8 and x < 0 else "Glass", x,surface(s)+.18,s,rng.uniform(9,70),.3,2)

    def ridge(material, snow=False):
        stations = list(range(0,length,45)) + [length]
        def section(s):
            # 低い尾根の向こうに大きな山頂を離して置く
            left, right = rng.uniform(40,100), rng.uniform(40,100)
            return [(-530,145),(-236,rng.uniform(95,280)),(-105,left),(-38,-21),
                    (38,-21),(105,right),(236,rng.uniform(95,280)),(530,145)]
        top = "White" if snow else material
        ribbon(stations,section,[top,material,"Steel" if snow else "Shale",material,
                                 "Ice" if snow else "Sand",material,top])

    def passage(start, end, ice=False):
        stations = list(range(start,end,24)) + [end]
        def profile(s):
            slope = rng.uniform(0,9) if ice else 0
            return [(-39-slope,-11),(-28,-18),(28,-18),(39+slope,-11),
                    (39+slope,14),(26,24+slope),(-26,24+slope),(-39-slope,14),(-39-slope,-11)]
        ribbon(stations,profile,["Ice","Glass","Ice","Sky","Hull","White","Ice","Glass"] if ice
               else ["Steel","Navy","Steel","Dark","Steel","Navy","Steel","Dark"])
        for i,s in enumerate(range(start,end,64)):
            x,y = terrain(s)
            for side in (-1,1):
                if ice:
                    cone(x+side*33,s,[(5,y-20,"Glass"),(7,y-11,"Ice"),(.6,y+rng.uniform(-7,11),"Cyan")],5)
                    box("Jet",x+side*32,y+16,s,1,rng.uniform(7,17),2,side*.23)
                else:
                    box("Steel",x+side*35,y+1,s,7,36,6)
                    box("Orange" if i%4==0 else "Cyan",x+side*31,y+1,s,1,18,2)
                    box("Glass",x+side*35,y+1,s+11,3,14,12)
            if not ice:
                box("Steel",x,y+21,s,69,6,6)
                box("White",x,y+17.5,s,20,1,2)
        if ice:
            # 両端に氷棚を張り、入口を抜けるまでは氷河の上面を見せる
            for s in (start,end):
                x,y = terrain(s)
                for side in (-1,1):
                    box("Ice",x+side*210,y,s,340,209,12)
                    box("Glass",x+side*44,y,s,9,49,18)
                box("White",x,y+64,s,94,80,11)
                box("Ice",x,y-37,s,94,38,11)

    if stage in (8,9,20):
        sea("Canopy" if stage == 9 else "Sea")
        for i,s in enumerate(range(170,length-159,175)):
            side = 1 if i%2 else -1
            x = terrain(s)[0] + side*rng.uniform(95,195)
            # 船首の絞り、二層の艦橋、マストと前後の二連装砲
            hull = "Navy" if stage == 9 else "Steel"
            box(hull,x,6,s,33,16,148)
            box("Dark",x,15,s,35,3,151)
            face(hull,(x-16,14,s-74),(x,14,s-108),(x+16,14,s-74))
            for sign in (-1,1):
                bow = [(x,14,s-108),(x+16*sign,14,s-74),(x+15*sign,-1,s-74),(x,0,s-98)]
                face(hull, *(bow if sign == 1 else reversed(bow)))
                box("Navy",x,20,s+sign*49,15,7,14)
                for barrel in (-3,3):
                    box("Steel",x+barrel,23,s+sign*56,2,2,21)
            box(hull,x,29,s,19,30,34)
            box("Navy",x,39,s,24,10,20)
            box("Cyan" if stage == 9 else "Gold",x,40,s,24.5,2,21)
            box("Steel",x,57,s,2,34,2)
            box("Red",x,74,s,2.5,2,2.5)
            if stage == 20:
                box("Dark",x,90,s,14,145,14)
                box("Orange",x,134,s,18,3,18)
                box("Red",x,163,s,20,3,20)
                box("White",x-side*23,80,s,1,130,1,side*.42)

    elif stage in (10,12,14):
        sea("Canopy")
        for i,s in enumerate(range(180,length-151,100)):
            for side in (-1,1):
                x,y = terrain(s)
                x += side*rng.uniform(252,448)
                y += rng.uniform(45,164) if stage == 14 else -rng.uniform(90,235)
                cone(x,s,[(102,y-48,"Ice"),(132,y,"Steel" if stage == 14 else "Hull"),
                          (78,y+42,"Navy" if stage == 14 else "Ice")],7)
        if stage == 10:
            for s in range(1480,4900,425):
                x,y = terrain(s)
                x += rng.choice((-1,1))*123
                box("Hull",x,y,s,18,22,44)
                for side in (-1,1):
                    box("Steel",x+side*34,y,s,57,3,4)
                    for k in range(3):
                        box("Glass",x+side*(28+k*15),y,s,14,26,1.5)
                box("Jet",x,y,s-22,6,6,1)
        elif stage == 12:
            passage(1750,4600)
            for s in (1750,4600):
                x,y = terrain(s)
                for side in (-1,1):
                    box("Navy",x+side*130,y,s,182,172,170)
                    box("Steel",x+side*326,y+18,s,292,54,88,side*.08)
                    box("Orange",x+side*322,y+19,s-45,273,4,4,side*.08)
                    box("Dark",x+side*395,y+17,s,64,113,114)
                    for k in (-1,0,1):
                        box("Jet",x+side*395,y+17+k*23,s-57,48,9,3)
                    box("Steel",x+side*58,y,s,36,75,190)
                box("Navy",x,y+63,s,112,78,142)
                box("Dark",x,y-52,s,112,68,146)
                box("Orange",x,y+28,s-72,81,3,3)
                box("Jet",x,y-23,s-74,81,3,3)

    elif stage == 11:
        ridge("Ochre")
        for i,s in enumerate(range(100,length-90,125)):
            x,y = terrain(s)
            side = 1 if i%2 else -1
            cone(x+side*132,s,[(81,y-37,"Sand"),(57,y+88,"Shale"),(53,y+95,"Ochre"),(50,y+142,"Clay")],7)
            u = x-side*44
            box("Dark",u,y-19,s,10,4,17)
            box("Sand",u,y-16,s,8,3,11)
            box("Steel",u,y-14,s-7,1,1,13)

    elif stage == 13:
        sea()
        # 左右に分かれた堰と放水門。水面上の通過口はレールと平行に保つ
        for side in (-1,1):
            for j in range(15):
                x = side*(80+60*j)
                box("Steel",x,HEIGHT-15,2880,60,212,54)
                box("Hull",x,HEIGHT-8,2880,12,234,68)
                box("Orange",x,HEIGHT+110,2880,6,2,6)
            box("Dark",side*48,HEIGHT,2880,9,116,85)
            box("Gold",side*43,HEIGHT,2837,2,44,1)
        box("Steel",0,HEIGHT+61,2880,100,65,58)
        box("Orange",0,HEIGHT+29,2849,91,2,2)
        ribbon(range(2880,3501,10),lambda s:[(-63,37),(-41,-16),(41,-16),(63,37)],["Hull","Ice","Steel"])
        for s in range(2890,3500,30):
            x,y = terrain(s)
            box("White",x,y-15,s,rng.uniform(36,75),.5,3)
        for i,s in enumerate(range(160,length-159,160)):
            x,y = terrain(s)
            for side in (-1,1):
                cone(x+side*213,s,[(128,-14,"Shale"),(87,y+62,"Sand"),(76,y+105,"Ochre")],7)

    elif stage == 15:
        ridge("Ice",True)
        for i,s in enumerate(range(221,length-89,225)):
            x,y = terrain(s)
            x += (-1 if i%2 else 1)*71
            box("Navy",x,y-17,s,38,41,38)
            box("Cyan",x,y-2,s,39,2,39)
            cone(x,s,[(6,y,"Steel"),(3,y+35,"Hull"),(34,y+58,"White"),(34,y+59,"Ice")],14)
            box("Steel",x,y+53,s,2,48,2)
            box("Red",x,y+78,s,3,3,3)
        for side in (-1,1):
            for i,s in enumerate(range(70,length-70,65)):
                x,y = terrain(s)
                box("Cyan" if i%4 else "Jet",x+side*302,y+186+65*math.cos(i*.3),s,2,109,63,side*.6)

    elif stage == 16:
        sea("Navy")
        for s in range(140,length-129,117):
            x,y = terrain(s)
            for side in (-1,1):
                radius = rng.uniform(63,111)
                u = x+side*(radius+71)
                h = y+rng.uniform(24,185)
                cone(u,s,[(radius,-5,"Dark"),(.68*radius,h*.46,"Navy"),(.53*radius,h*.58,"Shale"),
                          (31,h,"Dark"),(24,h+2,"Orange"),(17,h-3,"Gold")],9)
                for k in range(5):
                    box("Orange",u+rng.uniform(-24,24),h+rng.uniform(8,108),s,rng.uniform(1,4),9,3,k)
        ribbon(range(900,4001,25),lambda s:[(-107,23),(-36,-26),(36,-26),(107,23)],["Dark","Orange","Dark"])

    elif stage == 17:
        ridge("Ice",True)
        for i,s in enumerate(range(115,length-115,111)):
            x,y = terrain(s)
            side = -1 if i%2 else 1
            cone(x+side*182,s,[(110,y-119,"Steel"),(62,y+64,"Hull"),(1,y+236,"White")],6)
            for j in range(3):
                cone(x-side*(67+17*j),s+j*25,[(25,y-33,"Glass"),(15,y+17,"Ice"),(2,y+58,"White")],5)

    elif stage == 18:
        ribbon(list(range(0,length,30))+[length],lambda s:[(-140,-20),(-19,-20),(-17,-23),(17,-23),(19,-20),(140,-20)],
               ["Navy","Gold","Orange","Gold","Navy"])
        for i,s in enumerate(range(80,length-62,95)):
            x,y = terrain(s)
            for side in (-1,1):
                u = x+side*65
                box("Dark",u,y+18,s,29,91,38)
                box("Orange",u,y+37,s,30,3,39)
                cone(u,s,[(13,y+60,"Steel"),(8,y+142,"Navy"),(9,y+145,"Red"),(9,y+153,"Steel")],7)
                box("Steel",u-side*22,y+10,s,7,69,8)
                box("Gold",u-side*22,y+35,s,8,2,9)
            if i%2:
                box("Steel",x,y+43,s,94,9,8)
                box("Gold",x,y+41,s-5,77,2,2)
                box("Dark",x+12,y+32,s,2,24,2)
                box("Orange",x+12,y+22,s,14,3,6)

    elif stage == 19:
        sea("Glass",0,660)
        sea("Glass",4830,length)
        passage(660,4830,True)
        for s in (*range(75,649,78), *range(4900,5440,78)):
            for side in (-1,1):
                cone(terrain(s)[0]+side*118,s,[(59,-7,"Glass"),(47,74,"Ice"),(24,136,"White")],6)

    elif stage == 21:
        sea("Navy")
        # 円周を展開した経路。内周側に芯壁、機体の周囲をずらした八角形の支持リングで囲う。
        ribbon(list(range(0,length,40))+[length],lambda s:[(-175,390),(-175,-390)],["Navy"])
        for i,s in enumerate(range(160,length-141,130)):
            x,y = terrain(s)
            box("Steel",x-158,y,s,29,750,37)
            box("Cyan",x-141,y,s,5,732,8)
            box("Steel",x-98,y,s,99,18,14)
            for j in range(8):
                a = (i%5)*.13 + j*math.pi/4
                u,v = x+54*math.cos(a), y+54*math.sin(a)
                box("Dark",u,v,s,11,47,13,a)
                box("Red" if i%3==0 else "Cyan",u,v,s-7,3,33,2,a)
            if i%3 == 0:
                box("Orange",x+50,y,s,9,171,8)
