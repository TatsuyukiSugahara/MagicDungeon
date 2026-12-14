# -*- coding: utf-8 -*-
"""
魔女のモデル(生成 AI。骨なし)に骨と重みを付け、簡単なアニメ(待機・歩き・走り)を作って FBX に書き出す(試作)。

  /Applications/Blender.app/Contents/MacOS/Blender -b --python Game/Tools/WitchRig/rig_witch.py -- [--preview <フォルダ>]

入力: Game/Assets/modelData/Witch/witch.fbx(静的なメッシュ。センチメートル・原点が体の中心。Blender の座標でキャラは -Y を向き、左手が +X)
出力: Game/Assets/modelData/Witch/witch_rigged.fbx(骨・重み・アニメ Idle / Walk / Run / Attack / Cast)。メートル・高さ 1.6 m・足元が原点・ゲームの前を向く。
      ゲームはそのまま(拡大や移動の補正なしで)読む
--preview を付けると、骨を重ねた絵とアニメの数コマを描いて書き出す(確かめ用)。
Blender 5.2 で書いた。乱数は使わない。
"""
import bpy, math, os, sys
from mathutils import Vector, Euler

HERE = os.path.dirname(os.path.abspath(__file__))
WITCH_DIR = os.path.normpath(os.path.join(HERE, "..", "..", "Assets", "modelData", "Witch"))
SRC = os.path.join(WITCH_DIR, "witch.fbx")
DST = os.path.join(WITCH_DIR, "witch_rigged.fbx")
ALBEDO = os.path.join(WITCH_DIR, "witch_albedo.png")
FPS = 30

# 大きさと原点: 元の FBX は高さ 1.905 m(Blender に読むとメートル)・原点が体の中心。ゲームで補正しなくて済むよう、
# 高さ TARGET_HEIGHT・足元が原点になるように直してから骨を付け、メートルの値のまま書き出す。
# 下の骨の位置と重みの判定の値は、元の座標(直す前)で書き、to_game / to_src で行き来する
SRC_FOOT_Z = -0.95205
SRC_HEIGHT = 1.90520
TARGET_HEIGHT = 1.6
K = TARGET_HEIGHT / SRC_HEIGHT


# 向き: ゲーム(エンジンの ufbx は FBX の軸の宣言を読んで左手系 Y 上に直す)では、元のモデルのままだと後ろを向く。
# 書き出しの軸の設定では直らない(宣言とデータが一緒に変わる)ので、モデルと骨を Z 軸まわりに 180° 回す(x → -x、y → -y)
def to_game(p):
    return Vector((-p[0] * K, -p[1] * K, (p[2] - SRC_FOOT_Z) * K))


def to_src(p):
    return Vector((-p[0] / K, -p[1] / K, p[2] / K + SRC_FOOT_Z))

# 骨: 名前・頭・尾・親(Blender の座標 [m]。キャラは -Y を向き、左が +X。正面と横の絵と、体の前側の頂点から読んだ値。
# 体は原点より前(-Y)にずれていて、後ろ(+Y)には長い髪が垂れている)
def side_bones(s, tag):
    x = lambda v: v * s
    return [
        ("Shoulder." + tag, (x(0.03), -0.13, 0.45), (x(0.12), -0.13, 0.43), "Chest"),
        ("UpperArm." + tag, (x(0.12), -0.13, 0.43), (x(0.21), -0.13, 0.21), "Shoulder." + tag),
        ("LowerArm." + tag, (x(0.21), -0.13, 0.21), (x(0.31), -0.14, 0.02), "UpperArm." + tag),
        ("Hand." + tag,     (x(0.31), -0.14, 0.02), (x(0.34), -0.15, -0.07), "LowerArm." + tag),
        ("UpperLeg." + tag, (x(0.065), -0.08, 0.0), (x(0.06), -0.08, -0.48), "Hips"),
        ("LowerLeg." + tag, (x(0.06), -0.08, -0.48), (x(0.055), -0.09, -0.85), "UpperLeg." + tag),
        ("Foot." + tag,     (x(0.055), -0.09, -0.85), (x(0.06), -0.20, -0.94), "LowerLeg." + tag),
    ]

BONES = [
    ("Hips",  (0.0, -0.10, 0.0), (0.0, -0.11, 0.12), None),
    ("Spine", (0.0, -0.11, 0.12), (0.0, -0.13, 0.27), "Hips"),
    ("Chest", (0.0, -0.13, 0.27), (0.0, -0.13, 0.46), "Spine"),
    ("Neck",  (0.0, -0.12, 0.47), (0.0, -0.10, 0.56), "Chest"),
    ("Head",  (0.0, -0.10, 0.56), (0.0, -0.08, 0.85), "Neck"),
] + side_bones(1.0, "L") + side_bones(-1.0, "R")


def load_mesh():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=SRC)
    mesh = [o for o in bpy.data.objects if o.type == 'MESH'][0]
    mesh.name = "Witch"
    from mathutils import Matrix
    mesh.data.transform(mesh.matrix_world)            # 読み込んだ物の変換をメッシュへ焼き込む
    mesh.matrix_world = Matrix.Identity(4)
    mesh.data.transform(Matrix.Translation((0.0, 0.0, -SRC_FOOT_Z * K)) @ Matrix.Rotation(math.pi, 4, 'Z') @ Matrix.Scale(K, 4))
    return mesh


