#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
魔法の音(Game/Docs/14_魔法の段階設計.md §5.4)を作る。標準ライブラリだけ。

  python Game/Tools/GenerateMagicSound.py                 # 36 個を全部作る(CPU の数だけ並べて動かす)
  python Game/Tools/GenerateMagicSound.py Inferno Holy    # 書いた魔法だけ作る
  python Game/Tools/GenerateMagicSound.py --check         # 数・形式・長さ・一番大きい所・合計の大きさと、聞こえの大きさ・属性の違い・時刻を確かめる
  python Game/Tools/GenerateMagicSound.py --check-mix     # ルールどおりの撃ち方を混ぜて、割れないかを確かめる(約 20 秒)
  python Game/Tools/GenerateMagicSound.py --reel <出力.wav>   # 18 種と、開始演出・ジャスト回避を順に並べた試聴用(リポジトリに入れない)
    -> Assets/MagicDungeon/Sound/<魔法 ID>_<Charge|Cast|Hit>.wav(Magic.json の sound と同じ名前)

48kHz・16bit。1 段階目はモノラル、ほかはステレオ。乱数は種を固定するので、再実行で同じバイト列になる。
属性で音色を、段階で長さ・低音の量・広がりを変える。
放った後に決まった時刻で鳴る音(氷 1.85・雷 0.45 と 0.92・闇 0.82 秒)は、粒の絵(GenerateMagicLevels.py)と DungeonStates.cpp の時刻と合わせる。
"""
import json
import math
import multiprocessing
import os
import random
import re
import struct
import sys
import wave

from GenerateIntroSound import OUT, RATE, Mix, bell, glide, rumble
from GenerateJustDodge import swish
from PngWriter import GAME

DATA = os.path.join(GAME, "Assets", "MagicDungeon", "Data", "Magic.json")

HOLD = 0.3            # charge を castTime より長く作る長さ [秒](途中で殴られて詠唱が延びても、途切れないように)
HUSH = 0.12           # 3 段階目の詠唱の終わりで、音を落とす長さ [秒]
FREEZE_TIME = 1.85    # 氷が砕ける
STORM = ((0.0, 0.75), (0.45, 0.45), (0.92, 1.0))   # 稲光の時刻と強さ
ENGULF_TIME = 0.82    # 闇が潰れて弾ける

# 段階ごとの一番大きい所の上限と、長さの範囲 [秒](§5.4 の表)
PEAKS = {"Charge": (0.0, 0.22, 0.30), "Cast": (0.28, 0.38, 0.58), "Hit": (0.28, 0.42, 0.62)}
LENGTHS = {"Cast": ((0.4, 0.6), (1.0, 1.3), (2.2, 3.0)), "Hit": ((0.4, 0.6), (1.2, 1.5), (2.6, 2.6))}
LENGTH_EXCEPT = {("BlackHole", "Cast"): (0.8, 0.8)}
TOTAL_MAX = 12 * 1024 * 1024

# 聞こえの大きさの目標 [LUFS]。一番大きい 0.2 秒を、耳の感度(ITU-R BS.1770 の K 特性)で重み付けして測る。属性が違っても、同じ段階なら同じ大きさに聞こえるようにする
LOUDNESS = {"Charge": (0.0, -25.0, -21.5), "Cast": (-22.0, -18.0, -14.0), "Hit": (-22.0, -17.0, -13.5)}
LOUDNESS_WINDOW = 0.2
LOUDNESS_TOLERANCE = 1.5


# ---- 部品 -------------------------------------------------------------------

class Layers(Mix):
    """重ねた音の終わりを滑らかに消す(途中でぷつりと切れると、耳に付く)"""

    def add(self, start, length, f, pan_from=0.0, pan_to=None):
        fade = min(0.12, 0.3 * length)
        super().add(start, length, lambda t: f(t) * min(1.0, (length - t) / fade), pan_from, pan_to)


def shaped(f, envelope):
    """音 f の大きさに envelope(t) を掛ける"""
    return lambda t: f(t) * envelope(t)


def crackle(seed, density, decay, gain):
    """はぜる音。1 秒に density(t) 回、decay 秒で消える短い雑音を出す"""
    rnd = random.Random(seed)
    state = [0.0, 0.0]
    fall = math.exp(-1.0 / (decay * RATE))

    def f(t):
        if rnd.random() < density(t) / RATE:
            state[0] = rnd.uniform(0.3, 1.0)
        state[0] *= fall
        x = rnd.uniform(-1.0, 1.0)
        y, state[1] = x - 0.7 * state[1], x
        return gain * state[0] * y
    return f


def boom(low, drop, fall, gain, decay):
    """沈む低音。low + drop から low [Hz] へ fall 秒で落ちる"""
    return glide(lambda t: low + drop * math.exp(-t / fall), lambda t: gain * min(1.0, t / 0.003) * math.exp(-t / decay), ((1.0, 1.0), (2.0, 0.35), (3.0, 0.12)))


def blast_noise(seed, low, high, sweep, gain, decay):
    """弾ける雑音。高い所が sweep 秒で落ちていく"""
    return rumble(seed, lambda t: low + high * math.exp(-t / sweep), lambda t: gain * min(1.0, t / 0.004) * math.exp(-t / decay))


def wide(m, start, length, make, seed, pan=0.8):
    """左右で別の乱数にして広げる"""
    m.add(start, length, make(seed), -pan)
    m.add(start, length, make(seed + 1), pan)


def shards(m, seed, start, spread, count, low, high, gain, decay):
    """氷の欠片・光の粒。高い鈴を、時刻と左右を散らして鳴らす(初めほど多い)"""
    rnd = random.Random(seed)
    for _ in range(count):
        at = start + spread * rnd.random() ** 1.7
        m.add(at, decay * 5.0, bell(low * (high / low) ** rnd.random(), gain * rnd.uniform(0.4, 1.0), decay * rnd.uniform(0.6, 1.2)), rnd.uniform(-0.8, 0.8))


def thunderclap(m, seed, at, power, length):
    """雷 1 発: 鋭い裂ける音 → 低い余韻"""
    m.add(at, 0.05, crackle(seed, lambda t: 6000.0 * math.exp(-t / 0.02), 0.002, 1.6 * power))
    m.add(at, 0.30, crackle(seed + 1, lambda t: 900.0 * math.exp(-t / 0.10), 0.003, 1.1 * power), 0.2)
    wide(m, at, length, lambda s: blast_noise(s, 170.0, 7000.0, 0.05, 5.0 * power, 0.10 + 0.22 * length), seed + 2)
    m.add(at, length, boom(44.0, 120.0, 0.05, 0.9 * power, 0.12 + 0.2 * length))


# ---- 唱えている間 -----------------------------------------------------------

def charge(m, attribute, level, cast_time, seed):
    grand = level == 3
    total = cast_time + HOLD

    def env(t):
        a = 0.08 + 0.92 * (min(t, cast_time) / cast_time) ** 1.8
        if grand:                                   # 放つ直前に息をのむ
            return a * max(0.10, 1.0 - max(0.0, t - (cast_time - HUSH)) / 0.03)
        return a * max(0.35, 1.0 - max(0.0, t - cast_time) / 0.10)

    p = lambda t: min(1.0, t / cast_time)           # 0 → 1 の進み
    if attribute == "Fire":
        wide(m, 0.0, total, lambda s: rumble(s, lambda t: 180.0 + (1500.0 if grand else 900.0) * p(t) ** 2, lambda t: 6.0 * env(t)), seed)
        m.add(0.0, total, shaped(crackle(seed + 2, lambda t: 20.0 + 90.0 * p(t), 0.004, 0.5), env))
    elif attribute == "Wind":
        for i, (low, high) in enumerate(((300.0, 1500.0), (520.0, 2600.0)) + (((190.0, 800.0),) if grand else ())):
            side = -0.7 if i % 2 else 0.7
            m.add(0.0, total, shaped(swish(seed + i, low, high, cast_time, 0.05, 99.0, 2.2, 0.8), env), side, -side)
    elif attribute == "Ice":
        for i, freq in enumerate((1318.5, 1975.5, 2637.0)):
            m.add(0.0, total, glide(lambda t, f=freq: f * (1.0 + 0.06 * p(t)), lambda t, i=i: 0.10 * env(t) * (0.8 + 0.2 * math.sin(40.0 * t + i)), ((1.0, 1.0),)), 0.5 * (i - 1))
        count = 14 if grand else 6
        for i in range(count):
            m.add(cast_time * 0.9 * i / count, 0.3, bell(1760.0 * 2.0 ** (i / 12.0), 0.05 + 0.10 * i / count, 0.06), 0.6 if i % 2 else -0.6)
    elif attribute == "Thunder":
        buzz = [(k, 0.7 / k) for k in range(1, 9)]
        m.add(0.0, total, glide(lambda t: 55.0 * 2.0 ** (0.8 * p(t)), lambda t: 0.45 * env(t) * (0.7 + 0.3 * math.sin(2.0 * math.pi * 23.0 * t)), buzz))
        wide(m, 0.0, total, lambda s: shaped(crackle(s, lambda t: 25.0 + 320.0 * p(t) ** 2, 0.002, 0.9), env), seed)
    elif attribute == "Light":
        chord = (523.25, 659.26, 783.99, 1046.5) + ((1318.5, 1568.0) if grand else ())
        for i, freq in enumerate(chord):
            # 1 音ずつ重なっていく
            enter = 0.55 * cast_time * i / len(chord)
            m.add(0.0, total, glide(lambda t, f=freq: f, lambda t, e=enter, i=i: 0.16 * env(t) * min(1.0, max(0.0, t - e) / 0.15) * (0.85 + 0.15 * math.sin(6.0 * t + i)), ((1.0, 1.0), (2.003, 0.25))), 0.7 if i % 2 else -0.7)
    else:   # Dark
        saw = [(k, 0.8 / k) for k in range(1, 6)]
        for ratio, pan in ((1.0, -0.4), (1.012, 0.4)):
            m.add(0.0, total, glide(lambda t, r=ratio: r * 130.0 * 2.0 ** (-1.2 * p(t)), lambda t: 0.55 * env(t), saw), pan)
        wide(m, 0.0, total, lambda s: rumble(s, lambda t: 700.0 - 450.0 * p(t), lambda t: 4.5 * env(t)), seed)


# ---- 放つ・当たる -----------------------------------------------------------

def cast_1(m, attribute, seed):
    if attribute == "Fire":
        m.add(0.0, 0.5, blast_noise(seed, 220.0, 2600.0, 0.07, 5.0, 0.11))
        m.add(0.0, 0.4, crackle(seed + 1, lambda t: 90.0, 0.003, 0.35))
    elif attribute == "Wind":
        m.add(0.0, 0.45, swish(seed, 900.0, 3600.0, 0.10, 0.03, 0.09, 1.6, 1.0))
        m.add(0.05, 0.40, swish(seed + 1, 2800.0, 900.0, 0.16, 0.03, 0.08, 1.8, 0.6))
    elif attribute == "Ice":
        m.add(0.0, 0.25, swish(seed, 2500.0, 7000.0, 0.06, 0.006, 0.03, 1.4, 0.7))
        for freq in (2093.0, 3136.0):
            m.add(0.01, 0.45, bell(freq, 0.35, 0.09))
    elif attribute == "Thunder":
        thunderclap(m, seed, 0.0, 0.8, 0.55)
    elif attribute == "Light":
        for i, freq in enumerate((1046.5, 1318.5, 1568.0)):
            m.add(0.03 * i, 0.55, bell(freq, 0.35, 0.16))
        m.add(0.0, 0.3, swish(seed, 1500.0, 6000.0, 0.12, 0.04, 0.05, 1.2, 0.25))
    else:
        m.add(0.0, 0.5, glide(lambda t: 70.0 + 190.0 * math.exp(-t / 0.10), lambda t: min(1.0, t / 0.02) * math.exp(-t / 0.13), ((1.0, 1.0), (1.5, 0.5), (2.02, 0.45), (4.05, 0.30), (6.1, 0.15))))
        m.add(0.0, 0.5, blast_noise(seed, 180.0, 500.0, 0.10, 3.0, 0.12))


def hit_1(m, attribute, seed):
    if attribute == "Fire":
        m.add(0.0, 0.55, blast_noise(seed, 180.0, 4200.0, 0.05, 6.0, 0.10))
        m.add(0.0, 0.40, boom(60.0, 110.0, 0.04, 0.8, 0.09))
        m.add(0.05, 0.45, crackle(seed + 1, lambda t: 70.0 * math.exp(-t / 0.2), 0.004, 0.4))
    elif attribute == "Ice":
        m.add(0.0, 0.08, crackle(seed, lambda t: 3000.0 * math.exp(-t / 0.02), 0.002, 0.8))
        shards(m, seed + 1, 0.0, 0.18, 9, 2200.0, 6500.0, 0.45, 0.05)
    else:
        m.add(0.0, 0.55, boom(48.0, 160.0, 0.06, 1.0, 0.13))
        m.add(0.0, 0.50, blast_noise(seed, 200.0, 1200.0, 0.06, 4.0, 0.10))


def cast_2(m, attribute, seed):
    if attribute == "Fire":
        wide(m, 0.0, 1.1, lambda s: blast_noise(s, 240.0, 3200.0, 0.12, 6.0, 0.22), seed)
        m.add(0.0, 0.7, boom(55.0, 90.0, 0.06, 0.8, 0.18))
        m.add(0.0, 0.9, crackle(seed + 2, lambda t: 110.0 * math.exp(-t / 0.4), 0.004, 0.5))
    elif attribute == "Wind":
        for i, (low, high, at) in enumerate(((600.0, 3000.0, 0.0), (2600.0, 700.0, 0.10), (900.0, 4200.0, 0.22), (2000.0, 500.0, 0.34))):
            side = -0.8 if i % 2 else 0.8
            m.add(at, 0.85, swish(seed + i, low, high, 0.22, 0.05, 0.16, 1.7, 1.0 - 0.15 * i), side, -side)
        wide(m, 0.0, 1.1, lambda s: swish(s, 260.0, 520.0, 0.5, 0.05, 0.30, 0.9, 0.30), seed + 5)
    elif attribute == "Ice":
        m.add(0.0, 0.10, crackle(seed, lambda t: 3500.0 * math.exp(-t / 0.03), 0.002, 0.9))
        m.add(0.0, 0.5, swish(seed + 1, 1800.0, 7500.0, 0.16, 0.01, 0.10, 1.2, 0.6), -0.4, 0.4)
        shards(m, seed + 2, 0.02, 0.55, 22, 1500.0, 6200.0, 0.40, 0.10)
    elif attribute == "Thunder":
        thunderclap(m, seed, 0.0, 1.0, 1.2)
        m.add(0.10, 0.5, crackle(seed + 8, lambda t: 260.0 * math.exp(-t / 0.2), 0.003, 0.7), -0.5, 0.6)
    elif attribute == "Light":
        for i, freq in enumerate((523.25, 783.99, 1046.5, 1318.5, 1568.0)):
            m.add(0.035 * i, 1.2, bell(freq, 0.32, 0.32), 0.6 if i % 2 else -0.6)
        m.add(0.0, 0.7, swish(seed, 900.0, 6500.0, 0.30, 0.10, 0.12, 1.1, 0.30), 0.0)
        m.add(0.0, 0.5, boom(82.0, 60.0, 0.05, 0.35, 0.15))
    else:
        for ratio, pan in ((1.0, -0.5), (1.02, 0.5)):
            m.add(0.0, 1.1, glide(lambda t, r=ratio: r * (52.0 + 230.0 * math.exp(-t / 0.18)), lambda t: 0.8 * min(1.0, t / 0.03) * math.exp(-t / 0.28), ((1.0, 1.0), (1.5, 0.45), (2.02, 0.4), (4.05, 0.28), (6.1, 0.14))), pan)
        wide(m, 0.0, 1.1, lambda s: blast_noise(s, 160.0, 700.0, 0.15, 3.5, 0.25), seed)


def hit_2(m, attribute, seed):
    if attribute == "Fire":
        m.add(0.0, 0.06, rumble(seed, lambda t: 9000.0, lambda t: 1.6 * math.exp(-t / 0.010)))
        m.add(0.0, 1.0, boom(42.0, 120.0, 0.06, 1.2, 0.28))
        wide(m, 0.0, 1.35, lambda s: blast_noise(s, 230.0, 4200.0, 0.12, 7.0, 0.28), seed + 1)
        m.add(0.08, 1.1, crackle(seed + 3, lambda t: 130.0 * math.exp(-t / 0.4), 0.005, 0.6), -0.3, 0.3)
    else:   # Dark
        m.add(0.0, 1.2, boom(36.0, 190.0, 0.08, 1.3, 0.32))
        wide(m, 0.0, 1.3, lambda s: blast_noise(s, 150.0, 1500.0, 0.10, 5.0, 0.28), seed)
        m.add(0.04, 0.9, glide(lambda t: 330.0 * 2.0 ** (-2.0 * t), lambda t: 0.25 * min(1.0, t / 0.05) * math.exp(-t / 0.25), ((1.0, 1.0), (1.414, 0.7))), 0.4, -0.4)


def cast_3(m, attribute, seed):
    if attribute == "Fire":
        m.add(0.0, 0.10, rumble(seed, lambda t: 9000.0, lambda t: 1.8 * math.exp(-t / 0.012)))
        m.add(0.0, 1.3, boom(36.0, 110.0, 0.07, 1.4, 0.45))
        body = lambda t: min(1.0, t / 0.006) * (6.0 * math.exp(-t / 0.20) + 5.0 * math.exp(-t / 0.9) * (0.8 + 0.2 * math.sin(17.0 * t)))
        wide(m, 0.0, 2.6, lambda s: rumble(s, lambda t: 300.0 + 4000.0 * math.exp(-t / 0.20), body), seed + 1)
        wide(m, 0.10, 2.3, lambda s: crackle(s, lambda t: 120.0 * math.exp(-t / 0.9), 0.005, 0.8), seed + 3, 0.6)
    elif attribute == "Wind":
        rnd = random.Random(seed)
        for i in range(12):                          # 渦が回りながら、だんだん遠のく
            at, side = 0.16 * i, (-0.9 if i % 2 else 0.9)
            low, high = rnd.uniform(300.0, 700.0), rnd.uniform(2200.0, 4600.0)
            low, high = (high, low) if i % 2 else (low, high)
            m.add(at, 0.9, swish(seed + 10 + i, low, high, 0.30, 0.08, 0.20, 1.8, 1.25 * math.exp(-at / 1.3)), side, -side)
        wide(m, 0.0, 2.6, lambda s: swish(s, 240.0, 460.0, 1.2, 0.05, 0.80, 0.9, 0.40), seed + 40)
        m.add(0.0, 0.9, boom(52.0, 80.0, 0.08, 0.30, 0.25))
    elif attribute == "Ice":
        # 凍りつく: 走る割れ音と高い鈴 → 静けさ → 一斉に砕ける
        wide(m, 0.0, 0.7, lambda s: crackle(s, lambda t: 700.0 * math.exp(-t / 0.18), 0.003, 0.9), seed)
        m.add(0.0, 0.8, swish(seed + 2, 1500.0, 8000.0, 0.35, 0.02, 0.18, 1.1, 0.7), -0.6, 0.6)
        m.add(0.0, 0.8, boom(50.0, 90.0, 0.06, 0.8, 0.2))
        shards(m, seed + 3, 0.05, 0.8, 18, 1400.0, 5200.0, 0.28, 0.14)
        m.add(0.7, 1.15, glide(lambda t: 2637.0, lambda t: 0.035 * min(1.0, t / 0.3), ((1.0, 1.0), (1.5, 0.5))))
        m.add(FREEZE_TIME, 0.12, crackle(seed + 4, lambda t: 6000.0 * math.exp(-t / 0.03), 0.002, 1.8))
        wide(m, FREEZE_TIME, 0.8, lambda s: blast_noise(s, 400.0, 7000.0, 0.10, 4.5, 0.14), seed + 5)
        m.add(FREEZE_TIME, 0.8, boom(48.0, 130.0, 0.05, 1.2, 0.2))
        shards(m, seed + 7, FREEZE_TIME, 0.55, 40, 1800.0, 7500.0, 0.50, 0.09)
    elif attribute == "Thunder":
        for i, (at, power) in enumerate(STORM):
            thunderclap(m, seed + 20 * i, at, power, 1.0 if i < 2 else 1.7)
        wide(m, 0.1, 1.6, lambda s: crackle(s, lambda t: 60.0, 0.003, 0.5), seed + 80, 0.9)
    elif attribute == "Light":
        for i, freq in enumerate((261.63, 392.0, 523.25, 659.26, 783.99, 1046.5, 1318.5)):
            m.add(0.02 * i, 2.7, bell(freq, 0.34, 0.75), 0.7 if i % 2 else -0.7)
        m.add(0.0, 1.2, swish(seed, 700.0, 7000.0, 0.45, 0.12, 0.25, 1.0, 0.35), -0.3, 0.3)
        m.add(0.0, 1.2, boom(65.4, 60.0, 0.06, 0.7, 0.35))
        shards(m, seed + 1, 0.25, 1.5, 26, 2093.0, 6272.0, 0.14, 0.18)   # 降りそそぐ光の粒
    else:   # Dark: 放つときは低く短く。飲み込む音は hit
        for ratio, pan in ((1.0, -0.6), (1.015, 0.6)):
            m.add(0.0, 0.8, glide(lambda t, r=ratio: r * (40.0 + 150.0 * math.exp(-t / 0.22)), lambda t: min(1.0, t / 0.03) * math.exp(-t / 0.28), ((1.0, 1.0), (1.5, 0.5), (2.02, 0.45), (4.05, 0.30), (6.1, 0.16))), pan)
        wide(m, 0.0, 0.8, lambda s: blast_noise(s, 140.0, 900.0, 0.12, 4.0, 0.22), seed)


def hit_3(m, seed):
    """闇の極大魔法: 吸い込む(逆向きに大きくなる)→ 潰れて弾ける"""
    suck = lambda t: (t / ENGULF_TIME) ** 2.2 * max(0.0, 1.0 - max(0.0, t - (ENGULF_TIME - 0.05)) / 0.04)
    m.add(0.0, 0.30, boom(40.0, 80.0, 0.05, 0.6, 0.09))
    wide(m, 0.0, ENGULF_TIME, lambda s: rumble(s, lambda t: 180.0 + 2400.0 * (t / ENGULF_TIME) ** 2, lambda t: 5.0 * suck(t)), seed)
    m.add(0.0, ENGULF_TIME, glide(lambda t: 220.0 * 2.0 ** (-1.8 * t / ENGULF_TIME), lambda t: 0.7 * suck(t), ((1.0, 1.0), (1.414, 0.5), (2.0, 0.4))))
    m.add(ENGULF_TIME, 0.08, rumble(seed + 2, lambda t: 6000.0, lambda t: 1.6 * math.exp(-t / 0.012)))
    m.add(ENGULF_TIME, 1.7, boom(32.0, 170.0, 0.08, 1.7, 0.5))
    wide(m, ENGULF_TIME, 1.75, lambda s: blast_noise(s, 170.0, 2400.0, 0.14, 6.5, 0.42), seed + 3)


# ---- 書き出し ---------------------------------------------------------------

CAST_LENGTH = {1: 0.55, 2: 1.2, 3: 2.8}
HIT_LENGTH = {1: 0.55, 2: 1.4, 3: 2.6}


def loudness(left, right):
    """一番大きい LOUDNESS_WINDOW 秒の、聞こえの大きさ [LUFS](BS.1770 の K 特性。48kHz の係数)"""
    n = int(LOUDNESS_WINDOW * RATE)
    power = [0.0] * len(left)
    for side in (left, right):
        a1 = a2 = b1 = b2 = c1 = c2 = 0.0
        for i, x in enumerate(side):
            y = 1.53512485958697 * x - 2.69169618940638 * a1 + 1.19839281085285 * a2 + 1.69065929318241 * b1 - 0.73248077421585 * b2
            z = y - 2.0 * b1 + b2 + 1.99004745483398 * c1 - 0.99007225036621 * c2
            a1, a2, b1, b2, c1, c2 = x, a1, y, b1, z, c1
            power[i] += z * z
    total = best = sum(power[:n])
    for i in range(n, len(power)):
        total += power[i] - power[i - n]
        best = max(best, total)
    return -0.691 + 10.0 * math.log10(max(best, 1e-20) / n)


def write(m, path, peak, target, tail, mono):
    """聞こえの大きさを target [LUFS] に合わせる。一番大きい所が peak を超えるなら、つぶす強さ(drive)を上げて厚くする"""
    left, right = m.left, m.right
    if mono:
        left = right = [(a + b) * math.sqrt(0.5) for a, b in zip(left, right)]
    fade = int(tail * RATE)
    envelope = [min(1.0, (m.n - i) / fade) for i in range(m.n)]
    top = max(max(abs(v) for v in left), max(abs(v) for v in right))
    for drive in (0.0, 1.0, 1.6, 2.4, 3.4, 4.8, 6.5):
        sides = [[(math.tanh(v / top * drive) if drive else v / top) * e for v, e in zip(side, envelope)] for side in (left, right)]
        k = peak / max(max(abs(v) for v in side) for side in sides)
        gain = 10.0 ** ((target - loudness(*sides)) / 20.0)
        if gain <= k:
            break
    k, data = min(k, gain) * 32767.0, bytearray()
    for a, b in zip(*sides):
        a = int(a * k)                              # 0 の方へ丸める(上限を 1 段でも超えない)
        data += struct.pack("<h", a) if mono else struct.pack("<hh", a, int(b * k))
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with wave.open(path, "wb") as w:
        w.setnchannels(1 if mono else 2)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(bytes(data))


def load_jobs():
    """(id, 属性, 段階, castTime, 種類, パス, 種)の一覧。種は魔法の並びによらず、属性・段階・種類で決める"""
    with open(DATA, encoding="utf-8") as f:
        magics = json.load(f)["magics"]
    order = ("Fire", "Wind", "Ice", "Thunder", "Light", "Dark")
    jobs = []
    for magic in magics:
        level = magic.get("level", 1)
        for key, file in magic.get("sound", {}).items():
            kind = key.capitalize()
            seed = 100000 * level + 10000 * order.index(magic["attribute"]) + 1000 * ("Charge", "Cast", "Hit").index(kind)
            jobs.append((magic["id"], magic["attribute"], level, magic.get("castTime", 0.0), kind, os.path.join(GAME, file), seed))
    return jobs


def build(job):
    name, attribute, level, cast_time, kind, path, seed = job
    if kind == "Charge":
        m = Layers(cast_time + HOLD)
        charge(m, attribute, level, cast_time, seed)
        tail = 0.05
    elif kind == "Cast":
        m = Layers(LENGTH_EXCEPT.get((name, kind), (CAST_LENGTH[level],))[0])
        {1: cast_1, 2: cast_2, 3: cast_3}[level](m, attribute, seed)
        tail = 0.25 * m.n / RATE
    else:
        m = Layers(HIT_LENGTH[level])
        hit_3(m, seed) if level == 3 else (hit_2 if level == 2 else hit_1)(m, attribute, seed)
        tail = 0.25 * m.n / RATE
    write(m, path, PEAKS[kind][level - 1], LOUDNESS[kind][level - 1], tail, level == 1)
    return os.path.relpath(path, GAME)


# ---- 確かめる ---------------------------------------------------------------

def read(path):
    """wav を (左, 右) の -1〜1 の並びで読む"""
    with wave.open(path, "rb") as w:
        channels, frames = w.getnchannels(), w.getnframes()
        data = struct.unpack("<%dh" % (frames * channels), w.readframes(frames))
    return [v / 32768.0 for v in data[0::channels]], [v / 32768.0 for v in data[channels - 1::channels]]


def spectrum(x):
    """FFT の大きさ(0〜RATE/2)。長さは 2 のべき乗へ 0 で伸ばす"""
    n = 1
    while n < len(x):
        n *= 2
    a = [complex(v) for v in x] + [0j] * (n - len(x))
    j = 0
    for i in range(1, n):
        bit = n >> 1
        while j & bit:
            j ^= bit
            bit >>= 1
        j |= bit
        if i < j:
            a[i], a[j] = a[j], a[i]
    size = 2
    while size <= n:
        half = size // 2
        w = [complex(math.cos(-2.0 * math.pi * k / size), math.sin(-2.0 * math.pi * k / size)) for k in range(half)]
        for start in range(0, n, size):
            for k in range(half):
                u, v = a[start + k], a[start + k + half] * w[k]
                a[start + k], a[start + k + half] = u + v, u - v
        size *= 2
    return [abs(v) for v in a[:n // 2]], RATE / n


def rise_time(x):
    """5ms ごとの実効値が、最大の 10% を初めて超えてから 90% を初めて超えるまで [ms](5ms 未満は 5)"""
    n = RATE // 200
    rms = [math.sqrt(sum(v * v for v in x[i:i + n]) / n) for i in range(0, len(x) - n + 1, n)]
    first = lambda rate: next(i for i, v in enumerate(rms) if v >= rate * max(rms))
    return max(5, 5 * (first(0.9) - first(0.1)))


def measure(job):
    """(id, 段階, 属性, 種類, 聞こえの大きさ, 周波数の重心, 立ち上がり)。重心と立ち上がりは Cast だけ"""
    name, attribute, level, _, kind, path, _ = job
    left, right = read(path)
    result = [name, level, attribute, kind, loudness(left, right), 0.0, 0]
    if kind == "Cast":
        x = [0.5 * (a + b) for a, b in zip(left, right)]
        mag, step = spectrum(x)
        result[5] = sum(i * step * v * v for i, v in enumerate(mag)) / sum(v * v for v in mag)
        result[6] = rise_time(x)
    return result


def onset(x, near):
    """near の前後 60ms で、音が一番急に立ち上がる時刻 [秒]"""
    n = RATE // 200
    energy = lambda i: sum(v * v for v in x[max(0, i):i + n]) + 1e-7
    return max(range(int((near - 0.06) * RATE), int((near + 0.06) * RATE), RATE // 1000), key=lambda i: energy(i) / energy(i - n)) / RATE


def check_times():
    """音の山の時刻を、粒(GenerateMagicLevels.py)と画面の光(DungeonStates.cpp)の時刻と比べる"""
    with open(os.path.join(GAME, "Tools", "GenerateMagicLevels.py"), encoding="utf-8") as f:
        fx = f.read()
    with open(os.path.join(GAME, "Application", "Flow", "DungeonStates.cpp"), encoding="utf-8") as f:
        view = f.read()
    find = lambda pattern, text: float(re.search(pattern, text, re.S).group(1))
    flashes = [float(v) for v in re.findall(r"\{ ([0-9.]+)f, [0-9.]+f \}", re.search(r"STORM_FLASHES\[\] = (.*?);", view, re.S).group(1))]
    items = (
        ("AbsoluteZero", "Cast", "粒", find(r"until = ([0-9.]+) if m\[\"level\"\] == 3", fx)),
        ("AbsoluteZero", "Cast", "光", find(r"FREEZE_TIME += ([0-9.]+)f", view)),
        ("Keraunos", "Cast", "光", flashes[1]),
        ("Keraunos", "Cast", "光", flashes[2]),
        ("Keraunos", "Cast", "粒", find(r"def keraunos_end\(m, c\):.*?at = ([0-9.]+)", fx)),
        ("BlackHole", "Hit", "粒", find(r"\nENGULF = ([0-9.]+)", fx)),
        ("BlackHole", "Hit", "光", find(r"ENGULF_TIME += ([0-9.]+)f", view)),
    )
    errors = []
    for name, kind, what, at in items:
        left, right = read(os.path.join(OUT, "%s_%s.wav" % (name, kind)))
        found = onset([a + b for a, b in zip(left, right)], at)
        print("  時刻 %s_%s: %s %.3f 秒 / 音 %.3f 秒" % (name, kind, what, at, found))
        if abs(found - at) > 1.0 / 60.0:
            errors.append("%s_%s: 音の山 %.3f 秒が %s の %.3f 秒から 1 フレームより離れている" % (name, kind, found, what, at))
    return errors


def check_tone():
    with multiprocessing.Pool() as pool:
        rows = pool.map(measure, load_jobs(), chunksize=1)
    errors = []
    for name, level, _, kind, loud, center, rise in rows:
        target = LOUDNESS[kind][level - 1]
        print("  %-22s %6.1f LUFS(目標 %.1f)%s" % (name + "_" + kind, loud, target, "  重心 %5.0f Hz  立ち上がり %3d ms" % (center, rise) if kind == "Cast" else ""))
        if abs(loud - target) > LOUDNESS_TOLERANCE:
            errors.append("%s_%s: 聞こえの大きさ %.1f が目標 %.1f から離れている" % (name, kind, loud, target))
    casts = [r for r in rows if r[3] == "Cast"]
    for i, a in enumerate(casts):
        for b in casts[i + 1:]:
            if a[1] == b[1] and max(a[5], b[5]) / min(a[5], b[5]) < 1.25 and max(a[6], b[6]) / min(a[6], b[6]) < 1.5:
                errors.append("%s と %s の音色が近い" % (a[0], b[0]))
    return errors


def check():
    errors, total, jobs = [], 0, load_jobs()
    count = {kind: sum(j[4] == kind for j in jobs) for kind in PEAKS}
    if count != {"Charge": 12, "Cast": 18, "Hit": 6}:
        errors.append("数が違う: %s" % count)
    for name, _, level, cast_time, kind, path, _ in jobs:
        label = "%s_%s" % (name, kind)
        if not os.path.exists(path):
            errors.append(label + ": 無い")
            continue
        total += os.path.getsize(path)
        with wave.open(path, "rb") as w:
            shape, frames = (w.getnchannels(), w.getsampwidth(), w.getframerate()), w.getnframes()
            samples = struct.unpack("<%dh" % (frames * shape[0]), w.readframes(frames))
        if shape != (1 if level == 1 else 2, 2, RATE):
            errors.append("%s: 形式が違う %s" % (label, shape))
        low, high = (cast_time + HOLD,) * 2 if kind == "Charge" else LENGTH_EXCEPT.get((name, kind), LENGTHS[kind][level - 1])
        if not low - 0.001 <= frames / RATE <= high + 0.001:
            errors.append("%s: 長さ %.3f 秒が %.2f〜%.2f の外" % (label, frames / RATE, low, high))
        peak = max(abs(v) for v in samples) / 32767.0
        if not 0.0 < peak <= PEAKS[kind][level - 1] + 1e-6:
            errors.append("%s: 一番大きい所 %.3f が上限 %.2f を超える" % (label, peak, PEAKS[kind][level - 1]))
    if total > TOTAL_MAX:
        errors.append("合計 %.1f MB が上限を超える" % (total / 1048576.0))
    if not errors:
        errors += check_tone() + check_times()
    print("%d 個 / 合計 %.1f MB / 問題 %d 件" % (len(jobs), total / 1048576.0, len(errors)))
    for e in errors:
        print("  " + e)
    return 1 if errors else 0


MIX_COUNT, MIX_SECONDS = 40, 60.0
CLIPS = {}


def load_clips():
    for job in load_jobs():
        CLIPS[(job[0], job[4])] = read(job[5])
    CLIPS["just"] = read(os.path.join(OUT, "Dodge_Just.wav"))


def simulate(seed):
    """ルールどおりに撃ち続ける 60 秒を混ぜる。戻り値は (最大の絶対値, 1.0 を超えたサンプルの数, 続けて超えた最長のサンプル数, 鳴らした数)"""
    rnd = random.Random(seed)
    with open(DATA, encoding="utf-8") as f:
        magics = json.load(f)["magics"]
    with open(os.path.join(os.path.dirname(DATA), "Growth.json"), encoding="utf-8") as f:
        dodge = json.load(f)["dodge"]
    frame, n = 1.0 / 60.0, int(MIX_SECONDS * RATE)
    left, right, count = [0.0] * n, [0.0] * n, 0

    def play(clip, at, stop=None, fade=0.0):
        """stop を渡すと、その時刻から fade 秒で消す"""
        s = int(at * RATE)
        for out, side in ((left, clip[0]), (right, clip[1])):
            end = min(len(side), n - s, len(side) if stop is None else int((stop + fade - at) * RATE))
            cut = end if stop is None else int((stop - at) * RATE)
            for i in range(max(0, end)):
                out[s + i] += side[i] if i < cut else side[i] * (1.0 - (i - cut) / (fade * RATE))

    t, slots, reslot, ready, dodge_ready, last = 0.0, [], 0.0, {}, 0.0, None
    while t < MIX_SECONDS:
        if t >= reslot:                                          # メニューで入れ替える
            slots, reslot = rnd.sample(magics, 3), t + rnd.uniform(4.0, 10.0)
        if t >= dodge_ready and rnd.random() < 0.02:             # 回避。半分はジャスト回避になる
            if rnd.random() < 0.5:
                play(CLIPS["just"], t + rnd.uniform(0.0, dodge["justWindow"]))
                count += 1
            t += dodge["duration"]
            dodge_ready = t + dodge["cooldown"]
            continue
        usable = [m for m in slots if ready.get(m["id"], 0.0) <= t]
        if not usable:
            t += frame
            continue
        magic = rnd.choice(usable)
        name, cast_time = magic["id"], magic.get("castTime", 0.0)
        if cast_time > 0.0:
            if t >= dodge_ready and rnd.random() < 0.15:         # 途中で回避してやめる
                stop = t + rnd.uniform(0.05, cast_time)
                play(CLIPS[(name, "Charge")], t, stop, 0.10)
                t, dodge_ready = stop + dodge["duration"], stop + dodge["duration"] + dodge["cooldown"]
                continue
            play(CLIPS[(name, "Charge")], t, t + cast_time, 0.03)
            t += cast_time
        play(CLIPS[(name, "Cast")], t)
        count += 1
        if (name, "Hit") in CLIPS:
            play(CLIPS[(name, "Hit")], t + rnd.uniform(frame, magic["range"] / magic["speed"]))
            count += 1
        ready[name] = t + magic["cooldown"]
        t += frame

    top, over, longest = 0.0, 0, 0
    for side in (left, right):
        run = 0
        for v in side:
            v = abs(v)
            top = max(top, v)
            run = run + 1 if v > 1.0 else 0
            over += v > 1.0
            longest = max(longest, run)
    return top, over, longest, count


def check_mix():
    with multiprocessing.Pool(initializer=load_clips) as pool:
        rows = pool.map(simulate, range(MIX_COUNT), chunksize=1)
    rate = sum(r[1] for r in rows) / (2.0 * MIX_COUNT * MIX_SECONDS * RATE)
    longest = max(r[2] for r in rows) / RATE * 1000.0
    ok = rate <= 0.0001 and longest <= 1.0
    print("%d 本 x %.0f 秒 / 音 %d 回 / 最大 %.2f / 1.0 を超えた割合 %.5f%%(0.01%% 以下)/ 続けて超えた最長 %.2f ms(1 ms 以下)/ %s" % (
        MIX_COUNT, MIX_SECONDS, sum(r[3] for r in rows), max(r[0] for r in rows), rate * 100.0, longest, "合格" if ok else "不合格"))
    return 0 if ok else 1


def reel(path):
    """ゲームで鳴るのと同じ重なりで、属性ごとに 1 → 2 → 3 段階の順に並べる。何秒に何が鳴るかも出す"""
    load_clips()
    jobs = {(j[1], j[2]): j for j in load_jobs()}
    events, t = [], 0.3
    for attribute in ("Fire", "Wind", "Ice", "Thunder", "Light", "Dark"):
        for level in (1, 2, 3):
            name, _, _, cast_time = jobs[(attribute, level)][:4]
            print("%5.1f 秒  %s(%d 段階目)" % (t, name, level))
            if cast_time:
                events.append((t, CLIPS[(name, "Charge")], cast_time))
                t += cast_time
            events.append((t, CLIPS[(name, "Cast")], None))
            end = t + len(CLIPS[(name, "Cast")][0]) / RATE
            if (name, "Hit") in CLIPS:
                events.append((t + 0.45, CLIPS[(name, "Hit")], None))
                end = max(end, t + 0.45 + len(CLIPS[(name, "Hit")][0]) / RATE)
            t = end + 0.4
    print("%5.1f 秒  FireBall の連打 6 回" % t)
    for i in range(6):
        events += [(t + 0.6 * i, CLIPS[("FireBall", "Cast")], None), (t + 0.6 * i + 0.45, CLIPS[("FireBall", "Hit")], None)]
    t += 4.8
    print("%5.1f 秒  ジャスト回避" % t)
    events.append((t, CLIPS["just"], None))
    t += 1.4
    print("%5.1f 秒  開始演出" % t)
    for name, at in (("Absorb", 0.0), ("Charge", 0.8), ("Blast", 1.6)):
        events.append((t + at, read(os.path.join(OUT, "Intro_%s.wav" % name)), None))
    n = int((t + 4.2) * RATE)
    left, right = [0.0] * n, [0.0] * n
    for at, clip, stop in events:
        s = int(at * RATE)
        for out, side in ((left, clip[0]), (right, clip[1])):
            for i, v in enumerate(side):
                e = 1.0 if stop is None else 1.0 - (i / RATE - stop) / 0.03
                if e <= 0.0 or s + i >= n:
                    break
                out[s + i] += v * min(1.0, e)
    data = bytearray()
    for a, b in zip(left, right):
        data += struct.pack("<hh", *(int(max(-1.0, min(1.0, v)) * 32767.0) for v in (a, b)))
    with wave.open(path, "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(bytes(data))
    return 0


def main():
    if "--check" in sys.argv:
        return check()
    if "--check-mix" in sys.argv:
        return check_mix()
    if "--reel" in sys.argv:
        return reel(sys.argv[sys.argv.index("--reel") + 1])
    names = sys.argv[1:]
    jobs = [j for j in load_jobs() if not names or j[0] in names]
    with multiprocessing.Pool() as pool:
        for path in pool.imap_unordered(build, jobs, chunksize=1):
            print("wrote", path)
    return 0


if __name__ == "__main__":
    sys.exit(main())
