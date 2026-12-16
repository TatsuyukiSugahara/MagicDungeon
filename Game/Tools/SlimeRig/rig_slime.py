# -*- coding: utf-8 -*-
"""
スライムのモデル(生成 AI。骨なし)に骨と重みを付け、跳ねるアニメを作って FBX に書き出す(09 §14 段 6)。

  /Applications/Blender.app/Contents/MacOS/Blender -b --python Game/Tools/SlimeRig/rig_slime.py -- [--preview <フォルダ>]

入力: Game/Assets/modelData/Slime/slime.fbx(静的なメッシュ。原点が体の中心。幅 1.90 m・高さ 1.29 m。
      Blender の座標で顔は -Y を向く)
出力: Game/Assets/modelData/Slime/slime_rigged.fbx(骨 2 本・重み・アニメ Idle / Hop / Attack)。
      メートル・幅 TARGET_WIDTH・底が原点・ゲームの前を向く。ゲームはそのまま(拡大や移動の補正なしで)読む
--preview を付けると、アニメの数コマを描いて書き出す(確かめ用)。
Blender 5.2 で書いた。乱数は使わない。
"""
import bpy, math, os, sys
from mathutils import Matrix, Quaternion, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
SLIME_DIR = os.path.normpath(os.path.join(HERE, "..", "..", "Assets", "modelData", "Slime"))
SRC = os.path.join(SLIME_DIR, "slime.fbx")
DST = os.path.join(SLIME_DIR, "slime_rigged.fbx")
ALBEDO = os.path.join(SLIME_DIR, "slime_albedo.png")
FPS = 30

# 大きさと原点: 元の FBX は幅 1.9035 m・高さ 1.2907 m・原点が体の中心。ゲームで補正しなくて済むよう、
# 幅 TARGET_WIDTH・底が原点になるように直してから骨を付ける。
# TARGET_WIDTH は今の仮の箱の大きさ(Enemy.json の Slime の scale 0.8。当たりの半径は scale × 0.5 = 0.4 m)に合わせる
SRC_BOTTOM_Z = -0.6453
SRC_WIDTH = 1.9035
SRC_HEIGHT = 1.2907
TARGET_WIDTH = 0.8
K = TARGET_WIDTH / SRC_WIDTH
HEIGHT = SRC_HEIGHT * K   # 直したあとの高さ(約 0.54 m)

# 骨: 底から上へ 2 本。Body は根(底が支点なので、潰しても底が床から離れない)、Top は上半分で、跳ねたときに遅れて揺れる
SPLIT_Z = HEIGHT * 0.45
BONES = [
    ("Body", (0.0, 0.0, 0.0), (0.0, 0.0, SPLIT_Z), None),
    ("Top",  (0.0, 0.0, SPLIT_Z), (0.0, 0.0, HEIGHT), "Body"),
]
# Top の重みを 0 → 1 に移す高さの範囲 [m](なめらかに混ぜて、境目に折れ目を作らない)
TOP_BLEND_LOW = HEIGHT * 0.20
TOP_BLEND_HIGH = HEIGHT * 0.85


def load_mesh():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=SRC)
    mesh = [o for o in bpy.data.objects if o.type == 'MESH'][0]
    mesh.name = "Slime"
    mesh.data.transform(mesh.matrix_world)            # 読み込んだ物の変換をメッシュへ焼き込む
    mesh.matrix_world = Matrix.Identity(4)
    # 向き: 魔女(rig_witch.py)と同じく、元のままだとゲームで後ろを向くので Z 軸まわりに 180° 回す。顔は +Y を向く
    mesh.data.transform(Matrix.Translation((0.0, 0.0, -SRC_BOTTOM_Z * K)) @ Matrix.Rotation(math.pi, 4, 'Z') @ Matrix.Scale(K, 4))
    zs = [v.co.z for v in mesh.data.vertices]
    xs = [v.co.x for v in mesh.data.vertices]
    print("[rig] size width=%.3f height=%.3f bottom=%.4f" % (max(xs) - min(xs), max(zs) - min(zs), min(zs)))
    return mesh


