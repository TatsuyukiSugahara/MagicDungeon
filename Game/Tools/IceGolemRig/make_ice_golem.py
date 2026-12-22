# -*- coding: utf-8 -*-
"""
アイスゴーレムの形・色・骨・アニメを最初から作り、FBX と色のテクスチャを書き出す(09 §15)。

  "C:/Program Files/Blender Foundation/Blender 4.5/blender.exe" -b --python Game/Tools/IceGolemRig/make_ice_golem.py -- [--preview <フォルダ>]

入力: なし(元のモデルは無い。石の塊と氷の柱を組んで作る)
出力: Game/Assets/modelData/IceGolem/ice_golem_rigged.fbx(骨 13 本・重み・アニメ Idle / Walk / Attack)・ice_golem_albedo.png・ice_golem_emissive.png(目と胸の芯)
      メートル・底が原点・顔が +Y(ゲームの前)。ゲームはそのまま(拡大や移動の補正なしで)読む
--preview を付けると、立ち姿とアニメの数コマを描いて書き出す(確かめ用)。
Blender 4.5 で書いた。乱数は種を固定する。数値の検査(大きさ・角度・沈み込み・足の滑り)に外れたら止まる。
座標: +Z が上、+Y が前、キャラの左が -X。
"""
import bpy, bmesh, math, os, random, sys
from mathutils import Euler, Matrix, Quaternion, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
GOLEM_DIR = os.path.normpath(os.path.join(HERE, "..", "..", "Assets", "modelData", "IceGolem"))
DST = os.path.join(GOLEM_DIR, "ice_golem_rigged.fbx")
ALBEDO = os.path.join(GOLEM_DIR, "ice_golem_albedo.png")
EMISSIVE = os.path.join(GOLEM_DIR, "ice_golem_emissive.png")
FPS = 30
SEED = 11
BAKE_SIZE = 1024
MAX_TRIANGLES = 5000

# 目標の大きさ [m](09 §15.2)。腕を含む幅・頭の上まで(どちらも氷の柱を除く)
TARGET_WIDTH = 1.40
TARGET_HEAD_TOP = 1.65
SIZE_TOLERANCE = 0.03

# 塊の中の辺の角度 [度]。ゲームの輪郭線は 60° を超えた折り目から出るので、これ以下にそろえる
MAX_FOLD = 53.0
FOLD_LIMIT = 55.0
CAP_FOLD = 75.0      # 柱の底(埋まっている)はこれ以上でよい

# 面の種類
ROCK, ICE, EYE, CORE = 0, 1, 2, 3      # CORE は光る氷(胸の芯)

rng = random.Random(SEED)
parts = []           # (オブジェクト, 骨の名前)

# ---- 骨 (頭, 先, 親)。全部に塊が付く(エンジンは重みの無い骨を読まない)
ANKLE_Z = 0.26
BONES = {
    "Hips":  ((0, 0, 0.66), (0, 0, 0.84), None),
    "Chest": ((0, 0, 0.84), (0, 0, 1.34), "Hips"),
    "Head":  ((0, 0.16, 1.34), (0, 0.18, 1.62), "Chest"),
}
SIDES = (("L", -1), ("R", 1))
for s, x in SIDES:
    BONES["Shoulder." + s] = ((x * 0.36, 0.0, 1.26), (x * 0.50, 0.0, 1.30), "Chest")     # 肩の岩。腕の回転の一部だけ追う
    BONES["UpperArm." + s] = ((x * 0.41, 0.0, 1.28), (x * 0.51, 0.0, 0.92), "Chest")
    BONES["Forearm." + s]  = ((x * 0.51, 0.0, 0.92), (x * 0.52, 0.06, 0.36), "UpperArm." + s)
    BONES["Leg." + s]      = ((x * 0.19, 0.0, 0.66), (x * 0.21, 0.0, ANKLE_Z), "Hips")
    BONES["Foot." + s]     = ((x * 0.21, 0.0, ANKLE_Z), (x * 0.21, 0.02, 0.0), "Leg." + s)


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


def chunk(name, bone, center, size, rot=(0, 0, 0), taper=1.0, chips=2, jitter=7.0, kind=ROCK, edge=0.88, corner=0.80):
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


def crystal(name, bone, base, direction, length, radius, sides=7, waist=0.60, kind=ICE):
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


def surface(bone, center, normal):
    """骨 bone の石の表面のうち、center を通る normal の線で一番外側の点と、その面の向き"""
    n = Vector(normal).normalized()
    best = None
    for ob, b in parts:
        if b != bone or ob.data.attributes["kind"].data[0].value != ROCK:
            continue
        hit, co, no, _ = ob.ray_cast(Vector(center) + n * 1.0, -n)
        if hit and (best is None or co.dot(n) > best[0].dot(n)):
            best = (co.copy(), no.copy())
    return best


