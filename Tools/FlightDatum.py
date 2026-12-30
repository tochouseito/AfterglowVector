"""エンジンと同じ飛行基準高から地形の原点を決める。"""
from pathlib import Path
import re

SOURCE = Path(__file__).resolve().parents[1] / "Assets/Source/Native/GameTypes.h"
HEIGHT = float(re.search(r"k_railHeight\s*=\s*([0-9.]+)f;", SOURCE.read_text(encoding="utf8"))[1])
