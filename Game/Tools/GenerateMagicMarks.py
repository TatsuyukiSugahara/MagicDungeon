#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
魔法が壁に残す痕の画像を作る(Game/Docs/07_魔法エフェクト設計.md §11)。標準ライブラリだけ。

  python Game/Tools/GenerateMagicMarks.py
    -> Assets/MagicDungeon/Effects/Textures/mark_fire.png     (焦げ。放射状にむらのある煤と、飛び散った粒)
    -> Assets/MagicDungeon/Effects/Textures/mark_ice.png      (霜。枝の付いた氷の針)
    -> Assets/MagicDungeon/Effects/Textures/mark_dark.png     (侵食。渦を巻く黒紫の染み)
    -> Assets/MagicDungeon/Effects/Textures/mark_wind.png     (切り傷 3 本。暗い溝と、欠けた明るい縁)
    -> Assets/MagicDungeon/Effects/Textures/mark_thunder.png  (枝分かれした放電の焦げ)

どれも 256x256・色付き・背景は透明。端は必ず透明にする(デカールの箱の縁が見えないように)。
乱数は種を固定するので、再実行で同じバイト列になる。
"""
import math
import os
import random

from PngWriter import GAME, write_png

TEX = os.path.join(GAME, "Assets", "MagicDungeon", "Effects", "Textures")
N = 256


def clamp01(v):
    return min(1.0, max(0.0, v))


def smooth(a, b, v):
    t = clamp01((v - a) / (b - a))
    return t * t * (3.0 - 2.0 * t)


def mix(a, b, t):
    return tuple(x + (y - x) * t for x, y in zip(a, b))


class Noise:
    """格子の値を補間したノイズ。period を渡すと x 方向に繰り返す(角度に使う)"""

    def __init__(self, seed):
        rnd = random.Random(seed)
        self.table = [rnd.random() for _ in range(4096)]

    def lattice(self, x, y):
        return self.table[(x * 73 + y * 1171 + ((x * y) & 31) * 389) & 4095]

    def at(self, x, y, period=0):
        ix, iy = math.floor(x), math.floor(y)
        fx, fy = x - ix, y - iy
        fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
        x0, x1 = (ix % period, (ix + 1) % period) if period else (ix, ix + 1)
        a = self.lattice(x0, iy) * (1 - fx) + self.lattice(x1, iy) * fx
        b = self.lattice(x0, iy + 1) * (1 - fx) + self.lattice(x1, iy + 1) * fx
        return a * (1 - fy) + b * fy

    def fbm(self, x, y, octaves=4):
        total, amp, norm = 0.0, 1.0, 0.0
        for i in range(octaves):
            total += self.at(x * 2 ** i + 17 * i, y * 2 ** i + 31 * i) * amp
            norm += amp
            amp *= 0.5
        return total / norm


def draw_segments(segments):
    """線分 (x0, y0, x1, y1, 太さ0, 太さ1, 濃さ) を、縁を 1 画素ぼかして重ねた濃さの表を返す"""
    buf = [[0.0] * N for _ in range(N)]
    for x0, y0, x1, y1, w0, w1, power in segments:
        pad = max(w0, w1) + 2
        dx, dy = x1 - x0, y1 - y0
        length2 = max(1e-6, dx * dx + dy * dy)
        for y in range(max(0, int(min(y0, y1) - pad)), min(N, int(max(y0, y1) + pad) + 1)):
            for x in range(max(0, int(min(x0, x1) - pad)), min(N, int(max(x0, x1) + pad) + 1)):
                px, py = x + 0.5, y + 0.5
                t = clamp01(((px - x0) * dx + (py - y0) * dy) / length2)
                d = math.hypot(px - x0 - dx * t, py - y0 - dy * t)
                a = clamp01(w0 + (w1 - w0) * t - d + 0.5) * power
                if a > buf[y][x]:
                    buf[y][x] = a
    return buf


def write(name, pixel):
    """pixel(x, y, u, v, r) -> (rgb 0..1, 濃さ)。u, v は中心が 0・端が ±1"""
    image = []
    for y in range(N):
        row = []
        for x in range(N):
            u, v = (x + 0.5) / N * 2 - 1, (y + 0.5) / N * 2 - 1
            r = math.hypot(u, v)
            rgb, a = pixel(x, y, u, v, r)
            a = clamp01(a) * (1.0 - smooth(0.90, 0.99, max(abs(u), abs(v))))
            row.append(tuple(255.0 * clamp01(c) for c in rgb) + (255.0 * a,))
        image.append(row)
    write_png(os.path.join(TEX, name), N, N, lambda px, py: image[int(py)][int(px)])


def fire():
    noise = Noise(11)
    rnd = random.Random(12)
    specks = []
    for _ in range(46):                                   # 飛び散った煤。外ほど小さく、外向きに伸びる
        ang, dist = rnd.uniform(0, math.tau), rnd.uniform(0.55, 0.92)
        size, stretch = rnd.uniform(0.8, 2.6) * (1.25 - dist), rnd.uniform(2, 9)
        x, y = 128 + 128 * dist * math.cos(ang), 128 + 128 * dist * math.sin(ang)
        specks.append((x, y, x + stretch * math.cos(ang), y + stretch * math.sin(ang), size, size * 0.3, rnd.uniform(0.4, 0.8)))
    speck = draw_segments(specks)

    def pixel(x, y, u, v, r):
        ang = (math.atan2(v, u) / math.tau + 0.5)
        ray = noise.at(ang * 28, r * 1.3, 28) * 0.6 + noise.at(ang * 64, r * 2.2 + 9, 64) * 0.4     # 放射状の筋
        blot = noise.fbm(u * 3.2 + 8, v * 3.2 + 8)
        reach = 0.60 + 0.55 * ray + 0.24 * (blot - 0.5)
        soot = 1.0 - smooth(reach * 0.45, reach, r)
        core = 1.0 - smooth(0.16, 0.60, r + (blot - 0.5) * 0.35)
        grain = 0.80 + 0.40 * (noise.fbm(u * 14 + 40, v * 14 + 40, 3) - 0.5)
        rgb = mix((0.105, 0.062, 0.040), (0.022, 0.018, 0.017), core)                                # 縁は焦げ茶、芯は炭
        ash = core * smooth(0.60, 0.72, noise.fbm(u * 9 + 3, v * 9 + 70, 3))
        rgb = mix(rgb, (0.23, 0.205, 0.19), ash * 0.55)                                              # 芯に浮く灰
        return rgb, max(soot * grain * (0.84 + 0.16 * core), speck[y][x])
    write("mark_fire.png", pixel)


def ice():
    noise = Noise(21)
    rnd = random.Random(22)
    needles = []
    count = 13
    for i in range(count):                                # 芯から伸びる針。長短を混ぜ、途中から枝を出す
        ang = (i + rnd.uniform(-0.32, 0.32)) / count * math.tau
        length = rnd.uniform(48, 74) if i % 3 else rnd.uniform(88, 112)
        dx, dy = math.cos(ang), math.sin(ang)
        needles.append((128 + dx * 6, 128 + dy * 6, 128 + dx * length, 128 + dy * length, 5.2, 0.4, 1.0))
        for k in range(int(length / 13)):
            at = 20 + k * 12 + rnd.uniform(-2, 2)
            if at > length * 0.86:
                break
            twig = (length - at) * rnd.uniform(0.26, 0.42)
            for side in (-1, 1):
                a = ang + side * math.radians(rnd.uniform(48, 62))
                bx, by = 128 + dx * at, 128 + dy * at
                needles.append((bx, by, bx + math.cos(a) * twig, by + math.sin(a) * twig, 2.5, 0.2, 0.9))
    needle = draw_segments(needles)

    def pixel(x, y, u, v, r):
        blot = noise.fbm(u * 3.0 + 5, v * 3.0 + 5)
        fine = noise.fbm(u * 16 + 5, v * 16 + 30, 3)
        frost = (1.0 - smooth(0.26, 0.86, r + (blot - 0.5) * 0.75)) * (0.55 + 0.60 * fine)
        line = needle[y][x]
        rgb = mix((0.52, 0.78, 0.98), (0.96, 1.0, 1.0), clamp01(line * 0.9 + (fine - 0.45) * 0.9))
        return rgb, max(frost * 0.88, line)
    write("mark_ice.png", pixel)


def dark():
    noise = Noise(31)

    def pixel(x, y, u, v, r):
        ang = math.atan2(v, u)
        swirl = ((ang + 4.2 * r) / math.tau) % 1.0                                                   # 外ほど遅れる渦
        blot = noise.fbm(u * 4 + 12, v * 4 + 12)
        wave = 0.5 + 0.5 * math.sin(swirl * math.tau * 5 + (blot - 0.5) * 3.0)                       # 5 本の腕
        arm = wave ** 1.5 * (0.70 + 0.55 * noise.at(swirl * 9, 4.0, 9))
        reach = 0.40 + 0.46 * arm + 0.20 * (blot - 0.5)
        body = 1.0 - smooth(reach * 0.74, reach, r)
        edge = math.exp(-((r - reach * 0.84) / 0.05) ** 2)                                           # 染みの縁に残る紫
        flow = smooth(0.62, 0.95, noise.at(swirl * 23, r * 2.5 + 2, 23)) * smooth(0.10, 0.30, r)     # 中へ吸い込まれる筋
        rgb = mix((0.040, 0.016, 0.068), (0.56, 0.20, 0.90), clamp01(edge * 0.85 + flow * 0.50))
        return rgb, body * (0.82 + 0.16 * blot)
    write("mark_dark.png", pixel)


def wind():
    noise = Noise(41)
    cuts = ((-0.34, 0.74, 0.050), (0.02, 0.93, 0.066), (0.36, 0.66, 0.044))                          # 中心の高さ・半分の長さ・深さ

    def pixel(x, y, u, v, r):
        s, c = math.sin(math.radians(-24)), math.cos(math.radians(-24))
        a, b = u * c - v * s, u * s + v * c                                                          # 斜めに走らせる
        shadow, chip = 0.0, 0.0
        for center, half, depth in cuts:
            t = (a - 0.05 * center) / half
            if abs(t) >= 1.0:
                continue
            width = depth * (1.0 - t * t) ** 0.8 * (0.72 + 0.56 * noise.at(a * 22 + center * 50, 3))
            d = b - (center + 0.13 * (1.0 - t * t))                                                  # 弓なり
            shadow = max(shadow, 1.0 - smooth(width * 0.55, width, abs(d)))
            rough = noise.at(a * 34 + 9, center * 90 + d * 20)
            chip = max(chip, smooth(width * 0.4, width * 0.9, d) * (1.0 - smooth(width * 1.1, width * (1.4 + 1.1 * rough), d)))
        rgb = mix((0.78, 0.80, 0.72), (0.035, 0.045, 0.040), shadow)
        return rgb, max(shadow * 0.93, chip * 0.75)
    write("mark_wind.png", pixel)


def thunder():
    noise = Noise(51)
    rnd = random.Random(52)
    segments = []

    def grow(x, y, ang, length, width, depth):
        steps = max(2, int(length / 9))
        for i in range(steps):
            heading = ang + rnd.uniform(-0.62, 0.62)
            nx, ny = x + math.cos(heading) * length / steps, y + math.sin(heading) * length / steps
            w1 = width * (1.0 - 0.72 / steps)
            segments.append((x, y, nx, ny, width, w1, 0.96))
            if depth > 0 and rnd.random() < 0.52:
                grow(nx, ny, ang + rnd.choice((-1, 1)) * rnd.uniform(0.45, 0.95), length * (1 - i / steps) * 0.62, w1 * 0.62, depth - 1)
            x, y, width = nx, ny, w1

    count = 8
    for i in range(count):
        ang = (i + rnd.uniform(-0.3, 0.3)) / count * math.tau
        grow(128 + math.cos(ang) * 6, 128 + math.sin(ang) * 6, ang, rnd.uniform(70, 112), 3.0, 3)
    bolt = draw_segments(segments)
    halo = draw_segments([(a, b, c, d, w0 + 4.0, w1 + 4.0, 1.0) for a, b, c, d, w0, w1, _ in segments if max(w0, w1) > 1.0])

    def pixel(x, y, u, v, r):
        blot = noise.fbm(u * 4 + 2, v * 4 + 2)
        core = 1.0 - smooth(0.05, 0.30, r + (blot - 0.5) * 0.3)
        line = max(bolt[y][x], core * 0.92)
        burn = halo[y][x] * (0.20 + 0.36 * blot) * (1.0 - smooth(0.4, 0.95, r))
        return mix((0.20, 0.115, 0.05), (0.030, 0.022, 0.020), line), max(line, burn)
    write("mark_thunder.png", pixel)


if __name__ == "__main__":
    fire()
    ice()
    dark()
    wind()
    thunder()
