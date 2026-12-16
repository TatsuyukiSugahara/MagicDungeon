# -*- coding: utf-8 -*-
"""
スライムの作り直した形(remesh_slime.py)に骨と重みを付け、もちもちしたアニメを作って FBX に書き出す(09 §14.9 S6e)。

  /Applications/Blender.app/Contents/MacOS/Blender -b --python Game/Tools/SlimeRig/rig_slime.py -- [--preview <フォルダ>]

入力: Game/Assets/modelData/Slime/slime_body.fbx(骨なし。メートル・幅 0.8 m・底が原点・顔が +Y。remesh_slime.py が作る)
出力: Game/Assets/modelData/Slime/slime_rigged.fbx(骨 7 本・重み・アニメ Idle / Hop / Attack)。ゲームはそのまま(拡大や移動の補正なしで)読む
--preview を付けると、アニメの数コマを描いて書き出す(確かめ用)。
Blender 5.2 で書いた。乱数は使わない。
"""
import bpy, math, os, sys
from mathutils import Quaternion, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
SLIME_DIR = os.path.normpath(os.path.join(HERE, "..", "..", "Assets", "modelData", "Slime"))
SRC = os.path.join(SLIME_DIR, "slime_body.fbx")
DST = os.path.join(SLIME_DIR, "slime_rigged.fbx")
ALBEDO = os.path.join(SLIME_DIR, "slime_body_albedo.png")
FPS = 30
TARGET_WIDTH = 0.8
RADIUS = TARGET_WIDTH * 0.5

# ---- 骨(09 §14.9.1) ------------------------------------------------------------------------------
# 縦の鎖 Body → Mid → Top で体を波のようにしならせ(上が遅れて揺れる)、Body の子の横の 4 本 Bulge.* で、潰れたときに横へ膨らませる。
# 縦の骨の境(高さの割合)と、横の骨の根の高さ・長さ(半径の割合)
BODY_TOP = 0.30
MID_TOP = 0.65
BULGE_Z = 0.25
BULGE_LEN = 0.8
# 横の骨の向き(顔は +Y。キャラの左は -X)
BULGE_DIRS = {"Bulge.F": (0.0, 1.0), "Bulge.B": (0.0, -1.0), "Bulge.L": (-1.0, 0.0), "Bulge.R": (1.0, 0.0)}
# 縦の重み: 各骨の中ほどの高さ(割合)。隣り合う 2 本の間をなめらかに分ける
VERTICAL_CENTERS = [("Body", 0.15), ("Mid", 0.475), ("Top", 0.825)]
# 横の重み: 体の横の帯(高さの割合 5〜50%)で、中心からの距離(半径の割合 0.3〜0.9)と向き(cos²)で決める。強さの上限
BULGE_BAND = (0.05, 0.15, 0.35, 0.50)
BULGE_RADIAL = (0.3, 0.9)
BULGE_MAX = 0.6
MAX_INFLUENCES = 4   # エンジンのスキンは 1 頂点 4 本まで


def load_mesh():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=SRC)
    mesh = [o for o in bpy.data.objects if o.type == 'MESH'][0]
    mesh.name = "Slime"
    zs = [v.co.z for v in mesh.data.vertices]
    xs = [v.co.x for v in mesh.data.vertices]
    print("[rig] size width=%.3f height=%.3f bottom=%.4f tris=%d" % (max(xs) - min(xs), max(zs) - min(zs), min(zs), len(mesh.data.polygons)))
    return mesh, max(zs)


def build_armature(height):
    data = bpy.data.armatures.new("SlimeArmature")
    arm = bpy.data.objects.new("SlimeArmature", data)
    bpy.context.scene.collection.objects.link(arm)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode='EDIT')
    chain = [("Body", 0.0, BODY_TOP, None), ("Mid", BODY_TOP, MID_TOP, "Body"), ("Top", MID_TOP, 1.0, "Mid")]
    for name, z0, z1, parent in chain:
        b = data.edit_bones.new(name)
        b.head = (0.0, 0.0, z0 * height)
        b.tail = (0.0, 0.0, z1 * height)
        b.roll = 0.0
        if parent:
            b.parent = data.edit_bones[parent]
            b.use_connect = True    # 縦の鎖はつなぐ
    for name, (dx, dy) in BULGE_DIRS.items():
        b = data.edit_bones.new(name)
        b.head = (0.0, 0.0, BULGE_Z * height)
        b.tail = (dx * RADIUS * BULGE_LEN, dy * RADIUS * BULGE_LEN, BULGE_Z * height)
        b.roll = 0.0
        b.parent = data.edit_bones["Body"]
        b.use_connect = False       # Body の先(高さ 30%)ではなく、高さ 25% の中心から出す
    bpy.ops.object.mode_set(mode='OBJECT')
    return arm


