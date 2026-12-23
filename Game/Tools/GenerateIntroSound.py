#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
開始の演出(Game/Docs/13_開始演出設計.md)の音を作る。標準ライブラリだけ。

  python Game/Tools/GenerateIntroSound.py
    -> Assets/MagicDungeon/Sound/Intro_Absorb.wav  (火を吸う。松明の数だけ風切りが重なって高くなり、金の鈴が昇る。1.45 秒)
    -> Assets/MagicDungeon/Sound/Intro_Charge.wav  (低いうなりが上がり、震えが速くなって、ぴたりと止まる。0.65 秒)
    -> Assets/MagicDungeon/Sound/Intro_Blast.wav   (発射。硬い当たり・沈む低音・厚い轟き・高いきらめきの余韻。2.4 秒)

48kHz・16bit・ステレオ。乱数は種を固定するので、再実行で同じバイト列になる。
時刻は TitleIntro.cpp と合わせる: 吸う音は 0.30、うなりは 1.10 に始まり、どちらも 1.75(静止)で終わる。発射は 1.90。
"""
import math
import os
import random
import struct
import wave

from GenerateJustDodge import swish
from PngWriter import GAME

OUT = os.path.join(GAME, "Assets", "MagicDungeon", "Sound")
RATE = 48000
TORCHES = 18


class Mix:
    def __init__(self, seconds):
        self.n = int(RATE * seconds)
        self.left, self.right = [0.0] * self.n, [0.0] * self.n

    def add(self, start, length, f, pan_from=0.0, pan_to=None):
        pan_to = pan_from if pan_to is None else pan_to
        s, count = int(start * RATE), int(length * RATE)
        for i in range(max(0, min(count, self.n - s))):
            v, pan = f(i / RATE), pan_from + (pan_to - pan_from) * i / count
            self.left[s + i] += v * math.sqrt(0.5 * (1.0 - pan))
            self.right[s + i] += v * math.sqrt(0.5 * (1.0 + pan))

    def write(self, name, peak, tail, drive=0.0):
        """peak は一番大きい所(1.0 = 0dB)、tail は終わりを消す長さ [秒]、drive は大きい所をつぶして厚くする強さ(0 ならしない)"""
        top = max(max(abs(v) for v in self.left), max(abs(v) for v in self.right))
        if drive:
            self.left, self.right = ([math.tanh(v / top * drive) for v in side] for side in (self.left, self.right))
            top = math.tanh(drive)
        k, fade, data = peak / top * 32767.0, max(1, int(tail * RATE)), bytearray()
        for i in range(self.n):
            e = min(1.0, (self.n - i) / fade)
            data += struct.pack("<hh", int(round(self.left[i] * k * e)), int(round(self.right[i] * k * e)))
        os.makedirs(OUT, exist_ok=True)
        with wave.open(os.path.join(OUT, name), "wb") as w:
            w.setnchannels(2)
            w.setsampwidth(2)
            w.setframerate(RATE)
            w.writeframes(bytes(data))
        print("wrote", name)


def bell(freq, gain, decay):
    """金の鈴。整数倍でない倍音を重ねる"""
    parts = ((1.0, 1.0, 1.0), (2.76, 0.45, 0.6), (5.40, 0.22, 0.35))

    def f(t):
        return gain * min(1.0, t / 0.002) * sum(a * math.exp(-t / (decay * d)) * math.sin(2.0 * math.pi * freq * m * t) for m, a, d in parts)
    return f


def glide(curve_hz, envelope, overtones):
    """音程が動く音。curve_hz(t) と envelope(t)、overtones は (倍率, 大きさ)"""
    phase = [0.0]

    def f(t):
        phase[0] += 2.0 * math.pi * curve_hz(t) / RATE
        return envelope(t) * sum(a * math.sin(phase[0] * m) for m, a in overtones)
    return f


def rumble(seed, cutoff, envelope):
    """低い雑音。cutoff(t) [Hz] より上を 2 回切る"""
    rnd = random.Random(seed)
    st = [0.0, 0.0]

    def f(t):
        k = 1.0 - math.exp(-2.0 * math.pi * cutoff(t) / RATE)
        st[0] += k * (rnd.uniform(-1.0, 1.0) - st[0])
        st[1] += k * (st[0] - st[1])
        return envelope(t) * st[1]
    return f


def absorb():
    m = Mix(1.45)
    # 松明 1 本ごとの風切り。奥から手前へ、左右交互に、だんだん高く大きく
    for i in range(TORCHES):
        r = i / (TORCHES - 1)
        side = 0.7 if i % 2 else -0.7
        m.add(0.05 + 0.75 * r, 0.55, swish(100 + i, 380.0 + 420.0 * r, 1700.0 + 2600.0 * r, 0.42, 0.34, 0.05, 1.1, 0.55 + 0.75 * r), side, 0.25)
    # 手に着くたびに昇る鈴(五音音階)
    for i, step in enumerate((0, 2, 4, 7, 9, 12, 14, 16, 19)):
        m.add(0.42 + 0.115 * i, 0.9, bell(587.33 * 2.0 ** (step / 12.0), 0.10 + 0.015 * i, 0.30), 0.35 - 0.08 * i)
    # 下で支える火の唸り
    m.add(0.0, 1.45, rumble(3, lambda t: 220.0 + 260.0 * t, lambda t: 5.5 * min(1.0, t / 1.1) ** 1.5))
    m.write("Intro_Absorb.wav", 0.46, 0.03)


def charge():
    m = Mix(0.65)
    rise = lambda t: 55.0 * 2.0 ** (1.6 * (t / 0.65) ** 1.4)
    swell = lambda t: (0.15 + 0.85 * (t / 0.65) ** 1.8) * (0.72 + 0.28 * math.sin(2.0 * math.pi * (9.0 * t + 14.0 * t * t)))
    saw = [(k, 0.8 / k) for k in range(1, 8)]
    m.add(0.0, 0.65, glide(rise, swell, saw), -0.25)
    m.add(0.0, 0.65, glide(lambda t: rise(t) * 1.007, swell, saw), 0.25)
    m.add(0.0, 0.65, glide(lambda t: 1174.66 * 2.0 ** (t / 0.65), lambda t: 0.16 * (t / 0.65) ** 2.5, ((1.0, 1.0), (1.5, 0.5))))
    m.add(0.0, 0.65, rumble(9, lambda t: 300.0 + 2600.0 * (t / 0.65) ** 2, lambda t: 2.2 * (t / 0.65) ** 2))
    m.write("Intro_Charge.wav", 0.50, 0.012)


def blast():
    m = Mix(2.4)
    # 硬い当たり → 沈む低音 → 轟き。轟きは左右で別の雑音にして広げる
    m.add(0.0, 0.10, rumble(21, lambda t: 9000.0, lambda t: 2.0 * math.exp(-t / 0.012)))
    m.add(0.0, 1.20, glide(lambda t: 38.0 + 110.0 * math.exp(-t / 0.07), lambda t: 1.5 * min(1.0, t / 0.003) * math.exp(-t / 0.50), ((1.0, 1.0), (2.0, 0.30))))
    body = lambda t: min(1.0, t / 0.006) * (6.0 * math.exp(-t / 0.20) + 7.0 * math.exp(-t / 0.85))
    for seed, pan in ((31, -0.8), (32, 0.8)):
        m.add(0.0, 2.3, rumble(seed, lambda t: 260.0 + 4200.0 * math.exp(-t / 0.18), body), pan)
    # 光線が奥へ抜ける風と、余韻のきらめき
    m.add(0.01, 0.9, swish(41, 5200.0, 500.0, 0.55, 0.02, 0.26, 0.9, 1.0), -0.4, 0.4)
    for i, (freq, at) in enumerate(((1174.66, 0.10), (1760.0, 0.18), (2349.32, 0.27), (1479.98, 0.40), (2959.96, 0.52), (1760.0, 0.70))):
        m.add(at, 1.7, bell(freq, 0.13, 0.50), 0.6 if i % 2 else -0.6)
    m.write("Intro_Blast.wav", 0.80, 0.9, drive=3.2)


if __name__ == "__main__":
    absorb()
    charge()
    blast()
