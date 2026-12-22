#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
HUD の魔法ホイール(Game/Docs/11_UI改装設計.md §15・§17.3)の画像を描く。標準ライブラリだけ。PNG の書き出しは PngWriter.py を使う。

  python Game/Tools/GenerateMagicWheel.py
    -> Game/Assets/MagicDungeon/UI/md_wheel_ring.png   (256x256。スロットを結ぶ真鍮の細い線。スロットの丸に入る所は切る)
    -> Game/Assets/MagicDungeon/UI/md_slot_ring.png    (128x128。選んでいないスロットの丸。白い輪と透ける黒の地。輪の色は UI の color で付ける)
    -> Game/Assets/MagicDungeon/UI/md_slot_sel.png     (128x128。選択中のスロットの丸。暗い地と真鍮の輪)
    -> Game/Assets/MagicDungeon/UI/md_slot_glow.png    (128x128。選択中のスロットの後ろの光。白で、色は UI の color で付ける)
    -> Game/Assets/MagicDungeon/UI/md_burst_ring.png   (128x128。反応で広がる輪。中は透明で、色は UI の color で付ける)
    -> Game/Assets/MagicDungeon/UI/md_arc.png          (128x128。再使用待ちの弧に使う細い輪。色は UI の color で付ける)
    -> Game/Assets/MagicDungeon/UI/md_wheel_marker.png (48x32。選択中のスロットを上から指す細い山形)
    -> Game/Assets/MagicDungeon/UI/md_line_fade.png    (256x4。左が濃く、右へ消える細い線。白で、色は UI の color で付ける)
    -> Game/Assets/MagicDungeon/UI/md_line_both.png    (256x4。中央が濃く、両端へ消える細い線。同じく白)
    -> Game/Assets/MagicDungeon/UI/md_soft_shade.png   (128x128。文字の後ろに敷くぼけた暗がり。黒で、濃さは UI の color の a で決める)
    -> Game/Assets/MagicDungeon/UI/md_disc.png         (64x64。白い円。再使用待ちの暗幕に使う)

