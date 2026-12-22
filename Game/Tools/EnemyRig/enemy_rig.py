# -*- coding: utf-8 -*-
"""
敵のモデルをスクリプトで作る道具の共通の部分(09 §16.3)。Blender 4.5 の中で import して使う。

中身: 硬い塊と柱を作る・折れの角度の検査・色のノードと焼き付け・骨組み・姿勢とアニメ・FBX の書き出しとその検査。
使う側(IceGolemRig・DarkKnightRig)は、敵ごとの形・色・姿勢と、その数値の検査だけを持つ。
座標: +Z が上、+Y が前(ゲームの前)、キャラの左が -X。単位はメートル。
"""
import bpy, bmesh, math, os, random
from mathutils import Euler, Matrix, Quaternion, Vector

FPS = 30
BAKE_SIZE = 1024
SIDES = (("L", -1), ("R", 1))

# 塊の中の辺の角度 [度]。ゲームの輪郭線は 60° を超えた折り目から出るので、これ以下にそろえる(09 §15.1)
MAX_FOLD = 53.0
FOLD_LIMIT = 55.0
CAP_FOLD = 75.0      # 柱の底(埋まっている)や刃の縁は、これ以上でよい

rng = random.Random()    # 使う側が rng.seed() で固定する
parts = []               # (オブジェクト, 骨の名前)。chunk・crystal・finish が足す
tag = "enemy"            # ログの頭。使う側が書き換える


def log(text):
    print("[%s] %s" % (tag, text))


# ---- 形 ---------------------------------------------------------------------------------------------

def cut(bm, co, no):
    """平面の外側(no の側)を切り落とし、切り口をふさぐ"""
    geom = bm.verts[:] + bm.edges[:] + bm.faces[:]
    res = bmesh.ops.bisect_plane(bm, geom=geom, plane_co=co, plane_no=no, clear_outer=True, dist=1e-5)
    edges = [e for e in res['geom_cut'] if isinstance(e, bmesh.types.BMEdge)]
    if len(edges) >= 3:
        bmesh.ops.contextual_create(bm, geom=edges)


def fold_deg(e):
    return math.degrees(e.calc_face_angle(0.0))


def soften(bm, depth):
    """MAX_FOLD を超える辺を、2 つの面の間の向きの平面で落とす(折れが半分ずつになる)。無くなるまで繰り返す"""
    for _ in range(200):
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.0015)
        bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=0.0015)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bm.normal_update()
        worst = max(bm.edges, key=fold_deg)
        if fold_deg(worst) <= MAX_FOLD:
            return
        n = (worst.link_faces[0].normal + worst.link_faces[1].normal).normalized()
        far = max(v.co.dot(n) for v in bm.verts)
        cut(bm, n * (far - depth), n)
    raise RuntimeError("折れの角度が収まりません")


def finish(bm, name, bone, kind, lo, hi):
    """メッシュにして登録する。grad は塊の下 0 → 上 1(色の下地に使う)"""
    me = bpy.data.meshes.new(name)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    a = me.attributes.new("kind", 'INT', 'FACE')
    for d in a.data:
        d.value = kind
    if "grad" not in me.attributes:
        g = me.attributes.new("grad", 'FLOAT', 'POINT')
        for v in me.vertices:
            g.data[v.index].value = (v.co.z - lo) / max(1e-6, hi - lo)
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    parts.append((ob, bone))
    return ob


def chunk(name, bone, center, size, rot=(0, 0, 0), taper=1.0, chips=2, jitter=7.0, kind=0, edge=0.88, corner=0.80):
    """割れた石の塊。箱の面・辺・角の 26 方向の平面で大きな塊を削り出し、さらに chips 個の欠けを入れる。
    taper = 上の幅 / 下の幅。edge・corner は、箱の辺と角をどこまで残すか(小さいほど丸い)"""
    h = Vector(size) * 0.5
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=2.0)
    for v in bm.verts:
        v.co = Vector((v.co.x * h.x, v.co.y * h.y, v.co.z * h.z)) * 1.3
    dirs = [Vector((x, y, z)) for x in (-1, 0, 1) for y in (-1, 0, 1) for z in (-1, 0, 1) if (x, y, z) != (0, 0, 0)]
    dirs.sort(key=lambda d: (d.length, d.x, d.y, d.z))
    for d in dirs:
        count = sum(1 for c in d if c != 0)
        keep = {1: 1.0, 2: edge, 3: corner}[count] * (1.0 if count == 1 else rng.uniform(0.95, 1.04))
        n = d.normalized()
        dist = sum(abs(n[i]) * h[i] for i in range(3)) * keep
        # 底は平らなまま(足の裏と塊の重なりのため)、ほかは少し傾ける
        if d != Vector((0, 0, -1)):
            axis = Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-1, 1))).normalized()
            n = Quaternion(axis, math.radians(rng.uniform(-jitter, jitter))) @ n
        cut(bm, n * dist, n)
    for _ in range(chips):
        n = Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-0.4, 1))).normalized()
        far = max(v.co.dot(n) for v in bm.verts)
        cut(bm, n * far * rng.uniform(0.88, 0.94), n)
    for v in bm.verts:
        t = (v.co.z / h.z + 1.0) * 0.5
        k = 1.0 + (taper - 1.0) * t
        v.co.x *= k
        v.co.y *= k
    soften(bm, min(size) * 0.035)
    m = Matrix.Translation(center) @ Euler([math.radians(a) for a in rot]).to_matrix().to_4x4()
    bm.transform(m)
    zs = [v.co.z for v in bm.verts]
    return finish(bm, name, bone, kind, min(zs), max(zs))


