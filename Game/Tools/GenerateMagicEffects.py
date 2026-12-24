#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
魔法のエフェクト(.particle)を生成する(Game/Docs/07_魔法エフェクト設計.md §4)。

  python Game/Tools/GenerateMagicEffects.py          # Game/Assets/MagicDungeon/Effects/ へ書き出す
  python Game/Tools/GenerateMagicEffects.py --check  # 生成物が最新か・Magic.json の fx.file が存在するか・lifetime が足りるかを確かめる

入力: Magic.json(射程・角度・半径など)・Enemy.json(敵の大きさ・攻撃の射程・予備動作)・Growth.json(物理攻撃の範囲)と Attribute.json(属性色)。
出力: <魔法ID>_<Cast|Body|Hit|Area>.particle(UTF-8・BOM なし・LF。フォーマットは Engine/設計書/particleフォーマット仕様v1.md)。
決定的に作る(乱数なし・キーの順序固定)ので、再実行しても差分は出ない。
魔法ごとの作り方(レシピ)は RECIPES に書く。範囲は Magic.json から取り、色は Attribute.json の colors から取る。
"""
import argparse
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
GAME = os.path.dirname(HERE)
DATA = os.path.join(GAME, "Assets", "MagicDungeon", "Data")
OUT = os.path.join(GAME, "Assets", "MagicDungeon", "Effects")


# ---- .particle の部品 -------------------------------------------------------

def num(v):
    """JSON に出す数値(4 桁に丸めて、差分が揺れないようにする)"""
    return round(float(v), 4)


def const(v):
    return {"mode": "Constant", "constant": num(v)}


def between(lo, hi):
    return {"mode": "TwoConstants", "min": num(lo), "max": num(hi)}


def curve(points):
    """points: [(time, value), ...]。接線は区間の傾きで決める(なめらかな折れ線)"""
    keys = []
    for i, (t, v) in enumerate(points):
        prev = points[max(i - 1, 0)]
        nxt = points[min(i + 1, len(points) - 1)]
        slope = 0.0 if nxt[0] == prev[0] else (nxt[1] - prev[1]) / (nxt[0] - prev[0])
        keys.append({"time": num(t), "value": num(v), "inTangent": num(slope), "outTangent": num(slope)})
    return {"mode": "Curve", "multiplier": 1.0, "curve": {"keys": keys}}


def rgba(c, a=1.0):
    return [num(c[0]), num(c[1]), num(c[2]), num(a)]


def color_value(c, a=1.0):
    return {"mode": "Constant", "color": rgba(c, a)}


def gradient(colors, alphas):
    """colors: [(time, (r,g,b)), ...]、alphas: [(time, a), ...]"""
    return {
        "colorKeys": [{"time": num(t), "color": [num(c[0]), num(c[1]), num(c[2])]} for t, c in colors],
        "alphaKeys": [{"time": num(t), "alpha": num(a)} for t, a in alphas],
    }


def glow(c, k):
    """色を白へ k(0〜1)だけ寄せる(Additive では暗い色は見えないので明るくする)"""
    return tuple(x + (1.0 - x) * k for x in c)


def emitter(name, **kw):
    """エミッタ 1 本。kw で上書きする(キーの順序は固定)"""
    e = {
        "name": name,
        "duration": 1.0,
        "looping": True,
        "maxParticles": 32,
        "simulationSpace": "Local",
        "initial": {"lifetime": const(0.5), "speed": const(0), "size": const(0.5), "color": color_value((1, 1, 1))},
        "emission": {"enabled": True, "rateOverTime": const(10), "bursts": []},
        "shape": {"enabled": True, "type": "Sphere", "radius": 0.1, "radiusThickness": 1.0},
        "renderer": {"type": "Billboard", "texture": "", "blendMode": "Additive", "sortMode": "None"},
    }
    for k, v in kw.items():
        if isinstance(v, dict) and isinstance(e.get(k), dict):
            e[k].update(v)
        else:
            e[k] = v
    return e


def particle(name, emitters):
    return {"version": 1, "name": name, "emitters": emitters}


# ---- 魔法ごとのレシピ -------------------------------------------------------
# recipe(magic, color) → .particle の dict。magic は Magic.json の 1 要素、color は属性色 (r, g, b)。

def fireball_body(magic, color):
    radius = magic["radius"]
    # 炎は属性色(赤)そのままでは暗いので、黄〜橙の明るい色を重ねる。属性色は尾の消えぎわの色に使う
    hot = (1.0, 0.4, 0.06)        # 核(白く飛ばないよう、赤みのある橙で半透明にする)
    flame = (1.0, 0.45, 0.1)
    return particle("FireBall_Body", [
        # 核: 弾に付いて動く光の玉(Local)。大きさは当たり半径の 2.5 倍
        emitter("core", maxParticles=4,
                initial={"lifetime": const(0.2), "speed": const(0), "size": const(radius * 2.2), "color": color_value(hot, 0.55)},
                emission={"rateOverTime": const(20)},
                shape={"enabled": False}),
        # 外側の赤い熱の輪郭(核より大きく薄い)
        emitter("halo", maxParticles=4,
                initial={"lifetime": const(0.2), "speed": const(0), "size": const(radius * 4.0), "color": color_value((1.0, 0.18, 0.03), 0.3)},
                emission={"rateOverTime": const(20)},
                shape={"enabled": False}),
        # 炎の尾: 放出後は弾に付いて来ない(World)。黄 → 赤へ変わりながら小さくなって消える
        emitter("trail", simulationSpace="World", maxParticles=96,
                gravityModifier=const(-0.15),
                initial={"lifetime": const(0.5), "speed": between(0.1, 0.7), "size": const(radius * 1.8), "color": color_value((1, 1, 1))},
                emission={"rateOverTime": const(120)},
                shape={"type": "Sphere", "radius": radius * 0.6},
                colorOverLifetime={"enabled": True,
                                   "gradient": gradient([(0.0, (1.0, 0.9, 0.45)), (0.4, flame), (1.0, color)],
                                                        [(0.0, 1.0), (1.0, 0.0)])},
                sizeOverLifetime={"enabled": True, "size": curve([(0.0, 1.0), (1.0, 0.0)])}),
        # 火の粉: 小さな粒が少し上へ散る
        emitter("sparks", simulationSpace="World", maxParticles=160,
                gravityModifier=const(-0.3),
                initial={"lifetime": between(0.3, 0.8), "speed": between(1.0, 4.0), "size": const(radius * 0.5),
                         "color": color_value((1.0, 0.8, 0.3))},
                emission={"rateOverTime": const(140)},
                shape={"type": "Sphere", "radius": radius * 0.8},
                colorOverLifetime={"enabled": True,
                                   "gradient": gradient([(0.0, (1, 1, 1)), (1.0, (1, 1, 1))], [(0.0, 1.0), (1.0, 0.0)])}),
    ])


def burst(name, count, lifetime, speed, size, color, shape, space="World", gravity=0.0, rotation=None,
          fade=True, blend="Additive", renderer=None, grad=None, local_pos=None, delay=0.0, times=(0.0,), duration=0.1):
    """times の各時刻に count 個を一度に出す短いエミッタ(cast・hit・area に使う)。delay は出始めまでの遅れ"""
    e = emitter(name, duration=duration, looping=False, maxParticles=count * len(times), simulationSpace=space,
                gravityModifier=const(gravity),
                initial={"lifetime": lifetime, "speed": speed, "size": size, "color": color_value(color)},
                emission={"enabled": True, "rateOverTime": const(0),
                          "bursts": [{"time": num(t), "count": const(count), "cycles": 1, "interval": 0.01, "probability": 1.0} for t in times]},
                shape=shape,
                renderer={"type": "Billboard", "texture": "", "blendMode": blend, "sortMode": "None"})
    if rotation is not None:
        e["localRotationEuler"] = [num(v) for v in rotation]
    if local_pos is not None:
        e["localPosition"] = [num(v) for v in local_pos]
    if delay:
        e["startDelay"] = num(delay)
    if renderer:
        e["renderer"].update(renderer)
    if fade:
        e["colorOverLifetime"] = {"enabled": True, "gradient": grad or gradient([(0.0, (1, 1, 1)), (1.0, (1, 1, 1))], [(0.0, 1.0), (1.0, 0.0)])}
        e["sizeOverLifetime"] = {"enabled": True, "size": curve([(0.0, 1.0), (1.0, 0.3)])}
    return e


def flash(name, size, lifetime, color, blend="Additive"):
    """一瞬だけ出る大きな光の玉(Local。弾や手元で光る)"""
    e = burst(name, 1, const(lifetime), const(0), const(size), color, {"enabled": False}, space="Local", fade=False, blend=blend)
    e["colorOverLifetime"] = {"enabled": True, "gradient": gradient([(0.0, (1, 1, 1)), (1.0, (1, 1, 1))], [(0.0, 1.0), (1.0, 0.0)])}
    e["sizeOverLifetime"] = {"enabled": True, "size": curve([(0.0, 0.6), (1.0, 1.4)])}
    return e


def fireball_cast(magic, color):
    return particle("FireBall_Cast", [
        burst("embers", 24, between(0.2, 0.4), between(1.5, 4.0), const(0.2), (1.0, 0.65, 0.2), {"type": "Sphere", "radius": 0.08}, gravity=-0.2),
        flash("glow", 0.7, 0.2, (1.0, 0.6, 0.15)),
    ])


def fireball_hit(magic, color):
    r = magic["radius"]
    return particle("FireBall_Hit", [
        flash("flash", r * 7.0, 0.2, (1.0, 0.6, 0.2)),
        burst("sparks", 90, between(0.5, 0.68), between(4.0, 11.0), const(0.2), (1.0, 0.7, 0.25), {"type": "Sphere", "radius": 0.1}, gravity=0.5,
              grad=gradient([(0.0, (1.0, 0.9, 0.5)), (1.0, color)], [(0.0, 1.0), (1.0, 0.0)])),
        burst("ring", 48, const(0.4), const(r * 20.0), const(0.2), (1.0, 0.55, 0.15), {"type": "Circle", "radius": 0.1, "radiusThickness": 0.0}),
        burst("smoke", 14, between(0.4, 0.6), between(0.5, 1.6), const(r * 2.4), (0.9, 0.35, 0.1), {"type": "Sphere", "radius": 0.15}, gravity=-0.3,
              grad=gradient([(0.0, (1.0, 0.6, 0.2)), (1.0, color)], [(0.0, 0.8), (1.0, 0.0)])),
    ])


def icelance_body(magic, color):
    r = magic["radius"]
    ice = glow(color, 0.4)
    return particle("IceLance_Body", [
        # 進む向きへ伸びる筋(World。進む向きの小さな初速で、Stretched が向きに沿って伸びる)
        emitter("streak", simulationSpace="World", maxParticles=80, localRotationEuler=[90, 0, 0],
                initial={"lifetime": const(0.22), "speed": const(2.0), "size": const(r * 2.2), "color": color_value(glow(color, 0.75))},
                emission={"rateOverTime": const(160)},
                shape={"type": "Cone", "angle": 0.5, "radius": 0.01},
                renderer={"type": "StretchedBillboard", "lengthScale": 3.0, "speedScale": 0.1},
                colorOverLifetime={"enabled": True, "gradient": gradient([(0.0, (1, 1, 1)), (1.0, ice)], [(0.0, 1.0), (1.0, 0.0)])},
                sizeOverLifetime={"enabled": True, "size": curve([(0.0, 1.0), (1.0, 0.2)])}),
        # 先端の光
        emitter("tip", maxParticles=4,
                initial={"lifetime": const(0.2), "speed": const(0), "size": const(r * 3.2), "color": color_value(glow(color, 0.8))},
                emission={"rateOverTime": const(20)}, shape={"enabled": False}),
        # 氷のかけら(ゆっくり消える)
        emitter("shards", simulationSpace="World", maxParticles=140,
                initial={"lifetime": between(0.4, 0.8), "speed": between(0.5, 1.8), "size": const(r * 0.6), "color": color_value((0.85, 0.97, 1.0))},
                emission={"rateOverTime": const(160)}, shape={"type": "Sphere", "radius": r * 1.0},
                colorOverLifetime={"enabled": True, "gradient": gradient([(0.0, (1, 1, 1)), (1.0, (1, 1, 1))], [(0.0, 1.0), (1.0, 0.0)])}),
    ])


def icelance_cast(magic, color):
    return particle("IceLance_Cast", [
        burst("flakes", 16, between(0.15, 0.3), between(3.0, 7.0), const(0.16), glow(color, 0.7), {"type": "Cone", "angle": 12, "radius": 0.03},
              rotation=[90, 0, 0]),
        flash("glow", 0.6, 0.2, glow(color, 0.6)),
    ])


def icelance_hit(magic, color):
    r = magic["radius"]
    return particle("IceLance_Hit", [
        flash("flash", r * 8.0, 0.2, glow(color, 0.7)),
        burst("frost", 40, const(0.4), const(r * 26.0), const(0.18), glow(color, 0.6), {"type": "Circle", "radius": 0.1, "radiusThickness": 0.0}),
        burst("shards", 60, between(0.5, 0.68), between(4.0, 10.0), const(0.16), (0.85, 0.97, 1.0), {"type": "Sphere", "radius": 0.08}, gravity=1.2),
    ])


def darkorb_body(magic, color):
    r = magic["radius"]
    return particle("DarkOrb_Body", [
        # 核: 暗い紫の玉(Alpha)。明るい背景でも見える
        emitter("core", maxParticles=4,
                initial={"lifetime": const(0.2), "speed": const(0), "size": const(r * 2.4), "color": color_value((0.05, 0.0, 0.1), 1.0)},
                emission={"rateOverTime": const(20)}, shape={"enabled": False},
                renderer={"type": "Billboard", "texture": "", "blendMode": "Alpha", "sortMode": "None"}),
        # 縁の紫の光(Additive)
        emitter("rim", maxParticles=4,
                initial={"lifetime": const(0.2), "speed": const(0), "size": const(r * 4.6), "color": color_value(glow(color, 0.1), 0.35)},
                emission={"rateOverTime": const(20)}, shape={"enabled": False}),
        # まわりに漂う粒
        emitter("motes", simulationSpace="World", maxParticles=180,
                initial={"lifetime": between(0.4, 0.8), "speed": between(0.5, 1.8), "size": const(r * 0.45), "color": color_value(glow(color, 0.6))},
                emission={"rateOverTime": const(220)}, shape={"type": "Sphere", "radius": r * 2.2, "radiusThickness": 0.2},
                colorOverLifetime={"enabled": True, "gradient": gradient([(0.0, (1, 1, 1)), (1.0, (1, 1, 1))], [(0.0, 1.0), (1.0, 0.0)])}),
    ])


def darkorb_cast(magic, color):
    return particle("DarkOrb_Cast", [
        burst("motes", 20, between(0.25, 0.4), between(0.8, 2.5), const(0.18), glow(color, 0.6), {"type": "Sphere", "radius": 0.15}),
        flash("glow", 0.8, 0.25, color),
    ])


def darkorb_hit(magic, color):
    r = magic["radius"]
    return particle("DarkOrb_Hit", [
        burst("ring", 70, between(0.45, 0.6), between(5.0, 6.5), const(0.26), glow(color, 0.5), {"type": "Circle", "radius": 0.1, "radiusThickness": 0.0}),
        flash("pulse", r * 8.0, 0.35, color),
        burst("dust", 50, between(0.5, 0.68), between(1.5, 5.0), const(0.18), glow(color, 0.5), {"type": "Sphere", "radius": 0.1}),
    ])


FAN_HEIGHT = 0.9   # 扇の高さ(area の足元の位置からの高さ。胸のあたり)
VIS_RANGE = 1.15   # 演出が届く距離の倍率(判定の range に対して。設計書の許容差 +20% の内側)


def polyline(prefix, pts, seg_time, count, size, color, renderer, grad=None, times=(0.0,), delay0=0.0, step=0.0, spread=2.0, y=FAN_HEIGHT):
    """水平面の折れ線(pts = [(x, z), ...])をなぞる光の筋。区間ごとに細い円錐を出して、区間の長さを seg_time で進ませる。
    step > 0 なら区間ごとに出始めを step 秒ずつ遅らせる(先端へ走って行く)。落雷や風の筋に使う"""
    out = []
    for i in range(len(pts) - 1):
        (x0, z0), (x1, z1) = pts[i], pts[i + 1]
        dx, dz = x1 - x0, z1 - z0
        length = math.hypot(dx, dz)
        yaw = math.degrees(math.atan2(dx, dz))
        out.append(burst("%s%d" % (prefix, i), count, const(seg_time), const(length / seg_time), size, color,
                         {"type": "Cone", "angle": spread, "radius": 0.02}, rotation=[90, yaw, 0],
                         local_pos=[x0, y, z0], times=times, grad=grad, renderer=renderer,
                         delay=delay0 + step * i, duration=max(times) + 0.1))
    return out


def fan_rays(prefix, magic, rays, ray_angle, lifetime_s, count, size, color, times, grad=None, renderer=None, delay=0.0):
    """扇(Cone の判定)を埋める、光線のエミッタの列。全幅 magic["angle"] を rays 本で分ける。
    Cone の形は 3D の円錐で上下にも開くので、細い円錐(ray_angle)を水平に並べて、平らな扇にする。
    粒の速さ = range / 寿命 で、粒は扇の端(range)で消える。"""
    half = magic["angle"] / 2.0
    speed = magic["range"] / lifetime_s
    out = []
    for i in range(rays):
        off = -half + (magic["angle"] * i / (rays - 1) if rays > 1 else half)
        out.append(burst("%s%d" % (prefix, i), count, const(lifetime_s), const(speed), size, color,
                         {"type": "Cone", "angle": ray_angle, "radius": 0.02}, rotation=[90, off, 0],
                         local_pos=[0, FAN_HEIGHT, 0], times=times, grad=grad, renderer=renderer, delay=delay,
                         duration=max(times) + 0.1))
    return out


def lcg(seed):
    """決定的な疑似乱数(0〜1)。乱数のずれで生成物が変わらないよう、種から自前で作る"""
    x = seed & 0x7FFFFFFF
    while True:
        x = (x * 1103515245 + 12345) & 0x7FFFFFFF
        yield x / 0x7FFFFFFF


def windcutter_cast(magic, color):
    return particle("WindCutter_Cast", [
        burst("flakes", 24, between(0.2, 0.35), between(3.0, 7.0), const(0.18), (0.85, 1.0, 0.9), {"type": "Cone", "angle": 25, "radius": 0.03},
              rotation=[90, 0, 0]),
        burst("swirl", 16, between(0.25, 0.4), between(0.6, 1.6), const(0.14), (0.7, 1.0, 0.8), {"type": "Sphere", "radius": 0.2}, gravity=-0.2),
        flash("glow", 0.9, 0.25, (0.7, 1.0, 0.8)),
    ])


def windcutter_area(magic, color):
    r = magic["range"] * VIS_RANGE
    half = magic["angle"] / 2.0
    streak = {"type": "StretchedBillboard", "lengthScale": 3.5, "speedScale": 0.03}
    grad = gradient([(0.0, (1, 1, 1)), (1.0, color)], [(0.0, 1.0), (1.0, 0.0)])
    out = []
    # 扇を渦巻く風の筋: 外へ走る S 字の曲線を 7 本。先端へ向かって順に光る。
    # 筋の中心線を振れ幅ぶん内側に並べ、振れても扇の開き(angle)の外へ出ないようにする(07 E2 の範囲の確認)
    wiggle = min(10.0, half * 0.5)
    for i in range(7):
        t = i / 6.0
        base = math.radians(-(half - wiggle) + 2.0 * (half - wiggle) * t)
        pts = []
        for k in range(9):
            u = k / 8.0
            ang = base + math.sin(u * math.pi * 2.0 + i) * math.radians(wiggle)
            d = 0.3 + (r - 0.3) * u
            pts.append((d * math.sin(ang), d * math.cos(ang)))
        out += polyline("wind%d_" % i, pts, 0.09, 5, const(0.26), (0.8, 1.0, 0.85), streak, grad=grad, times=(0.0, 0.1),
                        delay0=0.02 * i, step=0.045, spread=3.0)
    # 扇の奥行き全体に散る砂ぼこり・葉(速さをばらけさせて、手前から奥まで満たす)
    for j, (frac, n) in enumerate(((0.45, 28), (0.7, 28), (1.0, 28))):
        out.append(burst("dust%d" % j, n, const(0.7), const(r * frac / 0.7), const(0.3), (0.75, 0.95, 0.75),
                         {"type": "Cone", "angle": half * 0.9, "radius": 0.05}, rotation=[90, 0, 0],
                         local_pos=[0, FAN_HEIGHT, 0], delay=0.05 * j, gravity=-0.15,
                         grad=gradient([(0.0, (1, 1, 1)), (1.0, color)], [(0.0, 0.0), (0.15, 0.9), (1.0, 0.0)])))
    out.append(burst("leaves", 40, between(0.55, 0.7), const(r * 0.9 / 0.7), const(0.2), (0.55, 1.0, 0.55),
                     {"type": "Cone", "angle": half * 0.8, "radius": 0.05}, rotation=[90, 0, 0], local_pos=[0, FAN_HEIGHT, 0],
                     delay=0.1, gravity=0.1))
    return particle("WindCutter_Area", out)


def thunder_cast(magic, color):
    out = [flash("flash", 1.6, 0.2, (1.0, 0.95, 0.5)),
           burst("sparks", 30, between(0.1, 0.3), between(2.5, 7.0), const(0.12), (1.0, 0.95, 0.6), {"type": "Sphere", "radius": 0.05})]
    # 手元で弾ける小さな稲妻(放射状の折れ線)
    rnd = lcg(11)
    stretched = {"type": "StretchedBillboard", "lengthScale": 3.0, "speedScale": 0.02}
    for i in range(4):
        base = math.radians(-60 + 40 * i)
        pts = [(0.0, 0.0)]
        for k in range(1, 4):
            ang = base + (next(rnd) - 0.5) * 1.2
            pts.append((k * 0.35 * math.sin(ang), k * 0.35 * math.cos(ang)))
        out += polyline("arc%d_" % i, pts, 0.05, 4, const(0.14), (1.0, 0.95, 0.5), stretched, times=(0.0, 0.06), step=0.03, spread=2.0)
    return particle("Thunder_Cast", out)


def thunder_area(magic, color):
    r = magic["range"] * VIS_RANGE
    half = magic["angle"] / 2.0
    bolt = {"type": "StretchedBillboard", "lengthScale": 5.0, "speedScale": 0.02}
    grad = gradient([(0.0, (1, 1, 1)), (1.0, color)], [(0.0, 1.0), (1.0, 0.0)])
    rnd = lcg(7)
    out = []
    # 稲妻: 扇の奥へ向かうギザギザの折れ線を 5 本(中心を太く)。0.04 秒ごとに 4 回ちらつく
    for i, frac in enumerate((-0.8, -0.4, 0.0, 0.4, 0.8)):
        ang = math.radians(half * frac)
        n = 8
        pts = [(0.0, 0.0)]
        for k in range(1, n + 1):
            d = r * k / n
            jit = (next(rnd) - 0.5) * 0.9 * (1.0 if k < n else 0.4)
            pts.append((d * math.sin(ang) + jit * math.cos(ang), d * math.cos(ang) - jit * math.sin(ang)))
        size = 0.34 if frac == 0.0 else 0.24
        out += polyline("bolt%d_" % i, pts, 0.04, 6 if frac == 0.0 else 4, const(size), (1.0, 0.95, 0.5), bolt, grad=grad,
                        times=(0.0, 0.05, 0.1, 0.15), step=0.02, spread=2.5)
    # 先端と中ほどの閃光(落雷の光)
    for j, (dist, size, delay) in enumerate(((1.0, 2.6, 0.14), (0.55, 1.8, 0.1))):
        tip = burst("flash%d" % j, 1, const(0.25), const(0), const(size), (1.0, 0.95, 0.55), {"enabled": False}, space="Local",
                    local_pos=[0, FAN_HEIGHT, r * dist], delay=delay, fade=False)
        tip["colorOverLifetime"] = {"enabled": True, "gradient": gradient([(0.0, (1, 1, 1)), (1.0, (1, 1, 1))], [(0.0, 1.0), (1.0, 0.0)])}
        out.append(tip)
    # 落雷の火花が飛び散って舞う
    out.append(burst("scatter", 60, between(0.3, 0.6), between(1.5, 5.0), const(0.16), (1.0, 0.95, 0.5), {"type": "Sphere", "radius": 0.15},
                     local_pos=[0, FAN_HEIGHT, r * 0.85], delay=0.14, space="World", gravity=0.6))
    out.append(burst("static", 40, between(0.4, 0.7), between(0.5, 2.0), const(0.12), (0.8, 0.9, 1.0), {"type": "Cone", "angle": half, "radius": 0.1},
                     rotation=[90, 0, 0], local_pos=[0, FAN_HEIGHT, 0], delay=0.05, gravity=-0.1))
    return particle("Thunder_Area", out)


def holy_cast(magic, color):
    return particle("Holy_Cast", [
        burst("motes", 40, between(0.25, 0.4), between(0.5, 2.2), const(0.18), (1.0, 0.95, 0.75), {"type": "Sphere", "radius": 0.15}, gravity=-0.5),
        burst("ring", 24, const(0.3), const(4.0), const(0.16), (1.0, 0.95, 0.7), {"type": "Circle", "radius": 0.1, "radiusThickness": 0.0}),
        flash("glow", 1.2, 0.3, (1.0, 0.95, 0.75)),
    ])


def holy_area(magic, color):
    r = magic["range"] * VIS_RANGE
    gold = (1.0, 0.93, 0.7)
    white = (1.0, 1.0, 0.92)
    return particle("Holy_Area", [
        # 床と平行に広がる粒の輪(Circle は XZ 面に出る)。3 本が少しずつ遅れて range へ届く
        burst("ring", 128, const(0.5), const(r / 0.5), const(0.26), gold, {"type": "Circle", "radius": 0.15, "radiusThickness": 0.0},
              local_pos=[0, 0.3, 0], duration=0.1),
        burst("ring2", 96, const(0.5), const(r / 0.5 * 0.75), const(0.22), white, {"type": "Circle", "radius": 0.15, "radiusThickness": 0.0},
              local_pos=[0, 0.25, 0], delay=0.12),
        burst("ring3", 64, const(0.5), const(r / 0.5 * 0.5), const(0.2), gold, {"type": "Circle", "radius": 0.15, "radiusThickness": 0.0},
              local_pos=[0, 0.2, 0], delay=0.24),
        # 円の中から白金の粒が昇って舞う(3 回に分けて出す)
        burst("rise", 90, between(0.45, 0.65), const(0), const(0.18), gold, {"type": "Circle", "radius": r * 0.9, "radiusThickness": 1.0},
              local_pos=[0, 0.1, 0], delay=0.1, gravity=-0.9, times=(0.0, 0.12, 0.24),
              grad=gradient([(0.0, (1, 1, 1)), (1.0, gold)], [(0.0, 0.0), (0.2, 1.0), (1.0, 0.0)])),
        # 中心から立つ光の柱(細長い粒が速く昇る)
        burst("pillar", 60, between(0.4, 0.7), const(0), const(0.3), white, {"type": "Circle", "radius": 0.5, "radiusThickness": 1.0},
              local_pos=[0, 0.1, 0], delay=0.05, gravity=-4.0,
              renderer={"type": "StretchedBillboard", "lengthScale": 3.0, "speedScale": 0.05}),
        # 外周に舞う細かい光
        burst("sparkle", 70, between(0.45, 0.65), between(0.0, 0.6), const(0.1), white, {"type": "Circle", "radius": r, "radiusThickness": 0.3},
              local_pos=[0, 0.3, 0], delay=0.15, gravity=-0.4, times=(0.0, 0.1)),
        flash("flash", r * 1.4, 0.35, (1.0, 0.95, 0.8)),
    ])


# ---- 敵のレシピ(設計書 08) -------------------------------------------------
# recipe(enemy, color, attribute_name) → .particle の dict。enemy は Enemy.json の 1 要素。

def enemy_spark_color(color, attribute):
    """火花の色。Light は属性色が白に近く、白い光と区別できないので金色にする"""
    return (1.0, 0.85, 0.4) if attribute == "Light" else glow(color, 0.3)


def enemy_hit(enemy, color, attribute):
    s = enemy["scale"]
    spark = enemy_spark_color(color, attribute)
    return particle("%s_Hit" % enemy["id"], [
        flash("flash", s * 1.6, 0.12, glow(color, 0.6)),
        burst("sparks", 28, between(0.2, 0.4), between(2.5, 6.0), const(0.14), spark, {"type": "Sphere", "radius": s * 0.4}, gravity=0.6),
        burst("ring", 14, const(0.2), const(s * 5.0), const(0.12), spark, {"type": "Circle", "radius": 0.1, "radiusThickness": 0.0}),
    ])


def enemy_guard(enemy, color, attribute):
    s = enemy["scale"]
    steel = (0.55, 0.7, 1.0)   # 青みの強い鋼色(属性 None の灰 0.6 と区別できる)
    return particle("%s_Guard" % enemy["id"], [
        # 盾に弾かれたような大きな閃光と、広がる輪、跳ね返る火花
        flash("flash", s * 2.4, 0.2, steel),
        burst("ring", 28, const(0.3), const(s * 8.0), const(0.2), (0.8, 0.9, 1.0), {"type": "Circle", "radius": 0.1, "radiusThickness": 0.0}),
        burst("sparks", 26, between(0.2, 0.4), between(2.5, 6.0), const(0.16), steel, {"type": "Sphere", "radius": s * 0.5}, gravity=0.4),
    ])


def enemy_defeat(enemy, color, attribute):
    s = enemy["scale"]
    spark = enemy_spark_color(color, attribute)
    return particle("%s_Defeat" % enemy["id"], [
        flash("flash", s * 3.5, 0.2, glow(color, 0.6)),
        burst("burst", 60, between(0.3, 0.6), between(3.0, 8.0), const(0.18), spark, {"type": "Sphere", "radius": s * 0.4}, gravity=0.8),
        burst("ring", 36, const(0.4), const(s * 10.0), const(0.16), spark, {"type": "Circle", "radius": 0.1, "radiusThickness": 0.0}),
        # 体が崩れる煙(属性色の柔らかい大粒。ゆっくり上へ)
        burst("puff", 14, between(0.4, 0.65), between(0.5, 1.5), const(s * 0.9), color, {"type": "Sphere", "radius": s * 0.3}, gravity=-0.3,
              grad=gradient([(0.0, glow(color, 0.4)), (1.0, color)], [(0.0, 0.8), (1.0, 0.0)])),
        # 昇って消える光の粒
        burst("motes", 24, between(0.5, 0.65), between(0.2, 0.8), const(0.1), spark, {"type": "Sphere", "radius": s * 0.5}, gravity=-1.0),
    ])


PLAYER_RADIUS = 0.4   # render_all が Growth.json の radius で上書きする


def enemy_attacks(enemy):
    """敵の攻撃の一覧(09 §16.3.1)。attacks の無い敵は、敵の項目から 1 つ作る(ゲームの EnemyTable と同じ)"""
    if "attacks" in enemy:
        return enemy["attacks"]
    fx = {k: v for k, v in enemy.get("fx", {}).items() if k in ("windup", "attack")}
    return [{"id": "Attack", "shape": "Circle", "range": enemy.get("attackRange", 1.0), "windup": enemy.get("windup", 0.5), "fx": fx}]


def fx_stem(fx):
    """fx の file から、フォルダと拡張子を除いた名前"""
    return os.path.splitext(os.path.basename(fx["file"]))[0]


def attack_reach(attack):
    """敵の攻撃が実際に届く距離(攻撃の半径 range と、プレイヤーの円 radius が重なる距離)"""
    return attack["range"] + PLAYER_RADIUS


def enemy_windup(enemy, attack, color, attribute):
    r = attack_reach(attack)
    w = attack["windup"]
    ember = (1.0, 0.42, 0.18)
    fade = gradient([(0.0, (1, 1, 1)), (1.0, (1.0, 0.45, 0.3))], [(0.0, 0.0), (0.2, 0.9), (1.0, 0.0)])
    streak = {"type": "StretchedBillboard", "lengthScale": 2.2, "speedScale": 0.05}
    return particle(fx_stem(attack["fx"]["windup"]), [
        # 縁から立ち上る細かい火の粉。範囲そのものは床の予測(TelegraphSystem)が見せるので、控えめにする
        burst("edge", 22, between(w * 0.55, w), const(0), between(0.025, 0.05), ember, {"type": "Circle", "radius": r, "radiusThickness": 0.0},
              gravity=-0.16, grad=fade),
        # 縁から中心へ吸い込まれる細い筋(溜め)
        burst("charge", 18, const(w), const(-r / w), between(0.025, 0.04), glow(color, 0.5), {"type": "Circle", "radius": r, "radiusThickness": 0.0},
              renderer=streak, grad=fade),
    ])


def ice_golem_attack(enemy, attack, color, attribute):
    """アイスゴーレムの叩き付け(09 §15)。氷のかけらが跳ね、白い冷気が床を這って広がる。
    床で切れて四角く見えるので、大きな光の玉は使わない"""
    r = attack_reach(attack)
    fist = 0.9      # こぶしの着く所までの距離 [m](make_ice_golem.py)
    frost = (0.75, 0.93, 1.0)
    streak = {"type": "StretchedBillboard", "lengthScale": 2.4, "speedScale": 0.03}
    return particle("%s_Attack" % enemy["id"], [
        burst("ring", 72, const(0.28), const(r / 0.28), const(0.20), glow(color, 0.45), {"type": "Circle", "radius": 0.1, "radiusThickness": 0.0}),
        burst("shards", 34, between(0.35, 0.7), between(2.0, 5.5), between(0.04, 0.09), frost,
              {"type": "Sphere", "radius": fist, "radiusThickness": 0.3}, gravity=1.6, renderer=streak),
        burst("mist", 26, between(0.45, 0.75), between(0.6, 1.5), between(0.35, 0.6), frost,
              {"type": "Circle", "radius": fist, "radiusThickness": 0.4}, local_pos=(0.0, 0.18, 0.0), gravity=-0.05,
              grad=gradient([(0.0, (1, 1, 1)), (1.0, (0.6, 0.8, 1.0))], [(0.0, 0.0), (0.12, 0.22), (1.0, 0.0)])),
    ])


def enemy_attack(enemy, attack, color, attribute):
    r = attack_reach(attack)
    s = enemy["scale"]
    hot = (1.0, 0.50, 0.24)
    streak = {"type": "StretchedBillboard", "lengthScale": 2.6, "speedScale": 0.035}
    # 大きな光の玉は床で四角く切れるので使わない(09 §15.7)。細い筋の輪・火花・床を這う薄いもやで見せる
    return particle(fx_stem(attack["fx"]["attack"]), [
        # 攻撃の円いっぱいまで広がる衝撃の輪
        burst("ring", 96, const(0.24), between(r * 0.62 / 0.24, r / 0.24), between(0.025, 0.075), hot, {"type": "Circle", "radius": 0.1, "radiusThickness": 1.0},
              renderer=streak),
        burst("sparks", 26, between(0.16, 0.3), between(1.8, 4.6), between(0.025, 0.055), (1.0, 0.72, 0.42),
              {"type": "Sphere", "radius": s * 0.35, "radiusThickness": 0.3}, gravity=1.4, renderer=streak),
        burst("dust", 16, between(0.2, 0.3), between(1.2, 2.4), between(0.3, 0.5), (1.0, 0.62, 0.42),
              {"type": "Circle", "radius": s * 0.45, "radiusThickness": 0.4}, local_pos=(0.0, 0.2, 0.0),
              grad=gradient([(0.0, (1, 1, 1)), (1.0, (0.8, 0.45, 0.35))], [(0.0, 0.0), (0.15, 0.16), (1.0, 0.0)])),
    ])


def dodge_step(dodge):
    """回避の残像(設計書 12 §3)。主人公に付いて動き、出した粒はワールドに残って尾になる。+Z が進む向き"""
    span = dodge["duration"] * 0.62          # 出す長さ [秒]。勢いのある間だけ(止まり際まで出すと、体に溜まってうるさい)
    blue, violet = (0.42, 0.66, 1.0), (0.66, 0.42, 1.0)
    fade = gradient([(0.0, (1, 1, 1)), (1.0, (0.6, 0.45, 1.0))], [(0.0, 0.0), (0.12, 0.85), (1.0, 0.0)])
    shrink = {"enabled": True, "size": curve([(0.0, 1.0), (1.0, 0.25)])}
    back = {"type": "Cone", "angle": 4.0, "radius": 0.26}

    def trail(name, rate, lifetime, speed, size, color, height, shape, renderer=None, gravity=0.0, rotation=(90, 180, 0)):
        return emitter(name, duration=span, looping=False, simulationSpace="World", maxParticles=int(rate * span) + 8,
                       localPosition=[0, height, 0], localRotationEuler=list(rotation), gravityModifier=const(gravity),
                       initial={"lifetime": lifetime, "speed": speed, "size": size, "color": color_value(color)},
                       emission={"rateOverTime": const(rate)}, shape=shape,
                       renderer=renderer or {}, colorOverLifetime={"enabled": True, "gradient": fade}, sizeOverLifetime=shrink)

    streak = {"type": "StretchedBillboard", "lengthScale": 9.0, "speedScale": 0.10}
    return particle("Dodge_Step", [
        # 体の高さに残る光の筋(裾・腰・肩の 3 段)
        trail("hem", 150, between(0.16, 0.28), between(1.2, 2.6), between(0.025, 0.05), violet, 0.35, back, streak),
        trail("waist", 170, between(0.18, 0.32), between(1.0, 2.4), between(0.03, 0.06), blue, 0.80, back, streak),
        trail("shoulder", 110, between(0.14, 0.24), between(1.2, 2.6), between(0.02, 0.04), violet, 1.15, back, streak),
        # 通った所に漂う細かい光
        trail("mote", 130, between(0.35, 0.60), between(0.05, 0.4), between(0.02, 0.045), blue, 0.75, {"type": "Sphere", "radius": 0.38},
              gravity=-0.08, rotation=(0, 0, 0)),
        # 蹴り出した足元で、床を後ろへ走る短い筋
        burst("kick", 14, between(0.14, 0.24), between(2.0, 5.0), between(0.02, 0.04), (0.72, 0.78, 1.0), {"type": "Cone", "angle": 16.0, "radius": 0.14},
              rotation=[90, 180, 0], local_pos=[0, 0.08, 0], renderer={"type": "StretchedBillboard", "lengthScale": 4.0, "speedScale": 0.05}),
    ])


def dodge_just(dodge):
    """ジャスト回避(設計書 12 §3)。光の星(成立の合図)、床を走る衝撃波、足元の時計の魔法陣(敵が止まっている間だけ残る)、昇る光。
    画像と板は GenerateJustDodge.py が作る"""
    stop = dodge["justFreeze"]
    blue, pale = (0.30, 0.62, 1.0), (0.75, 0.92, 1.0)
    out = gradient([(0.0, (1, 1, 1)), (1.0, (0.45, 0.55, 1.0))], [(0.0, 1.0), (0.5, 0.8), (1.0, 0.0)])
    tex = "Assets/MagicDungeon/Effects/Textures/"

    def picture(name, image, lifetime, size, color, sizes, alphas, height, space, floor, spin=0.0, tilt=0.0, delay=0.0):
        """画像 1 枚。floor なら床に寝かせる"""
        e = burst(name, 1, const(lifetime), const(0), const(size), color, {"enabled": False}, space=space, fade=False,
                  local_pos=[0, height, 0], delay=delay)
        e["renderer"]["texture"] = tex + image
        if floor:
            e["renderer"].update({"type": "Mesh", "mesh": tex + "floor_quad.obj"})
            e["localRotationEuler"] = [90, 0, 0]
        e["initial"]["rotation"] = const(tilt)
        e["sizeOverLifetime"] = {"enabled": True, "size": curve(sizes)}
        e["colorOverLifetime"] = {"enabled": True, "gradient": gradient([(0.0, (1, 1, 1)), (1.0, (1, 1, 1))], alphas)}
        if spin:
            e["rotationOverLifetime"] = {"enabled": True, "angularVelocity": const(spin)}
        return e

    return particle("Dodge_Just", [
        picture("glint", "just_glint.png", 0.24, 4.2, pale, [(0.0, 0.25), (0.25, 1.0), (1.0, 0.55)], [(0.0, 1.0), (0.35, 1.0), (1.0, 0.0)], 1.15, "Local", False, tilt=12),
        picture("wave", "just_wave.png", 0.38, 9.0, pale, [(0.0, 0.12), (0.35, 0.68), (1.0, 1.0)], [(0.0, 1.0), (0.4, 0.8), (1.0, 0.0)], 0.07, "World", True),
        picture("wave2", "just_wave.png", 0.42, 5.6, blue, [(0.0, 0.12), (0.35, 0.68), (1.0, 1.0)], [(0.0, 0.8), (0.4, 0.6), (1.0, 0.0)], 0.08, "World", True, delay=0.07),
        picture("clock", "just_clock.png", stop + 0.12, 3.4, blue, [(0.0, 0.55), (0.12, 1.06), (0.2, 1.0), (0.82, 1.0), (1.0, 1.25)],
                [(0.0, 0.0), (0.08, 1.0), (0.82, 0.85), (1.0, 0.0)], 0.09, "Local", True),
        picture("hand", "just_hand.png", stop + 0.12, 3.4, pale, [(0.0, 0.55), (0.12, 1.06), (0.2, 1.0), (0.82, 1.0), (1.0, 1.25)],
                [(0.0, 0.0), (0.08, 1.0), (0.82, 0.9), (1.0, 0.0)], 0.10, "Local", True, spin=-420),
        burst("pillar", 34, between(0.22, 0.45), between(3.0, 7.0), between(0.025, 0.05), blue, {"type": "Cone", "angle": 1.0, "radius": 0.55},
              renderer={"type": "StretchedBillboard", "lengthScale": 9.0, "speedScale": 0.08}, grad=out),
        burst("mote", 30, between(0.4, 0.65), between(0.4, 1.8), between(0.025, 0.05), pale, {"type": "Sphere", "radius": 0.5},
              local_pos=[0, 0.8, 0], gravity=-0.15, grad=out),
    ])


MELEE_ARC_RATE = 0.95   # 振りの弧の半径(melee.range に対する割合。届く距離の検証 ±20% の内側)


def melee_swing(melee):
    """物理攻撃の振り(08 §1 meleeSwing)。前方の扇(melee.range / melee.angle)の端をなぞる白い弧が、片側から反対側へ素早く走る。
    内側にもう 1 本細い弧を重ねて太さを出し、振り終わりの端に小さな火花を散らす"""
    half = melee["angle"] / 2.0
    streak = {"type": "StretchedBillboard", "lengthScale": 3.0, "speedScale": 0.03}
    grad = gradient([(0.0, (1, 1, 1)), (1.0, (0.75, 0.85, 1.0))], [(0.0, 1.0), (1.0, 0.0)])
    out = []
    for name, rate, size, count in (("arc", MELEE_ARC_RATE, 0.24, 6), ("arcin", MELEE_ARC_RATE * 0.7, 0.16, 4)):
        d = melee["range"] * rate
        pts = []
        for k in range(9):
            ang = math.radians(half - melee["angle"] * k / 8.0)   # +half(右)から -half(左)へ
            pts.append((d * math.sin(ang), d * math.cos(ang)))
        out += polyline(name, pts, 0.05, count, const(size), (1.0, 1.0, 1.0), streak, grad=grad, step=0.012, spread=2.0)
    end = math.radians(-half)
    d = melee["range"] * MELEE_ARC_RATE
    out.append(burst("tip", 10, between(0.1, 0.2), between(1.0, 2.5), const(0.08), (1.0, 0.95, 0.8), {"type": "Sphere", "radius": 0.05},
                     local_pos=[d * math.sin(end), FAN_HEIGHT, d * math.cos(end)], delay=0.1, gravity=0.6))
    return particle("Melee_Swing", out)


ENEMY_RECIPES = {
    "Hit": enemy_hit,
    "Guard": enemy_guard,
    "Defeat": enemy_defeat,
}


def slash_colors(color):
    """ダークナイトの斬撃の色。芯は白に近い紫、外は属性の紫"""
    return (0.74, 0.42, 1.0), (0.46, 0.16, 0.86)


def knight_ray(name, yaw, at, count, lifetime, speed, size, color, streak, delay=0.0, spread=2.0, grad=None, gravity=0.0):
    """水平に yaw [度] へ走る筋。at = 出る位置 (x, y, z)(敵の向きの空間。+Z が前、+X が右)"""
    return burst(name, count, lifetime, speed, size, color, {"type": "Cone", "angle": spread, "radius": 0.02}, rotation=[90, yaw, 0],
                 local_pos=at, renderer=streak, delay=delay, grad=grad, gravity=gravity)


def dark_knight_thrust(enemy, attack, color, attribute):
    """突き(09 §16.3.1): 切っ先の高さで、扇の幅いっぱいにまっすぐ走る筋。真ん中が一番明るい"""
    r = attack_reach(attack)
    core, rim = slash_colors(color)
    streak = {"type": "StretchedBillboard", "lengthScale": 5.5, "speedScale": 0.05}
    life = 0.17
    out = [knight_ray("streakcore", 0.0, [0, 0.85, 0.35], 14, between(life * 0.75, life), const((r - 0.35) / life), between(0.05, 0.10), core, streak, spread=1.0)]
    for i, yaw in enumerate((-17.0, -9.0, 9.0, 17.0)):
        rad = math.radians(yaw)
        out.append(knight_ray("streak%d" % i, yaw, [math.sin(rad) * 0.45, 0.85, math.cos(rad) * 0.45], 7, between(life * 0.6, life),
                              const((r - 0.45) / life), between(0.025, 0.05), rim, streak, spread=2.0))
    out.append(burst("tip", 16, between(0.16, 0.30), between(1.2, 3.6), between(0.02, 0.045), core, {"type": "Sphere", "radius": 0.08},
                     local_pos=[0, 0.85, r - 0.15], gravity=0.8, renderer={"type": "StretchedBillboard", "lengthScale": 2.2, "speedScale": 0.03}))
    return particle(fx_stem(attack["fx"]["attack"]), out)


def dark_knight_cleave(enemy, attack, color, attribute):
    """振り下ろし(09 §16.3.1): 刃の刺さった所から扇に走る床の裂け目の光と、跳ねるかけら・低いもや"""
    r = attack_reach(attack)
    core, rim = slash_colors(color)
    streak = {"type": "StretchedBillboard", "lengthScale": 4.2, "speedScale": 0.05}
    life = 0.26
    out = []
    for i in range(9):
        yaw = -40.0 + 10.0 * i
        rad = math.radians(yaw)
        start = 0.55 + 0.12 * (i % 2)
        out.append(knight_ray("crack%d" % i, yaw, [math.sin(rad) * start, 0.05, math.cos(rad) * start], 8 if i != 4 else 14, between(life * 0.55, life),
                              const((r - start) / life), between(0.03, 0.065) if i != 4 else between(0.06, 0.11), core if i in (3, 4, 5) else rim, streak, spread=1.5))
    # 刃の通った跡: 頭の上から床までの縦の三日月。切っ先の側を太くする
    arc = {"type": "StretchedBillboard", "lengthScale": 7.0, "speedScale": 0.08}
    fade = gradient([(0.0, (1, 1, 1)), (1.0, (0.7, 0.5, 1.0))], [(0.0, 0.9), (0.4, 0.55), (1.0, 0.0)])
    steps = 14
    for i in range(steps):
        a = math.radians(100.0 - 128.0 * i / (steps - 1))        # 前を 0・真上を 90 とした角度
        thick = 0.35 + 0.65 * math.sin(math.pi * (i + 1) / (steps + 1))
        for k, (at, c) in enumerate(((1.24, core), (1.10, rim))):
            e = burst("trail%d_%d" % (k, i), 4, between(0.10, 0.17), between(1.6, 2.4), between(0.05 * thick, 0.09 * thick), c,
                      {"type": "Cone", "angle": 2.0, "radius": 0.02}, rotation=[math.degrees(math.atan2(math.sin(a), -math.cos(a))), 0, 0],
                      local_pos=[0, 1.20 + math.sin(a) * at * 0.94, 0.30 + math.cos(a) * at], renderer=arc, grad=fade)
            out.append(e)
    out.append(burst("shards", 34, between(0.32, 0.55), between(2.0, 5.2), between(0.03, 0.07), core, {"type": "Sphere", "radius": 0.16},
                     local_pos=[0, 0.12, r * 0.82], gravity=1.7, renderer={"type": "StretchedBillboard", "lengthScale": 2.4, "speedScale": 0.03}))
    out.append(burst("mist", 20, between(0.4, 0.6), between(0.5, 1.3), between(0.18, 0.32), rim, {"type": "Circle", "radius": 0.55, "radiusThickness": 0.6},
                     local_pos=[0, 0.26, r * 0.6], gravity=-0.05,
                     grad=gradient([(0.0, (1, 1, 1)), (1.0, (0.6, 0.5, 0.9))], [(0.0, 0.0), (0.15, 0.20), (1.0, 0.0)])))
    return particle(fx_stem(attack["fx"]["attack"]), out)


def dark_knight_spin(enemy, attack, color, attribute):
    """回転斬り(09 §16.3.1): 刃の高さで、正面から左回りに 1 周ぶん遅れて出る弧と、床を広がる薄い輪"""
    r = attack_reach(attack)
    core, rim = slash_colors(color)
    streak = {"type": "StretchedBillboard", "lengthScale": 7.5, "speedScale": 0.09}
    fade = gradient([(0.0, (1, 1, 1)), (1.0, (0.7, 0.5, 1.0))], [(0.0, 0.9), (0.4, 0.6), (1.0, 0.0)])
    steps, out = 30, []
    for i in range(steps):
        a = math.radians(-360.0 * i / steps)          # 左回り(+X が右なので、角度は負へ進む)
        heading = -360.0 * i / steps - 90.0           # 刃の進む向き
        for k, (at, size, c, n) in enumerate(((r * 0.92, between(0.05, 0.075), core, 4), (r * 0.80, between(0.05, 0.10), rim, 3))):
            out.append(knight_ray("arc%d_%d" % (k, i), heading, [math.sin(a) * at, 0.95, math.cos(a) * at], n, between(0.12, 0.20),
                                  between(2.4, 3.2), size, c, streak, delay=0.12 * i / steps, spread=3.0, grad=fade))
    out.append(burst("ring", 80, const(0.26), between(r * 0.65 / 0.26, r / 0.26), between(0.02, 0.05), rim, {"type": "Circle", "radius": 0.1, "radiusThickness": 1.0},
                     renderer={"type": "StretchedBillboard", "lengthScale": 2.6, "speedScale": 0.035}))
    return particle(fx_stem(attack["fx"]["attack"]), out)


# 攻撃の瞬間の専用の作り方(粒の名前 → レシピ)。無いものは enemy_attack
ATTACK_RECIPES = {
    "IceGolem_Attack": ice_golem_attack,
    "DarkKnight_Thrust": dark_knight_thrust,
    "DarkKnight_Cleave": dark_knight_cleave,
    "DarkKnight_Spin": dark_knight_spin,
}

# 攻撃の粒で、届く距離を確かめるときに数えるエミッタの名前の頭。無いものは ring
ATTACK_REACH_PREFIXES = {
    "DarkKnight_Thrust": ("streak",),
    "DarkKnight_Cleave": ("crack",),
}


# (魔法 ID, 種類) → recipe。fx に使うファイル名は 03 §2.1 の <魔法ID>_<Cast|Body|Hit|Area>.particle
RECIPES = {
    ("FireBall", "Cast"): fireball_cast,
    ("FireBall", "Body"): fireball_body,
    ("FireBall", "Hit"): fireball_hit,
    ("IceLance", "Cast"): icelance_cast,
    ("IceLance", "Body"): icelance_body,
    ("IceLance", "Hit"): icelance_hit,
    ("DarkOrb", "Cast"): darkorb_cast,
    ("DarkOrb", "Body"): darkorb_body,
    ("DarkOrb", "Hit"): darkorb_hit,
    ("WindCutter", "Cast"): windcutter_cast,
    ("WindCutter", "Area"): windcutter_area,
    ("Thunder", "Cast"): thunder_cast,
    ("Thunder", "Area"): thunder_area,
    ("Holy", "Cast"): holy_cast,
    ("Holy", "Area"): holy_area,
}


def chest_glow(level):
    """強い魔法の宝箱に立つ光(14 §4)。2 段階目は淡い銀、3 段階目は金の柱"""
    soft = {"enabled": True, "gradient": gradient([(0.0, (1, 1, 1)), (1.0, (1, 1, 1))], [(0.0, 0.0), (0.3, 1.0), (1.0, 0.0)])}
    color = (0.72, 0.84, 1.0) if level == 2 else (1.0, 0.74, 0.30)
    out = [
        # 宝箱を包む、ゆっくり明滅する光
        emitter("halo", maxParticles=4, initial={"lifetime": const(2.4), "speed": const(0), "size": const(1.5 if level == 2 else 2.0), "color": color_value(color, 0.10 if level == 2 else 0.16)},
                emission={"rateOverTime": const(1.2)}, shape={"enabled": False}, localPosition=[0, 0.85 if level == 2 else 1.05, 0], colorOverLifetime=soft),
        # 昇る粒
        emitter("motes", maxParticles=24 if level == 2 else 64, simulationSpace="World", gravityModifier=const(-0.06),
                initial={"lifetime": between(1.2, 2.0), "speed": const(0), "size": between(0.04, 0.08) if level == 2 else between(0.05, 0.12), "color": color_value(color, 0.9)},
                emission={"rateOverTime": const(8 if level == 2 else 24)},
                shape={"type": "Circle", "radius": 0.6 if level == 2 else 0.75, "radiusThickness": 0.6}, localPosition=[0, 0.1, 0], colorOverLifetime=soft),
    ]
    if level == 3:
        # 細い光の筋が重なって柱に見える
        out.append(emitter("pillar", maxParticles=40, localRotationEuler=[0, 0, 0],
                           initial={"lifetime": between(1.0, 1.6), "speed": const(0), "size": between(0.10, 0.22), "color": color_value(color, 0.28)},
                           gravityModifier=const(-0.35), emission={"rateOverTime": const(22)},
                           shape={"type": "Circle", "radius": 0.45, "radiusThickness": 1.0}, localPosition=[0, 0.3, 0],
                           renderer={"type": "StretchedBillboard", "lengthScale": 9.0, "speedScale": 0.25}, colorOverLifetime=soft))
    return particle("Chest_Glow%d" % level, out)


# 1 段階目の魔法も、放った後に粒を舞わせる(2 段階目からは GenerateMagicLevels.py の drift)。(魔法, 種類) → (昇り降りの重力, 中心の高さ)
AMBIENT = {("FireBall", "Hit"): (-0.08, 0.6), ("IceLance", "Hit"): (0.05, 0.8), ("DarkOrb", "Hit"): (-0.06, 0.6),
           ("WindCutter", "Area"): (-0.02, 1.6), ("Thunder", "Area"): (-0.04, 1.6), ("Holy", "Area"): (0.04, 1.8)}


def ambient(color, gravity, height):
    """まわり 5 m に、明滅しながら漂う粒"""
    out = []
    for name, count, size, k, alpha in (("mote", 110, between(0.030, 0.070), 0.75, 1.0), ("glow", 45, between(0.08, 0.17), 0.45, 0.7)):
        e = burst("ambient_" + name, count, between(1.0, 1.9), between(0.1, 0.7), size, glow(color, k), {"type": "Box", "boxSize": [10.0, 3.2, 10.0]}, gravity=gravity, local_pos=[0, height, 0], times=(0.0, 0.15), duration=0.25)
        e["initial"]["color"] = color_value(glow(color, k), alpha)
        e["colorOverLifetime"] = {"enabled": True, "gradient": gradient([(0.0, (1, 1, 1)), (1.0, (1, 1, 1))], [(0.0, 0.0), (0.12, 1.0), (0.35, 0.45), (0.55, 1.0), (0.78, 0.4), (1.0, 0.0)])}
        out.append(e)
    return out


# ---- 入出力 -----------------------------------------------------------------

def load_json(path):
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


def num_max(v, default=0.0):
    """ScalarValue(Constant / TwoConstants)の最大値"""
    if not isinstance(v, dict):
        return default
    if v.get("mode") == "TwoConstants":
        return v.get("max", default)
    return v.get("constant", default)


def max_reach(data, prefixes):
    """名前が prefixes で始まるエミッタについて、水平に届く最大距離の見積もり(上限)を返す。
    = ルートからの水平オフセット + 円の半径 + 最大の速さ × 最大の寿命(重力・揺れは見ない)"""
    best = 0.0
    for e in data["emitters"]:
        if not e["name"].startswith(prefixes):
            continue
        lp = e.get("localPosition", [0, 0, 0])
        init = e["initial"]
        shape = e.get("shape", {})
        radius = shape.get("radius", 0.0) if shape.get("type") == "Circle" else 0.0
        travel = num_max(init.get("speed")) * num_max(init.get("lifetime"))
        rot = e.get("localRotationEuler")
        if rot is not None and rot[0] == 90 and shape.get("type") == "Cone":
            # 水平に向けた円錐(折れ線の筋・扇の光線): 出る位置から向きへ進んだ先の距離
            yaw = math.radians(rot[1])
            reach = math.hypot(lp[0] + math.sin(yaw) * travel, lp[2] + math.cos(yaw) * travel)
        else:
            reach = math.hypot(lp[0], lp[2]) + radius + travel
        best = max(best, reach)
    return best


# 演出が届く距離の検証(設計書 08 §2.1・07 の許容差)。ファイル → (目標の距離を返す関数, 数えるエミッタ名の頭, 許容の割合)
# 目標は Magic.json の range など。area が range に対して許容の割合の内側かを --check が確かめる。
def reach_targets(magics, enemies=()):
    t = {}
    for e in enemies:
        for a in enemy_attacks(e):
            fx = a.get("fx", {})
            if "windup" in fx:
                t[fx_stem(fx["windup"]) + ".particle"] = (attack_reach(a), ("edge",), 0.20)
            if "attack" in fx:
                t[fx_stem(fx["attack"]) + ".particle"] = (attack_reach(a), ATTACK_REACH_PREFIXES.get(fx_stem(fx["attack"]), ("ring",)), 0.20)
    for m in magics.values():
        if m["shape"] in ("Cone", "Nova"):
            prefixes = {"WindCutter": ("wind", "dust"), "Thunder": ("bolt",), "Holy": ("ring",)}.get(m["id"])
            if prefixes:
                t["%s_Area.particle" % m["id"]] = (m["range"], prefixes, 0.20)
    return t


def attribute_color(attributes, name):
    c = attributes["colors"][name]
    return (c[0], c[1], c[2])


def render_all():
    """{ファイル名: 内容の文字列} を返す"""
    magics = {m["id"]: m for m in load_json(os.path.join(DATA, "Magic.json"))["magics"]}
    attributes = load_json(os.path.join(DATA, "Attribute.json"))
    files = {}
    for (magic_id, kind), recipe in RECIPES.items():
        magic = magics[magic_id]
        data = recipe(magic, attribute_color(attributes, magic["attribute"]))
        if (magic_id, kind) in AMBIENT:
            data["emitters"] += ambient(attribute_color(attributes, magic["attribute"]), *AMBIENT[(magic_id, kind)])
        text = json.dumps(data, ensure_ascii=False, indent=1) + "\n"
        files["%s_%s.particle" % (magic_id, kind)] = text
    global PLAYER_RADIUS
    PLAYER_RADIUS = load_json(os.path.join(DATA, "Growth.json"))["radius"]
    for enemy in load_json(os.path.join(DATA, "Enemy.json"))["enemies"]:
        color = attribute_color(attributes, enemy["attribute"])
        for kind, recipe in ENEMY_RECIPES.items():
            data = recipe(enemy, color, enemy["attribute"])
            files["%s_%s.particle" % (enemy["id"], kind)] = json.dumps(data, ensure_ascii=False, indent=1) + "\n"
        for attack in enemy_attacks(enemy):
            fx = attack.get("fx", {})
            for kind, recipe in (("windup", enemy_windup), ("attack", ATTACK_RECIPES.get(fx_stem(fx["attack"]), enemy_attack) if "attack" in fx else None)):
                if kind not in fx:
                    continue
                data = recipe(enemy, attack, color, enemy["attribute"])
                files[fx_stem(fx[kind]) + ".particle"] = json.dumps(data, ensure_ascii=False, indent=1) + "\n"
    growth = load_json(os.path.join(DATA, "Growth.json"))
    files["Dodge_Step.particle"] = json.dumps(dodge_step(growth["dodge"]), ensure_ascii=False, indent=1) + "\n"
    files["Dodge_Just.particle"] = json.dumps(dodge_just(growth["dodge"]), ensure_ascii=False, indent=1) + "\n"
    for level in (2, 3):
        files["Chest_Glow%d.particle" % level] = json.dumps(chest_glow(level), ensure_ascii=False, indent=1) + "\n"
    melee = growth["melee"]
    files["Melee_Swing.particle"] = json.dumps(melee_swing(melee), ensure_ascii=False, indent=1) + "\n"
    return files


def angle_width(data, prefixes):
    """名前が prefixes で始まる、水平に向けた円錐のエミッタについて、出る位置と進んだ先が前方(+Z)から左右に開く角度の全幅 [度]"""
    lo, hi = 0.0, 0.0
    for e in data["emitters"]:
        if not e["name"].startswith(prefixes):
            continue
        rot = e.get("localRotationEuler")
        if rot is None or rot[0] != 90 or e.get("shape", {}).get("type") != "Cone":
            continue
        lp = e.get("localPosition", [0, 0, 0])
        init = e["initial"]
        travel = num_max(init.get("speed")) * num_max(init.get("lifetime"))
        yaw = math.radians(rot[1])
        for x, z in ((lp[0], lp[2]), (lp[0] + math.sin(yaw) * travel, lp[2] + math.cos(yaw) * travel)):
            a = math.degrees(math.atan2(x, z))
            lo, hi = min(lo, a), max(hi, a)
    return hi - lo


def max_particle_lifetime(e):
    life = e.get("initial", {}).get("lifetime", {})
    if life.get("mode") == "TwoConstants":
        return life["max"]
    return life.get("constant", 5.0)


def check():
    errors = []
    files = render_all()
    magics_by_id = {m["id"]: m for m in load_json(os.path.join(DATA, "Magic.json"))["magics"]}
    # 0. 演出が届く距離が、判定の距離の許容の内側か
    enemies = load_json(os.path.join(DATA, "Enemy.json"))["enemies"]
    for name, (target, prefixes, tol) in reach_targets(magics_by_id, enemies).items():
        if name not in files:
            continue
        reach = max_reach(json.loads(files[name]), prefixes)
        if not (target * (1.0 - tol) <= reach <= target * (1.0 + tol)):
            errors.append("%s の届く距離 %.2f が目標 %.2f の ±%d%% の外です" % (name, reach, target, int(tol * 100)))
    # 0b. 物理攻撃の振りの弧が、判定の扇(melee.range / melee.angle)に合うか(08 A4。距離 ±20%、角度 ±15°)
    melee = load_json(os.path.join(DATA, "Growth.json"))["melee"]
    swing = json.loads(files["Melee_Swing.particle"])
    reach = max_reach(swing, ("arc",))
    if not (melee["range"] * 0.8 <= reach <= melee["range"] * 1.2):
        errors.append("Melee_Swing.particle の届く距離 %.2f が melee.range %.2f の ±20%% の外です" % (reach, melee["range"]))
    width = angle_width(swing, ("arc",))
    if abs(width - melee["angle"]) > 15.0:
        errors.append("Melee_Swing.particle の弧の角度 %.1f 度が melee.angle %.1f 度の ±15 度の外です" % (width, melee["angle"]))
    # 0c. 扇の攻撃の粒が、判定の扇(attacks の angle)に合うか(±15°)
    for enemy in enemies:
        for attack in enemy_attacks(enemy):
            fx = attack.get("fx", {})
            if attack["shape"] != "Fan" or "attack" not in fx:
                continue
            name = fx_stem(fx["attack"]) + ".particle"
            width = angle_width(json.loads(files[name]), ATTACK_REACH_PREFIXES.get(fx_stem(fx["attack"]), ("ring",)))
            if abs(width - attack["angle"]) > 15.0:
                errors.append("%s の扇の角度 %.1f 度が angle %.1f 度の ±15 度の外です" % (name, width, attack["angle"]))
    # 1. 生成物が最新か
    for name, text in files.items():
        path = os.path.join(OUT, name)
        if not os.path.exists(path):
            errors.append("生成物がありません: %s(スクリプトを実行してください)" % name)
            continue
        with open(path, "r", encoding="utf-8", newline="") as f:
            # Windows では git が CRLF で取り出すので、改行の違いは見ない
            if f.read().replace("\r\n", "\n") != text:
                errors.append("生成物が古い: %s(スクリプトを実行し直してください)" % name)
    # 2. fx.file が存在するか、lifetime が粒子の消えるまでの時間以上か
    magics = load_json(os.path.join(DATA, "Magic.json"))["magics"]
    owners = [(m["id"], m.get("fx")) for m in magics]
    owners += [(e["id"], e.get("fx")) for e in enemies]
    owners += [("%s.attacks[%s]" % (e["id"], a["id"]), a.get("fx")) for e in enemies for a in e.get("attacks", [])]
    melee_fx = (load_json(os.path.join(DATA, "Growth.json")).get("melee") or {}).get("fx")
    owners.append(("Melee", melee_fx))
    owners.append(("Dodge", load_json(os.path.join(DATA, "Growth.json")).get("dodge", {}).get("fx")))
    for owner_id, fxs in owners:
        for kind, fx in (fxs or {}).items():
            path = os.path.join(GAME, fx["file"].replace("/", os.sep))
            if not os.path.exists(path):
                errors.append("%s.fx.%s.file が存在しません: %s" % (owner_id, kind, fx["file"]))
                continue
            if "lifetime" not in fx:
                continue
            data = load_json(path)
            need = 0.0
            for e in data["emitters"]:
                need = max(need, e.get("startDelay", 0.0) + e.get("duration", 5.0) + max_particle_lifetime(e))
            if fx["lifetime"] + 1e-6 < need:
                errors.append("%s.fx.%s.lifetime=%s は粒子が消えるまでの %.2f 秒より短い" % (owner_id, kind, fx["lifetime"], need))
    return errors


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--check", action="store_true", help="生成物が最新か・fx.file の存在・lifetime を確かめる(書き出さない)")
    args = parser.parse_args()

    if args.check:
        errors = check()
        for e in errors:
            print("NG: " + e)
        print("%d 件の問題" % len(errors))
        return 1 if errors else 0

    os.makedirs(OUT, exist_ok=True)
    for name, text in render_all().items():
        with open(os.path.join(OUT, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        print("wrote " + name)
    return 0


if __name__ == "__main__":
    sys.exit(main())