def build_armature():
    data = bpy.data.armatures.new("WitchArmature")
    arm = bpy.data.objects.new("WitchArmature", data)
    bpy.context.scene.collection.objects.link(arm)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode='EDIT')
    for name, head, tail, parent in BONES:
        b = data.edit_bones.new(name)
        b.head = to_game(head); b.tail = to_game(tail); b.roll = 0.0
        if parent:
            b.parent = data.edit_bones[parent]
            b.use_connect = (b.head - data.edit_bones[parent].tail).length < 1e-4
    bpy.ops.object.mode_set(mode='OBJECT')
    return arm


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    preview = argv[argv.index("--preview") + 1] if "--preview" in argv else None
    mesh = load_mesh()
    arm = build_armature()
    print("[rig] bones=%d verts=%d" % (len(arm.data.bones), len(mesh.data.vertices)))
    if "--rest" in argv:
        render_rest(mesh, arm, preview)
        return
    split_legs(mesh)
    separate_arms(mesh)
    bind(mesh, arm)
    acts = animate(arm)
    export(arm, mesh)
    if preview:
        render_anim(mesh, arm, preview, acts)


def setup_preview_scene(mesh):
    mat = bpy.data.materials.new("W"); mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    tex = mat.node_tree.nodes.new("ShaderNodeTexImage"); tex.image = bpy.data.images.load(ALBEDO)
    mat.node_tree.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    mesh.data.materials.clear(); mesh.data.materials.append(mat)
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_WORKBENCH'; sc.display.shading.color_type = 'TEXTURE'; sc.display.shading.light = 'FLAT'
    sc.render.resolution_x = 600; sc.render.resolution_y = 1000
    cd = bpy.data.cameras.new("C"); cd.type = 'ORTHO'; cd.ortho_scale = 1.8
    cam = bpy.data.objects.new("C", cd); sc.collection.objects.link(cam); sc.camera = cam
    return cam


def render_from(cam, pos, path):
    target = Vector((0.0, 0.0, TARGET_HEIGHT * 0.5))   # 足元が原点なので、体の中心を向く
    cam.location = target + Vector(pos)
    cam.rotation_euler = (-Vector(pos)).normalized().to_track_quat('-Z', 'Y').to_euler()
    bpy.context.scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


def render_rest(mesh, arm, out):
    cam = setup_preview_scene(mesh)
    arm.show_in_front = True
    arm.data.display_type = 'STICK'
    # Workbench でも骨を描くためにオーバーレイは使えないので、骨の位置に細い棒のメッシュを置く
    for b in arm.data.bones:
        h = arm.matrix_world @ b.head_local; t = arm.matrix_world @ b.tail_local
        bpy.ops.mesh.primitive_cylinder_add(radius=0.008, depth=(t - h).length, location=(h + t) / 2)
        c = bpy.context.active_object
        c.rotation_euler = (t - h).normalized().to_track_quat('Z', 'Y').to_euler()
        m = bpy.data.materials.new("bone"); m.diffuse_color = (1.0, 0.1, 0.1, 1.0)
        c.data.materials.append(m); c.show_in_front = True
    bpy.context.scene.display.shading.color_type = 'MATERIAL'
    for o in bpy.data.objects:
        if o.type == 'MESH' and o.name != "Witch":
            o.color = (1, 0, 0, 1)
    sc = bpy.context.scene
    sc.display.shading.color_type = 'TEXTURE'
    render_from(cam, (0, 4, 0), os.path.join(out, "rest_front.png"))   # キャラは +Y を向く
    render_from(cam, (4, 0, 0), os.path.join(out, "rest_side.png"))



# ---- 重み ----------------------------------------------------------------------------------------
LEG_GROUPS = {"L": ["UpperLeg.L", "LowerLeg.L", "Foot.L"], "R": ["UpperLeg.R", "LowerLeg.R", "Foot.R"]}
ARM_GROUPS = [n for n, *_ in BONES if n.split(".")[0] in ("Shoulder", "UpperArm", "LowerArm", "Hand")]
MAX_INFLUENCES = 4   # エンジンのスキンは 1 頂点 4 本まで
BACK_BLEND_LOW = -0.25   # 背中側の髪・ケープを腰から胸へ混ぜる高さの範囲 [m]
BACK_BLEND_HIGH = 0.15
COAT_FOLLOW = 0.15   # ローブが同じ側の太ももに付いてくる割合(0.35 では、走ると前の裾がとがって伸びた。ローブは前が開いていて、足はその間を通る)


