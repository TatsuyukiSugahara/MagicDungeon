#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
UI の部品の画像(ゲージの地と枠・ウィンドウ・ボタン・レベルの丸)を描く(Game/Docs/11_UI改装設計.md §3)。

  uv run --with pillow python Game/Tools/GenerateUiFrames.py   # Game/Assets/MagicDungeon/UI/ へ 6 枚書き出す

  md_bar_back.png / md_bar_frame.png / md_window.png / md_button.png / md_button_sel.png / md_level.png

面取りした多角形(丸だけ円)の縁からの内向きの距離で、真鍮の 2 本線(外 3 px・間 1 px・内 1 px)と地を塗り分ける。
線の陰影は最寄りの辺の向きで決める(上辺 +20%、下辺 -25%、横は 0。斜めの面取りは間を補間)。
辺の中央は一方向に同じ並びなので、9 スライスで伸ばしても模様が崩れない。
地は一様な色(革のむらは 9 スライスで伸ばすとまだらに見えるため付けない。NOISE_AMP で復活できる)。縁は 6 倍で描いて縮めてなめらかにする。
乱数の種と PNG の書き出し(メタデータ無し)を固定しているので、再実行しても同じバイト列になる。
"""
import math
import os
import random

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
GAME = os.path.dirname(HERE)
OUT_DIR = os.path.join(GAME, "Assets", "MagicDungeon", "UI")

SS = 6  # スーパーサンプリングの倍率

# 色(設計書 §3.1)
BRASS_LINE = (176, 138, 74)
BRASS_FILL = (160, 124, 64)
GROUND = (20, 18, 16)
GAP = (7, 6, 5)  # 2 本線の間の溝

# 線の幅(内向きの距離 [px])
OUTER_W = 3.0
GAP_W = 1.0
INNER_W = 1.0
LINES_END = OUTER_W + GAP_W + INNER_W

NOISE_AMP = 0.0      # 革のむら(明るさの割合)。伸ばすと四角いまだらに見えるので使わない(地は一様な色)
NOISE_CELL = 8.0     # むらの 1 マス [px]。低周波にして伸ばしても細かくならないようにする
SQRT2 = math.sqrt(2.0)


class Noise:
    """固定の種の低周波むら(格子の値を双一次補間)。値は -1〜1"""

    def __init__(self, seed, w, h):
        rnd = random.Random(seed)
        self.nx = int(w / NOISE_CELL) + 3
        self.ny = int(h / NOISE_CELL) + 3
        self.v = [[rnd.uniform(-1.0, 1.0) for _ in range(self.nx)] for _ in range(self.ny)]

    def at(self, x, y):
        fx = x / NOISE_CELL
        fy = y / NOISE_CELL
        ix = int(fx)
        iy = int(fy)
        tx = fx - ix
        ty = fy - iy
        tx = tx * tx * (3 - 2 * tx)
        ty = ty * ty * (3 - 2 * ty)
        a = self.v[iy][ix] * (1 - tx) + self.v[iy][ix + 1] * tx
        b = self.v[iy + 1][ix] * (1 - tx) + self.v[iy + 1][ix + 1] * tx
        return a * (1 - ty) + b * ty


def chamfer_inset(x, y, w, h, c):
    """面取りした長方形の内側への距離と、最寄りの辺の内向き法線の y 成分(下向きが正)を返す"""
    best = x
    ny = 0.0
    d = w - x
    if d < best:
        best, ny = d, 0.0
    d = y
    if d < best:
        best, ny = d, 1.0
    d = h - y
    if d < best:
        best, ny = d, -1.0
    r = 1.0 / SQRT2
    d = (x + y - c) * r
    if d < best:
        best, ny = d, r
    d = ((w - x) + y - c) * r
    if d < best:
        best, ny = d, r
    d = (x + (h - y) - c) * r
    if d < best:
        best, ny = d, -r
    d = ((w - x) + (h - y) - c) * r
    if d < best:
        best, ny = d, -r
    return best, ny


def circle_inset(x, y, w, h):
    """円の内側への距離と、内向き法線の y 成分"""
    cx = w * 0.5
    cy = h * 0.5
    dx = x - cx
    dy = y - cy
    r = math.hypot(dx, dy)
    ny = -dy / r if r > 1e-9 else 0.0
    return cx - r, ny


def shade(ny):
    """辺の向きによる明るさの増減(上辺 +20%、下辺 -25%)"""
    return 0.20 * ny if ny > 0 else 0.25 * ny


def scale(color, k):
    return tuple(max(0, min(255, int(round(c * k)))) for c in color)


def line_color(d, ny):
    """線の帯(0 <= d < LINES_END)の色。溝は GAP。帯の中は外が少し明るく内が少し暗い弱い面取り"""
    if OUTER_W <= d < OUTER_W + GAP_W:
        return GAP
    k = 1.0 + shade(ny)
    if d < OUTER_W:
        k *= 1.06 if d < 1.0 else (0.96 if d >= 2.0 else 1.0)
    return scale(BRASS_LINE, k)


def render(name, w, h, kind, chamfer=0.0, fill=None, fill_alpha=1.0, lines=True,
           fill_inset=0.0, gap_alpha=1.0, gradient=0.0, seed=0):
    """
    kind: "rect"(面取りの長方形)か "circle"。
    fill: 地の色(None なら塗らない)。lines: 真鍮の 2 本線を描くか。
    fill_inset: 地を塗り始める内側への距離(線を描かない地だけの画像用)。
    gap_alpha: 溝の不透明度。gradient: 地の上下の明るさの傾き(上 +、下 -)。
    """
    noise = Noise(seed, w, h)
    big = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    px = big.load()
    for j in range(h * SS):
        y = (j + 0.5) / SS
        for i in range(w * SS):
            x = (i + 0.5) / SS
            if kind == "circle":
                d, ny = circle_inset(x, y, w, h)
            else:
                d, ny = chamfer_inset(x, y, w, h, chamfer)
            if d < 0:
                continue
            if lines and d < LINES_END:
                # 2 本線の帯。内側の線は OUTER_W + GAP_W から LINES_END
                if d < OUTER_W or d >= OUTER_W + GAP_W:
                    r, g, b = line_color(d, ny)
                    px[i, j] = (r, g, b, 255)
                    continue
                # 溝
                if fill is None:
                    a = int(round(255 * gap_alpha))
                    px[i, j] = GAP + (a,)
                else:
                    px[i, j] = GAP + (int(round(255 * max(gap_alpha, fill_alpha))),)
                continue
            if fill is None or d < fill_inset:
                continue
            k = 1.0 + NOISE_AMP * noise.at(x, y) + gradient * (0.5 - y / h) * 2.0
            r, g, b = scale(fill, k)
            px[i, j] = (r, g, b, int(round(255 * fill_alpha)))
    # 透明度つき平均(縁で色が暗くならないよう、事前乗算の形で縮める)
    small = big.convert("RGBa").resize((w, h), Image.BOX).convert("RGBA")
    path = os.path.join(OUT_DIR, name)
    small.save(path, format="PNG")
    print("wrote", path)


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    # ゲージの地: 線は描かず、枠の外線(3 px)の下に潜る分だけ内側から塗る
    render("md_bar_back.png", 64, 32, "rect", chamfer=8, fill=GROUND, lines=False,
           fill_inset=2.0, seed=101)
    # ゲージの枠: 中は透明。溝は半透明の暗色
    render("md_bar_frame.png", 64, 32, "rect", chamfer=8, fill=None, gap_alpha=0.85, seed=102)
    # ウィンドウ: 地は 92% 不透明
    render("md_window.png", 128, 128, "rect", chamfer=14, fill=GROUND, fill_alpha=0.92, seed=103)
    # ボタン(通常)と選択中(地を真鍮色。上を少し明るく下を少し暗く)
    render("md_button.png", 96, 48, "rect", chamfer=8, fill=GROUND, seed=104)
    render("md_button_sel.png", 96, 48, "rect", chamfer=8, fill=BRASS_FILL, gradient=0.06, seed=105)
    # レベルの丸
    render("md_level.png", 128, 128, "circle", fill=GROUND, seed=106)


if __name__ == "__main__":
    main()
