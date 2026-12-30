"""大渓谷。飛行レールと共通の断面から地層、川、岩門を一体で組み立てる。"""
import math
import random
import re
from pathlib import Path


ROUTE = Path(__file__).resolve().parents[1] / "Assets/Source/Native/CanyonRoute.h"


def rows(text, name, size):
    block = text.split(name + "[]", 1)[1].split("};", 1)[0]
    values = [float(v) for v in re.findall(r"-?\d+(?:\.\d+)?", block)]
    if not values or len(values) % size:
        raise ValueError(f"{name} の節点が不足しています")
    return [values[i:i + size] for i in range(0, len(values), size)]


def ease(t):
    t = max(0., min(1., t))
    return t * t * (3 - 2 * t)


def sample(knots, s):
    for (x, y, z), (u, v, w) in zip(knots, knots[1:]):
        if s <= w:
            t = ease((s - z) / (w - z))
            return x + (u - x) * t, y + (v - y) * t
    return knots[-1][:2]


def build(model):
    text = ROUTE.read_text(encoding="utf8")
    path = rows(text, "k_canyonPath", 3)
    profile = rows(text, "k_canyonProfile", 3)
    arches = rows(text, "k_canyonArches", 1)
    length = path[-1][2]
    rng = random.Random(2062)
    if length != profile[-1][2] or any(a[2] >= b[2] for k in (path, profile) for a, b in zip(k, k[1:])):
        raise ValueError("大渓谷の経路と断面を確認してください")

    def face(material, *vertices):
        points = [(x, y, -s) for x, y, s in vertices]
        # 曲がり角でねじれる層の両半分には、それぞれの面の法線を付ける
        if len(points) == 4:
            a, b, c, d = points
            def normal(p, q):
                u, v, w = (p[i] - a[i] for i in range(3))
                x, y, z = (q[i] - a[i] for i in range(3))
                return v*z - w*y, w*x - u*z, u*y - v*x
            left, right = normal(b, c), normal(c, d)
            if sum(x*y for x, y in zip(left, right)) < .8 * math.hypot(*left) * math.hypot(*right):
                model.face(material, a, b, c)
                model.face(material, a, c, d)
                return
        model.face(material, *points)

    def section(s):
        return (*sample(path, s), *sample(profile, s))

    # 長い直線の面数を抑えつつ、屈曲・高低差が急な箇所の弦が飛行路を横切らないようにする
    stations = {p[2] for p in path + profile}

    def refine(s, end):
        a, b = section(s), section(end)
        middle = (s + end) / 2
        if end - s > 36 or any(abs(2 * v - x - y) > .26 for x, y, v in zip(a, b, section(middle))):
            stations.add(middle)
            refine(s, middle)
            refine(middle, end)

    knots = sorted(stations)
    for start, end in zip(knots, knots[1:]):
        refine(start, end)

    def bank(side, s, width):
        # 下部の張り出しを断面より外側に留め、高い位置ほど大きな浸食の凹凸を付ける
        near = 1 - ease((width - 25) / 102)
        coast = ease(s / 450) * ease((length - s) / 520)
        scale = (.33 + .67 * near) * coast
        phase = s / 114 + 1.7 * side
        fold = 1 + .14 * math.sin(phase) + .10 * math.cos(phase * 2.67)
        height = (58 + 19 * math.sin(s / 172 + side * 1.8) + rng.uniform(0, 14)) * scale + 3
        toe = width + 1 + rng.uniform(.1, 3.6)
        bench = toe + 4 + 4 * math.cos(phase * 3) + rng.uniform(0, 6)
        rim = bench + 9 + 8 * math.cos(phase * 2) + rng.uniform(1, 10)
        return [
            (toe, .65),
            (bench + 1, height * .15 * fold),
            (bench + 2, height * .27 * fold),
            (bench, height * .30 * fold),
            (bench + .4, height * .38 * fold),
            (rim, height * .45 * fold),
            (rim + rng.uniform(-1, 4), height * .71),
            (rim + 5, height * .79),
            (rim + 5, height),
            (rim + 12, height + 2 * scale),
            (rim + 96, height * .95),
            (width + 285, height * 1.15 + scale * rng.uniform(20, 78)),
            (width + 480, height * .66 + scale * rng.uniform(50, 160)),
            (width + 1250, 1)
        ]

    def terrain(s):
        x, y, half, depth = section(s)
        bottom = y - depth - .95
        channel = ease((s - 3530) / 430) * ease((7430 - s) / 310)
        # 水面は左右の河岸と同じ頂点を使い、蛇行部にも継ぎ目を作らない
        river = min(half * .54, 16 + 7 * math.cos(s / 132)) * channel + .7
        bend = math.sin(s / 94) * min(half * .18, 11) * channel
        bed = [(bend - river - .55, .2), (bend - river, 0),
               (bend + river, 0), (bend + river + .55, .2)]
        left = [(-offset, h) for offset, h in reversed(bank(-1, s, half))]
        right = bank(1, s, half)
        return [(x + u, bottom + v, s) for u, v in left + bed + right]

    layers = ["Shale", "Clay", "Ochre", "Sand", "Shale", "Sand", "Ochre",
              "Sand", "Clay", "Shale", "Sand", "Clay", "Shale"]
    previous = None
    for s in sorted(stations):
        points = terrain(s)
        if previous:
            river = 3610 < s < 7410
            bed = ["Ochre", "Glass", "Sea", "Glass", "Ochre"] if river else ["Sand"] * 5
            for i, material in enumerate(layers[::-1] + bed + layers):
                if material == "Sand" and (i < len(layers) or i >= len(layers) + len(bed)) and rng.random() < .18:
                    material = "Shale"
                face(material, previous[i], previous[i + 1], points[i + 1], points[i])
        previous = points

    def mesa(x, y, s, scale, height):
        # 谷の長い直線からは水平な冠とその脇に残った細い塔が目印になる
        count = 9
        phase = rng.uniform(0, math.tau)
        radius = [scale * rng.uniform(.79, 1.18) for _ in range(count)]
        prev = None
        for level, ratio, stone in ((-1.1, 1.35, "Clay"), (.23, 1, "Clay"), (.55, .68, "Shale"),
                                    (.66, .63, "Ochre"), (.72, .60, "Clay"), (.95, .56, "Sand"),
                                    (1, .43, "Ochre")):
            ring = []
            for i, r in enumerate(radius):
                a = phase + math.tau * i / count
                ring.append((x + math.cos(a) * r * ratio, y + height * level, s + math.sin(a) * r * ratio))
            if prev:
                for i in range(count):
                    face(stone, prev[i - 1], prev[i], ring[i], ring[i - 1])
            prev = ring
        for i in range(count):
            face("Ochre", (x, y + height, s), ring[i - 1], ring[i])

    # 孤立岩は前後の断面も含めて航路の外に置く
    for s in range(190, int(length) - 189, 191):
        x, y, half, depth = section(s)
        side = rng.choice((-1, 1))
        scale = rng.uniform(39, 90)
        h = rng.uniform(68, 185)
        samples = [section(s + k) for k in range(-150, 151, 10)]
        edge = max(side * u + w for u, _, w, _ in samples)
        tower = edge + scale * 1.6 + rng.uniform(2, 120)
        mesa(side * tower, y - depth, s, scale, h)
        if half > 46:
            mesa(side * (tower - scale * .82), y - depth, s + 34, scale * .28, h * .75)

    # 落水は滝壺から壁の上に曲げて接続。細い水筋と白泡を上下で色分けする
    for n in range(16):
        first = 6176 + n * 3
        last = first + rng.uniform(2.2, 2.98)
        end = rng.uniform(-.1, 4)
        prev = None
        for lift, dx, mat in ((end, .6, "White"), (end + 6, 1.5, "White"),
                              (32, 3.5, "Ice" if n % 3 else "Sky"), (59, 6.5, "Glass" if n % 4 else "Ice"),
                              (83, 17, "Ice"), (88, 56, "Sky")):
            row = []
            for s in (first, last):
                x, y, half, depth = section(s)
                row.append((x + half + dx, y - depth + lift, s))
            if prev:
                face(mat, prev[0], row[0], row[1], prev[1])
            prev = row

    # 岩門の内側は飛行判定と共通の長方形。外縁に砂岩の段差を重ねる
    for index, (s,) in enumerate(arches):
        x, y, _, _ = section(s)
        top = 0 if index == 0 else 10
        inner = [(-17, -14), (-17, -10), (-17, -6), (-17, top),
                 (-11, top), (-3, top), (7, top), (13, top),
                 (17, top), (17, -5), (17, -10), (17, -14)]
        outer = [(-57, -34), (-51, -10), (-44, 13), (-39, 26),
                 (-25, 36), (-13, 39), (8, 35), (27, 37),
                 (35, 24), (39, 11), (49, -5), (54, -34)]
        outer = [(u, v + rng.uniform(-3, 4)) for u, v in outer]
        back = None
        for f, z, stone in ((0, -18, "Clay"), (.22, -21, "Shale"), (.29, -19, "Ochre"),
                            (.65, -16, "Sand"), (.70, -15, "Clay"), (.81, -17, "Shale"),
                            (1, -12, "Sand"), (1, 10, "Ochre"), (.64, 17, "Clay"), (0, 18, "Shale"),
                            (0, -18, "Clay")):
            ring = [(x + a + f * (u - a), y + b + f * (v - b), s + z + f * rng.uniform(-2, 2))
                    for (a, b), (u, v) in zip(inner, outer)]
            if back:
                for i in range(len(inner)):
                    face(stone, back[i - 1], back[i], ring[i], ring[i - 1])
            back = ring
