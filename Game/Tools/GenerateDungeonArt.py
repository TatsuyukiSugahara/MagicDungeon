#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
ダンジョンの床・壁・天井(V3a)・宝箱・扉・階段(V3b)・松明・がれきを生成する(見た目の改装設計 §11・§11.9)。

  uv run --with pillow python Game/Tools/GenerateDungeonArt.py
  uv run --with pillow python Game/Tools/GenerateDungeonArt.py --check
  uv run --with pillow python Game/Tools/GenerateDungeonArt.py --out Game/Tools/_tmp_art

入力: DungeonArt/Source/ の PNG と Assets/MagicDungeon/Dungeons/ 直下の JSON。
出力: RGB のアルベド・法線・metallic/roughness PNG、箱・宝箱・階段・松明・がれき OBJ、炎の particle。
松明は torch.png(256×256)が必要。粗さマップは出力しない。
がれきは rubble.png(256×256、2×2 区画の石の面)が必要。粗さマップも出力する。
既定の出力先は Game/Assets/MagicDungeon/Art/。--out は実行時の作業場所からのパス。
OBJ・particle は UTF-8・BOM なし・LF。乱数を使わず、順序と丸めを固定して生成する。
particle の小数は小数点以下 4 桁に丸める。
--check は書き出さず、PNG の画素・OBJ の数値条件・テキストの文字列と、宝箱の metallic が金具の判定と合うかを確かめる。
宝箱は chest_body_front.png・chest_body_side.png・chest_lid_top.png・
chest_lid_front.png・chest_inside.png(各512×512)が必要。
宝箱の OBJ はメートルの実寸(scale=1)。本体は 1.0×0.5×0.7 m、
ふたは後ろの蝶番を原点とする高さ 0.25 m の半楕円アーチ(縁 0.07 m + アーチ 0.18 m)。
宝箱は素材の金色から metallic/roughness マップも出力する(§11.10)。
扉は door.png(256×640)、階段は stairs.png(512×512)が必要。扉・階段は粗さマップを出力しない。
階段の形とアトラスは DungeonStairs.py が作る(stairs.png の段・縁石と wall_0.png の石を貼り、明暗を焼き込む)。
生成物は TEXTURES / MESHES / CHEST_MESHES / CHEST_MR / TORCH_MESH / RUBBLE_MESHES / PARTICLES に列挙する。
合計49ファイル(既存39 + 宝箱5 + 扉2 + 階段3)。
依存は Pillow だけ(Windows では pip install pillow でも導入できる)。
"""
import argparse
import colorsys
import json
import math
from pathlib import Path
import sys

from PIL import Image

from DungeonStairs import stairs_model

HERE = Path(__file__).resolve().parent
SOURCE = HERE / "DungeonArt" / "Source"
DUNGEONS = HERE.parent / "Assets" / "MagicDungeon" / "Dungeons"
OUT = HERE.parent / "Assets" / "MagicDungeon" / "Art"
NORMAL_STRENGTH = 20.0   # 高さの傾きの倍率(大きいほど凹凸が強い。2026-12-11 ユーザー確認で 4.0 → 10.0 → 20.0)
GROOVE_RADIUS = 1.5      # 溝の芯のぼかし [px]
BEVEL_RADIUS = 5.0       # 溝の縁のなだらかさ [px](石の角が丸く盛り上がって見える)
BEVEL_WEIGHT = 0.5       # 高さのうち、なだらかな縁が占める割合
SURFACE_DETAIL = 0.6     # 石の面の細かい凹凸(明るい所を高くする)の強さ
STONE_ROUGHNESS_MIN = 0.65   # 石の面の粗さの下限(下げるほど角に小さなハイライトが出る。2026-12-11 ユーザー確認で 0.75 → 0.55 → 0.65)
STONE_ROUGHNESS_MAX = 0.80   # 石の面の粗さの上限(同じく 0.85 → 0.70 → 0.80)
CAVITY = 0.45            # 溝の陰: アルベドの溝(m)をこの割合だけ暗くする(09 §11.9。環境光の下でも凹凸が見える)

# 素材名・出力の基底名・必要な大きさ・壁の比の検証・粗さマップの有無。
TEXTURES = [
    ("floor_0.png", "md_floor_0", (512, 512), False, True),
    ("floor_1.png", "md_floor_1", (512, 512), False, True),
    ("floor_2.png", "md_floor_2", (512, 512), False, True),
    ("wall_0.png", "md_wall_0", (256, 640), True, True),
    ("wall_1.png", "md_wall_1", (256, 640), True, True),
    ("wall_2.png", "md_wall_2", (256, 640), True, True),
    ("wall_broken_0.png", "md_wall_broken_0", (256, 640), True, True),
    ("wall_broken_1.png", "md_wall_broken_1", (256, 640), True, True),
    ("ceiling.png", "md_ceiling", (256, 256), False, True),
    ("torch.png", "md_torch", (256, 256), False, False),
    ("rubble.png", "md_rubble", (256, 256), False, True),
    ("door.png", "md_door", (256, 640), True, False),
]
# ファイル名・側面で使う OBJ の v の下限(上限は 1)。
MESHES = [("md_box_uv.obj", 0.0), ("md_floor.obj", 0.9)]
# 宝箱の実寸と、アトラスの区画順(最後の空き区画にも内側を貼る)。
CHEST_SIZE = (1.0, 0.5, 0.7)
LID_SEGMENTS = 10
CHEST_SOURCES = ["chest_body_front.png", "chest_body_side.png", "chest_lid_top.png",
                 "chest_lid_front.png", "chest_inside.png"]
CHEST_MESHES = [("md_chest_body.obj", False), ("md_chest_lid.obj", True)]
CHEST_MR = "md_chest_mr.png"
CHEST_MR_BLUR = 1.0                          # 金具の判定のぼかし(標準偏差 [px])
CHEST_MR_EXTENT = math.ceil(3 * CHEST_MR_BLUR)   # ぼかしの広がり(blur と同じく 3σ で打ち切る)
# 松明のモデル名・面ごとに分離した頂点数と、炎のパーティクル名。
TORCH_MESH = ("md_torch.obj", 48)
# がれきのモデル名・種類名・石の表(w, h, d, cx, cy, cz, yaw, tilt)。単位は m・度。
RUBBLE_MESHES = [
    ("md_rubble_0.obj", "石の山", [
        (0.20, 0.10, 0.16, -0.04, 0.050, 0.03, 15, 0),
        (0.16, 0.09, 0.14, 0.07, 0.045, -0.05, -25, 0),
        (0.14, 0.08, 0.12, 0.01, 0.125, 0.00, 40, 10),
        (0.08, 0.06, 0.07, -0.10, 0.030, -0.09, 30, 0),
        (0.07, 0.05, 0.06, 0.00, 0.195, 0.01, 5, 0),
    ]),
    ("md_rubble_1.obj", "崩れた石の塊", [
        (0.24, 0.13, 0.17, -0.02, 0.065, 0.03, 10, 0),
        (0.19, 0.11, 0.11, 0.02, 0.170, -0.03, -20, 12),
        (0.08, 0.06, 0.07, 0.10, 0.030, 0.10, 35, 0),
    ]),
    ("md_rubble_2.obj", "小石の散らばり", [
        (0.07, 0.04, 0.06, -0.10, 0.020, -0.08, 20, 0),
        (0.06, 0.03, 0.05, 0.05, 0.015, -0.11, -35, 0),
        (0.09, 0.05, 0.07, 0.00, 0.025, 0.02, 50, 0),
        (0.05, 0.03, 0.04, 0.11, 0.015, 0.05, 10, 0),
        (0.06, 0.04, 0.05, -0.09, 0.020, 0.09, -15, 0),
        (0.05, 0.03, 0.05, 0.08, 0.015, 0.12, 70, 0),
        (0.04, 0.03, 0.04, -0.12, 0.015, 0.02, 25, 0),
    ]),
]
RUBBLE_UV_INSET = 24   # がれきの UV を区画(128 px)の縁から離す量 [px]
DEFAULT_VERTEX_BOUNDS = ((-0.5, 0.5),) * 3
RUBBLE_VERTEX_BOUNDS = ((-0.175, 0.175), (0.0, 0.25), (-0.175, 0.175))
# 生成時と --check で共用する、(頂点・UV・法線・三角形)数・XYZ の範囲・任意の必須頂点。
OBJ_CONDITIONS = {name: ((24, 24, 6, 12), DEFAULT_VERTEX_BOUNDS) for name, _ in MESHES}
OBJ_CONDITIONS[TORCH_MESH[0]] = ((TORCH_MESH[1], TORCH_MESH[1],
                                  TORCH_MESH[1] // 4, TORCH_MESH[1] // 2), DEFAULT_VERTEX_BOUNDS)
OBJ_CONDITIONS.update({name: ((24 * len(stones), 24 * len(stones),
                               6 * len(stones), 12 * len(stones)), RUBBLE_VERTEX_BOUNDS)
                       for name, _, stones in RUBBLE_MESHES})
OBJ_CONDITIONS["md_chest_body.obj"] = ((24, 24, 6, 12), DEFAULT_VERTEX_BOUNDS)
OBJ_CONDITIONS["md_chest_lid.obj"] = (
    (4 * LID_SEGMENTS + 20,) * 3 + (4 * LID_SEGMENTS + 8,),
    ((-0.5, 0.5), (0.0, 0.5), (0.0, 1.0)),
    ((-0.5, 0.0, 0.0), (0.5, 0.0, 0.0)))
PARTICLES = ["md_torch_flame.particle"]
# 階段(壁のアーチの入口へ下りる段)。形とアトラスは DungeonStairs.py。階段のマスと、その奥の壁のマスを占める。
STAIRS_MESH = "md_stairs.obj"
STAIRS_VERTEX_BOUNDS = ((-1.0, 1.0), (-1.8, 5.0), (-3.0, 1.0))


def clamp(value):
    return max(0.0, min(1.0, value))


def byte(value):
    """0〜1 を 8 bit に四捨五入する(銀行丸めは使わない)。"""
    return int(math.floor(clamp(value) * 255.0 + 0.5))


def dungeon_dimensions(directory=DUNGEONS):
    """直下だけを読み、未指定の寸法は tileSize=2・wallHeight=5 とする。"""
    paths = sorted(directory.glob("*.dungeon.json"))
    if not paths:
        raise ValueError("ダンジョンがありません: %s" % directory)
    pairs = set()
    for path in paths:
        with path.open(encoding="utf-8-sig") as stream:
            data = json.load(stream)
        if not isinstance(data, dict):
            raise ValueError("ダンジョンのルートがオブジェクトではありません: %s" % path)
        values = (data.get("tileSize", 2.0), data.get("wallHeight", 5.0))
        if any(isinstance(v, bool) or not isinstance(v, (int, float))
               or not math.isfinite(v) or v <= 0 for v in values):
            raise ValueError("tileSize・wallHeight は有限の正数が必要です: %s" % path)
        pairs.add(values)
    if len(pairs) != 1:
        raise ValueError("tileSize・wallHeight が 1 組ではありません: %s" % sorted(pairs))
    return next(iter(pairs))


def blur(values, width, height, radius):
    """半径を標準偏差とする分離ガウスぼかし。3σで打ち切り、端画素を延長する。

    中間値を 8 bit に落とさず、固定順の浮動小数演算で計算する。
    """
    extent = math.ceil(3 * radius)
    weights = [math.exp(-(i * i) / (2 * radius * radius))
               for i in range(-extent, extent + 1)]
    total = sum(weights)
    weights = [w / total for w in weights]
    xs = [[max(0, min(width - 1, x + i)) for i in range(-extent, extent + 1)]
          for x in range(width)]
    ys = [[max(0, min(height - 1, y + i)) * width for i in range(-extent, extent + 1)]
          for y in range(height)]
    horizontal = [0.0] * len(values)
    result = [0.0] * len(values)
    for y in range(height):
        base = y * width
        for x in range(width):
            horizontal[base + x] = sum(values[base + j] * w for j, w in zip(xs[x], weights))
    for y in range(height):
        base = y * width
        for x in range(width):
            result[base + x] = sum(horizontal[j + x] * w for j, w in zip(ys[y], weights))
    return result


def surface_maps(albedo):
    """溝の陰を付けたアルベドと、画像の右を +x・下を +y とする法線と、R=0・G=粗さ・B=0 を作る。"""
    width, height = albedo.size
    # 素材の RGB を 0〜1 にし、Rec.709 の係数で輝度を求める。
    pixels = iter(albedo.tobytes())
    luminance = [(0.2126 * r + 0.7152 * g + 0.0722 * b) / 255.0
                 for r, g, b in zip(pixels, pixels, pixels)]
    local = blur(luminance, width, height, 8.0)
    grooves = [clamp((average - y) / 0.15) for average, y in zip(local, luminance)]
    # 高さ = 1 − 溝(細い芯 + なだらかな縁)+ 石の面の細かい凹凸(局所平均より明るい所を少し高く)
    core = blur(grooves, width, height, GROOVE_RADIUS)
    bevel = blur(grooves, width, height, BEVEL_RADIUS)
    heights = [1.0 - ((1.0 - BEVEL_WEIGHT) * c + BEVEL_WEIGHT * b) + SURFACE_DETAIL * (y - a)
               for c, b, y, a in zip(core, bevel, luminance, local)]
    normals, roughness = [], []
    for y in range(height):
        up, down = max(0, y - 1) * width, min(height - 1, y + 1) * width
        base = y * width
        for x in range(width):
            index = base + x
            # 中央差分。端の外側にも端画素があるとして計算する。
            dx = (heights[base + min(width - 1, x + 1)] - heights[base + max(0, x - 1)]) * 0.5
            dy = (heights[down + x] - heights[up + x]) * 0.5
            nx, ny = -NORMAL_STRENGTH * dx, -NORMAL_STRENGTH * dy
            length = math.sqrt(nx * nx + ny * ny + 1.0)
            normals.append((byte(nx / length * 0.5 + 0.5),
                            byte(ny / length * 0.5 + 0.5), byte(0.5 / length + 0.5)))
            # 局所平均からの絶対偏差が 0〜0.15 の範囲で石を 0.75〜0.85 にする。
            stone = STONE_ROUGHNESS_MIN + (STONE_ROUGHNESS_MAX - STONE_ROUGHNESS_MIN) * clamp(abs(luminance[index] - local[index]) / 0.15)
            m = grooves[index]
            roughness.append((0, byte(0.95 * m + stone * (1.0 - m)), 0))
    normal = Image.new("RGB", albedo.size)
    normal.putdata(normals)
    mr = Image.new("RGB", albedo.size)
    mr.putdata(roughness)
    # 溝の陰: 溝の芯(core)の分だけアルベドを暗くする(素材は変えない)
    source = albedo.tobytes()
    shaded = []
    for index, c in enumerate(core):
        scale = 1.0 - CAVITY * clamp(c)
        shaded.append(tuple(byte(source[index * 3 + k] / 255.0 * scale) for k in range(3)))
    shaded_albedo = Image.new("RGB", albedo.size)
    shaded_albedo.putdata(shaded)
    return shaded_albedo, normal, mr


def cube_obj(side_v_min):
    """面ごとに右・上の軸を定義し、外から見て鏡写しにならない UV を付ける。"""
    # 法線・画像の右・画像の上。右×上=法線。横の4面の上は必ず +Y。
    faces = [
        ((1, 0, 0), (0, 0, -1), (0, 1, 0)),
        ((-1, 0, 0), (0, 0, 1), (0, 1, 0)),
        ((0, 0, 1), (1, 0, 0), (0, 1, 0)),
        ((0, 0, -1), (-1, 0, 0), (0, 1, 0)),
        ((0, 1, 0), (1, 0, 0), (0, 0, -1)),
        ((0, -1, 0), (1, 0, 0), (0, 0, 1)),
    ]
    lines = ["# 自動生成: 単位キューブ。OBJ の UV は左下原点。"]
    for face_index, (normal, right, up) in enumerate(faces):
        v_min = side_v_min if normal[1] == 0 else 0.0
        for u, v in ((0, 0), (1, 0), (1, 1), (0, 1)):
            position = [normal[i] * 0.5 + right[i] * (u - 0.5) + up[i] * (v - 0.5)
                        for i in range(3)]
            lines.append("v %.6f %.6f %.6f" % tuple(position))
            lines.append("vt %.6f %.6f" % (u, v_min + (1.0 - v_min) * v))
        lines.append("vn %.6f %.6f %.6f" % normal)
        start = face_index * 4 + 1
        for offsets in ((0, 1, 2), (0, 2, 3)):
            lines.append("f " + " ".join("%d/%d/%d" % (start + i, start + i, face_index + 1)
                                          for i in offsets))
    return "\n".join(lines) + "\n"


def chest_atlas():
    """5 枚の寸法を検証し、左上から 2 列 3 段の RGB アトラスを作る。"""
    images = []
    size = (512, 512)
    for source_name in CHEST_SOURCES:
        if not (SOURCE / source_name).is_file():
            raise ValueError("素材がありません: %s (必要な PNG: %d×%d。生成前に配置してください)" %
                             (SOURCE / source_name, size[0], size[1]))
        with Image.open(SOURCE / source_name) as image:
            if image.size != size:
                raise ValueError("素材の大きさが違います: %s (必要: %s、実際: %s)" %
                                 (source_name, size, image.size))
            images.append(image.convert("RGB"))
    atlas = Image.new("RGB", (1024, 1536))
    for index, image in enumerate(images + [images[-1]]):
        atlas.paste(image, (index % 2 * 512, index // 2 * 512))
    return atlas


def chest_metal_mask(atlas):
    """溝の陰を付ける前の素材の HSV から、金具を 1、それ以外を 0 にする。"""
    pixels = iter(atlas.tobytes())
    mask = []
    for r, g, b in zip(pixels, pixels, pixels):
        hue, saturation, value = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
        mask.append(int(30.0 <= hue * 360.0 <= 60.0 and saturation >= 0.45 and value >= 0.5))
    return mask


def chest_mr(atlas):
    """金具の判定を標準偏差 1 px でぼかし、R=金属度・G=粗さ・B=0 を作る。"""
    metallic = blur(chest_metal_mask(atlas), *atlas.size, CHEST_MR_BLUR)
    image = Image.new("RGB", atlas.size)
    image.putdata([(byte(m), byte(0.80 + (0.30 - 0.80) * m), 0) for m in metallic])
    return image


def chest_uv(tile, face_width, face_height, align, u, v):
    """実寸比の帯を 504 px の内側へ配置する。UV と区画内への収まりも検証する。"""
    ratio = face_height / face_width
    band_width = 504.0 if ratio <= 1.0 else 504.0 / ratio
    band_height = 504.0 * ratio if ratio <= 1.0 else 504.0
    left = tile % 2 * 512 + 4 + (504 - band_width) * 0.5
    offset = {"top": 0.0, "center": (504 - band_height) * 0.5,
              "bottom": 504 - band_height}[align]
    top = tile // 2 * 512 + 4 + offset
    px, py = left + u * band_width, top + (1 - v) * band_height
    if not (0 <= u <= 1 and 0 <= v <= 1
            and tile % 2 * 512 + 4 <= px <= tile % 2 * 512 + 508
            and tile // 2 * 512 + 4 <= py <= tile // 2 * 512 + 508):
        raise ValueError("宝箱の UV が帯または区画の範囲外です")
    return px / 1024, 1 - py / 1536


def chest_obj(lid=False):
    """メートルの実寸で、本体の箱または蝶番を原点とするアーチ形のふたを作る。"""
    if lid:
        return chest_lid_obj()
    width, height, depth = CHEST_SIZE
    # cube_obj と同じ面順(+X、-X、+Z、-Z、+Y、-Y)。帯の配置は従来どおり。
    faces = [(1, depth, height, "center"), (1, depth, height, "center"),
             (0, width, height, "top"), (1, width, height, "center"),
             (4, width, depth, "center"), (1, width, depth, "center")]
    lines = ["# 自動生成: 宝箱の本体。単位はメートル、原点は本体の中心、+Y は上、+Z は前。",
             "# 本体は 1.0×0.5×0.7 m。高さ 0.25 m のふたを上面の後ろの辺に置く。scale=1。"]
    uv_index = 0
    for line in cube_obj(0.0).splitlines():
        fields = line.split()
        kind = fields[0]
        if kind == "v":
            position = tuple(float(fields[i + 1]) * CHEST_SIZE[i] for i in range(3))
            lines.append("v %.6f %.6f %.6f" % position)
        elif kind == "vt":
            lines.append("vt %.6f %.6f" % chest_uv(*faces[uv_index // 4],
                                                   *map(float, fields[1:])))
            uv_index += 1
        elif kind in ("vn", "f"):
            lines.append(line)
    return "\n".join(lines) + "\n"


def chest_lid_obj():
    """縁と半楕円アーチの断面を幅方向に伸ばす。曲面と平面の頂点は分離する。"""
    width, _, depth = CHEST_SIZE
    radius_z, radius_y, rim = depth / 2, 0.18, 0.07
    height = rim + radius_y
    angles = [math.pi * i / LID_SEGMENTS for i in range(LID_SEGMENTS + 1)]
    profile = [(radius_z - radius_z * math.cos(t), rim + radius_y * math.sin(t))
               for t in angles]
    # 半楕円の弧長を各区間で Simpson 積分する(偶数の 100 分割)。
    lengths = [0.0]
    for start, end in zip(angles, angles[1:]):
        step = (end - start) / 100
        speeds = [math.hypot(radius_z * math.sin(start + i * step),
                             radius_y * math.cos(start + i * step)) for i in range(101)]
        length = step / 3 * (speeds[0] + speeds[-1]
                             + 4 * sum(speeds[1:-1:2]) + 2 * sum(speeds[2:-1:2]))
        lengths.append(lengths[-1] + length)
    lines = ["# 自動生成: 宝箱のふた。単位はメートル、原点は本体の後ろの上の辺の中心(蝶番)、+Z は前、高さ 0.25 m。",
             "# +Y は上。縁 0.07 m + 半楕円アーチ 0.18 m。scale=1。"]
    vertex_count = 0

    def surface(points, normals, uvs, triangles, band):
        nonlocal vertex_count
        for point, normal, uv in zip(points, normals, uvs):
            lines.append("v %.6f %.6f %.6f" % point)
            lines.append("vt %.6f %.6f" % chest_uv(*band, *uv))
            lines.append("vn %.6f %.6f %.6f" % normal)
        for triangle in triangles:
            lines.append("f " + " ".join("%d/%d/%d" % ((vertex_count + i + 1,) * 3)
                                          for i in triangle))
        vertex_count += len(points)

    points, normals, uvs = [], [], []
    for i, (t, (z, y)) in enumerate(zip(angles, profile)):
        ny, nz = radius_z * math.sin(t), -radius_y * math.cos(t)
        length = math.hypot(ny, nz)
        for u in (0, 1):
            points.append(((u - 0.5) * width, y, z))
            normals.append((0.0, ny / length, nz / length))
            # 画像の右は +X、上は後ろ。右×上が外向きになり、鏡写しを防ぐ。
            uvs.append((u, 1 - lengths[i] / lengths[-1]))
    triangles = [(2 * i, 2 * i + 2, 2 * i + 3) for i in range(LID_SEGMENTS)]
    triangles += [(2 * i, 2 * i + 3, 2 * i + 1) for i in range(LID_SEGMENTS)]
    surface(points, normals, uvs, triangles, (2, width, lengths[-1], "center"))

    quad = [(0, 1, 2), (0, 2, 3)]
    for z, normal, right, align in ((depth, (0, 0, 1), 1, "bottom"),
                                     (0.0, (0, 0, -1), -1, "top")):
        uvs = [(0, 0), (1, 0), (1, 1), (0, 1)]
        points = [((u - 0.5) * width * right, v * rim, z) for u, v in uvs]
        surface(points, [normal] * 4, uvs, quad, (3, width, rim, align))

    # 断面は凸多角形。後ろ下の頂点から扇状に埋め、左右で巻き順と画像の右を反転する。
    outline = [(0.0, 0.0), (depth, 0.0)] + list(reversed(profile))
    for side in (1, -1):
        points = [(side * width / 2, y, z) for z, y in outline]
        uvs = [(1 - z / depth if side == 1 else z / depth, y / height)
               for z, y in outline]
        triangles = [(0, i + 1, i) if side == 1 else (0, i, i + 1)
                     for i in range(1, len(outline) - 1)]
        surface(points, [(side, 0, 0)] * len(points), uvs, triangles,
                (3, depth, height, "top"))

    uvs = [(0, 0), (1, 0), (1, 1), (0, 1)]
    points = [((u - 0.5) * width, 0.0, v * depth) for u, v in uvs]
    surface(points, [(0, -1, 0)] * 4, uvs, quad, (4, width, depth, "center"))
    return "\n".join(lines) + "\n"


def torch_obj():
    """単位箱の面構成を使い、壁の取付位置を原点とする金具と棒を作る。"""
    length = math.hypot(0.46, 0.10)
    cosine, sine = 0.46 / length, 0.10 / length
    # 箱の寸法・中心・傾斜・UV の下限。棒は指定された両端の中心を優先する。
    boxes = [((0.12, 0.16, 0.02), (0.0, 0.0, 0.01), 1.0, 0.0, 0.0),
             ((0.05, length, 0.05), (0.0, 0.17, 0.07), cosine, sine, 0.5)]
    lines = ["# 自動生成: 松明。単位はメートル。原点は壁の取付位置、+Y は上、+Z は壁の外。",
             "# 金具は画像の下半分、棒は上半分。棒の上端中心 (0, 0.40, 0.12) が炎の位置。"]
    for box_index, (scale, center, c, s, v_min) in enumerate(boxes):
        for line in cube_obj(0.0).splitlines():
            fields = line.split()
            kind = fields[0]
            if kind in ("v", "vn"):
                x, y, z = map(float, fields[1:])
                if kind == "v":
                    x, y, z = x * scale[0], y * scale[1], z * scale[2]
                position = (x, c * y - s * z, s * y + c * z)
                if kind == "v":
                    position = tuple(position[i] + center[i] for i in range(3))
                lines.append(kind + " %.6f %.6f %.6f" % position)
            elif kind == "vt":
                u, v = map(float, fields[1:])
                lines.append("vt %.6f %.6f" % (u, v_min + v * 0.5))
            elif kind == "f":
                corners = []
                for field in fields[1:]:
                    vertex, uv, normal = map(int, field.split("/"))
                    corners.append("%d/%d/%d" % (vertex + box_index * 24,
                                               uv + box_index * 24, normal + box_index * 6))
                lines.append("f " + " ".join(corners))
    return "\n".join(lines) + "\n"


def rubble_obj(kind_name, stones):
    """単位箱を拡大し、X・Y の順に回して移動する。石ごとに画像の区画を変える。"""
    lines = ["# 自動生成: がれき(%s)。単位はメートル。原点は底面の中心、+Y は上。" % kind_name]
    for stone_index, (w, h, d, cx, cy, cz, yaw, tilt) in enumerate(stones):
        theta, phi = math.radians(yaw), math.radians(tilt)
        ct, st, cp, sp = math.cos(theta), math.sin(theta), math.cos(phi), math.sin(phi)
        col, row = stone_index % 4 % 2, stone_index % 4 // 2
        # 区画の境目の黒い線が、縮小したテクスチャ(遠く)で面の縁ににじまないよう、内側へ RUBBLE_UV_INSET px 寄せる
        u_min, u_max = col * 0.5 + RUBBLE_UV_INSET / 256, col * 0.5 + (128 - RUBBLE_UV_INSET) / 256
        v_min, v_max = 1 - (row * 128 + 128 - RUBBLE_UV_INSET) / 256, 1 - (row * 128 + RUBBLE_UV_INSET) / 256
        for line in cube_obj(0.0).splitlines():
            fields = line.split()
            kind = fields[0]
            if kind in ("v", "vn"):
                x, y, z = map(float, fields[1:])
                if kind == "v":
                    x, y, z = x * w, y * h, z * d
                y, z = y * cp - z * sp, y * sp + z * cp
                x, z = x * ct + z * st, -x * st + z * ct
                if kind == "v":
                    x, y, z = x + cx, y + cy, z + cz
                lines.append(kind + " %.6f %.6f %.6f" % (x, y, z))
            elif kind == "vt":
                u, v = map(float, fields[1:])
                lines.append("vt %.6f %.6f" % (u_min + (u_max - u_min) * u,
                                               v_min + (v_max - v_min) * v))
            elif kind == "f":
                corners = []
                for field in fields[1:]:
                    vertex, uv, normal = map(int, field.split("/"))
                    corners.append("%d/%d/%d" % (vertex + stone_index * 24,
                                               uv + stone_index * 24, normal + stone_index * 6))
                lines.append("f " + " ".join(corners))
    return "\n".join(lines) + "\n"


def torch_particle():
    """仕様 v1 の項目だけで炎を作る。原点はゲームが棒の上端に置く。"""
    def constant(value):
        return {"mode": "Constant", "constant": value}

    def between(low, high):
        return {"mode": "TwoConstants", "min": low, "max": high}

    emitters = []
    for core in (True, False):
        emitter = {
            "name": "炎の芯" if core else "光のにじみ",
            "localPosition": [0.0, 0.0, 0.0],
            "duration": 1.0,
            "looping": True,
            "maxParticles": 32 if core else 8,
            "simulationSpace": "World",
            "initial": {
                "lifetime": between(0.35, 0.55) if core else constant(0.6),
                # 球の放射方向の初速はゼロ。上昇だけを寿命中の速度で与える。
                "speed": constant(0.0),
                "size": between(0.10, 0.16) if core else constant(0.45),
                "color": ({"mode": "TwoConstants", "min": [1.0, 0.3, 0.03, 0.9],
                           "max": [1.0, 0.85, 0.15, 1.0]} if core else
                          {"mode": "Constant", "color": [1.0, 0.55, 0.2, 0.12]}),
            },
            "emission": {"enabled": True, "rateOverTime": constant(28.0 if core else 6.0)},
            "shape": {"enabled": core, "type": "Sphere", "radius": 0.03,
                      "radiusThickness": 1.0},
            "velocityOverLifetime": {
                "enabled": core, "linearX": constant(0.0),
                "linearY": between(0.35, 0.55) if core else constant(0.0),
                "linearZ": constant(0.0), "space": "World",
            },
            "colorOverLifetime": {
                "enabled": True,
                "gradient": {"alphaKeys": [{"time": 0.0, "alpha": 1.0},
                                           {"time": 1.0, "alpha": 0.0}]},
            },
            "sizeOverLifetime": {
                "enabled": core,
                "size": {"mode": "Curve", "multiplier": 1.0, "curve": {"keys": [
                    {"time": 0.0, "value": 1.0, "inTangent": -1.0, "outTangent": -1.0},
                    {"time": 1.0, "value": 0.0, "inTangent": -1.0, "outTangent": -1.0},
                ]}},
            },
            "renderer": {"type": "Billboard", "texture": "", "blendMode": "Additive",
                         "sortMode": "None"},
        }
        emitters.append(emitter)

    def rounded(value):
        # 辞書の挿入順を保ち、小数だけを丸める。日時・乱数は出力に含めない。
        if isinstance(value, float):
            return round(value, 4)
        if isinstance(value, dict):
            return {key: rounded(item) for key, item in value.items()}
        if isinstance(value, list):
            return [rounded(item) for item in value]
        return value

    data = {"version": 1, "name": "松明の炎", "emitters": emitters}
    return json.dumps(rounded(data), ensure_ascii=False, indent=2, allow_nan=False) + "\n"


def validate_obj(text, counts=(24, 24, 6, 12), vertex_bounds=DEFAULT_VERTEX_BOUNDS, required_vertices=()):
    """書き出された OBJ 自体を数値で検証する。失敗理由の一覧を返す。"""
    vertices, uvs, normals, triangles = [], [], [], []
    try:
        for line in text.splitlines():
            parts = line.split()
            if not parts or parts[0].startswith("#"):
                continue
            kind, fields = parts[0], parts[1:]
            if kind in ("v", "vt", "vn"):
                size = 2 if kind == "vt" else 3
                values = tuple(map(float, fields))
                if len(values) != size or not all(math.isfinite(v) for v in values):
                    raise ValueError("座標の個数または値が不正です")
                {"v": vertices, "vt": uvs, "vn": normals}[kind].append(values)
            elif kind == "f":
                triangle = [tuple(map(int, field.split("/"))) for field in fields]
                if len(triangle) != 3 or any(len(corner) != 3 for corner in triangle):
                    raise ValueError("面は v/vt/vn の三角形である必要があります")
                triangles.append(triangle)
        if (len(vertices), len(uvs), len(normals), len(triangles)) != counts:
            raise ValueError("頂点・UV・法線・三角形の数が %d・%d・%d・%d ではありません" % counts)
        if any(v < low - 1e-6 or v > high + 1e-6
               for p in vertices for v, (low, high) in zip(p, vertex_bounds)):
            raise ValueError("頂点が指定の XYZ の範囲外です: %s" % (vertex_bounds,))
        for required in required_vertices:
            if not any(all(abs(a - b) <= 1e-6 for a, b in zip(vertex, required))
                       for vertex in vertices):
                raise ValueError("必須の頂点(宝箱の蝶番の端)がありません: %s" % (required,))
        if any(v < 0.0 or v > 1.0 for uv in uvs for v in uv):
            raise ValueError("UV が 0〜1 の範囲外です")
        for triangle in triangles:
            for corner in triangle:
                if any(i < 1 or i > len(table) for i, table in zip(corner, (vertices, uvs, normals))):
                    raise ValueError("面の参照番号が範囲外です")
            a, b, c = [vertices[corner[0] - 1] for corner in triangle]
            ab, ac = [b[i] - a[i] for i in range(3)], [c[i] - a[i] for i in range(3)]
            cross = (ab[1] * ac[2] - ab[2] * ac[1], ab[2] * ac[0] - ab[0] * ac[2],
                     ab[0] * ac[1] - ab[1] * ac[0])
            for corner in triangle:
                normal = normals[corner[2] - 1]
                if sum(cross[i] * normal[i] for i in range(3)) <= 0:
                    raise ValueError("三角形の巻き順と法線が一致しません")
    except (ValueError, IndexError) as error:
        return [str(error)]
    return []


def render_all():
    """全入力を確かめてから {ファイル名: RGB 画像または文字列} を作る。"""
    tile_size, wall_height = dungeon_dimensions()
    sources = []
    for source_name, name, size, wall, mr in TEXTURES:
        if not (SOURCE / source_name).is_file():
            raise ValueError("素材がありません: %s (必要な PNG: %d×%d。生成前に配置してください)" %
                             (SOURCE / source_name, size[0], size[1]))
        with Image.open(SOURCE / source_name) as image:
            if image.size != size:
                raise ValueError("素材の大きさが違います: %s (必要: %s、実際: %s)" %
                                 (source_name, size, image.size))
            if wall and not math.isclose(size[0] / size[1], tile_size / wall_height,
                                         rel_tol=1e-9, abs_tol=0.0):
                raise ValueError("壁の絵の縦横比と tileSize : wallHeight が違います: %s" % source_name)
            sources.append((name, image.convert("RGB"), mr))
    atlas = chest_atlas()
    sources.append(("md_chest", atlas, False))
    files = {CHEST_MR: chest_mr(atlas)}
    for name, albedo, use_mr in sources:
        shaded, normal, mr = surface_maps(albedo)
        files[name + ".png"] = shaded
        files[name + "_n.png"] = normal
        if use_mr:
            files[name + "_mr.png"] = mr
    with Image.open(SOURCE / "stairs.png") as stairs, Image.open(SOURCE / "wall_0.png") as wall:
        text, albedo, normal, counts = stairs_model(stairs.convert("RGB"), wall.convert("RGB"), surface_maps)
    OBJ_CONDITIONS[STAIRS_MESH] = (counts, STAIRS_VERTEX_BOUNDS)
    errors = validate_obj(text, *OBJ_CONDITIONS[STAIRS_MESH])
    if errors:
        raise ValueError("%s: %s" % (STAIRS_MESH, "、".join(errors)))
    files.update({STAIRS_MESH: text, "md_stairs.png": albedo, "md_stairs_n.png": normal})
    for name, side_v_min in MESHES:
        text = cube_obj(side_v_min)
        errors = validate_obj(text, *OBJ_CONDITIONS[name])
        if errors:
            raise ValueError("%s: %s" % (name, "、".join(errors)))
        files[name] = text
    name, vertex_count = TORCH_MESH
    text = torch_obj()
    errors = validate_obj(text, *OBJ_CONDITIONS[name])
    if errors:
        raise ValueError("%s: %s" % (name, "、".join(errors)))
    files[name] = text
    for name, kind_name, stones in RUBBLE_MESHES:
        text = rubble_obj(kind_name, stones)
        errors = validate_obj(text, *OBJ_CONDITIONS[name])
        if errors:
            raise ValueError("%s: %s" % (name, "、".join(errors)))
        files[name] = text
    for name, lid in CHEST_MESHES:
        text = chest_obj(lid)
        errors = validate_obj(text, *OBJ_CONDITIONS[name])
        if errors:
            raise ValueError("%s: %s" % (name, "、".join(errors)))
        files[name] = text
    files[PARTICLES[0]] = torch_particle()
    return files


def check(files, output):
    errors = []
    for name, expected in files.items():
        path = output / name
        if not path.is_file():
            errors.append("生成物がありません: " + name)
            continue
        try:
            if isinstance(expected, str):
                with path.open(encoding="utf-8", newline="") as stream:
                    actual = stream.read()
                if path.suffix == ".obj":
                    errors.extend(name + ": " + error
                                  for error in validate_obj(actual, *OBJ_CONDITIONS[name]))
                if actual != expected:
                    errors.append("生成物が古い、または変更されています: " + name)
            else:
                with Image.open(path) as actual:
                    # PNG の圧縮バイト列やメタデータは比較しない。
                    if (actual.format != "PNG" or actual.mode != "RGB" or actual.size != expected.size
                            or actual.tobytes() != expected.tobytes()):
                        errors.append("画像の形式・大きさ・画素が一致しません: " + name)
        except (OSError, ValueError) as error:
            errors.append("読み込みに失敗しました: %s (%s)" % (name, error))
    errors.extend(check_chest_mr(output))
    return errors


def check_chest_mr(output):
    """書き出した md_chest_mr.png を読み直し、金具の判定と合うかを確かめる(09 §11.10.3)。

    ぼかし(標準偏差 1 px)は 3σ = 3 px まで広がるので、近傍はその広さ(7×7)で見る。
    (1) 近傍 7×7 がすべて金具の画素は R = 255、(2) 近傍 7×7 に金具が無い画素は R = 0、
    (3) 金具が区画 (0,0)(1,0)(0,1)(1,1) のそれぞれにあり、(0,2)(内側)と (1,2) には無い。区画ごとの数を表示する。
    """
    path = output / CHEST_MR
    if not path.is_file():
        return []   # 無いことは画素の比較の側で報告する
    errors = []
    atlas = chest_atlas()
    width, height = atlas.size
    mask = chest_metal_mask(atlas)
    with Image.open(path) as image:
        if image.size != atlas.size:
            return ["%s: 大きさがアトラスと違います" % CHEST_MR]
        red = image.convert("RGB").tobytes()[0::3]
    full_wrong, empty_wrong = 0, 0
    for y in range(height):
        rows = [max(0, min(height - 1, y + d)) * width for d in range(-CHEST_MR_EXTENT, CHEST_MR_EXTENT + 1)]
        for x in range(width):
            cols = [max(0, min(width - 1, x + d)) for d in range(-CHEST_MR_EXTENT, CHEST_MR_EXTENT + 1)]
            count = sum(mask[r + c] for r in rows for c in cols)
            value = red[y * width + x]
            if count == len(rows) * len(cols) and value != 255:
                full_wrong += 1
            elif count == 0 and value != 0:
                empty_wrong += 1
    if full_wrong:
        errors.append("%s: 金具の内側なのに metallic が 1 でない画素が %d" % (CHEST_MR, full_wrong))
    if empty_wrong:
        errors.append("%s: 金具の近くでないのに metallic が 0 でない画素が %d" % (CHEST_MR, empty_wrong))
    for row in range(3):
        for col in range(2):
            count = sum(mask[y * width + x]
                        for y in range(row * 512, row * 512 + 512)
                        for x in range(col * 512, col * 512 + 512))
            print("宝箱の金具の画素: 区画 (%d,%d) = %d" % (col, row, count))
            if row < 2 and count == 0:
                errors.append("%s: 区画 (%d,%d) に金具がありません" % (CHEST_MR, col, row))
            if row == 2 and count != 0:
                errors.append("%s: 内側の区画 (%d,%d) に金具があります" % (CHEST_MR, col, row))
    return errors


def main():
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--out", type=Path, default=OUT, help="出力先フォルダ")
    parser.add_argument("--check", action="store_true", help="生成物の一致と OBJ の数値条件を確認する(書き出さない)")
    args = parser.parse_args()
    try:
        files = render_all()
        if args.check:
            errors = check(files, args.out)
            for error in errors:
                print("不合格: " + error)
            print("%d ファイルを確認、%d 件の問題" % (len(files), len(errors)))
            return 1 if errors else 0
        args.out.mkdir(parents=True, exist_ok=True)
        for name, content in files.items():
            path = args.out / name
            if isinstance(content, str):
                with path.open("w", encoding="utf-8", newline="\n") as stream:
                    stream.write(content)
            else:
                content.save(path, format="PNG")
            print("書き出しました: " + name)
        return 0
    except (OSError, ValueError) as error:
        print("失敗: 入力の検証または生成処理に問題があります: %s" % error)
        return 1


if __name__ == "__main__":
    sys.exit(main())