再実行で同じバイト列になる。
"""
import math
import os

from PngWriter import GAME, write_png

UI_DIR = os.path.join(GAME, "Assets", "MagicDungeon", "UI")

BRASS = (176, 138, 74)
BRASS_LIGHT = (236, 204, 142)
WHITE = (255, 255, 255)
CLEAR = (0, 0, 0, 0)

RING_SIZE = 256
RING_RADIUS = 116.0     # 輪の線の中心の半径 [px](C++ の WHEEL_RING_SIZE の 128 / 116 と合わせる)
RING_HALF_WIDTH = 0.8   # 線の太さの半分 [px]
RING_CUT_DEG = 24.3     # スロットの中心から左右へ、線を切る角度(直径 100 px の丸の縁。C++ の WHEEL_SLOT_SIZE_SIDE)

GLOW_PEAK = 0.62        # 光が一番明るい半径(画像の半幅に対する割合。直径 210 px で描くと、選択中の丸の縁に当たる)


def mix(a, b, t):
    return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))


def smoothstep(t):
    t = min(1.0, max(0.0, t))
    return t * t * (3.0 - 2.0 * t)


def ring_shade(px, py):
    """スロットを結ぶ線。スロットの間(60・180・300 度)で明るく、スロットへ向けて薄くする"""
    x, y = px - RING_SIZE / 2.0, py - RING_SIZE / 2.0
    if abs(math.hypot(x, y) - RING_RADIUS) > RING_HALF_WIDTH:
        return CLEAR
    a = math.atan2(x, -y)
    if abs(math.remainder(a, math.tau / 3.0)) < math.radians(RING_CUT_DEG):
        return CLEAR
    k = 0.5 - 0.5 * math.cos(3.0 * a)
    return mix(BRASS, BRASS_LIGHT, k * 0.5) + (110 + 120 * k,)


def slot_ring_shade(px, py):
    """選んでいないスロット: 白い輪 2 px と、縁へ向けて濃くなる黒の地"""
    r = math.hypot(px - 64.0, py - 64.0)
    if r > 62.0:
        return CLEAR
    if r > 60.0:
        return WHITE + (255,)
    return (8, 7, 7, 255 * (0.80 + 0.10 * smoothstep(r / 60.0)))   # 明るいエフェクトの上でも絵が沈まない濃さ


def slot_sel_shade(px, py):
    """選択中のスロット: 上が明るい真鍮の輪 3 px、内側に細い線、縁が少し温かい暗い地"""
    y = py - 64.0
    r = math.hypot(px - 64.0, y)
    if r > 62.5:
        return CLEAR
    if r > 59.5:
        return mix((255, 232, 180), BRASS, smoothstep((y + 62.0) / 110.0)) + (255,)
    if 55.4 < r < 56.4:
        return BRASS + (150,)
    return mix((12, 10, 9), (200, 150, 70), smoothstep((r - 34.0) / 26.0) * 0.22) + (222,)


def glow_shade(px, py):
    """丸の縁で一番明るく、外へ消える光(内側は丸に隠れるので薄くする)"""
    r = math.hypot(px - 64.0, py - 64.0) / 64.0
    if r >= 1.0:
        return CLEAR
    a = smoothstep((r - 0.45) / 0.17) if r < GLOW_PEAK else (1.0 - (r - GLOW_PEAK) / (1.0 - GLOW_PEAK)) ** 2.4
    return WHITE + (255 * a,)


def burst_ring_shade(px, py):
    """広がる輪: 外は鋭く、内側へやわらかく消える。中は透明(下の丸を暗くしない)"""
    d = math.hypot(px - 64.0, py - 64.0) - 60.0
    a = math.exp(-(d / 1.3) ** 2) if d > 0.0 else 0.90 * math.exp(-(d / 1.6) ** 2) + 0.10 * math.exp(-(d / 6.0) ** 2)
    return WHITE + (255 * a,) if a > 0.004 else CLEAR


def arc_shade(px, py):
    """再使用待ちの弧に使う輪(4 px。円形ゲージで切り出す)"""
    d = abs(math.hypot(px - 64.0, py - 64.0) - 60.0)
    return WHITE + (255,) if d <= 2.0 else CLEAR


def marker_shade(px, py):
    """下を指す細い山形(頂点 (24, 22))。両端へ消える"""
    x = abs(px - 24.0)
    d = py - 22.0 + x * 0.8
    if x > 17.0 or d < -3.4 or d > 0.0:
        return CLEAR
    return mix(BRASS_LIGHT, BRASS, x / 17.0) + (255 * (1.0 - smoothstep((x - 9.0) / 8.0)),)


def line_fade_shade(px, py):
    # 左端は 8 px かけて立ち上げる(描くときに両端がつながって補間され、右端に点が出るため)
    return WHITE + (255 * min(1.0, max(0.0, px - 1.0) / 8.0) * (1.0 - px / 256.0) ** 1.2,)


def line_both_shade(px, py):
    t = abs(px / 128.0 - 1.0)
    return WHITE + (255 * (1.0 - smoothstep((t - 0.35) / 0.65)),)


def soft_shade(px, py):
    """文字の後ろに敷くぼけた暗がり(楕円に伸ばして使う)。中央の 35% は一様で、縁へなめらかに消える"""
    r = math.hypot(px - 64.0, py - 64.0) / 64.0
    return (0, 0, 0, 255 * (1.0 - smoothstep((r - 0.35) / 0.65)))


def disc_shade(px, py):
    return WHITE + (255,) if math.hypot(px - 32.0, py - 32.0) <= 31.0 else (0, 0, 0, 0)


def main():
    write_png(os.path.join(UI_DIR, "md_wheel_ring.png"), RING_SIZE, RING_SIZE, ring_shade)
    write_png(os.path.join(UI_DIR, "md_slot_ring.png"), 128, 128, slot_ring_shade)
    write_png(os.path.join(UI_DIR, "md_slot_sel.png"), 128, 128, slot_sel_shade)
    write_png(os.path.join(UI_DIR, "md_slot_glow.png"), 128, 128, glow_shade)
    write_png(os.path.join(UI_DIR, "md_burst_ring.png"), 128, 128, burst_ring_shade)
    write_png(os.path.join(UI_DIR, "md_arc.png"), 128, 128, arc_shade)
    write_png(os.path.join(UI_DIR, "md_wheel_marker.png"), 48, 32, marker_shade)
    write_png(os.path.join(UI_DIR, "md_line_fade.png"), 256, 4, line_fade_shade)
    write_png(os.path.join(UI_DIR, "md_line_both.png"), 256, 4, line_both_shade)
    write_png(os.path.join(UI_DIR, "md_soft_shade.png"), 128, 128, soft_shade)
    write_png(os.path.join(UI_DIR, "md_disc.png"), 64, 64, disc_shade)


if __name__ == "__main__":
    main()