def split_legs(mesh):
    """左右の足をつないでいる面を消す(生成 AI のメッシュは、足の間に面が張られていて、足を開くと引き伸ばされる)。
    足の範囲(in_legs)で、頂点が左右(x の正負)の両方にある面を消す"""
    import bmesh
    bm = bmesh.new(); bm.from_mesh(mesh.data)
    M = mesh.matrix_world   # 単位行列(to_src で元の座標に戻して判定する)
    def in_legs(v):
        p = to_src(M @ v.co)
        # ローブの裾より下の足とブーツ、または裾より上の足の太さの範囲(太ももの内側の、左右の足をつなぐ面)
        return (p.z < LEG_SPLIT_Z and abs(p.x) < 0.16) or (p.z < -0.1 and abs(p.x) < 0.14 and -0.20 < p.y < 0.04)
    bridge = [f for f in bm.faces
              if all(in_legs(v) for v in f.verts)
              and any(to_src(M @ v.co).x >= LEG_SPLIT_GAP for v in f.verts)
              and any(to_src(M @ v.co).x < LEG_SPLIT_GAP for v in f.verts)]
    bmesh.ops.delete(bm, geom=bridge, context='FACES')
    bm.to_mesh(mesh.data); bm.free()
    print("[rig] split legs: removed %d faces" % len(bridge))


LEG_SPLIT_Z = -0.64      # ローブの裾(一番下は z ≒ -0.635)より下 [m]
LEG_SPLIT_GAP = 0.0      # 頂点の側は x の符号で決める(bind と同じ。0 以上が左)


# ---- 腕(袖)の切り離し ---------------------------------------------------------------------------
# メッシュは 1 枚につながっていて(リメッシュ)、ローブが肩から袖まで続いている。自動の重みではローブ全体が腕に付くので、
# 形で袖を決める: 腕の線(上腕・前腕・手)からの距離が ARM_RADIUS 以内・線の範囲の中・面が線から外を向く頂点を袖らしいとし、
# UV の島ごとに多数決する(separate_arms)
ARM_RADIUS = 0.12        # 袖(ベル袖の袖口を含む)の太さ [m](元の座標。色を塗った絵で、袖が入りローブが入らない値を選んだ)
ARM_FACING = 0.3         # 面の向きと、腕の線から頂点への向きの内積の下限(ローブの横の面を外す)
ARM_SPLIT_Z = 0.36       # これより下(脇より下)で、袖と袖以外の境目を切り開く
CUFF_RADIUS = 0.15       # 袖口(手の骨と、前腕の CUFF_T より先)の判定の半径 [m]
CUFF_T = 0.5
ISLAND_MAX_EXTENT = 0.35      # 細長い島(腕に沿うローブの縁の帯)は袖にしない。中心から一番遠い頂点までの距離の上限 [m]
ISLAND_CENTER_RADIUS = 0.095  # 袖の島の中心と腕の線の距離の上限 [m](0.12 では、前腕の内側のローブの縁の島が入り、走ると手の先にとげが出た)
SHOULDER_BLEND_Z = 0.38  # これより上の袖は肩の骨と混ぜる
ARM_TAG = {"L": "_arm_L", "R": "_arm_R"}   # 袖の判定を持ち越す一時的な頂点グループ(書き出す前に消す)


def arm_segments():
    return [(n, Vector(h), Vector(t)) for n, h, t, _ in BONES
            if n.split(".")[0] in ("UpperArm", "LowerArm", "Hand")]


def nearest_arm_bone(p, segs):
    """元の座標の点 p から一番近い腕の骨と距離・腕の線からの向き。線の範囲の外なら None"""
    from mathutils.geometry import intersect_point_line
    best = None
    for n, a, b in segs:
        _, t = intersect_point_line(p, a, b)
        if t < -0.15 or t > 1.0:
            continue
        c = a + (b - a) * max(0.0, min(1.0, t))
        d = (p - c).length
        if best is None or d < best[0]:
            best = (d, n, p - c, t)
    return best


def uv_islands(bm):
    """面ごとの UV の島の番号(共有する辺の UV が両側の面で一致すれば同じ島)"""
    uv = bm.loops.layers.uv.active
    key = lambda l: (round(l[uv].uv.x, 5), round(l[uv].uv.y, 5))
    island = {}
    n = 0
    for f in bm.faces:
        if f in island:
            continue
        stack = [f]; island[f] = n
        while stack:
            x = stack.pop()
            for l in x.loops:
                for lf in l.edge.link_loops:
                    g = lf.face
                    if g is x or g in island:
                        continue
                    if {key(l), key(l.link_loop_next)} == {key(lf), key(lf.link_loop_next)}:
                        island[g] = n; stack.append(g)
        n += 1
    return island


def arm_side_of_vertex(v, segs):
    """袖らしい頂点か(腕の線からの距離・線の範囲・面の向き)。袖なら "L" / "R" """
    best = nearest_arm_bone(to_src(v.co), segs)
    if best is None:
        return None
    d, name, radial, t = best
    if name.startswith("Hand.") or (name.startswith("LowerArm.") and t > CUFF_T):
        # 袖口のフリルは面の向きがばらばらなので、距離だけで見る(島ごとの多数決で、手の下のローブは入らない)
        return name.split(".")[1] if d <= CUFF_RADIUS else None
    if d > ARM_RADIUS or radial.length < 1e-6:
        return None
    nrm = Vector((-v.normal.x, -v.normal.y, v.normal.z))   # モデルを 180° 回したので、元の向きに戻す
    return name.split(".")[1] if radial.normalized().dot(nrm) > ARM_FACING else None