def crystal(name, bone, base, direction, length, radius, sides=7, waist=0.60, kind=1):
    """先のとがった氷の柱。根元より waist の高さが少し太い"""
    bm = bmesh.new()
    a0 = rng.uniform(0, 2 * math.pi)
    grad = {}
    rings = []
    for z, r in ((0.0, 0.78), (waist, 1.0)):
        ring = []
        for i in range(sides):
            a = a0 + (i + rng.uniform(-0.006, 0.006)) * 2 * math.pi / sides
            v = bm.verts.new((math.cos(a) * r * radius, math.sin(a) * r * radius, (z + (rng.uniform(-0.02, 0.02) if z > 0 else 0)) * length))
            ring.append(v)
        rings.append(ring)
    tip = bm.verts.new((rng.uniform(-0.05, 0.05) * radius, rng.uniform(-0.05, 0.05) * radius, length))
    for i in range(sides):
        j = (i + 1) % sides
        bm.faces.new((rings[0][i], rings[0][j], rings[1][j], rings[1][i]))
        bm.faces.new((rings[1][i], rings[1][j], tip))
    bm.faces.new(rings[0][::-1])
    q = Vector((0, 0, 1)).rotation_difference(Vector(direction).normalized())
    heights = [v.co.z / length for v in bm.verts]
    bm.transform(Matrix.Translation(base) @ q.to_matrix().to_4x4())
    ob = finish(bm, name, bone, kind, 0.0, 1.0)
    for v in ob.data.vertices:
        ob.data.attributes["grad"].data[v.index].value = heights[v.index]
    return ob


def check_folds(skip=()):
    """塊・柱ごとに、55°〜75° の折れ(輪郭線がちぎれる)が無いことを確かめる。skip = 調べない部品の名前"""
    bad = 0
    for ob, _ in parts:
        if ob.name in skip:
            continue
        bm = bmesh.new(); bm.from_mesh(ob.data); bm.normal_update()
        for e in bm.edges:
            if not e.is_manifold:
                raise RuntimeError("閉じていない形があります: %s" % ob.name)
            if FOLD_LIMIT < fold_deg(e) < CAP_FOLD:
                bad += 1
                log("fold %.1f %s" % (fold_deg(e), ob.name))
        bm.free()
    if bad:
        raise RuntimeError("55°〜75° の辺が %d 本あります" % bad)
    log("folds ok parts=%d" % len(parts))


# ---- 色 ---------------------------------------------------------------------------------------------