def cluster(bone, center, normal, count, spread, length, radius):
    """小さな氷の柱の群れ。石の表面から、中心ほど大きく、外ほど開いて生える"""
    n = Vector(normal).normalized()
    u = n.orthogonal().normalized()
    w = n.cross(u)
    spots = []
    for i in range(count):
        a = 0.6 + i * 2.399 + rng.uniform(-0.3, 0.3)          # 黄金角で散らす
        off = (u * math.cos(a) + w * math.sin(a)) * spread * math.sqrt(i / count)
        spots.append((off, surface(bone, Vector(center) + off, n)))
    for i, (off, hit) in enumerate(spots):
        if hit is None:
            continue
        k = 0.72 ** i * rng.uniform(0.92, 1.08)
        crystal("grain%d" % len(parts), bone, hit[0] - n * 0.03, n + off * (0.7 / spread), length * k, radius * k, waist=0.5)


def build_body():
    """上が大きい逆三角形。頭は小さく肩に沈め、前腕とこぶしを大きくする。氷の柱は左を大きく、左右をそろえない"""
    chunk("hips",  "Hips",  (0, 0.00, 0.73), (0.44, 0.38, 0.28), taper=1.15)
    chunk("belly", "Chest", (0, 0.02, 0.91), (0.46, 0.42, 0.30), taper=1.22)
    chunk("chest", "Chest", (0, 0.00, 1.20), (0.78, 0.68, 0.52), rot=(7, 0, 0), taper=1.08, chips=4)
    chunk("hump",  "Chest", (0.02, -0.15, 1.42), (0.54, 0.40, 0.24), rot=(-12, 4, 0), chips=2)
    # 顔: カメラは上から見るので、目の面を上へ向け、ひさしを浅くする
    chunk("head", "Head", (0, 0.28, 1.50), (0.33, 0.31, 0.30), rot=(-8, 0, 0), taper=0.90, chips=1, jitter=4)
    chunk("jaw",  "Head", (0, 0.36, 1.395), (0.26, 0.22, 0.13), rot=(-4, 0, 0), taper=1.15, chips=1, jitter=4)
    for x in (-1, 1):
        chunk("brow%d" % x, "Head", (x * 0.082, 0.395, 1.592), (0.165, 0.085, 0.048), rot=(-24, x * -17, x * -8), chips=0, jitter=3)
        chunk("eye%d" % x, "Head", (x * 0.077, 0.412, 1.520), (0.104, 0.070, 0.078), rot=(-24, x * -15, x * -8), chips=0, jitter=0, kind=EYE)
    # 頭の上の氷のとさか
    for y, l, rad in ((0.33, 0.12, 0.034), (0.26, 0.19, 0.046), (0.18, 0.14, 0.036)):
        crystal("crest%d" % len(parts), "Head", (0.004, y, 1.60), (rng.uniform(-0.12, 0.12), -0.55, 1), l, rad)
    # 胸の氷の芯
    crystal("core0", "Chest", (0.00, 0.25, 1.10), (0.00, 0.80, 0.62), 0.27, 0.105, kind=CORE)
    crystal("core1", "Chest", (0.05, 0.25, 1.02), (0.45, 0.85, -0.25), 0.17, 0.055, kind=CORE)

    for s, x in SIDES:
        chunk("shoulder" + s, "Shoulder." + s, (x * 0.455, 0.0, 1.31), (0.40, 0.48, 0.38), rot=(0, x * 14, 0), taper=0.92, chips=3)
        chunk("joint" + s, "UpperArm." + s, (x * 0.45, 0.0, 1.20), (0.28, 0.30, 0.28), chips=1, edge=0.80, corner=0.70)
        chunk("upper" + s, "UpperArm." + s, (x * 0.48, 0.0, 1.00), (0.27, 0.29, 0.36), rot=(0, x * -8, 0), chips=1)
        chunk("fore" + s, "Forearm." + s, (x * 0.50, 0.03, 0.72), (0.31, 0.35, 0.46), rot=(6, 0, 0), taper=0.88, chips=3)
        chunk("fist" + s, "Forearm." + s, (x * 0.48, 0.08, 0.42), (0.40, 0.45, 0.33), rot=(6, 0, x * 5), taper=1.05, chips=3)
        chunk("leg" + s, "Leg." + s, (x * 0.20, 0.0, 0.42), (0.26, 0.29, 0.50), taper=1.05, chips=2)
        chunk("foot" + s, "Foot." + s, (x * 0.215, 0.045, 0.16), (0.33, 0.43, 0.32), taper=0.80, chips=2)
        # 前腕の外の氷
        crystal("spike0" + s, "Forearm." + s, (x * 0.59, -0.05, 0.70), (x * 0.30, -0.45, 1), 0.32, 0.065)
        crystal("spike1" + s, "Forearm." + s, (x * 0.60, 0.06, 0.64), (x * 0.45, 0.10, 0.9), 0.19, 0.048)

    # 肩と背中の大きな氷の柱
    for bone, base, d, l, r in (
            ("Shoulder.L", (-0.46, -0.07, 1.42), (-0.30, -0.30, 1.0), 0.47, 0.105),
            ("Shoulder.L", (-0.58, -0.02, 1.38), (-0.95, -0.10, 0.9), 0.33, 0.078),
            ("Shoulder.L", (-0.45, 0.10, 1.42), (-0.25, 0.45, 1.0), 0.24, 0.058),
            ("Shoulder.R", (0.48, -0.07, 1.42), (0.40, -0.35, 1.0), 0.32, 0.085),
            ("Shoulder.R", (0.58, 0.02, 1.38), (1.0, 0.10, 0.8), 0.22, 0.058),
            ("Chest", (-0.14, -0.22, 1.44), (-0.30, -0.70, 1.0), 0.40, 0.095),
            ("Chest", (0.12, -0.24, 1.40), (0.35, -0.95, 0.9), 0.33, 0.080),
            ("Chest", (0.00, -0.26, 1.22), (0.05, -1.0, 0.45), 0.26, 0.070)):
        crystal("shard%d" % len(parts), bone, base, d, l, r)
    # 小さな氷の群れは 3 か所にまとめる(散らすと、貼ったビーズに見える)
    cluster("Shoulder.R", (0.45, 0.10, 1.40), (0.10, 0.25, 1), 4, 0.095, 0.23, 0.055)
    cluster("Chest", (-0.20, 0.10, 1.40), (-0.15, 0.30, 1), 4, 0.085, 0.18, 0.042)
    cluster("Forearm.R", (0.53, 0.10, 0.54), (0.35, 1, 0.5), 3, 0.075, 0.16, 0.040)