def separate_arms(mesh):
    """袖を、UV の島ごとに決めて切り離す。
    頂点ごとの判定(arm_side_of_vertex)を島の中で多数決し、島ごと袖か袖以外かを決める(境目がテクスチャの区画の縁に沿い、
    ギザギザにならない)。脇より下(ARM_SPLIT_Z)では、袖と袖以外の境目の辺を切り開く(面を消さないので穴が開かない)。
    袖の頂点に一時的な頂点グループ(ARM_TAG)を付けて bind へ渡す"""
    import bmesh
    segs = arm_segments()
    bm = bmesh.new(); bm.from_mesh(mesh.data); bm.normal_update()
    island = uv_islands(bm)
    vside = {v: arm_side_of_vertex(v, segs) for v in bm.verts}
    votes = {}
    for f, i in island.items():
        c = votes.setdefault(i, [0, 0, 0])
        for v in f.verts:
            c[2] += 1
            if vside[v] == "L": c[0] += 1
            elif vside[v] == "R": c[1] += 1
    iside = {i: ("L" if c[0] * 2 > c[2] else ("R" if c[1] * 2 > c[2] else None)) for i, c in votes.items()}
    # 島の中心も腕の線の近くにあること(袖口のフリルは腕を囲むので中心が近い。手のそばのローブのかけらは中心が離れている)
    centers = {}
    for f, i in island.items():
        c = centers.setdefault(i, [Vector((0.0, 0.0, 0.0)), 0])
        for v in f.verts:
            c[0] += to_src(v.co); c[1] += 1
    extents = {}
    for f, i in island.items():
        ctr = centers[i][0] / centers[i][1]
        for v in f.verts:
            extents[i] = max(extents.get(i, 0.0), (to_src(v.co) - ctr).length)
    for i, side in list(iside.items()):
        if side is None:
            continue
        best = nearest_arm_bone(centers[i][0] / centers[i][1], segs)
        if best is None or best[0] > ISLAND_CENTER_RADIUS or extents[i] > ISLAND_MAX_EXTENT:
            iside[i] = None
    fside = {f: iside[island[f]] for f in bm.faces}
    cut = [e for e in bm.edges
           if len(e.link_faces) == 2 and fside[e.link_faces[0]] != fside[e.link_faces[1]]
           and all(to_src(v.co).z < ARM_SPLIT_Z for v in e.verts)]
    bmesh.ops.split_edges(bm, edges=cut)
    # 切り開いたあと、頂点の側 = つながる面の側の多数決(肩の上では袖とケープが混ざる)
    dl = bm.verts.layers.deform.verify()
    tag_index = {t: mesh.vertex_groups.new(name=name).index for t, name in ARM_TAG.items()}
    counts = {"L": 0, "R": 0}
    for v in bm.verts:
        sides = [fside.get(f) for f in v.link_faces]
        for t in ("L", "R"):
            if sides and sides.count(t) * 2 > len(sides):
                v[dl][tag_index[t]] = 1.0
                counts[t] += 1
    bm.to_mesh(mesh.data); bm.free()
    print("[rig] arms: islands=%d cut edges=%d verts L=%d R=%d"
          % (sum(1 for x in iside.values() if x), len(cut), counts["L"], counts["R"]))


def arm_side_of(mesh, v):
    for t, name in ARM_TAG.items():
        gi = mesh.vertex_groups[name].index
        if any(g.group == gi and g.weight > 0.5 for g in v.groups):
            return t
    return None


def arm_weights(p, t):
    """袖の頂点の重み: 同じ側の腕の骨に、近さで付ける(上位 2 本)。肩のあたりは肩の骨と混ぜる"""
    segs = [(n, a, b) for n, a, b in arm_segments() if n.endswith("." + t)]
    from mathutils.geometry import intersect_point_line
    ws = []
    for n, a, b in segs:
        _, tt = intersect_point_line(p, a, b)
        c = a + (b - a) * max(0.0, min(1.0, tt))
        ws.append((1.0 / ((p - c).length ** 2 + 1e-4) ** 2, n))
    ws.sort(reverse=True)
    top = ws[:2]
    total = sum(x for x, _ in top)
    w = {n: x / total for x, n in top}
    if p.z > SHOULDER_BLEND_Z:
        k = min(1.0, (p.z - SHOULDER_BLEND_Z) / 0.05) * 0.5
        w = {n: x * (1.0 - k) for n, x in w.items()}
        w["Shoulder." + t] = w.get("Shoulder." + t, 0.0) + k
    return w


