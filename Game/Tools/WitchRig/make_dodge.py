# -*- coding: utf-8 -*-
"""
魔女の回避のアニメ(12 §3)だけを持つ FBX を書き出す。

  "C:/Program Files/Blender Foundation/Blender 4.5/blender.exe" -b --python Game/Tools/WitchRig/make_dodge.py -- [--preview <フォルダ>]

入力: rig_witch.py と同じ(witch.fbx)。骨組みと書き出しの設定も rig_witch.py のものをそのまま使う
出力: Game/Assets/modelData/Witch/witch_dodge.fbx(アニメ Dodge / BackStep)。ゲームは体を witch_rigged.fbx から読み、ここからはアニメだけを使う
体を作り直さない理由: rig_witch.py は Blender 5.2 で書いた物で、4.5 で流すと一部の頂点の重みが変わる。
最後に、骨の名前・並び・静止の姿勢が witch_rigged.fbx と同じことを確かめ、違えば止まる(違うとアニメがずれる)。
"""
import bpy, math, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path.insert(0, HERE)
import rig_witch as witch
from rig_witch import K, combat_keys, keyed

BODY = witch.DST
witch.DST = os.path.join(witch.WITCH_DIR, "witch_dodge.fbx")

DODGE_FRAMES = 12      # 0.40 秒。体が進むのは 0.32 秒(Growth.json の dodge.duration)まで
MOVE_END = 9.6


def pose_dodge(b, f, P):
    """前へ低く滑り抜ける。右手で帽子を押さえ、左手は後ろへ流す。左足を前、右足を後ろへ大きく開く"""
    combat_keys(b, f, [
        ("Hips", 1, [(0, 0), (2, 16), (7, 18), (P, 0)]),
        ("Spine", 0, [(0, 0), (2, -26), (6, -30), (9, -14), (P, 0)]),
        ("Chest", 0, [(0, 0), (2, -10), (6, -12), (9, -6), (P, 0)]),
        ("Chest", 1, [(0, 0), (2, -8), (7, -10), (P, 0)]),
        ("Head", 0, [(0, 0), (2, 22), (6, 26), (9, 12), (P, 0)]),
        ("UpperLeg.L", 0, [(0, 0), (2, 52), (6, 58), (9, 34), (P, 0)]),
        ("LowerLeg.L", 0, [(0, 0), (2, -62), (6, -58), (9, -44), (P, 0)]),
        ("Foot.L", 0, [(0, 0), (2, 4), (6, -4), (9, 6), (P, 0)]),
        ("UpperLeg.R", 0, [(0, 0), (2, -30), (6, -38), (9, -20), (P, 0)]),
        ("LowerLeg.R", 0, [(0, 0), (2, -34), (6, -26), (9, -34), (P, 0)]),
        ("Foot.R", 0, [(0, 0), (2, 26), (6, 34), (9, 20), (P, 0)]),
        ("UpperArm.R", 0, [(0, 0), (2, 128), (7, 134), (10, 60), (P, 0)]),
        ("LowerArm.R", 0, [(0, 0), (2, 74), (7, 78), (10, 40), (P, 0)]),
        ("UpperArm.L", 0, [(0, 0), (2, -42), (6, -56), (9, -26), (P, 0)]),
        ("UpperArm.L", 2, [(0, 0), (2, 14), (6, 20), (P, 0)]),
        ("LowerArm.L", 0, [(0, 0), (2, 14), (6, 8), (P, 0)]),
    ])
    b["Hips"].location.y = K * keyed(f, [(0, 0), (2, -.150), (6, -.175), (9, -.085), (P, 0)])


def pose_backstep(b, f, P):
    """後ろへ軽く跳ぶ。踏み切りで沈み、膝を引き上げて浮き、両腕を開いて釣り合いを取り、つま先から深く降りる"""
    combat_keys(b, f, [
        ("Hips", 0, [(0, 0), (1.2, -4), (4, 12), (8, 4), (P, 0)]),
        ("Hips", 1, [(0, 0), (4, -10), (9, -6), (P, 0)]),
        ("Spine", 0, [(0, 0), (1.2, -16), (4.5, 8), (8.5, -20), (P, 0)]),
        ("Chest", 0, [(0, 0), (1.2, -6), (4.5, 6), (8.5, -8), (P, 0)]),
        ("Chest", 1, [(0, 0), (4, 6), (9, 4), (P, 0)]),
        ("Head", 0, [(0, 0), (1.2, 10), (4.5, -10), (8.5, 18), (P, 0)]),
        ("UpperLeg.L", 0, [(0, 0), (1.2, 26), (4.5, 66), (8.5, 40), (P, 0)]),
        ("LowerLeg.L", 0, [(0, 0), (1.2, -40), (4.5, -92), (8.5, -58), (P, 0)]),
        ("Foot.L", 0, [(0, 0), (1.2, 14), (4.5, 34), (8.5, 14), (P, 0)]),
        ("UpperLeg.R", 0, [(0, 0), (1.2, 18), (4.5, 26), (8.5, 6), (P, 0)]),
        ("LowerLeg.R", 0, [(0, 0), (1.2, -34), (4.5, -66), (8.5, -46), (P, 0)]),
        ("Foot.R", 0, [(0, 0), (1.2, 18), (4.5, 40), (8.5, 30), (P, 0)]),
        ("UpperArm.R", 0, [(0, 0), (1.2, 20), (5, 70), (9, 40), (P, 0)]),
        ("LowerArm.R", 0, [(0, 0), (1.2, 30), (5, 20), (9, 30), (P, 0)]),
        ("UpperArm.L", 0, [(0, 0), (1.2, 16), (5, 58), (9, 34), (P, 0)]),
        ("LowerArm.L", 0, [(0, 0), (1.2, 30), (5, 18), (9, 28), (P, 0)]),
        ("UpperArm.L", 2, [(0, 0), (5, 38), (9, 26), (P, 0)]),
        ("UpperArm.R", 2, [(0, 0), (5, -34), (9, -24), (P, 0)]),
    ])
    b["Hips"].location.y = K * keyed(f, [(0, 0), (1.2, -.080), (4.5, .105), (8.5, -.135), (P, 0)])


def animate(arm):
    bpy.context.scene.render.fps = witch.FPS
    bpy.context.scene.render.fps_base = 1.0
    return [witch.make_action(arm, "Dodge", DODGE_FRAMES, pose_dodge), witch.make_action(arm, "BackStep", DODGE_FRAMES, pose_backstep)]


def skeleton(path):
    """FBX の骨: (名前, 親, 静止の姿勢)。並びはファイルのまま"""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path, use_anim=False)
    arm = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
    return [(pb.name, pb.parent.name if pb.parent else "", arm.matrix_world @ pb.matrix) for pb in arm.pose.bones]


def check():
    a, b = skeleton(BODY), skeleton(witch.DST)
    worst = max((abs(x - y) for p, q in zip(a, b) for r, s in zip(p[2], q[2]) for x, y in zip(r, s)), default=1.0)
    print("[dodge] bones=%d/%d worst=%.6f" % (len(a), len(b), worst))
    if [x[:2] for x in a] != [x[:2] for x in b] or worst > 0.001:
        raise RuntimeError("骨の並びか静止の姿勢が witch_rigged.fbx と違います")


if __name__ == "__main__":
    witch.animate = animate
    witch.main()
    check()