def check_folds():
    """塊・柱ごとに、55°〜75° の折れ(輪郭線がちぎれる)が無いことを確かめる"""
    bad = 0
    for ob, _ in parts:
        bm = bmesh.new(); bm.from_mesh(ob.data); bm.normal_update()
        for e in bm.edges:
            if not e.is_manifold:
                raise RuntimeError("閉じていない形があります: %s" % ob.name)
            if FOLD_LIMIT < fold_deg(e) < CAP_FOLD:
                bad += 1
                print("[golem] fold %.1f %s" % (fold_deg(e), ob.name))
        bm.free()
    if bad:
        raise RuntimeError("55°〜75° の辺が %d 本あります" % bad)
    print("[golem] folds ok parts=%d" % len(parts))


def join():
    """塊ごとに骨 1 本の重みを付け、1 つのメッシュにまとめる"""
    stone = [v for ob, _ in parts for v in ob.data.vertices if ob.data.attributes["kind"].data[0].value not in (ICE, CORE)]
    stone_co = [v.co.copy() for v in stone]
    for ob, bone in parts:
        ob.vertex_groups.new(name=bone).add(range(len(ob.data.vertices)), 1.0, 'REPLACE')
    bpy.ops.object.select_all(action='DESELECT')
    for ob, _ in parts:
        ob.select_set(True)
    mesh = parts[0][0]
    bpy.context.view_layer.objects.active = mesh
    bpy.ops.object.join()
    mesh.name = "IceGolem"
    mesh.modifiers.new("Tri", 'TRIANGULATE')
    bpy.ops.object.modifier_apply(modifier="Tri")
    co = [v.co for v in mesh.data.vertices]
    bottom = min(c.z for c in co)
    width = max(c.x for c in stone_co) - min(c.x for c in stone_co)
    head = max(c.z for c in stone_co)
    tris = len(mesh.data.polygons)
    print("[golem] tris=%d verts=%d bottom=%.4f width=%.3f head_top=%.3f crystal_top=%.3f" % (tris, len(co), bottom, width, head, max(c.z for c in co)))
    if tris > MAX_TRIANGLES or abs(bottom) > 0.005 or abs(width - TARGET_WIDTH) > SIZE_TOLERANCE or abs(head - TARGET_HEAD_TOP) > SIZE_TOLERANCE:
        raise RuntimeError("大きさか三角形の数が目標から外れています")
    return mesh


# ---- 色 ---------------------------------------------------------------------------------------------