def build_armature():
    data = bpy.data.armatures.new("SlimeArmature")
    arm = bpy.data.objects.new("SlimeArmature", data)
    bpy.context.scene.collection.objects.link(arm)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode='EDIT')
    for name, head, tail, parent in BONES:
        b = data.edit_bones.new(name)
        b.head = head; b.tail = tail; b.roll = 0.0
        if parent:
            b.parent = data.edit_bones[parent]
            b.use_connect = True
    bpy.ops.object.mode_set(mode='OBJECT')
    return arm


def smooth01(x):
    x = max(0.0, min(1.0, x))
    return x * x * (3.0 - 2.0 * x)


def bind(mesh, arm):
    """高さで Body と Top に分ける(エンジンは重みの無い骨を読まないので、どちらにも重みを付ける)"""
    mesh.parent = arm
    mod = mesh.modifiers.new("Armature", 'ARMATURE'); mod.object = arm
    body = mesh.vertex_groups.new(name="Body")
    top = mesh.vertex_groups.new(name="Top")
    counts = {"Body": 0, "Top": 0}
    for v in mesh.data.vertices:
        k = smooth01((v.co.z - TOP_BLEND_LOW) / (TOP_BLEND_HIGH - TOP_BLEND_LOW))
        if k < 1.0:
            body.add([v.index], 1.0 - k, 'REPLACE'); counts["Body"] += 1
        if k > 0.0:
            top.add([v.index], k, 'REPLACE'); counts["Top"] += 1
    print("[rig] bound Body=%d Top=%d" % (counts["Body"], counts["Top"]))


# ---- アニメ ---------------------------------------------------------------------------------------
# 骨の向きは上(+Z)なので、骨のローカルの Y が上、X・Z が横。高さ方向の伸び縮み sy に対し、横は 1/√sy にして体積を保つ。
# 移動と回転はワールドの向き(+Y が前、+Z が上)で書き、骨のローカルへ直す(world_to_local)

def keyed(f, keys, loop=False):
    """手付けキーを単調な三次 Hermite 曲線で補間する(rig_witch.py と同じ。極値では止まり、通過点では速度をつなぐ)"""
    if loop:
        f = (f - keys[0][0]) % (keys[-1][0] - keys[0][0]) + keys[0][0]
    def slope(i):
        if i == 0 or i == len(keys) - 1:
            if not loop:
                return 0.0
            a = (keys[-1][1] - keys[-2][1]) / (keys[-1][0] - keys[-2][0])
            c = (keys[1][1] - keys[0][1]) / (keys[1][0] - keys[0][0])
        else:
            a = (keys[i][1] - keys[i - 1][1]) / (keys[i][0] - keys[i - 1][0])
            c = (keys[i + 1][1] - keys[i][1]) / (keys[i + 1][0] - keys[i][0])
        return 2 * a * c / (a + c) if a * c > 0 else 0.0
    if f <= keys[0][0]:
        return keys[0][1]
    for i, ((f0, v0), (f1, v1)) in enumerate(zip(keys, keys[1:])):
        if f <= f1:
            h = f1 - f0
            t = (f - f0) / h
            return ((2*t**3 - 3*t*t + 1)*v0 + (t**3 - 2*t*t + t)*h*slope(i)
                    + (-2*t**3 + 3*t*t)*v1 + (t**3 - t*t)*h*slope(i + 1))
    return keys[-1][1]


def set_pose(pb, lift=0.0, forward=0.0, sy=1.0, lean=0.0, side=0.0):
    """lift・forward [m] はワールドの上・前への移動、sy は高さの伸び縮み、lean・side [度] は前・横への傾き"""
    rest = pb.bone.matrix_local.to_3x3()
    inv = rest.inverted()
    sxz = 1.0 / math.sqrt(sy)
    if pb.parent is None:
        # 根の骨は底の中心が支点なので、傾けると縁が床へ沈む。縁(半径 × 横の伸び)が沈む分だけ持ち上げる
        lift += TARGET_WIDTH * 0.5 * sxz * math.sin(math.radians(abs(lean)))
    pb.location = inv @ Vector((0.0, forward, lift))
    # 前(+Y)へ傾けるのは -X 軸まわりの回転(+X 軸まわりだと上が後ろへ倒れる)
    q = Quaternion(inv @ Vector((-1.0, 0.0, 0.0)), math.radians(lean)) @ Quaternion(inv @ Vector((0.0, 1.0, 0.0)), math.radians(side))
    pb.rotation_quaternion = q
    pb.scale = (sxz, sy, sxz)


