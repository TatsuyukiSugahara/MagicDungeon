#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
開始の演出(Game/Docs/13_開始演出設計.md)の画像・板・粒を作る。標準ライブラリだけ。

  python Game/Tools/GenerateTitleIntro.py
    -> Assets/MagicDungeon/Effects/Textures/intro_glow.png     (128x128。芯のある、やわらかい光)
    -> Assets/MagicDungeon/Effects/Textures/intro_circle.png   (512x512。大きな魔法陣。文字の帯と星形の弦)
    -> Assets/MagicDungeon/Effects/Textures/intro_ring.png     (512x512。小さな魔法陣。花弁の弧と目盛り)
    -> Assets/MagicDungeon/Effects/Textures/intro_beam.png     (64x256。光線の側面。筋と、先へ消える濃さ)
    -> Assets/MagicDungeon/Effects/Textures/intro_beam.obj     (直径 1・長さ 1 の筒。+Z へ伸びる)
    -> Assets/MagicDungeon/Effects/Intro_*.particle

画像は白(RGB = 1)で形は透明度だけ(色は .particle の color)。乱数は種を固定するので、再実行で同じバイト列になる。
時刻は TitleIntro.cpp と合わせる: 粒を出す時刻からの秒で書いてある(各関数の説明)。
"""
import json
import math
import os
import random

from GenerateMagicEffects import between, burst, color_value, const, curve, emitter, gradient, particle
from PngWriter import GAME, write_png

FX = os.path.join(GAME, "Assets", "MagicDungeon", "Effects")
TEX = os.path.join(FX, "Textures")
TEX_REF = "Assets/MagicDungeon/Effects/Textures/"

# 色: 吸った火(橙)から白金へ
EMBER = (1.0, 0.42, 0.10)
FLAME = (1.0, 0.62, 0.22)
GOLD = (1.0, 0.80, 0.42)
PALE = (1.0, 0.94, 0.78)


# ---- 画像 -------------------------------------------------------------------

def white(a):
    return 255.0, 255.0, 255.0, 255.0 * min(1.0, max(0.0, a))


def line(d, half):
    """中心線からの距離 d の線。芯の外に薄い光を付ける"""
    d = abs(d)
    return max(0.0, 1.0 - max(0.0, d - half) / half) + 0.22 * math.exp(-(d / (half * 5.0)) ** 2)


def segment(px, py, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay
    t = max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / max(1e-9, dx * dx + dy * dy)))
    return math.hypot(px - ax - dx * t, py - ay - dy * t)


def glow(x, y):
    r = math.hypot(x / 64.0 - 1.0, y / 64.0 - 1.0)
    fade = max(0.0, 1.0 - r) ** 1.4
    return white(fade * (0.50 * math.exp(-(r / 0.60) ** 2) + 0.75 * math.exp(-(r / 0.24) ** 2)))


def make_glyphs(count):
    """読めない文字。縦の軸 1 本に、短い枝を 2〜3 本付ける(どこかの字に見えないよう、毎回ちがう組み合わせ)"""
    rnd = random.Random(7)
    glyphs = []
    for _ in range(count):
        strokes = [(0.0, -1.0, 0.0, 1.0)] if rnd.random() < 0.7 else [(-0.5, -1.0, -0.5, 0.6), (0.5, -0.6, 0.5, 1.0)]
        for _ in range(rnd.randint(2, 3)):
            y = rnd.choice((-0.9, -0.45, 0.0, 0.45, 0.9))
            strokes.append((0.0, y, rnd.choice((-0.7, 0.7)), y + rnd.choice((-0.5, 0.0, 0.5))))
        glyphs.append(strokes)
    return glyphs


GLYPHS = make_glyphs(28)


def circle(x, y):
    u, v = x / 256.0 - 1.0, y / 256.0 - 1.0
    r, ang = math.hypot(u, v), math.atan2(u, -v)
    if r > 0.99:
        return white(0.0)
    a = line(r - 0.95, 0.0065) + 0.8 * line(r - 0.925, 0.0025) + line(r - 0.775, 0.0045) + 0.7 * line(r - 0.52, 0.0035)
    if 0.78 < r < 0.92:                                       # 文字の帯
        step = 2.0 * math.pi / len(GLYPHS)
        k = round(ang / step)
        cx, cy = r * math.sin(ang - k * step), (r * math.cos(ang - k * step) - 0.85)
        d = min(segment(cx, cy, *(c * s for c, s in zip(stroke, (0.032, 0.046, 0.032, 0.046)))) for stroke in GLYPHS[k % len(GLYPHS)])
        a += line(d, 0.0045)
    if r < 0.78:                                              # 9 つの点を 4 つ飛びに結ぶ星と、頂点の小さな輪
        for i in range(9):
            t = i * 2.0 * math.pi / 9.0
            a += 0.55 * line(u * math.sin(t) - v * math.cos(t) - 0.775 * math.cos(math.pi * 4.0 / 9.0), 0.0025)
            a += 0.8 * line(math.hypot(u - 0.65 * math.sin(t), v + 0.65 * math.cos(t)) - 0.055, 0.0035)
    a += 0.10 * max(0.0, 1.0 - r / 0.95)
    return white(a)


def ring(x, y):
    u, v = x / 256.0 - 1.0, y / 256.0 - 1.0
    r, ang = math.hypot(u, v), math.atan2(u, -v)
    if r > 0.99:
        return white(0.0)
    a = line(r - 0.94, 0.008) + 0.8 * line(r - 0.70, 0.004) + 0.8 * line(r - 0.34, 0.004)
    k = round(ang / (math.pi / 24.0))                         # 48 の目盛り。6 つごとに長い
    if (0.76 if k % 6 == 0 else 0.86) < r < 0.92:
        a += line(r * math.sin(ang - k * math.pi / 24.0), 0.0055 if k % 6 == 0 else 0.003)
    if r < 0.71:                                              # 8 枚の花弁
        for i in range(8):
            t = i * math.pi / 4.0
            a += 0.6 * line(math.hypot(u - 0.35 * math.sin(t), v + 0.35 * math.cos(t)) - 0.35, 0.003)
    return white(a)


def make_streaks():
    rnd = random.Random(19)
    return [(rnd.random(), rnd.uniform(0.010, 0.045), rnd.uniform(0.35, 1.0), rnd.uniform(0.5, 1.0)) for _ in range(14)]


STREAKS = make_streaks()


def beam(x, y):
    u, v = x / 64.0, 1.0 - y / 256.0                          # v = 0 が手元、1 が先
    a = 0.16
    for pos, half, power, reach in STREAKS:
        d = abs(u - pos)
        a += power * math.exp(-(min(d, 1.0 - d) / half) ** 2) * max(0.0, 1.0 - v / reach * 0.8)
    return white(a * min(1.0, v / 0.03) * (1.0 - v) ** 0.7)


def beam_obj():
    sides, lines = 16, ["# 自動生成: 光線の筒。直径 1・長さ 1、+Z へ伸びる。両面"]
    for i in range(sides + 1):
        t = 2.0 * math.pi * i / sides
        for z in (0.0, 1.0):
            lines.append("v %.6f %.6f %.6f" % (0.5 * math.cos(t), 0.5 * math.sin(t), z))
            lines.append("vt %.6f %.6f" % (i / sides, z))
            lines.append("vn %.6f %.6f 0.000000" % (math.cos(t), math.sin(t)))
    for i in range(sides):
        a = 2 * i + 1
        for tri in ((a, a + 2, a + 3), (a, a + 3, a + 1), (a, a + 3, a + 2), (a, a + 1, a + 3)):
            lines.append("f " + " ".join("%d/%d/%d" % (n, n, n) for n in tri))
    return "\n".join(lines) + "\n"


# ---- 粒 ---------------------------------------------------------------------

def soft(e, texture="intro_glow.png"):
    e["renderer"]["texture"] = TEX_REF + texture
    return e


def fade(alphas, colors=((0.0, (1, 1, 1)), (1.0, (1, 1, 1)))):
    g = gradient(list(colors), list(alphas))
    # エンジンの読み込み(ParticleLoader の BakeGradient)は、色が 4 要素でないと白として扱う。仕様の 3 要素では色が変わらないので、4 要素で書く
    for key in g["colorKeys"]:
        key["color"].append(1.0)
    return {"enabled": True, "gradient": g}


def sizes(points):
    return {"enabled": True, "size": curve(list(points))}


def stream(name, duration, rate, lifetime, speed, size, color, shape, alpha=1.0, space="World", pos=(0, 0, 0), rot=(0, 0, 0), delay=0.0,
           gravity=0.0, life_color=None, life_size=None, stretch=None, rise=None, loop=False, cap=None):
    """続けて出す粒"""
    top = lifetime.get("max", lifetime.get("constant", 1.0))
    peak = rate if not isinstance(rate, dict) else rate["multiplier"] * max(k["value"] for k in rate["curve"]["keys"])
    e = soft(emitter(name, duration=duration, looping=loop, simulationSpace=space, maxParticles=cap or int(peak * top) + 8,
                     localPosition=list(pos), localRotationEuler=list(rot), startDelay=delay, gravityModifier=const(gravity),
                     initial={"lifetime": lifetime, "speed": speed, "size": size, "color": color_value(color, alpha)},
                     emission={"rateOverTime": rate if isinstance(rate, dict) else const(rate)}, shape=shape,
                     colorOverLifetime=life_color or fade([(0.0, 0.0), (0.15, 1.0), (1.0, 0.0)]),
                     sizeOverLifetime=life_size or sizes([(0.0, 1.0), (1.0, 0.3)])))
    if stretch:
        e["renderer"].update({"type": "StretchedBillboard", "lengthScale": stretch, "speedScale": 0.02})
    if rise:
        e["velocityOverLifetime"] = {"enabled": True, "linearX": const(0), "linearY": rise, "linearZ": const(0), "space": "World"}
    return e


def picture(name, texture, lifetime, size, color, points, alphas, pos=(0, 0, 0), delay=0.0, floor=False, stand=False, spin=0.0, tilt=0.0,
            alpha=1.0, space="Local"):
    """画像 1 枚。floor なら床に寝かせ、stand なら魔女の前向きに正対させて立てる。どちらでもなければカメラを向く"""
    e = soft(burst(name, 1, const(lifetime), const(0), const(size), color, {"enabled": False}, space=space, fade=False, local_pos=list(pos), delay=delay), texture)
    e["initial"]["color"] = color_value(color, alpha)
    if floor or stand:
        e["renderer"].update({"type": "Mesh", "mesh": TEX_REF + "floor_quad.obj"})
    if floor:
        e["localRotationEuler"] = [90, 0, 0]
    e["initial"]["rotation"] = const(tilt)
    e["sizeOverLifetime"] = sizes(points)
    e["colorOverLifetime"] = fade(alphas)
    if spin:
        e["rotationOverLifetime"] = {"enabled": True, "angularVelocity": const(spin)}
    return e


# 出た瞬間の粒には時間の色がまだ掛からないので、最初の色を GOLD にして、そこからの割合で橙へ変える
COOL = ((0.0, (1, 1, 1)), (0.3, (1.0, 0.78, 0.52)), (1.0, (1.0, 0.52, 0.24)))


def flame():
    """松明から手へ飛ぶ火。エンティティごと動き、尾はワールドに残る"""
    return particle("Intro_Flame", [
        stream("core", 1.0, 40, const(0.10), const(0), const(0.75), FLAME, {"enabled": False}, alpha=0.85, space="Local", loop=True,
               life_size=sizes([(0.0, 1.0), (1.0, 0.8)])),
        stream("trail", 1.0, 130, between(0.22, 0.40), between(0.0, 0.3), between(0.34, 0.60), GOLD, {"type": "Sphere", "radius": 0.06}, alpha=0.34,
               loop=True, life_color=fade([(0.0, 1.0), (1.0, 0.0)], COOL), life_size=sizes([(0.0, 1.0), (1.0, 0.1)])),
        stream("spark", 1.0, 45, between(0.25, 0.50), between(0.3, 1.2), between(0.06, 0.13), GOLD, {"type": "Sphere", "radius": 0.08}, loop=True, gravity=0.15),
    ])


def orb():
    """掲げた手の上の光の玉。掲げきった時(0.30)に出し、発射(1.90)まで 1.6 秒。1.45 から縮んで静止する"""
    span = 1.60

    def grow(k):
        return curve([(0.0, 0.10 * k), (0.45, 0.62 * k), (0.88, 1.0 * k), (0.97, 0.42 * k), (1.0, 0.40 * k)])

    pull = curve([(0.0, 0.3), (0.25, 1.0), (0.80, 1.0), (0.88, 0.0), (1.0, 0.0)])
    pull["multiplier"] = 230.0
    return particle("Intro_Orb", [
        stream("halo", span, 40, const(0.12), const(0), grow(1.7), EMBER, {"enabled": False}, alpha=0.42, space="Local", life_size=sizes([(0.0, 1.0), (1.0, 1.0)])),
        stream("core", span, 40, const(0.10), const(0), grow(0.75), PALE, {"enabled": False}, alpha=0.95, space="Local", life_size=sizes([(0.0, 1.0), (1.0, 1.0)])),
        # 周りから吸い込まれる光の筋と粒(初速が負 = 中心へ)
        stream("pull", span, pull, const(0.34), const(-3.0), between(0.050, 0.090), GOLD, {"type": "Sphere", "radius": 1.15, "radiusThickness": 0.15},
               stretch=7.0, life_color=fade([(0.0, 0.0), (0.4, 1.0), (1.0, 0.9)])),
        stream("mote", span * 0.85, 70, between(0.45, 0.60), const(-1.5), between(0.10, 0.20), FLAME, {"type": "Sphere", "radius": 0.9, "radiusThickness": 0.4}),
        # 玉を囲む小さな魔法陣 2 枚(逆向きに回る)
        picture("rune", "intro_ring.png", 1.55, 1.15, GOLD, [(0.0, 0.2), (0.3, 0.8), (0.9, 1.0), (1.0, 0.5)], [(0.0, 0.0), (0.15, 0.8), (0.92, 0.9), (1.0, 0.0)], spin=110),
        picture("rune2", "intro_ring.png", 1.40, 0.70, PALE, [(0.0, 0.2), (0.3, 0.8), (0.9, 1.0), (1.0, 0.4)], [(0.0, 0.0), (0.2, 0.7), (0.92, 0.8), (1.0, 0.0)],
                delay=0.15, spin=-170),
    ])


def aura():
    """魔女のまわり。足元に置き、演出の始め(0.10)から発射まで 1.8 秒"""
    span = 1.80
    build = curve([(0.0, 0.15), (0.5, 0.7), (0.88, 1.0), (0.92, 0.0), (1.0, 0.0)])

    def rate(k):
        r = json.loads(json.dumps(build))
        r["multiplier"] = k
        return r

    show = [(0.0, 0.0), (0.18, 0.75), (0.86, 1.0), (1.0, 0.0)]
    return particle("Intro_Aura", [
        # 足元の魔法陣(外は文字の帯、内は花弁。逆向きに回る)
        picture("circle", "intro_circle.png", 1.95, 4.4, GOLD, [(0.0, 0.35), (0.22, 0.98), (0.88, 1.0), (1.0, 1.35)], show, pos=(0, 0.04, 0), floor=True, spin=32),
        picture("inner", "intro_ring.png", 1.85, 2.3, FLAME, [(0.0, 0.2), (0.25, 1.0), (0.88, 1.0), (1.0, 1.5)], show, pos=(0, 0.06, 0), delay=0.10, floor=True, spin=-60),
        picture("floor", "intro_glow.png", 1.85, 5.6, EMBER, [(0.0, 0.5), (0.8, 1.0), (1.0, 1.0)], show, pos=(0, 0.05, 0), floor=True, alpha=0.45),
        # 魔法陣の縁から立ち昇る光の柱と、体のまわりを昇る粒
        stream("pillar", span, rate(110), between(0.40, 0.70), const(0), between(0.050, 0.100), GOLD, {"type": "Circle", "radius": 2.05, "radiusThickness": 0.08},
               stretch=9.0, rise=between(1.6, 3.4)),
        stream("rise", span, rate(230), between(0.60, 1.00), const(0), between(0.060, 0.150), GOLD, {"type": "Circle", "radius": 1.15, "radiusThickness": 0.75},
               rise=between(0.8, 2.2)),
        stream("ember", span, rate(90), between(0.70, 1.10), between(0.1, 0.4), between(0.12, 0.26), EMBER, {"type": "Sphere", "radius": 0.9}, pos=(0, 0.7, 0), alpha=0.8,
               rise=between(0.4, 1.0)),
        # 床を這って足元へ集まる光
        stream("gather", span * 0.85, rate(110), const(0.55), const(-3.6), between(0.06, 0.10), FLAME, {"type": "Circle", "radius": 2.9, "radiusThickness": 0.3},
               pos=(0, 0.08, 0), stretch=6.0),
    ])


def ribbon():
    """魔女のまわりを回って昇るリボン。エンティティごと動き、尾はワールドに残る"""
    return particle("Intro_Ribbon", [
        stream("band", 1.0, 300, const(0.50), const(0), const(0.24), GOLD, {"enabled": False}, alpha=0.26, loop=True,
               life_color=fade([(0.0, 1.0), (0.5, 0.6), (1.0, 0.0)], COOL), life_size=sizes([(0.0, 1.0), (1.0, 0.15)])),
        stream("dust", 1.0, 110, between(0.40, 0.75), between(0.05, 0.45), between(0.05, 0.12), GOLD, {"type": "Sphere", "radius": 0.06}, loop=True, gravity=-0.03),
    ])


def gate():
    """前方に並ぶ 3 枚の魔法陣(砲身)。足元に置き、暗くなった時(1.10)に出す。発射は 0.80 秒後"""
    out = []
    for i, (z, size, texture, spin) in enumerate(((1.6, 2.3, "intro_ring.png", 90), (3.4, 3.0, "intro_circle.png", -70), (6.0, 3.8, "intro_ring.png", 55))):
        delay = 0.13 * i
        life = 1.12 - delay
        hit = (0.80 - delay) / life
        out.append(picture("gate%d" % i, texture, life, size, (GOLD, FLAME, GOLD)[i], [(0.0, 1.7), (0.18, 0.97), (0.25, 1.0), (hit, 1.0), (1.0, 1.7)],
                           [(0.0, 0.0), (0.18, 0.75), (hit, 0.65), (hit + 0.05, 1.0), (1.0, 0.0)], pos=(0, 1.35, z), delay=delay, stand=True, spin=spin))
    return particle("Intro_Gate", out)


def blast():
    """発射。振り下ろした手の前に置く。+Z が撃つ向き"""
    hold = [(0.0, 0.0), (0.05, 1.0), (0.50, 0.9), (1.0, 0.0)]

    def tube(name, wide, color, alpha, lifetime):
        e = picture(name, "intro_beam.png", lifetime, 1.0, color, [(0.0, 1.0), (1.0, 1.0)], hold, alpha=alpha)
        e["renderer"].update({"type": "Mesh", "mesh": TEX_REF + "intro_beam.obj"})
        e["initial"]["size3D"] = {"x": const(wide), "y": const(wide), "z": const(27.0)}
        return e

    out = [tube("beamOuter", 3.0, EMBER, 0.60, 0.70), tube("beam", 2.0, GOLD, 0.85, 0.66), tube("beamCore", 1.0, PALE, 1.0, 0.60)]
    # 真後ろから見ると筒は細く見えるので、光の玉を奥へ並べて芯を作る
    for i in range(9):
        z = 0.4 + 0.45 * i + 0.28 * i * i
        out.append(picture("node%d" % i, "intro_glow.png", 0.62, 2.4 + 0.25 * i, GOLD if i % 2 else FLAME, [(0.0, 0.6), (0.15, 1.0), (1.0, 0.45)], hold,
                           pos=(0, 0, z), delay=0.012 * i, alpha=0.30))
    wave = [(0.0, 1.0), (0.4, 0.8), (1.0, 0.0)]
    grow = [(0.0, 0.10), (0.35, 0.70), (1.0, 1.0)]
    out += [
        picture("flash", "intro_glow.png", 0.30, 6.0, PALE, [(0.0, 0.6), (0.2, 1.0), (1.0, 0.6)], [(0.0, 1.0), (0.3, 0.8), (1.0, 0.0)]),
        picture("glint", "just_glint.png", 0.34, 6.5, PALE, [(0.0, 0.3), (0.2, 1.0), (1.0, 0.5)], [(0.0, 1.0), (0.3, 1.0), (1.0, 0.0)], tilt=8),
        # 正面へ広がる輪 2 枚と、床を走る輪
        picture("shock", "just_wave.png", 0.42, 5.2, GOLD, grow, wave, pos=(0, 0, 0.6), stand=True),
        picture("shock2", "just_wave.png", 0.46, 5.0, FLAME, grow, wave, pos=(0, 0, 4.5), delay=0.06, stand=True),
        picture("ground", "just_wave.png", 0.60, 11.0, GOLD, grow, wave, pos=(0, -1.02, 0), floor=True),
        # 光線と一緒に飛ぶ筋、散る火花、後ろへ抜ける風
        soft(burst("rush", 70, between(0.25, 0.45), between(38.0, 64.0), between(0.08, 0.16), PALE, {"type": "Cone", "angle": 3.5, "radius": 0.9}, rotation=[90, 0, 0],
                   times=(0.0, 0.08, 0.16, 0.24), duration=0.3, renderer={"type": "StretchedBillboard", "lengthScale": 14.0, "speedScale": 0.02})),
        soft(burst("spark", 110, between(0.45, 0.95), between(3.0, 11.0), between(0.07, 0.18), GOLD, {"type": "Sphere", "radius": 0.2}, gravity=0.45)),
        soft(burst("wind", 60, between(0.25, 0.45), between(5.0, 10.0), between(0.06, 0.10), FLAME, {"type": "Cone", "angle": 28.0, "radius": 0.6}, rotation=[-90, 0, 0],
                   renderer={"type": "StretchedBillboard", "lengthScale": 9.0, "speedScale": 0.02})),
    ]
    return particle("Intro_Blast", out)


def after():
    """発射のあとの余韻。足元に置き、発射と同時に出す。奥の光と、通路いっぱいに舞う金の粒"""
    air = {"type": "Box", "boxSize": [5.2, 3.4, 22.0]}
    drift = [(0.0, 0.0), (0.12, 1.0), (0.7, 0.9), (1.0, 0.0)]
    dust = soft(burst("dust", 420, between(1.1, 1.7), between(0.1, 0.5), between(0.08, 0.22), GOLD, air, local_pos=[0, 1.9, 11.0], delay=0.12, gravity=0.02))
    ember = soft(burst("ember", 150, between(1.1, 1.7), between(0.2, 0.7), between(0.14, 0.34), EMBER, air, local_pos=[0, 1.5, 11.0], delay=0.16, gravity=-0.03))
    for e in (dust, ember):
        e["colorOverLifetime"] = fade(drift)
    return particle("Intro_After", [
        picture("far", "intro_glow.png", 1.60, 24.0, FLAME, [(0.0, 0.2), (0.2, 0.8), (1.0, 1.3)], [(0.0, 0.0), (0.12, 1.0), (1.0, 0.85)], pos=(0, 1.6, 25.0), delay=0.22),
        picture("farCore", "intro_glow.png", 1.60, 11.0, PALE, [(0.0, 0.2), (0.2, 0.9), (1.0, 1.7)], [(0.0, 0.0), (0.12, 1.0), (1.0, 1.0)], pos=(0, 1.6, 24.5), delay=0.24),
        dust, ember,
    ])


def main():
    os.makedirs(TEX, exist_ok=True)
    write_png(os.path.join(TEX, "intro_glow.png"), 128, 128, glow)
    write_png(os.path.join(TEX, "intro_circle.png"), 512, 512, circle)
    write_png(os.path.join(TEX, "intro_ring.png"), 512, 512, ring)
    write_png(os.path.join(TEX, "intro_beam.png"), 64, 256, beam)
    with open(os.path.join(TEX, "intro_beam.obj"), "w", encoding="utf-8", newline="\n") as f:
        f.write(beam_obj())
    for data in (flame(), orb(), aura(), ribbon(), gate(), blast(), after()):
        path = os.path.join(FX, data["name"] + ".particle")
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(json.dumps(data, ensure_ascii=False, indent=1) + "\n")
        print("wrote", os.path.relpath(path, GAME))


if __name__ == "__main__":
    main()
