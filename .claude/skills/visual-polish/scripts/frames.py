#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
連続フレームを見るための道具(visual-polish スキル)。Pillow を使う。

  frames.py sheet 出力.png [--crop 左,上,右,下] [--zoom 倍率] [--cols 列数] 画像...   切り出して拡大し、番号を付けて並べる
  frames.py diff [--crop 左,上,右,下] 画像...                                      隣のフレームとの差(輝度の平均)を出す
"""
import argparse
import os
import sys

from PIL import Image, ImageChops, ImageDraw, ImageStat

# diff で「跳ね」とみなす条件: 前後の差がどちらもこれ以上で、1 枚飛ばした差がその半分未満(1 枚だけ違い、すぐ戻る)
SPIKE_MIN = 1.0


def load(path, crop):
    image = Image.open(path).convert("RGB")
    return image.crop(crop) if crop else image


def mean_diff(a, b):
    return ImageStat.Stat(ImageChops.difference(a, b).convert("L")).mean[0]


def make_sheet(args):
    cells = [load(p, args.crop) for p in args.images]
    w = max(1, round(cells[0].width * args.zoom))
    h = max(1, round(cells[0].height * args.zoom))
    rows = (len(cells) + args.cols - 1) // args.cols
    sheet = Image.new("RGB", (w * args.cols, h * rows))
    draw = ImageDraw.Draw(sheet)
    # 拡大は補間せず、画素をそのまま見せる(補間すると、縁の乱れが隠れる)
    method = Image.NEAREST if args.zoom >= 1.0 else Image.LANCZOS
    for i, cell in enumerate(cells):
        x, y = w * (i % args.cols), h * (i // args.cols)
        sheet.paste(cell.resize((w, h), method), (x, y))
        label = os.path.splitext(os.path.basename(args.images[i]))[0]
        draw.rectangle([x, y, x + draw.textlength(label) + 6, y + 13], fill=(0, 0, 0))
        draw.text((x + 3, y + 1), label, fill=(255, 255, 0))
    sheet.save(args.output)
    print("wrote %s (%dx%d)" % (args.output, sheet.width, sheet.height))


def print_diff(args):
    cells = [load(p, args.crop) for p in args.images]
    steps = [mean_diff(a, b) for a, b in zip(cells, cells[1:])]
    for i, value in enumerate(steps):
        spike = ""
        if i + 1 < len(steps) and min(value, steps[i + 1]) >= SPIKE_MIN:
            if mean_diff(cells[i], cells[i + 2]) < 0.5 * min(value, steps[i + 1]):
                spike = "  <- このフレームだけ違う(ちらつき・抜けの候補)"
        print("%-28s %7.3f%s" % (os.path.basename(args.images[i + 1]), value, spike))


def parse_crop(text):
    values = tuple(int(v) for v in text.split(","))
    if len(values) != 4:
        raise argparse.ArgumentTypeError("左,上,右,下 の 4 つで書く")
    return values


def main():
    # Windows の端末でも日本語が化けないようにする
    sys.stdout.reconfigure(encoding="utf-8")
    parser = argparse.ArgumentParser(description="連続フレームを並べる・差を出す")
    commands = parser.add_subparsers(dest="command", required=True)
    sheet = commands.add_parser("sheet")
    sheet.add_argument("output")
    sheet.add_argument("--zoom", type=float, default=1.0)
    sheet.add_argument("--cols", type=int, default=4)
    diff = commands.add_parser("diff")
    for command in (sheet, diff):
        command.add_argument("--crop", type=parse_crop)
        command.add_argument("images", nargs="+")
    args = parser.parse_args()
    make_sheet(args) if args.command == "sheet" else print_diff(args)


if __name__ == "__main__":
    main()