def bind(mesh, arm):
    """自動の重み(熱拡散)を付けてから、生成 AI のモデルで崩れやすい所を直す。"""
    bpy.ops.object.select_all(action='DESELECT')
    mesh.select_set(True); arm.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.parent_set(type='ARMATURE_AUTO')
    groups = {g.name: g for g in mesh.vertex_groups}
    for v in mesh.data.vertices:
        p = to_src(mesh.matrix_world @ v.co)   # 元の座標で判定する
        w = {mesh.vertex_groups[g.group].name: g.weight for g in v.groups if g.weight > 0.0}
        side = "L" if p.x >= 0.0 else "R"
        other = "R" if side == "L" else "L"
        arm_side = arm_side_of(mesh, v)
        for n in list(w):
            if n.startswith("_arm_"):
                w.pop(n)
        if arm_side is not None:
            w = arm_weights(p, arm_side)                       # 袖
        elif p.z > 0.62:
            w = {"Head": 1.0}                                   # 帽子と頭
        elif p.y > 0.0 and p.z > 0.5:
            w = {"Head": 1.0}                                   # 背中側の髪(頭の高さ)
        elif p.y > 0.0 and p.z > BACK_BLEND_LOW:
            # 背中側の髪とケープ。腰の高さでは胸と腰へなめらかに混ぜる(きっぱり分けると、体をひねったときに境目が伸びる)
            k = max(0.0, min(1.0, (p.z - BACK_BLEND_LOW) / (BACK_BLEND_HIGH - BACK_BLEND_LOW)))
            k = k * k * (3.0 - 2.0 * k)
            w = {"Chest": k, "Hips": 1.0 - k} if k < 1.0 else {"Chest": 1.0}
        elif p.z < 0.05:
            # ローブの裾(z ≒ -0.6)より下はすべて足とブーツ。裾より上は、足の太さの範囲だけを足とする
            # ローブの裾より下は足とブーツ(ローブの裾の角(z ≒ -0.62・|x| ≒ 0.33)を入れない)。裾より上は足の太さの範囲だけ
            # (前は -0.20 まで。ローブの前の縁 y ≒ -0.26 を入れない)
            in_leg = (p.z < LEG_SPLIT_Z and abs(p.x) < 0.16) or (abs(p.x) < 0.14 and -0.20 < p.y < 0.04 and p.z < -0.05)
            if in_leg:
                for n in LEG_GROUPS[other]:
                    w.pop(n, None)                              # 反対の足から外す(足がつながらない)
                for n in ARM_GROUPS:
                    w.pop(n, None)
                if not w:
                    w = {LEG_GROUPS[side][0]: 1.0}
            else:
                # ローブとスカート: 腰に付け、同じ側の太ももに少し付いてくる(裾は伸びすぎない程度)
                follow = COAT_FOLLOW if abs(p.x) > 0.03 else 0.0
                w = {"Hips": 1.0 - follow}
                if follow > 0.0:
                    w[LEG_GROUPS[side][0]] = follow
        if arm_side is None and abs(p.x) > 0.15 and p.z < 0.62:
            for n in ("Neck", "Head"):
                w.pop(n, None)                                  # 肩のケープを首・頭に付けない(頭を動かすと引っ張られる)
        if arm_side is None:
            # 袖でない所(ローブ・胴)は腕に付けない。肩のケープだけ、肩の骨に付いてよい
            for n in ARM_GROUPS:
                if n.startswith("Shoulder.") and p.z > SHOULDER_BLEND_Z:
                    continue
                w.pop(n, None)
            if not w:
                w = {("Spine" if p.z < 0.27 else "Chest"): 1.0}
        # 4 本までにして足して 1 にする
        top = sorted(w.items(), key=lambda kv: -kv[1])[:MAX_INFLUENCES]
        total = sum(x for _, x in top) or 1.0
        for gi in [g.group for g in v.groups]:   # 先に番号を集める(消しながら v.groups を回すと参照がずれる)
            mesh.vertex_groups[gi].remove([v.index])
        for n, x in top:
            groups[n].add([v.index], x / total, 'REPLACE')
    for name in ARM_TAG.values():
        mesh.vertex_groups.remove(mesh.vertex_groups[name])   # 一時的なグループは書き出さない
    print("[rig] bound")


# ---- アニメ --------------------------------------------------------------------------------------
D = math.radians
# 下向きの骨: 前振り +X、膝 -X、肘 +X。上向きの骨: 前傾 -X。
SWING_SIGN = 1.0


def keyed(f, keys, loop=False):
    """手付けキーを単調な三次 Hermite 曲線で補間する。

    通過点では速度をつなぎ、極値では止める。全キーで停止する smoothstep と違い、
    接地中の脚を連続して送れる。ループ端は前後のキーから同じ接線を求める。
    """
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


def turn(b, name, axis, f, keys, loop=False):
    """角度のキーは度で記述。移動は別にメートルで指定する。"""
    b[name].rotation_euler[axis] = D(keyed(f, keys, loop))


def make_action(arm, name, period, pose_fn):
    """手付けの疎なキーを30 fpsで焼く。終端を modulo で先頭へ置換しない。"""
    act = bpy.data.actions.new(name)
    act.use_fake_user = True
    arm.animation_data_create()
    arm.animation_data.action = act
    for f in range(period + 1):
        for pb in arm.pose.bones:
            pb.rotation_mode = 'XYZ'
            pb.rotation_euler = (0.0, 0.0, 0.0)
            pb.location = (0.0, 0.0, 0.0)
        pose_fn(arm.pose.bones, f, period)
        for pb in arm.pose.bones:
            pb.keyframe_insert("rotation_euler", frame=f + 1)
            pb.keyframe_insert("location", frame=f + 1)
    # 補間済みのサンプルを再度ベジェ補間して関節を行き過ぎさせない。
    for layer in act.layers:
        for strip in layer.strips:
            for bag in strip.channelbags:
                for curve in bag.fcurves:
                    for key in curve.keyframe_points:
                        key.interpolation = 'LINEAR'
    print("[rig] action %s frames=%d duration=%.3fs" % (name, period + 1, period / FPS))
    return act


