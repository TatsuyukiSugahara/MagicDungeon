#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
ダンジョンの床・壁・天井(V3a)を生成する(見た目の改装設計 §11)。

  uv run --with pillow python Game/Tools/GenerateDungeonArt.py
  uv run --with pillow python Game/Tools/GenerateDungeonArt.py --check
  uv run --with pillow python Game/Tools/GenerateDungeonArt.py --out Game/Tools/_tmp_art

入力: DungeonArt/Source/ の PNG と Assets/MagicDungeon/Dungeons/ 直下の JSON。
出力: RGB のアルベド・法線・metallic/roughness PNG と単位キューブ OBJ。
既定の出力先は Game/Assets/MagicDungeon/Art/。--out は実行時の作業場所からのパス。
OBJ は UTF-8・BOM なし・LF。乱数を使わず、順序と丸めを固定して生成する。
--check は書き出さず、PNG の画素・OBJ の文字列と数値条件を確かめる。
生成物は TEXTURES / MESHES に列挙する。V3b の生成物は今後この表に追加する。
依存は Pillow だけ(Windows では pip install pillow でも導入できる)。
"""
import argparse
import json
import math
from pathlib import Path
import sys

from PIL import Image

HERE = Path(__file__).resolve().parent
SOURCE = HERE / "DungeonArt" / "Source"
DUNGEONS = HERE.parent / "Assets" / "MagicDungeon" / "Dungeons"
OUT = HERE.parent / "Assets" / "MagicDungeon" / "Art"
NORMAL_STRENGTH = 10.0   # 高さの傾きの倍率(大きいほど凹凸が強い。2026-12-11 ユーザー確認で 4.0 から上げた)
GROOVE_RADIUS = 1.5      # 溝の芯のぼかし [px]
BEVEL_RADIUS = 5.0       # 溝の縁のなだらかさ [px](石の角が丸く盛り上がって見える)
BEVEL_WEIGHT = 0.5       # 高さのうち、なだらかな縁が占める割合
SURFACE_DETAIL = 0.6     # 石の面の細かい凹凸(明るい所を高くする)の強さ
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
]
# ファイル名・側面で使う OBJ の v の下限(上限は 1)。
MESHES = [("md_box_uv.obj", 0.0), ("md_floor.obj", 0.9)]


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
            stone = 0.75 + 0.10 * clamp(abs(luminance[index] - local[index]) / 0.15)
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


def validate_obj(text):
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
        if (len(vertices), len(uvs), len(normals), len(triangles)) != (24, 24, 6, 12):
            raise ValueError("頂点・UV・法線・三角形の数が 24・24・6・12 ではありません")
        if any(abs(v) > 0.5 for p in vertices for v in p):
            raise ValueError("頂点が ±0.5 の範囲外です")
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
        with Image.open(SOURCE / source_name) as image:
            if image.size != size:
                raise ValueError("素材の大きさが違います: %s (必要: %s、実際: %s)" %
                                 (source_name, size, image.size))
            if wall and not math.isclose(size[0] / size[1], tile_size / wall_height,
                                         rel_tol=1e-9, abs_tol=0.0):
                raise ValueError("壁の絵の縦横比と tileSize : wallHeight が違います: %s" % source_name)
            sources.append((name, image.convert("RGB"), mr))
    files = {}
    for name, albedo, use_mr in sources:
        shaded, normal, mr = surface_maps(albedo)
        files[name + ".png"] = shaded
        files[name + "_n.png"] = normal
        if use_mr:
            files[name + "_mr.png"] = mr
    for name, side_v_min in MESHES:
        text = cube_obj(side_v_min)
        errors = validate_obj(text)
        if errors:
            raise ValueError("%s: %s" % (name, "、".join(errors)))
        files[name] = text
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
                errors.extend(name + ": " + error for error in validate_obj(actual))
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