def smooth01(x):
    x = max(0.0, min(1.0, x))
    return x * x * (3.0 - 2.0 * x)


def vertical_weights(t):
    """高さの割合 t の頂点の縦の骨の重み(隣り合う 2 本まで)"""
    names = [n for n, _ in VERTICAL_CENTERS]
    centers = [c for _, c in VERTICAL_CENTERS]
    if t <= centers[0]:
        return {names[0]: 1.0}
    if t >= centers[-1]:
        return {names[-1]: 1.0}
    for k in range(len(centers) - 1):
        if centers[k] <= t <= centers[k + 1]:
            a = smooth01((t - centers[k]) / (centers[k + 1] - centers[k]))
            return {names[k]: 1.0 - a, names[k + 1]: a}
    return {names[-1]: 1.0}


def bulge_weights(co, t):
    """横の骨の重み(強い順に 2 本まで)"""
    b0, b1, b2, b3 = BULGE_BAND
    band = smooth01((t - b0) / (b1 - b0)) * (1.0 - smooth01((t - b2) / (b3 - b2)))
    r = math.hypot(co.x, co.y)
    radial = smooth01((r / RADIUS - BULGE_RADIAL[0]) / (BULGE_RADIAL[1] - BULGE_RADIAL[0]))
    if band <= 0.0 or radial <= 0.0 or r < 1e-6:
        return {}
    ux, uy = co.x / r, co.y / r
    ws = {}
    for name, (dx, dy) in BULGE_DIRS.items():
        c = max(0.0, ux * dx + uy * dy)
        if c > 0.0:
            ws[name] = BULGE_MAX * band * radial * c * c
    top = sorted(ws.items(), key=lambda kv: -kv[1])[:2]
    return dict(top)


def bind(mesh, arm, height):
    """縦の重み(2 本まで)を、横の重み(2 本まで)の残りの分に掛けて足す。足して 1。どの骨にも重みが付くことを確かめる"""
    mesh.parent = arm
    mod = mesh.modifiers.new("Armature", 'ARMATURE')
    mod.object = arm
    groups = {b.name: mesh.vertex_groups.new(name=b.name) for b in arm.data.bones}
    counts = {name: 0 for name in groups}
    max_inf = 0
    for v in mesh.data.vertices:
        t = v.co.z / height
        bulge = bulge_weights(v.co, t)
        rest = 1.0 - sum(bulge.values())
        w = {n: x * rest for n, x in vertical_weights(t).items()}
        w.update(bulge)
        w = {n: x for n, x in w.items() if x > 1e-4}
        total = sum(w.values())
        max_inf = max(max_inf, len(w))
        for n, x in w.items():
            groups[n].add([v.index], x / total, 'REPLACE')
            counts[n] += 1
    print("[rig] bound max_influences=%d %s" % (max_inf, " ".join("%s=%d" % kv for kv in counts.items())))
    if max_inf > MAX_INFLUENCES or min(counts.values()) == 0:
        raise RuntimeError("重みが 4 本を超えるか、重みの無い骨があります")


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
    """縦の骨: lift・forward [m] はワールドの上・前への移動、sy は高さの伸び縮み(横は 1/√sy で体積を保つ)、lean・side [度] は前・横への傾き"""
    rest = pb.bone.matrix_local.to_3x3()
    inv = rest.inverted()
    sxz = 1.0 / math.sqrt(sy)
    if pb.parent is None:
        # 根の骨は底の中心が支点なので、傾けると縁が床へ沈む。縁(半径 × 横の伸び)が沈む分だけ持ち上げる
        lift += RADIUS * sxz * math.sin(math.radians(abs(lean)))
    pb.location = inv @ Vector((0.0, forward, lift))
    # 前(+Y)へ傾けるのは -X 軸まわりの回転(+X 軸まわりだと上が後ろへ倒れる)
    q = Quaternion(inv @ Vector((-1.0, 0.0, 0.0)), math.radians(lean)) @ Quaternion(inv @ Vector((0.0, 1.0, 0.0)), math.radians(side))
    pb.rotation_quaternion = q
    pb.scale = (sxz, sy, sxz)