def pose_idle(b, f, P):
    """左に重みを預け、右手を軽く構える。胸→首→手の順に呼吸が抜ける。"""
    turn(b, "Hips", 2, f, [(0,-1),(35,-1.5),(80,-0.5),(120,-1)], True)
    b["Hips"].location.x = K * keyed(f, [(0,-.008),(40,-.012),(85,-.004),(120,-.008)], True)
    b["Hips"].location.y = K * keyed(f, [(0,-.006),(38,-.002),(78,-.007),(120,-.006)], True)
    turn(b, "Spine", 2, f, [(0,1),(45,1.5),(90,.5),(120,1)], True)
    turn(b, "Chest", 0, f, [(0,-.5),(32,1),(72,-.8),(120,-.5)], True)
    turn(b, "Chest", 1, f, [(0,3),(50,4),(90,2),(120,3)], True)
    turn(b, "Head", 0, f, [(0,1),(43,-.3),(84,1.3),(120,1)], True)
    turn(b, "Head", 1, f, [(0,-3),(50,-1),(90,-4),(120,-3)], True)
    turn(b, "Head", 2, f, [(0,-2),(65,-1),(100,-2.5),(120,-2)], True)
    for side, elbow, spread in (("L",8,-2),("R",22,3)):
        b["UpperArm." + side].rotation_euler.z = D(spread)
        turn(b, "LowerArm." + side, 0, f, [(0,elbow),(48,elbow+2),(88,elbow-1),(120,elbow)], True)
        turn(b, "Hand." + side, 0, f, [(0,-3),(55,-1),(96,-4),(120,-3)], True)


def gait(b, f, P, running):
    """接地→荷重→離地→回収→次の接地。値は周期の割合と角度。

    Run は0.6秒/3m、片脚の接地約0.16秒で約0.8mを後方へ送る設計。
    飛行区間を含むため足の前後幅を3mにしない。Walk の基準速度は約1.6m/s。
    速度に応じた再生倍率・足固定IKがないため全速度での無滑走は保証しない。
    """
    if running:
        # 0.6秒で左右各1歩。5m/sでは1周3m（1歩1.5m）。
        # 接地は約0.14秒、足を約0.7m送る想定。残りは飛行と回収に使う。
        thigh = [(0,32),(.10,12),(.24,-27),(.39,-20),(.61,29),(.78,43),(1,32)]
        knee = [(0,-16),(.10,-27),(.24,-16),(.43,-105),(.60,-110),(.82,-36),(1,-16)]
        foot = [(0,-14),(.10,8),(.24,30),(.43,10),(.70,-12),(1,-14)]
        # 後ろ振りでは上腕+肘も負になるようにし、手を肩より後ろへ抜く。
        swing = [(0,-27),(.08,-30),(.30,-8),(.56,16),(.76,7),(1,-27)]
        elbow = [(0,25),(.10,24),(.32,32),(.59,42),(.78,35),(1,25)]
        for side, offset, outward in (("L",0,1),("R",.5,-1)):
            phase = (f / P + offset) % 1
            for bone, keys in (("UpperLeg",thigh),("LowerLeg",knee),("Foot",foot),
                               ("UpperArm",swing),("LowerArm",elbow)):
                turn(b, bone + "." + side, 0, phase, keys, True)
            # レストの上腕は外へ傾いているので内へ14度戻して脇を締める。
            # 外開きは L:+Z / R:-Z。前腕にだけ小さな外開きを足す。
            b["UpperArm." + side].rotation_euler.z = D(-outward * 14)
            b["LowerArm." + side].rotation_euler.z = D(outward * keyed(
                phase, [(0,8),(.30,10),(.60,12),(.82,10),(1,8)], True))
            turn(b, "Hand." + side, 0, (phase-.09)%1,
                 [(0,4),(.12,7),(.38,-3),(.62,-10),(.82,-2),(1,4)], True)
            b["Hand." + side].rotation_euler.z = D(outward * keyed(
                (phase-.12)%1, [(0,-3),(.40,1),(.65,3),(1,-3)], True))
            # 膝をわずかに内へ。すねの外開きは跳ね上げ時だけ強める。
            b["UpperLeg." + side].rotation_euler.z = D(-outward * keyed(
                phase, [(0,1),(.24,1.5),(.55,3),(.80,2),(1,1)], True))
            b["LowerLeg." + side].rotation_euler.z = D(outward * keyed(
                phase, [(0,1),(.24,2),(.46,9),(.62,10),(.85,3),(1,1)], True))
        phase = f / P
        step = (phase * 2) % 1
        b["Hips"].location.y = K * keyed(step,
            [(0,-.025),(.20,-.043),(.55,-.012),(.76,.002),(1,-.025)], True)
        b["Hips"].location.x = K * keyed(phase,
            [(0,0),(.24,-.010),(.50,0),(.74,.010),(1,0)], True)
        turn(b, "Hips", 1, phase, [(0,3),(.24,0),(.5,-3),(.74,0),(1,3)], True)
        turn(b, "Hips", 2, phase, [(0,0),(.25,-1.5),(.5,0),(.75,1.5),(1,0)], True)
        b["Spine"].rotation_euler.x = D(-3)
        b["Spine"].rotation_euler.z = -b["Hips"].rotation_euler.z * .7
        turn(b, "Chest", 0, (step-.04)%1,
             [(0,1.5),(.25,1),(.70,2),(1,1.5)], True)
        turn(b, "Chest", 1, (phase-.06)%1, [(0,-3),(.5,3),(1,-3)], True)
        return
    else:
        thigh = [(0,24),(.15,10),(.40,-18),(.58,-23),(.77,13),(.90,26),(1,24)]
        knee = [(0,-8),(.12,-18),(.38,-8),(.58,-30),(.72,-57),(.90,-15),(1,-8)]
        foot = [(0,-16),(.15,3),(.40,20),(.60,24),(.78,-8),(1,-16)]
        swing = [(0,-12),(.12,-15),(.40,6),(.60,16),(.80,7),(1,-12)]
        elbow = [(0,16),(.28,22),(.58,12),(.82,18),(1,16)]
    for side, offset, sign in (("L",0,-1),("R",.5,1)):
        phase = (f / P + offset) % 1
        for bone, keys in (("UpperLeg",thigh),("LowerLeg",knee),("Foot",foot),
                           ("UpperArm",swing),("LowerArm",elbow)):
            turn(b, bone + "." + side, 0, phase, keys, True)
        b["UpperArm." + side].rotation_euler.z = D(sign * (5 if running else 2))
        turn(b, "Hand." + side, 0, (phase-.06)%1, [(0,-6),(.4,3),(.7,-2),(1,-6)], True)
    phase = f / P
    step = (phase * 2) % 1
    b["Hips"].location.y = K * keyed(step, [(0,-.055),(.22,-.095),(.56,-.025),(.78,.015),(1,-.055)] if running
                                            else [(0,-.027),(.20,-.033),(.62,-.008),(1,-.027)], True)
    b["Hips"].location.x = K * keyed(phase, [(0,0),(.22,-.012),(.50,0),(.72,.012),(1,0)], True)
    turn(b, "Hips", 1, phase, [(0,4),(.22,0),(.5,-4),(.72,0),(1,4)], True)
    turn(b, "Chest", 1, (phase-.06)%1, [(0,-5),(.5,5),(1,-5)], True)
    b["Spine"].rotation_euler.x = D(-8 if running else -2)
    turn(b, "Chest", 0, step, [(0,-2),(.30,-4 if running else -1),(.72,-1),(1,-2)], True)
    turn(b, "Head", 0, (step-.10)%1, [(0,7 if running else 2),(.4,9 if running else 3),(1,7 if running else 2)], True)


