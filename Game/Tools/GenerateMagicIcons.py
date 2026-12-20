#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
魔法のアイコン 6 枚を 1 枚のアトラスに描く(Game/Docs/11_UI改装設計.md §11)。

  python Game/Tools/GenerateMagicIcons.py   # Game/Assets/MagicDungeon/UI/md_icons.png へ書き出す

3 列 × 2 行、1 枚 128 × 128 px(全体 384 × 256)。並びは Magic.json の順:
  上段: FireBall(炎の玉)・WindCutter(風の刃)・IceLance(氷の槍)
  下段: Thunder(稲妻)・Holy(光の星)・DarkOrb(闇の球)
(画面側の対応は Application/UI/MagicDungeonScreens.cpp の MagicIconIndex)。

属性色の暗い地(角丸)に、明るい記号を置き、記号の外へ弱い発光と暗い縁を付ける。
GPT 系の生成画像が届いたら、同じ並びのアトラスで差し替えられる(コードは変えない)。
標準ライブラリだけで PNG を書き、乱数を使わないので、再実行しても同じバイト列になる。
"""
import math
import os
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
GAME = os.path.dirname(HERE)
OUT = os.path.join(GAME, "Assets", "MagicDungeon", "UI", "md_icons.png")

TILE = 128          # 1 枚の一辺 [px]
COLS = 3
ROWS = 2
SS = 3              # スーパーサンプリングの倍率(一辺あたり)
SYMBOL_SCALE = 0.86 # 記号を地に対して小さくする(1 より小さいと縮む。座標を割る)
TILE_RADIUS = 0.22  # 地の角丸(-1〜1 の座標での半径)
GLOW_RADIUS = 7     # 発光のぼかし半径 [px]
GLOW_GAIN = 1.6     # 発光の強さ
OUTLINE_RADIUS = 2  # 暗い縁の太さ [px]


def mix(a, b, t):
    t = min(max(t, 0.0), 1.0)
    return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t)


# ---------------------------------------------------------------- 記号(座標は -1〜1、y は下向き)
# 返り値は (r, g, b) か None(記号なし)。

def flame_inside(x, y, cx, cy, s, sway):
    x = (x - cx) / s
    y = (y - cy) / s
    if x * x + (y - 0.25) ** 2 <= 0.25:
        return True
    if -0.8 <= y <= 0.25:
        t = (y + 0.8) / 1.05
        offset = sway * (1.0 - t) ** 1.5
        return abs(x - offset) <= 0.5 * t ** 1.4
    return False


def symbol_fire(x, y):
    # 外側 → 中 → 芯の順に重ねる(内側が優先)
    color = None
    if flame_inside(x, y, 0.0, 0.04, 0.95, 0.22):
        color = mix((235, 70, 20), (255, 130, 30), (y + 0.8) / 1.6)
    if flame_inside(x, y, 0.0, 0.16, 0.66, 0.14):
        color = mix((255, 150, 35), (255, 205, 70), (y + 0.4) / 1.0)
    if flame_inside(x, y, 0.0, 0.30, 0.36, 0.06):
        color = mix((255, 225, 110), (255, 250, 200), (y + 0.1) / 0.7)
    return color


def symbol_wind(x, y):
    in_a = (x ** 2 + y ** 2) <= 0.78 ** 2
    in_b = ((x - 0.32) ** 2 + (y + 0.12) ** 2) <= 0.66 ** 2
    if in_a and not in_b:
        return mix((245, 255, 250), (120, 225, 165), (y + 0.7) / 1.4)
    # 渦の弧 2 本(三日月の内側)
    dx = x - 0.10
    dy = y - 0.02
    r = math.hypot(dx, dy)
    angle = math.degrees(math.atan2(dy, dx))
    if abs(r - 0.36) <= 0.035 and (angle > 95.0 or angle < -150.0 or angle > 140.0):
        return (205, 255, 228)
    if abs(r - 0.18) <= 0.03 and -70.0 < angle < 150.0:
        return (205, 255, 228)
    return None


def symbol_ice(x, y):
    k = 0.70710678
    a = x * k - y * k      # 軸(右上向き)に沿った位置
    b = x * k + y * k      # 軸に直交
    if -0.50 <= a <= 0.30:
        half = 0.17
    elif a > 0.30:
        half = 0.17 * (0.92 - a) / 0.62
    else:
        half = 0.17 * (a + 0.88) / 0.38
    inside_blade = (-0.88 <= a <= 0.92) and abs(b) <= half
    # 柄の代わりに、槍の根元に小さな氷の欠片を 2 つ添える
    shard = (abs(a + 0.55) <= 0.20 and abs(b) <= 0.36 * (1.0 - abs(a + 0.55) / 0.20)) and abs(b) >= 0.17
    if not (inside_blade or shard):
        return None
    if shard and not inside_blade:
        return (200, 240, 255)
    if abs(b) <= 0.018:
        return (70, 140, 215)
    if b < 0:
        return mix((215, 245, 255), (165, 225, 255), (a + 0.9) / 1.8)
    return mix((120, 195, 245), (80, 150, 225), (a + 0.9) / 1.8)


BOLT = [(0.18, -0.90), (-0.48, 0.10), (-0.06, 0.10), (-0.24, 0.90), (0.50, -0.18), (0.06, -0.18), (0.40, -0.90)]


def polygon_inside(px, py, poly):
    inside = False
    n = len(poly)
    for i in range(n):
        x1, y1 = poly[i]
        x2, y2 = poly[(i + 1) % n]
        if (y1 > py) != (y2 > py):
            if px < (x2 - x1) * (py - y1) / (y2 - y1) + x1:
                inside = not inside
    return inside


def symbol_thunder(x, y):
    if not polygon_inside(x, y, BOLT):
        return None
    return mix((255, 248, 150), (255, 175, 35), (y + 0.9) / 1.8)


def star_inside(x, y, radius, power):
    return abs(x) ** power + abs(y) ** power <= radius ** power


def symbol_holy(x, y):
    r = math.hypot(x, y)
    if abs(r - 0.66) <= 0.025:
        return (255, 215, 110)
    color = None
    if star_inside(x, y, 0.92, 0.55):
        color = mix((255, 255, 240), (255, 205, 95), r / 0.9)
    k = 0.70710678
    if star_inside((x + y) * k, (y - x) * k, 0.50, 0.55):
        color = mix((255, 255, 250), (255, 232, 150), r / 0.5)
    return color


def symbol_dark(x, y):
    # 軌道(傾けた楕円。奥側は球の後ろ、手前側は球の前)
    ang = math.radians(-24.0)
    ca, sa = math.cos(ang), math.sin(ang)
    ex = x * ca - y * sa
    ey = x * sa + y * ca
    e = math.hypot(ex / 0.98, ey / 0.30)
    ring = abs(e - 1.0) <= 0.10
    ring_color = mix((140, 80, 215), (215, 150, 255), (ex + 1.0) / 2.0)

    orb_r = math.hypot(x, y - 0.02)
    in_orb = orb_r <= 0.56
    if in_orb:
        if ring and ey > 0:
            return ring_color
        color = mix((16, 6, 30), (150, 70, 215), (orb_r / 0.56) ** 3)
        # ハイライト
        if math.hypot((x + 0.20) / 0.13, (y + 0.22) / 0.08) <= 1.0:
            color = (225, 190, 255)
        return color
    if ring:
        return ring_color
    return None


# 並び順(アトラスの左上から右へ、上から下へ)。(記号の関数, 地の中心色, 地の外側色, 発光色)
ICONS = [
    ("FireBall",   symbol_fire,    (92, 34, 18),  (34, 12, 8),   (255, 120, 30)),
    ("WindCutter", symbol_wind,    (24, 78, 58),  (9, 30, 24),   (120, 230, 170)),
    ("IceLance",   symbol_ice,     (28, 62, 104), (10, 24, 44),  (120, 200, 255)),
    ("Thunder",    symbol_thunder, (92, 76, 18),  (34, 28, 8),   (255, 220, 60)),
    ("Holy",       symbol_holy,    (92, 80, 52),  (34, 28, 18),  (255, 230, 140)),
    ("DarkOrb",    symbol_dark,    (62, 26, 96),  (20, 8, 34),   (170, 80, 230)),
]


# ---------------------------------------------------------------- 描画

def rounded_inside(x, y):
    """角丸の四角(-1〜1)の内側か"""
    limit = 1.0 - TILE_RADIUS
    dx = max(abs(x) - limit, 0.0)
    dy = max(abs(y) - limit, 0.0)
    return dx * dx + dy * dy <= TILE_RADIUS * TILE_RADIUS


def box_blur(values, radius):
    """TILE × TILE の配列(行の配列)を、半径 radius の箱でぼかす(縦横 1 回ずつ)"""
    size = TILE
    window = radius * 2 + 1
    tmp = [[0.0] * size for _ in range(size)]
    for y in range(size):
        row = values[y]
        acc = sum(row[min(max(i, 0), size - 1)] for i in range(-radius, radius + 1))
        for x in range(size):
            tmp[y][x] = acc / window
            acc += row[min(x + radius + 1, size - 1)] - row[max(x - radius, 0)]
    out = [[0.0] * size for _ in range(size)]
    for x in range(size):
        acc = sum(tmp[min(max(i, 0), size - 1)][x] for i in range(-radius, radius + 1))
        for y in range(size):
            out[y][x] = acc / window
            acc += tmp[min(y + radius + 1, size - 1)][x] - tmp[max(y - radius, 0)][x]
    return out


def render_icon(symbol, bg_center, bg_edge, glow):
    """128 × 128 の RGBA(行の配列。1 画素は 4 つの 0〜255)を返す"""
    sym_alpha = [[0.0] * TILE for _ in range(TILE)]
    sym_rgb = [[(0.0, 0.0, 0.0)] * TILE for _ in range(TILE)]
    tile_alpha = [[0.0] * TILE for _ in range(TILE)]
    samples = SS * SS

    for py in range(TILE):
        for px in range(TILE):
            sr = sg = sb = 0.0
            sc = 0
            tc = 0
            for sy in range(SS):
                for sx in range(SS):
                    u = ((px + (sx + 0.5) / SS) / TILE) * 2.0 - 1.0
                    v = ((py + (sy + 0.5) / SS) / TILE) * 2.0 - 1.0
                    if rounded_inside(u, v):
                        tc += 1
                    color = symbol(u / SYMBOL_SCALE, v / SYMBOL_SCALE)
                    if color is not None:
                        sr += color[0]
                        sg += color[1]
                        sb += color[2]
                        sc += 1
            tile_alpha[py][px] = tc / samples
            if sc:
                sym_alpha[py][px] = sc / samples
                sym_rgb[py][px] = (sr / sc, sg / sc, sb / sc)

    glow_map = box_blur(box_blur(sym_alpha, GLOW_RADIUS), GLOW_RADIUS)
    edge_map = box_blur(sym_alpha, OUTLINE_RADIUS)

    rows = []
    for py in range(TILE):
        row = []
        for px in range(TILE):
            u = ((px + 0.5) / TILE) * 2.0 - 1.0
            v = ((py + 0.5) / TILE) * 2.0 - 1.0
            # 地: 中心が明るく、外側が暗い。上に少しだけ明るい
            d = min(math.hypot(u, v) / 1.2, 1.0)
            color = mix(bg_center, bg_edge, d)
            color = mix(color, (255, 255, 255), max(0.0, -v) * 0.04)
            # 発光(記号の外へ)
            g = min(glow_map[py][px] * GLOW_GAIN, 1.0) * 0.75
            color = mix(color, glow, g)
            # 暗い縁
            e = min(edge_map[py][px] * 3.0, 1.0) * 0.7
            color = mix(color, (8, 6, 10), e)
            # 記号
            a = sym_alpha[py][px]
            if a > 0.0:
                color = mix(color, sym_rgb[py][px], a)
            alpha = tile_alpha[py][px]
            row.append((int(round(color[0])), int(round(color[1])), int(round(color[2])), int(round(alpha * 255))))
        rows.append(row)
    return rows


def png_chunk(kind, data):
    body = kind + data
    return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)


def main():
    width = TILE * COLS
    height = TILE * ROWS
    atlas = [[(0, 0, 0, 0)] * width for _ in range(height)]

    for index, (name, symbol, bg_center, bg_edge, glow) in enumerate(ICONS):
        col = index % COLS
        row = index // COLS
        pixels = render_icon(symbol, bg_center, bg_edge, glow)
        for y in range(TILE):
            atlas[row * TILE + y][col * TILE:(col + 1) * TILE] = pixels[y]
        print("drew", name)

    raw = bytearray()
    for y in range(height):
        raw.append(0)  # フィルタなし
        for r, g, b, a in atlas[y]:
            raw += bytes((r, g, b, a))

    header = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)  # 8 bit RGBA
    png = (b"\x89PNG\r\n\x1a\n"
           + png_chunk(b"IHDR", header)
           + png_chunk(b"IDAT", zlib.compress(bytes(raw), 9))
           + png_chunk(b"IEND", b""))

    with open(OUT, "wb") as f:
        f.write(png)
    print("wrote", os.path.relpath(OUT, GAME))


if __name__ == "__main__":
    main()
