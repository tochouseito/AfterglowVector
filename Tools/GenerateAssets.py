"""残光航路の公開用モデルと、手元の GLB を使う任意のローカル版を生成する。"""
import argparse
from collections import Counter
import hashlib
import json
import math
from pathlib import Path
import shutil
import struct
import subprocess
import uuid

import Canyon
import CoastalBase
import Expedition
from CarrierBay import PALETTE, build_bay, deck_finish, island_pose, tug_pose
from TitleMaterials import face_graph, light_graph


PROJECT = Path(__file__).resolve().parents[1]
PUBLIC = PROJECT / "Assets" / "Content"
LOCAL = PROJECT / "Intermediate" / "LocalArt" / "Content"
ADDITIONAL = dict(PlayerB=1, PlayerC=1, Bomber=3, Boss=1, Heli=3, Drone=6, Ace=3, Ship=2)
POOLS = {
    "Box": dict(Steel=84, Orange=38, Cyan=28, Dark=60, White=36, Glass=14, Sea=3, Gold=12, Red=6),
    "Ball": dict(Orange=28, Cyan=18, White=28, Ice=12, Steel=4, Gold=1, Sky=5),
    "Line": dict(Orange=64, Cyan=96, White=48, Gold=64, Red=24),
    "Floor": dict(Sand=10), "WallA": dict(Sand=10), "WallB": dict(Sand=10),
    "Pillar": dict(Sand=12), "Overhang": dict(Sand=6),
    "Player": dict(White=1), "Fighter": dict(White=20),
    **{shape: dict(White=count) for shape, count in ADDITIONAL.items()},
}

# ベースカラーは線形 RGB。4番目は同じ色を加える自己発光量
COLORS = {
    "Steel": (.157, .248, .334, .05), "Dark": (.027, .039, .063, .03),
    "White": (.86, .925, 1, .12), "Glass": (.032, .14, .255, .24),
    "Ice": (.52, .715, .88, .32), "Sky": (.16, .47, .85, .60),
    "Sea": (.012, .155, .26, .28), "Orange": (1, .18, .018, .75),
    "Cyan": (.024, .76, 1, .90), "Gold": (1, .56, .041, .75),
    "Red": (.95, .038, .027, .8), "Sand": (.54, .224, .098, .05),
    "Clay": (.28, .067, .035, .045), "Ochre": (.71, .354, .143, .05),
    "Shale": (.35, .12, .075, .05), "Hull": (.5, .636, .72, .035),
    "Navy": (.046, .086, .136, .035), "Canopy": (.006, .072, .121, .2),
    "Accent": (.94, .205, .022, .13), "Jet": (.07, .75, 1, 2.1),
}


def asset_id(name):
    # 再生成時もオブジェクト、モデル、材質の参照 ID を固定
    return str(uuid.uuid5(uuid.NAMESPACE_URL, "afterglow-vector/" + name))


def put(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    payload = data.encode("utf-8") if isinstance(data, str) else data
    if not path.is_file() or path.read_bytes() != payload:
        tmp = path.with_suffix(path.suffix + ".building")
        tmp.write_bytes(payload)
        tmp.replace(path)


def material(root, name, value, texture=None, metal_map=None, factors=None, emission_map=None):
    r, g, b, glow = value
    metal = .28 if name in ("Steel", "Navy", "Hull", "Canopy") else .02
    rough = .27 if name in ("Glass", "Canopy", "Sea") else .67
    if factors:
        metal, rough = factors
    er, eg, eb = (1, 1, 1) if emission_map else (r*glow, g*glow, b*glow)
    text = (f"version=5\nassetId={asset_id('mat/' + name)}\ntype=Material\n"
            f"baseColor={r},{g},{b},1\nmetallic={metal}\nroughness={rough}\n"
            "alphaMode=opaque\nalphaCutoff=0.5\n"
            f"emissiveR={er:.5f}\nemissiveG={eg:.5f}\nemissiveB={eb:.5f}\n"
            "normalScale=1\nocclusionStrength=1\nanisotropy=0\nclearCoat=0\ncoatRoughness=0.1\nsheen=0\n")
    if emission_map:
        text += f"emissiveTexture={emission_map}\n"
    if texture:
        text += f"baseColorTexture={texture}\n"
    if metal_map:
        text += f"metallicRoughnessTexture={metal_map}\n"
    put(root / "Materials" / (name + ".cuemat"), text)


def unit(v):
    length = math.hypot(*v)
    return tuple(x/length for x in v) if length > 1e-10 else (0, 1, 0)


def normal(a, b, c):
    x, y, z = (j-i for i, j in zip(a, b))
    u, v, w = (j-i for i, j in zip(a, c))
    return unit((y*w-z*v, z*u-x*w, x*v-y*u))


def text_field(s):
    b = s.encode("utf-8")
    return struct.pack("<I", len(b)) + b


class Model:
    def __init__(self):
        self.points, self.normals, self.uv = [], [], []
        self.faces = {}

    def face(self, mat, *points):
        first = len(self.points)
        n = normal(*points[:3])
        for x, y, z in points:
            self.points.append((x, y, z))
            self.normals.append(n)
            self.uv.append((x, z))
        indices = self.faces.setdefault(mat, [])
        for i in range(1, len(points)-1):
            indices.extend((first, first+i, first+i+1))

    def bounds(self):
        limits = [(min(seq), max(seq)) for seq in zip(*self.points)]
        center = tuple((a+b)/2 for a, b in limits)
        size = tuple(b-a for a, b in limits)
        if min(size) <= 0:
            raise ValueError("厚みがないメッシュ")
        return center, size

    def write(self, root, name, frame=None):
        # CueEngine CUEMODL2。各スロットの三角形を連続させ、属性は SoA で出力
        center, size = frame or self.bounds()
        pos = [tuple((p-c)/w for p, c, w in zip(v, center, size)) for v in self.points]
        normals = [unit(tuple(n*w for n, w in zip(v, size))) for v in self.normals]
        slots, parts, indices = bytearray(), bytearray(), []
        for i, (mat, faces) in enumerate(self.faces.items()):
            slots += text_field(asset_id("slot/" + mat)) + text_field(mat) + asset_id("mat/" + mat).encode()
            parts += struct.pack("<III", len(indices), len(faces), i)
            indices.extend(faces)
        if min(indices) < 0 or max(indices) >= len(pos) or len(indices)%3:
            raise ValueError("インデックス範囲外")
        meta = slots + text_field(name) + struct.pack("<III", 0, len(pos), len(self.faces)) + parts
        width = 2 if len(pos) <= 65535 else 4
        data = bytearray(b"CUEMODL2" + asset_id("mesh/" + name).encode() + bytes(36))
        data += struct.pack("<8I", len(pos), len(indices), 3, width, len(meta), 1, len(self.faces), 0)
        data += meta
        for values, fmt in ((pos, "<3f"), (normals, "<3f"), (self.uv, "<2f")):
            for v in values:
                data += struct.pack(fmt, *v)
        data += struct.pack("<" + str(len(indices)) + ("H" if width == 2 else "I"), *indices)
        put(root / "Models" / (name + ".cuemodel"), data)


def join_rings(m, a, b, mat):
    for i in range(len(a)):
        m.face(mat, a[i-1], a[i], b[i], b[i-1])


def box(mat):
    m = Model()
    a, b = [[(x, y, z) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))] for z in (-1, 1)]
    join_rings(m, a, b, mat)
    m.face(mat, *reversed(a))
    m.face(mat, *b)
    return m