def srgb(hexs):
    c = [int(hexs[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    return tuple((v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4) for v in c) + (1.0,)


class Nodes:
    """ノードの式を短く書くための道具"""
    def __init__(self, tree):
        self.n, self.l = tree.nodes, tree.links
        self.n.clear()

    def new(self, kind, **inputs):
        node = self.n.new(kind)
        for k, v in inputs.items():
            self.put(node.inputs[k.replace("_", " ")], v)
        return node

    def put(self, socket, v):
        if isinstance(v, bpy.types.NodeSocket):
            self.l.new(v, socket)
        else:
            socket.default_value = v

    def math(self, op, *args):
        node = self.n.new('ShaderNodeMath')
        node.operation = op
        for i, v in enumerate(args):
            self.put(node.inputs[i], v)
        return node.outputs[0]

    def step(self, v, a, b):
        """a → b で 0 → 1 のなめらかな段"""
        node = self.n.new('ShaderNodeMapRange')
        node.interpolation_type = 'SMOOTHSTEP'
        for i, x in enumerate((v, a, b)):
            self.put(node.inputs[i], x)
        return node.outputs[0]

    def mix(self, f, a, b):
        node = self.n.new('ShaderNodeMixRGB')
        for i, v in enumerate((f, a, b)):
            self.put(node.inputs[i], v)
        return node.outputs[0]


def unwrap(mesh):
    bpy.context.view_layer.objects.active = mesh
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(angle_limit=math.radians(50), island_margin=0.003)
    bpy.ops.object.mode_set(mode='OBJECT')


def bake(mesh, mat, path):
    bpy.context.view_layer.objects.active = mesh
    img = bpy.data.images.new(os.path.basename(path), BAKE_SIZE, BAKE_SIZE)
    tex = mat.node_tree.nodes.new('ShaderNodeTexImage')
    tex.image = img
    mat.node_tree.nodes.active = tex
    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'
    sc.cycles.device = 'CPU'
    sc.cycles.samples = 32
    sc.cycles.seed = 0
    bpy.ops.object.bake(type='EMIT', margin=6)
    img.filepath_raw = path
    img.file_format = 'PNG'
    img.save()
    log("baked %s" % path)
    return tex


# ---- 骨とアニメ ----------------------------------------------------------------------------------------

def build_armature(mesh, name, bones):
    """bones = {名前: (頭, 先, 親)}。親が先に並ぶこと。どの骨にも頂点が要る(エンジンは重みの無い骨を読まない)"""
    data = bpy.data.armatures.new(name)
    arm = bpy.data.objects.new(name, data)
    bpy.context.scene.collection.objects.link(arm)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode='EDIT')
    for bone, (head, tail, parent) in bones.items():
        b = data.edit_bones.new(bone)
        b.head = head
        b.tail = tail
        b.roll = 0.0
        if parent:
            b.parent = data.edit_bones[parent]
    bpy.ops.object.mode_set(mode='OBJECT')
    for pb in arm.pose.bones:
        pb.rotation_mode = 'QUATERNION'
    mesh.parent = arm
    mesh.modifiers.new("Armature", 'ARMATURE').object = arm
    return arm


def keyed(f, keys):
    """キーの間をなめらかな段で補間する(キーで速さ 0)"""
    if f <= keys[0][0]:
        return keys[0][1]
    for (f0, v0), (f1, v1) in zip(keys, keys[1:]):
        if f <= f1:
            t = (f - f0) / (f1 - f0)
            t = t * t * (3 - 2 * t)
            return v0 + (v1 - v0) * t
    return keys[-1][1]


def turn(pb, pitch=0.0, roll=0.0, yaw=0.0, loc=(0, 0, 0)):
    """体の向きの軸で書いた回転 [度] と移動 [m] を骨のローカルへ直す。pitch > 0 で上が前へ倒れる(下げた腕は後ろへ引く)、
    roll > 0 で上が +X へ倒れる、yaw > 0 で左を向く"""
    inv = pb.bone.matrix_local.to_3x3().inverted()
    pb.rotation_quaternion = (Quaternion(inv @ Vector((0, 0, 1)), math.radians(yaw))
                              @ Quaternion(inv @ Vector((0, 1, 0)), math.radians(roll))
                              @ Quaternion(inv @ Vector((-1, 0, 0)), math.radians(pitch)))
    pb.location = inv @ Vector(loc)


def make_action(arm, name, period, pose_fn):
    """毎コマの姿勢を 30 fps で焼く(rig_slime.py と同じ形)"""
    act = bpy.data.actions.new(name)
    act.use_fake_user = True
    arm.animation_data_create()
    arm.animation_data.action = act
    for f in range(period + 1):
        pose_fn(arm, f, period)
        for pb in arm.pose.bones:
            for ch in ("rotation_quaternion", "location", "scale"):
                pb.keyframe_insert(ch, frame=f + 1)
    for layer in act.layers:
        for strip in layer.strips:
            for bag in strip.channelbags:
                for curve in bag.fcurves:
                    for key in curve.keyframe_points:
                        key.interpolation = 'LINEAR'
    return act


# ---- 書き出し -------------------------------------------------------------------------------------------

def export(arm, mesh, path):
    # エンジンは、FBX の節の静止の姿勢をバインドポーズとして使う(Resource.cpp の inverseBindPose)。
    # アニメの姿勢のまま書き出すと、ゲームで全部のアニメがその分ずれるので、初期姿勢に戻してから書く
    arm.animation_data.action = None
    for pb in arm.pose.bones:
        pb.matrix_basis.identity()
    bpy.context.view_layer.update()
    bpy.ops.object.select_all(action='DESELECT')
    arm.select_set(True)
    mesh.select_set(True)
    # 設定は rig_slime.py と同じ。面を平らに見せるので、法線は面ごとに書く
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={'ARMATURE', 'MESH'},
                             add_leaf_bones=False, bake_anim=True, bake_anim_use_all_actions=True,
                             bake_anim_use_nla_strips=False, bake_anim_force_startend_keying=True,
                             bake_anim_step=1.0, bake_anim_simplify_factor=0.0,
                             apply_scale_options='FBX_SCALE_UNITS', axis_forward='-Z', axis_up='Y',
                             mesh_smooth_type='FACE', path_mode='STRIP')
    log("exported %s" % path)


def check_bind(path):
    """書き出した FBX を読み直し、骨の静止の姿勢が初期姿勢(スキンのバインド)と同じことを確かめる。最後に呼ぶ(シーンを空にする)"""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path, use_anim=False)
    arm = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
    worst_deg = worst_move = 0.0
    for pb in arm.pose.bones:
        d = pb.bone.matrix_local.inverted() @ pb.matrix
        deg = math.degrees(d.to_quaternion().angle)
        worst_deg = max(worst_deg, min(deg, 360.0 - deg))
        worst_move = max(worst_move, d.translation.length)
    log("bind bones=%d rot=%.3f move=%.5f" % (len(arm.pose.bones), worst_deg, worst_move))
    if worst_deg > 0.1 or worst_move > 0.001:
        raise RuntimeError("FBX の静止の姿勢が初期姿勢ではありません")
