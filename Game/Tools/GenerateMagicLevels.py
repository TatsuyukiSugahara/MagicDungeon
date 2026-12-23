#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
2 段階目の魔法と極大魔法(Game/Docs/14_魔法の段階設計.md §5.1)の画像・形・粒を作る。Pillow と NumPy を使う(画像だけ)。

  uv run --with pillow --with numpy python Game/Tools/GenerateMagicLevels.py [--only Inferno,...] [--no-textures]
    -> Assets/MagicDungeon/Effects/Textures/lv_*.png・lv_*.obj
    -> Assets/MagicDungeon/Effects/<魔法ID>_<Charge|Cast|Area|Body|Hit>.particle

範囲は Magic.json の値から作る(値を変えたら、もう一度動かす)。描く場面はアイコン(GenerateMagicIcons.py)に合わせる。
どれも +Z が撃つ向きで、Area は足元、Cast は手元(高さ 1.0 m)、Body と Hit は弾の中心に置かれる。時刻は放った瞬間からの秒。
"""
import argparse
import json
import math
import os
import random

from GenerateMagicEffects import between, burst, const, curve
from GenerateTitleIntro import FX, TEX, TEX_REF, fade, picture, sizes, soft, stream
from PngWriter import GAME

DATA = os.path.join(GAME, "Assets", "MagicDungeon", "Data", "Magic.json")

# 属性の色: 深い・主役・明るい・ほぼ白
PALETTE = {
    "Fire":    ((1.0, 0.20, 0.04), (1.0, 0.45, 0.10), (1.0, 0.72, 0.28), (1.0, 0.93, 0.72)),
    "Wind":    ((0.05, 0.55, 0.38), (0.20, 0.90, 0.62), (0.55, 1.0, 0.82), (0.88, 1.0, 0.95)),
    "Ice":     ((0.08, 0.30, 0.95), (0.25, 0.62, 1.0), (0.60, 0.88, 1.0), (0.90, 0.98, 1.0)),
    "Thunder": ((0.42, 0.26, 1.0), (1.0, 0.66, 0.12), (1.0, 0.86, 0.38), (1.0, 0.97, 0.82)),
    "Light":   ((1.0, 0.62, 0.20), (1.0, 0.80, 0.42), (1.0, 0.92, 0.68), (1.0, 0.99, 0.92)),
    "Dark":    ((0.30, 0.05, 0.85), (0.55, 0.20, 1.0), (0.80, 0.55, 1.0), (0.95, 0.86, 1.0)),
}
HOLD = [(0.0, 0.0), (0.06, 1.0), (0.55, 0.9), (1.0, 0.0)]
SNAP = [(0.0, 1.0), (0.35, 0.8), (1.0, 0.0)]
GROW = [(0.0, 0.10), (0.35, 0.72), (1.0, 1.0)]


# ---- 画像と形 ----------------------------------------------------------------

def make_textures():
    import numpy as np
    from PIL import Image
    import GenerateMagicIcons as ic
    X, Y, R, A = ic.X, ic.Y, ic.R, ic.A

    def save(name, alpha, size=256, box=None):
        """白い絵。形は透明度だけ(色は粒が付ける)"""
        im = Image.fromarray((ic.sat(alpha) * 255 + 0.5).astype("uint8"), "L").resize(size if isinstance(size, tuple) else (size, size), Image.LANCZOS)
        out = Image.new("RGBA", im.size, (255, 255, 255, 0))
        out.putalpha(im)
        out.save(os.path.join(TEX, name))

    # 炎・煙・霧に使う、ちぎれた雲
    n = ic.noise(301, X * 0.30, Y * 0.30) * 0.6 + ic.noise(302, X * 0.75, Y * 0.75) * 0.4
    save("lv_puff.png", ic.step(0.95, 0.15, R + (n - 0.5) * 1.1) * (0.25 + 1.0 * n) * ic.step(1.0, 0.82, R), 128)

    # 稲妻 3 種: 下(手元)から上(先)へ。左右の端は必ず空ける
    for k in range(3):
        m = np.zeros((ic.N, ic.N))
        pts = ic.bolt_points(310 + k * 7, (0.0, 1.0), (0.0, -1.0), 0.75, 7, 0.58)
        m = np.maximum(m, ic.poly(pts, 0.075))
        rnd = np.random.RandomState(320 + k)
        for _ in range(7):
            i = rnd.randint(len(pts) // 10, len(pts) * 9 // 10)
            p, sg = pts[i], 1 if rnd.rand() < 0.5 else -1
            q = (p[0] + sg * (0.35 + 0.35 * rnd.rand()), p[1] - 0.12 - 0.30 * rnd.rand())
            m = np.maximum(m, 0.75 * ic.poly(ic.bolt_points(i + k, p, q, 0.5, 5, 0.65), 0.022))
        a = ic.blur(m, 0.006) * 1.0 + ic.blur(m, 0.05) * 0.55 + ic.blur(m, 0.13) * 0.25
        save("lv_bolt%d.png" % k, a * ic.step(1.0, 0.80, np.abs(X)), (128, 512))

    # 風の刃(向こう = 画像の上へ飛ぶ三日月)
    r = np.hypot(X, Y - 0.45)
    a = np.abs(np.arctan2(X, -(Y - 0.45)))
    w = 0.36 * ic.sat(1 - (a / 1.15) ** 2) + 1e-3
    inner = (1.0 - r) / w
    grain = ic.noise(331, a * 0.10, r * 1.6, 1.3)
    save("lv_slash.png", ic.step(0, 0.05, inner) * ic.sat(1 - inner) ** 1.3 * (0.35 + 0.9 * grain) + np.exp(-((r - 0.985) / 0.014) ** 2) * ic.step(1.15, 0.8, a))

    # 竜巻の側面: 斜めに巻く筋。横はつながる
    u, v = (X + 1) / 2, (Y + 1) / 2
    n = ic.noise(341, u + v * 0.9, v * 0.55 + u * 0.0, 1.2)
    band = 0.5 + 0.5 * np.sin((u * 2 + v * 5 + (n - 0.5) * 1.3) * math.tau)
    save("lv_twist.png", (0.10 + 1.0 * band ** 3 * n * 1.5) * ic.step(0.0, 0.18, v) * ic.step(1.0, 0.90, v))

    # 雪の結晶
    flake = np.zeros((ic.N, ic.N))
    for k in range(6):
        t = math.radians(60 * k + 90)
        c, q = math.cos(t), -math.sin(t)

        def at(d, o=0.0):
            return c * d - q * o, q * d + c * o
        flake = np.maximum(flake, ic.poly([at(0), at(0.93)], 0.030))
        for d in (0.30, 0.52, 0.72):
            ln = 0.27 - 0.24 * abs(d - 0.45)
            for sg in (-1, 1):
                flake = np.maximum(flake, ic.poly([at(d), at(d + ln * 0.6, sg * ln)], 0.020))
    save("lv_flake.png", ic.blur(flake, 0.004) + 0.5 * ic.blur(flake, 0.035) + 0.12 * ic.step(1.0, 0.0, R))

    # 光の翼(後ろから見る。中央は空ける)
    wing = np.zeros((ic.N, ic.N))
    for row, (count, base, reach, thin) in enumerate(((13, 68, 0.95, 0.040), (10, 60, 0.62, 0.034), (7, 50, 0.36, 0.028))):
        for sg in (-1, 1):
            for k in range(count):
                q0 = k / (count - 1)
                a0 = math.radians(base - 118 * q0)
                ln = reach * (1 - 0.52 * q0 ** 1.3)
                left, right = [], []
                for i in range(25):
                    q = i / 24
                    t = a0 - 0.50 * q * (1 - 0.5 * q0)
                    px, py = 0.10 + math.cos(t) * ln * q, 0.12 - math.sin(t) * ln * q
                    hw = thin * math.sin(math.pi * min(1.0, q * 0.95 + 0.03)) ** 0.6
                    left.append((sg * (px + math.sin(t) * hw), py + math.cos(t) * hw))
                    right.append((sg * (px - math.sin(t) * hw), py - math.cos(t) * hw))
                f = ic.poly(left + right[::-1])
                g = ic.sat(np.hypot(X - sg * 0.10, Y - 0.12) / ln)
                wing = np.maximum(wing * (1 - 0.65 * f), f * (0.10 + 0.55 * g ** 2.2))
                wing = np.maximum(wing, 0.9 * ic.poly(left, 0.007))
    save("lv_wing.png", ic.blur(wing, 0.003) + 0.35 * ic.blur(wing, 0.05))

    # 黒い穴: まわる円盤(足す光)と、芯の黒(重ねる影)
    twist = A - 2.4 * np.log(R + 0.05)
    n = ic.noise(351, np.cos(twist) * 0.22, np.sin(twist) * 0.22, 1.5)
    save("lv_swirl.png", ic.step(0.36, 0.48, R) * ic.step(0.98, 0.45, R) * (0.10 + 1.25 * ic.step(0.35, 0.85, n)) + np.exp(-((R - 0.40) / 0.022) ** 2))
    dark = Image.fromarray((ic.step(1.0, 0.80, R) * 255).astype("uint8"), "L").resize((128, 128), Image.LANCZOS)
    out = Image.new("RGBA", dark.size, (4, 0, 10, 0))
    out.putalpha(dark)
    out.save(os.path.join(TEX, "lv_core.png"))

    # 氷の結晶に貼る絵: 横 = 面ごとの明るさ、縦 = 根元から先
    im = Image.new("RGBA", (96, 128))
    for x in range(96):
        face = (0.95, 0.40, 0.70, 1.0, 0.32, 0.62)[x // 16]
        for y in range(128):
            v = 1.0 - y / 127.0                                      # 根元 0、先 1
            edge = 1.0 if x % 16 in (0, 15) else 0.0
            k = min(1.0, face * (0.45 + 0.75 * v) + 0.45 * edge)
            c = tuple(int(255 * min(1.0, lo + (hi - lo) * k)) for lo, hi in ((0.01, 0.74), (0.10, 0.94), (0.45, 1.0)))
            im.putpixel((x, y), c + (int(255 * min(1.0, 0.86 + 0.14 * face)),))
    im.save(os.path.join(TEX, "lv_ice.png"))


def write_obj(name, note, verts, faces, both=True):
    """verts: (位置, uv)。faces: 添字の三つ組。both なら裏面も張る"""
    lines = ["# 自動生成: " + note]
    for (x, y, z), (u, v) in verts:
        lines += ["v %.6f %.6f %.6f" % (x, y, z), "vt %.6f %.6f" % (u, v), "vn 0.000000 1.000000 0.000000"]
    for a, b, c in faces:
        for tri in ((a, b, c), (a, c, b)) if both else ((a, b, c),):
            lines.append("f " + " ".join("%d/%d/%d" % (n + 1, n + 1, n + 1) for n in tri))
    with open(os.path.join(TEX, name), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")


def make_meshes():
    # +Z へ伸びる板(長さ 1・幅 1)。稲妻を貼る
    verts, faces = [], []
    for ax, ay in ((1, 0),):
        b = len(verts)
        verts += [((-0.5 * ax, -0.5 * ay, 0), (0, 0)), ((0.5 * ax, 0.5 * ay, 0), (1, 0)), ((0.5 * ax, 0.5 * ay, 1), (1, 1)), ((-0.5 * ax, -0.5 * ay, 1), (0, 1))]
        faces += [(b, b + 1, b + 2), (b, b + 2, b + 3)]
    write_obj("lv_strip.obj", "細長い板。+Z へ長さ 1", verts, faces)

    # 氷の結晶: 六角柱の先を尖らせた形。+Z が先。太さ 1(直径)・長さ 1
    verts, faces = [], []
    for k in range(6):
        t0, t1 = math.tau * k / 6, math.tau * (k + 1) / 6
        u0, u1 = (k * 16 + 0.5) / 96, (k * 16 + 15.5) / 96
        b = len(verts)
        ring = lambda t, r, z: (math.cos(t) * r, math.sin(t) * r, z)
        verts += [(ring(t0, 0.36, 0), (u0, 0)), (ring(t1, 0.36, 0), (u1, 0)), (ring(t0, 0.5, 0.52), (u0, 0.5)), (ring(t1, 0.5, 0.52), (u1, 0.5)),
                  ((0.05, 0.03, 1.0), ((u0 + u1) / 2, 1))]
        faces += [(b, b + 1, b + 3), (b, b + 3, b + 2), (b + 2, b + 3, b + 4)]
    write_obj("lv_crystal.obj", "氷の結晶。+Z が先", verts, faces)

    # 竜巻: 上(+Z)へ開く筒。高さ 1・上の直径 1
    verts, faces = [], []
    sides, rows = 24, 10
    for j in range(rows + 1):
        h = j / rows
        r = 0.5 * (0.16 + 0.84 * h ** 1.5)
        for i in range(sides + 1):
            t = math.tau * i / sides
            verts.append(((math.cos(t) * r, math.sin(t) * r, h), (i / sides * 2, h)))
    for j in range(rows):
        for i in range(sides):
            a = j * (sides + 1) + i
            faces += [(a, a + 1, a + sides + 2), (a, a + sides + 2, a + sides + 1)]
    write_obj("lv_funnel.obj", "竜巻の筒。+Z が上", verts, faces)


# ---- 部品 --------------------------------------------------------------------

def solid(name, mesh, texture, lifetime, size3, color, points, alphas, pos=(0, 0, 0), rot=(0, 0, 0), delay=0.0, alpha=1.0, spin=0.0, blend="Additive", space="Local"):
    """形 1 つ。size3 は (x, y, z)。mesh は +Z へ伸びる形"""
    e = picture(name, texture, lifetime, 1.0, color, points, alphas, pos=pos, delay=delay, alpha=alpha, spin=spin, space=space)
    e["renderer"].update({"type": "Mesh", "mesh": TEX_REF + mesh, "blendMode": blend})
    e["localRotationEuler"] = list(rot)
    e["initial"]["size3D"] = {k: const(v) for k, v in zip("xyz", size3)}
    return e


def bolts(name, count, pos, rot, width, length, c, seed, span=0.30, life=0.09, delay=0.0, alpha=1.0, roll=(0, 180)):
    """ちらつく稲妻。同じ所に、違う形・違う傾きのものを次々に出す"""
    rnd = random.Random(seed)
    out = []
    for i in range(count):
        at = delay + span * i / max(1, count)
        w = width * rnd.uniform(0.75, 1.15)
        size3 = (w if rnd.random() < 0.5 else -w, w, length)
        tex = "lv_bolt%d.png" % rnd.randrange(3)
        last = i == count - 1
        out.append(solid("%s%d" % (name, i), "lv_strip.obj", tex, life * (2.2 if last else 1.0), size3, c[3] if i % 2 else c[2], [(0.0, 1.0), (1.0, 1.0)],
                         [(0.0, 1.0), (0.5, 0.8), (1.0, 0.0)], pos=pos, rot=(rot[0], rot[1], rnd.uniform(*roll)), delay=at, alpha=alpha))
    return out


def tube(name, wide, length, color, alpha, lifetime, y, alphas=HOLD, delay=0.0, rot=(0, 0, 0), pos=None):
    return solid(name, "intro_beam.obj", "intro_beam.png", lifetime, (wide, wide, length), color, [(0.0, 1.0), (1.0, 1.0)], alphas, pos=pos or (0, y, 0.55), rot=rot, delay=delay, alpha=alpha)


def puffs(name, count, lifetime, speed, size, color, shape, alpha, pos=(0, 0, 0), rot=None, delay=0.0, times=(0.0,), gravity=0.0, blend="Additive", cool=None, grow=((0.0, 0.45), (0.4, 1.0), (1.0, 1.25))):
    """ちぎれた雲の粒(炎・煙・霧)。向きはばらばらで、ゆっくり回る"""
    e = soft(burst(name, count, lifetime, speed, size, color, shape, gravity=gravity, rotation=rot, local_pos=list(pos), delay=delay, times=times, duration=max(times) + 0.1, blend=blend), "lv_puff.png")
    e["initial"]["color"] = {"mode": "Constant", "color": [color[0], color[1], color[2], alpha]}
    e["initial"]["rotation"] = between(0, 360)
    e["rotationOverLifetime"] = {"enabled": True, "angularVelocity": between(-90, 90)}
    e["sizeOverLifetime"] = sizes(grow)
    e["colorOverLifetime"] = fade([(0.0, 0.0), (0.12, 1.0), (0.45, 0.75), (1.0, 0.0)], cool or ((0.0, (1, 1, 1)), (1.0, (1, 1, 1))))
    return e


def shards(name, count, lifetime, speed, size, color, shape, pos=(0, 0, 0), rot=None, delay=0.0, times=(0.0,), gravity=0.4, stretch=0.0):
    e = burst(name, count, lifetime, speed, size, color, shape, gravity=gravity, rotation=rot, local_pos=list(pos), delay=delay, times=times, duration=max(times) + 0.1,
              renderer={"type": "StretchedBillboard", "lengthScale": stretch, "speedScale": 0.02} if stretch else None)
    return soft(e)


def wave(name, size, color, lifetime, y=0.05, delay=0.0, alpha=1.0, points=GROW):
    return picture(name, "just_wave.png", lifetime, size, color, points, SNAP, pos=(0, y, 0), delay=delay, floor=True, alpha=alpha)


def flash(name, size, color, lifetime, pos=(0, 0, 0), delay=0.0, alpha=1.0):
    return picture(name, "intro_glow.png", lifetime, size, color, [(0.0, 0.7), (0.25, 1.0), (1.0, 0.6)], SNAP, pos=pos, delay=delay, alpha=alpha)


def glint(size, color, pos=(0, 0, 0), delay=0.0, lifetime=0.28, tilt=8):
    return picture("glint", "just_glint.png", lifetime, size, color, [(0.0, 0.3), (0.2, 1.0), (1.0, 0.5)], [(0.0, 1.0), (0.3, 1.0), (1.0, 0.0)], pos=pos, delay=delay, tilt=tilt)


def spike(i, x, z, height, width, lean, yaw, delay, stay):
    """床から突き出す氷柱。少し沈んだ所から一気に伸び、残ってから縮む"""
    life = 0.10 + stay + 0.25
    return solid("spike%02d" % i, "lv_crystal.obj", "lv_ice.png", life, (width, width, height), (0.72, 0.88, 1.0),
                 [(0.0, 0.05), (0.07, 1.12), (0.12, 1.0), (1.0 - 0.25 / life, 1.0), (1.0, 0.55)], [(0.0, 1.0), (1.0 - 0.25 / life, 1.0), (1.0, 0.0)],
                 pos=(x, -0.30, z), rot=(-90 + lean, yaw, 0), delay=delay, blend="Alpha")


FIRE_COOL = ((0.0, (1.0, 1.0, 1.0)), (0.35, (1.0, 0.75, 0.55)), (1.0, (0.85, 0.28, 0.15)))


# ---- 詠唱 --------------------------------------------------------------------

def charge(magic, c):
    """唱えている間。足元に置き、放つ・やめると消える。手は右前の上(make_cast.py)"""
    span, grand = magic["castTime"], magic["level"] == 3
    hand = (0.38, 1.66, 0.20) if grand else (0.08, 1.36, 0.55)
    size = 4.4 if grand else 2.4
    show = [(0.0, 0.0), (0.18, 0.9), (0.93, 1.0), (1.0, 0.0)]
    shut = [(0.0, 0.3), (0.22, 1.0), (0.92, 1.0), (1.0, 0.08)]
    out = [
        picture("circle", "intro_circle.png" if grand else "intro_ring.png", span, size, c[2], shut, show, pos=(0, 0.04, 0), floor=True, spin=40, alpha=0.75),
        picture("floor", "intro_glow.png", span, size * 1.25, c[1], [(0.0, 0.5), (0.85, 1.0), (1.0, 0.3)], show, pos=(0, 0.03, 0), floor=True, alpha=0.40),
        # 手の光: 育って、放つ直前に 1 点へ縮む
        picture("orb", "intro_glow.png", span, 1.5 if grand else 0.9, c[1], [(0.0, 0.1), (0.5, 0.6), (0.90, 1.0), (1.0, 0.25)], show, pos=hand, alpha=0.7),
        picture("orbCore", "intro_glow.png", span, 0.62 if grand else 0.40, c[3], [(0.0, 0.1), (0.5, 0.6), (0.90, 1.0), (1.0, 0.5)], show, pos=hand),
        stream("pull", span * 0.88, 130 if grand else 80, const(0.26), const(-3.2), between(0.04, 0.08), c[2], {"type": "Sphere", "radius": 0.95, "radiusThickness": 0.2},
               pos=hand, stretch=7.0, life_color=fade([(0.0, 0.0), (0.4, 1.0), (1.0, 0.9)])),
        stream("rise", span * 0.85, 90 if grand else 45, between(0.35, 0.65), const(0), between(0.05, 0.11), c[1], {"type": "Circle", "radius": size * 0.42, "radiusThickness": 0.4},
               rise=between(1.0, 2.6)),
    ]
    if grand:
        out += [
            picture("inner", "intro_ring.png", span - 0.1, 2.5, c[1], shut, show, pos=(0, 0.06, 0), delay=0.1, floor=True, spin=-75),
            picture("rune", "intro_ring.png", span - 0.15, 1.25, c[2], shut, show, pos=hand, delay=0.15, spin=140),
            stream("pillar", span * 0.88, 90, between(0.35, 0.60), const(0), between(0.05, 0.09), c[2], {"type": "Circle", "radius": 2.1, "radiusThickness": 0.06}, stretch=10.0, rise=between(2.0, 4.2)),
            stream("gather", span * 0.80, 90, const(0.45), const(-4.6), between(0.06, 0.10), c[1], {"type": "Circle", "radius": 2.9, "radiusThickness": 0.3}, pos=(0, 0.08, 0), stretch=6.0),
        ]
    return out


def cast(magic, c):
    """放った瞬間の手元"""
    k = 1.0 if magic["level"] == 2 else 1.7
    return [flash("flash", 1.5 * k, c[2], 0.14), glint(1.9 * k, c[3], lifetime=0.20),
            shards("spark", int(26 * k), between(0.18, 0.34), between(2.5 * k, 6.0 * k), between(0.05, 0.10), c[2], {"type": "Sphere", "radius": 0.08}, stretch=4.0)]


# ---- 炎 ----------------------------------------------------------------------

def inferno_area(m, c):
    length, wide = m["range"], m["width"]
    out = [tube("beamOuter", wide * 0.72, length, c[0], 0.50, 0.75, 1.1), tube("beam", wide * 0.44, length, c[1], 0.70, 0.70, 1.1), tube("beamCore", wide * 0.20, length, c[3], 0.85, 0.62, 1.1)]
    for i in range(12):                          # 芯を太い光でつなぐ
        z = 1.2 + (length - 1.7) * (i / 11) ** 1.3
        out.append(picture("node%02d" % i, "intro_glow.png", 0.66, wide * (0.34 + 0.035 * i), c[1] if i % 2 else c[2], [(0.0, 0.6), (0.1, 1.0), (0.6, 0.9), (1.0, 0.3)], HOLD, pos=(0, 1.1, z), delay=0.008 * i, alpha=0.30))
    out += [
        # 光線と一緒に噴き出す炎
        puffs("fire", 22, between(0.30, 0.45), between(length * 1.2, length * 2.4), between(0.7, 1.2), c[1], {"type": "Cone", "angle": 3.5, "radius": wide * 0.22}, 0.55, pos=(0, 1.1, 1.6), rot=[90, 0, 0],
              times=(0.0, 0.07, 0.14, 0.21, 0.28, 0.35), cool=FIRE_COOL),
        # 通った床に残る炎
        puffs("burn", 54, between(0.50, 0.95), between(0.1, 0.4), between(0.40, 0.90), c[0], {"type": "Box", "boxSize": [wide * 0.80, 0.2, length * 0.92]}, 0.85, pos=(0, 0.40, length * 0.5),
              delay=0.25, times=(0.0, 0.22, 0.44), gravity=-0.35, cool=FIRE_COOL),
        shards("ember", 140, between(0.7, 1.25), between(0.4, 2.2), between(0.05, 0.12), c[2], {"type": "Box", "boxSize": [wide, 1.2, length * 0.95]}, pos=(0, 0.9, length * 0.5), delay=0.12, gravity=-0.22),
        shards("rush", 46, between(0.25, 0.40), between(length * 2.2, length * 3.6), between(0.08, 0.15), c[3], {"type": "Cone", "angle": 2.5, "radius": wide * 0.4}, pos=(0, 1.1, 0.3), rot=[90, 0, 0],
               times=(0.0, 0.1, 0.2, 0.3), gravity=0.0, stretch=14.0),
        flash("flash", 3.0, c[1], 0.14, pos=(0, 1.1, 1.2)), glint(6.0, c[3], pos=(0, 1.1, 1.2)), wave("ground", 9.0, c[1], 0.50),
    ]
    for i in range(4):                           # 光線を軸に飛ぶ輪
        e = picture("ring%d" % i, "just_wave.png", 0.40, wide * 0.85, c[2], [(0.0, 0.4), (0.3, 0.95), (1.0, 1.4)], [(0.0, 0.0), (0.08, 0.9), (0.6, 0.6), (1.0, 0.0)], pos=(0, 1.1, 3.2), delay=0.03 + 0.08 * i, stand=True, space="World")
        e["velocityOverLifetime"] = {"enabled": True, "linearX": const(0), "linearY": const(0), "linearZ": const(length * 2.0), "space": "Local"}
        out.append(e)
    return out


def flare_body(m, c):
    r = m["radius"]
    return [
        stream("core", 1.0, 30, const(0.12), const(0), const(r * 2.6), c[3], {"enabled": False}, alpha=0.9, space="Local", loop=True, life_size=sizes([(0.0, 1.0), (1.0, 0.8)])),
        stream("halo", 1.0, 24, const(0.14), const(0), const(r * 5.6), c[0], {"enabled": False}, alpha=0.42, space="Local", loop=True, life_size=sizes([(0.0, 1.0), (1.0, 1.0)])),
        loop_puffs("fire", 90, between(0.22, 0.42), between(0.2, 1.2), between(r * 1.6, r * 3.0), c[1], r * 0.6, 0.80, FIRE_COOL),
        stream("spark", 1.0, 120, between(0.3, 0.7), between(0.8, 3.6), between(0.05, 0.12), c[2], {"type": "Sphere", "radius": r * 0.8}, loop=True, gravity=0.2),
    ]


def loop_puffs(name, rate, lifetime, speed, size, color, radius, alpha, cool=None, blend="Additive"):
    e = stream(name, 1.0, rate, lifetime, speed, size, color, {"type": "Sphere", "radius": radius}, alpha=alpha, loop=True, life_size=sizes([(0.0, 0.8), (0.3, 1.0), (1.0, 0.35)]),
               life_color=fade([(0.0, 0.0), (0.15, 1.0), (1.0, 0.0)], cool or ((0.0, (1, 1, 1)), (1.0, (1, 1, 1)))))
    e["renderer"].update({"texture": TEX_REF + "lv_puff.png", "blendMode": blend})
    e["initial"]["rotation"] = between(0, 360)
    return e


def explosion(b, c, cool, smoke, core=0.90):
    """半径 b の爆発。中心は弾の高さ(1.0 m)"""
    wide, b = b, min(b, 3.0)                     # 粒は天井(5 m)に届かない大きさまで。輪だけは範囲いっぱいに広げる
    ball = {"type": "Sphere", "radius": b * 0.18}
    return [
        flash("flash", b * 3.0, c[2], 0.16), glint(b * 3.0, c[3], lifetime=0.24),
        puffs("smoke", 26, between(0.55, 0.90), between(b * 0.5, b * 1.0), between(b * 0.35, b * 0.62), smoke[0], ball, smoke[1], delay=0.08, blend="Alpha", gravity=-0.05),
        puffs("fire", 34, between(0.28, 0.50), between(b * 1.2, b * 2.2), between(b * 0.38, b * 0.66), c[1], ball, 0.85, cool=cool),
        puffs("fireCore", 16, between(0.20, 0.34), between(b * 0.6, b * 1.5), between(b * 0.40, b * 0.60), c[2], ball, core, cool=cool),
        shards("streak", 60, between(0.22, 0.42), between(b * 2.6, b * 5.0), between(0.07, 0.14), c[2], {"type": "Sphere", "radius": 0.2}, stretch=9.0, gravity=0.3),
        shards("ember", 60, between(0.5, 0.95), between(b * 0.8, b * 2.6), between(0.05, 0.11), c[2], {"type": "Sphere", "radius": 0.3}, gravity=0.6),
        wave("ring", wide * 2.3, c[2], 0.36, y=-0.94), wave("ring2", wide * 2.0, c[0], 0.55, y=-0.93, delay=0.05),
        picture("scorch", "intro_glow.png", 0.9, b * 2.4, c[0], [(0.0, 0.7), (0.2, 1.0), (1.0, 0.9)], SNAP, pos=(0, -0.95, 0), floor=True, alpha=0.7),
    ]


# ---- 風 ----------------------------------------------------------------------

def blade(name, wide, yaw, y, reach, c, delay, life=0.42, start=0.6, alpha=1.0, roll=0.0):
    """床と平行に、yaw の向きへ飛ぶ刃"""
    out = []
    for i, (color, k) in enumerate(((c[1], 1.0), (c[3], 0.93))):
        e = picture("%s%d" % (name, i), "lv_slash.png", life, wide * k, color, [(0.0, 0.35), (0.25, 0.8), (1.0, 1.0)], [(0.0, 0.0), (0.10, 1.0), (0.6, 0.85), (1.0, 0.0)],
                    pos=(math.sin(math.radians(yaw)) * start, y, math.cos(math.radians(yaw)) * start), delay=delay, stand=True, alpha=alpha * (1.0 if i == 0 else 0.7), space="World")
        e["localRotationEuler"] = [90, yaw, roll]
        # 板を寝かせたので、進む向き(前)は板の +Y
        e["velocityOverLifetime"] = {"enabled": True, "linearX": const(0), "linearY": const(reach / life), "linearZ": const(0), "space": "Local"}
        out.append(e)
    return out


def gale_area(m, c):
    r, half = m["range"], m["angle"] / 2
    out = []
    for i, (yaw, y, d) in enumerate(((-half * 0.62, 0.8, 0.0), (half * 0.62, 1.0, 0.05), (0.0, 0.9, 0.10), (-half * 0.3, 1.3, 0.16), (half * 0.3, 0.6, 0.20))):
        out += blade("blade%d" % i, r * 0.62, yaw, y, r * 0.62, c, d)
    for i in range(7):                           # 扇を埋める風の筋
        yaw = -half * 0.88 + half * 1.76 * i / 6
        out.append(shards("wind%d" % i, 7, between(0.28, 0.42), between(r * 1.7, r * 2.4), between(0.05, 0.11), c[2], {"type": "Cone", "angle": 6, "radius": 0.25}, pos=(0, 0.9, 0), rot=[90, yaw, 0],
                          times=(0.0, 0.08, 0.16, 0.24), gravity=0.0, stretch=16.0))
    out += [puffs("dust%d" % i, 7, between(0.45, 0.70), between(r * 0.7, r * 1.3), between(0.9, 1.6), c[0], {"type": "Cone", "angle": 14, "radius": 0.3}, 0.45, pos=(0, 0.45, 0), rot=[90, -half * 0.6 + half * 0.6 * i, 0], times=(0.0, 0.12))
            for i in range(3)]
    return out + [flash("flash", 2.6, c[2], 0.16, pos=(0, 1.0, 0.4)), wave("ground", r * 1.1, c[1], 0.40)]


def twister(name, x, z, height, wide, c, delay, life, alpha, spin):
    """竜巻 1 本。内と外の 2 枚の筒を違う速さで回す"""
    shape = [(0.0, 0.25), (0.15, 1.0), (0.8, 1.05), (1.0, 1.25)]
    show = [(0.0, 0.0), (0.12, 1.0), (0.70, 0.9), (1.0, 0.0)]
    return [solid(name + "Outer", "lv_funnel.obj", "lv_twist.png", life, (wide, wide, height), c[1], shape, show, pos=(x, 0.0, z), rot=(-90, 0, 0), delay=delay, alpha=alpha, spin=spin),
            solid(name + "Inner", "lv_funnel.obj", "lv_twist.png", life, (wide * 0.66, wide * 0.66, height * 0.96), c[3], shape, show, pos=(x, 0.0, z), rot=(-90, 0, 40), delay=delay, alpha=alpha * 0.8, spin=spin * 1.6)]


def tempest_area(m, c):
    r = m["range"]
    out = twister("main", 0, 0, 5.0, r * 1.05, c, 0.0, 1.35, 0.30, 520)
    for i in range(5):                           # まわりに立つ竜巻
        t = math.radians(-100 + 50 * i)
        out += twister("side%d" % i, math.sin(t) * r * 0.66, math.cos(t) * r * 0.66, 3.6, 2.2, c, 0.10 + 0.05 * i, 1.10, 0.62, 640)
    for i in range(8):
        out += blade("blade%d" % i, r * 0.50, 45 * i + 12, 0.5 + 0.35 * (i % 3), r * 0.66, c, 0.03 * i + (0.35 if i % 2 else 0.0), life=0.40)
    out += [
        wave("ring", r * 2.1, c[2], 0.45), wave("ring2", r * 2.1, c[1], 0.60, delay=0.30), wave("ring3", r * 2.1, c[2], 0.55, delay=0.65),
        puffs("dust", 22, between(0.45, 0.75), between(r * 0.6, r * 1.2), between(0.6, 1.2), c[0], {"type": "Circle", "radius": 1.6}, 0.30, pos=(0, 0.25, 0), times=(0.0, 0.35)),
        shards("leaf", 60, between(0.6, 1.0), between(0.5, 2.0), between(0.05, 0.12), c[2], {"type": "Circle", "radius": r * 0.8, "radiusThickness": 1.0}, pos=(0, 0.2, 0), times=(0.0, 0.3, 0.6), gravity=-0.9, stretch=3.0),
        flash("flash", 4.0, c[1], 0.16, pos=(0, 1.2, 0), alpha=0.7),
    ]
    return out


# ---- 氷 ----------------------------------------------------------------------

def mist(r, c, count, shape, pos, delay=0.0, rot=None, speed=None):
    return puffs("mist", count, between(0.8, 1.25), speed or between(0.4, 1.2), between(1.2, 2.4), c[1], shape, 0.38, pos=pos, delay=delay, rot=rot, times=(0.0, 0.25))


def nova_ice_area(m, c):
    r = m["range"]
    rnd = random.Random(5)
    out, i = [], 0
    for ring, count, height in ((0.36, 7, 1.0), (0.64, 11, 1.5), (0.90, 15, 1.15)):
        for k in range(count):
            yaw = 360 / count * k + rnd.uniform(-9, 9)
            d = r * ring * rnd.uniform(0.93, 1.05)
            h = height * rnd.uniform(0.75, 1.25)
            out.append(spike(i, math.sin(math.radians(yaw)) * d, math.cos(math.radians(yaw)) * d, h, h * 0.34, rnd.uniform(18, 34), yaw, 0.09 * ring * 2.2, 0.45))
            i += 1
    return out + [
        picture("flake", "lv_flake.png", 0.75, r * 2.05, c[2], [(0.0, 0.15), (0.2, 0.92), (1.0, 1.0)], HOLD, pos=(0, 0.05, 0), floor=True, spin=14),
        wave("ring", r * 2.2, c[3], 0.34), wave("ring2", r * 2.1, c[1], 0.50, delay=0.06), mist(r, c, 22, {"type": "Circle", "radius": r * 0.8, "radiusThickness": 1.0}, (0, 0.3, 0), 0.10),
        shards("dust", 90, between(0.5, 0.95), between(1.5, 5.0), between(0.05, 0.11), c[3], {"type": "Circle", "radius": r * 0.6, "radiusThickness": 1.0}, pos=(0, 0.5, 0), delay=0.10, gravity=0.35),
        flash("flash", 4.0, c[2], 0.18, pos=(0, 1.0, 0)),
    ]


def zero_area(m, c):
    r, half = m["range"], m["angle"] / 2
    rnd = random.Random(9)
    out, i = [], 0
    for ring, count, height in ((0.20, 4, 1.3), (0.37, 6, 1.9), (0.55, 8, 2.5), (0.74, 10, 3.0), (0.93, 11, 2.4)):
        for k in range(count):
            yaw = -half * 0.93 + half * 1.86 * (k + 0.5) / count + rnd.uniform(-3, 3)
            d = r * ring * rnd.uniform(0.94, 1.05)
            h = height * rnd.uniform(0.70, 1.15)
            out.append(spike(i, math.sin(math.radians(yaw)) * d, math.cos(math.radians(yaw)) * d, h, h * 0.36, rnd.uniform(12, 30), yaw + rnd.uniform(-25, 25), 0.30 * ring + rnd.uniform(0, 0.03), 0.95))
            i += 1
    fan = {"type": "Cone", "angle": half * 0.55, "radius": 0.4}
    out += [
        picture("flake", "lv_flake.png", 1.30, r * 1.05, c[2], [(0.0, 0.15), (0.12, 0.95), (1.0, 1.0)], HOLD, pos=(0, 0.05, r * 0.42), floor=True, spin=10),
        # 頭上に開く大きな結晶
        picture("sky", "lv_flake.png", 0.95, 4.6, c[3], [(0.0, 0.2), (0.2, 1.0), (1.0, 1.1)], [(0.0, 0.0), (0.12, 0.8), (0.6, 0.6), (1.0, 0.0)], pos=(0, 2.7, 2.4), stand=True, spin=-22),
        puffs("breath", 26, between(0.45, 0.75), between(r * 0.9, r * 1.6), between(1.0, 1.7), c[1], fan, 0.34, pos=(0, 0.7, 0.2), rot=[90, 0, 0], times=(0.0, 0.10, 0.20)),
        puffs("mist", 30, between(0.9, 1.4), between(0.2, 0.7), between(1.0, 1.8), c[1], {"type": "Box", "boxSize": [r * 1.3, 0.3, r * 0.8]}, 0.24, pos=(0, 0.80, r * 0.55), delay=0.20, times=(0.0, 0.3)),
        shards("dust", 170, between(0.7, 1.4), between(0.3, 1.8), between(0.05, 0.12), c[3], {"type": "Box", "boxSize": [r * 1.3, 2.6, r * 0.8]}, pos=(0, 1.4, r * 0.55), delay=0.12, gravity=0.12),
        shards("rush", 30, between(0.25, 0.40), between(r * 2.0, r * 3.2), between(0.07, 0.13), c[3], fan, pos=(0, 0.8, 0.2), rot=[90, 0, 0], times=(0.0, 0.08, 0.16), gravity=0.0, stretch=12.0),
        flash("flash", 3.6, c[1], 0.16, pos=(0, 1.1, 1.2)), glint(5.5, c[3], pos=(0, 1.1, 1.2)), wave("ground", r * 1.2, c[2], 0.45),
    ]
    return out


# ---- 雷 ----------------------------------------------------------------------

def lance_area(m, c):
    length, wide = m["range"], m["width"]
    out = bolts("bolt", 5, (0, 1.05, 0.55), (0, 0, 0), wide * 1.8, length, c, 41, span=0.30, roll=(-70, 70)) + bolts("arc", 5, (0, 1.05, 0.55), (0, 0, 0), wide * 1.4, length, c, 47, span=0.30, delay=0.03, roll=(50, 130))
    out += [tube("beamOuter", wide * 0.70, length, c[1], 0.75, 0.40, 1.05), tube("beamCore", wide * 0.26, length, c[3], 1.0, 0.36, 1.05)]
    for i in range(8):
        out.append(picture("node%d" % i, "intro_glow.png", 0.30, wide * 0.9, c[2], [(0.0, 1.0), (1.0, 0.2)], SNAP, pos=(0, 1.05, 0.4 + (length - 0.8) * i / 7), delay=0.006 * i, alpha=0.40))
    return out + [
        glint(3.6, c[3], pos=(0, 1.05, 0.5), lifetime=0.24), flash("flash", 3.0, c[2], 0.16, pos=(0, 1.05, 0.5)),
        shards("rush", 36, between(0.16, 0.26), between(length * 3.0, length * 4.5), between(0.06, 0.11), c[3], {"type": "Cone", "angle": 2.0, "radius": wide * 0.3}, pos=(0, 1.05, 0.3), rot=[90, 0, 0], times=(0.0, 0.08), gravity=0.0, stretch=16.0),
        shards("spark", 90, between(0.30, 0.65), between(1.0, 4.5), between(0.04, 0.09), c[2], {"type": "Box", "boxSize": [wide * 0.6, 0.4, length * 0.95]}, pos=(0, 1.0, length * 0.5), delay=0.05, gravity=0.7, stretch=3.0),
        wave("ground", 3.6, c[2], 0.32),
    ]


def keraunos_area(m, c):
    length, wide = m["range"], m["width"]
    out = bolts("bolt", 7, (0, 1.2, 0.55), (0, 0, 0), wide * 1.7, length, c, 51, span=0.55, life=0.12, roll=(-70, 70)) + bolts("arc", 7, (0, 1.2, 0.55), (0, 0, 0), wide * 1.3, length, c, 57, span=0.55, life=0.12, delay=0.04, roll=(50, 130))
    out += [tube("beamOuter", wide * 0.75, length, c[0], 0.35, 0.75, 1.2), tube("beam", wide * 0.34, length, c[1], 0.40, 0.68, 1.2), tube("beamCore", wide * 0.10, length, c[2], 0.7, 0.62, 1.2)]
    for i in range(12):
        z = 1.2 + (length - 1.6) * (i / 11) ** 1.2
        out.append(picture("node%02d" % i, "intro_glow.png", 0.60, wide * 0.80, c[1], [(0.0, 1.0), (0.6, 0.8), (1.0, 0.2)], HOLD, pos=(0, 1.2, z), delay=0.006 * i, alpha=0.14))
    rnd = random.Random(52)
    for i in range(7):                           # 光線の通り道へ、手前から順に落ちる雷
        z, x, at = 1.8 + (length - 3.2) * i / 6, (1 if i % 2 else -1) * rnd.uniform(0.35, 0.8) * wide * 0.5, 0.10 + 0.085 * i
        out += bolts("fall%d_" % i, 2, (x, 0.0, z), (-90, 0, 0), 2.6, 5.0, c, 60 + i, span=0.10, life=0.11, delay=at, roll=(-25, 25))
        out += [picture("hit%d" % i, "intro_glow.png", 0.30, 2.8, c[2], [(0.0, 1.0), (1.0, 0.5)], SNAP, pos=(x, 0.06, z), delay=at, floor=True),
                picture("hitRing%d" % i, "just_wave.png", 0.34, 3.0, c[1], GROW, SNAP, pos=(x, 0.05, z), delay=at, floor=True),
                shards("hitSpark%d" % i, 16, between(0.25, 0.55), between(2.5, 6.5), between(0.05, 0.10), c[2], {"type": "Sphere", "radius": 0.1}, pos=(x, 0.2, z), delay=at, gravity=0.9, stretch=4.0)]
    return out + [
        flash("flash", 4.2, c[2], 0.16, pos=(0, 1.2, 1.2)), glint(7.0, c[3], pos=(0, 1.2, 1.2)), wave("ground", 8.0, c[2], 0.45),
        shards("rush", 40, between(0.18, 0.30), between(length * 2.4, length * 3.8), between(0.07, 0.14), c[3], {"type": "Cone", "angle": 2.5, "radius": wide * 0.4}, pos=(0, 1.2, 0.3), rot=[90, 0, 0], times=(0.0, 0.12, 0.24, 0.36), gravity=0.0, stretch=16.0),
        puffs("haze", 24, between(0.6, 1.0), between(0.2, 0.8), between(0.8, 1.5), c[0], {"type": "Box", "boxSize": [wide, 0.6, length * 0.9]}, 0.30, pos=(0, 1.1, length * 0.5), delay=0.15, times=(0.0, 0.3)),
    ]


# ---- 光 ----------------------------------------------------------------------

def shaft(name, x, z, wide, height, c, delay, life, alpha):
    """天から差す光の柱"""
    rot, show = (-90, 0, 0), [(0.0, 0.0), (0.10, 1.0), (0.55, 0.85), (1.0, 0.0)]
    return [solid(name, "intro_beam.obj", "intro_beam.png", life, (wide, wide, height), c[1], [(0.0, 1.0), (1.0, 1.0)], show, pos=(x, 0.02, z), rot=rot, delay=delay, alpha=alpha),
            solid(name + "Core", "intro_beam.obj", "intro_beam.png", life * 0.9, (wide * 0.4, wide * 0.4, height), c[3], [(0.0, 1.0), (1.0, 1.0)], show, pos=(x, 0.02, z), rot=rot, delay=delay, alpha=alpha),
            picture(name + "Foot", "intro_glow.png", life, wide * 2.4, c[2], [(0.0, 0.5), (0.2, 1.0), (1.0, 0.8)], show, pos=(x, 0.06, z), delay=delay, floor=True, alpha=0.7)]


def holy_area(m, c):
    r = m["range"]
    out = [picture("circle", "intro_circle.png", 0.95, r * 2.05, c[2], [(0.0, 0.25), (0.18, 0.96), (1.0, 1.0)], HOLD, pos=(0, 0.05, 0), floor=True, spin=26, alpha=0.65),
           picture("circleGlow", "intro_glow.png", 0.95, r * 2.1, c[0], [(0.0, 0.4), (0.2, 1.0), (1.0, 1.0)], HOLD, pos=(0, 0.04, 0), floor=True, alpha=0.45)]
    out += shaft("center", 0, 0.8, 1.6, 5.0, c, 0.0, 0.80, 0.28)
    for i in range(6):
        t = math.radians(-115 + 46 * i)
        out += shaft("shaft%d" % i, math.sin(t) * r * 0.66, math.cos(t) * r * 0.66, 0.9, 4.4, c, 0.10 + 0.03 * i, 0.70, 0.50)
    return out + [
        wave("ring", r * 2.2, c[3], 0.36), wave("ring2", r * 2.1, c[1], 0.52, delay=0.10), flash("flash", 4.0, c[2], 0.18, pos=(0, 1.1, 0)),
        shards("rise", 70, between(0.55, 0.95), between(0.0, 0.4), between(0.06, 0.13), c[2], {"type": "Circle", "radius": r * 0.92, "radiusThickness": 1.0}, pos=(0, 0.1, 0), times=(0.0, 0.18), gravity=-0.7),
    ]


def celestia_area(m, c):
    r = m["range"]
    out = [picture("circle", "intro_circle.png", 1.45, r * 2.05, c[2], [(0.0, 0.2), (0.16, 0.97), (1.0, 1.0)], HOLD, pos=(0, 0.05, 0), floor=True, spin=18, alpha=0.55),
           picture("circleIn", "intro_ring.png", 1.40, r * 1.0, c[3], [(0.0, 0.2), (0.16, 0.97), (1.0, 1.0)], HOLD, pos=(0, 0.06, 0), floor=True, spin=-34, alpha=0.45),
           picture("circleGlow", "intro_glow.png", 1.45, r * 2.2, c[0], [(0.0, 0.4), (0.2, 1.0), (1.0, 1.0)], HOLD, pos=(0, 0.04, 0), floor=True, alpha=0.28),
           # 魔女の背に開く光の翼
           picture("wing", "lv_wing.png", 1.35, 5.6, c[2], [(0.0, 0.25), (0.14, 1.06), (0.22, 1.0), (1.0, 1.08)], [(0.0, 0.0), (0.08, 1.0), (0.65, 0.9), (1.0, 0.0)], pos=(0, 2.05, 0.35), stand=True),
           picture("halo", "intro_ring.png", 1.30, 1.5, c[3], [(0.0, 0.3), (0.2, 1.0), (1.0, 1.1)], HOLD, pos=(0, 2.45, 0.4), stand=True, spin=30, alpha=0.8)]
    out += shaft("center", 0, 0.9, 2.0, 5.0, c, 0.0, 1.10, 0.22)
    for ring, count, wide, at in ((0.45, 5, 0.9, 0.12), (0.85, 8, 1.2, 0.28)):
        for i in range(count):
            t = math.radians(-112 + 224 * i / (count - 1))
            out += shaft("shaft%d_%d" % (count, i), math.sin(t) * r * ring, math.cos(t) * r * ring, wide, 5.0, c, at + 0.028 * i, 0.85, 0.42)
    return out + [
        wave("ring", r * 2.2, c[3], 0.45), wave("ring2", r * 2.15, c[1], 0.65, delay=0.18), wave("ring3", r * 2.15, c[2], 0.60, delay=0.45),
        flash("flash", 4.2, c[2], 0.18, pos=(0, 1.4, 0), alpha=0.8), glint(6.0, c[3], pos=(0, 2.35, 0.2), lifetime=0.40, tilt=0),
        shards("rise", 110, between(0.8, 1.4), between(0.0, 0.5), between(0.06, 0.15), c[2], {"type": "Circle", "radius": r * 0.95, "radiusThickness": 1.0}, pos=(0, 0.1, 0), times=(0.0, 0.25, 0.5), gravity=-0.55),
    ]


# ---- 闇 ----------------------------------------------------------------------

def core_dark(name, size, lifetime, rate=None, points=None, delay=0.0):
    """光を隠す黒い球(重ねる影)"""
    if rate:
        e = stream(name, 1.0, rate, const(lifetime), const(0), const(size), (1.0, 1.0, 1.0), {"enabled": False}, space="Local", loop=True, life_size=sizes([(0.0, 1.0), (1.0, 1.0)]), life_color=fade([(0.0, 1.0), (1.0, 1.0)]))
        e["renderer"].update({"texture": TEX_REF + "lv_core.png", "blendMode": "Alpha"})
        return e
    e = picture(name, "lv_core.png", lifetime, size, (1.0, 1.0, 1.0), points, [(0.0, 1.0), (0.8, 1.0), (1.0, 0.0)], delay=delay)
    e["renderer"]["blendMode"] = "Alpha"
    return e


def swirl_loop(name, size, color, spin, alpha):
    e = stream(name, 1.0, 9, const(0.33), const(0), const(size), color, {"enabled": False}, alpha=alpha, space="Local", loop=True, life_size=sizes([(0.0, 1.0), (1.0, 1.0)]),
               life_color=fade([(0.0, 0.0), (0.35, 1.0), (0.65, 1.0), (1.0, 0.0)]))
    e["renderer"]["texture"] = TEX_REF + "lv_swirl.png"
    e["initial"]["rotation"] = between(0, 360)
    e["rotationOverLifetime"] = {"enabled": True, "angularVelocity": const(spin)}
    return e


def shadow_body(m, c):
    r = m["radius"]
    return [
        loop_puffs("flame", 80, between(0.25, 0.45), between(0.2, 1.0), between(r * 1.8, r * 3.0), c[1], r * 0.9, 0.38),
        swirl_loop("glow", r * 4.4, c[0], 240, 0.55), swirl_loop("swirl", r * 3.0, c[1], 420, 0.75), core_dark("core", r * 1.25, 0.12, rate=24),
        stream("mote", 1.0, 110, between(0.3, 0.7), between(0.4, 1.8), between(0.05, 0.12), c[2], {"type": "Sphere", "radius": r * 1.2}, loop=True),
    ]


def hole_body(m, c):
    r = m["radius"]
    return [
        swirl_loop("glow", r * 3.6, c[0], 180, 0.50), swirl_loop("disk", r * 2.9, c[1], 300, 0.60), swirl_loop("disk2", r * 2.2, c[3], 460, 0.60), core_dark("core", r * 0.98, 0.12, rate=24),
        # 吸い込まれる光
        stream("pull", 1.0, 170, const(0.30), const(-r * 6.6), between(0.05, 0.10), c[2], {"type": "Sphere", "radius": r * 3.4, "radiusThickness": 0.2}, space="Local", stretch=7.0, loop=True, life_color=fade([(0.0, 0.0), (0.5, 1.0), (1.0, 0.8)])),
    ]


def shadow_hit(m, c):
    return explosion(m["blast"], c, None, ((0.10, 0.02, 0.18), 0.75), core=0.35) + [core_dark("core", m["blast"] * 0.62, 0.24, points=[(0.0, 0.6), (0.3, 1.0), (1.0, 0.1)])]


def hole_hit(m, c):
    """一度、まわりの光を吸い込んでから弾ける"""
    b, pop = m["blast"], 0.30
    out = [
        shards("implode", 120, between(0.16, 0.28), const(-b * 3.6), between(0.06, 0.12), c[2], {"type": "Sphere", "radius": b, "radiusThickness": 0.25}, gravity=0.0, stretch=12.0),
        picture("disk", "lv_swirl.png", pop + 0.10, b * 1.5, c[1], [(0.0, 1.0), (0.75, 0.55), (1.0, 0.1)], [(0.0, 0.0), (0.2, 1.0), (0.85, 1.0), (1.0, 0.0)], spin=900),
        core_dark("core", b * 0.46, pop + 0.06, points=[(0.0, 0.35), (0.6, 1.0), (0.85, 1.05), (1.0, 0.05)]),
        picture("diskAfter", "lv_swirl.png", 0.55, b * 1.3, c[2], [(0.0, 0.15), (0.35, 0.85), (1.0, 1.0)], SNAP, delay=pop, spin=-360),
        picture("floorDisk", "lv_swirl.png", 0.95, b * 2.1, c[1], [(0.0, 0.3), (0.3, 0.95), (1.0, 1.0)], HOLD, pos=(0, -0.94, 0), floor=True, spin=300),
        glint(b * 2.6, c[3], delay=pop, lifetime=0.34),
    ]
    late = explosion(b, c, None, ((0.08, 0.01, 0.16), 0.80), core=0.30)
    for e in late:
        if e["name"] == "glint":
            continue
        e["startDelay"] = e.get("startDelay", 0.0) + pop
        out.append(e)
    return out


# ---- 書き出し -----------------------------------------------------------------

RECIPES = {
    "FlareBurst":     {"Body": flare_body, "Hit": lambda m, c: explosion(m["blast"], c, FIRE_COOL, ((0.13, 0.08, 0.07), 0.55))},
    "GaleStorm":      {"Area": gale_area},
    "FrostNova":      {"Area": nova_ice_area},
    "LightningLance": {"Area": lance_area},
    "HolyCircle":     {"Area": holy_area},
    "ShadowFlare":    {"Body": shadow_body, "Hit": shadow_hit},
    "Inferno":        {"Area": inferno_area},
    "Tempest":        {"Area": tempest_area},
    "AbsoluteZero":   {"Area": zero_area},
    "Keraunos":       {"Area": keraunos_area},
    "Celestia":       {"Area": celestia_area},
    "BlackHole":      {"Body": hole_body, "Hit": hole_hit},
}


def life_of(emitters):
    """全部の粒が消えるまでの秒(Magic.json の lifetime は、これ以上にする)"""
    top = lambda v: v.get("max", v.get("constant", 1.0))
    return max(e.get("startDelay", 0.0) + e["duration"] + top(e["initial"]["lifetime"]) for e in emitters)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--only", default="", help="この魔法だけ作る")
    parser.add_argument("--no-textures", action="store_true", help="画像と形を作り直さない")
    args = parser.parse_args()
    only = set(filter(None, args.only.split(",")))
    if not args.no_textures:
        make_textures()
        make_meshes()

    with open(DATA, encoding="utf-8") as f:
        magics = {m["id"]: m for m in json.load(f)["magics"]}
    for magic_id, kinds in RECIPES.items():
        if only and magic_id not in only:
            continue
        magic = magics[magic_id]
        c = PALETTE[magic["attribute"]]
        for kind, recipe in {"Charge": charge, "Cast": cast, **kinds}.items():
            emitters = recipe(magic, c)
            name = "%s_%s" % (magic_id, kind)
            with open(os.path.join(FX, name + ".particle"), "w", encoding="utf-8", newline="\n") as f:
                f.write(json.dumps({"version": 1, "name": name, "emitters": emitters}, ensure_ascii=False, indent=1) + "\n")
            print("wrote %-22s emitters=%3d lifetime=%s" % (name, len(emitters), "loop" if kind == "Body" else "%.2f" % life_of(emitters)))


if __name__ == "__main__":
    main()
