#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
下りの階段(壁のアーチの入口へ、床から下りていく段)の形とアトラスを作る(見た目の改装設計 §17)。
GenerateDungeonArt.py から呼ばれる(単体では動かさない)。

座標はメートル。原点は階段のマスの中心の床の上面、+Y は上、+Z が手前(人が来る側)。
手前の 1 マス(z = 1 〜 -1)は床に開いた穴、奥の 1 マス(z = -1 〜 -3)は壁のマスの中。壁の面(z = -1)にアーチの入口がある。
段の勾配(RISE / RUN = 0.36)は、追従カメラの見下ろす角度(約 0.57)より緩くして、手前の縁に隠れず全部の段が見えるようにする。

面(四角形)ごとにアトラスの区画を割り当て、素材(stairs.png・wall_0.png)に、深さ・段の隅・段の先の明暗を焼き込む。
"""
import math

from PIL import Image

HALF = 1.0           # マスの半分
INNER = 0.80         # 穴と入口の半分の幅(アーチの半径も同じ)
WALL_TOP = 5.0       # 壁の高さ(wallHeight)
BACK = -3.0          # 壁のマスの奥の面
SLAB = 0.03          # 手前の敷石の上面
CURB = 0.16          # 左右の縁石の高さ
STEPS_FRONT = 0.80   # 1 段目の蹴込みの z
STEPS = 9
RUN = (STEPS_FRONT - BACK) / STEPS
RISE = RUN * 0.36
SPRING = 1.00        # アーチの曲がり始めの高さ
ARCH_SEGMENTS = 10
RING = 0.20          # アーチの石の幅
RING_OUT = 0.10      # アーチの石が壁から出る量
FACADE = -HALF       # 壁の面の z

ATLAS_SIZE = (1024, 1536)
DENSITY = 140        # アトラスの密度 [px/m]
COARSE = {"back": 0.3, "end": 0.3}   # ほとんど見えない面は粗くする
PAD = 4              # 区画の周りに端の色を延ばす幅 [px]

# stairs.png の中の区画(left, top, right, bottom)
TREAD = (66, 409, 446, 462)
RISER = (66, 348, 446, 402)
RIM_ROW = (66, 4, 446, 50)
RIM_COLUMN = (4, 58, 48, 460)
CORNER = (4, 4, 60, 50)
QUAD = ((0, 0), (1, 0), (1, 1), (0, 1))


def smooth(a, b, value):
    t = max(0.0, min(1.0, (value - a) / (b - a)))
    return t * t * (3.0 - 2.0 * t)


def step_top(index):
    return SLAB - RISE * (index + 1)


def step_front(index):
    return STEPS_FRONT - RUN * index


def depth_shade(z):
    """壁の中へ入るほど暗い"""
    return 1.0 - 0.90 * smooth(0.9, 2.9, -z)


def shade_tread(p, v):
    # v = 0 が段の先(手前の、上の段の下)、1 が奥の角。上の段の根元は陰、下りていく側の角は擦れて明るい
    return depth_shade(p[2]) * (0.34 + 0.64 * smooth(0.0, 0.6, v)) * (1.55 if v > 0.86 else 1.0)


def shade_riser(p, v):
    return depth_shade(p[2]) * 0.45


def shade_side(p, v):
    # 段に近いほど暗く(隅の陰)、段の形を壁に浮かせる
    index = max(0, min(STEPS - 1, int((STEPS_FRONT - p[2]) / RUN)))
    height = p[1] - step_top(index)
    if 0.12 < height < 0.24:
        return depth_shade(p[2]) * 1.45    # 段に沿って下がる明るい帯。段が見えない角度でも、下りていくことが分かる
    return depth_shade(p[2]) * (0.36 + 0.34 * smooth(0.0, 0.12, height)) * (0.65 if 0.24 <= height < 0.27 else 1.0)


def shade_vault(p, v):
    return depth_shade(p[2]) * 0.55


def shade_stand(p, v):
    return 0.62 + 0.38 * smooth(0.0, 0.20, p[1])


def shade_flat(p, v):
    return 1.0


def quads():
    """(基準点, 右, 上, 素材, 明暗の関数, 番号, 区画の中の四角形の一覧) を返す。右 × 上 が法線"""
    out = []

    def add(p, u, v, material, shade, shapes=(QUAD,)):
        out.append((p, u, v, material, shade, len(out), shapes))

    width = 2 * INNER
    band = HALF - INNER
    # 段。蹴込みは奥(-Z)を向くので手前からは見えないが、振り返って見たときのために置く
    for i in range(STEPS):
        z, y = step_front(i), step_top(i)
        above = SLAB if i == 0 else step_top(i - 1)
        add((INNER, y, z), (-width, 0, 0), (0, above - y, 0), "riser", shade_riser)
        add((-INNER, y, z), (width, 0, 0), (0, 0, -RUN), "tread", shade_tread)
    # 手前の敷石
    add((-HALF, SLAB, HALF), (2 * HALF, 0, 0), (0, 0, STEPS_FRONT - HALF), "rim_row", shade_flat)
    add((-HALF, 0, HALF), (2 * HALF, 0, 0), (0, SLAB, 0), "rim_row", shade_stand)
    # 左右の壁(穴の中と、壁の中)と縁石
    bottom = step_top(STEPS - 1)
    middle = step_top(int((STEPS_FRONT - FACADE) / RUN))
    for sign in (-1, 1):
        x = sign * INNER
        for z0, z1, y0, y1 in ((STEPS_FRONT, FACADE, middle, CURB), (FACADE, BACK, bottom, SPRING)):
            near, far = (z0, z1) if sign < 0 else (z1, z0)
            add((x, y0, near), (0, 0, far - near), (0, y1 - y0, 0), "wall", shade_side)
        x0 = -HALF if sign < 0 else INNER
        add((x0, CURB, STEPS_FRONT), (band, 0, 0), (0, 0, FACADE - STEPS_FRONT), "rim_column", shade_flat)
        add((x0, 0, STEPS_FRONT), (band, 0, 0), (0, CURB, 0), "corner", shade_stand)
        near, far = (STEPS_FRONT, FACADE) if sign > 0 else (FACADE, STEPS_FRONT)
        add((sign * HALF, 0, near), (0, 0, far - near), (0, CURB, 0), "rim_row", shade_stand)

    # アーチ: 右(+X)から左へ回る点。壁の中の天井は、段と同じ勾配で下がる
    def arch(radius, i):
        angle = math.pi * i / ARCH_SEGMENTS
        return radius * math.cos(angle), SPRING + radius * math.sin(angle)

    drop = (FACADE - BACK) * RISE / RUN
    for i in range(ARCH_SEGMENTS):
        (x0, y0), (x1, y1) = arch(INNER, i), arch(INNER, i + 1)
        add((x0, y0, FACADE), (x1 - x0, y1 - y0, 0), (0, -drop, BACK - FACADE), "wall", shade_vault)
    add((-INNER, bottom, BACK), (width, 0, 0), (0, SPRING + INNER - bottom, 0), "end", shade_vault)

    # 壁の面。壁の絵 1 枚をそのまま使い(隣の壁と石の並びがそろう)、アーチの形に抜く
    def facade(x, y):
        return (x + HALF) / (2 * HALF), y / WALL_TOP

    shapes = []
    for sign in (-1, 1):
        x0, x1 = (-HALF, -INNER) if sign < 0 else (INNER, HALF)
        shapes.append((facade(x0, 0), facade(x1, 0), facade(x1, WALL_TOP), facade(x0, WALL_TOP)))
    for i in range(ARCH_SEGMENTS):
        right, left = arch(INNER, i), arch(INNER, i + 1)
        shapes.append((facade(*left), facade(*right), facade(right[0], WALL_TOP), facade(left[0], WALL_TOP)))
    add((-HALF, 0, FACADE), (2 * HALF, 0, 0), (0, WALL_TOP, 0), "facade", shade_flat, tuple(shapes))
    # 壁のマスの裏と横(裏が別の部屋でも、穴が開いて見えないように)
    add((HALF, 0, BACK), (-2 * HALF, 0, 0), (0, WALL_TOP, 0), "back", shade_flat)

    # アーチの石と、左右の柱の石。壁から RING_OUT だけ出す
    front = FACADE + RING_OUT
    outer = INNER + RING
    for sign in (-1, 1):
        x0, x1 = (-outer, -INNER) if sign < 0 else (INNER, outer)
        height = SPRING - CURB
        add((x0, CURB, front), (x1 - x0, 0, 0), (0, height, 0), "rim_column", shade_stand)
        add((x1, CURB, front), (0, 0, -RING_OUT), (0, height, 0), "rim_column", shade_stand)
        add((x0, CURB, FACADE), (0, 0, RING_OUT), (0, height, 0), "rim_column", shade_stand)
    for i in range(ARCH_SEGMENTS):
        inner0, inner1, outer0, outer1 = arch(INNER, i), arch(INNER, i + 1), arch(outer, i), arch(outer, i + 1)
        # 石 1 つの表は台形。長い外周を底辺にした区画に入れ、内周は両端を詰める
        chord = (outer0[0] - outer1[0], outer0[1] - outer1[1], 0)
        middle_out = ((outer0[0] + outer1[0]) / 2, (outer0[1] + outer1[1]) / 2)
        middle_in = ((inner0[0] + inner1[0]) / 2, (inner0[1] + inner1[1]) / 2)
        up = (middle_out[0] - middle_in[0], middle_out[1] - middle_in[1], 0)
        inset = (1.0 - INNER / outer) / 2
        base = (outer1[0] - up[0], outer1[1] - up[1], front)
        add(base, chord, up, "corner", shade_flat, (((inset, 0), (1 - inset, 0), (1, 1), (0, 1)),))
        for (a, b) in ((inner1, inner0), (outer0, outer1)):
            add((a[0], a[1], FACADE), (b[0] - a[0], b[1] - a[1], 0), (0, 0, RING_OUT), "corner", shade_flat)
    return out


def length(v):
    return math.sqrt(sum(c * c for c in v))


def layout(faces):
    """高い順に棚へ詰め、面ごとの (left, top, 幅, 高さ) を返す"""
    sizes = []
    for _, u, v, name, *_ in faces:
        density = DENSITY * COARSE.get(name, 1.0)
        sizes.append((max(6, round(length(u) * density)), max(6, round(length(v) * density))))
    order = sorted(range(len(faces)), key=lambda i: (-sizes[i][1], -sizes[i][0], i))
    rects, x, y, shelf = [None] * len(faces), 0, 0, 0
    for i in order:
        w, h = sizes[i]
        if x + w + 2 * PAD > ATLAS_SIZE[0]:
            x, y, shelf = 0, y + shelf, 0
        shelf = max(shelf, h + 2 * PAD)
        if y + shelf > ATLAS_SIZE[1]:
            raise ValueError("階段のアトラスに面が入りきりません")
        rects[i] = (x + PAD, y + PAD, w, h)
        x += w + 2 * PAD
    return rects


def material_image(stairs, wall, name, u, v, index, size):
    if name in ("facade", "back"):
        image = wall
    elif name in ("wall", "end"):
        # 壁の絵は 2 m × 5 m(128 px/m)。繰り返して並べ、面ごとにずらして切り出す
        w, h = max(1, round(length(u) * 128)), max(1, round(length(v) * 128))
        left, top = index * 37 % 128, index * 53 % 256
        tiled = Image.new("RGB", (left + w, top + h))
        for ty in range(0, top + h, wall.height):
            for tx in range(0, left + w, wall.width):
                tiled.paste(wall, (tx, ty))
        image = tiled.crop((left, top, left + w, top + h))
    else:
        image = stairs.crop({"tread": TREAD, "riser": RISER, "rim_row": RIM_ROW,
                             "rim_column": RIM_COLUMN, "corner": CORNER}[name])
        if name == "riser":
            image = image.point(lambda c: min(255, int(c * 1.45)))   # 元の絵の暗さを戻す(暗さは焼き込みで付ける)
        if index // 2 % 2:
            image = image.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
        if index // 4 % 2:
            image = image.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
    return image.resize(size, Image.Resampling.BICUBIC)


def stairs_model(stairs, wall, surface_maps):
    """(OBJ の文字列, アルベド, 法線, (頂点・UV・法線・三角形)の数) を返す"""
    faces = quads()
    rects = layout(faces)
    base = Image.new("RGB", ATLAS_SIZE)
    for (p, u, v, name, shade, index, _), (left, top, w, h) in zip(faces, rects):
        image = material_image(stairs, wall, name, u, v, index, (w, h))
        # 縮小したときに隣の区画がにじまないよう、端の色を周りへ延ばす
        base.paste(image.resize((w + 2 * PAD, h + 2 * PAD), Image.Resampling.NEAREST), (left - PAD, top - PAD))
        base.paste(image, (left, top))
    albedo, normal, _ = surface_maps(base)

    pixels = albedo.load()
    lines = ["# 自動生成: 下りの階段。単位はメートル。原点は階段のマスの中心の床の上面、+Y は上、+Z は手前。壁の面は z = -1。"]
    vertices, triangles = 0, 0
    for face, ((p, u, v, name, shade, _, shapes), (left, top, w, h)) in enumerate(zip(faces, rects)):
        for py in range(-PAD, h + PAD):
            t = 1.0 - (min(h - 1, max(0, py)) + 0.5) / h
            for px in range(-PAD, w + PAD):
                s = (min(w - 1, max(0, px)) + 0.5) / w
                f = shade(tuple(p[i] + u[i] * s + v[i] * t for i in range(3)), t)
                x, y = left + px, top + py
                pixels[x, y] = tuple(max(0, min(255, int(c * f + 0.5))) for c in pixels[x, y])
        cross = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
        size = length(cross)
        lines.append("vn %.6f %.6f %.6f" % tuple(c / size + 0.0 for c in cross))
        for shape in shapes:
            for s, t in shape:
                lines.append("v %.6f %.6f %.6f" % tuple(p[i] + u[i] * s + v[i] * t for i in range(3)))
                lines.append("vt %.6f %.6f" % ((left + w * s) / ATLAS_SIZE[0], 1.0 - (top + h * (1 - t)) / ATLAS_SIZE[1]))
            for corners in ((1, 2, 3), (1, 3, 4)):
                lines.append("f " + " ".join("%d/%d/%d" % (vertices + i, vertices + i, face + 1) for i in corners))
            vertices += 4
            triangles += 2
    return "\n".join(lines) + "\n", albedo, normal, (vertices, vertices, len(faces), triangles)
