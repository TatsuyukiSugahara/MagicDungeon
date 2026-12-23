#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
魔法のアイコン 18 枚を 1 枚のアトラスに描く(Game/Docs/11_UI改装設計.md §11・§17.3、14_魔法の段階設計.md §3.4)。Pillow を使う。

  uv run --with pillow python Game/Tools/GenerateMagicIcons.py   # Game/Assets/MagicDungeon/UI/md_icons.png へ書き出す
  (uv が無ければ、Pillow を入れた Python で python Game/Tools/GenerateMagicIcons.py)

6 列 × 3 行、1 枚 128 × 128 px(全体 768 × 384)。列は属性、行は段階(3 行目が極大魔法)。並びは魔法メニューのマスと同じ:
  炎・風(刃)・氷(槍)・雷(稲妻)・光(星)・闇(球)
(画面側の対応は Application/Data/MagicTable.h の GetMagicCell)。

絵柄は属性で決まり、段階は飾りで見分ける: 2 段階目は銀の輪と 2 つの菱形、3 段階目は後ろに金の光芒と輪、3 つの菱形。

地は透明で、上から下へのグラデーションで塗った絵と、属性色の弱い光だけを描く。枠と地は画面側が持つ。
絵は 128 × 128 の座標で書き、8 倍で描いて縮める。乱数を使わないので、同じ版の Pillow なら同じバイト列になる。
"""
import math
import os

from PIL import Image, ImageChops, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
GAME = os.path.dirname(HERE)
OUT = os.path.join(GAME, "Assets", "MagicDungeon", "UI", "md_icons.png")

TILE = 128                          # 1 枚の一辺 [px]
COLS = 6
ROWS = 3
SS = 8                              # 描くときの倍率
BIG = TILE * SS
SYMBOL_SCALE = 0.88                 # 絵をマスより小さくして、光がマスの端で切れないようにする
LEVEL_SCALE = 0.72                  # 2 段階目からは飾りのぶん絵を小さくし、菱形のぶん上へ寄せる [px]
LEVEL_RAISE = 5
GLOWS = ((9, 0.55), (3, 0.50))      # 光(ぼかし半径 [px], 強さ)


def smoothstep(t):
    t = min(1.0, max(0.0, t))
    return t * t * (3.0 - 2.0 * t)


# ---- 形(L のマスク) ----

def bezier(points, steps=40):
    """つながった 3 次ベジェ(始点, 制御点, 制御点, 終点, 制御点, ...)を折れ線にする"""
    out = []
    for i in range(0, len(points) - 1, 3):
        a, b, c, d = points[i:i + 4]
        for j in range(steps):
            t = j / steps
            u = 1.0 - t
            out.append(tuple(u ** 3 * a[k] + 3 * u * u * t * b[k] + 3 * u * t * t * c[k] + t ** 3 * d[k] for k in (0, 1)))
    return out


def polygon(points):
    mask = Image.new("L", (BIG, BIG))
    ImageDraw.Draw(mask).polygon([(x * SS, y * SS) for x, y in points], fill=255)
    return mask


def circle(x, y, r):
    mask = Image.new("L", (BIG, BIG))
    ImageDraw.Draw(mask).ellipse([(x - r) * SS, (y - r) * SS, (x + r) * SS, (y + r) * SS], fill=255)
    return mask


def cut(a, b):
    return ImageChops.subtract(a, b)


# ---- 塗り ----

def paint(image, mask, top, bottom, y0, y1, alpha=1.0):
    """y0 で top、y1 で bottom の縦のグラデーションで mask の形を塗り重ねる"""
    column = Image.new("RGB", (1, BIG))
    for y in range(BIG):
        t = smoothstep((y / SS - y0) / (y1 - y0))
        column.putpixel((0, y), tuple(int(a + (b - a) * t) for a, b in zip(top, bottom)))
    layer = column.resize((BIG, BIG)).convert("RGBA")
    layer.putalpha(mask.point(lambda v: int(v * alpha)))
    image.alpha_composite(layer)


def finish(image, glow, level):
    """縮めてマスの中央に置き、後ろに光を敷く。2 段階目からは飾りを足す"""
    size = round(TILE * (SYMBOL_SCALE if level == 1 else LEVEL_SCALE))
    symbol = Image.new("RGBA", (TILE, TILE), glow + (0,))
    symbol.paste(image.resize((size, size), Image.LANCZOS), ((TILE - size) // 2, (TILE - size) // 2 - (0 if level == 1 else LEVEL_RAISE)))
    alpha = symbol.getchannel("A")
    out = Image.new("RGBA", (TILE, TILE), glow + (0,))
    for radius, strength in GLOWS:
        layer = Image.new("RGBA", (TILE, TILE), glow + (0,))
        layer.putalpha(alpha.filter(ImageFilter.GaussianBlur(radius)).point(lambda v: int(v * strength)))
        out.alpha_composite(layer)
    back, front = ornament(level)
    if back:
        halo = back.filter(ImageFilter.GaussianBlur(4))
        out.alpha_composite(halo)
        out.alpha_composite(back)
        # 飾りの上でも絵の輪郭が読めるよう、絵のまわりを少し暗く抜く
        shade = Image.new("RGBA", (TILE, TILE), (10, 8, 14, 0))
        shade.putalpha(alpha.filter(ImageFilter.GaussianBlur(3)).point(lambda v: int(v * 0.85)))
        out.alpha_composite(shade)
    out.alpha_composite(symbol)
    if front:
        out.alpha_composite(front)
    return out


# ---- 段階の飾り ----

def ornament(level):
    """段階の飾り(後ろ, 手前)。1 段階目は無し"""
    if level == 1:
        return None, None
    top, bottom = ((250, 252, 255), (150, 164, 190)) if level == 2 else ((255, 244, 200), (226, 160, 60))
    back = Image.new("RGBA", (BIG, BIG), (0, 0, 0, 0))
    cx, cy = TILE / 2, TILE / 2 - LEVEL_RAISE
    if level == 3:
        # 光芒: 長短を交互に 16 本
        for k in range(16):
            a = math.radians(360 / 16 * k - 90)
            reach, half = (56, 3.4) if k % 2 == 0 else (49, 2.4)
            tip = (cx + math.cos(a) * reach, cy + math.sin(a) * reach)
            nx, ny = -math.sin(a) * half, math.cos(a) * half
            base = (cx + math.cos(a) * 42, cy + math.sin(a) * 42)
            paint(back, polygon([tip, (base[0] + nx, base[1] + ny), (base[0] - nx, base[1] - ny)]), top, bottom, 8, 112, 0.9)
        paint(back, cut(circle(cx, cy, 44), circle(cx, cy, 41)), top, bottom, 16, 104, 0.95)
    else:
        paint(back, cut(circle(cx, cy, 48), circle(cx, cy, 45.6)), top, bottom, 12, 108, 0.9)

    # 下に段階の数だけ菱形
    front = Image.new("RGBA", (BIG, BIG), (0, 0, 0, 0))
    for k in range(level):
        x, y, r = cx + (k - (level - 1) / 2) * 19, 113, 8.5
        diamond = lambda s: polygon([(x, y - s), (x + s, y), (x, y + s), (x - s, y)])
        paint(front, diamond(r + 3.5), (12, 10, 16), (12, 10, 16), 0, TILE, 0.9)
        paint(front, diamond(r), top, bottom, y - r, y + r)
    return tuple(im.resize((TILE, TILE), Image.LANCZOS) for im in (back, front))


# ---- 絵 ----

def draw_fire(im):
    outer = bezier([(66, 8), (72, 30), (100, 44), (98, 78), (97, 102), (80, 118), (62, 118), (42, 118), (26, 102), (28, 78),
                    (29, 62), (40, 54), (42, 38), (50, 44), (53, 51), (53, 59), (64, 46), (69, 28), (66, 8)])
    inner = bezier([(66, 54), (70, 68), (84, 76), (82, 94), (80, 108), (71, 113), (62, 113), (50, 113), (42, 104), (44, 92),
                    (45, 83), (52, 80), (53, 71), (58, 75), (60, 78), (60, 82), (65, 74), (68, 66), (66, 54)])
    paint(im, polygon(outer), (255, 176, 64), (214, 52, 20), 20, 112)
    paint(im, polygon(inner), (255, 246, 206), (255, 186, 70), 60, 112)


def draw_wind(im):
    """右上へ飛ぶ三日月の刃と、後ろへ流れる 3 本の筋"""
    paint(im, cut(circle(58, 60, 54), circle(43, 71, 53)), (240, 255, 247), (60, 196, 136), 6, 112)
    for (x0, y0), (x1, y1), bend, width in (((76, 48), (22, 94), 7, 4.2), ((58, 38), (16, 72), 6, 3.2), ((84, 68), (42, 108), 6, 3.2)):
        length = math.hypot(x1 - x0, y1 - y0)
        nx, ny = -(y1 - y0) / length, (x1 - x0) / length
        side_a, side_b = [], []
        for i in range(41):
            t = i / 40
            c = bend * math.sin(math.pi * t)
            h = width * 0.5 * math.sin(math.pi * t ** 0.55)
            x, y = x0 + (x1 - x0) * t + nx * c, y0 + (y1 - y0) * t + ny * c
            side_a.append((x + nx * h, y + ny * h))
            side_b.append((x - nx * h, y - ny * h))
        paint(im, polygon(side_a + side_b[::-1]), (226, 255, 238), (96, 214, 160), 36, 108, 0.95)


def draw_ice(im):
    """右上を向いた氷の槍と、両脇の小さな結晶。明るい面・暗い面・稜線の光に塗り分ける"""
    def spear(cx, cy, front, back, half, alpha=1.0):
        def at(u, v):
            return (cx + (u - v) / math.sqrt(2.0), cy - (u + v) / math.sqrt(2.0))
        paint(im, polygon([at(front, 0), at(front * 0.42, half), at(-back * 0.72, half * 0.62), at(-back, 0)]),
              (244, 253, 255), (132, 206, 250), 16, 104, alpha)
        paint(im, polygon([at(front, 0), at(front * 0.42, -half), at(-back * 0.72, -half * 0.62), at(-back, 0)]),
              (140, 208, 255), (38, 106, 204), 16, 104, alpha)
        paint(im, polygon([at(front * 0.8, 0), at(front * 0.36, half * 0.34), at(-back * 0.5, half * 0.1), at(-back * 0.5, 0)]),
              (255, 255, 255), (210, 240, 255), 16, 104, 0.8 * alpha)

    spear(66, 62, 70, 62, 14)
    spear(38, 56, 26, 22, 6.5, 0.95)
    spear(73, 91, 26, 22, 6.5, 0.95)


def draw_thunder(im):
    paint(im, polygon([(78, 6), (30, 70), (58, 70), (44, 122), (100, 50), (70, 50)]), (255, 250, 206), (250, 176, 30), 10, 118)
    paint(im, polygon([(78, 6), (30, 70), (44, 70)]), (255, 255, 255), (255, 240, 170), 6, 70, 0.6)


def draw_holy(im):
    def star(vertical, horizontal, waist, turn=0.0):
        points = []
        for k in range(4):
            a = math.radians(90 * k + turn - 90)
            r = vertical if k % 2 == 0 else horizontal
            points.append((64 + math.cos(a) * r, 64 + math.sin(a) * r))
            points.append((64 + math.cos(a + math.pi / 4) * waist, 64 + math.sin(a + math.pi / 4) * waist))
        return polygon(points)

    paint(im, cut(circle(64, 64, 38), circle(64, 64, 35.6)), (255, 236, 180), (214, 168, 84), 26, 102, 0.9)
    paint(im, star(30, 30, 7, 45), (255, 240, 196), (240, 196, 110), 30, 98, 0.95)
    paint(im, star(58, 44, 9), (255, 255, 250), (255, 216, 130), 10, 118)


def draw_dark(im):
    """暗い球と縁の光、外を回る 3 本の渦"""
    paint(im, circle(64, 64, 32), (206, 150, 255), (96, 40, 190), 32, 96)
    paint(im, circle(64, 64, 27), (30, 10, 52), (8, 2, 18), 36, 92)
    for k in range(3):
        outer, inner = [], []
        for i in range(61):
            t = i / 60
            a = math.radians(120 * k - 70) + t * 2.0
            r = 35 + 21 * t ** 1.1
            w = 6.5 * (1 - t) ** 0.8 * min(1.0, t * 8 + 0.25)
            outer.append((64 + math.cos(a) * (r + w), 64 + math.sin(a) * (r + w)))
            inner.append((64 + math.cos(a) * (r - w * 0.3), 64 + math.sin(a) * (r - w * 0.3)))
        paint(im, polygon(outer + inner[::-1]), (226, 180, 255), (120, 60, 220), 10, 118)
    paint(im, cut(circle(64, 64, 22), circle(69, 70, 23.5)), (190, 130, 255), (120, 60, 210), 40, 80, 0.8)


# 列の並び。(名前, 描く関数, 光の色)
ICONS = (
    ("FireBall", draw_fire, (255, 96, 24)),
    ("WindCutter", draw_wind, (60, 220, 150)),
    ("IceLance", draw_ice, (70, 160, 255)),
    ("Thunder", draw_thunder, (255, 196, 40)),
    ("Holy", draw_holy, (255, 214, 120)),
    ("DarkOrb", draw_dark, (150, 70, 255)),
)


def main():
    atlas = Image.new("RGBA", (TILE * COLS, TILE * ROWS), (0, 0, 0, 0))
    for column, (name, draw, glow) in enumerate(ICONS):
        image = Image.new("RGBA", (BIG, BIG), (0, 0, 0, 0))
        draw(image)
        for level in range(1, ROWS + 1):
            atlas.paste(finish(image, glow, level), (TILE * column, TILE * (level - 1)))
        print("drew", name)
    atlas.save(OUT, optimize=False)
    print("wrote", os.path.relpath(OUT, GAME))


if __name__ == "__main__":
    main()
