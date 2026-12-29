"""CueEngine Preview 63 の Material Graph でタイトルの表面、光芒、波面を構築する。"""

# MaterialProgram.h の保存番号。Graph の各入力は必ず先行ノードを参照する。
OPS = {"constant": 0, "texture": 1, "uv": 2, "add": 6, "sub": 7, "mul": 8, "lerp": 9,
       "sat": 10, "inverse": 12, "abs": 13, "channel": 16, "parameter": 18, "smooth": 21, "power": 22}
EMPTY = 0xffffffff


class Graph:
    def __init__(self):
        self.nodes = []
        self.level = []
        self.rows = {}

    def node(self, op, *inputs, slot=0, name="", value=(0,)):
        # Editor で開いたときの配置は依存の深さごとに列を分ける。
        column = max((self.level[i] for i in inputs), default=-1) + 1
        row = self.rows.get(column, 0)
        self.rows[column] = row + 1
        self.level.append(column)
        self.nodes.append([OPS[op], len(value), slot, name, *inputs, *([EMPTY] * (3 - len(inputs))),
                           *value, *([0] * (4 - len(value))), .5 + column * 14, .5 + row * 6])
        return len(self.nodes) - 1

    def encode(self, emission, opacity=None):
        if len(self.nodes) > 32:
            raise ValueError("Material Graph の命令上限を超えています")
        fields = [EMPTY, EMPTY, EMPTY, emission, len(self.nodes)]
        for node in self.nodes:
            fields.extend(node)
        fields.extend([0, 0])  # 関数と既定値の上書きはなし
        if opacity is not None:
            fields.extend(["opacity", opacity])
        return "graph=" + ",".join(map(str, fields)) + "\n"


def face_graph():
    graph = Graph()
    n = graph.node
    # 無彩色の文字と濃紺の縁には色差がほぼない。橙とシアンを逆方向の色差で分離する。
    tex = n("texture")
    r = n("channel", tex)
    b = n("channel", tex, slot=2)
    orange = n("sat", n("sub", r, b))
    cyan = n("sat", n("sub", b, r))
    uv = n("uv")
    x, y = n("channel", uv), n("channel", uv, slot=1)
    width = n("constant", value=(.078,))
    diagonal = n("add", x, n("mul", y, width))
    # 負の下端でピークを抑え、反射の中心にも濃紺の輪郭を残す。
    start = n("constant", value=(-.068,))

    def band(coord, param):
        center = n("parameter", name=param, value=(-1,))
        return n("smooth", start, width, n("abs", n("sub", coord, center)))

    # マスク前に輪郭を切り抜くため、反射やフラッシュが透過部分へはみ出さない。
    gloss = band(diagonal, "SweepPosition")
    metal = n("lerp", n("constant", value=(.69, .94, 1.3, 1)), tex, gloss)
    trail = n("mul", orange, n("inverse", band(x, "TrailProgress")))
    pulse = n("mul", cyan, n("parameter", name="Pulse", value=(0, 0, 0, 0)))
    emission = n("add", n("add", metal, trail), n("add", pulse, n("parameter", name="Flash")))
    return graph.encode(emission)


def light_graph(wave):
    graph = Graph()
    n = graph.node
    uv = n("sub", n("uv"), n("constant", value=(.5,)))
    xx = n("mul", uv, uv)
    radius2 = n("add", n("channel", xx), n("channel", xx, slot=1))
    if wave:
        # 波面の白い峰から内側へ淡い水色が残る。半径の二乗で計算して平方根を省く。
        inside = n("smooth", n("constant", value=(.148,)), n("constant", value=(.228,)), radius2)
        outside = n("smooth", n("constant", value=(.228,)), n("constant", value=(.238,)), radius2)
        crest = n("power", inside, n("constant", value=(6,)))
        falloff = n("mul", n("add", n("mul", inside, n("constant", value=(.26,))), crest),
                    n("inverse", outside))
        color = n("lerp", n("constant", value=(.03, .62, 1, 1)),
                  n("constant", value=(1.45, 1.7, 2, 1)), crest)
    else:
        radius = n("mul", radius2, n("constant", value=(4,)))
        falloff = n("power", n("sat", n("inverse", radius)), n("constant", value=(4,)))
        color = n("parameter", name="LightColor", value=(1, 1, 1, 1))
    return graph.encode(color, n("mul", falloff, n("parameter", name="Strength")))