def ball(mat):
    m = Model()
    last = None
    for k in range(1, 8):
        z = math.cos(math.pi*k/8)
        r = math.sin(math.pi*k/8)
        ring = [(r*math.cos(i*math.pi/6), r*math.sin(i*math.pi/6), z) for i in range(12)]
        for i in range(12):
            if last is None:
                m.face(mat, (0, 0, 1), ring[i-1], ring[i])
            if k == 7:
                m.face(mat, (0, 0, -1), ring[i], ring[i-1])
        if last:
            join_rings(m, ring, last, mat)
        last = ring
    return m


def fighter(enemy):
    # 断面をつないだ簡易胴体、角を落とした主翼、垂直尾翼と双発ノズル
    m = Model()
    shell, trim = ("Steel", "Accent") if enemy else ("Hull", "Cyan")

    def tube(color, sections, count=8):
        last = None
        for x, y, z, rx, ry in sections:
            ring = [(x+rx*math.cos(i*math.tau/count), y+ry*math.sin(i*math.tau/count), z)
                    for i in range(count)]
            if last:
                join_rings(m, last, ring, color)
            else:
                m.face(color, *reversed(ring))
            last = ring
        m.face(color, *last)

    def plate(color, corners, h):
        top = [(x, y+h, z) for x, y, z in corners]
        if normal(*corners[:3])[1] < 0:
            top.reverse()
            corners.reverse()
        m.face(color, *top)
        m.face(color, *reversed(corners))
        join_rings(m, corners, top, color)

    tube(shell, [(0, 0, z, w, r) for z, w, r in
                 [(-6, .045, .045), (-3, .60, .56), (-.8, 1, .84), (1.7, 1.4, .75), (4.8, 1, .5)]])
    tube("Canopy", [(0, .44, -3.7, .05, .05), (0, .71, -2.4, .47, .45),
                    (0, .76, -1.1, .48, .35), (0, .65, .6, .22, .12)])
    for sign in (-1, 1):
        tip = 4 * sign
        lead = 1.1 if enemy else 1.9
        plate(shell, [(.6*sign, 0, -2.3), (tip, .15, lead), (tip, .15, 3.1), (.7*sign, 0, 3.6)], .14)
        plate(trim, [(3.48*sign, .18, lead-.48), (tip, .17, lead), (tip, .17, 3.1),
                     (3.48*sign, .18, 3.14)], .16)
        plate("Navy", [(.8*sign, 0, 3.2), (2.72*sign, .14, 5.3), (2.6*sign, .14, 6), (.9*sign, 0, 5.3)], .12)
        plate(trim, [(sign, .16, 3.6), (2.72*sign, .31, 5.3), (2.62*sign, .31, 5.55),
                     (sign, .16, 4.2)], .04)
        tube("Navy", [(sign*.89, -.08, z, r, r) for z, r in [(-1.6, .37), (1, .62), (5.4, .43)]])
        tube("Orange" if enemy else "Jet", [(sign*.89, -.08, z, r, r)
                                             for z, r in [(5.4, .345), (5.55, .31)]])
        for c, y0, y1 in ((shell, .4, 1.9), (trim, 1.9, 2.23)):
            tube(c, [(sign*(.94+.3*y), y, 1.8+1.2*y, .08, .10) for y in (y0, y1)])
            for off in (-.05, .05):
                quad = [(sign*(.94+.3*y) + off, y, z)
                        for y, z in [(y0, 1.8+1.2*y0), (y1, 1.8+1.2*y1), (y1, 5+.2*y1), (y0, 5+.2*y0)]]
                m.face(c, *(quad if off > 0 else reversed(quad)))
    return m