def pose_walk(b, f, P):
    gait(b, f, P, False)


def pose_run(b, f, P):
    gait(b, f, P, True)
    # 胸を張った小さな前傾を首で戻し、頭の向きと視線の揺れを抑える。
    b["Neck"].rotation_euler.x = -(b["Spine"].rotation_euler.x + b["Chest"].rotation_euler.x)
    b["Head"].rotation_euler.y = -(b["Hips"].rotation_euler.y + b["Chest"].rotation_euler.y)
    b["Head"].rotation_euler.z = -(b["Hips"].rotation_euler.z + b["Spine"].rotation_euler.z)


def combat_keys(b, f, channels):
    for name, axis, keys in channels:
        turn(b, name, axis, f, keys)


def combat_step(b, f, P):
    """全身再生でも移動を妨げにくい、小さな踏み替え。両端は完全にゼロ。"""
    combat_keys(b, f, [
        ("UpperLeg.L",0,[(0,0),(3,4),(6,10),(10,8),(P,0)]),
        ("UpperLeg.R",0,[(0,0),(3,-3),(6,-6),(11,-4),(P,0)]),
        ("LowerLeg.L",0,[(0,0),(3,-8),(6,-14),(11,-10),(P,0)]),
        ("LowerLeg.R",0,[(0,0),(3,-5),(7,-8),(12,-5),(P,0)]),
        ("Foot.L",0,[(0,0),(4,3),(8,4),(P,0)]),
        ("Foot.R",0,[(0,0),(4,6),(9,9),(P,0)]),
    ])
    b["Hips"].location.y = K * keyed(f, [(0,0),(3,-.012),(6,-.022),(11,-.014),(P,0)])


