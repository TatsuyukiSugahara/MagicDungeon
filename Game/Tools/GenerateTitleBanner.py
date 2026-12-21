#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
画面の見出しのバナー md_title_banner.png(256x80)と、小見出しの仕切り線 md_divider.png(256x16)を描く(Game/Docs/11_UI改装設計.md §12)。標準ライブラリだけ。

  python Game/Tools/GenerateTitleBanner.py   # Game/Assets/MagicDungeon/UI/md_title_banner.png

真鍮の 2 本線の縁(外 3 px・間 1 px・内 1 px)で囲んだ、両端が燕尾の赤いリボン。両端に赤い宝石を付ける。
左右 80 px を端として 9 スライスで横に伸ばす(中央は横方向に一様)。再実行で同じバイト列になる。
仕切り線は真鍮の細い 2 本線の両端に赤い菱形(左右 64 px を端として 9 スライスで伸ばす)。
"""
import math
import os
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
GAME = os.path.dirname(HERE)
OUT = os.path.join(GAME, "Assets", "MagicDungeon", "UI", "md_title_banner.png")
OUT_DIVIDER = os.path.join(GAME, "Assets", "MagicDungeon", "UI", "md_divider.png")

W, H = 256, 80
SS = 3

BRASS = (176, 138, 74)
GAP = (7, 6, 5)
RED_TOP = (156, 36, 40)
RED_BOTTOM = (86, 16, 22)
GEM = (230, 70, 64)

# 左半分の輪郭(右は鏡写し)。両端は燕尾(中ほどが内側へ切れ込む)
LEFT_POLY = [(40, 12), (10, 12), (26, 40), (10, 68), (40, 68)]


def mirror_poly():
    right = [(W - x, y) for x, y in reversed(LEFT_POLY)]
    return LEFT_POLY + right


POLY = mirror_poly()


def seg_dist(px, py, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay
    t = max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy)))
    return math.hypot(px - (ax + t * dx), py - (ay + t * dy))


def inside(px, py):
    c = False
    n = len(POLY)
    for i in range(n):
        ax, ay = POLY[i]
        bx, by = POLY[(i + 1) % n]
        if (ay > py) != (by > py) and px < (bx - ax) * (py - ay) / (by - ay) + ax:
            c = not c
    return c


def edge_dist(px, py):
    n = len(POLY)
    return min(seg_dist(px, py, *POLY[i], *POLY[(i + 1) % n]) for i in range(n))


def lerp(a, b, t):
    return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))


def diamond(px, py, cx, cy, r):
    return abs(px - cx) + abs(py - cy) <= r


def shade(px, py):
    """(r, g, b, a) を返す。px, py は画素中心の座標"""
    if inside(px, py):
        d = edge_dist(px, py)
        # 宝石(両端の切れ込みの手前)
        for cx in (46, W - 46):
            if diamond(px, py, cx, 40, 8):
                rim = 8 - (abs(px - cx) + abs(py - 40))
                if rim < 1.5:
                    return BRASS + (255,)
                hi = 1.0 if (px < cx and py < 40) else 0.0
                return lerp(GEM, (255, 190, 170), 0.5 * hi) + (255,)
        # 縁: 外 3 px の真鍮(上が明るく下が暗い)、間 1 px の溝、内 1 px の真鍮
        if d < 3.0:
            k = 1.0 + 0.2 * (1.0 - 2.0 * (py - 12) / 56.0)
            return tuple(min(255, c * k) for c in BRASS) + (255,)
        if d < 4.0:
            return GAP + (255,)
        if d < 5.0:
            return tuple(c * 0.85 for c in BRASS) + (255,)
        t = (py - 12) / 56.0
        base = lerp(RED_TOP, RED_BOTTOM, max(0.0, min(1.0, t)))
        if d < 7.0:  # 内側の縁にそった暗がり
            base = lerp(base, (40, 6, 10), 0.35 * (7.0 - d) / 2.0)
        return base + (255,)
    # 影: 少し下にずらした輪郭の外側へにじむ
    d = edge_dist(px, py - 3)
    if d < 6.0 and py > 12:
        return (0, 0, 0, int(110 * (1.0 - d / 6.0)))
    return (0, 0, 0, 0)


def png_chunk(kind, data):
    body = kind + data
    return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)


def write_png(path, w, h, shader):
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        for x in range(w):
            acc = [0.0, 0.0, 0.0, 0.0]
            for sy in range(SS):
                for sx in range(SS):
                    r, g, b, a = shader(x + (sx + 0.5) / SS, y + (sy + 0.5) / SS)
                    acc[0] += r * a; acc[1] += g * a; acc[2] += b * a; acc[3] += a
            n = SS * SS
            if acc[3] > 0:
                raw += bytes((int(acc[0] / acc[3] + 0.5), int(acc[1] / acc[3] + 0.5), int(acc[2] / acc[3] + 0.5), int(acc[3] / n + 0.5)))
            else:
                raw += bytes((0, 0, 0, 0))
    header = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    png = (b"\x89PNG\r\n\x1a\n" + png_chunk(b"IHDR", header)
           + png_chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + png_chunk(b"IEND", b""))
    with open(path, "wb") as f:
        f.write(png)
    print("wrote", os.path.relpath(path, GAME))


def divider_shade(px, py):
    """仕切り線(256x16)。両端に赤い菱形、その間に真鍮の 2 本線"""
    for cx in (12, W - 12):
        dist = abs(px - cx) + abs(py - 8)
        if dist <= 7.0:
            if dist > 5.5:
                return BRASS + (255,)
            return lerp(GEM, (255, 190, 170), 0.5 if (px < cx and py < 8) else 0.0) + (255,)
    if 22 <= px <= W - 22:
        if 6.0 <= py < 7.5:
            return BRASS + (255,)
        if 8.5 <= py < 9.5:
            return tuple(c * 0.6 for c in BRASS) + (255,)
    return (0, 0, 0, 0)


def main():
    write_png(OUT, W, H, shade)
    write_png(OUT_DIVIDER, W, 16, divider_shade)


if __name__ == "__main__":
    main()