def additional_model(shape):
    # 未導入の機種にも固有のシルエットを与える
    if shape in ("PlayerB", "PlayerC", "Ace", "Bomber", "Drone"):
        colors = {"PlayerB": ("White", "Glass"), "PlayerC": ("Steel", "Gold"),
                  "Ace": ("Red", "Dark"), "Bomber": ("Navy", "Accent"), "Drone": ("Dark", "Accent")}
        body, trim = colors[shape]
        m = fighter(shape not in ("PlayerB", "PlayerC"))
        mapping = {"Hull": body, "Steel": body, "Accent": trim, "Cyan": trim}
        m.faces = {mapping.get(k, k): v for k, v in m.faces.items()}
        if shape in ("PlayerB", "Bomber", "Drone"):
            m.points = [(x * (1.3 if abs(x) > 3 else 1), y, z) for x, y, z in m.points]
        return m

    m = Model()

    def part(base, center, size):
        offset = len(m.points)
        for p, n in zip(base.points, base.normals):
            m.points.append(tuple(c + x*s for c, x, s in zip(center, p, size)))
            m.normals.append(unit(tuple(x/s for x, s in zip(n, size))))
        m.uv.extend(base.uv)
        for key, faces in base.faces.items():
            m.faces.setdefault(key, []).extend(offset + i for i in faces)

    if shape == "Heli":
        part(ball("Steel"), (0, 0, 0), (.56, .54, .98))
        part(ball("Glass"), (0, .12, -.52), (.48, .4, .56))
        part(box("Navy"), (0, 0, 1.3), (.13, .14, .92))
        part(box("Orange"), (0, .16, 2.04), (.08, .32, .1))
        part(box("Dark"), (0, .52, 0), (.09, .23, .09))
        for x, z in ((2.25, .09), (.09, 2.25)):
            part(box("Dark"), (0, .75, 0), (x, .035, z))
    elif shape == "Ship":
        part(ball("Navy"), (0, 0, 0), (1, .35, 3.3))
        part(box("Steel"), (0, .25, .12), (.78, .12, 2.2))
        part(box("Dark"), (0, .64, .35), (.52, .44, .84))
        part(box("Glass"), (0, .89, .32), (.61, .12, .9))
        part(box("Steel"), (0, 1.15, .48), (.15, .58, .16))
        part(box("Orange"), (0, 1.64, .48), (.47, .07, .08))
    else:
        part(ball("Orange"), (0, 0, 0), (.46, .46, .42))
        for i in range(24):
            a = i*math.tau/24
            part(box("Steel" if i % 3 else "Gold"), (math.cos(a), math.sin(a), 0), (.15, .15, .25))
        for sign in (-1, 1):
            part(box("Dark"), (.53*sign, 0, 0), (.51, .13, .17))
            part(box("Red"), (.94*sign, 0, .18), (.15, .23, .16))
    return m


def canyon(name):
    m = Model()
    layers = ("Clay", "Sand", "Shale", "Sand", "Ochre", "Sand", "Clay", "Ochre")
    if name == "Floor":
        for k in range(8):
            m.face(layers[k], (-1, 0, k), (-1, 0, k+1), (1, 0, k+1), (1, 0, k))
        m.face("Clay", (-1, -1, 0), (1, -1, 0), (1, -1, 8), (-1, -1, 8))
        return m
    previous = None
    for k in range(9):
        y = k / 8
        ring = []
        for i in range(12):
            phi = i * math.pi / 6
            r = 1 + .09*math.sin(k*4.5) + .08*math.cos(7*i+2*y)
            if name.startswith("Wall"):
                q = 2*(name == "WallB")
                x = -.9 if i >= 9 else .64 + .22*math.sin(q + math.pi*i/4) + .19*math.cos(.8*k+i)
                z = 1-i/4 if i <= 8 else (-1 if i == 9 else 1 if i == 11 else 0)
                ring.append((x, y, z))
            else:
                ring.append((r*math.cos(phi), y, -r*math.sin(phi)))
        if previous:
            join_rings(m, previous, ring, layers[k-1])
        else:
            m.face("Shale", *reversed(ring))
        previous = ring
    m.face("Ochre", *previous)
    return m


PRIVATE_MODELS = {
    "Player": "PlayerFighter/PlayerFighter_Prototype.glb",
    "Fighter": "CanyonFighter/CanyonFighter.glb",
    "Floor": "CanyonTerrain/CanyonFloor_64m.glb",
    "WallA": "CanyonTerrain/CanyonWall_A_64m.glb",
    "WallB": "CanyonTerrain/CanyonWall_B_64m.glb",
    "Overhang": "CanyonTerrain/CanyonOverhang.glb",
    "Pillar": "CanyonTerrain/CanyonPillar.glb",
}


def texture_png(raw, limit):
    # CueEngine のテクスチャ入力は PNG と DDS。追加パッケージ不要の Windows 標準機能で変換
    command = """
    $ErrorActionPreference = 'Stop'
    Add-Type -AssemblyName System.Drawing
    $stream = [IO.MemoryStream]::new()
    [Console]::OpenStandardInput().CopyTo($stream)
    $stream.Position = 0
    $image = [Drawing.Image]::FromStream($stream)
    try {
        $ratio = [Math]::Min(1.0, [double]MAXIMUM / [Math]::Max($image.Width, $image.Height))
        $w = [Math]::Max(1, [int]($ratio * $image.Width))
        $h = [Math]::Max(1, [int]($ratio * $image.Height))
        $bitmap = [Drawing.Bitmap]::new($w, $h)
        $g = [Drawing.Graphics]::FromImage($bitmap)
        $g.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
        $g.DrawImage($image, 0, 0, $w, $h)
        $g.Dispose()
        $out = [IO.MemoryStream]::new()
        $bitmap.Save($out, [Drawing.Imaging.ImageFormat]::Png)
        $bitmap.Dispose()
        $out.WriteTo([Console]::OpenStandardOutput())
    } finally {
        $image.Dispose()
        $stream.Dispose()
    }
    """
    result = subprocess.run(["powershell.exe", "-NoProfile", "-NonInteractive", "-Command",
                             command.replace("MAXIMUM", str(limit))],
                            input=raw, stdout=subprocess.PIPE, check=True)
    if not result.stdout.startswith(b"\x89PNG\r\n\x1a\n"):
        raise ValueError("PNG 変換に失敗")
    return result.stdout


def check_player_surface(model):
    """UV 境界では同じ位置の頂点が複製されるため、座標で有向辺の対応を検査する。"""
    coordinates = {}
    ids = [coordinates.setdefault(p, len(coordinates)) for p in model.points]
    edges = Counter()
    for indices in model.faces.values():
        for i in range(0, len(indices), 3):
            a, b, c = (ids[j] for j in indices[i:i+3])
            if a == b or b == c or c == a:
                raise ValueError("修復済みツバメに同じ頂点を含む三角形があります")
            edges.update(((a, b), (b, c), (c, a)))
    if not edges or any(n != 1 or edges[b, a] != 1 for (a, b), n in edges.items()):
        raise ValueError("修復済みツバメの面が閉じていないか、辺の重複または向きの不整合があります")


