"""空母の第二格納庫。単位は m。局所座標は隔壁に沿う方向、奥行き、甲板からの高さ。"""
from math import atan2, cos, sin, tau
from random import Random
from struct import pack
from zlib import compress, crc32

# 線形色と自己発光倍率。構造部材の陰側と塗装面を分ける。
PALETTE = {
    "Void": (.009, .014, .024, .03),
    "Panel": (.032, .048, .075, .04),
    "Beam": (.068, .097, .145, .04),
    "Edge": (.16, .215, .29, .05),
    "Silver": (.39, .48, .59, .06),
    "Mark": (.82, .895, 1, .21),
    "Safety": (.94, .32, .016, .15),
    "Yellow": (.96, .55, .033, .16),
    "Tube": (.76, .91, 1, 3.2),
    "Beacon": (1, .26, .028, 3.6),
    "Deck": (.45, .48, .55, 0),
    "Water": (.022, .225, .48, .52),
    "Foam": (.17, .54, .91, .45),
}


TUG_X, TUG_Z = -1.05, -15.38


def tug_pose(center, size):
    """全長 3 m。車体を隔壁に沿わせ、タイヤの下面を甲板の上に合わせる。"""
    scale = 3 / size[2]
    x, y, z = center
    return ((TUG_X-scale*(.6*x+.8*z), .007+scale*(size[1]/2-y),
             TUG_Z-scale*(.6*z-.8*x)), scale, atan2(.8, .6))


def island_pose(center, size):
    """上甲板の外舷側に艦橋を接地する。水平の長辺は滑走方向に合わせる。"""
    x, y, z = center
    scale = min(22/size[1], 19/max(size[0], size[2]), 13/min(size[0], size[2]))
    angle = atan2(.8, -.6) if size[2] > size[0] else atan2(.6, .8)
    c, s = cos(angle), sin(angle)
    return ((-10.9-scale*(c*x+s*z), 7.94-scale*(y-size[1]/2), -21.2-scale*(c*z-s*x)), scale, angle)


def deck_finish(has_tug):
    """鋼板の粒子、灯火と開口部からの照り返しを甲板の局所 UV に焼き込む。"""
    width, height = 1280, 1024
    rng = Random(23)
    data = bytearray()
    tx, ty = .8*TUG_X-.6*(TUG_Z+20), -.6*TUG_X-.8*(TUG_Z+20)
    for row in range(height):
        data.append(0)
        y = -24*(row+.5)/height
        grain = rng.randrange(-4, 5)
        for i in range(width):
            x = -24+30*(i+.5)/width
            grain = .81*grain + rng.randrange(-6, 7)
            u = x+.014*grain
            # 開口部の青い環境光と、梁の列に沿う冷白色の灯り。
            sea = 114 / (1+.084*(x-6)**2+.035*(y+8)**2)
            tube = 57 / (1+15*((u+.38*y+1.5)%3-1.5)**2+.16*((y+2)%4-2)**2)
            amber = 134 / (1+65*((u-.68*y-.9)%2-1)**2+.64*(y+2.4)**2)
            base = 72+grain+rng.randrange(-8, 9)+tube
            shade = 1
            if has_tug and abs(x-tx) < 4 and abs(y-ty) < 3:
                shade -= .79/(1+((x-tx)/1.55)**6+((y-ty)/.78)**6)
            data.extend((min(255, int(shade*(base+.56*sea+amber))), min(255, int(shade*(base+.83*sea+.46*amber))),
                         min(255, int(shade*(base+10+sea+.09*amber)))))

    def chunk(key, payload):
        return pack(">I", len(payload))+key+payload+pack(">I", crc32(key+payload))

    header = pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR", header)+chunk(b"IDAT", compress(data, 4))
            +chunk(b"IEND", b""))


