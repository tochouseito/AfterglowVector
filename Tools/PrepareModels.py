"""Tripo の大きな GLB をゲーム用に軽量化する。Blender 5.3 同梱の meshoptimizer を実行時だけ使用。

python -B Tools/PrepareModels.py PlayerB Boss
python -B Tools/PrepareModels.py --downloads
入力 Intermediate/Tripo/Raw/<shape>.glb または Downloads/Afterglow_<shape>.glb
出力 Intermediate/Tripo/Prepared/<shape>.glb
"""
import argparse
import ctypes as ct
import json
import math
from pathlib import Path
import struct

from GenerateAssets import PROJECT, put


ROOT = PROJECT / "Intermediate" / "Tripo"
# 三角形数の目標と、機首を -Z に合わせる Y 軸回転（度）
TARGET = {
    "PlayerB": (42000, 0), "PlayerC": (42000, 180), "Boss": (42000, 0),
    "Bomber": (18000, 180), "Ace": (16000, 180), "Drone": (9000, -77),
    "Heli": (19000, 180), "Ship": (18000, 180), "Tug": (12000, 0), "Island": (24000, 0)
}


def simplify(lib, data, position, uv, indices, count, n, budget):
    # UV のずれも簡略化の誤差に含める。頂点の縫い目を保持する
    size, ptr, flt = ct.c_size_t, ct.c_void_p, ct.c_float
    fn = lib.meshopt_simplifyWithAttributes
    fn.restype = size
    fn.argtypes = [ptr, ptr, size, ptr, size, size, ptr, size, ptr, size, ptr, size, flt, ct.c_uint, ptr]
    dest = (ct.c_uint*n)()
    base = ct.addressof(ct.c_ubyte.from_buffer(data))
    weights = (flt*2)(.1, .1)
    limit = min(n, budget * 3)
    used = fn(dest, base+indices, n, base+position, count, 12, base+uv, 8, weights, 2, None, limit, 1, 0, None)
    if used > limit * 1.25:
        # 分断の多いモデルだけ微細な独立パーツを除き、UV 境界の縮約も許す
        flags = (1 << 3) | (1 << 5)
        used = fn(dest, dest, used, base+position, count, 12, base+uv, 8, weights, 2, None, limit, 1, flags, None)
    if not (0 < used <= n and used % 3 == 0):
        raise ValueError("無効なインデックス数")
    return dest[:used]


def prepare(shape, lib, downloads=False):
    budget, yaw = TARGET[shape]
    if downloads:
        source = Path.home() / "Downloads" / ("Afterglow_" + shape + ".glb")
    else:
        source = ROOT / "Raw" / (shape + ".glb")
    data = bytearray(source.read_bytes())
    magic, version, length, size, typ = struct.unpack_from("<4sIII4s", data)
    if (magic, version, length, typ) != (b"glTF", 2, len(data), b"JSON"):
        raise ValueError("GLB 2.0 形式を確認してください")
    doc = json.loads(data[20:20+size])
    start = 28+size
    views = doc["bufferViews"]
    if len(doc["meshes"]) != 1 or len(doc["meshes"][0]["primitives"]) != 1:
        raise ValueError("単一プリミティブの書き出しのみ対応")
    p = doc["meshes"][0]["primitives"][0]

    def read(index, kind, component, stride):
        a = doc["accessors"][index]
        view = views[a["bufferView"]]
        offset = start + view.get("byteOffset", 0) + a.get("byteOffset", 0)
        if (a["type"] != kind or a["componentType"] != component or view.get("byteStride", stride) != stride
                or offset < start or offset % 4 or a["count"] < 1 or offset+a["count"]*stride > length):
            raise ValueError("頂点バッファの範囲・形式が不正です")
        return offset, a["count"]

    attr = p["attributes"]
    pos, count = read(attr["POSITION"], "VEC3", 5126, 12)
    norm, nc = read(attr["NORMAL"], "VEC3", 5126, 12)
    uv, uc = read(attr["TEXCOORD_0"], "VEC2", 5126, 8)
    idx, n = read(p["indices"], "SCALAR", 5125, 4)
    if nc != count or uc != count or n % 3 or max(memoryview(data)[idx:idx+n*4].cast("I")) >= count:
        raise ValueError("頂点数またはインデックスが不正です")
    faces = simplify(lib, data, pos, uv, idx, count, n, budget)
    order = dict.fromkeys(faces)
    remap = {v: i for i, v in enumerate(order)}
    payload = bytearray()
    doc["bufferViews"], doc["accessors"] = [], []

    def add(raw):
        i = len(doc["bufferViews"])
        doc["bufferViews"].append({"buffer": 0, "byteOffset": len(payload), "byteLength": len(raw)})
        payload.extend(raw)
        payload.extend(bytes(-len(payload) % 4))
        return i

    for image in doc["images"]:
        view = views[image["bufferView"]]
        offset = start + view.get("byteOffset", 0)
        image["bufferView"] = add(data[offset:offset+view["byteLength"]])

    def attribute(raw, kind, component, num, bounds=None):
        desc = {"bufferView": add(raw), "type": kind, "componentType": component, "count": num}
        if bounds:
            desc.update(bounds)
        doc["accessors"].append(desc)
        return len(doc["accessors"])-1

    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))

    def vector(offset, vertex):
        x, y, z = struct.unpack_from("<3f", data, offset + vertex*12)
        return (c*x + s*z, y, -s*x + c*z)

    points = [vector(pos, v) for v in order]
    bounds = {key: [fn(axis) for axis in zip(*points)] for key, fn in (("min", min), ("max", max))}
    p["attributes"] = {
        "POSITION": attribute(b"".join(struct.pack("<3f", *v) for v in points), "VEC3", 5126, len(order), bounds),
        "NORMAL": attribute(b"".join(struct.pack("<3f", *vector(norm, v)) for v in order), "VEC3", 5126, len(order)),
        "TEXCOORD_0": attribute(b"".join(data[uv+v*8:uv+v*8+8] for v in order), "VEC2", 5126, len(order)),
    }
    p["indices"] = attribute(struct.pack("<%dI" % len(faces), *(remap[i] for i in faces)), "SCALAR", 5125, len(faces))
    doc["buffers"] = [{"byteLength": len(payload)}]
    header = json.dumps(doc, separators=(",", ":")).encode()
    header += b" " * (-len(header) % 4)
    dst = struct.pack("<4sIII4s", magic, version, 28+len(header)+len(payload), len(header), typ)
    dst += header + struct.pack("<I4s", len(payload), b"BIN\0")
    put(ROOT / "Prepared" / (shape + ".glb"), dst+payload)
    print(f"{shape}: {n//3} -> {len(faces)//3} triangles, {len(order)} vertices", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--downloads", action="store_true",
                        help="Downloads/Afterglow_<shape>.glb を直接読み込む。原本は変更しない")
    parser.add_argument("--library", type=Path,
                        default=Path("C:/Program Files/Blender Foundation/Blender 5.3/blender.shared/meshoptimizer.dll"))
    parser.add_argument("shapes", nargs="*")
    args = parser.parse_args()
    if any(name not in TARGET for name in args.shapes):
        parser.error("対応するモデル名は " + ", ".join(TARGET))
    library = ct.CDLL(str(args.library.resolve(strict=True)))
    for item in args.shapes or TARGET:
        prepare(item, library, args.downloads)

