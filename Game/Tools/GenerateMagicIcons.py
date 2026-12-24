#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
魔法のアイコン 18 枚を 1 枚のアトラスに描く(Game/Docs/11_UI改装設計.md §19)。Pillow と NumPy を使う。

  uv run --with pillow --with numpy python Game/Tools/GenerateMagicIcons.py [--only FireBall,Inferno] [--out 別の場所.png]

6 列 × 3 行、1 枚 256 × 256 px(全体 1536 × 768)。列は属性(炎・風・氷・雷・光・闇)、行は段階(3 行目が極大魔法)。
並びは魔法メニューのマスと同じ(Application/Data/MagicTable.h の GetMagicCell)。

丸(半径 DISC)いっぱいに、暗い地と光で魔法の場面を描く。UI の輪(md_slot_ring)が丸の縁に重なる大きさで置く。
段階は、場面の激しさと縁で見分ける: 1 は縁なし、2 は銀の縁と宝石 2 つ、3 は輪の外へ出る金の棘と宝石 3 つ。

明るさは 1 を超えてよい値(HDR)で足していき、最後ににじみを付けて 0〜1 へ丸める。乱数は種を固定するので、同じ版なら同じ絵になる。
"""
import argparse
import math
import os

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
GAME = os.path.dirname(HERE)
OUT = os.path.join(GAME, "Assets", "MagicDungeon", "UI", "md_icons.png")

TILE = 256
N = 512          # 描くときの一辺 [px]
DISC = 0.84      # 丸の半径(マスの半分に対する割合)

_y, _x = np.mgrid[0:N, 0:N]
X = (_x + 0.5) / N * 2 - 1
Y = (_y + 0.5) / N * 2 - 1      # 下が +
R = np.hypot(X, Y)
A = np.arctan2(Y, X)
_fx = np.fft.fftfreq(N)[None, :]
_fy = np.fft.fftfreq(N)[:, None]


# ---- 道具 --------------------------------------------------------------------

def sat(v):
    return np.clip(v, 0.0, 1.0)


def step(a, b, v):
    """a で 0、b で 1 になめらかに変わる(a > b なら逆向き)"""
    t = sat((v - a) / (b - a))
    return t * t * (3 - 2 * t)


def blur(img, sigma):
    """ガウスぼかし。sigma はマスの半分を 1 とした長さ"""
    k = np.exp(-2 * (math.pi * sigma * N / 2) ** 2 * (_fx ** 2 + _fy ** 2))
    pad = np.fft.fft2(img, axes=(0, 1))
    return np.real(np.fft.ifft2(pad * (k[..., None] if img.ndim == 3 else k), axes=(0, 1)))


_noise = {}


def noise(seed, u, v, rough=1.7):
    """つながる雲の模様(0〜1)を (u, v) で引く。1 で一周する"""
    key = (seed, rough)
    if key not in _noise:
        white = np.random.RandomState(seed).normal(size=(N, N))
        f = np.hypot(_fx, _fy) * N
        f[0, 0] = 1
        spec = np.fft.fft2(white) / np.maximum(f, 2.0) ** rough
        spec[0, 0] = 0
        t = np.real(np.fft.ifft2(spec))
        _noise[key] = sat(0.5 + t / t.std() * 0.22)
    t = _noise[key]
    px, py = np.asarray(u) * N, np.asarray(v) * N
    ix, iy = np.floor(px).astype(int), np.floor(py).astype(int)
    fx, fy = px - ix, py - iy
    x0, x1, y0, y1 = ix % N, (ix + 1) % N, iy % N, (iy + 1) % N
    return (t[y0, x0] * (1 - fx) + t[y0, x1] * fx) * (1 - fy) + (t[y1, x0] * (1 - fx) + t[y1, x1] * fx) * fy


def ramp(t, *stops):
    """0〜1 を色の並びへ。色は 1 を超えてよい"""
    p = np.linspace(0, 1, len(stops))
    return np.stack([np.interp(t, p, [s[i] for s in stops]) for i in range(3)], axis=-1)


def turn(deg, cx=0.0, cy=0.0):
    """(cx, cy) を原点にし、deg の向き(0 が右、90 が上)を +s とする座標 (s, t)"""
    a = math.radians(deg)
    dx, dy = X - cx, Y - cy
    return dx * math.cos(a) - dy * math.sin(a), dx * math.sin(a) + dy * math.cos(a)


def poly(points, width=0.0):
    """多角形(width が 0)か折れ線のマスク"""
    im = Image.new("L", (N * 2, N * 2))
    d = ImageDraw.Draw(im)
    p = [((x + 1) * N, (y + 1) * N) for x, y in points]
    if width:
        w = max(1, round(width * N))
        d.line(p, fill=255, width=w, joint="curve")
    else:
        d.polygon(p, fill=255)
    return np.asarray(im.resize((N, N), Image.BOX), dtype=float) / 255


class Canvas:
    def __init__(self, deep, mid, seed):
        """地: 中心が少し明るい暗い色に、雲を重ねる"""
        n = noise(seed, X * 0.22, Y * 0.22)
        k = step(1.0, 0.0, R) * (0.35 + 1.1 * n)
        self.c = ramp(sat(k), tuple(v * 0.25 for v in deep), deep, mid)

    def add(self, mask, color, power=1.0):
        self.c += np.asarray(mask)[..., None] * np.asarray(color) * power

    def light(self, rgb):
        self.c += rgb

    def over(self, mask, rgb):
        m = np.asarray(mask)[..., None]
        self.c = self.c * (1 - m) + np.asarray(rgb) * m

    def shade(self, mask, amount):
        self.c *= 1 - np.asarray(mask)[..., None] * amount


def glow_at(cx, cy, size, sharp=2.0):
    return np.exp(-(np.hypot(X - cx, Y - cy) / size) ** sharp)


def sparks(seed, count, size, where, stretch=1.0, direction=None):
    """小さな光の粒。where(rnd) が位置を返す。direction(x, y) の向きへ伸ばす"""
    rnd = np.random.RandomState(seed)
    out = np.zeros((N, N))
    for _ in range(count):
        px, py = where(rnd)
        s = size * (0.45 + rnd.rand() * 1.0)
        a = direction(px, py) if direction else 0.0
        dx, dy = X - px, Y - py
        u, v = dx * math.cos(a) + dy * math.sin(a), -dx * math.sin(a) + dy * math.cos(a)
        out += np.exp(-((u / (s * stretch)) ** 2 + (v / s) ** 2)) * (0.5 + 0.5 * rnd.rand())
    return out


def ring_where(r0, r1):
    def f(rnd):
        a, r = rnd.rand() * math.tau, r0 + (r1 - r0) * rnd.rand()
        return math.cos(a) * r, math.sin(a) * r
    return f


def outward(x, y):
    return math.atan2(y, x)


def bolt_points(seed, a, b, rough, depth=6, calm=0.78):
    """a から b への稲妻の折れ線(中点をずらして細かくする)"""
    rnd = np.random.RandomState(seed)
    pts = [a, b]
    amp = rough
    for _ in range(depth):
        out = [pts[0]]
        for p, q in zip(pts, pts[1:]):
            nx, ny = -(q[1] - p[1]), q[0] - p[0]
            k = (rnd.rand() - 0.5) * amp
            out += [((p[0] + q[0]) / 2 + nx * k, (p[1] + q[1]) / 2 + ny * k), q]
        pts = out
        amp *= calm
    return pts


def bolt(cv, seed, a, b, width, rough=0.55, branches=0, core=(1.6, 1.55, 1.3), hue=(1.0, 0.62, 0.10), power=1.0, calm=0.78, twig=0.34):
    """稲妻 1 本。芯・縁・にじみの 3 層に、枝を足す"""
    pts = bolt_points(seed, a, b, rough, calm=calm)
    seg = len(pts) // 8
    m = np.zeros((N, N))
    for i in range(8):       # 先へ行くほど細く
        m = np.maximum(m, poly(pts[i * seg:(i + 1) * seg + 1], width * (1.0 - 0.72 * i / 8)))
    rnd = np.random.RandomState(seed + 99)
    for _ in range(branches):
        i = rnd.randint(len(pts) // 8, len(pts) * 3 // 4)
        p = pts[i]
        d = math.atan2(b[1] - a[1], b[0] - a[0]) + (1 if rnd.rand() < 0.5 else -1) * (0.45 + 0.6 * rnd.rand())
        ln = math.hypot(b[0] - a[0], b[1] - a[1]) * (0.2 + 0.28 * rnd.rand())
        q = (p[0] + math.cos(d) * ln, p[1] + math.sin(d) * ln)
        m = np.maximum(m, 0.8 * poly(bolt_points(seed + 7 * i, p, q, rough, 5), width * twig))
    cv.add(blur(m, 0.09), hue, 1.0 * power)
    cv.add(blur(m, 0.030), hue, 1.5 * power)
    cv.add(blur(m, 0.006), core, 1.2 * power)
    return pts


def crystal(cv, cx, cy, deg, front, back, half, tint=1.0):
    """氷の結晶 1 本。(cx, cy) から deg の向きへ front、反対へ back。面ごとに明るさを変える"""
    a = math.radians(deg)

    def at(u, v):
        return cx + math.cos(a) * u - math.sin(a) * v, cy - math.sin(a) * u - math.cos(a) * v
    lift = 1.0 if math.cos(a) - math.sin(a) * 0.3 > 0 else 0.92
    s, _ = turn(deg, cx, cy)
    g = sat((s + back) / (front + back))
    n = noise(5, X * 0.5 + cx, Y * 0.5 + cy, 1.3)
    shoulder = front * 0.45
    faces = (
        ([at(front, 0), at(shoulder, half), at(-back * 0.7, half * 0.7), at(-back, 0)], (0.10, 0.34, 0.85), (0.55, 0.95, 1.25)),
        ([at(front, 0), at(shoulder, -half), at(-back * 0.7, -half * 0.7), at(-back, 0)], (0.02, 0.10, 0.42), (0.10, 0.42, 0.95)),
        ([at(front, 0), at(shoulder * 1.05, half * 0.36), at(-back * 0.55, half * 0.20), at(-back * 0.7, 0), at(shoulder * 0.9, -half * 0.12)], (0.35, 0.75, 1.15), (1.25, 1.5, 1.6)),
    )
    outline = poly(faces[0][0][:4] + [faces[1][0][2], faces[1][0][1]])
    cv.shade(blur(outline, 0.03), 0.55)
    for pts, lo, hi in faces:
        cv.over(poly(pts), ramp(sat(g * 0.85 + (n - 0.5) * 0.7), lo, hi) * tint * lift)
    edge = poly([at(front, 0), at(shoulder, half), at(-back * 0.7, half * 0.7)], 0.008)
    cv.add(blur(edge, 0.004), (0.9, 1.2, 1.4), 0.7 * tint)


FIRE = ((0, 0, 0), (0.30, 0.02, 0.01), (1.0, 0.16, 0.02), (1.7, 0.60, 0.08), (2.2, 1.35, 0.40), (2.6, 2.3, 1.5))
SHADOW = ((0, 0, 0), (0.10, 0.01, 0.24), (0.36, 0.05, 0.85), (0.85, 0.26, 1.6), (1.6, 0.9, 2.1), (2.2, 1.9, 2.4))


# ---- 炎 ----------------------------------------------------------------------

def fire_ball(cv):
    """左下へ飛ぶ火の玉と、流れる尾"""
    s, t = turn(42, -0.20, 0.20)
    n = noise(11, s * 0.30 - 0.2, t * 0.55) * 0.65 + noise(12, s * 0.7, t * 1.3) * 0.35
    width = 0.42 * np.where(s < 0, np.sqrt(sat(1 - (s / 0.42) ** 2)), sat(1 - s / 1.25) ** 0.75) + 1e-3
    d = 1 - np.abs(t + (n - 0.5) * 0.55 * sat(s + 0.1)) / width
    heat = sat(d) ** 0.8 * (0.45 + 0.9 * n) * np.where(s > 0, 1 - 0.45 * s, 1)
    cv.light(ramp(sat(heat * step(-0.46, -0.30, s)), *FIRE) * 1.05)
    core = glow_at(-0.20, 0.20, 0.24)
    swirl = noise(13, X * 0.6 + n * 0.1, Y * 0.6)
    cv.light(ramp(sat(core * (0.55 + 0.7 * swirl)), *FIRE) * 0.9)
    cv.add(glow_at(-0.20, 0.20, 0.50), (0.9, 0.22, 0.03), 0.5)
    cv.add(sparks(14, 26, 0.014, lambda r: (-0.1 + r.rand() * 0.85, 0.35 - r.rand() * 1.05), 2.2, lambda x, y: math.radians(-42)), (2.2, 1.0, 0.25))


def fire_burst(cv):
    """中心で弾ける爆発"""
    n1 = noise(21, X / (R + 0.35) * 0.42, Y / (R + 0.35) * 0.42)
    n2 = noise(22, X * 0.55 + 0.3, Y * 0.55)
    edge = 0.34 + 0.62 * n1
    heat = sat(1.12 - R / edge) * (0.5 + 0.85 * n2) + glow_at(0, 0, 0.22) * 0.5
    cv.light(ramp(sat(heat), *FIRE) * 1.1)
    smoke = step(0.05, 0.4, R / edge - 0.75) * step(0.95, 0.6, R)
    cv.add(smoke * noise(23, X * 0.5, Y * 0.5) ** 2, (0.45, 0.07, 0.03), 0.8)
    rays = np.zeros((N, N))
    rnd = np.random.RandomState(24)
    for k in range(15):
        a = k / 15 * math.tau + rnd.rand() * 0.3
        r0, r1 = 0.36 + rnd.rand() * 0.1, 0.66 + rnd.rand() * 0.2
        c, q, w = math.cos(a), math.sin(a), 0.016 + 0.014 * rnd.rand()
        rays = np.maximum(rays, poly([(c * r0 - q * w, q * r0 + c * w), (c * r1, q * r1), (c * r0 + q * w, q * r0 - c * w)]))
    cv.add(blur(rays, 0.006), (2.4, 1.3, 0.35))
    cv.add(sparks(25, 30, 0.013, ring_where(0.45, 0.80), 2.4, outward), (2.4, 1.0, 0.2))


def fire_inferno(cv):
    """右上の奥から手前へ突き抜ける、炎をまとった極大の光線"""
    s, t = turn(38, 0.0, 0.0)
    half = 0.17 - 0.12 * s                       # 手前(左下)ほど太い
    n = noise(31, s * 0.30 + 0.1, t * 0.75) * 0.55 + noise(32, s * 0.7, t * 1.5) * 0.45
    d = np.abs(t) / half
    lick = sat(1.0 - (d - 0.5) / (0.35 + 3.4 * n ** 1.6))         # 外へ舌のように伸びる炎
    cv.light(ramp(sat(lick * (0.35 + 0.75 * n) * step(0.95, 0.5, s)), *FIRE) * 1.15)
    for phase in (0.0, math.pi):                 # 光線に巻き付く炎の帯。奥を通る側は暗い
        w = s * 7.5 + phase
        wide = half * 0.42
        band = np.exp(-((t - np.sin(w) * half * 1.75 - (n - 0.5) * 0.10) / wide) ** 2) * (0.30 + 0.70 * step(-0.3, 0.6, np.cos(w)))
        cv.light(ramp(sat(band * (0.35 + 0.85 * n)), *FIRE) * 0.85)
    cv.add(np.exp(-(d / 0.70) ** 3), (1.5, 0.80, 0.20), 1.0)
    cv.add(np.exp(-(d / 0.36) ** 2), (1.5, 1.45, 1.0), 1.2)
    cv.add(glow_at(0.55, -0.43, 0.17), (2.0, 1.1, 0.35), 1.0)
    cv.add(sparks(35, 46, 0.014, ring_where(0.2, 0.8), 3.0, lambda x, y: math.radians(-38)), (2.4, 1.0, 0.2))


# ---- 風 ----------------------------------------------------------------------

def crescent(cv, cx, cy, r, deg, thick, power=1.0):
    """三日月の刃。外の縁が鋭く明るく、内の縁へ向けて暗くなる。両端は尖る"""
    s, t = turn(deg, cx, cy)
    a = np.abs(np.arctan2(t, s))
    rr = np.hypot(s, t) / r
    w = thick * sat(1 - (a / 1.55) ** 2) + 1e-3
    inner = (1 - rr) / w
    body = step(0, 0.06, inner) * step(1.0, 0.90, inner)
    grain = noise(41, a * 0.12 + cx, rr * 1.9 + cy, 1.3)
    cv.shade(blur(body, 0.03), 0.6)
    cv.over(body, ramp(sat((1 - inner) * 0.85 + (grain - 0.5) * 0.55), (0.0, 0.10, 0.09), (0.02, 0.50, 0.36), (0.25, 1.30, 0.90), (1.5, 2.2, 1.9)) * power)
    rim = np.exp(-((rr - 1 + 0.012) / 0.012) ** 2) * step(1.55, 1.1, a)
    cv.add(blur(rim, 0.004), (1.2, 2.0, 1.6), 1.1 * power)
    cv.add(blur(rim, 0.05), (0.1, 0.9, 0.55), 0.8 * power)


def streaks(cv, seed, deg, count, power):
    """流れる風の筋"""
    s, t = turn(deg)
    n = noise(seed, s * 0.05, t * 0.9, 1.2)
    cv.add(step(0.62, 0.95, n) * step(0.9, 0.5, R), (0.15, 0.85, 0.6), power)


def wind_cutter(cv):
    streaks(cv, 42, 38, 0, 0.45)
    crescent(cv, -0.16, 0.12, 0.72, 38, 0.44)
    cv.add(sparks(43, 14, 0.012, lambda r: (-0.6 + r.rand() * 0.6, 0.6 - r.rand() * 0.6), 6.0, lambda x, y: math.radians(-38)), (0.6, 1.8, 1.2))


def wind_gale(cv):
    """扇に広がって飛ぶ 3 枚の刃"""
    streaks(cv, 44, 20, 0, 0.5)
    crescent(cv, -0.22, 0.30, 0.48, 40, 0.48, 0.70)
    crescent(cv, -0.24, 0.20, 0.72, 78, 0.34, 0.9)
    crescent(cv, -0.24, 0.24, 0.92, 10, 0.32, 1.1)
    cv.add(sparks(45, 30, 0.012, ring_where(0.1, 0.8), 5.0, lambda x, y: math.radians(-30)), (0.6, 1.8, 1.2))


def wind_tempest(cv):
    """画面を貫く竜巻"""
    h = sat((0.80 - Y) / 1.62)                   # 下 0、上 1
    lean = 0.10 * np.sin(h * 3.6) - 0.02
    w = 0.10 + 0.62 * h ** 1.45
    u = (X - lean) / w
    n = noise(51, u * 0.22 + h * 1.6, h * 1.5 + u * u * 0.10, 1.4)
    band = 0.5 + 0.5 * np.sin((h * 9.5 - u * 0.75 + (n - 0.5) * 2.2) * math.tau * 0.55 + u * u * 1.4)
    body = step(1.06, 0.80, np.abs(u) + (n - 0.5) * 0.35)
    form = np.sqrt(sat(1 - sat(np.abs(u)) ** 2)) * 0.6 + 0.4
    v = body * (0.18 + 0.95 * band ** 2.2) * form
    cv.shade(body, 0.45)
    cv.light(ramp(sat(v), (0, 0, 0), (0.02, 0.32, 0.26), (0.12, 0.95, 0.66), (1.0, 1.8, 1.45), (1.9, 2.3, 2.0)) * 1.1)
    cv.add(np.exp(-(u / 0.16) ** 2) * body, (0.5, 1.4, 1.0), 0.55)
    for r, k in ((0.34, 1.0), (0.55, 0.6)):      # 足元に広がる風の輪
        e = np.hypot((X + 0.02) / r, (Y - 0.60) / (r * 0.26))
        cv.add(blur(np.exp(-((e - 1) / 0.09) ** 2) * noise(52, A * 0.3, R, 1.3) * 1.6, 0.004), (0.5, 1.7, 1.2), k)
    cv.add(sparks(53, 34, 0.015, ring_where(0.25, 0.8), 2.6, lambda x, y: math.atan2(x, -y) + 0.2), (0.7, 1.9, 1.3))


# ---- 氷 ----------------------------------------------------------------------

def ice_lance(cv):
    cv.add(glow_at(0.05, -0.05, 0.50), (0.02, 0.16, 0.50), 0.5)
    s, t = turn(45)
    cv.add(np.exp(-(t / 0.16) ** 2) * step(0.3, -0.9, s) * noise(61, s * 0.08, t * 1.4, 1.2), (0.10, 0.45, 1.0), 0.8)
    crystal(cv, -0.28, -0.12, 45, 0.24, 0.24, 0.065, 0.8)
    crystal(cv, 0.18, 0.40, 45, 0.24, 0.24, 0.065, 0.8)
    crystal(cv, 0.0, 0.0, 45, 0.80, 0.62, 0.19, 1.5)
    cv.add(glow_at(0.52, -0.52, 0.10), (1.3, 1.6, 1.8), 1.0)
    cv.add(sparks(62, 18, 0.012, ring_where(0.3, 0.78)), (1.2, 1.7, 2.0))


def ice_nova(cv):
    """中心から放射に伸びる結晶"""
    cv.add(glow_at(0, 0, 0.5), (0.02, 0.18, 0.60), 0.6)
    ring = np.exp(-((R - 0.66 - 0.05 * noise(63, A / math.tau * 2, R * 0.2)) / 0.035) ** 2)
    cv.add(ring, (0.3, 0.9, 1.4), 0.8)
    rnd = np.random.RandomState(64)
    items = [(k * 30 + 15 + rnd.rand() * 8 - 4, 0.42 + rnd.rand() * 0.08, 0.055) for k in range(12)]
    items += [(k * 60 + 30, 0.70 + (k % 2) * 0.05, 0.105) for k in range(6)]
    for deg, ln, half in items:
        a = math.radians(deg)
        crystal(cv, math.cos(a) * 0.12, -math.sin(a) * 0.12, deg, ln, 0.02, half, 1.35 if half > 0.08 else 0.85)
    cv.add(glow_at(0, 0, 0.13), (1.5, 1.9, 2.1), 1.3)
    cv.add(sparks(65, 24, 0.012, ring_where(0.4, 0.8)), (1.2, 1.7, 2.0))


def ice_zero(cv):
    """巨大な雪の結晶の前に突き出す氷山"""
    cv.add(glow_at(0, -0.22, 0.55), (0.03, 0.22, 0.65), 0.7)
    flake = np.zeros((N, N))
    for k in range(6):
        a = math.radians(60 * k + 90)
        c, q = math.cos(a), -math.sin(a)
        at = lambda r, o=0.0: (c * r - q * o, -0.22 + q * r + c * o)
        flake = np.maximum(flake, poly([at(0), at(0.58)], 0.026))
        for r in (0.20, 0.33, 0.45):
            ln = 0.17 - 0.15 * abs(r - 0.28)
            for sg in (-1, 1):
                flake = np.maximum(flake, poly([at(r), at(r + ln * 0.6, sg * ln)], 0.018))
    cv.add(blur(flake, 0.030), (0.08, 0.50, 1.3), 1.2)
    cv.add(blur(flake, 0.004), (1.0, 1.6, 1.9), 1.0)
    cv.add(glow_at(0, -0.22, 0.12), (1.4, 1.8, 2.0), 1.4)
    for x, deg, ln, half, tint in ((-0.62, 118, 0.62, 0.11, 0.75), (0.62, 62, 0.62, 0.11, 0.75), (-0.42, 107, 0.86, 0.14, 1.0), (0.43, 73, 0.82, 0.14, 1.0),
                                   (0.22, 80, 0.70, 0.12, 1.25), (-0.20, 99, 0.76, 0.13, 1.25), (0.01, 90, 1.04, 0.18, 1.6)):
        crystal(cv, x, 0.86, deg, ln, 0.05, half, tint)
    mist = step(0.35, 0.85, Y + (noise(66, X * 0.35, Y * 0.35) - 0.5) * 0.7)
    cv.add(mist, (0.12, 0.40, 0.80), 0.35)
    cv.add(sparks(67, 34, 0.012, ring_where(0.15, 0.8)), (1.2, 1.7, 2.0))


# ---- 雷 ----------------------------------------------------------------------

def thunder(cv):
    cv.add(glow_at(0, 0, 0.6), (0.5, 0.26, 0.04), 0.6)
    pts = [(0.24, -0.80), (-0.24, 0.06), (0.04, 0.02), (-0.20, 0.78), (0.36, -0.14), (0.06, -0.10), (0.42, -0.74)]
    m = poly(pts)
    cv.add(blur(m, 0.12), (1.1, 0.55, 0.05), 1.1)
    k = sat(0.5 - Y * 0.45 + (noise(71, X * 0.4, Y * 0.4) - 0.5) * 0.5)
    cv.over(m, ramp(k, (1.5, 0.50, 0.02), (2.0, 1.15, 0.15), (2.5, 2.2, 1.2)))
    cv.add(blur(poly(pts[:4], 0.014), 0.004), (2.4, 2.3, 1.8), 0.9)
    bolt(cv, 72, (0.10, -0.1), (0.66, 0.40), 0.018, branches=2, power=0.6)
    bolt(cv, 73, (-0.10, 0.10), (-0.66, -0.26), 0.018, branches=2, power=0.6)


def thunder_lance(cv):
    """まっすぐな雷の槍と、巻き付く火花"""
    s, t = turn(45)
    half = 0.085 * step(0.86, 0.35, s) * step(-1.05, -0.2, s) + 1e-3
    d = np.abs(t) / half
    head = poly([(0.66, -0.66), (0.30, -0.52), (0.36, -0.36), (0.52, -0.30)])
    cv.add(np.exp(-(t / 0.22) ** 2) * step(-1.0, 0.3, s) * step(0.95, 0.6, s), (1.0, 0.50, 0.05), 0.9)
    cv.add(np.exp(-(d / 0.8) ** 2) * (half > 0.004), (2.2, 1.7, 0.6), 1.2)
    cv.add(np.exp(-(d / 0.35) ** 2) * (half > 0.004), (1.4, 1.5, 1.5), 1.2)
    cv.add(blur(head, 0.05), (1.6, 0.9, 0.1), 1.2)
    cv.over(head, np.array((2.4, 2.1, 1.2)))
    for i, (a, b) in enumerate((((-0.66, 0.42), (0.30, -0.56)), ((-0.44, 0.68), (0.58, -0.22)), ((-0.30, 0.10), (-0.10, -0.62)), ((0.12, 0.10), (0.64, 0.38)))):
        bolt(cv, 80 + i, a, b, 0.020, 0.6, branches=2, power=0.62)
    cv.add(sparks(85, 26, 0.012, ring_where(0.2, 0.78), 2.5, outward), (2.4, 1.8, 0.5))


def thunder_keraunos(cv):
    """雷雲から地を撃つ、極太の落雷"""
    cloud = step(0.05, -0.55, Y + (noise(91, X * 0.32, Y * 0.32 + 0.2) - 0.5) * 0.9)
    puff = noise(92, X * 0.5, Y * 0.5 + 0.4, 1.8)
    cv.light(cloud[..., None] * ramp(puff, (0.02, 0.02, 0.06), (0.12, 0.10, 0.30), (0.75, 0.50, 0.45)) * 0.8)
    for i, (a, b, w, p) in enumerate((((-0.26, -0.62), (-0.60, 0.50), 0.024, 0.55), ((0.30, -0.62), (0.62, 0.44), 0.024, 0.55))):
        bolt(cv, 93 + i, a, b, w, 0.5, branches=2, power=p)
    bolt(cv, 107, (0.06, -0.82), (0.0, 0.58), 0.105, 0.62, branches=7, power=1.0, calm=0.60, twig=0.16)
    cv.add(glow_at(0, 0.58, 0.18), (2.0, 1.2, 0.3), 1.1)
    for r, k in ((0.30, 1.3), (0.52, 0.8), (0.74, 0.45)):
        e = np.hypot(X / r, (Y - 0.58) / (r * 0.28))
        cv.add(np.exp(-((e - 1) / 0.07) ** 2), (2.0, 1.05, 0.18), k * 0.8)
    cv.add(sparks(102, 34, 0.014, lambda r: ((r.rand() - 0.5) * 1.2, 0.60 - r.rand() ** 2 * 0.6), 2.4, lambda x, y: math.atan2(y - 0.7, x)), (2.4, 1.8, 0.5))


# ---- 光 ----------------------------------------------------------------------

def flare(cx, cy, reach, width, deg=0.0, arms=2):
    """星の光芒"""
    out = np.zeros((N, N))
    for k in range(arms):
        s, t = turn(deg + 180 / arms * k, cx, cy)
        w = width * sat(1 - np.abs(s) / reach) ** 1.6 + 1e-4
        out += np.exp(-(t / w) ** 2) * sat(1 - np.abs(s) / reach) ** 0.7
    return out


GOLD = (1.7, 1.15, 0.42)
WHITE = (1.8, 1.75, 1.55)


def holy(cv):
    cv.add(glow_at(0, 0, 0.5), (0.7, 0.42, 0.12), 0.9)
    cv.add(np.exp(-((R - 0.50) / 0.012) ** 2), GOLD, 0.8)
    cv.add(np.exp(-((R - 0.50) / 0.05) ** 2), GOLD, 0.25)
    cv.add(flare(0, 0, 0.42, 0.05, 45), GOLD, 1.1)
    cv.add(flare(0, 0, 0.82, 0.075), WHITE, 1.3)
    cv.add(glow_at(0, 0, 0.17), WHITE, 1.3)
    cv.add(sparks(111, 18, 0.013, ring_where(0.35, 0.78)), WHITE)


def ground_ring(cv, cy, r, squash, power, seed):
    """床に寝かせた魔法陣: 二重の輪と、間の刻み"""
    e = np.hypot(X / r, (Y - cy) / (r * squash))
    a = np.arctan2((Y - cy) / squash, X)
    line = np.exp(-((e - 1) / 0.022) ** 2) + np.exp(-((e - 0.80) / 0.018) ** 2) + 0.8 * np.exp(-((e - 0.42) / 0.022) ** 2)
    tick = (np.abs(((a / math.tau * 24) % 1) - 0.5) < 0.17) * step(0.83, 0.85, e) * step(0.97, 0.95, e)
    star = np.zeros((N, N))
    for tri in (0, math.pi):
        p = [(math.cos(math.tau * k / 3 + tri + math.pi / 2) * r * 0.80, cy + math.sin(math.tau * k / 3 + tri + math.pi / 2) * r * 0.80 * squash) for k in range(4)]
        star = np.maximum(star, poly(p, 0.012))
    m = blur(line + tick * 0.7 + star * 0.8, 0.003)
    cv.add(m, GOLD, power)
    cv.add(blur(m, 0.04), GOLD, 0.7 * power)


def holy_circle(cv):
    """床の魔法陣から立ちのぼる光"""
    up = step(0.52, 0.30, np.abs(X) - 0.02) * step(-0.85, 0.35, Y) * (Y < 0.46)
    n = noise(112, X * 0.9, Y * 0.05, 1.3)
    cv.add(up * (0.25 + 1.1 * step(0.45, 0.9, n)), (1.1, 0.78, 0.30), 0.9)
    ground_ring(cv, 0.40, 0.72, 0.36, 1.2, 113)
    cv.add(np.exp(-(X / 0.09) ** 2) * step(0.45, 0.2, Y) * step(-0.95, -0.2, Y), WHITE, 0.9)
    cv.add(flare(0, -0.16, 0.60, 0.06), WHITE, 1.3)
    cv.add(glow_at(0, -0.16, 0.16), WHITE, 1.3)
    cv.add(glow_at(0, 0.40, 0.30), GOLD, 0.6)
    cv.add(sparks(114, 28, 0.013, lambda r: ((r.rand() - 0.5) * 1.1, 0.5 - r.rand() * 1.2), 1.8, lambda x, y: math.pi / 2), WHITE)


def holy_celestia(cv):
    """光の翼を広げた、後光の星"""
    n = noise(121, A / math.tau * 3.0, R * 0.02, 1.0)
    cv.add(step(0.42, 0.85, n) * step(0.95, 0.15, R), (1.2, 0.80, 0.28), 1.0)
    cv.add(glow_at(0, -0.12, 0.55), (0.6, 0.34, 0.08), 0.5)
    for sg in (-1, 1):                           # 羽根: 上ほど長く、外へ反る
        for k in range(7):
            a0 = math.radians(66 - k * 17)
            ln = 0.74 - 0.075 * k
            left, right = [], []
            for i in range(25):
                q = i / 24
                a = a0 - 0.42 * q * (1 - 0.1 * k)
                px, py = 0.08 + math.cos(a) * ln * q, 0.06 - math.sin(a) * ln * q
                w = 0.062 * math.sin(math.pi * min(1.0, q * 0.93 + 0.05)) ** 0.7
                nx, ny = math.sin(a), math.cos(a)
                left.append((sg * (px + nx * w), py + ny * w))
                right.append((sg * (px - nx * w), py - ny * w))
            f = poly(left + right[::-1])
            cv.shade(blur(f, 0.02), 0.35)
            g = sat(np.hypot(X - sg * 0.08, Y - 0.06) / ln)
            cv.over(f * 0.92, ramp(g, (0.55, 0.30, 0.08), (1.1, 0.72, 0.30), (2.0, 1.8, 1.4)))
            cv.add(blur(poly(left, 0.010), 0.003), WHITE, 0.7)
    cv.add(np.exp(-((np.hypot(X, Y + 0.12) - 0.36) / 0.014) ** 2), GOLD, 1.5)
    cv.add(flare(0, -0.12, 0.40, 0.045, 45), GOLD, 1.2)
    cv.add(flare(0, -0.12, 0.92, 0.055), WHITE, 1.2)
    cv.add(glow_at(0, -0.12, 0.11), WHITE, 1.2)
    cv.add(sparks(122, 30, 0.013, ring_where(0.3, 0.8)), WHITE)


# ---- 闇 ----------------------------------------------------------------------

def dark_orb(cv):
    """紫の縁を持つ黒い球と、まわる煙"""
    twist = A + 2.6 * np.log(R + 0.12)
    n = noise(131, np.cos(twist) * 0.22, np.sin(twist) * 0.22 + R * 0.1)
    cv.light(ramp(sat(step(0.95, 0.30, R) * step(0.36, 0.8, n) * 0.85), *SHADOW))
    cv.over(step(0.405, 0.390, R), np.array((0.01, 0.0, 0.03)))
    inner = step(0.40, 0.2, R) * noise(132, X * 0.6, Y * 0.6) ** 2
    cv.light(ramp(sat(inner * 0.55), *SHADOW))
    side = 0.55 + 0.6 * sat(0.5 - (X + Y) * 0.8)
    cv.add(np.exp(-((R - 0.40) / 0.022) ** 2) * side, (1.3, 0.75, 2.1), 1.3)
    cv.add(np.exp(-((R - 0.42) / 0.10) ** 2) * (R > 0.395) * side, (0.6, 0.12, 1.5), 1.0)
    cv.add(glow_at(-0.15, -0.17, 0.07), (1.2, 1.0, 1.6), 0.8)


def dark_flare(cv):
    """黒い芯から、渦を巻いて噴き出す紫の炎"""
    twist = A + 1.5 * R
    n1 = noise(141, np.cos(twist) * 0.26, np.sin(twist) * 0.26)
    n2 = noise(142, np.cos(twist) * R * 0.7, np.sin(twist) * R * 0.7)
    tongue = 0.5 + 0.5 * np.cos(twist * 7 + 5 * (n1 - 0.5))      # 7 本の炎の舌
    edge = 0.40 + 0.26 * n1 + 0.40 * tongue ** 1.6
    heat = sat(1.25 - R / edge) * (0.40 + 0.95 * n2)
    cv.light(ramp(sat(heat), *SHADOW) * 1.25)
    cv.over(step(0.285, 0.265, R + (n2 - 0.5) * 0.05), np.array((0.01, 0.0, 0.03)))
    cv.add(np.exp(-((R - 0.285) / 0.028) ** 2), (1.6, 1.0, 2.3), 1.2)
    cv.add(glow_at(-0.10, -0.12, 0.05), (1.0, 0.8, 1.5), 0.7)
    cv.add(sparks(143, 28, 0.014, ring_where(0.5, 0.8), 2.2, lambda x, y: math.atan2(y, x) + 0.9), (1.2, 0.6, 2.0))


def dark_hole(cv):
    """光を吸い込む黒い穴。手前と奥に回り込む円盤"""
    s, t = turn(18)
    e = np.hypot(s, t / 0.26)                    # 傾いた円盤の半径
    a = np.arctan2(t / 0.26, s)
    n = noise(151, np.cos(a - 2.2 * np.log(e + 0.05)) * 0.20 + e * 0.15, np.sin(a - 2.2 * np.log(e + 0.05)) * 0.20, 1.5)
    doppler = 0.72 + 0.45 * np.cos(a + 2.6)
    disk = step(0.36, 0.46, e) * step(0.92, 0.50, e) * (0.35 + 1.15 * n) * doppler
    disk_rgb = ramp(sat(disk), *SHADOW) * 1.35
    far = np.hypot(s, t)
    lens = np.exp(-((far - 0.345) / 0.045) ** 2) * (0.55 + 0.7 * noise(152, A / math.tau * 2, 0.3))
    swirl = noise(153, np.cos(A + 3.4 * np.log(R + 0.1)) * 0.2, np.sin(A + 3.4 * np.log(R + 0.1)) * 0.2)
    cv.light(ramp(sat(step(0.95, 0.4, R) * step(0.42, 0.9, swirl) * 0.6), *SHADOW))
    cv.light(disk_rgb * (t < 0)[..., None])      # 奥の半分
    cv.over(step(0.312, 0.300, far), np.array((0.0, 0.0, 0.0)))
    cv.add(lens, (1.4, 0.75, 2.2), 1.5)
    cv.add(np.exp(-((far - 0.308) / 0.010) ** 2), (2.0, 1.6, 2.4), 1.1)
    front = (t >= 0)[..., None] * step(0.36, 0.46, e)[..., None]
    cv.c = cv.c * (1 - front * sat(disk)[..., None] * 0.8) + disk_rgb * (t >= 0)[..., None]
    cv.add(flare(0.44, -0.10, 0.34, 0.022, 18), (1.8, 1.3, 2.4), 1.0)
    cv.add(sparks(154, 34, 0.012, ring_where(0.45, 0.8), 3.0, lambda x, y: math.atan2(x, -y)), (1.3, 0.8, 2.1))


# ---- 縁と仕上げ ---------------------------------------------------------------

def metal(level):
    """段階の縁(RGB, A)。2 は銀の輪と宝石 2 つ、3 は金の棘と宝石 3 つ"""
    rgb, alpha = np.zeros((N, N, 3)), np.zeros((N, N))
    lo, mid, hi = ((0.16, 0.18, 0.24), (0.56, 0.62, 0.74), (1.0, 1.0, 1.0)) if level == 2 else ((0.24, 0.10, 0.02), (0.86, 0.55, 0.16), (1.0, 0.95, 0.70))
    sheen = 0.5 + 0.5 * np.cos(2 * (A + 0.9))    # 左上と右下で光る金属

    def lay(mask, k):
        nonlocal rgb, alpha
        m = mask[..., None]
        rgb = rgb * (1 - m) + ramp(sat(k), lo, mid, hi) * m
        alpha = alpha * (1 - mask) + mask

    if level == 3:
        for k in range(16):                      # 棘: 4 方向を長く
            a = math.tau * k / 16 - math.pi / 2
            reach = 0.995 if k % 4 == 0 else 0.955 if k % 2 == 0 else 0.915
            half = 0.052 if k % 4 == 0 else 0.036
            c, q = math.cos(a), math.sin(a)
            tip, base = (c * reach, q * reach), (c * 0.83, q * 0.83)
            lay(poly([tip, (base[0] - q * half, base[1] + c * half), base]), np.full((N, N), 0.86))
            lay(poly([tip, (base[0] + q * half, base[1] - c * half), base]), np.full((N, N), 0.34))
    w = 0.040 if level == 2 else 0.062
    r0 = DISC - w
    lay(step(r0 - 0.012, r0 - 0.006, R) * step(DISC + 0.012, DISC + 0.006, R), np.zeros((N, N)))
    across = (R - r0) / w                        # 内 0、外 1 の丸い断面
    lay(step(r0, r0 + 0.006, R) * step(DISC, DISC - 0.006, R), 0.25 + 0.55 * np.sin(sat(across) * math.pi) * (0.45 + 0.75 * sheen) + 0.15 * sheen)

    for k in range(level):                       # 下の宝石
        a = math.pi / 2 + (k - (level - 1) / 2) * 0.27
        x, y, r = math.cos(a) * 0.80, math.sin(a) * 0.80, 0.088
        gem = lambda s: poly([(x, y - s), (x + s * 0.82, y), (x, y + s), (x - s * 0.82, y)])
        lay(gem(r + 0.034), np.zeros((N, N)))
        lay(gem(r + 0.016), 0.45 + 0.5 * (Y < y))
        gemtop = np.where(Y < y, 1.0, 0.45) * np.where(X < x, 1.0, 0.72)
        face = np.array((0.80, 0.92, 1.0) if level == 2 else (1.0, 0.80, 0.30))
        m = gem(r)[..., None]
        rgb = rgb * (1 - m) + face * gemtop[..., None] * m
    return sat(rgb), sat(alpha)


def finish(cv, level):
    c = np.maximum(cv.c, 0)
    c = c + blur(c, 0.022) * 0.30 + blur(c, 0.09) * 0.22      # にじみ
    c = c * (1 - 0.55 * step(0.55, DISC, R))[..., None]       # 縁を落として球のように締める
    c = 1 - np.exp(-c * 1.25)
    c = c ** 0.92
    alpha = step(DISC, DISC - 0.008, R)
    if level > 1:
        rgb, a = metal(level)
        m = a[..., None]
        base = c * alpha[..., None]
        out_a = a + alpha * (1 - a)
        c = (rgb * m + base * (1 - m)) / np.maximum(out_a, 1e-4)[..., None]
        alpha = out_a
    # 縮小で縁の色がにじまないよう、透明度を掛けてから縮める
    pre = np.dstack([sat(c) * alpha[..., None], alpha])
    k = N // TILE
    pre = pre.reshape(TILE, k, TILE, k, 4).mean(axis=(1, 3))
    rgb = pre[..., :3] / np.maximum(pre[..., 3:], 1e-4)
    out = np.dstack([rgb, pre[..., 3]])
    return Image.fromarray((sat(out) * 255 + 0.5).astype(np.uint8), "RGBA")


# (名前, 描く関数)。1 行が 1 段階。地の色は列(属性)ごと
ICONS = (
    (("FireBall", fire_ball), ("WindCutter", wind_cutter), ("IceLance", ice_lance), ("Thunder", thunder), ("Holy", holy), ("DarkOrb", dark_orb)),
    (("FlareBurst", fire_burst), ("GaleStorm", wind_gale), ("FrostNova", ice_nova), ("LightningLance", thunder_lance), ("HolyCircle", holy_circle), ("ShadowFlare", dark_flare)),
    (("Inferno", fire_inferno), ("Tempest", wind_tempest), ("AbsoluteZero", ice_zero), ("Keraunos", thunder_keraunos), ("Celestia", holy_celestia), ("BlackHole", dark_hole)),
)
GROUND = (
    ((0.10, 0.012, 0.012), (0.26, 0.04, 0.02)),
    ((0.005, 0.06, 0.06), (0.01, 0.17, 0.14)),
    ((0.008, 0.035, 0.11), (0.02, 0.12, 0.30)),
    ((0.022, 0.018, 0.085), (0.07, 0.055, 0.22)),
    ((0.08, 0.05, 0.03), (0.24, 0.15, 0.07)),
    ((0.03, 0.008, 0.07), (0.10, 0.02, 0.20)),
)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--only", default="", help="この名前だけ描き直す(試すとき。ほかは今の画像を使う)")
    parser.add_argument("--out", default=OUT)
    args = parser.parse_args()
    only = set(filter(None, args.only.split(",")))

    size = (TILE * len(GROUND), TILE * len(ICONS))
    atlas = Image.open(args.out).convert("RGBA") if only and os.path.exists(args.out) else Image.new("RGBA", size, (0, 0, 0, 0))
    for row, line in enumerate(ICONS):
        for column, (name, draw) in enumerate(line):
            if only and name not in only:
                continue
            cv = Canvas(*GROUND[column], 200 + row * 10 + column)
            draw(cv)
            atlas.paste(finish(cv, row + 1), (TILE * column, TILE * row))
            print("drew", name)
    atlas.save(args.out, optimize=False)
    print("wrote", args.out)


if __name__ == "__main__":
    main()
