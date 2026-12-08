#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
魔法のエフェクト(.particle)を生成する(Game/Design/MagicDungeon/06_魔法エフェクト設計.md §4)。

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


# (魔法 ID, 種類) → recipe。fx に使うファイル名は 03 §2.1 の <魔法ID>_<Cast|Body|Hit|Area>.particle
RECIPES = {
    ("FireBall", "Body"): fireball_body,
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
