#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
2 段階目の魔法と極大魔法(Game/Docs/14_魔法の段階設計.md §5.1)の画像・形・粒を作る。Pillow と NumPy を使う(画像だけ)。

  uv run --with pillow --with numpy python Game/Tools/GenerateMagicLevels.py [--only Inferno,...] [--no-textures]
    -> Assets/MagicDungeon/Effects/Textures/lv_*.png・lv_*.obj
    -> Assets/MagicDungeon/Effects/<魔法ID>_<Charge|Cast|Area|Body|Hit|Target>.particle(Target は当たった敵の足元)
    -> Assets/MagicDungeon/UI/md_veil_<frost|dark|fire|volt>.png(画面の縁に出す霜・闇・炎・稲光)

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

UI = os.path.join(GAME, "Assets", "MagicDungeon", "UI")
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
        m = np.maximum(m, ic.poly(pts, 0.105))
        rnd = np.random.RandomState(320 + k)
        for _ in range(7):
            i = rnd.randint(len(pts) // 10, len(pts) * 9 // 10)
            p, sg = pts[i], 1 if rnd.rand() < 0.5 else -1
            q = (p[0] + sg * (0.35 + 0.35 * rnd.rand()), p[1] - 0.12 - 0.30 * rnd.rand())
            m = np.maximum(m, 0.85 * ic.poly(ic.bolt_points(i + k, p, q, 0.5, 5, 0.65), 0.034))
        a = ic.blur(m, 0.006) * 1.0 + ic.blur(m, 0.05) * 0.70 + ic.blur(m, 0.14) * 0.45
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

    # 氷に貼る絵: 横 6 つに面を分け、面ごとに明るさを変える。縦 = 根元から先。中のひびと、縁の光を描く
    def cracks(seed, count, thin, spread=1.0):
        rnd = np.random.RandomState(seed)
        m = np.zeros((ic.N, ic.N))
        for k in range(count):
            a = rnd.rand() * math.tau
            p = ((rnd.rand() - 0.5) * 1.8 * spread, (rnd.rand() - 0.5) * 1.8 * spread)
            q = (p[0] + math.cos(a) * (0.3 + rnd.rand() * 0.7), p[1] + math.sin(a) * (0.3 + rnd.rand() * 0.7))
            m = np.maximum(m, (0.4 + 0.6 * rnd.rand()) * ic.poly(ic.bolt_points(seed * 100 + k, p, q, 0.45, 5, 0.6), thin))
        return m

    def color(name, rgb, alpha, size, folder=TEX):
        a = np.dstack([ic.sat(rgb), ic.sat(alpha)])
        Image.fromarray((a * 255 + 0.5).astype("uint8"), "RGBA").resize(size if isinstance(size, tuple) else (size, size), Image.LANCZOS).save(os.path.join(folder, name))

    column = np.floor(u * 6).astype(int).clip(0, 5)
    inside = np.abs((u * 6) % 1 - 0.5) * 2                              # 面の中央 0、縁 1
    face = np.array([0.95, 0.30, 0.62, 1.0, 0.22, 0.50])[column]
    up = 1 - v
    vein = ic.noise(361, u * 1.5, v * 0.7, 1.5)
    k = ic.sat(face * (0.35 + 0.60 * up) + 0.50 * (vein - 0.5) + 0.55 * cracks(7, 26, 0.006) + 0.75 * ic.step(0.90, 1.0, inside) + 0.35 * ic.step(0.75, 1.0, up))
    color("lv_ice.png", ic.ramp(k, (0.01, 0.05, 0.20), (0.05, 0.30, 0.72), (0.38, 0.78, 1.0), (0.95, 1.0, 1.0)), 0.70 + 0.30 * k, 256)
    save("lv_icerim.png", ic.step(0.82, 1.0, inside) * (0.35 + 0.65 * up) + 0.8 * ic.step(0.80, 1.0, up) + 0.5 * cracks(8, 20, 0.007))

    # 床に張る氷: ぎざぎざの縁へ広がる白い霜と、奥の深い青、走るひび
    wob = ic.noise(362, X * 0.35, Y * 0.35) * 0.5 + ic.noise(363, X * 1.1, Y * 1.1, 1.3) * 0.5
    spoke = ic.noise(364, A / math.tau * 5, R * 0.18, 1.1)               # 中心から外へ走る霜の筋
    reach = 0.62 + 0.30 * wob + 0.30 * (spoke - 0.5)
    inner = ic.step(1.0, 0.72, R / reach) * ic.step(1.0, 0.93, R)
    crack = np.maximum(cracks(9, 60, 0.005), 0.7 * cracks(10, 60, 0.003))
    rim = np.exp(-((R / reach - 0.84) / 0.10) ** 2)
    k = ic.sat(0.18 + 0.50 * spoke * R + 0.30 * wob + 0.75 * crack + 0.45 * rim)
    color("lv_frost.png", ic.ramp(k, (0.02, 0.10, 0.26), (0.10, 0.36, 0.66), (0.55, 0.85, 1.0), (1.0, 1.0, 1.0)), inner * (0.50 + 0.50 * k), 512)

    # 床の闇だまり: 芯は真っ黒、縁から紫の筋が中心へ吸われる
    twist = A - 1.9 * np.log(R + 0.06)
    n = ic.noise(371, np.cos(twist) * 0.35, np.sin(twist) * 0.35, 1.4)
    edge = 0.70 + 0.28 * ic.noise(372, X * 0.5, Y * 0.5)
    body = ic.step(1.0, 0.70, R / edge) * ic.step(1.0, 0.95, R)
    vein = ic.step(0.52, 0.90, n) * ic.step(0.10, 0.60, R)
    color("lv_void.png", ic.ramp(ic.sat(vein), (0.004, 0.0, 0.012), (0.20, 0.03, 0.42), (0.72, 0.36, 1.0)), body * (0.94 - 0.15 * vein), 512)

    # 闇のドームの表面: 黒い煙に、紫の筋。横はつながる
    n = ic.noise(373, u + v * 0.35, v * 0.8, 1.6)
    m = ic.noise(374, u * 2 + v * 0.8, v * 1.4, 1.4)
    color("lv_dome.png", ic.ramp(ic.sat(1.9 * (n * m) - 0.42), (0.003, 0.0, 0.010), (0.16, 0.02, 0.36), (0.55, 0.22, 0.95)), 0.90 + 0.10 * n, 256)

    # 闇の触手: 根元が太く、うねりながら細る。黒い体に紫の縁
    bend = 0.30 * np.sin(up * 7.0) * up + 0.10 * np.sin(up * 17.0) * up
    wide = 0.40 * (1 - up) ** 0.75 + 0.02
    d = np.abs(X - bend) / wide
    color("lv_tendril.png", ic.ramp(ic.sat(ic.step(0.60, 0.98, d) * (0.6 + 0.6 * ic.noise(375, X * 0.8, v * 1.2))), (0.004, 0.0, 0.012), (0.22, 0.04, 0.48), (0.80, 0.45, 1.0)), ic.step(1.05, 0.90, d) * ic.step(0.0, 0.03, up), (128, 512))

    # 炎の粒 3 種: 膨らんで、穴が開き、ちぎれて消えるまでの 16 コマ(4 × 4)。白い形だけで、色は粒が付ける。
    # アニメ調に合わせ、縁をはっきりさせた塊にする(写真のような細かい模様は入れない)
    cell_y, cell_x = np.mgrid[0:128, 0:128]
    cx, cy = (cell_x + 0.5) / 64 - 1, (cell_y + 0.5) / 64 - 1
    for k in range(3):
        sheet = np.zeros((512, 512))
        for t in range(16):
            age = t / 15
            n = ic.noise(500 + k, cx * 0.16 + 0.3 * k, cy * 0.13 + age * 0.30, 1.9) * 0.70 + ic.noise(510 + k, cx * 0.34, cy * 0.28 + age * 0.55, 1.8) * 0.30
            rise = (1 - cy) / 2                                       # 下 0、上 1
            sway = 0.22 * math.sin(k * 2.1 + age * 3.0) * rise
            wide = 0.62 * (1 - 0.62 * rise ** 1.4)                    # 上へ細るしずく形
            shape = 1 - np.hypot((cx - sway) / wide, (cy - 0.16) / 0.80)
            v = shape + (n - 0.5) * (0.75 + 0.9 * age) - 0.05 - 0.55 * age ** 1.5 * (0.6 + 0.8 * (1 - rise))
            a = ic.step(0.0, 0.42, v) ** 1.3 * ic.step(1.0, 0.86, np.maximum(np.abs(cx), np.abs(cy)))
            sheet[t // 4 * 128:t // 4 * 128 + 128, t % 4 * 128:t % 4 * 128 + 128] = a
        out = np.dstack([np.ones((512, 512, 3)), ic.sat(sheet)])
        Image.fromarray((out * 255 + 0.5).astype("uint8"), "RGBA").save(os.path.join(TEX, "lv_flame%d.png" % k))

    # 溶けた床: 黒く焦げた板の割れ目から、溶けた光がのぞく。縁は火の粉で崩れる
    cell = np.minimum(np.abs(ic.noise(421, X * 0.55, Y * 0.55, 1.5) - 0.5), np.abs(ic.noise(422, X * 0.62 + 0.3, Y * 0.62, 1.5) - 0.5))
    seam = ic.step(0.075, 0.0, cell) + 0.35 * ic.step(0.18, 0.0, cell)
    wob = ic.noise(423, X * 0.5, Y * 0.5)
    mask = ic.step(1.0, 0.66, R / (0.66 + 0.40 * wob)) * ic.step(1.0, 0.94, R)
    heat = ic.sat(seam * (0.55 + 0.75 * wob) + 0.12)
    color("lv_lava.png", ic.ramp(heat, (0.03, 0.012, 0.010), (0.42, 0.06, 0.01), (1.0, 0.36, 0.04), (1.0, 0.82, 0.34)), mask * (0.62 + 0.38 * heat), 512)

    # 床を走る電気: 中心から枝分かれする稲光の網(2 種。入れ替えてちらつかせる)
    for k in range(2):
        rnd = np.random.RandomState(430 + k)
        m = np.zeros((ic.N, ic.N))
        for i in range(13):
            a = math.tau * i / 13 + rnd.rand() * 0.4
            ln = 0.62 + 0.34 * rnd.rand()
            pts = ic.bolt_points(440 + k * 50 + i, (0, 0), (math.cos(a) * ln, math.sin(a) * ln), 0.55, 6, 0.62)
            m = np.maximum(m, ic.poly(pts, 0.013))
            for _ in range(4):
                p = pts[rnd.randint(len(pts) // 5, len(pts) - 4)]
                b = a + (1 if rnd.rand() < 0.5 else -1) * (0.5 + 0.7 * rnd.rand())
                q = (p[0] + math.cos(b) * 0.30, p[1] + math.sin(b) * 0.30)
                m = np.maximum(m, 0.75 * ic.poly(ic.bolt_points(rnd.randint(9999), p, q, 0.5, 5, 0.62), 0.007))
        save("lv_elec%d.png" % k, (ic.blur(m, 0.004) + 0.75 * ic.blur(m, 0.03) + 0.5 * ic.blur(m, 0.09)) * ic.step(1.0, 0.80, R), 512)

    # 画面の縁に張る霜: 角ほど厚く、羽根のような結晶が内へ伸びる
    W, H = 960, 540
    yy, xx = np.mgrid[0:H, 0:W]
    px, py = (xx + 0.5) / W, (yy + 0.5) / H
    near = np.minimum(np.minimum(px, 1 - px) * W / H, np.minimum(py, 1 - py))      # 縁からの距離(高さ = 1)
    corner = np.hypot(np.minimum(px, 1 - px) * W / H, np.minimum(py, 1 - py))
    fine = ic.noise(381, px * 2.2, py * 1.3, 1.25)
    big = ic.noise(382, px * 0.9, py * 0.5)
    feather = np.abs(ic.noise(383, px * 1.6 + big * 0.35, py * 0.9 - big * 0.35, 1.3) - 0.5) * 2       # 筋の峰
    depth = 0.05 + 0.13 * big + 0.17 * ic.step(0.70, 0.1, corner)
    mask = ic.step(1.0, 0.15, near / depth)
    k = ic.sat(mask * (0.45 + 0.8 * (1 - feather) ** 3 + 0.5 * (fine - 0.5)))
    im = np.dstack([ic.ramp(k, (0.35, 0.62, 0.90), (0.72, 0.90, 1.0), (1.0, 1.0, 1.0)), ic.sat(mask * (0.25 + 0.95 * k))])
    Image.fromarray((im * 255 + 0.5).astype("uint8"), "RGBA").save(os.path.join(UI, "md_veil_frost.png"))

    # 画面の縁の熱: 形の無い橙のにじみだけ(炎そのものは粒で出す)
    edge = np.minimum(np.minimum(px, 1 - px) * W / H, np.minimum(py, (1 - py) * 0.75))
    heat = np.exp(-(edge / 0.17) ** 1.3)
    im = np.dstack([ic.ramp(heat, (0.75, 0.10, 0.01), (1.0, 0.30, 0.04), (1.0, 0.52, 0.12)), heat])
    Image.fromarray((ic.sat(im) * 255 + 0.5).astype("uint8"), "RGBA").save(os.path.join(UI, "md_veil_fire.png"))

    # 画面の縁を走る稲光
    big = Image.new("L", (W * 2, H * 2))
    pen = ic.ImageDraw.Draw(big)
    rnd = np.random.RandomState(460)
    for i in range(26):
        edge = rnd.randint(4)
        t = rnd.rand()
        a = ((t, 0.0), (t, 1.0), (0.0, t), (1.0, t))[edge]
        to = (0.5 + (a[0] - 0.5) * (0.52 + 0.3 * rnd.rand()) + (rnd.rand() - 0.5) * 0.22, 0.5 + (a[1] - 0.5) * (0.52 + 0.3 * rnd.rand()) + (rnd.rand() - 0.5) * 0.22)
        pts = ic.bolt_points(470 + i, a, to, 0.55, 6, 0.62)
        for s in range(8):                                        # 先へ行くほど細く
            q = pts[s * 8:(s + 1) * 8 + 1]
            pen.line([(x * W * 2, y * H * 2) for x, y in q], fill=255, width=max(1, round((1 - s / 8) * (5 + 8 * (i % 3 == 0)))))
    line = np.asarray(big.resize((W, H), Image.BOX), dtype=float) / 255
    soft_line = np.asarray(Image.fromarray((line * 255).astype("uint8")).filter(__import__("PIL.ImageFilter", fromlist=["x"]).GaussianBlur(9)), dtype=float) / 255
    a = ic.sat(line + 1.6 * soft_line)
    im = np.dstack([ic.ramp(ic.sat(line + 0.9 * soft_line), (0.45, 0.28, 1.0), (1.0, 0.80, 0.35), (1.0, 1.0, 0.95)), a])
    Image.fromarray((im * 255 + 0.5).astype("uint8"), "RGBA").save(os.path.join(UI, "md_veil_volt.png"))

    # 画面を包む闇: 縁から中心へ伸びる黒い煙
    cx, cy = (px - 0.5) * 2, (py - 0.5) * 2
    rr, aa = np.hypot(cx, cy), np.arctan2(cy, cx)
    arm = ic.noise(391, np.cos(aa + 1.2 * rr) * 0.45, np.sin(aa + 1.2 * rr) * 0.45, 1.5) * 0.65 + ic.noise(392, px * 1.2, py * 0.8) * 0.35
    dark = ic.step(0.30, 1.05, rr + (arm - 0.5) * 1.1)
    glow = ic.step(0.0, 0.35, dark) * ic.step(0.75, 0.3, dark) * arm
    im = np.dstack([ic.ramp(ic.sat(glow * 1.1), (0.0, 0.0, 0.008), (0.16, 0.03, 0.34), (0.42, 0.18, 0.75)), ic.sat(dark)])
    Image.fromarray((im * 255 + 0.5).astype("uint8"), "RGBA").save(os.path.join(UI, "md_veil_dark.png"))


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

    # 氷の結晶。太さと先の位置をばらした、いびつな六角錐。+Z が上
    def crystal(verts, faces, rnd, height, radius, lean, yaw, base=(0.0, 0.0)):
        """1 本足す。lean は倒す角度 [度]、yaw は倒す向き"""
        lx, ly = math.sin(math.radians(lean)) * math.cos(yaw), math.sin(math.radians(lean)) * math.sin(yaw)
        lz = math.cos(math.radians(lean))
        turn0 = rnd.uniform(0, math.tau)
        r = [radius * rnd.uniform(0.72, 1.18) for _ in range(6)]
        shoulder = [rnd.uniform(0.48, 0.68) for _ in range(6)]
        tip = (rnd.uniform(-0.35, 0.35) * radius, rnd.uniform(-0.35, 0.35) * radius)

        def at(x, y, z):
            return base[0] + x + lx * z, base[1] + y + ly * z, lz * z
        for k in range(6):
            m = (k + 1) % 6
            t0, t1 = turn0 + math.tau * k / 6, turn0 + math.tau * m / 6
            u0, u1 = (k + 0.02) / 6, (k + 0.98) / 6
            b = len(verts)
            verts += [(at(math.cos(t0) * r[k] * 0.62, math.sin(t0) * r[k] * 0.62, 0), (u0, 1)), (at(math.cos(t1) * r[m] * 0.62, math.sin(t1) * r[m] * 0.62, 0), (u1, 1)),
                      (at(math.cos(t0) * r[k], math.sin(t0) * r[k], shoulder[k] * height), (u0, 1 - shoulder[k])), (at(math.cos(t1) * r[m], math.sin(t1) * r[m], shoulder[m] * height), (u1, 1 - shoulder[m])),
                      (at(tip[0], tip[1], height), ((u0 + u1) / 2, 0.01))]
            faces += [(b, b + 1, b + 3), (b, b + 3, b + 2), (b + 2, b + 3, b + 4)]

    for n in range(3):                           # 群れ: 主の 1 本に、低いものが寄り添う。高さ 1
        rnd, verts, faces = random.Random(80 + n), [], []
        crystal(verts, faces, rnd, 1.0, 0.15, rnd.uniform(2, 8), rnd.uniform(0, math.tau))
        for k in range(6):
            yaw = math.tau * k / 6 + rnd.uniform(-0.4, 0.4)
            crystal(verts, faces, rnd, rnd.uniform(0.32, 0.72), rnd.uniform(0.06, 0.11), rnd.uniform(14, 40), yaw, (math.cos(yaw) * 0.11, math.sin(yaw) * 0.11))
        write_obj("lv_cluster%d.obj" % n, "氷の結晶の群れ。+Z が上", verts, faces)
    rnd, verts, faces = random.Random(90), [], []
    for k in range(9):                           # 敵を閉じ込める氷: 内へ寄り合う太い結晶
        yaw = math.tau * k / 9 + rnd.uniform(-0.2, 0.2)
        crystal(verts, faces, rnd, rnd.uniform(0.75, 1.15), rnd.uniform(0.15, 0.24), rnd.uniform(4, 14), yaw + math.pi, (math.cos(yaw) * 0.34, math.sin(yaw) * 0.34))
    write_obj("lv_iceblock.obj", "敵を閉じ込める氷。+Z が上", verts, faces)
    verts, faces = [], []
    crystal(verts, faces, random.Random(91), 1.0, 0.34, 0, 0)
    write_obj("lv_chip.obj", "砕けた氷・瓦礫のかけら", verts, faces, both=False)

    # 球(直径 1)
    verts, faces = [], []
    for j in range(13):
        for i in range(25):
            t, p = math.tau * i / 24, math.pi * j / 12
            verts.append(((0.5 * math.sin(p) * math.cos(t), 0.5 * math.sin(p) * math.sin(t), 0.5 * math.cos(p)), (i / 24, j / 12)))
    for j in range(12):
        for i in range(24):
            a = j * 25 + i
            faces += [(a, a + 1, a + 26), (a, a + 26, a + 25)]
    write_obj("lv_sphere.obj", "球。直径 1", verts, faces)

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


def flames(name, count, lifetime, size, shape, pos=(0, 0, 0), delay=0.0, times=(0.0,), rise=0.35, alpha=1.0, speed=None):
    """立ちのぼる炎。狭い火元(shape)から小さな炎の粒を密に湧かせ、足す光で重ねる。松明の炎と同じ描き方。
    濃い所は黄から白へ、薄い縁は赤になる。場所・大きさ・向き・速さ・始めのコマは、粒ごとにばらばら。count は時刻 1 つぶんの数の目安"""
    top = lambda v: v.get("max", v.get("constant"))
    low = lambda v: v.get("min", v.get("constant"))
    span = max(times) + 0.20
    body = ((0.0, (1.0, 1.0, 1.0)), (0.25, (1.0, 0.72, 0.50)), (0.60, (0.85, 0.32, 0.16)), (1.0, (0.45, 0.08, 0.05)))
    out = []
    for tag, color, scale, many, long, a in (("Body", (1.0, 0.50, 0.13), 1.00, 1.7, 1.00, 0.42), ("Core", (1.25, 0.86, 0.36), 0.52, 0.9, 0.62, 0.45)):
        e = stream(name + tag, span, count * len(times) * many / span, between(low(lifetime) * 0.70 * long, top(lifetime) * long), speed or between(0.2, 1.0), const(1.0), color, shape, alpha=alpha * a,
                   pos=pos, delay=delay, gravity=-rise * 0.9, life_size=sizes([(0.0, 0.45), (0.20, 1.0), (1.0, 0.30)]), life_color=fade([(0.0, 0.0), (0.12, 1.0), (0.45, 0.70), (0.80, 0.12), (1.0, 0.0)], body))
        lo, hi = low(size) * scale * 0.38, top(size) * scale * 0.62
        e["initial"]["size3D"] = {"x": between(lo, hi), "y": between(lo * 1.5, hi * 1.7), "z": const(1.0)}       # 縦長
        e["renderer"]["texture"] = TEX_REF + "lv_flame%d.png" % (len(name) % 3)
        e["textureSheetAnimation"] = {"enabled": True, "tilesX": 4, "tilesY": 4, "frameOverTime": curve([(0.0, 0.0), (1.0, 0.75)]), "startFrame": between(0.0, 3.0), "cycles": 1}
        e["initial"]["rotation"] = between(-20, 20)
        e["rotationOverLifetime"] = {"enabled": True, "angularVelocity": between(-40, 40)}
        e["velocityOverLifetime"] = {"enabled": True, "linearX": between(-0.35, 0.35), "linearY": between(0.4, 1.6), "linearZ": between(-0.35, 0.35), "space": "World"}
        out.append(e)
    return out


def fire_spot(m, c):
    """部屋に散る火元 1 つ。大きさは粒のばらつきに任せ、燃え始めて、揺れて、消える"""
    base = {"type": "Circle", "radius": 0.34, "radiusThickness": 1.0}
    return flames("spot", 9, between(0.45, 0.85), between(0.9, 1.7), base, pos=(0, 0.42, 0), times=(0.0, 0.3, 0.6, 0.9, 1.2), rise=0.30) + [
        picture("glow", "intro_glow.png", 1.7, 3.2, (1.0, 0.36, 0.08), [(0.0, 0.4), (0.15, 1.0), (1.0, 0.8)], [(0.0, 0.0), (0.12, 0.9), (0.30, 0.6), (0.42, 0.95), (0.60, 0.6), (0.75, 0.8), (1.0, 0.0)], pos=(0, 0.05, 0), floor=True, alpha=0.7),
        stream("ember", 1.3, 16, between(0.7, 1.6), between(0.4, 1.8), between(0.03, 0.08), (1.0, 0.68, 0.24), {"type": "Cone", "angle": 22, "radius": 0.3}, pos=(0, 0.3, 0), gravity=-0.22),
        puffs("smoke", 2, between(0.9, 1.5), between(0.3, 0.8), between(0.6, 1.1), (0.07, 0.045, 0.04), base, 0.35, pos=(0, 1.3, 0), delay=0.25, times=(0.0, 0.4, 0.8), gravity=-0.10, blend="Alpha")]


def storm_spot(m, c):
    """部屋に散る落雷 1 本"""
    return strike("fall", 0, 0, 61, 0.0, c, width=3.2, floor=3.4) + strike("again", 0.05, 0, 64, 0.13, c, width=2.6, floor=2.4)


def flame_column(name, x, z, height, delay, y=0.0):
    """床を割って噴き上がる火柱"""
    wide = height * 0.42
    return flames(name, 17, between(0.45, 0.80), between(height * 0.34, height * 0.62), {"type": "Cone", "angle": 7, "radius": wide * 0.30}, pos=(x, y + 0.60, z), delay=delay, times=(0.0, 0.12, 0.24, 0.36), rise=0.10,
                  speed=between(height * 0.7, height * 1.9)) + [
        picture(name + "Foot", "intro_glow.png", 0.60, height * 0.95, (1.0, 0.45, 0.10), [(0.0, 0.4), (0.2, 1.0), (1.0, 0.9)], SNAP, pos=(x, y + 0.05, z), delay=delay, floor=True, alpha=0.8),
        shards(name + "Spark", 22, between(0.5, 1.1), between(2.0, 6.0), between(0.05, 0.11), (1.0, 0.72, 0.28), {"type": "Cone", "angle": 16, "radius": 0.2}, pos=(x, y + 0.2, z), delay=delay, gravity=0.35, stretch=3.0)]


def molten(name, size, x, z, delay, life):
    """溶けて焼ける床"""
    e = picture(name, "lv_lava.png", life, size, (1.0, 1.0, 1.0), [(0.0, 0.25), (0.12, 0.9), (1.0, 1.0)], [(0.0, 0.0), (0.06, 1.0), (0.55, 0.9), (1.0, 0.0)], pos=(x, 0.03, z), delay=delay, floor=True)
    e["renderer"]["blendMode"] = "Alpha"
    e["initial"]["rotation"] = between(0, 360)
    return e


def strike(name, x, z, seed, delay, c, width=2.6, height=5.0, floor=3.0, y=0.0):
    """落雷 1 本: 雷・床の光・床を走る電気・火花"""
    return bolts(name, 2, (x, y, z), (-90, 0, 0), width, height, c, seed, span=0.10, life=0.11, delay=delay, roll=(-25, 25)) + [
        picture(name + "Glow", "intro_glow.png", 0.32, floor * 1.2, c[2], [(0.0, 1.0), (1.0, 0.6)], SNAP, pos=(x, y + 0.06, z), delay=delay, floor=True),
        picture(name + "Web", "lv_elec%d.png" % (seed % 2), 0.38, floor * 1.5, c[3], [(0.0, 0.5), (0.2, 1.0), (1.0, 1.1)], [(0.0, 1.0), (0.2, 0.5), (0.35, 1.0), (1.0, 0.0)], pos=(x, y + 0.05, z), delay=delay, floor=True, tilt=(seed * 77) % 360),
        shards(name + "Spark", 16, between(0.25, 0.60), between(2.5, 7.0), between(0.05, 0.10), c[2], {"type": "Sphere", "radius": 0.1}, pos=(x, y + 0.2, z), delay=delay, gravity=0.9, stretch=4.0)]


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


def cluster(i, x, z, height, yaw, lean, delay, until):
    """床から突き出す氷の群れ。勢いよく伸びて、until(秒)に一斉に砕ける。縁の光を重ねる"""
    life, rnd = until - delay, random.Random(700 + i)
    show = [(0.0, 1.0), (0.985, 1.0), (1.0, 0.0)]
    grow = [(0.0, 0.05), (0.07, 1.14), (0.12, 0.98), (0.16, 1.0), (0.97, 1.0), (1.0, 1.06)]
    mesh, wide, rot = "lv_cluster%d.obj" % (i % 3), height * rnd.uniform(0.95, 1.30), (-90 + lean, yaw, rnd.uniform(0, 360))
    return [solid("ice%02d" % i, mesh, "lv_ice.png", life, (wide, wide, height), (0.86, 0.95, 1.0), grow, show, pos=(x, -0.06, z), rot=rot, delay=delay, blend="Alpha"),
            solid("iceRim%02d" % i, mesh, "lv_icerim.png", life, (wide, wide, height), (0.45, 0.78, 1.0), grow, [(0.0, 1.0), (0.12, 1.0), (0.35, 0.45), (0.92, 0.45), (0.985, 1.0), (1.0, 0.0)],
                  pos=(x, -0.06, z), rot=rot, delay=delay)]


def chunks(name, count, lifetime, speed, size, color, shape, texture, pos=(0, 0, 0), delay=0.0, gravity=1.0, times=(0.0,), alphas=((0.0, 1.0), (0.7, 1.0), (1.0, 0.0)), blend="Alpha"):
    """回りながら飛ぶ立体のかけら(氷・瓦礫)"""
    e = soft(burst(name, count, lifetime, speed, size, color, shape, gravity=gravity, local_pos=list(pos), delay=delay, times=times, duration=max(times) + 0.1, blend=blend), texture)
    e["renderer"].update({"type": "Mesh", "mesh": TEX_REF + "lv_chip.obj"})
    e["initial"]["rotation3D"] = {k: between(0, 360) for k in "xyz"}
    e["rotationOverLifetime"] = {"enabled": True, "angularVelocity": between(-420, 420)}
    e["sizeOverLifetime"] = sizes([(0.0, 1.0), (1.0, 0.7)])
    e["colorOverLifetime"] = fade(list(alphas))
    return e


def drift(m, c, kind, reach=7.0, delay=0.15, amount=1.0, ahead=0.0):
    """放った後、部屋じゅうに舞う粒。kind: rise(昇る)/ fall(降る)/ swirl(流れる)/ sink(床へ吸われる)"""
    air = {"type": "Box", "boxSize": [reach * 2, 3.8, reach * 2]}
    move = {"rise": (-0.10, between(0.1, 0.9)), "fall": (0.05, between(0.0, 0.25)), "swirl": (-0.02, between(1.2, 3.4)), "sink": (-0.22, between(0.1, 0.5))}[kind]
    out = []
    for name, count, size, color, alpha, life in (("mote", 260, between(0.035, 0.085), c[3], 1.0, between(1.4, 2.6)), ("glow", 110, between(0.09, 0.20), c[2], 0.75, between(1.2, 2.3)),
                                                  ("haze", 46, between(0.30, 0.70), c[1], 0.14, between(1.4, 2.4))):
        e = soft(burst("drift_" + name, int(count * amount / 3), life, move[1], size, color, air, gravity=move[0], local_pos=[0, 1.9, ahead], delay=delay, times=(0.0, 0.18, 0.36), duration=0.5))
        e["initial"]["color"] = {"mode": "Constant", "color": [color[0], color[1], color[2], alpha]}
        # 明滅しながら消える
        e["colorOverLifetime"] = fade([(0.0, 0.0), (0.12, 1.0), (0.35, 0.45), (0.55, 1.0), (0.78, 0.4), (1.0, 0.0)])
        e["sizeOverLifetime"] = sizes([(0.0, 0.6), (0.3, 1.0), (1.0, 0.5)])
        out.append(e)
    return out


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
            stream("roomDust", span * 0.80, 170, between(0.7, 1.1), between(0.1, 0.4), between(0.03, 0.08), c[3], {"type": "Box", "boxSize": [9.0, 3.2, 9.0]}, pos=(0, 1.8, 0), life_color=fade([(0.0, 0.0), (0.25, 1.0), (0.6, 0.5), (1.0, 0.0)])),
            stream("draw", span * 0.85, 90, const(0.45), const(-8.5), between(0.05, 0.10), c[2], {"type": "Sphere", "radius": 4.2, "radiusThickness": 0.3}, pos=hand, stretch=11.0, life_color=fade([(0.0, 0.0), (0.5, 0.9), (1.0, 0.6)])),
            stream("gather", span * 0.80, 90, const(0.45), const(-4.6), between(0.06, 0.10), c[1], {"type": "Circle", "radius": 2.9, "radiusThickness": 0.3}, pos=(0, 0.08, 0), stretch=6.0),
        ]
    if magic["attribute"] == "Dark":
        out.insert(0, black(picture("void", "lv_void.png", span, size * 1.35, BLACK, shut, show, pos=(0, 0.025, 0), floor=True, spin=120)))
    if magic["attribute"] == "Ice":
        frost = picture("frost", "lv_frost.png", span, size * 1.20, (1.0, 1.0, 1.0), [(0.0, 0.1), (0.7, 0.9), (1.0, 1.0)], [(0.0, 0.0), (0.15, 0.9), (1.0, 0.9)], pos=(0, 0.025, 0), floor=True)
        out.insert(0, black(frost))
    return out


def cast(magic, c):
    """放った瞬間の手元"""
    k = 1.0 if magic["level"] == 2 else 1.7
    return [flash("flash", 1.5 * k, c[2], 0.14), glint(1.9 * k, c[3], lifetime=0.20),
            shards("spark", int(26 * k), between(0.18, 0.34), between(2.5 * k, 6.0 * k), between(0.05, 0.10), c[2], {"type": "Sphere", "radius": 0.08}, stretch=4.0)]


# ---- 炎 ----------------------------------------------------------------------

def inferno_area(m, c):
    """渦巻く炎をまとった光線。通った床は溶け、両側から火柱が奥へ向かって次々に噴く。部屋じゅうが燃え残る"""
    length, wide = m["range"], m["width"]
    rnd = random.Random(12)
    out = [molten("lava%d" % i, wide * 1.9, 0, 1.6 + (length - 3.0) * i / 4, 0.05 + 0.05 * i, 2.3) for i in range(5)]
    out += [tube("beamOuter", wide * 1.10, length, c[0], 0.55, 0.85, 1.25), tube("beam", wide * 0.62, length, c[1], 0.70, 0.80, 1.25), tube("beamCore", wide * 0.26, length, c[3], 0.90, 0.74, 1.25)]
    for i, (k, spin, alpha, color) in enumerate(((1.25, 620, 0.95, c[1]), (0.95, -820, 0.85, c[2]))):       # 光線に巻き付く炎の渦
        out.append(solid("swirl%d" % i, "intro_beam.obj", "lv_twist.png", 0.85, (wide * k, wide * k, length), color, [(0.0, 1.0), (1.0, 1.0)], HOLD, pos=(0, 1.25, 0.8), alpha=alpha, spin=spin))
    for i in range(12):
        z = 1.2 + (length - 1.7) * (i / 11) ** 1.3
        out.append(picture("node%02d" % i, "intro_glow.png", 0.78, wide * (0.40 + 0.045 * i), c[0] if i % 2 else c[1], [(0.0, 0.6), (0.1, 1.0), (0.6, 0.9), (1.0, 0.3)], HOLD, pos=(0, 1.25, z), delay=0.008 * i, alpha=0.26))
    out += [
        *flames("jet", 44, between(0.35, 0.60), between(1.2, 2.6), {"type": "Cone", "angle": 5.0, "radius": wide * 0.30}, pos=(0, 1.25, 0.9), times=(0.0, 0.55), rise=0.05, speed=between(length * 0.9, length * 2.2)),
        shards("rush", 60, between(0.25, 0.42), between(length * 2.2, length * 3.6), between(0.08, 0.16), c[3], {"type": "Cone", "angle": 3.5, "radius": wide * 0.5}, pos=(0, 1.25, 0.5), rot=[90, 0, 0], times=(0.0, 0.1, 0.2, 0.3, 0.4), gravity=0.0, stretch=14.0),
        flash("flash", 3.6, c[1], 0.14, pos=(0, 1.2, 1.4)), glint(7.0, c[3], pos=(0, 1.2, 1.4)), wave("ground", 11.0, c[1], 0.50), wave("ground2", 14.0, c[0], 0.75, delay=0.12),
    ]
    for e in out:                                # 噴き出す炎は、撃つ向きへ
        if e["name"].startswith("jet"):
            e["localRotationEuler"] = [90, 0, 0]
    for i in range(5):                           # 光線を軸に飛ぶ輪
        e = picture("ring%d" % i, "just_wave.png", 0.40, wide * 1.05, c[2], [(0.0, 0.4), (0.3, 0.95), (1.0, 1.5)], [(0.0, 0.0), (0.08, 0.9), (0.6, 0.6), (1.0, 0.0)], pos=(0, 1.25, 3.2), delay=0.03 + 0.08 * i, stand=True, space="World")
        e["velocityOverLifetime"] = {"enabled": True, "linearX": const(0), "linearY": const(0), "linearZ": const(length * 2.0), "space": "Local"}
        out.append(e)
    for i in range(4):                           # 両側の火柱。手前から奥へ
        z = 2.4 + (length - 4.0) * i / 3
        for sg in (-1, 1):
            out += flame_column("col%d%s" % (i, "L" if sg < 0 else "R"), sg * wide * rnd.uniform(0.80, 1.05), z + rnd.uniform(-0.4, 0.4), rnd.uniform(3.2, 4.4), 0.12 + 0.13 * i + (0.04 if sg > 0 else 0.0))
    out += flames("path", 40, between(0.60, 1.10), between(1.3, 2.6), {"type": "Box", "boxSize": [wide, 0.10, length * 0.95]}, pos=(0, 0.60, length * 0.5), delay=0.35, times=(0.0, 0.25, 0.50, 0.75, 1.0), rise=0.30)
    return out + [
        shards("ember", 130, between(0.9, 1.8), between(0.5, 2.6), between(0.05, 0.13), c[2], {"type": "Box", "boxSize": [13.0, 1.6, length * 1.2]}, pos=(0, 0.9, length * 0.35), delay=0.10, times=(0.0, 0.35, 0.70, 1.05), gravity=-0.30),
        puffs("smoke", 16, between(0.9, 1.5), between(0.3, 1.0), between(1.0, 1.9), (0.09, 0.055, 0.045), {"type": "Box", "boxSize": [9.0, 0.6, length * 0.8]}, 0.45, pos=(0, 2.6, length * 0.5), delay=0.45, times=(0.0, 0.3, 0.6), gravity=-0.05, blend="Alpha")]


def inferno_end(m, c):
    """光線の先(壁か、届く端)で起きる大爆発。中心は胸の高さ"""
    out = [{**e, "startDelay": e.get("startDelay", 0.0) + 0.10} for e in explosion(4.2, c, FIRE_COOL, ((0.13, 0.08, 0.07), 0.55), core=0.5)]
    out += [{**e, "startDelay": e.get("startDelay", 0.0) + 0.38, "name": e["name"] + "2"} for e in explosion(3.0, c, FIRE_COOL, ((0.13, 0.08, 0.07), 0.45)) if e["name"] not in ("scorch", "smoke")]
    lava = molten("lava", 8.0, 0, 0, 0.10, 2.4)
    lava["localPosition"] = [0, -0.96, 0]
    out.append(lava)
    for i in range(7):
        t = math.tau * i / 7
        out += flame_column("tower%d" % i, math.sin(t) * 2.4, math.cos(t) * 2.4, 3.8, 0.24 + 0.05 * i, y=-0.98)
    return out + flames("bloom", 34, between(0.45, 0.85), between(1.8, 3.6), {"type": "Sphere", "radius": 1.2}, pos=(0, 0.6, 0), delay=0.12, times=(0.0, 0.14, 0.28), rise=0.4, speed=between(1.0, 5.0))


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
        *(flames("tongue", 26, between(0.35, 0.70), between(b * 0.40, b * 0.85), {"type": "Sphere", "radius": b * 0.20}, pos=(0, 0.1, 0), delay=0.02, times=(0.0, 0.08), rise=0.4, speed=between(b * 0.5, b * 2.0)) if cool else []),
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

def nova_ice_area(m, c):
    r, until = m["range"], 1.05
    rnd = random.Random(5)
    out, i = [], 0
    for ring, count, height in ((0.45, 6, 1.0), (0.86, 11, 1.45)):
        for k in range(count):
            yaw = 360 / count * k + rnd.uniform(-10, 10)
            d = r * ring * rnd.uniform(0.94, 1.05)
            out += cluster(i, math.sin(math.radians(yaw)) * d, math.cos(math.radians(yaw)) * d, height * rnd.uniform(0.8, 1.2), yaw, rnd.uniform(10, 24), 0.16 * ring, until)
            i += 1
    return [frozen_floor(r * 2.5, 0, 1.75)] + out + [
        wave("ring", r * 2.2, c[3], 0.34), wave("ring2", r * 2.1, c[1], 0.50, delay=0.06),
        puffs("mist", 26, between(0.7, 1.1), between(1.0, 3.0), between(0.8, 1.5), c[1], {"type": "Circle", "radius": r * 0.5, "radiusThickness": 1.0}, 0.26, pos=(0, 0.7, 0), times=(0.0, 0.2)),
        flash("flash", 3.4, c[1], 0.16, pos=(0, 1.0, 0)),
    ] + shatter(r * 1.7, 0, until, c, 0.6) + drift(m, c, "fall", reach=7.0, amount=2.0)


def frozen_floor(size, ahead, life):
    """床に張っていく氷"""
    e = picture("frost", "lv_frost.png", life, size, (1.0, 1.0, 1.0), [(0.0, 0.08), (0.10, 0.62), (0.22, 0.95), (1.0, 1.0)], [(0.0, 0.0), (0.05, 1.0), (0.80, 1.0), (1.0, 0.0)], pos=(0, 0.035, ahead), floor=True)
    e["renderer"]["blendMode"] = "Alpha"
    return e


def shatter(size, ahead, at, c, k=1.0):
    """張った氷が一斉に砕ける"""
    area = {"type": "Box", "boxSize": [size, 1.6, size]}
    return [
        chunks("chip", int(130 * k), between(0.7, 1.4), between(1.5, 6.5), between(0.12, 0.42), (0.88, 0.96, 1.0), area, "lv_ice.png", pos=(0, 1.0, ahead), delay=at, gravity=1.0),
        shards("glass", int(420 * k), between(0.6, 1.5), between(1.0, 6.0), between(0.03, 0.10), c[3], area, pos=(0, 1.1, ahead), delay=at, gravity=0.7),
        puffs("burst", int(40 * k), between(0.6, 1.1), between(0.8, 3.0), between(0.8, 1.7), c[2], area, 0.34, pos=(0, 1.0, ahead), delay=at),
        picture("shatterFlash", "intro_glow.png", 0.22, size * 1.1, c[2], [(0.0, 0.7), (1.0, 1.0)], SNAP, pos=(0, 1.4, ahead), delay=at, alpha=0.55),
        wave("shatterRing", size * 1.9, c[3], 0.45, delay=at),
        picture("shatterFloor", "intro_glow.png", 0.5, size * 1.6, c[2], [(0.0, 0.7), (1.0, 1.0)], SNAP, pos=(0, 0.06, ahead), delay=at, floor=True, alpha=0.55),
    ]


def zero_area(m, c):
    """凍気が走った所から床が凍り、氷の群れが次々に突き出す。静まり返ったあと、すべて砕け散る"""
    r, half, until = m["range"], m["angle"] / 2, 1.85
    rnd = random.Random(9)
    out, i = [], 0
    for ring, count, height in ((0.22, 3, 1.1), (0.42, 5, 1.8), (0.66, 7, 2.6), (0.92, 9, 3.4)):
        for k in range(count):
            yaw = -half * 0.95 + half * 1.9 * (k + 0.5) / count + rnd.uniform(-4, 4)
            d = r * ring * rnd.uniform(0.93, 1.06)
            out += cluster(i, math.sin(math.radians(yaw)) * d, math.cos(math.radians(yaw)) * d, height * rnd.uniform(0.72, 1.18), yaw, rnd.uniform(6, 20), 0.36 * ring + rnd.uniform(0, 0.04), until)
            i += 1
    fan = {"type": "Cone", "angle": half * 0.55, "radius": 0.4}
    room = {"type": "Box", "boxSize": [r * 1.7, 0.4, r * 1.3]}
    out = [frozen_floor(r * 2.7, r * 0.42, 2.75), wave("ground", r * 1.6, c[2], 0.45)] + out
    out += [
        # 凍気の波: 白い霧の壁が扇に走り、床を這って残る
        puffs("breath", 34, between(0.55, 0.85), between(r * 0.8, r * 1.5), between(0.9, 1.7), c[2], fan, 0.30, pos=(0, 0.8, 0.4), rot=[90, 0, 0], times=(0.0, 0.08, 0.16, 0.24)),
        puffs("mist", 22, between(1.2, 1.9), between(0.2, 0.6), between(1.1, 2.0), c[1], room, 0.20, pos=(0, 0.85, r * 0.5), delay=0.25, times=(0.0, 0.35, 0.70, 1.05)),
        shards("rush", 44, between(0.25, 0.42), between(r * 1.8, r * 3.2), between(0.05, 0.11), c[3], fan, pos=(0, 0.9, 0.4), rot=[90, 0, 0], times=(0.0, 0.07, 0.14, 0.21), gravity=0.0, stretch=12.0),
        # 突き出すときに飛ぶかけら
        chunks("spray", 26, between(0.5, 0.9), between(1.5, 5.0), between(0.06, 0.18), (0.88, 0.96, 1.0), room, "lv_ice.png", pos=(0, 0.5, r * 0.5), delay=0.10, times=(0.0, 0.12, 0.24)),
        flash("flash", 3.2, c[1], 0.14, pos=(0, 1.1, 1.2)), glint(5.5, c[3], pos=(0, 1.1, 1.2)),
    ]
    return out + shatter(r * 1.35, r * 0.5, until, c) + drift(m, c, "fall", reach=9.0, ahead=2.0, amount=3.6) + [
        # 吹き続ける細かい雪
        shards("snow", 120, between(1.2, 2.2), between(0.4, 1.4), between(0.025, 0.060), c[3], {"type": "Box", "boxSize": [r * 1.9, 3.6, r * 1.9]}, pos=(0, 2.0, r * 0.3), delay=0.2, times=(0.0, 0.4, 0.8, 1.2), gravity=0.10)]


def ice_target(m, c):
    """当たった敵を閉じ込める氷。ほかの氷と一緒に砕ける"""
    until = 1.85 if m["level"] == 3 else 1.05
    size, delay = 1.9 if m["level"] == 3 else 1.6, 0.06
    life, show = until - delay, [(0.0, 1.0), (0.985, 1.0), (1.0, 0.0)]
    grow = [(0.0, 0.2), (0.08, 1.10), (0.14, 1.0), (0.96, 1.0), (1.0, 1.08)]
    return [solid("block", "lv_iceblock.obj", "lv_ice.png", life, (size, size, size), (0.80, 0.93, 1.0), grow, show, pos=(0, -0.05, 0), rot=(-90, 0, 0), delay=delay, alpha=0.88, blend="Alpha"),
            solid("blockRim", "lv_iceblock.obj", "lv_icerim.png", life, (size, size, size), c[2], grow, show, pos=(0, -0.05, 0), rot=(-90, 0, 0), delay=delay, alpha=0.7),
            picture("blockGlow", "intro_glow.png", 0.30, 2.6, c[2], [(0.0, 0.6), (1.0, 1.0)], SNAP, pos=(0, 0.9, 0), alpha=0.6),
            chunks("chip", 22, between(0.5, 1.0), between(2.0, 6.0), between(0.10, 0.28), (0.88, 0.96, 1.0), {"type": "Sphere", "radius": 0.5}, "lv_ice.png", pos=(0, 0.9, 0), delay=until),
            shards("glass", 60, between(0.4, 0.9), between(2.0, 6.5), between(0.03, 0.08), c[3], {"type": "Sphere", "radius": 0.5}, pos=(0, 0.9, 0), delay=until, gravity=0.8),
            puffs("puff", 8, between(0.5, 0.8), between(0.4, 1.4), between(0.6, 1.1), c[2], {"type": "Sphere", "radius": 0.4}, 0.35, pos=(0, 0.9, 0), delay=until)]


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
    """極太の雷の奔流。天井に雷雲が湧き、部屋じゅうへ雷が落ち続け、床を電気が走る"""
    length, wide = m["range"], m["width"]
    out = [puffs("cloud", 26, between(1.3, 1.9), between(0.2, 0.7), between(2.0, 3.4), (0.035, 0.030, 0.075), {"type": "Box", "boxSize": [15.0, 0.3, 16.0]}, 0.80, pos=(0, 4.35, 4.0), times=(0.0, 0.25, 0.50), blend="Alpha"),
           puffs("cloudGlow", 12, between(0.10, 0.22), between(0.0, 0.2), between(2.0, 3.6), c[0], {"type": "Box", "boxSize": [13.0, 0.3, 14.0]}, 0.55, pos=(0, 4.2, 4.0), times=(0.05, 0.20, 0.42, 0.65, 0.90, 1.20))]
    out += [tube("beamOuter", wide * 1.10, length, c[0], 0.32, 0.95, 1.3), tube("beam", wide * 0.70, length, c[1], 0.60, 0.88, 1.3), tube("beamCore", wide * 0.30, length, c[3], 0.95, 0.80, 1.3)]
    # 何本もの稲妻が絡み合う
    out += bolts("main", 9, (0, 1.3, 0.55), (0, 0, 0), wide * 1.9, length, c, 51, span=0.75, life=0.12, roll=(-70, 70)) + bolts("cross", 9, (0, 1.3, 0.55), (0, 0, 0), wide * 1.6, length, c, 57, span=0.75, life=0.12, delay=0.04, roll=(50, 130))
    rnd = random.Random(52)
    for i in range(6):                           # 光線から壁や床へ外れて走る稲妻
        out += bolts("stray%d_" % i, 2, (0, 1.3, 1.0 + 1.6 * i), (rnd.uniform(-22, 14), rnd.choice((-1, 1)) * rnd.uniform(28, 70), 0), 1.7, rnd.uniform(4.0, 6.5), c, 90 + i, span=0.45, life=0.09, delay=0.05 + 0.07 * i)
    for i in range(12):
        z = 1.2 + (length - 1.6) * (i / 11) ** 1.2
        out.append(picture("node%02d" % i, "intro_glow.png", 0.75, wide * 1.15, c[1], [(0.0, 1.0), (0.6, 0.8), (1.0, 0.2)], HOLD, pos=(0, 1.3, z), delay=0.006 * i, alpha=0.18))
    for i in range(6):                           # 床一面を走る電気
        out.append(picture("web%d" % i, "lv_elec%d.png" % (i % 2), 0.26, 13.0, c[3] if i % 2 else c[2], [(0.0, 0.75), (0.3, 1.0), (1.0, 1.05)], [(0.0, 1.0), (0.3, 0.4), (0.5, 0.9), (1.0, 0.0)], pos=(0, 0.045, 3.5), delay=0.04 + 0.24 * i, floor=True, tilt=67 * i, alpha=0.75))
    return out + [
        flash("flash", 3.6, c[2], 0.14, pos=(0, 1.3, 1.3)), glint(8.0, c[3], pos=(0, 1.3, 1.3)), wave("ground", 11.0, c[2], 0.45), wave("ground2", 14.0, c[0], 0.65, delay=0.10),
        shards("rush", 60, between(0.18, 0.30), between(length * 2.4, length * 3.8), between(0.07, 0.15), c[3], {"type": "Cone", "angle": 3.5, "radius": wide * 0.5}, pos=(0, 1.3, 0.4), rot=[90, 0, 0], times=(0.0, 0.12, 0.24, 0.36, 0.48, 0.60), gravity=0.0, stretch=16.0),
        # 宙に浮いて弾ける火花
        shards("spark", 110, between(0.35, 0.80), between(0.8, 3.5), between(0.04, 0.09), c[3], {"type": "Box", "boxSize": [12.0, 3.4, length]}, pos=(0, 1.8, length * 0.4), delay=0.05, times=(0.0, 0.25, 0.50, 0.75, 1.0, 1.25), gravity=0.25, stretch=4.0)]


def keraunos_end(m, c):
    """光線の先へ、溜めてから落ちる特大の雷"""
    at = 0.92
    out = [shards("gather", 90, between(0.30, 0.50), const(-9.0), between(0.05, 0.10), c[2], {"type": "Sphere", "radius": 3.6, "radiusThickness": 0.3}, gravity=0.0, delay=0.38, times=(0.0, 0.15), stretch=10.0),
           picture("mark", "intro_ring.png", 0.62, 5.0, c[2], [(0.0, 1.3), (0.8, 1.0), (1.0, 0.1)], [(0.0, 0.0), (0.3, 0.9), (1.0, 1.0)], pos=(0, -0.95, 0), delay=0.32, floor=True, spin=260)]
    for i, (x, z, w) in enumerate(((0, 0, 6.5), (0.5, 0.3, 5.0), (-0.6, -0.2, 5.0), (1.3, -0.8, 3.6), (-1.4, 0.9, 3.6))):
        out += strike("mega%d_" % i, x, z, 120 + i, at + 0.035 * i, c, width=w, floor=7.0 if i == 0 else 4.0, y=-0.98)
    for color, k, alpha in ((c[0], 3.4, 0.7), (c[1], 2.2, 0.9), (c[3], 1.1, 1.0)):
        out.append(solid("pillar%.1f" % k, "intro_beam.obj", "intro_beam.png", 0.55, (k, k, 5.2), color, [(0.0, 1.0), (1.0, 1.0)], [(0.0, 1.0), (0.4, 0.8), (1.0, 0.0)], pos=(0, -0.98, 0), rot=(-90, 0, 0), delay=at, alpha=alpha))
    return out + [{**e, "startDelay": e.get("startDelay", 0.0) + at} for e in explosion(4.0, c, None, ((0.05, 0.04, 0.10), 0.55), core=0.5)]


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


ENGULF = 0.82      # 闇が飲み込んでから弾けるまで [秒](DungeonStates.cpp の ENGULF_TIME と合わせる)
BLACK = (1.0, 1.0, 1.0)      # 重ねる闇は、絵の色をそのまま使う


def black(e):
    e["renderer"]["blendMode"] = "Alpha"
    return e


def tendril(name, x, z, height, wide, lean, yaw, delay, life, sway):
    """床から伸びて、中心へしなだれる闇の触手"""
    return black(solid(name, "lv_strip.obj", "lv_tendril.png", life, (wide, wide, height), BLACK, [(0.0, 0.05), (0.40, 0.90), (0.80, 1.05), (1.0, 0.10)], [(0.0, 0.0), (0.12, 1.0), (0.90, 1.0), (1.0, 0.0)],
                       pos=(x, -0.98, z), rot=(-90 + lean, yaw, sway), delay=delay, blend="Alpha"))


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
    """進む黒い穴。まわりの光・瓦礫・煙が、尾を引いて吸い込まれていく"""
    r = m["radius"]
    void = stream("shadow", 1.0, 7, const(0.42), const(0), const(r * 5.4), BLACK, {"enabled": False}, space="Local", loop=True, pos=(0, -0.95, 0), life_size=sizes([(0.0, 0.85), (1.0, 1.0)]),
                  life_color=fade([(0.0, 0.0), (0.35, 0.9), (0.65, 0.9), (1.0, 0.0)]))
    void["renderer"].update({"type": "Mesh", "mesh": TEX_REF + "floor_quad.obj", "texture": TEX_REF + "lv_void.png", "blendMode": "Alpha"})
    void["localRotationEuler"] = [90, 0, 0]
    void["rotationOverLifetime"] = {"enabled": True, "angularVelocity": const(240)}
    smoke = loop_puffs("smoke", 60, between(0.45, 0.80), between(0.2, 0.9), between(r * 1.4, r * 2.6), (0.030, 0.006, 0.060), r * 1.0, 0.75, blend="Alpha")
    rock = chunks("rock", 14, between(0.45, 0.60), const(-r * 6.0), between(0.08, 0.24), (0.34, 0.28, 0.42), {"type": "Sphere", "radius": r * 4.2, "radiusThickness": 0.2}, "lv_ice.png", gravity=0.0, alphas=((0.0, 0.0), (0.2, 1.0), (0.9, 1.0), (1.0, 0.0)))
    rock.update({"looping": True, "duration": 1.0})
    rock["emission"] = {"enabled": True, "rateOverTime": const(26), "bursts": []}
    rock["maxParticles"] = 24
    return [
        void, smoke, rock,
        # 部屋の遠くから集まる光の筋
        stream("draw", 1.0, 130, between(0.42, 0.55), const(-r * 13.0), between(0.05, 0.11), c[1], {"type": "Sphere", "radius": r * 7.6, "radiusThickness": 0.35}, space="Local", stretch=12.0, loop=True,
               life_color=fade([(0.0, 0.0), (0.5, 1.0), (0.9, 0.9), (1.0, 0.0)])),
        stream("mote", 1.0, 150, between(0.7, 1.3), between(0.1, 0.6), between(0.05, 0.13), c[2], {"type": "Sphere", "radius": r * 2.2}, loop=True),
        swirl_loop("glow", r * 4.6, c[0], 180, 0.55), swirl_loop("disk", r * 3.6, c[1], 300, 0.55), swirl_loop("disk2", r * 2.6, c[3], 460, 0.45), core_dark("core", r * 1.30, 0.12, rate=24),
    ]


def shadow_hit(m, c):
    b = m["blast"]
    return [black(picture("void", "lv_void.png", 1.1, b * 2.4, BLACK, [(0.0, 0.2), (0.25, 0.95), (1.0, 1.0)], [(0.0, 0.0), (0.08, 1.0), (0.55, 1.0), (1.0, 0.0)], pos=(0, -0.95, 0), floor=True, spin=220)),
            solid("dome", "lv_sphere.obj", "lv_dome.png", 0.34, (b * 1.5,) * 3, BLACK, [(0.0, 0.2), (0.45, 1.0), (0.75, 1.02), (1.0, 0.05)], [(0.0, 0.95), (0.9, 0.95), (1.0, 0.0)], rot=(-90, 0, 0), spin=320, blend="Alpha")] + [
            {**e, "startDelay": e.get("startDelay", 0.0) + 0.22} for e in explosion(b, c, None, ((0.06, 0.01, 0.12), 0.85), core=0.35)] + drift(m, c, "rise", reach=6.0, delay=0.25, amount=1.8)


def hole_hit(m, c):
    """闇のドームが広がって、範囲の全部を飲み込む。1 点へ潰れ、弾けたあとに闇の破片が舞う"""
    b, pop = m["blast"], ENGULF
    rnd = random.Random(33)
    swallow = [(0.0, 0.04), (0.30, 0.66), (0.62, 0.98), (0.84, 1.03), (0.97, 0.05), (1.0, 0.02)]
    solidly = [(0.0, 1.0), (0.97, 1.0), (1.0, 0.0)]
    size = b * 2.0
    ring = {"type": "Sphere", "radius": b * 1.55, "radiusThickness": 0.35}
    out = [
        black(picture("void", "lv_void.png", 2.1, b * 3.0, BLACK, [(0.0, 0.10), (0.16, 0.85), (0.38, 1.0), (1.0, 0.92)], [(0.0, 0.0), (0.05, 1.0), (0.60, 1.0), (1.0, 0.0)], pos=(0, -0.95, 0), floor=True, spin=150)),
        solid("dome", "lv_sphere.obj", "lv_dome.png", pop, (size, size, 6.0), BLACK, swallow, solidly, rot=(-90, 0, 0), spin=260, blend="Alpha"),
        solid("domeVein", "lv_sphere.obj", "lv_twist.png", pop, (size * 1.02, size * 1.02, 6.1), c[1], swallow, solidly, rot=(-90, 0, 0), spin=-420, alpha=0.34),
        # 飲み込まれていく光・瓦礫・煙
        shards("draw", 70, between(0.26, 0.40), const(-b * 4.0), between(0.05, 0.12), c[2], ring, gravity=0.0, stretch=14.0, times=(0.0, 0.12, 0.24, 0.36, 0.48)),
        chunks("rock", 16, between(0.35, 0.50), const(-b * 2.9), between(0.12, 0.38), (0.34, 0.28, 0.42), ring, "lv_ice.png", gravity=0.0, times=(0.0, 0.14, 0.28), alphas=((0.0, 0.0), (0.2, 1.0), (0.9, 1.0), (1.0, 0.0))),
        puffs("gloom", 14, between(0.45, 0.65), const(-b * 1.3), between(0.6, 1.1), (0.030, 0.006, 0.060), {"type": "Sphere", "radius": b * 1.1, "radiusThickness": 0.3}, 0.85, times=(0.0, 0.10, 0.20), blend="Alpha"),
    ]
    for i in range(16):                          # 範囲の縁から伸びて、中心へしなだれる触手
        yaw = 360 / 16 * i + rnd.uniform(-9, 9)
        d = b * rnd.uniform(0.80, 1.15)
        out.append(tendril("arm%02d" % i, math.sin(math.radians(yaw)) * d, math.cos(math.radians(yaw)) * d, rnd.uniform(2.4, 4.8), rnd.uniform(0.9, 1.6), -rnd.uniform(14, 36), yaw, rnd.uniform(0.0, 0.14), pop - 0.06, rnd.uniform(-30, 30)))
    late = explosion(b, c, None, ((0.06, 0.01, 0.12), 0.85), core=0.30)
    late += [
        shards("shock", 120, between(0.30, 0.55), between(b * 2.4, b * 4.6), between(0.07, 0.15), c[2], {"type": "Sphere", "radius": 0.3}, stretch=12.0, gravity=0.0),
        picture("shockRing", "just_wave.png", 0.42, b * 2.6, c[2], [(0.0, 0.05), (0.4, 0.75), (1.0, 1.0)], SNAP, stand=True),
        chunks("shard", 34, between(0.8, 1.6), between(2.0, 7.0), between(0.08, 0.26), (0.42, 0.30, 0.58), {"type": "Sphere", "radius": 0.5}, "lv_ice.png", gravity=0.55),
        puffs("wisp", 22, between(1.0, 1.7), between(0.6, 2.4), between(0.6, 1.2), (0.045, 0.010, 0.090), {"type": "Sphere", "radius": 0.8}, 0.75, blend="Alpha", gravity=-0.06),
    ] + drift(m, c, "rise", reach=9.0, delay=0.05, amount=3.6)
    for e in late:
        e["startDelay"] = e.get("startDelay", 0.0) + pop
        # 弾は胸の高さ(1.0 m)にあるので、部屋を漂う粒は下げる
        if e["name"].startswith("drift_"):
            e["localPosition"] = [0, 0.9, 0]
        out.append(e)
    return out


def dark_target(m, c):
    """当たった敵に絡みつき、床へ引きずり込む触手"""
    grand = m["level"] == 3
    life = ENGULF if grand else 0.70
    out = [black(picture("pool", "lv_void.png", life + 0.5, 2.6, BLACK, [(0.0, 0.2), (0.25, 1.0), (1.0, 0.9)], [(0.0, 0.0), (0.1, 1.0), (0.65, 1.0), (1.0, 0.0)], pos=(0, 0.05, 0), floor=True, spin=260))]
    for i in range(7):
        yaw = 360 / 7 * i
        e = tendril("grab%d" % i, math.sin(math.radians(yaw)) * 0.62, math.cos(math.radians(yaw)) * 0.62, 1.5 + 0.35 * (i % 3), 0.45, -22, yaw, 0.02 * i, life - 0.14, 20 * (i % 2) - 10)
        e["localPosition"][1] = 0.0
        out.append(e)
    return out + [puffs("gloom", 14, between(0.4, 0.7), between(0.1, 0.5), between(0.6, 1.1), (0.030, 0.006, 0.060), {"type": "Sphere", "radius": 0.45}, 0.85, pos=(0, 0.8, 0), times=(0.0, 0.2), blend="Alpha", gravity=0.10),
                  shards("spark", 40, between(0.4, 0.8), between(0.5, 2.0), between(0.04, 0.10), c[2], {"type": "Sphere", "radius": 0.6}, pos=(0, 0.8, 0), times=(0.0, 0.25), gravity=-0.4)]


# ---- 当たった敵ごと ----------------------------------------------------------

def fire_target(m, c):
    """敵を包んで噴き上がる火柱"""
    return [molten("lava", 3.2, 0, 0, 0.0, 1.6)] + flame_column("burn", 0, 0, 4.2, 0.0) + flames("body", 30, between(0.40, 0.75), between(0.9, 1.7), {"type": "Circle", "radius": 0.55}, pos=(0, 0.8, 0), times=(0.0, 0.18, 0.36, 0.54, 0.72), rise=0.5) + [
        shards("ember", 60, between(0.6, 1.2), between(0.5, 2.5), between(0.04, 0.10), c[2], {"type": "Sphere", "radius": 0.5}, pos=(0, 0.8, 0), times=(0.0, 0.3), gravity=-0.35)]


def wind_target(m, c):
    """斬り刻む刃と、巻き上がる渦"""
    out = twister("lift", 0, 0, 2.6, 1.8, c, 0.0, 0.85, 0.65, 760)
    for i in range(6):
        e = picture("cut%d" % i, "lv_slash.png", 0.16, 2.0, c[3] if i % 2 else c[2], [(0.0, 0.6), (1.0, 1.15)], [(0.0, 0.0), (0.2, 1.0), (1.0, 0.0)], pos=(0, 0.8, 0), delay=0.07 * i, tilt=(137 * i) % 360)
        out.append(e)
    return out + [shards("leaf", 40, between(0.5, 0.9), between(1.0, 3.5), between(0.04, 0.10), c[2], {"type": "Circle", "radius": 0.6}, pos=(0, 0.3, 0), times=(0.0, 0.25), gravity=-0.9, stretch=3.0)]


def thunder_target(m, c):
    """頭上から落ちる雷と、体に残る放電"""
    out = strike("hitA", 0, 0, 71, 0.0, c, width=3.6, floor=3.6) + strike("hitB", 0.2, 0.1, 72, 0.32, c, width=3.0, floor=3.0) + strike("hitC", -0.2, 0, 73, 0.62, c, width=3.0, floor=3.0)
    rnd = random.Random(72)
    for i in range(8):
        out += bolts("arc%d_" % i, 1, (rnd.uniform(-0.3, 0.3), rnd.uniform(0.3, 1.2), rnd.uniform(-0.3, 0.3)), (rnd.uniform(-180, 180), rnd.uniform(0, 360), 0), 0.5, 1.1, c, 80 + i, delay=0.10 + 0.07 * i, life=0.05)
    return out + [picture("hit", "intro_glow.png", 0.35, 3.0, c[2], [(0.0, 1.0), (1.0, 0.5)], SNAP, pos=(0, 0.06, 0), floor=True),
                  shards("spark", 50, between(0.3, 0.7), between(2.0, 6.5), between(0.04, 0.09), c[2], {"type": "Sphere", "radius": 0.3}, pos=(0, 0.6, 0), times=(0.0, 0.2), gravity=0.8, stretch=4.0)]


def light_target(m, c):
    """差し込む光の柱と、立つ光の十字"""
    return shaft("beam", 0, 0, 1.5, 5.0, c, 0.0, 0.80, 0.55) + [
        picture("cross", "just_glint.png", 0.70, 3.4, c[3], [(0.0, 0.2), (0.2, 1.0), (1.0, 1.1)], [(0.0, 0.0), (0.12, 1.0), (0.6, 0.9), (1.0, 0.0)], pos=(0, 1.0, 0)),
        shards("rise", 50, between(0.6, 1.1), between(0.1, 0.5), between(0.05, 0.12), c[2], {"type": "Circle", "radius": 0.7}, pos=(0, 0.1, 0), times=(0.0, 0.2), gravity=-0.6)]


# ---- 書き出し -----------------------------------------------------------------

RECIPES = {
    "FlareBurst":     {"Body": flare_body, "Hit": lambda m, c: explosion(m["blast"], c, FIRE_COOL, ((0.13, 0.08, 0.07), 0.55))},
    "GaleStorm":      {"Area": gale_area},
    "FrostNova":      {"Area": nova_ice_area, "Target": ice_target},
    "LightningLance": {"Area": lance_area},
    "HolyCircle":     {"Area": holy_area},
    "ShadowFlare":    {"Body": shadow_body, "Hit": shadow_hit, "Target": dark_target},
    "Inferno":        {"Area": inferno_area, "Hit": inferno_end, "Scatter": fire_spot, "Target": fire_target},
    "Tempest":        {"Area": tempest_area, "Target": wind_target},
    "AbsoluteZero":   {"Area": zero_area, "Target": ice_target},
    "Keraunos":       {"Area": keraunos_area, "Hit": keraunos_end, "Scatter": storm_spot, "Target": thunder_target},
    "Celestia":       {"Area": celestia_area, "Target": light_target},
    "BlackHole":      {"Body": hole_body, "Hit": hole_hit, "Target": dark_target},
}


# 放った後に、部屋じゅうを舞う粒(氷と闇は、それぞれの中で足している)
DRIFT = {
    "FlareBurst":     {"Hit": {"kind": "rise", "reach": 6.0, "amount": 1.8}},
    "GaleStorm":      {"Area": {"kind": "swirl", "reach": 7.0, "ahead": 1.0, "amount": 2.0}},
    "LightningLance": {"Area": {"kind": "rise", "reach": 7.0, "ahead": 2.0, "amount": 2.0}},
    "HolyCircle":     {"Area": {"kind": "rise", "reach": 7.0, "amount": 2.0}},
    "Inferno":        {"Area": {"kind": "rise", "reach": 9.0, "ahead": 3.0, "amount": 3.6}},
    "Tempest":        {"Area": {"kind": "swirl", "reach": 9.0, "ahead": 1.0, "amount": 3.6}},
    "Keraunos":       {"Area": {"kind": "rise", "reach": 9.0, "ahead": 3.0, "amount": 3.6}},
    "Celestia":       {"Area": {"kind": "fall", "reach": 9.0, "ahead": 1.0, "amount": 3.6}},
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
            if kind in DRIFT.get(magic_id, {}):
                emitters = emitters + drift(magic, c, **DRIFT[magic_id][kind])
            name = "%s_%s" % (magic_id, kind)
            with open(os.path.join(FX, name + ".particle"), "w", encoding="utf-8", newline="\n") as f:
                f.write(json.dumps({"version": 1, "name": name, "emitters": emitters}, ensure_ascii=False, indent=1) + "\n")
            print("wrote %-22s emitters=%3d lifetime=%s" % (name, len(emitters), "loop" if kind == "Body" else "%.2f" % life_of(emitters)))


if __name__ == "__main__":
    main()
