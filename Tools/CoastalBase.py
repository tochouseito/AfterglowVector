"""海上基地。進行方向を +s とし、書き出し時にだけ -Z に変換する。"""
import math
import random
import re
from pathlib import Path

ROUTE = Path(__file__).resolve().parents[1] / "Assets/Source/Native/BaseRoute.h"
def route_points(name):
    section = ROUTE.read_text(encoding="utf8").split(name+"[]",1)[1].split("};",1)[0]
    return [tuple(map(int, m)) for m in re.findall(r"\{\s*(-?\d+),\s*(-?\d+),\s*(\d+)\s*\}", section)]


KNOTS = route_points("k_basePath")
BYPASS = route_points("k_baseBypass")
NAMES = ("Inlet", "Intake", "FlightHall", "Depot", "Conduit", "Airlock", "Bulkhead",
         "Generator", "Reactor", "Assembly", "Spillway", "Outlet")


def center(s):
    for (x, y, z), (u, v, w) in zip(KNOTS, KNOTS[1:]):
        if s <= w:
            t = max(0, (s-z)/(w-z))
            a = t*t*(3-2*t)
            return x+(u-x)*a, y+(v-y)*a
    return KNOTS[-1][:2]


def rock_door(mesh, side):
    # 左右で同じ割れ目を共有し、閉鎖時に奥の蛍光灯が隙間から漏れないようにする
    seam = (-2, 1, 0, 3, -1, 2, -2, -3, 1, 0, 3, 1, -2)
    rng = random.Random(3800 + side)
    previous = None
    for j, crack in enumerate(seam):
        y = (j-6)*6
        row = [(crack, y, 4+j%3)]
        for i in range(1, 8):
            row.append((side*(i*8+rng.uniform(-2,2)), y+rng.uniform(-1,1), rng.uniform(.6,7)))
        if previous:
            for k in range(7):
                a,b,c,d = previous[k],previous[k+1],row[k+1],row[k]
                if side < 0:
                    b,d = d,b
                mesh.face(rng.choice(("Dark","Navy","Navy")), a,b,c)
                mesh.face(rng.choice(("Dark","Navy","Steel")), a,c,d)
            edge = [previous[0],row[0],(crack,y,-3),(seam[j-1],y-6,-3)]
            if side > 0:
                edge.reverse()
            mesh.face("Steel", *edge)
        previous = row