def import_glb(root, art, shape):
    # 今回の Blender 書き出し分のみ。1メッシュ、変換適用済み、画像バッファ内蔵
    path = art / (PRIVATE_MODELS[shape] if shape in PRIVATE_MODELS else shape + ".glb")
    repaired = shape == "Player" and path.with_name("PlayerFighter_Repaired.glb").is_file()
    if repaired:
        path = path.with_name("PlayerFighter_Repaired.glb")
    data = path.read_bytes()
    magic, version, length, size, typ = struct.unpack_from("<4sIII4s", data)
    if (magic, version, length, typ) != (b"glTF", 2, len(data), b"JSON"):
        raise ValueError(f"GLB 2.0 形式を確認してください {path}")
    doc = json.loads(data[20:20+size])
    if (len(doc["nodes"]) != 1 or doc["nodes"][0].get("mesh") != 0 or
            set(doc["nodes"][0]).intersection(("matrix", "translation", "rotation", "scale"))):
        raise ValueError(f"オブジェクト変換を適用してください {path}")
    n, typ = struct.unpack_from("<I4s", data, 20+size)
    buf = memoryview(data)[28+size:]
    if typ != b"BIN\x00" or len(buf) != n:
        raise ValueError(f"バッファが不正です {path}")

    def view(index):
        desc = doc["bufferViews"][index]
        offset = desc.get("byteOffset", 0)
        if desc["buffer"] or offset < 0 or offset + desc["byteLength"] > n:
            raise ValueError(f"ビューが範囲外です {path}")
        return buf[offset:offset+desc["byteLength"]]

    def read(index, kind):
        a = doc["accessors"][index]
        i = a["bufferView"]
        formats = {("SCALAR", 5123): "<H", ("SCALAR", 5125): "<I",
                   ("VEC2", 5126): "<2f", ("VEC3", 5126): "<3f"}
        fmt = struct.Struct(formats[(a["type"], a["componentType"])])
        stride = doc["bufferViews"][i].get("byteStride", fmt.size)
        if a["type"] != kind or "sparse" in a or stride < fmt.size:
            raise ValueError(f"非対応の頂点形式です {path}")
        src = view(i)
        start = a.get("byteOffset", 0)
        for j in range(a["count"]):
            yield fmt.unpack_from(src, start + j*stride)

    def texture(entry, space):
        img = doc["images"][doc["textures"][entry["index"]]["source"]]
        raw = view(img["bufferView"])
        label = space + "_" + hashlib.sha256(raw).hexdigest()[:20]
        tid = asset_id("local/tex/" + label)
        dst = root / "Textures" / (label + ".png")
        if img["mimeType"] not in ("image/png", "image/jpeg"):
            raise ValueError(f"非対応の画像形式です {path}")
        limit = 256 if shape in ("Heli", "Drone", "Ace", "Ship", "Bomber") else 512
        if not dst.is_file() or struct.unpack_from(">II", dst.read_bytes(), 16) != (limit, limit):
            put(dst, texture_png(raw, limit))
        put(dst.with_suffix(".png.cuemeta"), f"version=1\nassetId={tid}\ntype=Texture\ncolorSpace={space}\n")
        return tid

    # 既存の自機・敵機は機首 +Z。新規モデルは PrepareModels.py で前方 -Z に調整済み
    sign = -1 if shape in ("Player", "Fighter") else 1
    model = Model()
    for p in doc["meshes"][0]["primitives"]:
        if p.get("mode", 4) != 4:
            raise ValueError(f"三角形以外は使えません {path}")
        attr = p["attributes"]
        base = len(model.points)
        for key, target in (("POSITION", model.points), ("NORMAL", model.normals)):
            target.extend((sign*x, y, sign*z) for x, y, z in read(attr[key], "VEC3"))
        model.uv.extend(read(attr["TEXCOORD_0"], "VEC2"))
        if len(model.normals) != len(model.points) or len(model.uv) != len(model.points):
            raise ValueError(f"頂点属性が一致しません {path}")
        pbr = doc["materials"][p["material"]]["pbrMetallicRoughness"]
        color = texture(pbr["baseColorTexture"], "sRGB")
        metal = pbr.get("metallicRoughnessTexture")
        m = "Local" + shape + str(p["material"])
        material(root, m, (*pbr.get("baseColorFactor", [1, 1, 1])[:3], 0), color,
                 texture(metal, "Linear") if metal else None,
                 (pbr.get("metallicFactor", 1), pbr.get("roughnessFactor", 1)))
        model.faces.setdefault(m, []).extend(base+i for i, in read(p["indices"], "SCALAR"))
    if repaired:
        check_player_surface(model)
    return model


def sky_source(art):
    """同じ原本を制作素材版と単体ビルドで使用する。公開版に制作素材は不要。"""
    name = "kloppenheim_05_puresky_8k.hdr"
    digest = "d80ffef8da49a4c8db52fabbf8a1adda0dbf24564020a0c41b73319f73b25087"
    cache = PROJECT / "Intermediate" / "Sky" / name
    source = (art or PROJECT.parent / "AfterglowVectorAssets" / "Art") / "Sky" / name
    if not source.is_file():
        source = cache
    if source.is_file():
        if hashlib.sha256(source.read_bytes()).hexdigest() != digest:
            raise ValueError(f"空の原本が異なります。素材側で git lfs pull を確認してください: {source}")
        return source
    url = f"https://dl.polyhaven.org/file/ph-assets/HDRIs/hdr/8k/{name}"
    print(f"Poly Haven から CC0 の空を取得します: {url}", flush=True)
    data = subprocess.check_output(["curl.exe", "-fsSL", "--retry", "2", "--max-time", "180", url])
    if hashlib.sha256(data).hexdigest() != digest:
        raise ValueError("Poly Haven の配布データが変更されています。原本を確認してください")
    put(cache, data)
    return cache