def pose_idle(b, f, P):
    """待機: ゆっくり呼吸するように縦に伸び縮みし、上が少し遅れて左右に揺れる(2 秒で 1 周)"""
    t = 2.0 * math.pi * f / P
    set_pose(b["Body"], sy=1.0 + 0.04 * math.sin(t))
    set_pose(b["Top"], sy=1.0 - 0.02 * math.sin(t - 0.8), side=2.5 * math.sin(2.0 * t - 1.0))


# 跳ねる(Hop): 0.6 秒で 1 回。着地で潰れ → 溜め → 伸びて飛ぶ → 頂点 → 伸びて落ちる → 着地で潰れる。
# 宙にいるのは TAKEOFF〜LAND の間で、高さは放物線(ゲームの移動の速さ 2 m/秒 なら 1 回で 1.2 m 進む)
HOP_PERIOD = 18
HOP_TAKEOFF = 5
HOP_LAND = 15
HOP_HEIGHT = 0.22


def pose_hop(b, f, P):
    if HOP_TAKEOFF <= f <= HOP_LAND:
        t = (f - HOP_TAKEOFF) / (HOP_LAND - HOP_TAKEOFF)
        lift = HOP_HEIGHT * 4.0 * t * (1.0 - t)
    else:
        lift = 0.0
    sy = keyed(f, [(0, 0.80), (3, 0.70), (5, 1.18), (7, 1.10), (10, 0.98), (13, 1.08), (15, 1.02), (16, 0.72), (18, 0.80)], loop=True)
    lean = keyed(f, [(0, 0.0), (3, -4.0), (6, 6.0), (10, 2.0), (14, -2.0), (16, 0.0), (18, 0.0)], loop=True)
    # 上は遅れて付いてくる: 飛び上がりで後ろへ、着地で前へ振れて戻る
    top_lean = keyed(f, [(0, 6.0), (2, -2.0), (5, -9.0), (9, -3.0), (13, 2.0), (16, 10.0), (18, 6.0)], loop=True)
    top_sy = keyed(f, [(0, 0.94), (3, 1.04), (6, 1.06), (10, 0.98), (15, 1.04), (16, 0.92), (18, 0.94)], loop=True)
    set_pose(b["Body"], lift=lift, sy=sy, lean=lean)
    set_pose(b["Top"], sy=top_sy, lean=top_lean)


# 攻撃(1 回。0.8 秒): 0.4 秒かけて深く潰れて溜め → 0.4〜0.5 秒で前へ体当たり → 戻る。
# 体当たりの一番前(ATTACK_HIT_FRAME = 0.5 秒)を、ゲームの当たりの瞬間(敵の windup 0.5 秒の終わり。Enemy.json)に合わせる(09 §14.3)
ATTACK_PERIOD = 24
ATTACK_HIT_FRAME = 15


def pose_attack(b, f, P):
    h = ATTACK_HIT_FRAME
    sy = keyed(f, [(0, 1.0), (10, 0.62), (12, 0.60), (14, 1.25), (h + 2, 1.0), (h + 4, 0.85), (P, 1.0)])
    forward = keyed(f, [(0, 0.0), (10, -0.04), (12, -0.05), (h, 0.30), (h + 2, 0.28), (P, 0.0)])
    lift = keyed(f, [(0, 0.0), (12, 0.0), (h - 1, 0.10), (h + 2, 0.0), (P, 0.0)])
    lean = keyed(f, [(0, 0.0), (10, -8.0), (12, -10.0), (h, 18.0), (h + 3, 6.0), (P, 0.0)])
    top_lean = keyed(f, [(0, 0.0), (10, -6.0), (13, -14.0), (h + 2, 16.0), (h + 5, -4.0), (P, 0.0)])
    set_pose(b["Body"], lift=lift, forward=forward, sy=sy, lean=lean)
    set_pose(b["Top"], lean=top_lean)