def build_bay(model, section="Hangar"):
    def group(name):
        # 編集用のオブジェクトを分割し、実行時には材質ごとにまとめる。
        if hasattr(model, "part"):
            model.part(name)

    def face(mat, *points):
        model.face("Bay" + mat, *((.8*x-.6*y, h, -20-.6*x-.8*y) for x, y, h in points))
        if mat == "Deck" and hasattr(model, "uv"):
            model.uv[-len(points):] = [((x+24)/30, -y/24) for x, y, _ in points]

    def prism(mat, bottom, top):
        face(mat, *reversed(bottom))
        face(mat, *top)
        for i in range(len(top)):
            face(mat, bottom[i-1], bottom[i], top[i], top[i-1])

    def box(mat, x, y, h, w, d, height, lean=0, drift=0):
        def rim(t):
            return [(x+u*w+t*lean, y+v*d+t*drift, h+t*height)
                    for u, v in ((-.5, -.5), (.5, -.5), (.5, .5), (-.5, .5))]
        prism(mat, rim(-.5), rim(.5))

    def cylinder(mat, x, y, h, radius, length, axis=2, sides=12):
        def rim(t):
            points = []
            for i in range(sides):
                a = tau*i/sides
                u, v = radius*cos(a), radius*sin(a)
                dx, dy, dz = ((t, u, v), (v, t, u), (u, v, t))[axis]
                points.append((x+dx, y+dy, h+dz))
            return points
        prism(mat, rim(-length/2), rim(length/2))

    if section == "Gate":
        group("20 Safety gate")
        box("Beam", 5.65, -10, .037, .7, 15.15, .074)
        for h in (.42, .81):
            cylinder("Edge", 5.88, -10, h, .023, 15.6, 1)
        for i in range(16):
            y = -2.5-i
            box("Beam", 5.86, y, .44, .048, .046, .88)
            box("Beacon", 5.48, y, .112, .18, .11, .075)
        return
    if section == "Tug":
        group("14 Deck tractor")
        box("Yellow", -3.612, -3.066, .6, 1.4, 3, .66)
        box("Void", -3.612, -3.05, 1.12, 1.31, 1.14, .47)
        for x in (-4.24, -2.98):
            for y in (-4, -2.2):
                cylinder("Void", x, y, .32, .32, .23, 0)
        return
    if section == "Island":
        group("19 Bridge")
        box("Beam", -8, 7.5, 12.6, 12, 7, 9.2)
        for h in (15.8, 18.6):
            box("Silver", -8, 7.5, h, 14, 9.2, 1.3)
            box("Void", -8, 7.5, h+.96, 14.3, 9.3, .87)
            box("Edge", -8, 7.5, h+1.52, 14.6, 9.6, .36)
            for i in range(11):
                box("Beam", -14+i*1.2, 2.81, h+.96, .11, .13, .91)
        cylinder("Edge", -7, 7.5, 24, .25, 9)
        cylinder("Mark", -10, 6, 21.4, 1.1, 2.5)
        for h in (23, 25, 27):
            box("Beam", -7, 7.5, h, 5.6, .28, .24)
        box("Beacon", -7, 7.5, 28.6, .25, .25, .26)
        return

    if section == "Lift":
        group("15 Aircraft elevator")
        box("Beam", 14.7, -9, -.39, 17, 17, .78)
        for i in range(16):
            box("Panel", 14.7, -16.97+i*1.06, -.82, 17, .24, .56)
        for x in (6.56, 22.84):
            box("Yellow", x, -9, .006, .15, 16.46, .012)
        for y in (-17.12, -.88):
            box("Yellow", 14.7, y, .006, 16.1, .15, .012)
            for i in range(22):
                box("Void", 6.9+i*.74, y, .016, .37, .163, .012)
                box("Edge", 6.9+i*.74, y+.26, .004, .62, .18, .008)
        for i in range(8):
            for j in range(8):
                cylinder("Void", 7.7+i*2, -16+j*2, .005, .082, .01, sides=8)
        for y in (-14, -4):
            box("Mark", 14.7, y, .008, 15, .09, .016)
        for i in range(11):
            box("Yellow", 7.4+i*1.45, -9, .01, .88, .16, .02)
        return

    if section == "FlightDeck":
        group("16 Weather deck")
        # 甲板高8m。右舷の昇降機を囲む三辺に縁を設ける
        box("Panel", -30, -2, 7.63, 72.32, 48, .74)
        box("Panel", 20.58, -21.78, 7.63, 28.84, 8.44, .74)
        box("Panel", 20.58, 10.78, 7.63, 28.84, 22.44, .74)
        box("Panel", 29.14, -9, 7.63, 11.72, 17.12, .74)
        box("Panel", -82.08, -2, 7.63, 31.84, 37, .74)
        box("Void", -62, -2, 2, 70, 35, 10)
        box("Beam", -9, 8, 2, 36, 15.6, 10)
        box("Beam", 1, -25, 2, 55, 1.5, 10)
        for y in (-17.84, -.16):
            for x in (6.63, 22.8):
                box("Void", x, y, 2.4, .62, .39, 11)
                cylinder("Silver", x, y+(.23 if y < -9 else -.23), 2, .068, 11.8)
        group("17 Catapult track")
        for i in range(6):
            box("Mark", -50+16*i, 5, 8.006, .15, 12, .012)
        for i in range(16):
            x = -30+3*i
            box("Beam", x, 18, 8.48, 2.6, 1.4, .96)
            box("Yellow", x, 17.26, 8.5, .38, .05, .7)
        for x in (-51, -35, 9):
            for y in (12, 14):
                cylinder("Safety", x, y, 9, .54, 2)
                cylinder("Mark", x, y, 9.42, .56, .28)
        for x in (-26, -17, -3):
            for y in (1.2, 2.3):
                cylinder("Void", x, y, 8.4, .28, .8)
                cylinder("Yellow", x, y, 8.8, .29, .18)
        for y in (-15, -3):
            box("Mark", -46, y, 8.009, 103, .14, .018)
            box("Yellow", -46, y+(.38 if y < -9 else -.38), 8.011, 103, .11, .022)
        box("Void", -58, -9, 8.009, 79, .61, .018)
        for y in (-9.23, -8.77):
            box("Silver", -58, y, 8.021, 79, .085, .015)
        for i in range(29):
            x = -96+i*3.5
            for y in (-15.52, -2.48):
                box("Tube", x, y, 8.03, .5, .087, .06)
                box("Mark", x, y, 8.008, .26, .76, .016)
            box("Edge", x, -9, 8.003, .021, 21, .006)
        for i in range(12):
            box("Mark", -94, -14.4+i*.98, 8.013, 5, .46, .026)
        for y in (-19, 15):
            box("Yellow", -32, y, 8.004, 130, .1, .008)
            for i in range(24):
                box("Beacon", -96+i*5.6, y, 8.06, .19, .19, .12)
        for i in range(13):
            box("Yellow", -18+1.86*i, -9, 8.013, 1.14, .14, .026)
        # Blender 用の背景のみ。ゲームでは空域の海面をそのまま使う。
        if hasattr(model, "part"):
            group("18 Open sea")
            box("Water", 0, 0, -8.5, 2800, 2800, 1)
            for i in range(550):
                box("Foam", -168+i*79 % 269, -145+i*41 % 293, -7.99, .11+i%5*.12, .56+i%8*.42, .02)
        return

    group("01 Deck")
    box("Deck", -9, -12, -.17, 30, 24, .34)
    for i in range(1, 12):
        box("Void", -9, -2*i, .001, 29.96, .016, .002)
    for i in range(1, 10):
        box("Void", 6-3*i, -12, .002, .012, 23.96, .002)
    group("02 Parking lane")
    for y in (-3.48, -10.35):
        box("Yellow", -9, y, .004, 29.86, .139, .003)
    box("Safety", -9, -1.56, .004, 29.86, .055, .003)
    for i in range(30):
        box("Mark", 5.53-i, -1.78, .004, .53, .049, .003)
    group("03 Tie downs")
    for x in range(-13, 6, 2):
        for y in range(-15, -1, 2):
            cylinder("Edge", x, y, .003, .116, .006, sides=16)
            cylinder("Void", x, y, .007, .096, .004, sides=16)
            box("Silver", x, y, .011, .158, .025, .008)
            box("Silver", x, y, .011, .025, .158, .006)

    group("04 Bulkheads")
    box("Void", -9, .13, 3.5, 30, .26, 7)
    box("Panel", -24.13, -12, 3.5, .26, 24, 7)
    box("Panel", -9, -24.13, 3.5, 30, .26, 7)
    for i in range(15):
        x = 5-2*i
        for h in (1.54, 4.9):
            box("Panel", x, -.055, h, 1.96, .11, 3.03)
            box("Beam", x-.95, -.155, h, .084, .09, 3.1)
            for j in range(5):
                box("Void", x, -.132, h+.75+j*.066, .74, .04, .032)
        box("Beam", x, -.15, .26, 1.96, .17, .42)
        box("Edge", x, -.24, .47, 1.94, .03, .032)
        if i % 2 == 0:
            box("Void", x, -.16, 1.4, 1.42, .12, 2.78)
            box("Beam", x, -.23, 1.34, 1.25, .046, 2.57)
            for h in (.32, 1.12, 2.4):
                box("Panel", x, -.28, h, 1.25, .056, .084)
            box("Void", x, -.28, 1.86, .78, .06, .47)
            box("Beacon", x, -.31, 2.9, .62, .095, .047)
    group("05 Catwalk")
    box("Void", -9, -.66, 3.19, 29.6, 1.32, .17)
    box("Beam", -9, -1.36, 3.19, 29.6, .11, .2)
    box("Edge", -9, -1.415, 3.3, 29.6, .06, .035)
    for h in (3.62, 3.96, 4.28):
        cylinder("Safety", -9, -1.353, h, .025, 29.6, 0, 8)
    for i in range(30):
        x = 5.5-i
        box("Safety", x, -1.35, 3.8, .034, .04, 1.02)
        box("Panel", x, -1.429, 3.2, .081, .037, .28)
        box("Beam", x, -.68, 2.84, .084, .14, .57, drift=-.88)
    for h, r in ((2.93, .112), (2.69, .049), (5.3, .085)):
        cylinder("Edge", -9, -.54, h, r, 29.6, 0)
        for x in range(-22, 6, 2):
            cylinder("Panel", x, -.54, h, r+.018, .074, 0)

    for x in (-20, -12, -4, 4):
        group(f"06 Support {x}")
        box("Panel", x, -.92, 3.4, 1.43, 1.6, 6.8)
        box("Beam", x, -1.77, 3.4, 1.38, .1, 6.8)
        box("Panel", x, -2.28, 5.86, 1.21, .45, 1.76, drift=-1.34)
        for side in (-1, 1):
            box("Edge", x+.68*side, -1.85, 3.4, .059, .072, 6.8)
            cylinder("Edge", x+.82*side, -1.05, 3.4, .051, 6.8)
            for h in (.55, 2.86, 4.56):
                box("Panel", x+.64*side, -1.88, h, .14, .039, .19)
                cylinder("Silver", x+.64*side, -1.91, h, .032, .04, 1, 8)
        box("Void", x+.48, -1.84, 1.54, .245, .06, 2.76)
        for i in range(6):
            box("Yellow", x+.48, -1.88, .41+i*.445, .108, .023, .348, .148)
        box("Void", x+.48, -1.91, 3.88, .31, .23, .59)
        cylinder("Beacon", x+.48, -2.05, 3.88, .097, .344)
        for h in (3.69, 4.07):
            cylinder("Edge", x+.48, -2.05, h, .129, .042)
    group("07 Bay number")
    for x, segments in ((-4.36, "abcdef"), (-3.91, "abdeg")):
        for key, dx, dh in (("a", 0, .41), ("b", .16, .205), ("c", .16, -.205),
                            ("d", 0, -.41), ("e", -.16, -.205), ("f", -.16, .205), ("g", 0, 0)):
            if key in segments:
                box("Mark", x+dx, -1.838, 4.43+dh, .075 if dx else .388, .025, .39 if dx else .075)

    group("08 Overhead girders")
    box("Void", -9, -12, 7.12, 30.4, 24.4, .24)
    for i in range(13):
        y = -2*i
        box("Beam", -9, y, 6.81, 30, .14, .4)
        box("Edge", -9, y, 6.6, 30, .245, .054)
    for x in range(-24, 7, 3):
        box("Panel", x, -12, 6.29, .15, 24, .55)
        box("Beam", x, -12, 5.99, .4, 24, .075)
        for j in range(24):
            box("Edge", x, -.5-j, 6.29, .165, .057, .54)
            cylinder("Void", x, -.25-j, 6.29, .136, .16, 0)
    group("09 Conduits")
    for y in (-3, -9, -15, -21):
        for j, mat in enumerate(("Edge", "Safety", "Silver", "Edge")):
            cylinder(mat, -9, y+j*.139, 5.81, .054, 29.6, 0)
        for x in range(-23, 6, 2):
            box("Beam", x, y+.21, 5.702, .083, .66, .091)
            for dy in (-.096, .515):
                box("Beam", x, y+dy, 6.12, .083, .055, .86)
    group("10 Strip lights")
    for x in range(-21, 6, 3):
        for y in (-1.95, -5.96, -9.96, -14, -18, -22):
            box("Void", x, y, 5.863, .6, 2.12, .165)
            box("Edge", x, y, 5.75, .56, 2.04, .068)
            for dx in (-.12, .12):
                box("Tube", x+dx, y, 5.69, .174, 1.94, .06)

    group("11 Elevator aperture")
    box("Panel", 5.9, -12, 6.2, .42, 24.2, 1.6)
    for y in (-1.12, -20.88):
        box("Panel", 5.87, y, 2.68, .48, 2.26 if y > -2 else 6.26, 5.45)
    for j, mat in enumerate(("Beam", "Void", "Edge", "Panel")):
        x = 5.38+.24*j
        box(mat, x, -10, 5.22+.093*j, .22, 16, .24)
        for side in (-1, 1):
            y = -10+side*(7.68+.093*j)
            box(mat, x, y, 2.63, .22, .26, 5.26)
            box(mat, x, y-side*.48, 4.69+.093*j, .22, .36, 1.03, drift=-side)
    if section == "Hangar":
        build_bay(model, "Gate")
    for i in range(15):
        box("Void", 5-2*i, -1.31, .126, .29, .22, .252)
        box("Beacon", 5-2*i, -1.44, .149, .15, .055, .116)

    for x in (-6.4, 2.56):
        group(f"12 Tool chest {x}")
        box("Panel", x, -1.15, .53, 1.22, .65, .81)
        box("Edge", x, -1.15, .955, 1.28, .72, .072)
        for j in range(5):
            box("Beam", x, -1.5, .245+j*.14, 1.084, .035, .118)
            box("Silver", x, -1.54, .286+j*.14, .91, .036, .027)
        for dx in (-.48, .48):
            for dy in (-.22, .22):
                cylinder("Void", x+dx, -1.15+dy, .106, .106, .09, 1)
        cylinder("Safety", x, -1.18, 1.32, .279, .52, 0)
        for dx in (-.31, .31):
            cylinder("Beam", x+dx, -1.18, 1.32, .332, .069, 0)
        for j in range(7):
            cylinder("Void", x-.234+j*.078, -1.18, 1.32, .289, .022, 0)

    if section == "LaunchBay":
        return
    group("13 Ocean")
    box("Water", 15, -10, -1.4, 20, 38, .4)
    for i in range(170):
        box("Foam", 6.6+i*37 % 103*.17, -18+i*53 % 181*.1, -1.197, .055, .11+i%6*.092, .006)