def skybox(root, art):
    # FFmpeg で HDR を sRGB に変換し、DirectX の面順 +X, -X, +Y, -Y, +Z, -Z で縦に出力する。
    # 前方は -Z。飛行方向に雲が広がる角度を選び、タイトルの見上げ角はカメラで調整する。
    side = 2048
    if not shutil.which("ffmpeg"):
        raise RuntimeError("空の変換には v360 と zscale 対応の FFmpeg が必要です。Docs/Assets.md を参照")
    filters = (
        "tonemap=clip:param=0.88:desat=0,zscale=transferin=linear:transfer=iec61966-2-1,format=gbrp16le,"
        "curves=r=0/0 0.38/0.085 0.65/0.52 0.85/0.89 1/0.99:"
        "g=0/0 0.50/0.45 0.8/0.87 1/0.995:b=0/0 0.60/0.735 0.86/0.944 1/0.999,"
        f"v360=input=e:output=c1x6:w={side}:h={6 * side}:yaw=-116:pitch=-6:"
        "out_forder=rludfb:interp=lanczos,format=rgba"
    )
    faces = subprocess.check_output([
        "ffmpeg", "-nostdin", "-v", "error", "-i", str(sky_source(art)),
        "-vf", filters, "-frames:v", "1", "-f", "rawvideo", "pipe:1",
    ])
    if len(faces) != 6 * side * side * 4:
        raise ValueError("空テクスチャの出力サイズが不正です")
    dds = bytearray(148)
    struct.pack_into("<4s7I", dds, 0, b"DDS ", 124, 0x100f, side, side, side*4, 0, 1)
    struct.pack_into("<II4s", dds, 76, 32, 4, b"DX10")
    struct.pack_into("<II", dds, 108, 0x1008, 0xfe00)
    struct.pack_into("<5I", dds, 128, 29, 3, 4, 1, 0)  # R8G8B8A8_UNORM_SRGB
    dds.extend(faces)
    put(root / "Textures" / "Afterglow.dds", dds)
    put(root / "Textures" / "Afterglow.dds.cuemeta",
        f"version=1\nassetId={asset_id('sky')}\ntype=Texture\ncolorSpace=sRGB\n")


def scene(root):
    text = ["formatVersion=18", "sceneId=ed8f7b04-741d-4e46-af92-74b791a82d2b", "name=Main",
            "skybox.textureAssetId=" + asset_id("sky"), "skybox.rotationRadians=0", "skybox.intensity=1",
            "ambientLight.color=0.84,0.9,1", "ambientLight.intensity=0.55"]

    def obj(name, position="0,0,0", rotation="0,0,0,1"):
        text.extend(["", f"[object {asset_id('object/' + name)}]", "name=" + name, "active=true",
                     "transform.position=" + position, "transform.rotation=" + rotation, "transform.scale=1,1,1"])

    obj("Director")
    key = "script.af97fe9f-b931-4a79-9636-e273ac11ae84."
    text.extend([key + "typeId=av.Flight", key + "schemaVersion=1", key + "enabled=true"])
    obj("Camera", "0,4,18")
    text.extend(["camera.projection=perspective", "camera.fovYRadians=1.012291", "camera.near=0.08", "camera.far=3500"])
    obj("Sun", "0,60,0", "-0.46193977,0.33141357,0.19134172,0.80010315")
    text.extend(["directionalLight.color=1,0.905,0.79", "directionalLight.intensity=1.75"])
    def save(name, groups, shared=False, stage=0):
        entries = text.copy() if shared else [
            "formatVersion=18", "sceneId=" + asset_id("scene/"+name), "name=" + name]
        for shape, counts in groups.items():
            for tint, count in counts.items():
                mesh = shape + ("_" + tint if tint else "")
                for i in range(count):
                    label = f"{mesh}_{i}"
                    source = f"Landscape{stage}_White" if shape == "Landscape" else mesh
                    uid = asset_id("object/" + ("" if shared else name + "/") + label)
                    entries.extend(["", f"[object {uid}]", "name=" + label, "active=true",
                                    "transform.position=0,0,4000", "transform.rotation=0,0,0,1",
                                    "transform.scale=1,1,1", "mesh.assetId=" + asset_id("mesh/" + source)])
        put(root / "Scenes" / (name + ".cuescene"), "\n".join(entries) + "\n")

    # 同じ名前の描画枠も Scene ごとに別実体。先読み中に使用中の機体を動かさない。
    save("Main", {k: POOLS[k] for k in ("Player", "PlayerB", "PlayerC", "Line")}, True)
    save("Title", {"Box": POOLS["Box"], "Ball": POOLS["Ball"]})
    save("Carrier", {"Box": {"Steel": 5, "Gold": 6}, "Ball": {"Orange": 2, "White": 2},
                     "TitleLight": {"": 12}, "Fighter": {"White": 4}})
    areas = {
        "Stage01_Sea": ("Bomber", "Ship"),
        "Stage02_Canyon": ("Pillar", "Overhang", "Drone", "Heli", "Ace"),
        "Stage03_City": ("Ace",),
        "Stage04_Cloud": ("Drone",),
        "Stage05_Industry": ("Heli",),
        "Stage06_Tunnel": ("Drone",),
        "Stage07_Final": ("Bomber", "Ace", "Boss", "Drone")
    }
    for area, shapes in areas.items():
        groups = {k: POOLS[k] for k in ("Box", "Ball", "Fighter", *shapes)}
        if area == "Stage02_Canyon":
            model = Model()
            Canyon.build(model)
            model.write(root, "Landscape2_White", ((0, 0, 0), (1000, 1000, 1000)))
            groups["Landscape"] = dict(White=1)
            save(area, groups, stage=2)
            continue
        if area == "Stage06_Tunnel":
            for index, name in enumerate(CoastalBase.NAMES):
                model = Model()
                CoastalBase.section(model, index)
                model.write(root, name + "_White", ((0, 0, 0), (1000, 1000, 1000)))
                groups[name] = dict(White=1)
            for name, side in (("RockLeft", -1), ("RockRight", 1)):
                model = Model()
                CoastalBase.rock_door(model, side)
                model.write(root, name + "_White", ((0, 0, 0), (1000, 1000, 1000)))
                groups[name] = dict(White=1)
        save(area, groups)

    areas = ("Stage08_Fleet", "Stage09_Phantom", "Stage10_Stratosphere",
             "Stage11_Desert", "Stage12_Fortress", "Stage13_Dam",
             "Stage14_Thunder", "Stage15_Aurora", "Stage16_Volcano",
             "Stage17_Alpine", "Stage18_Foundry", "Stage19_Glacier",
             "Stage20_Defense", "Stage21_Spire")
    for stage, area in enumerate(areas, 8):
        model = Model()
        Expedition.build(model, stage)
        model.write(root, f"Landscape{stage}_White", ((0, 0, 0), (1000, 1000, 1000)))
        groups = {k: POOLS[k] for k in ("Box", "Ball", "Fighter", "Bomber", "Ship", "Boss", "Drone", "Ace", "Heli")}
        groups["Landscape"] = dict(White=1)
        save(area, groups, stage=stage)