def srgb(hexs):
    c = [int(hexs[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    return tuple((v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4) for v in c) + (1.0,)


# 松明の橙の光で青が減るので、画面で見たい色より青く・鮮やかに塗る(09 §15.1)
COL_ROCK_LOW  = srgb("0f1f4c")
COL_ROCK_HIGH = srgb("305fa6")
COL_ROCK_ALT  = srgb("447ac4")
COL_ROCK_DARK = srgb("0b1636")
COL_CRACK     = srgb("071033")
COL_EDGE      = srgb("74b4ea")
COL_FROST     = srgb("4587cc")
COL_FROST_TOP = srgb("5fa4e8")
COL_ICE_BASE  = srgb("1f7fe0")
COL_ICE_MID   = srgb("4fc8ff")
COL_ICE_TIP   = srgb("b4f0ff")
COL_CREVICE   = srgb("050c28")
COL_EYE       = srgb("b8660c")
# 発光の色。強さは Enemy.json の model.emissiveScale
COL_EYE_GLOW  = srgb("ffa62e")
COL_CORE_GLOW = srgb("2b86d8")
COL_CORE_TIP  = srgb("0a2444")
BLACK         = (0.0, 0.0, 0.0, 1.0)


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


def build_material(mesh):
    """焼き付ける色のノード。手描き風に、面ごとの明暗・割れた縁の明るい線・ひび・霜・付け根の暗さを重ねる"""
    mat = bpy.data.materials.new("IceGolemMat")
    mat.use_nodes = True
    g = Nodes(mat.node_tree)
    kind = g.new('ShaderNodeAttribute'); kind.attribute_name = "kind"; kind = kind.outputs['Fac']
    grad = g.new('ShaderNodeAttribute'); grad.attribute_name = "grad"; grad = grad.outputs['Fac']
    geo = g.new('ShaderNodeNewGeometry')
    pos, nrm = geo.outputs['Position'], geo.outputs['True Normal']
    z = g.new('ShaderNodeSeparateXYZ', Vector=pos).outputs['Z']
    nz = g.new('ShaderNodeSeparateXYZ', Vector=nrm).outputs['Z']
    facet = g.new('ShaderNodeTexWhiteNoise', Vector=nrm).outputs['Value']          # 面ごとの乱れ
    blotch = g.new('ShaderNodeTexNoise', Vector=pos, Scale=6.0, Detail=3.0).outputs['Fac']
    fine = g.new('ShaderNodeTexNoise', Vector=pos, Scale=22.0, Detail=2.0).outputs['Fac']

    # 石: 全体の高さと、塊の中の上下で明るくする
    light = g.math('ADD', g.math('MULTIPLY', g.math('DIVIDE', z, 1.6), 0.55), g.math('MULTIPLY', grad, 0.45))
    rock = g.mix(light, COL_ROCK_LOW, COL_ROCK_HIGH)
    rock = g.mix(g.math('MULTIPLY', facet, 0.40), rock, COL_ROCK_ALT)
    rock = g.mix(g.math('MULTIPLY', g.step(blotch, 0.50, 0.68), 0.55), rock, COL_ROCK_DARK)
    # ひび: 大きな割れ目だけを、所々に
    warp = g.new('ShaderNodeVectorMath'); warp.operation = 'ADD'
    g.put(warp.inputs[0], pos)
    wob = g.new('ShaderNodeVectorMath'); wob.operation = 'SCALE'
    g.put(wob.inputs[0], g.new('ShaderNodeTexNoise', Vector=pos, Scale=9.0).outputs['Color']); wob.inputs['Scale'].default_value = 0.10
    g.put(warp.inputs[1], wob.outputs[0])
    vor = g.new('ShaderNodeTexVoronoi', Vector=warp.outputs[0], Scale=3.4); vor.feature = 'DISTANCE_TO_EDGE'
    crack = g.math('MULTIPLY', g.math('SUBTRACT', 1.0, g.step(vor.outputs['Distance'], 0.007, 0.026)), g.math('MULTIPLY', g.step(blotch, 0.46, 0.56), 0.80))
    rock = g.mix(crack, rock, COL_CRACK)
    # 霜: 上を向いた面ほど明るい青へ。面の向きで段を付け、境目だけを少し乱す(まだらにすると迷彩に見える)
    up = g.math('ADD', nz, g.math('MULTIPLY', g.math('SUBTRACT', blotch, 0.5), 0.45))
    veil = g.math('MULTIPLY', g.step(up, 0.35, 0.95), 0.80)
    cap = g.math('MULTIPLY', g.step(g.math('ADD', up, g.math('MULTIPLY', g.math('SUBTRACT', facet, 0.5), 0.25)), 0.88, 1.04), 0.60)
    rock = g.mix(veil, rock, COL_FROST)
    rock = g.mix(cap, rock, COL_FROST_TOP)
    rock = g.mix(g.math('MULTIPLY', crack, 0.75), rock, COL_CRACK)

    # 氷: 根元は濃く、先へ明るく。面ごとに差を付ける
    t = g.math('ADD', grad, g.math('MULTIPLY', g.math('SUBTRACT', facet, 0.5), 0.55))
    ice = g.mix(g.step(t, 0.05, 0.60), COL_ICE_BASE, COL_ICE_MID)
    ice = g.mix(g.step(t, 0.60, 1.10), ice, COL_ICE_TIP)

    color = g.mix(g.math('GREATER_THAN', kind, 0.5), rock, ice)
    # 割れた縁の明るい線
    bevel = g.new('ShaderNodeBevel'); bevel.samples = 16; bevel.inputs['Radius'].default_value = 0.010
    dot = g.new('ShaderNodeVectorMath'); dot.operation = 'DOT_PRODUCT'
    g.put(dot.inputs[0], bevel.outputs[0]); g.put(dot.inputs[1], nrm)
    edge = g.math('MULTIPLY', g.step(g.math('SUBTRACT', 1.0, dot.outputs['Value']), 0.004, 0.05), 0.75)
    edge = g.math('MULTIPLY', edge, g.step(fine, 0.30, 0.55))      # かすれさせる
    color = g.mix(edge, color, COL_EDGE)
    # 塊の付け根の暗さ
    ao = g.new('ShaderNodeAmbientOcclusion'); ao.samples = 48; ao.inputs['Distance'].default_value = 0.14
    color = g.mix(g.math('MULTIPLY', g.step(g.math('SUBTRACT', 1.0, ao.outputs['AO']), 0.10, 0.85), 0.85), color, COL_CREVICE)
    is_eye = g.math('COMPARE', kind, float(EYE), 0.1)
    is_core = g.math('COMPARE', kind, float(CORE), 0.1)
    color = g.mix(is_eye, color, COL_EYE)
    # 発光: 目は一様に、芯は根元ほど明るく(中から光って見えるように)
    glow = g.mix(is_eye, g.mix(is_core, BLACK, g.mix(g.step(t, 0.0, 0.9), COL_CORE_GLOW, COL_CORE_TIP)), COL_EYE_GLOW)

    em = g.new('ShaderNodeEmission', Color=color)
    out = g.new('ShaderNodeOutputMaterial', Surface=em.outputs[0])
    mesh.data.materials.clear()
    mesh.data.materials.append(mat)
    return mat, g, em, color, glow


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
    print("[golem] baked %s" % path)
    return tex


def unwrap(mesh):
    bpy.context.view_layer.objects.active = mesh
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(angle_limit=math.radians(50), island_margin=0.003)
    bpy.ops.object.mode_set(mode='OBJECT')


# ---- 骨とアニメ ----------------------------------------------------------------------------------------

def build_armature(mesh):
    data = bpy.data.armatures.new("IceGolemArmature")
    arm = bpy.data.objects.new("IceGolemArmature", data)
    bpy.context.scene.collection.objects.link(arm)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode='EDIT')
    for name, (head, tail, parent) in BONES.items():
        b = data.edit_bones.new(name)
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


def plant(arm, side, ankle, pitch=0.0, yaw=0.0):
    """足首を ankle(体の座標)に置く。Leg を足首へ向け、長さの差は Foot の位置で吸収する(塊の重なりで隠れる)"""
    leg, foot = arm.pose.bones["Leg." + side], arm.pose.bones["Foot." + side]
    leg.rotation_quaternion = Quaternion()
    leg.location = (0, 0, 0)
    bpy.context.view_layer.update()
    m = leg.matrix.copy()
    head = m.translation.copy()
    axis = (m.to_3x3() @ Vector((0, 1, 0))).normalized()
    q = axis.rotation_difference((ankle - head).normalized())
    leg.matrix = Matrix.Translation(head) @ (q.to_matrix() @ m.to_3x3()).to_4x4()
    bpy.context.view_layer.update()
    rest = foot.bone.matrix_local.to_3x3()
    rot = Quaternion(Vector((0, 0, 1)), math.radians(yaw)).to_matrix() @ Quaternion(Vector((-1, 0, 0)), math.radians(pitch)).to_matrix()
    foot.matrix = Matrix.Translation(ankle) @ (rot @ rest).to_4x4()
    bpy.context.view_layer.update()
    return (ankle - head).length - leg.bone.length


def rest_ankle(side):
    return Vector(BONES["Foot." + side][0])


# 立ち姿(3 つのアニメの始まりと終わりを合わせる元。攻撃は Idle の 0 コマ目から始まり、そこへ戻る)
STAND = {"chest": 13.0, "head": -13.0, "upper": -8.0, "fore": -26.0, "spread": -3.0}


def pose_idle(arm, f, P):
    """待機 3.0 秒: 足と腰は動かさず、胸 → 頭 → 腕の順に遅れてゆっくり息をする"""
    b = arm.pose.bones
    t = 2 * math.pi * f / P
    wave = lambda lag: math.sin(t - lag) + math.sin(lag)      # 0 コマ目で 0
    turn(b["Hips"])
    turn(b["Chest"], pitch=STAND["chest"] + 1.3 * wave(0.0), loc=(0, 0, 0.010 * wave(0.0)))
    turn(b["Head"], pitch=STAND["head"] - 1.6 * wave(0.5), yaw=4.0 * wave(0.0))
    for s, x in SIDES:
        turn(b["UpperArm." + s], pitch=STAND["upper"] + 1.8 * wave(0.7), roll=x * (STAND["spread"] - 0.8 * wave(0.4)))
        turn(b["Forearm." + s], pitch=STAND["fore"] + 2.2 * wave(1.1))
        turn(b["Shoulder." + s], pitch=1.2 * wave(0.4))
        plant(arm, s, rest_ankle(s))


WALK_SPEED = 1.6      # Enemy.json の moveSpeed [m/秒]
WALK_FRAMES = 21
STANCE = 0.53         # 1 周のうち、足が床に着いている割合(半分より少し長い = いつもどちらかが着いている)
STEP_LIFT = 0.13


def foot_track(phase):
    """周期の中の位相(0〜1)での足の前後の位置・高さ・つま先の角度。0〜STANCE は床の上を一定の速さで後ろへ"""
    half = WALK_SPEED * (WALK_FRAMES / FPS) * STANCE * 0.5
    if phase < STANCE:
        return half - 2 * half * phase / STANCE, 0.0, 0.0
    t = (phase - STANCE) / (1.0 - STANCE)
    e = t * t * (3 - 2 * t)
    # 上げるのはゆっくり、下ろすのは速く(高さの山を後ろへ寄せる)
    return -half + 2 * half * e, STEP_LIFT * math.sin(math.pi * t ** 1.1), (8.0 if t < 0.5 else 5.0) * math.sin(2 * math.pi * t)


def pose_walk(arm, f, P):
    """歩き 0.7 秒: 右足が 0 で着く。着いた瞬間に沈み、体を乗せた足の側へ振る"""
    b = arm.pose.bones
    p = f / P
    sway = math.sin(2 * math.pi * p)                           # + で右足に乗っている
    c = math.cos(2 * math.pi * p)                              # 1 で右足が前
    # 沈み: 着いた直後(1 周に 2 回)に一番低く、そのあとゆっくり戻る
    k = (p * 2.0) % 1.0
    bob = -0.062 * math.exp(-((k - 0.16) / 0.17) ** 2) - 0.062 * math.exp(-((k - 1.16) / 0.17) ** 2) - 0.012
    jolt = math.exp(-((k - 0.24) / 0.16) ** 2) + math.exp(-((k - 1.24) / 0.16) ** 2)
    turn(b["Hips"], pitch=3.0, roll=6.0 * sway, yaw=9.0 * c, loc=(0.060 * sway, 0, bob))
    turn(b["Chest"], pitch=12.0 + 4.0 * jolt, roll=-1.0 * sway, yaw=-15.0 * c)
    turn(b["Head"], pitch=-17.0 - 2.0 * jolt, roll=-2.5 * sway, yaw=9.0 * c)
    for s, x in SIDES:
        arm_swing = x * math.cos(2 * math.pi * (p - 0.12))      # 右腕は右足と逆に振る
        turn(b["UpperArm." + s], pitch=-7.0 + 10.0 * arm_swing, roll=x * -2.0)
        turn(b["Forearm." + s], pitch=-24.0 + 6.0 * x * math.cos(2 * math.pi * (p - 0.20)))
        turn(b["Shoulder." + s], pitch=3.0 * arm_swing + 3.0 * jolt)
        y, lift, toe = foot_track((p + (0.0 if s == "R" else 0.5)) % 1.0)
        plant(arm, s, rest_ankle(s) + Vector((0, y, lift)), pitch=toe)


ATTACK_FRAMES = 36
HIT = 21              # 0.70 秒 = Enemy.json の windup。こぶしが床に着く
HOLD = 27             # めり込んだまま止めるのは 0.90 秒まで
RAISE, TOP = 13, 19   # 振り上げ終わり・落とし始め
attack_reach = {"upper": -40.0}


def pose_attack(arm, f, P):
    """攻撃 1.2 秒: 沈む → 両腕を頭の上へ → 震えて止める → 2 コマで叩き付け → めり込む → 起きる"""
    b = arm.pose.bones
    S = STAND
    tremble = keyed(f, [(RAISE, 0), (RAISE + 2, 1), (TOP - 1, 1), (TOP, 0)]) * (1 if f % 2 else -1)
    # 当たりのあと: 1 コマ深く沈み、3 コマで少し戻り、止まる。頭と肩は遅れて揺れる
    sink = keyed(f, [(HIT, 0), (HIT + 1, 1), (HIT + 4, -0.8), (HOLD, 0)])
    lag = keyed(f, [(HIT, 0), (HIT + 2, 1), (HIT + 5, -0.5), (HOLD + 1, 0)])
    turn(b["Hips"], pitch=keyed(f, [(0, 0), (4, 6), (RAISE, -5), (TOP, -9), (HIT, 14), (HOLD, 14), (P, 0)]),
         loc=(0.004 * tremble,
              keyed(f, [(0, 0), (4, 0.01), (RAISE, -0.05), (TOP, -0.08), (HIT, -0.07), (HOLD, -0.07), (P, 0)]),
              keyed(f, [(0, 0), (4, -0.09), (RAISE, -0.03), (TOP, -0.045), (HIT, -0.155), (HOLD, -0.155), (P, 0)]) - 0.009 * sink))
    turn(b["Chest"], pitch=keyed(f, [(0, S["chest"]), (4, 24), (RAISE, -13), (TOP, -22), (HIT, 40), (HOLD, 40), (P, S["chest"])]) + 0.4 * sink + 0.8 * tremble)
    # 叩き付けたあとは首だけを起こして、相手をにらむ
    turn(b["Head"], pitch=keyed(f, [(0, S["head"]), (4, -16), (RAISE, 6), (TOP, 10), (HIT, -30), (HIT + 4, -54), (HOLD, -54), (P, S["head"])]) + 7 * lag)
    for s, x in SIDES:
        off = x * keyed(f, [(4, 0), (RAISE - 1, 7), (TOP, 3), (HIT, 0)])      # 左右をそろえない
        upper = keyed(f, [(0, S["upper"]), (4, 12), (RAISE, -146), (TOP, -160), (HIT, attack_reach["upper"]), (HOLD, attack_reach["upper"]), (P, S["upper"])]) + off + 1.6 * tremble
        turn(b["UpperArm." + s], pitch=upper,
             roll=x * keyed(f, [(0, S["spread"]), (4, 2), (RAISE, -8), (TOP, -13), (HIT, -6), (HOLD, -6), (P, S["spread"])]))
        turn(b["Forearm." + s],
             pitch=keyed(f, [(0, S["fore"]), (4, -34), (RAISE, -34), (TOP, -58), (HIT, 10), (HOLD, 10), (P, S["fore"])]))
        turn(b["Shoulder." + s], pitch=0.34 * min(0.0, upper - S["upper"]) + 6 * lag)
        plant(arm, s, rest_ankle(s))


def group_min_z(mesh, names):
    """今の姿勢で、骨 names に付いた頂点の一番低い高さ"""
    ids = {mesh.vertex_groups[n].index for n in names}
    ev = mesh.evaluated_get(bpy.context.evaluated_depsgraph_get())
    me = ev.to_mesh()
    z = min(v.co.z for v, o in zip(me.vertices, mesh.data.vertices) if o.groups[0].group in ids)
    ev.to_mesh_clear()
    return z


FISTS = ("Forearm.L", "Forearm.R")
FIST_SINK = -0.03     # 叩き付けたこぶしのめり込み [m]


def solve_reach(arm, mesh):
    """当たりのコマで、こぶしの底が床の FIST_SINK になる腕の角度を探す"""
    best = None
    for i in range(0, 121):
        a = -90.0 + i
        attack_reach["upper"] = a
        pose_attack(arm, HIT, ATTACK_FRAMES)
        bpy.context.view_layer.update()
        d = abs(group_min_z(mesh, FISTS) - FIST_SINK)
        # 腕を前へ出した側(角度が小さい側)の答えを採る
        if best is None or d < best[0] - 1e-4:
            best = (d, a)
        elif best[0] < 0.006 and d > 0.03:
            break
    attack_reach["upper"] = best[1]
    print("[golem] reach upper=%.0f error=%.4f" % (best[1], best[0]))
    if best[0] > 0.01:
        raise RuntimeError("こぶしが床に届きません")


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


def verify(arm, mesh, acts):
    """書き出す前の数値の検査(09 §15.4 G2)"""
    sc = bpy.context.scene
    names = [g.name for g in mesh.vertex_groups]
    groups = [v.groups[0].group for v in mesh.data.vertices]
    fists = {names.index(n) for n in FISTS}
    errors = []
    for act in acts:
        arm.animation_data.action = act
        P = int(act.frame_range[1] - act.frame_range[0])
        frames, stretch = [], 0.0
        for f in range(P + 1):
            sc.frame_set(f + 1)
            ev = mesh.evaluated_get(bpy.context.evaluated_depsgraph_get())
            me = ev.to_mesh()
            frames.append([v.co.copy() for v in me.vertices])
            ev.to_mesh_clear()
            for s, _ in SIDES:
                leg, foot = arm.pose.bones["Leg." + s], arm.pose.bones["Foot." + s]
                stretch = max(stretch, (foot.head - leg.head).length - leg.bone.length)
        body = [min(c.z for c, g in zip(co, groups) if g not in fists) for co in frames]
        hand = [min(c.z for c, g in zip(co, groups) if g in fists) for co in frames]
        spread = max(math.hypot(c.x, c.y) for co in frames for c in co)
        loop = max((a - b).length for a, b in zip(frames[0], frames[-1]))
        print("[golem] %s %.2fs body_low=%.3f fist_low=%.3f(f%d) spread=%.3f loop=%.4f leg_stretch=%.3f"
              % (act.name, P / FPS, min(body), min(hand), hand.index(min(hand)), spread, loop, stretch))
        if min(body) < -0.01 or min(hand) < (-0.05 if act.name == "Attack" else -0.01):
            errors.append("%s: 床に沈む" % act.name)
        if loop > 0.001:
            errors.append("%s: 最初と最後が違う" % act.name)
        if act.name == "Attack":
            first = next(f for f, z in enumerate(hand) if f > RAISE and z <= 0.005)
            print("[golem] Attack fist lands f%d = %.3fs" % (first, first / FPS))
            if first != HIT:
                errors.append("Attack: こぶしが %d コマ目に着かない" % HIT)
            grounded = max(math.hypot(c.x, c.y) for co in frames[HIT:HOLD + 1] for c in co)
            print("[golem] Attack spread on ground=%.3f" % grounded)
            if grounded > 1.25 or spread > 1.40:      # 振り下ろす途中は、予測円(半径 1.4 m)の内側まで
                errors.append("Attack: 広がりが大きい")
        if act.name == "Walk":
            if spread > 1.00:
                errors.append("Walk: 広がりが大きい")
            down = []
            for s, _ in SIDES:
                gi = names.index("Foot." + s)
                ids = [i for i, g in enumerate(groups) if g == gi]
                on = [min(frames[f][i].z for i in ids) < 0.01 for f in range(P)]
                down.append(on)
                mean_y = [sum(frames[f][i].y for i in ids) / len(ids) for f in range(P)]
                for f in range(P):
                    a, n = on[f], (f + 1) % P
                    if on[f - 1] and a and on[n] and on[(f + 2) % P]:
                        v = -(mean_y[n] - mean_y[f]) * FPS
                        if abs(v - WALK_SPEED) > WALK_SPEED * 0.15:
                            errors.append("Walk: %s の足が滑る f%d %.2f m/s" % (s, f, v))
            print("[golem] Walk foot down L=%s R=%s" % tuple("".join("#" if o else "." for o in d) for d in down))
            if not all(a or b for a, b in zip(*down)):
                errors.append("Walk: 両足が浮くコマがある")
    if errors:
        raise RuntimeError(" / ".join(errors))


def export(arm, mesh):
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
    bpy.ops.export_scene.fbx(filepath=DST, use_selection=True, object_types={'ARMATURE', 'MESH'},
                             add_leaf_bones=False, bake_anim=True, bake_anim_use_all_actions=True,
                             bake_anim_use_nla_strips=False, bake_anim_force_startend_keying=True,
                             bake_anim_step=1.0, bake_anim_simplify_factor=0.0,
                             apply_scale_options='FBX_SCALE_UNITS', axis_forward='-Z', axis_up='Y',
                             mesh_smooth_type='FACE', path_mode='STRIP')
    print("[golem] exported %s" % DST)


def check_bind():
    """書き出した FBX を読み直し、骨の静止の姿勢が初期姿勢(スキンのバインド)と同じことを確かめる。最後に呼ぶ(シーンを空にする)"""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=DST, use_anim=False)
    arm = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
    worst_deg = worst_move = 0.0
    for pb in arm.pose.bones:
        d = pb.bone.matrix_local.inverted() @ pb.matrix
        deg = math.degrees(d.to_quaternion().angle)
        worst_deg = max(worst_deg, min(deg, 360.0 - deg))
        worst_move = max(worst_move, d.translation.length)
    print("[golem] bind bones=%d rot=%.3f move=%.5f" % (len(arm.pose.bones), worst_deg, worst_move))
    if worst_deg > 0.1 or worst_move > 0.001:
        raise RuntimeError("FBX の静止の姿勢が初期姿勢ではありません")


# ---- 確かめ用の絵 --------------------------------------------------------------------------------------

def preview(out, mesh, arm, acts, g, em, tex):
    os.makedirs(out, exist_ok=True)
    g.put(em.inputs[0], tex.outputs[0])
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_WORKBENCH'
    sc.display.shading.light = 'STUDIO'
    sc.display.shading.color_type = 'TEXTURE'
    sc.view_settings.view_transform = 'Standard'
    sc.render.resolution_x = sc.render.resolution_y = 480
    cd = bpy.data.cameras.new("C"); cd.type = 'ORTHO'; cd.ortho_scale = 2.5
    cam = bpy.data.objects.new("C", cd); sc.collection.objects.link(cam); sc.camera = cam

    def shot(pos, name):
        target = Vector((0, 0.05, 0.95))
        cam.location = target + Vector(pos)
        cam.rotation_euler = (-Vector(pos)).to_track_quat('-Z', 'Y').to_euler()
        sc.render.filepath = os.path.join(out, name)
        bpy.ops.render.render(write_still=True)

    arm.animation_data.action = acts[0]
    sc.frame_set(1)
    for i, p in enumerate(((0, 5, 0.4), (0, 3.2, 3.6), (3.3, 3.6, 2.2), (5, 0, 0.4), (-3, -4, 2.4))):
        shot(p, "still_%d.png" % i)
    for act, frames in ((acts[1], range(0, 21, 2)), (acts[2], (0, 4, 8, 13, 18, 19, 20, 21, 23, 27, 31, 36))):
        arm.animation_data.action = act
        for f in frames:
            sc.frame_set(f + 1)
            shot((5, 1.2, 0.8), "%s_%02d.png" % (act.name, f))


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    out = argv[argv.index("--preview") + 1] if "--preview" in argv else None
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.render.fps = FPS
    os.makedirs(GOLEM_DIR, exist_ok=True)
    build_body()
    check_folds()
    mesh = join()
    unwrap(mesh)
    mat, g, em, color, glow = build_material(mesh)
    g.put(em.inputs[0], glow)
    bake(mesh, mat, EMISSIVE)
    g.put(em.inputs[0], color)
    tex = bake(mesh, mat, ALBEDO)
    arm = build_armature(mesh)
    solve_reach(arm, mesh)
    acts = [make_action(arm, "Idle", 90, pose_idle),
            make_action(arm, "Walk", WALK_FRAMES, pose_walk),
            make_action(arm, "Attack", ATTACK_FRAMES, pose_attack)]
    verify(arm, mesh, acts)
    export(arm, mesh)
    if out:
        preview(out, mesh, arm, acts, g, em, tex)
    check_bind()


if __name__ == "__main__":
    main()
