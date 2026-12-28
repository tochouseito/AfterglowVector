"""DDS の形式、DirectX の面順、隣り合う12辺の向きと連続性を検査する。"""
from pathlib import Path
import struct
import sys


def check(path):
    data = path.read_bytes()
    size = 2048
    if (len(data) != 148 + 6 * size * size * 4 or data[:4] != b"DDS "
            or struct.unpack_from("<2I", data, 12) != (size, size)
            or data[84:88] != b"DX10" or struct.unpack_from("<5I", data, 128) != (29, 3, 4, 1, 0)):
        raise ValueError(f"DDS の形式が不正です: {path}")

    def edge(name):
        face = "RLUDFB".index(name[0])
        for i in range(size):
            x, y = {"l": (0, i), "r": (size-1, i), "t": (i, 0), "b": (i, size-1)}[name[1]]
            offset = 148 + 4 * ((face * size + y) * size + x)
            yield data[offset:offset+3]

    # それぞれの辺の始点が逆の場合は比較順を反転する
    pairs = [("Rl", "Fr", False), ("Rr", "Bl", False), ("Rt", "Ur", True), ("Rb", "Dr", False),
             ("Ll", "Br", False), ("Lr", "Fl", False), ("Lt", "Ul", False), ("Lb", "Dl", True),
             ("Ut", "Bt", True), ("Ub", "Ft", False), ("Dt", "Fb", False), ("Db", "Bb", True)]
    for a, b, flip in pairs:
        second = list(edge(b))
        if flip:
            second.reverse()
        diff = sum(abs(x-y) for p, q in zip(edge(a), second) for x, y in zip(p, q)) / (3 * size)
        print(f"{a} - {b}: {diff:.3f}")
        if diff > 3:
            raise ValueError(f"面の向きと境界を確認してください: {a} - {b}")
    # -Z 正面の上部は青い空。単色、チャンネル違い、旧夕景を検出する
    index = 148 + 4 * (5 * size * size + size * size // 4)
    row = data[index:index + size * 4]
    if sum(row[2::4]) <= sum(row[0::4]) + 25 * size or len(set(row[0::4])) < 10:
        raise ValueError("正面の青空を確認してください")


if __name__ == "__main__":
    default = Path(__file__).resolve().parents[1] / "Assets/Content/Textures/Afterglow.dds"
    check(Path(sys.argv[1]) if len(sys.argv) > 1 else default)