def shadow_mask(png):
    # 960×540 基準の432×144のロゴを倍密度で投影。四辺に4σの余白を確保する。
    if not shutil.which("ffmpeg"):
        raise RuntimeError("影の生成には gblur 対応の FFmpeg が必要です")
    filters = ("scale=864:288:flags=area,format=gbrap,lutrgb=r=0:g=0:b=0,"
               "pad=960:384:48:48:color=black@0,gblur=sigma=12:steps=4:planes=8,format=rgba")
    mask = subprocess.check_output(["ffmpeg", "-nostdin", "-v", "error", "-i", str(png),
                                    "-vf", filters, "-frames:v", "1", "-c:v", "png", "-f", "image2pipe", "pipe:1"])
    if not mask.startswith(b"\x89PNG\r\n\x1a\n") or mask[25] != 6 or struct.unpack_from(">II", mask, 16) != (960, 384):
        raise ValueError("影のアルファマスクが不正です")
    return mask


def logo_edge():
    # 同じ輪郭を右4px・下5pxへ連続して押し出す。全断面を一つのモデル・材質にまとめる。
    model = Model()
    for i in range(9):
        t = i / 8
        model.face("TitleLogoEdge", *((x + 4*t, y - 5*t, -t) for x, y in
                                    ((0, 0), (432, 0), (432, 144), (0, 144))))
        model.uv[-4:] = [(0, 1), (1, 1), (1, 0), (0, 0)]
    return model


GRAPH_LAYERS = ("anisotropyRotationDegrees=0\ncoatNormalScale=1\nsheenR=1\nsheenG=1\n"
                "sheenB=1\nsheenRoughness=0.5\n")


def logo_layer(root, name, model, texture, rgb, opacity=1, colored=False):
    # 法線に依存する拡散色を抑え、空やカメラが動いても色を保つ。
    mode = "translucent" if opacity < 1 else "masked"
    mat = next(iter(model.faces))
    r, g, b = rgb
    graph = face_graph() if colored else ""
    put(root / f"Materials/{mat}.cuemat",
        f"version={7 if graph else 5}\nassetId={asset_id('mat/' + mat)}\ntype=Material\n"
        f"baseColor=0,0,0,{opacity}\nmetallic=0\nroughness=1\nalphaMode={mode}\nalphaCutoff=0.48\n"
        f"emissiveR={r}\nemissiveG={g}\nemissiveB={b}\nnormalScale=1\nocclusionStrength=1\n"
        "anisotropy=0\nclearCoat=0\ncoatRoughness=0.1\nsheen=0\n"
        f"baseColorTexture={texture}\n" + (f"emissiveTexture={texture}\n" + GRAPH_LAYERS if colored else "") + graph)
    model.write(root, name)


def logo_plate(mat):
    model = box(mat)
    model.uv = [((x+1)*.5, (1-y)*.5) for x, y, _ in model.points]
    return model


def engine_lights(root):
    # 常駐シーンに噴射口ごとの発光板と陽炎を確保し、空域をまたいでも同じ実体を動かす。
    effect = asset_id("effect/JetHeat")
    emitter = """name=JetHeat
count=1
lifetime=0.23
speed=0
size=1.1
color=0,0,0,0.68
startDelay=0
emissionDuration=0.23
emissionRate=0
loop=true
blend=additive
renderMode=sprite
drag=0
noise=0
attractor=0
node=1,0,emitter,1,1,1,1,0
transform=0,0,0,0,0,0,1,1,1
light=1,4,45
particles=0,0,1,0,1,4,1,0,0,0,0,1,1,1
modules=-
simulation=0,0,0.5
atlas=1,1,0,1
events=0,0,1
shape=0.3,2,0,4,1
surface=0,0.24,0
budget=0,0,0,0,0"""
    put(root / "Effects/JetHeat.cuefx",
        f"formatVersion=7\nassetId={effect}\ntype=Effect\nemitterCount=1\n"
        + "".join(f"emitter.0.{line}\n" for line in emitter.splitlines()))
    path = root / "Scenes/Main.cuescene"
    text = path.read_text(encoding="utf-8")
    for prefix, count, component in (
            ("JetLight_", 12, "mesh.assetId=" + asset_id("mesh/TitleLight")),
            ("JetHeat_White_", 2, f"effect.assetId={effect}\neffect.playOnStart=true")):
        for i in range(count):
            label = prefix + str(i)
            if f"\nname={label}\n" not in text:
                text += (f"\n[object {asset_id('object/' + label)}]\nname={label}\nactive=true\n"
                         "transform.position=0,0,4000\ntransform.rotation=0,0,0,1\ntransform.scale=1,1,1\n"
                         f"{component}\n")
    put(path, text)


