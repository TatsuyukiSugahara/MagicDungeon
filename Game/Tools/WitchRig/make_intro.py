# -*- coding: utf-8 -*-
"""
開始の演出(13)で、魔女が極大魔法を撃つアニメだけを持つ FBX を書き出す。

  "C:/Program Files/Blender Foundation/Blender 4.5/blender.exe" -b --python Game/Tools/WitchRig/make_intro.py -- [--preview <フォルダ>]

入力: rig_witch.py と同じ(witch.fbx)。骨組みと書き出しの設定、骨の確かめ方は make_dodge.py と同じ
出力: Game/Assets/modelData/Witch/witch_intro.fbx(アニメ GrandCast)。ゲームは体を witch_rigged.fbx から読み、ここからはアニメだけを使う

流れ(30 コマ/秒): 0〜9 右腕を高く掲げる → 〜47 掲げたまま力をためる(体が少しずつ反る)→ 〜52 引き絞って静止 → 56 前へ振り下ろして放つ → 残心。
後ろのカメラから見えるよう、腕は体の外へ出す。コマの時刻は TitleIntro.cpp の CAST_START と合わせる(放つコマ RELEASE が発射)。
最後に、放つまでの右手の位置を表示する(TitleIntro.cpp の HAND_* と AIM_* に使う)。
"""
import bpy, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path.insert(0, HERE)
import make_dodge as dodge
import rig_witch as witch
from rig_witch import K, combat_keys, keyed

witch.DST = os.path.join(witch.WITCH_DIR, "witch_intro.fbx")

FRAMES  = 78
RELEASE = 56


def pose_grand_cast(b, f, P):
    combat_keys(b, f, [
        # 体: 掲げながら左へひねって反り、放つときに右肩を前へ突き出す
        ("Hips",  1, [(0, 0), (9, 10), (47, 14), (52, 18), (56, -12), (64, -10), (P, 0)]),
        ("Spine", 0, [(0, 0), (9, 3), (47, 5), (52, 9), (56, -16), (64, -12), (P, 0)]),
        ("Chest", 0, [(0, 0), (9, 2), (47, 4), (52, 7), (56, -8), (64, -6), (P, 0)]),
        ("Chest", 1, [(0, 0), (9, 10), (47, 14), (52, 20), (56, -18), (64, -14), (P, 0)]),
        ("Head", 0, [(0, 0), (9, -4), (47, -4), (52, -8), (56, 12), (64, 8), (P, 0)]),
        ("Head",  1, [(0, 0), (9, -8), (52, -14), (56, 12), (64, 8), (P, 0)]),
        # 右腕: 高く外へ掲げる。放つときは前へまっすぐ
        ("UpperArm.R", 0, [(0, 0), (4, 64), (9, 130), (12, 124), (47, 128), (52, 138), (56, 84), (64, 78), (P, 0)]),
        ("UpperArm.R", 2, [(0, 0), (4, 6), (9, 16), (47, 14), (52, 22), (56, 4), (64, 4), (P, 0)]),
        ("UpperArm.R", 1, [(0, 0), (4, 34), (9, 62), (47, 60), (52, 62), (56, 0), (P, 0)]),
        ("LowerArm.R", 0, [(0, 0), (4, 48), (9, 4), (12, 10), (47, 6), (52, 22), (56, 4), (64, 12), (P, 0)]),
        ("Hand.R",     0, [(0, 0), (9, -18), (47, -22), (52, -8), (56, -26), (64, -18), (P, 0)]),
        # 左腕: 低く外へ開いて釣り合いを取り、放つときに後ろへ引く
        ("UpperArm.L", 0, [(0, 0), (9, 14), (47, 20), (52, 26), (56, -34), (64, -28), (P, 0)]),
        ("UpperArm.L", 2, [(0, 0), (9, 40), (47, 46), (52, 42), (56, 30), (64, 26), (P, 0)]),
        ("LowerArm.L", 0, [(0, 0), (9, 26), (47, 30), (52, 40), (56, 18), (64, 18), (P, 0)]),
        # 脚: 肩幅に開いて踏ん張り、放つときに左足へ乗る
        ("UpperLeg.L", 0, [(0, 0), (9, 14), (47, 16), (52, 12), (56, 30), (64, 26), (P, 0)]),
        ("LowerLeg.L", 0, [(0, 0), (9, -16), (47, -20), (52, -16), (56, -36), (64, -30), (P, 0)]),
        ("Foot.L",     0, [(0, 0), (9, 4), (56, 8), (P, 0)]),
        ("UpperLeg.R", 0, [(0, 0), (9, -12), (47, -14), (52, -16), (56, -24), (64, -20), (P, 0)]),
        ("LowerLeg.R", 0, [(0, 0), (9, -8), (47, -12), (52, -16), (56, -10), (64, -10), (P, 0)]),
        ("Foot.R",     0, [(0, 0), (9, 12), (47, 14), (56, 24), (P, 0)]),
    ])
    b["Hips"].location.y = K * keyed(f, [(0, 0), (9, -.030), (47, -.040), (52, -.060), (56, -.085), (64, -.070), (P, 0)])


def animate(arm):
    bpy.context.scene.render.fps = witch.FPS
    bpy.context.scene.render.fps_base = 1.0
    act = witch.make_action(arm, "GrandCast", FRAMES, pose_grand_cast)
    for f in (9, 30, 47, 52, 55, RELEASE, 60):
        bpy.context.scene.frame_set(f + 1)
        p = arm.matrix_world @ arm.pose.bones["Hand.R"].tail
        # Blender の +Y が魔女の前、+Z が上。後ろから見て右が +X(ゲームの右も同じ)
        print("[intro] frame=%d hand forward=%.3f right=%.3f up=%.3f" % (f, p.y, p.x, p.z))
    bpy.context.scene.frame_set(1)   # 書き出す静止の姿勢は、今のコマの姿勢になる
    return [act]


def render_anim(mesh, arm, out, acts):
    os.makedirs(out, exist_ok=True)
    cam = witch.setup_preview_scene(mesh)
    cam.data.ortho_scale = 2.5
    for f in (0, 4, 9, 30, 52, 54, RELEASE, 62, 70):
        bpy.context.scene.frame_set(f + 1)
        witch.render_from(cam, (0, -4, 0.4), os.path.join(out, "back_%02d.png" % f))
        witch.render_from(cam, (4, 0, 0), os.path.join(out, "side_%02d.png" % f))


if __name__ == "__main__":
    witch.animate = animate
    witch.render_anim = render_anim
    witch.main()
    dodge.check()
