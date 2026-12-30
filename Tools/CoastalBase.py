"""海上基地。進行方向を +s とし、書き出し時にだけ -Z に変換する。"""
import math
import random
import re
from pathlib import Path

ROUTE = Path(__file__).resolve().parents[1] / "Assets/Source/Native/BaseRoute.h"
KNOTS = [tuple(map(int, m)) for m in re.findall(r"\{\s*(-?\d+),\s*(-?\d+),\s*(\d+)\s*\}", ROUTE.read_text(encoding="utf8"))]
NAMES = ("Inlet", "Intake", "FlightHall", "Depot", "Conduit", "Airlock", "Bulkhead",
         "Generator", "Reactor", "Assembly", "Spillway", "Outlet")


def center(s):
    for (x, y, z), (u, v, w) in zip(KNOTS, KNOTS[1:]):
        if s <= w:
            t = max(0, (s-z)/(w-z))
            a = t*t*(3-2*t)
            return x+(u-x)*a, y+(v-y)*a
    return KNOTS[-1][:2]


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

    def tower(x, z, h):
        b = lambda m,x,y,z,w,h,d: beam(m,x,y,z,w,h,d,fixed=True)
        b("Navy",x,h*.5,z,22,h,24)
        for y in (h*.35,h*.8,h):
            b("Hull",x,y,z,26,2,28)
        b("Steel",x,h+6,z,35,10,32)
        b("Canopy",x,h+8,z,36,4,33)
        for j in range(-3,4):
            b("Jet",x+j*4.9,h+8,z-16.6,3.9,1.2,.4)
        b("Hull",x,h+12,z,38,2,36)
        b("Navy",x,h+26,z,1,28,1)
        b("Orange",x,h+40,z,1.7,2,1.7)

    if index in (0,11):
        portal = 1750 if index == 0 else 11750
        sign = -1 if index == 0 else 1
        b = lambda m,x,y,z,w,h,d: beam(m,x,y,z,w,h,d,fixed=True)
        for side in (-1,1):
            for j in range(17):
                crag(side*rng.uniform(390,850), portal+sign*rng.uniform(-100,1680),
                     rng.uniform(125,265),rng.uniform(145,405))
            for j in range(6):
                crag(side*(180+80*j),portal-sign*230,110+20*j,rng.randrange(130,280))
            b("Steel",side*203,53,portal-sign*104,320,110,208)
            b("Navy",side*204,9,portal+sign*22,310,18,46)
            for j in range(11):
                x=side*(57+28*j)
                b("Hull",x,53,portal+sign*4,6,107,9)
                b("Gold",x,83,portal+sign*9,5,7,1)
                b("Orange",x,108,portal+sign*4,2,2,2)
            for j in range(8):
                z = portal+sign*(74+j*97)
                x = side*(73+j*9)
                b("Navy",x,4,z,22,9,34)
                b("Hull",x,10,z,16,4,24)
                b("Steel",x,17,z,3,15,3)
                b("Jet",x,25,z,6,2,5)
            tower(side*119,portal-sign*36,146 if side>0 else 119)
            for j in range(5):
                z=portal+sign*(220+j*275)
                crag(side*(247+j*26),z,80,45+rng.randrange(70))
                tower(side*(192+j*26),z,35+rng.randrange(48))
        b("Steel",0,86,portal-sign*104,94,54,208)
        b("Navy",0,5,portal-sign*90,88,12,180)
        for side in (-1,1):
            b("Navy",side*41,36,portal,9,54,25)
            b("Jet",side*38,34,portal+sign*13,1.3,37,1)
            for j in range(5):
                beam("Gold",side*52,19+8*j,portal+sign*8,7,3,1,-side*.48,True)
        b("Navy",0,65,portal,94,15,28)
        b("Orange",0,59,portal+sign*15,72,2,1)
        for j in range(-5,6):
            b("Jet",j*6,68,portal+sign*15,4,1,1)
        for j in range(260):
            b("Ice" if j%4==0 else "Glass",rng.uniform(-500,500),.22,portal+sign*rng.uniform(10,1850),
              rng.uniform(2,31),.12,rng.uniform(.32,1.65))
        return

    dock = index in (2,3,9)
    plant = index in (7,8)
    lock = index in (5,6)
    width = 79 if dock else 58 if plant else 32 if lock else 39
    roof = 40 if dock else 52 if plant else 19 if lock else 24
    light = "Gold" if dock else "Jet" if plant else "Orange" if lock else "Cyan"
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
        if i%2==1:
            continue
        beam("Steel",0,roof-1.8,z,width*2,2,2)
        beam(light,0,roof-2.9,z,10,.2,1)
        for side in (-1,1):
            beam("Steel",side*(width-1),roof*.5-9,z,2,roof+18,4)
            beam("Hull",side*(width-3),roof-5,z,3,10,4,side*.74)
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
            elif plant:
                cylinder("Dark",side*45,9,z,11,53)
                for y in (-12,0,24,33):
                    cylinder("Steel",side*45,y,z,12,3)
                    cylinder(light,side*45,y+2,z,11.6,.8)
                for j in range(5):
                    angle=(j-2)*.46
                    beam("Cyan",side*(45-11*math.cos(angle)),12,z+11*math.sin(angle),1,19,.8)
                beam("Hull",side*43,42,z,8,16,8)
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