def title_lights(root):
    scene_path = root / "Scenes/Title.cuescene"
    text = scene_path.read_text(encoding="utf-8")
    # 発光板とは別の加算 Sprite に背景の屈折差分だけを描かせる。
    refraction = asset_id("effect/TitleRefraction")
    emitter = """name=Pressure
count=1
lifetime=0.52
speed=0
size=1
color=0,0,0,0.92
startDelay=0
emissionDuration=0
emissionRate=0
loop=false
blend=additive
renderMode=sprite
drag=0
noise=0
attractor=0
node=1,0,emitter,1,1,1,1,0
transform=0,0,0,0,0,0,1,1,1
light=1,4,45
particles=0,0,1,0,1,4,1,0,0,0,0,1,1,1
modules=-
simulation=0,0,0.5
atlas=1,1,0,1
events=0,0,1
shape=0.3,2,0,4,1
surface=0,0.86,0
budget=0,0,0,0,0"""
    put(root / "Effects/TitleRefraction.cuefx",
        f"formatVersion=7\nassetId={refraction}\ntype=Effect\nemitterCount=1\n"
        + "".join(f"emitter.0.{line}\n" for line in emitter.splitlines()))
    if "\nname=TitleRefraction\n" not in text:
        text += (f"\n[object {asset_id('object/TitleRefraction')}]\nname=TitleRefraction\nactive=true\n"
                 "transform.position=0,0,4000\ntransform.rotation=0,0,0,1\ntransform.scale=1,1,1\n"
                 f"effect.assetId={refraction}\neffect.playOnStart=false\n")
    for name, count in (("Light", 12), ("Wave", 2)):
        mat = "Title" + name
        put(root / f"Materials/{mat}.cuemat",
            f"version=7\nassetId={asset_id('mat/' + mat)}\ntype=Material\n"
            "baseColor=0,0,0,1\nmetallic=0\nroughness=1\nalphaMode=translucent\nalphaCutoff=0.5\n"
            "emissiveR=0\nemissiveG=0\nemissiveB=0\nnormalScale=1\nocclusionStrength=1\n"
            "anisotropy=0\nclearCoat=0\ncoatRoughness=0.1\nsheen=0\n" + GRAPH_LAYERS + light_graph(name == "Wave"))
        logo_plate(mat).write(root, mat)
        for i in range(count):
            label = f"{mat}_{i}"
            if f"\nname={label}\n" not in text:
                text += (f"\n[object {asset_id('object/' + label)}]\nname={label}\nactive=true\n"
                         "transform.position=0,0,4000\ntransform.rotation=0,0,0,1\ntransform.scale=1,1,1\n"
                         f"mesh.assetId={asset_id('mesh/' + mat)}\n")
    put(scene_path, text)


def landing_gear(root):
    # ツバメの機体中心を共通原点とする。ローカル -Z が機首、床面は -2.46 m。
    model = Model()
    material(root, "WheelRubber", (.008, .011, .017, 0))
    material(root, "Strut", (.52, .57, .62, .05), factors=(.63, .32))

    material(root, "Chock", (.79, .38, .014, .03))

    def axle(x, y, z, profile, vertical=False, rake=0):
        prev = None
        for t, radius, mat in profile:
            ring = []
            for i in range(24):
                a = i * math.pi / 12
                u, v = radius * math.cos(a), radius * math.sin(a)
                ring.append((x+v, y+t, z+u+t*rake) if vertical else (x+t, y+u, z+v))
            if prev:
                join_rings(model, prev, ring, mat)
            else:
                model.face(mat, *reversed(ring))
            prev = ring
        model.face(mat, *ring)

    for x, z in ((0, -3.24), (-.86, 1.42), (.86, 1.42)):
        front = x == 0
        radius = .235 if front else .322
        y = -2.46 + radius
        axle(x, y, z, [(0, .062, "Steel"), (.29, .062, "Strut"), (.30, .082, "Steel"),
                        (.42, .082, "Strut"), (.43, .045, "Steel"), (.63, .045, "White"),
                        (.64, .079, "Steel"), (1.47, .079, "Strut")], True)
        axle(x, y, z, [(-.19, .055, "Steel"), (.19, .055, "Strut")])
        # 斜めの支えと緩衝器のカラー
        axle(x, y+.33, z, [(0, .029, "Steel"), (.32, .029, "Strut"), (.33, .043, "Steel"),
                            (1.05, .043, "Strut")], True, .58 if front else -.54)
        for height in (.31, .4, .65, .78):
            axle(x, y+height, z, [(0, .095, "Steel"), (.035, .095, "Steel")], True)
        if front:
            axle(x, y+.71, z, [(-.25, .04, "Steel"), (.25, .04, "Steel")])
            for side in (-.21, .21):
                axle(x+side, y+.71, z, [(-.052, .087, "Steel"), (.052, .087, "Strut")])
        for offset in ((-.135, .135) if front else (0,)):
            h = .078 if front else .124
            axle(x+offset, y, z, [
                (-h*1.08, radius*.41, "Strut"), (-h, radius*.51, "Steel"),
                (-h, radius*.86, "WheelRubber"), (-h*.72, radius, "WheelRubber"),
                (h*.72, radius, "WheelRubber"), (h, radius*.86, "WheelRubber"),
                (h, radius*.51, "WheelRubber"), (h*1.08, radius*.41, "Steel"),
                (h*1.08, radius*.21, "Strut"), (h*1.15, radius*.2, "Steel")])
            for i in range(8):
                theta = math.pi*i/4
                axle(x+offset, y+.32*radius*math.cos(theta), z+.32*radius*math.sin(theta),
                     [(-1.13*h, .011, "WheelRubber"), (1.13*h, .011, "WheelRubber")])
        for side in (-1, 1):
            chock = box("Chock")
            width = .28 if front else .19
            for i in range(0, len(chock.points), 4):
                model.face("Chock", *((x+u*width, -2.40+v*.06, z+side*(radius+.03)+w*(.084-.025*v))
                                     for u,v,w in chock.points[i:i+4]))
    frame = ((0, 0, 0), (8, 6, 12))
    model.write(root, "Gear_White", frame)
    del model.faces["Chock"]
    model.write(root, "Rolling_White", frame)


def add_prop(root, art, bay, name, pose):
    # 素材版だけに制作モデルを結合する
    prop = import_glb(root, art / "Prepared", name)
    (px, py, pz), scale, yaw = pose(*prop.bounds())
    c, s = math.cos(yaw), math.sin(yaw)
    base = len(bay.points)
    for x, y, z in prop.points:
        bay.points.append((px+scale*(c*x+s*z), py+scale*y, pz+scale*(c*z-s*x)))
    bay.normals.extend((c*x+s*z, y, c*z-s*x) for x, y, z in prop.normals)
    bay.uv.extend(prop.uv)
    for mat, indices in prop.faces.items():
        bay.faces[mat] = [base+i for i in indices]


