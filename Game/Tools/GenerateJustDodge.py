#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
ジャスト回避(Game/Docs/12_回避設計.md §3)の画像・板・音を作る。標準ライブラリだけ。

  python Game/Tools/GenerateJustDodge.py
    -> Assets/MagicDungeon/Effects/Textures/just_glint.png  (256x256。4 方向に伸びる光の星)
    -> Assets/MagicDungeon/Effects/Textures/just_wave.png   (512x512。外が鋭く内へ消える衝撃波の輪)
    -> Assets/MagicDungeon/Effects/Textures/just_clock.png  (512x512。時計の目盛りの魔法陣)
    -> Assets/MagicDungeon/Effects/Textures/just_hand.png   (512x512。時計の針)
    -> Assets/MagicDungeon/Effects/Textures/floor_quad.obj  (1m 四方の板。立てて作り、.particle で寝かせる。粒の回転は Z 軸だけなので、こうすると面の中で回る)
    -> Assets/MagicDungeon/Sound/Dodge_Just.wav             (48kHz・16bit・ステレオ)

画像は白(RGB = 1)で形は透明度だけ(色は .particle の color)。乱数は種を固定するので、再実行で同じバイト列になる。
音の長さは Growth.json の dodge.justFreeze に合わせる(敵が動き出す所で、小さな風切りが鳴る)。
"""
import json
import math
import os
import random
import struct
import wave

from PngWriter import GAME, write_png

MD = os.path.join(GAME, "Assets", "MagicDungeon")
TEX = os.path.join(MD, "Effects", "Textures")
SOUND = os.path.join(MD, "Sound", "Dodge_Just.wav")


# ---- 画像 -------------------------------------------------------------------

def white(a):
    return 255.0, 255.0, 255.0, 255.0 * min(1.0, max(0.0, a))


def line(d, half):
    """中心線からの距離 d の線。芯の外に薄い光を付ける"""
    d = abs(d)
    return max(0.0, 1.0 - max(0.0, d - half) / half) + 0.22 * math.exp(-(d / (half * 5.0)) ** 2)


def glint(x, y):
    u, v = x / 128.0 - 1.0, y / 128.0 - 1.0
    r = math.hypot(u, v)
    fade = max(0.0, 1.0 - r) ** 1.4
    ray = 0.0
    for a, b, thin in ((u, v, 0.022), (v, u, 0.013)):          # 横を太く長く、縦を細く
        ray += math.exp(-(b / (thin * (1.0 - 0.8 * min(1.0, abs(a))))) ** 2)
    return white(fade * (ray + 1.2 * math.exp(-(r / 0.10) ** 2)) + 0.18 * fade * math.exp(-(r / 0.35) ** 2))


def shock(x, y):
    r = math.hypot(x / 256.0 - 1.0, y / 256.0 - 1.0)
    if r > 0.97:
        return white(0.0)
    edge = min(1.0, (0.97 - r) / 0.015)
    return white(edge * (0.9 * math.exp(-(0.955 - r) / 0.018) + 0.45 * math.exp(-(0.955 - r) / 0.11)) if r < 0.955 else edge * 0.9)


def clock(x, y):
    u, v = x / 256.0 - 1.0, y / 256.0 - 1.0
    r, ang = math.hypot(u, v), math.atan2(u, -v)
    a = line(r - 0.90, 0.007) + line(r - 0.84, 0.0035) + line(r - 0.56, 0.004)
    # 目盛り。3 時間ごとに長く
    k = round(ang / (math.pi / 6.0))
    side = r * math.sin(ang - k * math.pi / 6.0)
    big = k % 3 == 0
    if (0.62 if big else 0.71) < r < 0.81:
        a += line(side, 0.013 if big else 0.006)
    if 0.84 < r < 0.90:                                          # 外の帯に 60 の細かい目盛り
        m = round(ang / (math.pi / 30.0))
        a += 0.8 * line(r * math.sin(ang - m * math.pi / 30.0), 0.003)
    # 内側は、12 の点を 5 つ飛びに結ぶ弦(どこかの印に見えないよう、三角や四角は使わない)
    if r < 0.565:
        for i in range(12):
            t = i * math.pi / 6.0
            a += 0.5 * line(u * math.sin(t) - v * math.cos(t) - 0.56 * math.cos(math.pi * 5.0 / 12.0), 0.0025)
    a += 0.10 * max(0.0, 1.0 - r / 0.9)                          # 地の薄い光
    return white(a if r < 0.97 else 0.0)


def hand(x, y):
    u, v = x / 256.0 - 1.0, y / 256.0 - 1.0
    a = 0.0
    for ang, length, w in ((0.0, 0.78, 0.016), (math.pi * 2.0 / 3.0, 0.50, 0.022)):
        along = u * math.sin(ang) - v * math.cos(ang)
        side = u * math.cos(ang) + v * math.sin(ang)
        if -0.08 < along < length:
            a = max(a, line(side, w * max(0.12, 1.0 - max(0.0, along) / length)) * min(1.0, (along + 0.08) / 0.08, (length - along) / 0.03))
    return white(a + math.exp(-(math.hypot(u, v) / 0.05) ** 2))


# ---- 音 ---------------------------------------------------------------------

RATE = 48000


def swish(seed, low, high, sweep, rise, decay, q, gain):
    """風を切る音。雑音の狭い帯を low から high(Hz)へ sweep 秒で動かす(状態変数フィルタを 2 段)"""
    rnd = random.Random(seed)
    st = [0.0] * 4

    def f(t):
        g = math.tan(math.pi * low * (high / low) ** min(1.0, t / sweep) / RATE)
        k = 1.0 / q
        x = rnd.uniform(-1.0, 1.0)
        for j in (0, 2):
            v1 = (st[j] + g * (x - st[j + 1])) / (1.0 + g * (g + k))
            v2 = st[j + 1] + g * v1
            st[j] = 2.0 * v1 - st[j]
            st[j + 1] = 2.0 * v2 - st[j + 1]
            x = v1 * k
        return gain * min(1.0, t / rise) ** 2 * math.exp(-max(0.0, t - rise) / decay) * x
    return f


def ring(freq, gain, decay, bend):
    """刃の光る音。出だしだけ音程を bend の割合だけ下げ、すぐ freq へ跳ね上げる"""
    phase = [0.0]

    def f(t):
        phase[0] += 2.0 * math.pi * freq * (1.0 - bend * math.exp(-t / 0.012)) / RATE
        return gain * min(1.0, t / 0.0008) * math.exp(-t / decay) * math.sin(phase[0])
    return f


def tick(seed, gain):
    """出だしの硬い当たり(高い雑音だけを 1.5ms)"""
    rnd = random.Random(seed)
    p = [0.0, 0.0]

    def f(t):
        x = rnd.uniform(-1.0, 1.0)
        y = x - 2.0 * p[0] + p[1]
        p[0], p[1] = x, p[0]
        return gain * y * math.exp(-t / 0.0015)
    return f


def sound(stop):
    """抜刀の音: 左から右へ抜ける風切り → 刃の光る高い音 → 敵が動き出す所の小さな風切り。低い音は鈍く聞こえるので入れない"""
    n = int(RATE * (stop + 0.2))
    left, right = [0.0] * n, [0.0] * n

    def add(start, length, f, pan_from=0.0, pan_to=0.0):
        s = int(start * RATE)
        for i in range(min(int(length * RATE), n - s)):
            t = i / RATE
            v, pan = f(t), pan_from + (pan_to - pan_from) * min(1.0, t / 0.09)
            left[s + i] += v * math.sqrt(0.5 * (1.0 - pan))
            right[s + i] += v * math.sqrt(0.5 * (1.0 + pan))

    add(0.0, 0.02, tick(1, 0.12))
    add(0.0, 0.25, swish(2, 2000.0, 9500.0, 0.050, 0.008, 0.026, 1.4, 2.6), -0.7, 0.6)
    # 整数倍でない倍音で刃の硬さを出し、50ms 後に反対側から小さく返す
    for freq, gain, decay, pan in ((4186.0, 0.20, 0.075, -0.3), (5919.0, 0.17, 0.095, 0.35), (7903.0, 0.13, 0.070, -0.5), (10640.0, 0.08, 0.045, 0.5)):
        add(0.028, 0.45, ring(freq, gain, decay, 0.25), pan, pan)
        add(0.078, 0.40, ring(freq * 1.003, gain * 0.35, decay, 0.0), -pan, -pan)
    add(stop - 0.05, 0.16, swish(5, 7000.0, 2600.0, 0.09, 0.045, 0.022, 1.3, 0.55), 0.4, -0.4)

    # 350Hz より下を切る(1 次を 2 回)
    a = 1.0 / (1.0 + 2.0 * math.pi * 350.0 / RATE)
    for c in (left, right):
        for _ in range(2):
            y = px = 0.0
            for i, x in enumerate(c):
                y = a * (y + x - px)
                px = x
                c[i] = y

    peak = max(max(abs(v) for v in left), max(abs(v) for v in right))
    k = 0.62 / peak * 32767.0                                    # 一番大きい所を -4dB に
    tail = int(0.03 * RATE)
    data = bytearray()
    for i in range(n):
        e = min(1.0, (n - i) / tail)
        data += struct.pack("<hh", int(round(left[i] * k * e)), int(round(right[i] * k * e)))
    os.makedirs(os.path.dirname(SOUND), exist_ok=True)
    with wave.open(SOUND, "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(bytes(data))
    print("wrote", os.path.relpath(SOUND, GAME))


def main():
    os.makedirs(TEX, exist_ok=True)
    write_png(os.path.join(TEX, "just_glint.png"), 256, 256, glint)
    write_png(os.path.join(TEX, "just_wave.png"), 512, 512, shock)
    write_png(os.path.join(TEX, "just_clock.png"), 512, 512, clock)
    write_png(os.path.join(TEX, "just_hand.png"), 512, 512, hand)
    # 裏から見ても出るように、両面を張る
    with open(os.path.join(TEX, "floor_quad.obj"), "w", encoding="utf-8", newline="\n") as f:
        f.write("v -0.5 -0.5 0\nv 0.5 -0.5 0\nv 0.5 0.5 0\nv -0.5 0.5 0\nvt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\nvn 0 0 1\n"
                "f 1/1/1 2/2/1 3/3/1\nf 1/1/1 3/3/1 4/4/1\nf 1/1/1 3/3/1 2/2/1\nf 1/1/1 4/4/1 3/3/1\n")
    with open(os.path.join(MD, "Data", "Growth.json"), encoding="utf-8") as f:
        sound(json.load(f)["dodge"]["justFreeze"])


if __name__ == "__main__":
    main()