def set_bulge(b, amount, front_back=1.0):
    """横の骨を外へ伸ばす(amount 0 で元の形。骨の向き = 外向きの軸を 1 + amount 倍)。front_back で前後だけ強さを変える"""
    for name in BULGE_DIRS:
        k = front_back if name in ("Bulge.F", "Bulge.B") else 1.0
        b[name].location = (0.0, 0.0, 0.0)
        b[name].rotation_quaternion = Quaternion()
        b[name].scale = (1.0, 1.0 + amount * k, 1.0)


def squash_bulge(sy):
    """縦に潰れた分だけ横へ膨らませる量(もちもち。伸びたときは膨らませない)"""
    return max(0.0, 1.0 - sy) * 1.4


def pose_idle(b, f, P):
    """待機: ゆっくり呼吸するように伸び縮みし、潰れると裾が膨らむ。真ん中と上が少し遅れて左右に揺れる(2 秒で 1 周)"""
    t = 2.0 * math.pi * f / P
    sy = 1.0 + 0.035 * math.sin(t)
    set_pose(b["Body"], sy=sy)
    set_pose(b["Mid"], sy=1.0 - 0.015 * math.sin(t - 0.6), side=1.5 * math.sin(2.0 * t - 0.8))
    set_pose(b["Top"], sy=1.0 - 0.02 * math.sin(t - 1.2), side=2.0 * math.sin(2.0 * t - 1.6))
    set_bulge(b, squash_bulge(sy))


# 跳ねる(Hop): 0.6 秒で 1 回。着地で潰れて裾が膨らむ → 溜め → 伸びて飛ぶ → 頂点 → 伸びて落ちる → 着地で潰れる。
# 宙にいるのは TAKEOFF〜LAND の間で、高さは放物線。真ん中と上は遅れて前後に振れる(もちもち)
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
    mid_lean = keyed(f, [(0, 4.0), (2, -1.0), (5, -6.0), (9, -2.0), (13, 1.5), (16, 7.0), (18, 4.0)], loop=True)
    top_lean = keyed(f, [(0, 5.0), (3, -2.0), (6, -8.0), (10, -3.0), (14, 2.0), (17, 9.0), (18, 5.0)], loop=True)
    mid_sy = keyed(f, [(0, 0.96), (3, 1.03), (6, 1.04), (10, 0.99), (15, 1.03), (16, 0.94), (18, 0.96)], loop=True)
    set_pose(b["Body"], lift=lift, sy=sy, lean=lean)
    set_pose(b["Mid"], sy=mid_sy, lean=mid_lean)
    set_pose(b["Top"], lean=top_lean)
    set_bulge(b, squash_bulge(sy))


# 攻撃(1 回。0.8 秒): 0.4 秒かけて深く潰れて溜め(裾が大きく膨らむ)→ 0.4〜0.5 秒で前へ体当たり → 戻る。
# 体当たりの一番前(ATTACK_HIT_FRAME = 0.5 秒)を、ゲームの当たりの瞬間(敵の windup 0.5 秒の終わり。Enemy.json)に合わせる(09 §14.3)
ATTACK_PERIOD = 24
ATTACK_HIT_FRAME = 15


def pose_attack(b, f, P):
    h = ATTACK_HIT_FRAME
    sy = keyed(f, [(0, 1.0), (10, 0.62), (12, 0.60), (14, 1.25), (h + 2, 1.0), (h + 4, 0.85), (P, 1.0)])
    forward = keyed(f, [(0, 0.0), (10, -0.04), (12, -0.05), (h, 0.30), (h + 2, 0.28), (P, 0.0)])
    lift = keyed(f, [(0, 0.0), (12, 0.0), (h - 1, 0.10), (h + 2, 0.0), (P, 0.0)])
    lean = keyed(f, [(0, 0.0), (10, -8.0), (12, -10.0), (h, 18.0), (h + 3, 6.0), (P, 0.0)])
    mid_lean = keyed(f, [(0, 0.0), (10, -4.0), (13, -9.0), (h + 1, 10.0), (h + 4, -3.0), (P, 0.0)])
    top_lean = keyed(f, [(0, 0.0), (10, -6.0), (13, -14.0), (h + 2, 16.0), (h + 5, -4.0), (P, 0.0)])
    set_pose(b["Body"], lift=lift, forward=forward, sy=sy, lean=lean)
    set_pose(b["Mid"], lean=mid_lean)
    set_pose(b["Top"], lean=top_lean)
    set_bulge(b, squash_bulge(sy), front_back=0.6)   # 前へ出るときは前後より左右に広がる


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
    mesh, height = load_mesh()
    arm = build_armature(height)
    bind(mesh, arm, height)
    acts = animate(arm)
    export(arm, mesh)
    if preview:
        render_anim(mesh, arm, preview, acts)


if __name__ == "__main__":
    main()
