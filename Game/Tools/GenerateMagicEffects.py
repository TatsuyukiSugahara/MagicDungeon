#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
魔法のエフェクト(.particle)を生成する(Game/Docs/07_魔法エフェクト設計.md §4)。

  python Game/Tools/GenerateMagicEffects.py          # Game/Assets/MagicDungeon/Effects/ へ書き出す
  python Game/Tools/GenerateMagicEffects.py --check  # 生成物が最新か・Magic.json の fx.file が存在するか・lifetime が足りるかを確かめる

入力: Magic.json(射程・角度・半径など)と Attribute.json(属性色)。
出力: <魔法ID>_<Cast|Body|Hit|Area>.particle(UTF-8・BOM なし・LF。フォーマットは Engine/設計書/particleフォーマット仕様v1.md)。
決定的に作る(乱数なし・キーの順序固定)ので、再実行しても差分は出ない。
魔法ごとの作り方(レシピ)は RECIPES に書く。範囲は Magic.json から取り、色は Attribute.json の colors から取る。
"""
import argparse
import json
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
    hot = (1.0, 0.62, 0.18)       # 核
    flame = (1.0, 0.45, 0.1)
    return particle("FireBall_Body", [
        # 核: 弾に付いて動く光の玉(Local)。大きさは当たり半径の 2.5 倍
        emitter("core", maxParticles=4,
                initial={"lifetime": const(0.2), "speed": const(0), "size": const(radius * 2.5), "color": color_value(hot)},
                emission={"rateOverTime": const(20)},
                shape={"enabled": False}),
        # 炎の尾: 放出後は弾に付いて来ない(World)。黄 → 赤へ変わりながら小さくなって消える
        emitter("trail", simulationSpace="World", maxParticles=48,
                gravityModifier=const(-0.1),
                initial={"lifetime": const(0.35), "speed": between(0.1, 0.5), "size": const(radius * 1.4), "color": color_value((1, 1, 1))},
                emission={"rateOverTime": const(60)},
                shape={"type": "Sphere", "radius": radius * 0.3},
                colorOverLifetime={"enabled": True,
                                   "gradient": gradient([(0.0, (1.0, 0.9, 0.45)), (0.4, flame), (1.0, color)],
                                                        [(0.0, 1.0), (1.0, 0.0)])},
                sizeOverLifetime={"enabled": True, "size": curve([(0.0, 1.0), (1.0, 0.0)])}),
        # 火の粉: 小さな粒が少し上へ散る
        emitter("sparks", simulationSpace="World", maxParticles=24,
                gravityModifier=const(-0.2),
                initial={"lifetime": between(0.3, 0.6), "speed": between(0.5, 1.6), "size": const(radius * 0.3),
                         "color": color_value((1.0, 0.8, 0.3))},
                emission={"rateOverTime": const(24)},
                shape={"type": "Sphere", "radius": radius * 0.4},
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
        burst("embers", 12, between(0.15, 0.3), between(1.2, 3.0), const(0.18), (1.0, 0.65, 0.2), {"type": "Sphere", "radius": 0.08}, gravity=-0.2),
        flash("glow", 0.7, 0.2, (1.0, 0.6, 0.15)),
    ])


def fireball_hit(magic, color):
    r = magic["radius"]
    return particle("FireBall_Hit", [
        flash("flash", r * 5.0, 0.15, (1.0, 0.75, 0.3)),
        burst("sparks", 24, between(0.3, 0.6), between(2.5, 6.0), const(0.16), (1.0, 0.7, 0.25), {"type": "Sphere", "radius": 0.1}, gravity=0.5,
              grad=gradient([(0.0, (1.0, 0.9, 0.5)), (1.0, color)], [(0.0, 1.0), (1.0, 0.0)])),
        burst("smoke", 6, between(0.4, 0.6), between(0.3, 1.0), const(r * 1.6), (0.9, 0.35, 0.1), {"type": "Sphere", "radius": 0.15}, gravity=-0.3,
              grad=gradient([(0.0, (1.0, 0.6, 0.2)), (1.0, color)], [(0.0, 0.8), (1.0, 0.0)])),
    ])


def icelance_body(magic, color):
    r = magic["radius"]
    ice = glow(color, 0.4)
    return particle("IceLance_Body", [
        # 進む向きへ伸びる筋(World。進む向きの小さな初速で、Stretched が向きに沿って伸びる)
        emitter("streak", simulationSpace="World", maxParticles=40, localRotationEuler=[90, 0, 0],
                initial={"lifetime": const(0.22), "speed": const(2.0), "size": const(r * 2.2), "color": color_value(glow(color, 0.75))},
                emission={"rateOverTime": const(90)},
                shape={"type": "Cone", "angle": 0.5, "radius": 0.01},
                renderer={"type": "StretchedBillboard", "lengthScale": 3.0, "speedScale": 0.1},
                colorOverLifetime={"enabled": True, "gradient": gradient([(0.0, (1, 1, 1)), (1.0, ice)], [(0.0, 1.0), (1.0, 0.0)])},
                sizeOverLifetime={"enabled": True, "size": curve([(0.0, 1.0), (1.0, 0.2)])}),
        # 先端の光
        emitter("tip", maxParticles=4,
                initial={"lifetime": const(0.2), "speed": const(0), "size": const(r * 3.2), "color": color_value(glow(color, 0.8))},
                emission={"rateOverTime": const(20)}, shape={"enabled": False}),
        # 氷のかけら(ゆっくり消える)
        emitter("shards", simulationSpace="World", maxParticles=30,
                initial={"lifetime": between(0.4, 0.7), "speed": between(0.2, 0.8), "size": const(r * 0.45), "color": color_value((0.85, 0.97, 1.0))},
                emission={"rateOverTime": const(36)}, shape={"type": "Sphere", "radius": r * 0.5},
                colorOverLifetime={"enabled": True, "gradient": gradient([(0.0, (1, 1, 1)), (1.0, (1, 1, 1))], [(0.0, 1.0), (1.0, 0.0)])}),
    ])


def icelance_cast(magic, color):
    return particle("IceLance_Cast", [
        burst("flakes", 8, between(0.15, 0.25), between(3.0, 6.0), const(0.14), glow(color, 0.7), {"type": "Cone", "angle": 12, "radius": 0.03},
              rotation=[90, 0, 0]),
        flash("glow", 0.6, 0.2, glow(color, 0.6)),
    ])


def icelance_hit(magic, color):
    r = magic["radius"]
    return particle("IceLance_Hit", [
        flash("flash", r * 6.0, 0.15, glow(color, 0.7)),
        burst("shards", 14, between(0.35, 0.6), between(2.5, 5.0), const(0.12), (0.85, 0.97, 1.0), {"type": "Sphere", "radius": 0.08}, gravity=1.2),
    ])


def darkorb_body(magic, color):
    r = magic["radius"]
    return particle("DarkOrb_Body", [
        # 核: 暗い紫の玉(Alpha)。明るい背景でも見える
        emitter("core", maxParticles=4,
                initial={"lifetime": const(0.2), "speed": const(0), "size": const(r * 3.0), "color": color_value((0.12, 0.03, 0.2), 0.95)},
                emission={"rateOverTime": const(20)}, shape={"enabled": False},
                renderer={"type": "Billboard", "texture": "", "blendMode": "Alpha", "sortMode": "None"}),
        # 縁の紫の光(Additive)
        emitter("rim", maxParticles=4,
                initial={"lifetime": const(0.2), "speed": const(0), "size": const(r * 4.2), "color": color_value(glow(color, 0.2), 0.45)},
                emission={"rateOverTime": const(20)}, shape={"enabled": False}),
        # まわりに漂う粒
        emitter("motes", simulationSpace="World", maxParticles=32,
                initial={"lifetime": between(0.4, 0.7), "speed": between(0.1, 0.5), "size": const(r * 0.3), "color": color_value(glow(color, 0.5))},
                emission={"rateOverTime": const(40)}, shape={"type": "Sphere", "radius": r * 1.3, "radiusThickness": 0.2},
                colorOverLifetime={"enabled": True, "gradient": gradient([(0.0, (1, 1, 1)), (1.0, (1, 1, 1))], [(0.0, 1.0), (1.0, 0.0)])}),
    ])


def darkorb_cast(magic, color):
    return particle("DarkOrb_Cast", [
        burst("motes", 10, between(0.2, 0.35), between(0.5, 1.5), const(0.16), glow(color, 0.5), {"type": "Sphere", "radius": 0.15}),
        flash("glow", 0.8, 0.25, color),
    ])


def darkorb_hit(magic, color):
    r = magic["radius"]
    return particle("DarkOrb_Hit", [
        burst("ring", 20, between(0.4, 0.55), between(3.0, 3.6), const(0.22), glow(color, 0.4), {"type": "Circle", "radius": 0.1, "radiusThickness": 0.0}),
        flash("pulse", r * 6.0, 0.3, color),
        burst("dust", 10, between(0.3, 0.5), between(0.5, 2.0), const(0.14), glow(color, 0.5), {"type": "Sphere", "radius": 0.1}),
    ])


FAN_HEIGHT = 0.9   # 扇の高さ(area の足元の位置からの高さ。胸のあたり)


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


def windcutter_cast(magic, color):
    return particle("WindCutter_Cast", [
        burst("flakes", 6, between(0.15, 0.25), between(3.0, 5.0), const(0.14), (0.85, 1.0, 0.9), {"type": "Cone", "angle": 15, "radius": 0.03},
              rotation=[90, 0, 0]),
    ])


def windcutter_area(magic, color):
    streak = {"type": "StretchedBillboard", "lengthScale": 2.5, "speedScale": 0.03}
    return particle("WindCutter_Area", fan_rays("ray", magic, 7, 3.0, 0.3, 4, const(0.22), (0.75, 1.0, 0.8), (0.0, 0.08), renderer=streak,
                                                grad=gradient([(0.0, (1, 1, 1)), (1.0, color)], [(0.0, 1.0), (1.0, 0.0)])))


def thunder_cast(magic, color):
    return particle("Thunder_Cast", [
        flash("flash", 0.9, 0.15, (1.0, 0.95, 0.5)),
        burst("sparks", 8, between(0.1, 0.2), between(2.0, 5.0), const(0.1), (1.0, 0.95, 0.6), {"type": "Sphere", "radius": 0.05}),
    ])


def thunder_area(magic, color):
    bolt = {"type": "StretchedBillboard", "lengthScale": 4.0, "speedScale": 0.02}
    # 0.12 秒の間に 3 回ちらつく。先端に閃光
    rays = fan_rays("bolt", magic, 5, 1.5, 0.1, 3, const(0.18), (1.0, 0.95, 0.45), (0.0, 0.05, 0.1), renderer=bolt,
                    grad=gradient([(0.0, (1, 1, 1)), (1.0, color)], [(0.0, 1.0), (1.0, 0.0)]))
    tip = burst("tip", 1, const(0.15), const(0), const(1.4), (1.0, 0.95, 0.5), {"enabled": False}, space="Local",
                local_pos=[0, FAN_HEIGHT, magic["range"]], delay=0.08, fade=False)
    tip["colorOverLifetime"] = {"enabled": True, "gradient": gradient([(0.0, (1, 1, 1)), (1.0, (1, 1, 1))], [(0.0, 1.0), (1.0, 0.0)])}
    return particle("Thunder_Area", rays + [tip])


def holy_cast(magic, color):
    return particle("Holy_Cast", [
        burst("motes", 10, between(0.25, 0.4), between(0.3, 1.2), const(0.14), (1.0, 0.95, 0.75), {"type": "Sphere", "radius": 0.12}, gravity=-0.3),
        flash("glow", 0.7, 0.25, (1.0, 0.95, 0.75)),
    ])


def holy_area(magic, color):
    r = magic["range"]
    gold = (1.0, 0.93, 0.7)
    return particle("Holy_Area", [
        # 床と平行に広がる粒の輪(Circle は XZ 面に出る)。0.5 秒で range へ届く
        burst("ring", 64, const(0.5), const(r / 0.5), const(0.22), gold, {"type": "Circle", "radius": 0.15, "radiusThickness": 0.0},
              local_pos=[0, 0.3, 0], duration=0.1),
        # 少し遅れて、輪の内側から白金の粒が昇る
        burst("rise", 40, between(0.5, 0.8), const(0), const(0.16), gold, {"type": "Circle", "radius": r * 0.85, "radiusThickness": 1.0},
              local_pos=[0, 0.1, 0], delay=0.1,
              grad=gradient([(0.0, (1, 1, 1)), (1.0, gold)], [(0.0, 0.0), (0.2, 1.0), (1.0, 0.0)])),
        flash("flash", r * 0.9, 0.3, (1.0, 0.95, 0.8)),
    ])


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


# ---- 入出力 -----------------------------------------------------------------

def load_json(path):
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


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
        text = json.dumps(data, ensure_ascii=False, indent=1) + "\n"
        files["%s_%s.particle" % (magic_id, kind)] = text
    return files


def max_particle_lifetime(e):
    life = e.get("initial", {}).get("lifetime", {})
    if life.get("mode") == "TwoConstants":
        return life["max"]
    return life.get("constant", 5.0)


def check():
    errors = []
    files = render_all()
    # 1. 生成物が最新か
    for name, text in files.items():
        path = os.path.join(OUT, name)
        if not os.path.exists(path):
            errors.append("生成物がありません: %s(スクリプトを実行してください)" % name)
            continue
        with open(path, "r", encoding="utf-8", newline="") as f:
            if f.read() != text:
                errors.append("生成物が古い: %s(スクリプトを実行し直してください)" % name)
    # 2. fx.file が存在するか、lifetime が粒子の消えるまでの時間以上か
    magics = load_json(os.path.join(DATA, "Magic.json"))["magics"]
    for m in magics:
        for kind, fx in (m.get("fx") or {}).items():
            path = os.path.join(GAME, fx["file"].replace("/", os.sep))
            if not os.path.exists(path):
                errors.append("%s.fx.%s.file が存在しません: %s" % (m["id"], kind, fx["file"]))
                continue
            if "lifetime" not in fx:
                continue
            data = load_json(path)
            need = 0.0
            for e in data["emitters"]:
                need = max(need, e.get("startDelay", 0.0) + e.get("duration", 5.0) + max_particle_lifetime(e))
            if fx["lifetime"] + 1e-6 < need:
                errors.append("%s.fx.%s.lifetime=%s は粒子が消えるまでの %.2f 秒より短い" % (m["id"], kind, fx["lifetime"], need))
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
