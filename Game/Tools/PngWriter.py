#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
画像を描くスクリプトが共有する PNG の書き出し(標準ライブラリだけ)。

write_png(path, w, h, shader): shader(x, y) が返す (r, g, b, a) を、1 画素あたり 3 x 3 点で平均して書く。
メタデータを付けないので、同じ shader なら同じバイト列になる。
"""
import os
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
GAME = os.path.dirname(HERE)

SS = 3   # スーパーサンプリングの倍率(一辺あたり)


def png_chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xffffffff)


def write_png(path, w, h, shader):
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        for x in range(w):
            acc = [0.0, 0.0, 0.0, 0.0]
            for sy in range(SS):
                for sx in range(SS):
                    r, g, b, a = shader(x + (sx + 0.5) / SS, y + (sy + 0.5) / SS)
                    acc[0] += r * a
                    acc[1] += g * a
                    acc[2] += b * a
                    acc[3] += a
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
