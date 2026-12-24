#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
タイトルのロゴ md_title_logo.png(1536x320)、「PRESS START」md_title_press.png(512x64)、
画面の上下の帯 md_band_fade.png(4x256)、「PRESS START」の後ろの帯 md_title_press_bg.png(1024x128)を描く(Game/Docs/11_UI改装設計.md §16.2)。Pillow を使う。

  uv run --with pillow python Game/Tools/GenerateTitleLogo.py
  (uv が無ければ、Pillow を入れた Python で python Game/Tools/GenerateTitleLogo.py)

フォントは Game/Tools/Fonts/Cinzel[wght].ttf(SIL Open Font License。全文は同じフォルダの OFL_Cinzel.txt)。
乱数は使わず、再実行で同じバイト列になる。
"""
import os

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
GAME = os.path.dirname(HERE)
FONT = os.path.join(HERE, "Fonts", "Cinzel[wght].ttf")
OUT_DIR = os.path.join(GAME, "Assets", "MagicDungeon", "UI")

LOGO_W, LOGO_H = 1536, 320
PRESS_W, PRESS_H = 512, 64
BAND_W, BAND_H = 4, 256

LOGO_TEXT = "MAGIC DUNGEON"
LOGO_WEIGHT = 600
LOGO_TRACKING = 0.18        # 字間 [em]
LOGO_MARGIN = 48            # 左右の余白 [px]
LOGO_BASELINE = 196         # 文字の下端(ベースライン)の y [px]
LOGO_TOP = (244, 236, 220)
LOGO_BOTTOM = (196, 170, 120)

LINE_Y = 244                # 文字の下の細い線の y [px]
LINE_RATIO = 0.70           # 線の幅(文字の幅に対する割合)
BRASS = (176, 138, 74)
RED = (200, 55, 30)
DIAMOND = 7                 # 菱形の半径 [px]
DIAMOND_GAP = 6             # 菱形の左右で線を切る幅 [px]

PRESS_TEXT = "PRESS START"
PRESS_WEIGHT = 400
PRESS_TRACKING = 0.30
PRESS_CAP = 34              # 文字の高さ [px]
PRESS_COLOR = (236, 230, 218)

BAND_TOP_ALPHA = 0.85

PRESS_BG_W, PRESS_BG_H = 1024, 128
PRESS_BG_ALPHA = 0.78       # 中央の黒の不透明度
PRESS_BG_FLAT = 0.30        # 横方向で不透明なまま保つ幅(半幅に対する割合)
PRESS_BG_LINE_DY = 52       # 中央から上下の細い線までの距離 [px]
PRESS_BG_LINE_RATIO = 0.62  # 線の幅(画像の幅に対する割合)
PRESS_BG_LINE_ALPHA = 0.75


def load_font(size, weight):
    font = ImageFont.truetype(FONT, size)
    font.set_variation_by_axes([weight])
    return font


def cap_height(font):
    left, top, right, bottom = font.getbbox("M", anchor="ls")
    return -top


def tracked_width(font, text, tracking):
    size = font.size
    advance = sum(font.getlength(c) for c in text)
    return advance + tracking * size * (len(text) - 1)


def draw_tracked(mask, font, text, tracking, x, baseline):
    """1 文字ずつ字間を足して白で描く(mask は L)"""
    draw = ImageDraw.Draw(mask)
    for c in text:
        draw.text((x, baseline), c, fill=255, font=font, anchor="ls")
        x += font.getlength(c) + tracking * font.size


def text_mask(size, font, text, tracking, baseline):
    """中央揃えで描いた文字の L の画像と、文字の幅を返す"""
    mask = Image.new("L", size, 0)
    width = tracked_width(font, text, tracking)
    draw_tracked(mask, font, text, tracking, (size[0] - width) / 2.0, baseline)
    return mask, width


def vertical_gradient(size, top_color, bottom_color, y0, y1):
    """y0 で top_color、y1 で bottom_color の縦のグラデーション(RGB)"""
    w, h = size
    column = Image.new("RGB", (1, h))
    for y in range(h):
        t = min(1.0, max(0.0, (y - y0) / float(y1 - y0)))
        column.putpixel((0, y), tuple(round(a + (b - a) * t) for a, b in zip(top_color, bottom_color)))
    return column.resize((w, h), Image.NEAREST)


def shadow_layer(mask, radius, strength, offset_y):
    """ぼかした黒い影(RGBA)"""
    blurred = mask.filter(ImageFilter.GaussianBlur(radius))
    alpha = blurred.point(lambda v: round(v * strength))
    shadow = Image.new("RGBA", mask.size, (0, 0, 0, 0))
    shadow.putalpha(ImageChops.offset(alpha, 0, offset_y))
    return shadow


def fit_logo_font():
    """幅が余白の内側に収まる一番大きいサイズ"""
    size = 200
    while size > 10:
        font = load_font(size, LOGO_WEIGHT)
        if tracked_width(font, LOGO_TEXT, LOGO_TRACKING) <= LOGO_W - 2 * LOGO_MARGIN:
            return font
        size -= 1
    return load_font(size, LOGO_WEIGHT)


def make_logo():
    font = fit_logo_font()
    size = (LOGO_W, LOGO_H)
    mask, width = text_mask(size, font, LOGO_TEXT, LOGO_TRACKING, LOGO_BASELINE)
    cap = cap_height(font)

    image = Image.new("RGBA", size, (0, 0, 0, 0))
    image.alpha_composite(shadow_layer(mask, 6, 0.60, 4))

    fill = vertical_gradient(size, LOGO_TOP, LOGO_BOTTOM, LOGO_BASELINE - cap, LOGO_BASELINE).convert("RGBA")
    fill.putalpha(mask)
    image.alpha_composite(fill)

    # 文字の下の細い線(両端へ透明に消える)。中央は菱形のために切る
    line = Image.new("RGBA", size, (0, 0, 0, 0))
    half = width * LINE_RATIO / 2.0
    cx = LOGO_W / 2.0
    for x in range(LOGO_W):
        d = abs(x + 0.5 - cx)
        if d > half or d < DIAMOND + DIAMOND_GAP:
            continue
        t = d / half
        alpha = round(255 * (1.0 - t * t))
        line.putpixel((x, LINE_Y), BRASS + (alpha,))
    image.alpha_composite(line)

    # 中央の赤い菱形(4 倍で描いて縮め、縁を滑らかにする)
    ss = 4
    r = DIAMOND * ss
    big = Image.new("RGBA", (2 * r + ss, 2 * r + ss), (0, 0, 0, 0))
    c = r + ss / 2.0
    ImageDraw.Draw(big).polygon([(c, c - r), (c + r, c), (c, c + r), (c - r, c)], fill=RED + (255,))
    small = big.resize((big.width // ss, big.height // ss), Image.LANCZOS)
    image.alpha_composite(small, (round(cx - small.width / 2.0), round(LINE_Y + 0.5 - small.height / 2.0)))

    return image, font.size, cap, width


def fit_press_font():
    size = 20
    while cap_height(load_font(size + 1, PRESS_WEIGHT)) <= PRESS_CAP:
        size += 1
    return load_font(size, PRESS_WEIGHT)


def make_press():
    font = fit_press_font()
    size = (PRESS_W, PRESS_H)
    cap = cap_height(font)
    baseline = round((PRESS_H + cap) / 2.0)
    mask, width = text_mask(size, font, PRESS_TEXT, PRESS_TRACKING, baseline)

    image = Image.new("RGBA", size, (0, 0, 0, 0))
    image.alpha_composite(shadow_layer(mask, 3, 0.45, 2))
    fill = Image.new("RGBA", size, PRESS_COLOR + (255,))
    fill.putalpha(mask)
    image.alpha_composite(fill)
    return image, font.size, cap, width


def make_band():
    image = Image.new("RGBA", (BAND_W, BAND_H), (0, 0, 0, 0))
    for y in range(BAND_H):
        t = y / float(BAND_H - 1)
        alpha = round(255 * BAND_TOP_ALPHA * (1.0 - t) ** 1.6)
        for x in range(BAND_W):
            image.putpixel((x, y), (0, 0, 0, alpha))
    return image


def smoothstep(t):
    t = min(1.0, max(0.0, t))
    return t * t * (3.0 - 2.0 * t)


def make_press_bg():
    """「PRESS START」の後ろの帯: 中央が濃く、左右と上下へ消える黒に、両端へ消える真鍮の細い線を上下に引く"""
    w, h = PRESS_BG_W, PRESS_BG_H
    cx, cy = w / 2.0, h / 2.0
    image = Image.new("RGBA", (w, h), (0, 0, 0, 0))

    # 黒の帯(横と縦の減衰の積)
    for y in range(h):
        v = abs(y + 0.5 - cy) / cy
        vfade = 1.0 - smoothstep((v - 0.35) / 0.65)
        for x in range(w):
            u = abs(x + 0.5 - cx) / cx
            hfade = 1.0 - smoothstep((u - PRESS_BG_FLAT) / (1.0 - PRESS_BG_FLAT))
            image.putpixel((x, y), (0, 0, 0, round(255 * PRESS_BG_ALPHA * hfade * vfade)))

    # 上下の細い線(両端へ透明に消える)
    line = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    half = w * PRESS_BG_LINE_RATIO / 2.0
    for x in range(w):
        d = abs(x + 0.5 - cx)
        if d > half:
            continue
        t = d / half
        alpha = round(255 * PRESS_BG_LINE_ALPHA * (1.0 - t * t))
        for y in (round(cy - PRESS_BG_LINE_DY), round(cy + PRESS_BG_LINE_DY) - 1):
            line.putpixel((x, y), BRASS + (alpha,))
    image.alpha_composite(line)
    return image


def main():
    os.makedirs(OUT_DIR, exist_ok=True)

    logo, logo_size, logo_cap, logo_width = make_logo()
    logo.save(os.path.join(OUT_DIR, "md_title_logo.png"), optimize=False)
    print("md_title_logo.png  font=%d cap=%d width=%.0f" % (logo_size, logo_cap, logo_width))

    press, press_size, press_cap, press_width = make_press()
    press.save(os.path.join(OUT_DIR, "md_title_press.png"), optimize=False)
    print("md_title_press.png font=%d cap=%d width=%.0f" % (press_size, press_cap, press_width))

    make_band().save(os.path.join(OUT_DIR, "md_band_fade.png"), optimize=False)
    print("md_band_fade.png")

    make_press_bg().save(os.path.join(OUT_DIR, "md_title_press_bg.png"), optimize=False)
    print("md_title_press_bg.png")


if __name__ == "__main__":
    main()
