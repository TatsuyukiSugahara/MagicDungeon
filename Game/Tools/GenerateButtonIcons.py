#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
操作ガイド(Game/Docs/11_UI改装設計.md §13)の画像を描く。標準ライブラリだけ。GenerateTitleBanner.py の PNG 書き出しを使う。

  python Game/Tools/GenerateButtonIcons.py
    -> Game/Assets/MagicDungeon/UI/md_buttons.png (384x64。64x64 のセルが横に 6 つ。左から A・B・X・Y・メニュー・R2)
    -> Game/Assets/MagicDungeon/UI/md_keycap.png  (64x64。キーキャップ。四辺 20 px を端として 9 スライスで伸ばす)

パッドのボタンは、白い縁の丸に色の面(A=緑 / B=赤 / X=青 / Y=黄 / メニュー=灰)と白い文字(R2 は暗い灰)。
再実行で同じバイト列になる。
"""
import math
import os

from GenerateTitleBanner import GAME, write_png

OUT_BUTTONS = os.path.join(GAME, "Assets", "MagicDungeon", "UI", "md_buttons.png")
OUT_KEYCAP = os.path.join(GAME, "Assets", "MagicDungeon", "UI", "md_keycap.png")

CELL = 64
CELLS = 6
COLORS = [(46, 168, 84), (214, 60, 54), (60, 120, 218), (226, 178, 40), (92, 96, 108), (70, 74, 86)]
WHITE = (255, 255, 255)

# 文字の線(セルの中心を原点とした座標。折れ線)
GLYPHS = [
    [[(-9, 10), (0, -11), (9, 10)], [(-5, 3), (5, 3)]],                                              # A
    [[(-7, -11), (-7, 11)], [(-7, -11), (3, -11), (8, -6), (3, -1), (-7, -1)],
     [(-7, -1), (4, -1), (9, 5), (4, 11), (-7, 11)]],                                                # B
    [[(-9, -10), (9, 10)], [(9, -10), (-9, 10)]],                                                    # X
    [[(-9, -11), (0, 0)], [(9, -11), (0, 0)], [(0, 0), (0, 11)]],                                    # Y
    [[(-11, -8), (11, -8)], [(-11, 0), (11, 0)], [(-11, 8), (11, 8)]],                               # メニュー(≡)
    [[(-13, 10), (-13, -10), (-6, -10), (-3, -7), (-3, -3), (-6, 0), (-13, 0)], [(-7, 0), (-2, 10)],
     [(2, -6), (4, -9), (7, -10), (10, -9), (12, -6), (12, -3), (2, 10), (13, 10)]],                  # R2
]
STROKE = 2.4   # 線の太さの半分


def seg_dist(px, py, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay
    t = max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy)))
    return math.hypot(px - (ax + t * dx), py - (ay + t * dy))


def glyph_dist(index, x, y):
    best = 1e9
    for line in GLYPHS[index]:
        for i in range(len(line) - 1):
            best = min(best, seg_dist(x, y, line[i][0], line[i][1], line[i + 1][0], line[i + 1][1]))
    return best


def mix(a, b, t):
    return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))


def buttons_shade(px, py):
    cell = int(px // CELL)
    if not (0 <= cell < CELLS):
        return (0, 0, 0, 0)
    x = px - cell * CELL - CELL / 2.0
    y = py - CELL / 2.0
    r = math.hypot(x, y)
    if r > 30.0:
        return (0, 0, 0, 0)
    if glyph_dist(cell, x, y) < STROKE:
        return WHITE + (255,)
    base = COLORS[cell]
    if r > 27.0:
        return WHITE + (255,)                                  # 白い縁
    if r > 25.0:
        return tuple(c * 0.35 for c in base) + (255,)          # 縁の内側の暗い線
    t = (y + 25.0) / 50.0                                      # 上が明るく、下が暗い
    face = mix(tuple(min(255.0, c * 1.15) for c in base), tuple(c * 0.62 for c in base), t)
    return face + (255,)


def rounded_dist(px, py, w, h, radius):
    """角丸の長方形の外側への距離(内側は負)"""
    cx, cy = w / 2.0, h / 2.0
    qx = abs(px - cx) - (cx - radius)
    qy = abs(py - cy) - (cy - radius)
    return math.hypot(max(qx, 0.0), max(qy, 0.0)) + min(max(qx, qy), 0.0) - radius


def keycap_shade(px, py):
    w = h = CELL
    # 下に 4 px ずらした影の板(キーの厚み)の上に、面を重ねる
    face_d = rounded_dist(px, py - 0.0, w, h - 4, 12)
    base_d = rounded_dist(px, py - 4.0, w, h - 4, 12)
    if face_d < 0:
        if face_d > -2.0:
            return (70, 66, 60, 255)                           # 面の縁
        t = py / (h - 4.0)
        return mix((246, 243, 236), (214, 209, 198), t) + (255,)
    if base_d < 0:
        return (60, 56, 52, 255) if base_d > -2.0 else (110, 104, 96, 255)
    return (0, 0, 0, 0)


def main():
    write_png(OUT_BUTTONS, CELL * CELLS, CELL, buttons_shade)
    write_png(OUT_KEYCAP, CELL, CELL, keycap_shade)


if __name__ == "__main__":
    main()
