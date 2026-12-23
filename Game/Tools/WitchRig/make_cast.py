# -*- coding: utf-8 -*-
"""
魔女が魔法を唱えて放つアニメ(14 §5)だけを持つ FBX を書き出す。

  "C:/Program Files/Blender Foundation/Blender 4.5/blender.exe" -b --python Game/Tools/WitchRig/make_cast.py -- [--preview <フォルダ>]

入力: rig_witch.py と同じ(witch.fbx)。骨組みと書き出しの設定、骨の確かめ方は make_dodge.py と同じ
出力: Game/Assets/modelData/Witch/witch_cast.fbx(アニメ CastMid / CastGrand)。ゲームは体を witch_rigged.fbx から読み、ここからはアニメだけを使う

30 コマ/秒。放つコマは CastMid が 18(0.6 秒)、CastGrand が 45(1.5 秒)で、Magic.json の castTime に合わせてある。
長さ(FRAMES)は PlayerControlSystem.cpp の CAST_MID_ANIM_SEC・CAST_GRAND_ANIM_SEC と合わせる。
CastGrand は、開始の演出の GrandCast(make_intro.py)の姿勢を、詠唱の長さに詰めた物。
"""
import bpy, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path.insert(0, HERE)
import make_dodge as dodge
import make_intro as intro
import rig_witch as witch
from rig_witch import K, combat_keys, keyed

witch.DST = os.path.join(witch.WITCH_DIR, "witch_cast.fbx")

MID_FRAMES, MID_RELEASE = 36, 18
GRAND_FRAMES, GRAND_RELEASE = 68, 45


def grand_time(f):
    """CastGrand のコマ → GrandCast のコマ。掲げる動きと放つ動きはそのままの速さで、掲げている間だけを詰める"""
    points = [(0, 0), (9, 9), (36, 47), (41, 52), (GRAND_RELEASE, intro.RELEASE), (GRAND_FRAMES, intro.FRAMES)]
    for (a, x), (b, y) in zip(points, points[1:]):
        if f <= b:
            return x + (y - x) * (f - a) / (b - a)
    return intro.FRAMES


def pose_grand(b, f, P):
    intro.pose_grand_cast(b, grand_time(f), intro.FRAMES)


def pose_mid(b, f, P):
    """胸の前で右手に集め、半身を引いてから前へ押し出す。歩きながらも使うので、上半身だけで読めるようにする"""
    combat_keys(b, f, [
        ("Hips",  1, [(0, 0), (6, 10), (14, 16), (18, -10), (23, -8), (P, 0)]),
        ("Spine", 0, [(0, 0), (6, -4), (14, 4), (18, -14), (23, -10), (P, 0)]),
        ("Chest", 0, [(0, 0), (6, -2), (14, 3), (18, -8), (23, -6), (P, 0)]),
        ("Chest", 1, [(0, 0), (6, 12), (14, 20), (18, -18), (23, -14), (P, 0)]),
        ("Head",  0, [(0, 0), (6, 6), (14, 2), (18, 12), (23, 8), (P, 0)]),
        ("Head",  1, [(0, 0), (6, -10), (14, -16), (18, 12), (23, 8), (P, 0)]),
        ("UpperArm.R", 0, [(0, 0), (6, 58), (14, 50), (16, 62), (18, 88), (23, 80), (P, 0)]),
        ("UpperArm.R", 2, [(0, 0), (6, 26), (14, 34), (18, 4), (23, 4), (P, 0)]),
        ("LowerArm.R", 0, [(0, 0), (6, 74), (14, 92), (16, 60), (18, 4), (23, 12), (P, 0)]),
        ("Hand.R",     0, [(0, 0), (6, -10), (14, -16), (18, -30), (23, -20), (P, 0)]),
        ("UpperArm.L", 0, [(0, 0), (6, 46), (14, 40), (18, -30), (23, -24), (P, 0)]),
        ("UpperArm.L", 2, [(0, 0), (6, -8), (14, -6), (18, 30), (23, 26), (P, 0)]),
        ("LowerArm.L", 0, [(0, 0), (6, 70), (14, 80), (18, 22), (23, 20), (P, 0)]),
        ("UpperLeg.L", 0, [(0, 0), (6, 8), (14, 8), (18, 26), (23, 22), (P, 0)]),
        ("LowerLeg.L", 0, [(0, 0), (6, -12), (14, -14), (18, -30), (23, -26), (P, 0)]),
        ("Foot.L",     0, [(0, 0), (14, 4), (18, 6), (P, 0)]),
        ("UpperLeg.R", 0, [(0, 0), (6, -8), (14, -12), (18, -20), (23, -16), (P, 0)]),
        ("LowerLeg.R", 0, [(0, 0), (6, -8), (14, -12), (18, -8), (23, -8), (P, 0)]),
        ("Foot.R",     0, [(0, 0), (14, 10), (18, 20), (P, 0)]),
    ])
    b["Hips"].location.y = K * keyed(f, [(0, 0), (6, -.025), (14, -.045), (18, -.065), (23, -.050), (P, 0)])


def animate(arm):
    bpy.context.scene.render.fps = witch.FPS
    bpy.context.scene.render.fps_base = 1.0
    acts = [witch.make_action(arm, "CastMid", MID_FRAMES, pose_mid), witch.make_action(arm, "CastGrand", GRAND_FRAMES, pose_grand)]
    for act, frames in zip(acts, ((6, 14, MID_RELEASE), (9, 36, 41, GRAND_RELEASE))):
        arm.animation_data.action = act
        for f in frames:
            bpy.context.scene.frame_set(f + 1)
            p = arm.matrix_world @ arm.pose.bones["Hand.R"].tail
            print("[cast] %s frame=%d hand forward=%.3f right=%.3f up=%.3f" % (act.name, f, p.y, p.x, p.z))
    bpy.context.scene.frame_set(1)
    return acts


def render_anim(mesh, arm, out, acts):
    os.makedirs(out, exist_ok=True)
    cam = witch.setup_preview_scene(mesh)
    cam.data.ortho_scale = 2.5
    for act, frames in zip(acts, ((0, 3, 6, 14, 16, 18, 23, 30), (0, 5, 9, 24, 41, 43, 45, 52))):
        arm.animation_data.action = act
        for f in frames:
            bpy.context.scene.frame_set(f + 1)
            witch.render_from(cam, (0, -4, 0.4), os.path.join(out, "%s_back_%02d.png" % (act.name, f)))
            witch.render_from(cam, (4, 0, 0), os.path.join(out, "%s_side_%02d.png" % (act.name, f)))


if __name__ == "__main__":
    witch.animate = animate
    witch.render_anim = render_anim
    witch.main()
    dodge.check()
