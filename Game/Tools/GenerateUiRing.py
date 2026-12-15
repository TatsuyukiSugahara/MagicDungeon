#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
宝箱の長押しの円形ゲージに使う輪の画像を作る(Game/Docs/10_宝箱の長押し開封設計.md §2.3)。

  python Game/Tools/GenerateUiRing.py   # Game/Assets/MagicDungeon/UI/md_ring.png へ書き出す

白(RGB = 1)の輪で、形は透明度だけで表す(色は UICircleGaugeComponent の color で付ける)。
外径は画像いっぱい、太さは外径の 22%。縁は 1 画素ぶんなめらかにする。
標準ライブラリだけで PNG を書き、乱数を使わないので、再実行しても同じ画像になる。
"""
import math
import os
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
GAME = os.path.dirname(HERE)
OUT = os.path.join(GAME, "Assets", "MagicDungeon", "UI", "md_ring.png")

SIZE = 256              # 画像の一辺 [px]
OUTER_MARGIN = 2.0      # 外側の余白 [px](縁のなめらかさが切れないように)
THICKNESS_RATE = 0.22   # 輪の太さ(外径の半径に対する割合)


def ring_alpha(x, y):
    """画素 (x, y) の透明度 0〜255。外の縁と内の縁をそれぞれ 1 画素でなめらかにする"""
    center = SIZE * 0.5
    outer = center - OUTER_MARGIN
    inner = outer * (1.0 - THICKNESS_RATE)
    dist = math.hypot(x + 0.5 - center, y + 0.5 - center)
    a_outer = min(max(outer - dist + 0.5, 0.0), 1.0)
    a_inner = min(max(dist - inner + 0.5, 0.0), 1.0)
    return int(round(255.0 * a_outer * a_inner))


def png_chunk(kind, data):
    body = kind + data
    return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)


def main():
    rows = bytearray()
    for y in range(SIZE):
        rows.append(0)  # フィルタなし
        for x in range(SIZE):
            rows += bytes((255, 255, 255, ring_alpha(x, y)))

    header = struct.pack(">IIBBBBB", SIZE, SIZE, 8, 6, 0, 0, 0)  # 8 bit RGBA
    png = (b"\x89PNG\r\n\x1a\n"
           + png_chunk(b"IHDR", header)
           + png_chunk(b"IDAT", zlib.compress(bytes(rows), 9))
           + png_chunk(b"IEND", b""))

    with open(OUT, "wb") as f:
        f.write(png)
    print("wrote", os.path.relpath(OUT, GAME))


if __name__ == "__main__":
    main()