def section(mesh, index):
    # 独立して表示できる 1 km の区画。端面は隣区画と同じ断面を評価する。
    origin = 1250 + index*1000
    ox, oy = center(origin)
    rng = random.Random(3610 + index)

    def face(mat, *points):
        mesh.face(mat, *((x-ox, y-oy, origin-z) for x, y, z in points))

    def beam(mat, x, y, z, w, h, d, angle=0, fixed=False):
        a, b = math.cos(angle), math.sin(angle)
        rings = []
        for s in (z-d/2, z+d/2):
            cx, cy = (0, 0) if fixed else center(s)
            rings.append([(cx+x+a*i-b*j, cy+y+b*i+a*j, s)
                          for i, j in ((-w/2,-h/2),(w/2,-h/2),(w/2,h/2),(-w/2,h/2))])
        near, far = rings
        face(mat, *near)
        face(mat, *reversed(far))
        for i in range(4):
            face(mat, far[i-1], far[i], near[i], near[i-1])

    def cylinder(mat, x, y, z, r, h, n=12):
        cx, cy = center(z)
        lo, hi = [[(cx+x+r*math.cos(i*math.tau/n), cy+y+dy, z+r*math.sin(i*math.tau/n))
                   for i in range(n)] for dy in (-h/2, h/2)]
        face(mat, *hi)
        face(mat, *reversed(lo))
        for i in range(n):
            face(mat, lo[i-1], lo[i], hi[i], hi[i-1])

    def crag(x, z, radius, height):
        rings = []
        phase = rng.random()
        for fraction, scale in ((-.12,1.2),(.48,.85),(.76,.61),(1,.18)):
            ring = []
            for k in range(11):
                a = math.tau*k/11+phase
                r = radius*scale*rng.uniform(.86,1.13)
                ring.append((x+r*math.cos(a),height*fraction*rng.uniform(.89,1.07),z+r*math.sin(a)))
            rings.append(ring)
        for row, (lo, hi) in enumerate(zip(rings, rings[1:])):
            for k in range(11):
                tone = rng.choice((("Navy","Steel","Steel"),("Steel","Hull","Ice"),("White","Ice","White"))[row])
                face(tone,lo[k-1],lo[k],hi[k])
                face(tone,lo[k-1],hi[k],hi[k-1])
        face("White",*rings[-1])

    if index in (0, 11):
        portal = 1750 if index == 0 else 11750
        sign = -1 if index == 0 else 1

        def strip(row, other, palette, reverse):
            # 入口側と出口側で奥行きが逆になるため法線を揃える
            for j in range(len(row)-1):
                a, b, c, d = row[j], other[j], other[j+1], row[j+1]
                if reverse:
                    b, d = d, b
                face(rng.choice(palette[j]), a, b, c)
                face(rng.choice(palette[j]), a, c, d)

        # 入り江を掘り込む岸壁。屈曲部の内側が遠方からの視線を遮る
        for side in (-1, 1):
            for j in range(19):
                z = portal + sign*rng.uniform(-140, 1640)
                crag(side*rng.uniform(560, 990), z, rng.uniform(155, 275), rng.uniform(190, 465))
            previous = None
            for j in range(41):
                distance = -45 + j*43 + rng.uniform(-9, 9)
                z = portal + sign*distance
                x, y = center(z)
                t = max(0, (distance-920)/740)
                span = 49 + 240*t*t + 14*math.sin(distance/153+side)**2
                if sign > 0:
                    span += max(0, distance-270)*.20
                high = 215 + 47*math.sin(distance/104+side) + rng.uniform(-32, 44)
                if sign > 0:
                    high *= max(.24, 1-max(0, distance-330)/1450)
                high = max(high, y+32)
                row = [(x+side*(span+dx+rng.uniform(-7, 8)), h, z+rng.uniform(-7, 7))
                       for dx,h in ((-4,-9),(-3,rng.uniform(3,10)),(6,high*.18),
                                    (0,high*.35),(14,high*.51),(9,high*.59),
                                    (42,high*.75),(52,high*.81),(103,high),(214,high*.68),
                                    (265,-12))]
                if previous:
                    slate = ("Steel", "Steel", "Navy")
                    snow = ("White", "Ice", "White")
                    strip(previous, row, [("Navy",), slate, slate, slate, ("Navy","Steel"),
                                          ("Hull","Steel"), ("Ice","Hull"), snow, snow, slate], sign == side)
                previous = row
                if j % 3 == 0 and distance > 280:
                    crag(x + side*(span+21), z, 22, rng.uniform(21, 54))

        # 峡谷の奥は天然の岩洞。裾を海面下まで伸ばし、外から設備を見せない
        previous = None
        for j in range(10):
            z = portal + sign*(j*32-1)
            x, y = center(z)
            rim = [(x+dx+rng.uniform(-3, 3), h+rng.uniform(-2, 2), z+sign*rng.uniform(-7, 8))
                   for dx,h in ((-44,-7),(-39,18),(-43,y+8),(-36,y+21),(-19,y+31),
                                (-6,y+29),(13,y+34),(32,y+23),(42,y+13),(39,17),(48,-7))]
            if previous:
                strip(previous, rim, [("Dark","Navy","Navy")]*10, sign < 0)
            previous = rim

        # 洞口から山頂へ傾く不規則な岩庇。両肩は左右の岸壁に埋め込む
        for stretch, lift, depth, tones in ((1.14, 10, 19, ("Navy","Steel")),
                                             (1.62, 35, 31, ("Navy","Steel","Steel")),
                                             (2.8, 78, 15, ("Hull","Steel","Steel")),
                                             (4.4, 124, -18, ("Ice","Hull","Steel")),
                                             (6, 171, -85, ("Ice","White"))):
            row = []
            for px, py, pz in rim:
                h = py + lift + rng.uniform(-7, 9) if py > 0 else -9
                row.append((x+(px-x)*stretch, h, pz+sign*(depth+rng.uniform(-13, 14))))
            strip(previous, row, [tones]*10, sign < 0)
            previous = row

        # 奥にだけ防水扉の枠と小さな位置灯。開口は内部の飛行断面より一回り広く取る
        for side in (-1, 1):
            beam("Dark", side*52, 0, portal, 38, 88, 8)
            beam("Steel", side*33, 0, portal+sign*3, 3, 38, 7)
            for h in (-12, 12):
                beam("Orange", side*32, h, portal+sign*7, 1.3, 1.1, 1)
        beam("Dark", 0, 47, portal, 98, 56, 8)
        beam("Navy", 0, -28, portal, 94, 20, 8)
        for j in range(175):
            z = portal+sign*rng.uniform(12, 1760)
            beam("Ice" if j%6==0 else "Glass", center(z)[0]+rng.uniform(-230,230), .22, z,
                 rng.uniform(2,22), .12, rng.uniform(.32,1.25), fixed=True)
        return

    if index in (7, 8):
        # 二つのモデルで一つの空洞を構成する。中央の継ぎ目には隔壁を置かない
        def fixed(mat, x, y, z, w, h, d, angle=0):
            beam(mat, x, y, z, w, h, d, angle, True)

        start = origin-500
        fixed("Dark", 0, -544, origin, 820, 12, 1000)
        fixed("Navy", 0, -171, origin, 820, 12, 1000)
        for side in (-1, 1):
            fixed("Dark", side*390, -360, origin, 70, 390, 1000)
            # 囲岩の割れ目に発光する冷却水路と保守区画を通す
            last = None
            for j in range(21):
                z = start+50*j
                row = [(side*(radius+rng.uniform(-26,26)), y, z)
                       for radius,y in ((317,-550),(343,-483),(321,-408),(370,-354),
                                        (338,-275),(325,-250),(280,-202),(269,-160))]
                if last:
                    for k in range(7):
                        a,b,c,d = last[k], row[k], row[k+1], last[k+1]
                        if side == 1:
                            b,d = d,b
                        face(rng.choice(("Dark","Navy","Steel")), a,b,c)
                        face(rng.choice(("Dark","Navy")), a,c,d)
                last = row
            for level in (-466, -286):
                fixed("Steel", side*294, level, origin, 73, 14, 1000)
                fixed("Cyan", side*257, level, origin, 1, 1.4, 1000)
                for j in range(25):
                    z = start+20+j*40
                    fixed("Navy",side*288,level+19,z,48,28,34)
                    for k in range(4):
                        fixed("Gold",side*263,level+20,z+7*k-11,2,3,4)

        for i in range(5):
            z = start+100+i*200
            # 橋の上下を交互に抜ける。発電塔は上下に突き抜け、下層にも設備を見せる
            cx, cy = center(z)
            level = cy+87 if i%2 else cy-77
            fixed("Navy",0,level,z,650,12,23)
            fixed("Gold",0,level+6,z-12,645,1.4,1)
            for j in range(-14,15):
                fixed("Steel", j*22,level,z-13,3,19,3,(-1)**j*.98)
                fixed("Ice",j*22,level+9,z,4,2,2)
            fixed("Steel",0,-203,z,620,13,18)
            for j in range(-4,5):
                fixed("White",j*60,-211,z,42,3,6)
            for side in (-1,1):
                offset = side*(125 if side == (-1)**i else 171)
                for y,r,h,mat in ((-3,38,374,"Navy"),(0,32,133,"Cyan"),
                                  (0,41,108,"Glass"),(-83,49,36,"Steel"),(83,49,36,"Steel")):
                    cylinder(mat,offset,y,z,r,h,18)
                for y in (-121,-99,-69,-57,57,69,99,121):
                    cylinder("Jet" if abs(y) in (57,99) else "Hull",offset,y,z,50,3,18)
                for j in range(12):
                    angle = math.tau*j/12
                    x = cx+offset+42*math.cos(angle)
                    depth = z+42*math.sin(angle)
                    fixed("Steel",x,cy,depth,6,137,6)
                    fixed("Jet",x,cy,depth,6.4,89,6.4)
                for y in (-130,131):
                    fixed("Steel",cx+offset,cy+y,z,74,11,73)
                    fixed("Orange",cx+offset,cy+y,z-37,58,2,2)
        # 左右一対の標識で遠方の出口まで奥行きを示す
        for j in range(10):
            z = start+50+j*100
            for side in (-1,1):
                beam("Navy",side*43,-22,z,3,17,4)
                beam("Jet",side*43,-14,z,7,1.5,4)
                beam("Steel",side*57,-31,z,31,3,8)
                beam("Navy",side*71,-93,z,4,124,6)

        # 外壁を閉じて入口と出口だけを残す
        end = 7750 if index == 7 else 9750
        cx, cy = center(end)
        for side in (-1,1):
            fixed("Navy",cx+side*317,cy,end,574,450,5)
            fixed("Navy",cx,cy+side*116,end,60,200,5)
        if index == 8:
            for side in (-1,1):
                fixed("Steel",side*62,cy,end-6,57,134,11)
                fixed("Gold",side*34,cy,end-12,3,54,2)
                for j in range(4):
                    fixed("Jet",side*62,cy-45+j*30,end-12,34,3,2)
            fixed("Gold",0,cy+18,end-8,70,3,2)
            fixed("Steel",0,cy-22,end-8,70,10,12)
            # 固定砲2基の台座を同じ経路上の配置に合わせる
            for side, z in ((-1,9190),(1,9380)):
                beam("Steel",side*18,-17,z,13,2,14)
                beam("Navy",side*18,-90,z,6,144,7)
        return

    if index == 9:
        # 配管の円筒と継ぎ手。手前側の矢印が回避する側を向く
        def pipe(z, y, x0, x1, r, mat):
            def loop(x):
                return [(x, center(z)[1]+y+r*math.cos(k*math.pi/8), z+r*math.sin(k*math.pi/8)) for k in range(16)]
            a, b = loop(x0), loop(x1)
            for k in range(16):
                face(mat, a[k-1], b[k-1], b[k], a[k])

        for dx,dy,z in BYPASS:
            if dx:
                side = 1 if dx > 0 else -1
                beam("Navy",-side*18.5,3,z,41,42,12)
                for j in range(5):
                    beam("Steel",-side*(3+8*j),3,z-6,5,42,1)
                beam("Orange",side*1,3,z-6,2,42,1)
                for j in (-8,0,8):
                    for h in (-1,1):
                        beam("Gold",-side*7,j+h*1.7,z-6.8,8,1.6,1,-h*side*.52)
                beam("Jet",side*18,-17,z,15,.6,4)
            else:
                side = 1 if dy > 0 else -1
                beam("Dark",0,-side*12,z,78,12,8)
                for h in (5,14):
                    pipe(z,-side*h,-39,39,4.8,"Steel")
                    for j in range(-3,4):
                        pipe(z,-side*h,j*11-1,j*11+1,5,"Orange" if h==5 else "Hull")
                for j in (-17,0,17):
                    for h in (-1,1):
                        beam("Gold",j+h*2.5,-side*5,z-5.5,7,1.5,.7,-side*h*.6)

    dock = index == 2
    lock = index in (5,6)
    width = 79 if dock else 32 if lock else 39
    roof = 40 if dock else 19 if lock else 24
    light = {2:"Gold", 3:"Gold", 4:"Orange", 5:"Orange", 6:"Orange", 9:"Ice", 10:"Jet"}.get(index,"Cyan")
    # 基地断面。壁や天井の距離を変え、床と誘導帯は高さを揃える。
    for i in range(40):
        z=origin-487.5+i*25
        beam("Navy" if lock else "Steel",0,-19,z,width*2+4,2,25)
        beam("Dark",0,roof+1,z,width*2+4,2,25)
        for side in (-1,1):
            beam("Navy",side*(width+1),roof*.5-9,z,2,roof+18,25)
            beam("Dark",side*24,-17.92,z,4,.12,25)
            beam("Gold",side*20,-17.87,z,.28,.12,25)
            beam("Ice",side*10,-17.86,z,.36,.12,10)
            beam(light,side*24,-17.77,z,.9,.16,6)
            beam("Hull",side*(width-1),-5,z,1.4,5,25)
            beam("Jet",side*(width-1.85),-4,z,.6,.55,21)
            if i%2==0:
                beam("White",side*14,roof-1,z,2,1,19)
                beam("Navy",side*14,roof-1.1,z,1,.5,2)
        # 下降・上昇角が深い区間では矢印と横桟で勾配を強調する
        if index in (4,10) and i%4 == 1:
            direction = 1 if index == 10 else -1
            for side in (-1,1):
                for half in (-1,1):
                    beam(light,side*35+half*2.7,0,z,8,1.3,1,-direction*half*.6)
                beam("Dark",side*35,0,z+1,13,9,.7)
        if i%2==1:
            continue
        beam("Steel",0,roof-1.8,z,width*2,2,2)
        beam(light,0,roof-2.9,z,10,.2,1)
        for side in (-1,1):
            beam("Steel",side*(width-1),roof*.5-9,z,2,roof+18,4)
            beam("Hull",side*(width if lock else width-3),roof-5,z,3,10,4,side*.74)
            beam(light,side*(width-2.1),4,z,1,13,1)
            if dock:
                beam("Dark",side*71,0,z,12,32,41)
                beam("Hull",side*66,14,z,9,4,43)
                beam("Gold",side*61,12,z,2,1,38)
                for j in range(4):
                    beam("Glass",side*62,7,z+j*9-14,8,5,7)
                    beam("Cyan",side*57.8,8,z+j*9-14,.6,1,5)
                if (i//2 + (side>0))%3:
                    for j in range(3):
                        beam(("Accent","Navy","Hull")[j],side*(44+j*6),-14,z+13,5,8,11)
                        beam("Dark",side*(44+j*6),-12,z+7.4,4,.5,.3)
                if i%4==0:
                    beam("Dark",side*35,-17.9,z+30.5,17,.15,24)
                    for p in (-1,1):
                        beam("Gold",side*35+p*8,-17.78,z+30.5,.32,.12,24)
                        beam("Ice",side*35,-17.76,z+30.5+p*11,15,.12,.4)
                    beam("Navy",side*35,-17.72,z+30.5,12,.12,14)
                beam("Navy",side*53,4,z-18,4,45,4)
                beam("Gold",side*51,5,z-18,1,31,3)
                beam("Gold",side*40,26,z,18,2,5)
                beam("Jet",side*33,24,z,2,2,4)
            else:
                for j in range(3):
                    beam(("Steel",light,"Hull")[j],side*(width-1.9),8+2*j,z,1.5,1.4,50)
                beam("Glass",side*(width-2.5),-9,z,2,3,32)
                for j in range(5):
                    beam("Ice",side*(width-3.6),-9,z+6*j-12,.5,.8,4)
        if dock and i%4==0:
            beam("Gold",0,30,z,118,4,5)
            beam("Dark",0,29.6,z-2.6,108,1.5,.5)
            for j in range(-5,6):
                beam("Orange",j*9,30,z-3,3,2,.5,.5)
            beam("Hull",(-1 if i%8 else 1)*24,26,z,11,5,8)
    # 区画の継ぎ目を厚い額縁にし、中央の飛行断面を確保
    for z in (origin-499,origin+499):
        for side in (-1,1):
            beam("Steel",side*(width+30)/2,roof*.5-9,z,width-30,roof+18,2)
            beam("Gold",side*30.45,0,z,.8,32,2.2)
        beam("Steel",0,(roof+16)/2,z,60,roof-16,2)
        beam(light,0,16.5,z,60,1,2.2)
