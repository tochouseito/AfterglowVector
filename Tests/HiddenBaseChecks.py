"""地下基地の生成メッシュから岩壁の遮蔽と、回避経路の空きを検査する。"""
from pathlib import Path
import math
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Tools"))
import CoastalBase as base
from GenerateAssets import Model


def sections(index):
    mesh = Model()
    base.section(mesh, index)
    origin = 1250 + index*1000
    ox, oy = base.center(origin)
    points = [(ox+x, oy+y, origin-z) for x,y,z in mesh.points]
    for indices in mesh.faces.values():
        for i in range(0, len(indices), 3):
            yield [points[p] for p in indices[i:i+3]]


def check_passage(triangles, start, end, service=False):
    def clearance(s):
        x, y = base.center(s)
        if service:
            for dx, dy, z in base.BYPASS:
                if abs(s-z) <= 15:
                    # 通過目標の周囲に翼とロールの余裕を確保する
                    return x+dx, y+dy, (6, 5)
        return x, y, (28, 15)

    samples = {s: clearance(s) for s in range(start, end+1)}
    # 1 m ごとの断面に対し、三角形の切断線と飛行範囲を照合する
    for tri in triangles:
        (a,b,lo), (c,d,mid), (e,f,hi) = sorted(tri, key=lambda p: p[2])
        if hi == lo:
            continue
        for s in range(max(start, math.ceil(lo)), min(end, math.floor(hi))+1):
            x, y, limits = samples[s]
            t = (s-lo)/(hi-lo)
            left = (a+(e-a)*t-x, b+(f-b)*t-y)
            if s < mid:
                u = (s-lo)/(mid-lo)
                right = (a+(c-a)*u-x, b+(d-b)*u-y)
            elif hi > mid:
                u = (s-mid)/(hi-mid)
                right = (c+(e-c)*u-x, d+(f-d)*u-y)
            else:
                right = (c-x, d-y)
            # 操縦範囲 ±22 m / ±10 m に翼半幅とロール時の余裕を加える
            if not any(min(left[k], right[k]) >= r or max(left[k], right[k]) <= -r
                       for k,r in enumerate(limits)):
                # 斜材は外接矩形が重なるだけの場合があるため、切断線の法線でも分離を調べる
                nx, ny = left[1]-right[1], right[0]-left[0]
                support = abs(nx)*limits[0] + abs(ny)*limits[1]
                if not support or abs(nx*left[0]+ny*left[1]) < support:
                    raise AssertionError((s, left, right))


def obstructed(triangles, distance, target):
    # 視点と扉の間を結ぶ線を原点に投影し、三角形が原点を含むか調べる
    x, y = base.center(distance)
    y += 4
    dx, dy = (target[0]-x)/(1750-distance), (target[1]-y)/(1750-distance)
    for tri in triangles:
        if any(s <= distance or s >= 1740 for _,_,s in tri):
            continue
        line = [(a-x-dx*(s-distance), b-y-dy*(s-distance)) for a,b,s in tri]
        turns = [u*q-v*p for (u,v),(p,q) in zip(line, line[1:]+line[:1])]
        if min(turns) > 0 or max(turns) < 0:
            return True
    return False


if __name__ == "__main__":
    inlet = list(sections(0))
    check_passage(inlet, 0, 1750)
    check_passage(sections(11), 11750, 13500)
    for index in range(1, 11):
        start = 750 + index*1000
        check_passage(sections(index), start, start+1000, index == 9)
    for s in (0, 350, 700):
        for x in (-32, 0, 32):
            for y in (22, 34, 46):
                assert obstructed(inlet, s, (x, y)), (s, x, y)
    assert not obstructed(inlet, 1440, (0, 34))
    seams = []
    for side in (-1, 1):
        door = Model()
        base.rock_door(door, side)
        # 全開時の移動量は CourseChecks の確認値に合わせる
        assert min(side*x + 43 for x, y, z in door.points) >= 40
        seams.append({(x, y, z) for x, y, z in door.points if abs(x) <= 3 and z > 0})
    assert seams[0] == seams[1] and len(seams[0]) == 13
    print("Hidden base passage and sight lines passed")