def make_action(arm, name, period, pose_fn):
    """毎フレームの姿勢を 30 fps で焼く(rig_witch.py と同じ形。移動・回転・大きさのキー)"""
    act = bpy.data.actions.new(name)
    act.use_fake_user = True
    arm.animation_data_create()
    arm.animation_data.action = act
    for f in range(period + 1):
        for pb in arm.pose.bones:
            pb.rotation_mode = 'QUATERNION'
        pose_fn(arm.pose.bones, f, period)
        for pb in arm.pose.bones:
            pb.keyframe_insert("rotation_quaternion", frame=f + 1)
            pb.keyframe_insert("location", frame=f + 1)
            pb.keyframe_insert("scale", frame=f + 1)
    for layer in act.layers:
        for strip in layer.strips:
            for bag in strip.channelbags:
                for curve in bag.fcurves:
                    for key in curve.keyframe_points:
                        key.interpolation = 'LINEAR'
    print("[rig] action %s frames=%d duration=%.3fs" % (name, period + 1, period / FPS))
    return act


def animate(arm):
    bpy.context.scene.render.fps = FPS
    return [make_action(arm, "Idle", 60, pose_idle),
            make_action(arm, "Hop", HOP_PERIOD, pose_hop),
            make_action(arm, "Attack", ATTACK_PERIOD, pose_attack)]


def export(arm, mesh):
    bpy.ops.object.select_all(action='DESELECT')
    arm.select_set(True); mesh.select_set(True)
    bpy.ops.export_scene.fbx(filepath=DST, use_selection=True, object_types={'ARMATURE', 'MESH'},
                             add_leaf_bones=False, bake_anim=True, bake_anim_use_all_actions=True,
                             bake_anim_use_nla_strips=False, bake_anim_force_startend_keying=True,
                             bake_anim_step=1.0, bake_anim_simplify_factor=0.0,
                             # 単位と軸は rig_witch.py と同じ(エンジンは FBX の単位を変換しない。向きはメッシュを回して合わせた)
                             apply_scale_options='FBX_SCALE_UNITS', axis_forward='-Z', axis_up='Y',
                             path_mode='STRIP')
    print("[rig] exported %s" % DST)


# ---- 確かめ用の絵 ---------------------------------------------------------------------------------
def setup_preview_scene(mesh):
    mat = bpy.data.materials.new("S"); mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    tex = mat.node_tree.nodes.new("ShaderNodeTexImage"); tex.image = bpy.data.images.load(ALBEDO)
    mat.node_tree.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    mesh.data.materials.clear(); mesh.data.materials.append(mat)
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_WORKBENCH'; sc.display.shading.color_type = 'TEXTURE'; sc.display.shading.light = 'FLAT'
    sc.render.resolution_x = 300; sc.render.resolution_y = 300
    sc.render.film_transparent = False
    cd = bpy.data.cameras.new("C"); cd.type = 'ORTHO'; cd.ortho_scale = 1.3
    cam = bpy.data.objects.new("C", cd); sc.collection.objects.link(cam); sc.camera = cam
    return cam


def render_from(cam, pos, path):
    target = Vector((0.0, 0.15, 0.4))
    cam.location = target + Vector(pos)
    cam.rotation_euler = (-Vector(pos)).normalized().to_track_quat('-Z', 'Y').to_euler()
    bpy.context.scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


def render_anim(mesh, arm, out, acts):
    os.makedirs(out, exist_ok=True)
    cam = setup_preview_scene(mesh)
    for act in acts:
        arm.animation_data.action = act
        P = int(act.frame_range[1] - act.frame_range[0])
        step = max(1, P // 9)
        for k, f in enumerate(range(1, P + 2, step)):
            bpy.context.scene.frame_set(f)
            render_from(cam, (4, 0, 0), os.path.join(out, "%s_side_%02d.png" % (act.name, k)))
            render_from(cam, (0, 4, 0), os.path.join(out, "%s_front_%02d.png" % (act.name, k)))


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    preview = argv[argv.index("--preview") + 1] if "--preview" in argv else None
    mesh = load_mesh()
    arm = build_armature()
    bind(mesh, arm)
    acts = animate(arm)
    export(arm, mesh)
    if preview:
        render_anim(mesh, arm, preview, acts)


if __name__ == "__main__":
    main()
