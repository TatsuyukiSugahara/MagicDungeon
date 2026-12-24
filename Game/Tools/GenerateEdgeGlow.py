#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
ジャスト回避のとき画面の縁に出す光の画像を作る(Game/Docs/12_回避設計.md §2.3・§3)。

  python Game/Tools/GenerateEdgeGlow.py   # Game/Assets/MagicDungeon/UI/md_edge_glow.png へ書き出す

白(RGB = 1)で、形は透明度だけで表す(色は Hud.screen.json の color で付ける)。画面いっぱいに引き伸ばすので小さく作る。
乱数を使わないので、再実行しても同じ画像になる。
"""
import os

from PngWriter import GAME, write_png

W, H = 480, 270
DEPTH = 0.34     # 光が届く深さ(画面の高さに対する割合)


def shade(x, y):
    # 上下左右の縁からの近さ(1 = 縁)を重ね、角ほど濃くする
    def near(d):
        return max(0.0, 1.0 - d / (H * DEPTH)) ** 2.0
    a, b = near(min(x, W - x)), near(min(y, H - y))
    return 255.0, 255.0, 255.0, 255.0 * (a + b - a * b)


if __name__ == "__main__":
    write_png(os.path.join(GAME, "Assets", "MagicDungeon", "UI", "md_edge_glow.png"), W, H, shade)
