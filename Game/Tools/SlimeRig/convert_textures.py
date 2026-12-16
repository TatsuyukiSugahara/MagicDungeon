#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
スライムのモデル(生成 AI。Meshy の書き出し)のテクスチャを、エンジンの約束に直す(09 §14 段 6。WitchRig/convert_textures.py と同じ形)。

  uv run --with pillow python Game/Tools/SlimeRig/convert_textures.py
  uv run --with pillow python Game/Tools/SlimeRig/convert_textures.py --check

入力(Assets/modelData/Slime/):
  slime_metallic.png・slime_roughness.png(グレースケール)
  slime_normal_gl.png(法線マップ。OpenGL 形式 = 画像の上が +v)
出力(同じフォルダ):
  slime_mr.png     … R = metallic × METALLIC_SCALE・G = roughness・B = 0(エンジンの metallic/roughness マップの並び。
                     Meshy の slime_metallic_roughness_gltf.png は glTF の並び(G = roughness・B = metallic・R = 255)なので使わない)
  slime_normal.png … slime_normal_gl.png の G を反転した DirectX 形式(画像の下が +v。
                     インスタンス描画のライティング設計 §9.2 の約束)
--check は書き出さず、作り直した画素と書き出した PNG を比べる(PNG の圧縮のバイト列は比べない)。
乱数は使わない。依存は Pillow だけ。
"""
import argparse
from pathlib import Path
import sys

from PIL import Image

HERE = Path(__file__).resolve().parent
SLIME = HERE.parent.parent / "Assets" / "modelData" / "Slime"

# 金属度に掛ける倍率。トゥーンの金属のハイライトは metallic × 強さ(ダンジョン全体で 10。宝箱と共通)なので、
# 魔女(09 §12 G4b。2026-12-14 にユーザーが 0.3 を選んだ)と同じ値にそろえる
METALLIC_SCALE = 0.3


def make_mr():
    """metallic と roughness のグレースケールを、R = metallic × METALLIC_SCALE・G = roughness・B = 0 にまとめる"""
    with Image.open(SLIME / "slime_metallic.png") as metallic, Image.open(SLIME / "slime_roughness.png") as roughness:
        m = metallic.convert("L").point(lambda v: int(round(v * METALLIC_SCALE)))
        r = roughness.convert("L")
        if m.size != r.size:
            raise ValueError("metallic と roughness の大きさが違います: %s / %s" % (m.size, r.size))
        zero = Image.new("L", m.size, 0)
        return Image.merge("RGB", (m, r, zero))


def make_normal():
    """OpenGL 形式の法線マップの G を反転して DirectX 形式にする(R・B はそのまま)"""
    with Image.open(SLIME / "slime_normal_gl.png") as normal:
        r, g, b = normal.convert("RGB").split()
        return Image.merge("RGB", (r, g.point(lambda v: 255 - v), b))


def render_all():
    return {"slime_mr.png": make_mr(), "slime_normal.png": make_normal()}


def main():
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--check", action="store_true", help="書き出した PNG が作り直した画素と同じか確かめる(書き出さない)")
    args = parser.parse_args()
    try:
        files = render_all()
        if args.check:
            errors = []
            for name, expected in files.items():
                path = SLIME / name
                if not path.is_file():
                    errors.append("生成物がありません: " + name)
                    continue
                with Image.open(path) as actual:
                    if (actual.format != "PNG" or actual.mode != "RGB" or actual.size != expected.size
                            or actual.tobytes() != expected.tobytes()):
                        errors.append("画像の形式・大きさ・画素が一致しません: " + name)
            for error in errors:
                print("不合格: " + error)
            print("%d ファイルを確認、%d 件の問題" % (len(files), len(errors)))
            return 1 if errors else 0
        for name, image in files.items():
            image.save(SLIME / name, format="PNG")
            print("書き出しました: " + name)
        return 0
    except (OSError, ValueError) as error:
        print("失敗: %s" % error)
        return 1


if __name__ == "__main__":
    sys.exit(main())