def hangar(root, art):
    path = root / "Scenes/Carrier.cuescene"
    scene_text = path.read_text(encoding="utf-8")
    landing_gear(root)
    bay = Model()
    build_bay(bay)
    source = art or PROJECT.parent / "AfterglowVectorAssets/Art"
    has_tug = (root / "Materials/LocalPlayer0.cuemat").is_file() and (source / "Prepared/Tug.glb").is_file()
    if has_tug:
        add_prop(root, source, bay, "Tug", tug_pose)
    deck = root / "Textures/BayDeck.png"
    tid = asset_id("texture/BayDeck")
    put(deck, deck_finish(has_tug))
    put(deck.with_suffix(".png.cuemeta"), f"version=1\nassetId={tid}\ntype=Texture\ncolorSpace=sRGB\n")
    for mat, rgba in PALETTE.items():
        material(root, "Bay"+mat, rgba, texture=tid if mat == "Deck" else None, factors=(.19, .47))
    # Hangar.h と共通の固定フレーム。甲板の高さをゼロに保つ。
    bay.write(root, "Hangar_White", ((0, 0, -8), (64, 64, 64)))
    models = ["Gear_White", "Hangar_White", "Rolling_White"]
    for section in ("Gate", "LaunchBay", "Tug"):
        part = Model()
        if section == "Tug" and has_tug:
            add_prop(root, source, part, "Tug", tug_pose)
        else:
            build_bay(part, section)
        part.write(root, section+"_White", ((0, 0, -8), (64, 64, 64)))
        models.append(section+"_White")
    for section in ("FlightDeck", "Lift"):
        part = Model()
        build_bay(part, section)
        if section == "FlightDeck":
            if (root / "Materials/LocalPlayer0.cuemat").is_file() and (source / "Prepared/Island.glb").is_file():
                add_prop(root, source, part, "Island", island_pose)
            else:
                build_bay(part, "Island")
        part.write(root, section+"_White", ((0, 0, 0), (128, 128, 128)))
        models.append(section+"_White")
    for name in models:
        label = name + "_0"
        if f"\nname={label}\n" not in scene_text:
            scene_text += (f"\n[object {asset_id('object/' + label)}]\nname={label}\nactive=true\n"
                           "transform.position=0,0,4000\ntransform.rotation=0,0,0,1\ntransform.scale=1,1,1\n"
                           f"mesh.assetId={asset_id('mesh/' + name)}\n")
    put(path, scene_text)


def title_logo(root, art=None):
    scene(root)
    hangar(root, art)
    title_lights(root)
    engine_lights(root)
    # 原画をそのまま格納する。素材を持たない単体ビルドは線画のロゴに戻せる。
    png = (art or PROJECT.parent / "AfterglowVectorAssets" / "Art") / "HUD/AfterglowVectorLogo.png"
    if not png.is_file():
        return
    data = png.read_bytes()
    if (not data.startswith(b"\x89PNG\r\n\x1a\n") or len(data) < 33
            or data[25] != 6 or struct.unpack_from(">II", data, 16) != (2172, 724)):
        raise ValueError(f"ロゴの RGBA 原画を確認してください。Git LFS の取得が必要です: {png}")
    scene_path = root / "Scenes/Title.cuescene"
    text = scene_path.read_text(encoding="utf-8")
    shadow = shadow_mask(png)
    texture = asset_id("texture/TitleLogo")
    mask = asset_id("texture/TitleLogoShadow")
    for label, payload, tid in (("TitleLogo", data, texture), ("TitleLogoShadow", shadow, mask)):
        put(root / f"Textures/{label}.png", payload)
        put(root / f"Textures/{label}.png.cuemeta",
            f"version=1\nassetId={tid}\ntype=Texture\ncolorSpace=sRGB\n")

    logo_layer(root, "Logo_White", logo_plate("TitleLogo"), texture, (1, 1, 1), colored=True)
    logo_layer(root, "Logo_Steel", logo_edge(), texture, (.00243, .01681, .05781))
    logo_layer(root, "Logo_Dark", logo_plate("TitleLogoShadow"), mask, (.00212, .01096, .03560), .45)
    for name in ("Logo_White", "Logo_Steel", "Logo_Dark"):
        if f"\nname={name}_0\n" not in text:
            text += (f"\n[object {asset_id('object/' + name + '_0')}]\nname={name}_0\nactive=true\n"
                     "transform.position=0,0,4000\ntransform.rotation=0,0,0,1\ntransform.scale=1,1,1\n"
                     f"mesh.assetId={asset_id('mesh/' + name)}\n")
    put(scene_path, text)


def generate(root, art=None):
    # 素材リポジトリでは、他のPCでも同じ追加機体を取り込む。
    prepared = art / "Prepared" if art else None
    if prepared and not prepared.is_dir():
        prepared = PROJECT / "Intermediate" / "Tripo" / "Prepared"
    for name, value in COLORS.items():
        material(root, name, value)
    for shape, tints in POOLS.items():
        for tint in tints:
            name = shape + "_" + tint
            if shape == "Line":
                mat = "Lit" + tint
                material(root, mat, (*COLORS[tint][:3], 1.35))
                mesh = box(mat)
            elif shape in ("Ball", "Box"):
                mesh = ball(tint) if shape == "Ball" else box(tint)
            elif shape in ADDITIONAL:
                if prepared and (prepared / (shape + ".glb")).is_file():
                    mesh = import_glb(root, prepared, shape)
                else:
                    mesh = additional_model(shape)
            elif art:
                mesh = import_glb(root, art, shape)
            elif shape in ("Player", "Fighter"):
                mesh = fighter(shape == "Fighter")
            else:
                mesh = canyon(shape)
            mesh.write(root, name)
    skybox(root, art)
    title_logo(root, art)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--hangar-only", action="store_true", help="格納庫と分割シーンの登録を更新する")
    modes.add_argument("--logo-only", action="store_true", help="既存のシーンにタイトル画像を登録する")
    modes.add_argument("--sky-only", action="store_true", help="既存のモデルを変更せず空を変換する")
    parser.add_argument("--output", type=Path)
    parser.add_argument("--art", type=Path, help="素材リポジトリの Art を新規のローカル用出力に適用する")
    args = parser.parse_args()
    out = (args.output or (LOCAL if args.art else PUBLIC)).resolve()
    if args.art and out.is_relative_to(PROJECT) and out != LOCAL:
        parser.error("非公開の素材は公開用ディレクトリとは別の場所へ出力してください")
    if args.hangar_only:
        title_logo(out, args.art)
    elif args.logo_only:
        title_logo(out, args.art)
    elif args.sky_only:
        skybox(out, args.art)
    else:
        generate(out, args.art)
