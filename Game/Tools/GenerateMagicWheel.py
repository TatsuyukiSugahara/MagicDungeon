#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
HUD の魔法ホイール(Game/Docs/11_UI改装設計.md §15)の画像を描く。標準ライブラリだけ。GenerateTitleBanner.py の PNG 書き出しを使う。

  python Game/Tools/GenerateMagicWheel.py
    -> Game/Assets/MagicDungeon/UI/md_wheel_ring.png   (256x256。スロットを結ぶ真鍮の輪。スロットの間に赤い石の飾り)
    -> Game/Assets/MagicDungeon/UI/md_slot_sel.png     (128x128。選択中のスロットの丸。真鍮の 2 本線と真鍮の地)
    -> Game/Assets/MagicDungeon/UI/md_slot_glow.png    (128x128。選択中のスロットの後ろの光。白で、色は UI の color で付ける)
    -> Game/Assets/MagicDungeon/UI/md_wheel_marker.png (48x32。選択中のスロットを上から指す真鍮の三角)
    -> Game/Assets/MagicDungeon/UI/md_disc.png         (64x64。白い円。再使用待ちの暗幕に使う)

選んでいないスロットの丸は md_level.png(GenerateUiFrames.py)を使う。再実行で同じバイト列になる。
"""
import math
import os

from GenerateTitleBanner import GAME, write_png

UI_DIR = os.path.join(GAME, "Assets", "MagicDungeon", "UI")

BRASS = (176, 138, 74)
BRASS_FILL = (160, 124, 64)
GAP = (7, 6, 5)
RED = (190, 44, 44)
WHITE = (255, 255, 255)

RING_SIZE = 256
RING_RADIUS = 116.0   # 輪の線の中心の半径 [px](C++ の WHEEL_RING_LINE_RATE = 116 / 128 と合わせる)


def mix(a, b, t):
    return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))


def ring_shade(px, py):
    """スロットを結ぶ輪。外 2.5 px の真鍮・溝 1 px・内 1 px の真鍮。上を 0 度として 60・180・300 度に菱形の飾り"""
    c = RING_SIZE / 2.0
    x, y = px - c, py - c
    r = math.hypot(x, y)
    # 飾り(スロットの間): 真鍮の菱形の中に赤い石
    for deg in (60.0, 180.0, 300.0):
        a = math.radians(deg)
        cx, cy = math.sin(a) * RING_RADIUS, -math.cos(a) * RING_RADIUS
        # 輪の接線方向に長い菱形
        tx, ty = math.cos(a), math.sin(a)
        u = (x - cx) * tx + (y - cy) * ty
        v = (x - cx) * (-ty) + (y - cy) * tx
        d = abs(u) / 9.0 + abs(v) / 6.0
        if d <= 1.0:
            if d <= 0.5:
                return mix(RED, (255, 150, 140), max(0.0, 0.5 - v / 6.0) * 0.6) + (255,)
            if d <= 0.62:
                return GAP + (255,)
            return BRASS + (255,)
    dr = r - RING_RADIUS
    if 0.0 <= dr < 2.5:
        k = 1.08 if y < 0 else 0.86
        return tuple(min(255, ch * k) for ch in BRASS) + (255,)
    if -1.0 <= dr < 0.0:
        return GAP + (200,)
    if -2.0 <= dr < -1.0:
        return tuple(ch * 0.85 for ch in BRASS) + (255,)
    return (0, 0, 0, 0)


def slot_sel_shade(px, py):
    """選択中のスロット: 外 4 px の明るい真鍮・溝 1.5 px・内 2 px の真鍮・中は上が明るい真鍮の地"""
    c = 64.0
    x, y = px - c, py - c
    r = math.hypot(x, y)
    edge = 62.0 - r
    if edge < 0:
        return (0, 0, 0, 0)
    if edge < 4.0:
        k = 1.22 if y < 0 else 0.92
        return tuple(min(255, ch * k) for ch in BRASS) + (255,)
    if edge < 5.5:
        return GAP + (255,)
    if edge < 7.5:
        return tuple(min(255, ch * 1.1) for ch in BRASS) + (255,)
    t = (y + 55.0) / 110.0
    return mix(tuple(min(255, ch * 1.12) for ch in BRASS_FILL), tuple(ch * 0.78 for ch in BRASS_FILL), t) + (255,)


def glow_shade(px, py):
    """中心から外へ薄くなる光(縁の近くでいったん少し明るい輪)"""
    r = math.hypot(px - 64.0, py - 64.0) / 64.0
    if r >= 1.0:
        return (0, 0, 0, 0)
    a = (1.0 - r) ** 1.6 + 0.35 * math.exp(-((r - 0.62) / 0.08) ** 2)
    return WHITE + (min(255, a * 255),)


def marker_shade(px, py):
    """下を指す三角(頂点 (24, 28)、上辺 y = 4)。暗い縁 2 px と、上が明るい真鍮"""
    # 三角の内側への距離
    ax, ay, bx, by, cx, cy = 4.0, 4.0, 44.0, 4.0, 24.0, 28.0

    def side(x0, y0, x1, y1):
        nx, ny = y1 - y0, -(x1 - x0)
        ln = math.hypot(nx, ny)
        return ((px - x0) * nx + (py - y0) * ny) / ln

    d = min(-side(ax, ay, bx, by), -side(bx, by, cx, cy), -side(cx, cy, ax, ay))
    if d < 0:
        return (0, 0, 0, 0)
    if d < 2.0:
        return GAP + (255,)
    t = (py - 4.0) / 24.0
    return mix(tuple(min(255, ch * 1.25) for ch in BRASS), tuple(ch * 0.8 for ch in BRASS), t) + (255,)


def disc_shade(px, py):
    return WHITE + (255,) if math.hypot(px - 32.0, py - 32.0) <= 31.0 else (0, 0, 0, 0)


def main():
    write_png(os.path.join(UI_DIR, "md_wheel_ring.png"), RING_SIZE, RING_SIZE, ring_shade)
    write_png(os.path.join(UI_DIR, "md_slot_sel.png"), 128, 128, slot_sel_shade)
    write_png(os.path.join(UI_DIR, "md_slot_glow.png"), 128, 128, glow_shade)
    write_png(os.path.join(UI_DIR, "md_wheel_marker.png"), 48, 32, marker_shade)
    write_png(os.path.join(UI_DIR, "md_disc.png"), 64, 64, disc_shade)


if __name__ == "__main__":
    main()