def pose_attack(b, f, P):
    """3fの溜め→5fで前方を払う→8fまで振り抜き→20fで戻る。"""
    combat_step(b, f, P)
    combat_keys(b, f, [
        ("Hips",1,[(0,0),(2,5),(5,-7),(9,-6),(16,-1),(20,0)]),
        ("Spine",0,[(0,0),(3,2),(5,-5),(9,-4),(16,-1),(20,0)]),
        ("Chest",1,[(0,0),(3,16),(5,-18),(8,-24),(12,-15),(20,0)]),
        ("Head",1,[(0,0),(3,-8),(6,10),(10,15),(16,4),(20,0)]),
        ("UpperArm.R",0,[(0,0),(3,-18),(5,66),(8,72),(11,58),(16,18),(20,0)]),
        # 右腕を水平に振る: 前へ上げた腕(X 回転のあと)を、骨の軸(下向き)まわりの Y 回転で振る(+Y で手が右、-Y で左)。
        # 構えで右へ引き、払いで体の前を横切って左へ振り抜く(演出は右から左へ流れる。前は Z 回転で、逆向きの裏拳になっていた)
        ("UpperArm.R",1,[(0,0),(3,40),(5,10),(8,-80),(12,-65),(20,0)]),
        ("UpperArm.R",2,[(0,0),(3,-12),(8,0),(20,0)]),
        ("LowerArm.R",0,[(0,0),(3,58),(5,24),(7,12),(11,22),(16,16),(20,0)]),
        ("Hand.R",0,[(0,0),(3,-12),(5,-18),(8,9),(12,4),(20,0)]),
        ("UpperArm.L",0,[(0,0),(3,15),(6,-10),(10,-7),(17,3),(20,0)]),
        ("UpperArm.L",2,[(0,0),(4,-8),(10,-5),(20,0)]),
        ("LowerArm.L",0,[(0,0),(4,24),(8,32),(14,16),(20,0)]),
    ])


def pose_cast(b, f, P):
    """右手で前へ放ち、左手は胸の下で支える。3f溜め、5f放出、決めを長く残す。"""
    combat_step(b, f, P)
    combat_keys(b, f, [
        ("Spine",0,[(0,0),(3,3),(5,-5),(8,-3),(14,-2),(25,0)]),
        ("Chest",1,[(0,0),(3,8),(5,-8),(10,-10),(17,-6),(25,0)]),
        ("Head",0,[(0,0),(4,1),(7,5),(14,3),(25,0)]),
        ("Head",1,[(0,0),(3,-4),(7,6),(16,4),(25,0)]),
        ("UpperArm.R",0,[(0,0),(3,12),(5,78),(7,74),(13,72),(18,50),(25,0)]),
        ("UpperArm.R",2,[(0,0),(3,7),(5,-8),(13,-8),(20,1),(25,0)]),
        ("LowerArm.R",0,[(0,0),(3,65),(5,14),(7,20),(13,18),(19,30),(25,0)]),
        ("Hand.R",0,[(0,0),(3,12),(5,-20),(8,-14),(15,-12),(21,4),(25,0)]),
        ("UpperArm.L",0,[(0,0),(3,16),(6,34),(12,32),(18,22),(25,0)]),
        ("UpperArm.L",2,[(0,0),(3,-8),(7,4),(16,3),(25,0)]),
        ("LowerArm.L",0,[(0,0),(3,42),(7,50),(14,46),(20,26),(25,0)]),
        ("Hand.L",0,[(0,0),(4,-8),(9,-14),(17,-8),(25,0)]),
    ])


def animate(arm):
    bpy.context.scene.render.fps = FPS
    bpy.context.scene.render.fps_base = 1.0
    return [make_action(arm, "Idle", 120, pose_idle),
            make_action(arm, "Walk", 36, pose_walk),
            make_action(arm, "Run", 18, pose_run),
            make_action(arm, "Attack", 20, pose_attack),
            make_action(arm, "Cast", 25, pose_cast)]


def export(arm, mesh):
    bpy.ops.object.select_all(action='DESELECT')
    arm.select_set(True); mesh.select_set(True)
    bpy.ops.export_scene.fbx(filepath=DST, use_selection=True, object_types={'ARMATURE', 'MESH'},
                             add_leaf_bones=False, bake_anim=True, bake_anim_use_all_actions=True,
                             bake_anim_use_nla_strips=False, bake_anim_force_startend_keying=True,
                             bake_anim_step=1.0, bake_anim_simplify_factor=0.0,
                             # 単位をメートル(scale 1)にして値をそのまま書く(エンジンは FBX の単位を変換しない)。
                             # 前の軸は既定のまま(ufbx は軸の宣言を読んで直すので、ここを変えても向きは変わらない。向きは to_game で回す)
                             apply_scale_options='FBX_SCALE_UNITS', axis_forward='-Z', axis_up='Y',
                             path_mode='STRIP')
    print("[rig] exported %s" % DST)


def render_anim(mesh, arm, out, acts):
    os.makedirs(out, exist_ok=True)
    cam = setup_preview_scene(mesh)
    cam.data.ortho_scale = 2.1
    for act in acts:
        arm.animation_data.action = act
        P = int(act.frame_range[1] - act.frame_range[0])
        # 溜め・放出・振り抜き・戻りと、ループの接地/回収を落とさず見る。
        frames = ([1, 4, 6, 9, 14, P + 1] if act.name in ("Attack", "Cast")
                  else [1, 1 + P // 8, 1 + P // 4, 1 + P // 2, 1 + 3 * P // 4, P + 1])
        for k, f in enumerate(frames):
            bpy.context.scene.frame_set(f)
            render_from(cam, (4, 0, 0), os.path.join(out, "%s_side_%d.png" % (act.name, k)))
            render_from(cam, (0, 4, 0), os.path.join(out, "%s_front_%d.png" % (act.name, k)))
            render_from(cam, (3, 4, 0), os.path.join(out, "%s_threequarter_%d.png" % (act.name, k)))


if __name__ == "__main__":
    main()
