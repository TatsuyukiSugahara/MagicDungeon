# -*- coding: utf-8 -*-
"""
ダークナイトの形・色・骨・アニメを最初から作り、FBX と色のテクスチャを書き出す(09 §16)。

  "C:/Program Files/Blender Foundation/Blender 4.5/blender.exe" -b --python Game/Tools/DarkKnightRig/make_dark_knight.py -- [--preview <フォルダ>]

入力: なし(鎧の板と塊・両手剣・マントを組んで作る)
出力: Game/Assets/modelData/DarkKnight/dark_knight_rigged.fbx(骨 22 本・重み・アニメ Idle / Walk / Thrust / Cleave / Spin)・
      dark_knight_albedo.png・dark_knight_emissive.png(目)。メートル・底が原点・顔が +Y(ゲームの前)
--preview を付けると、立ち姿とアニメの数コマを描いて書き出す(確かめ用)。
共通の部分は Game/Tools/EnemyRig/enemy_rig.py。数値の検査(大きさ・角度・足の滑り・切っ先・マントの入り込み)に外れたら止まる。
"""
import bpy, bmesh, math, os, random, sys
from mathutils import Matrix, Quaternion, Vector
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(HERE, "..", "EnemyRig"))
import enemy_rig as rig
from enemy_rig import FPS, SIDES, Nodes, bake, chunk, crystal, keyed, log, parts, rng, srgb, turn

OUT_DIR = os.path.normpath(os.path.join(HERE, "..", "..", "Assets", "modelData", "DarkKnight"))
DST = os.path.join(OUT_DIR, "dark_knight_rigged.fbx")
ALBEDO = os.path.join(OUT_DIR, "dark_knight_albedo.png")
EMISSIVE = os.path.join(OUT_DIR, "dark_knight_emissive.png")
SEED = 5
MAX_TRIANGLES = 9300

# 目標の大きさ [m](09 §16.3)。とさかの上まで・肩の幅(角と肩のとげを除く)
TARGET_HEAD_TOP = 1.90
TARGET_WIDTH = 1.16
SIZE_TOLERANCE = 0.03

# 面の種類
ARMOR, TRIM, EYE, CLOTH, BLADE, HORN, MAIL = range(7)      # MAIL は関節の下の鎖かたびら

# ---- 骨 (頭, 先, 親)。全部に頂点が付く(エンジンは重みの無い骨を読まない)
HIP_Z, ANKLE_Z = 0.93, 0.13
BONES = {
    "Hips":  ((0, 0, HIP_Z), (0, 0, 1.06), None),
    "Chest": ((0, 0, 1.06), (0, 0, 1.52), "Hips"),
    "Head":  ((0, 0.02, 1.56), (0, 0.03, 1.86), "Chest"),
}
for s, x in SIDES:
    BONES["Shoulder." + s] = ((x * .24, 0, 1.46), (x * .40, 0, 1.50), "Chest")
    BONES["UpperArm." + s] = ((x * .31, 0, 1.44), (x * .37, 0, 1.13), "Chest")
    BONES["Forearm." + s] = ((x * .37, 0, 1.13), (x * .39, .06, .80), "UpperArm." + s)
    BONES["Leg." + s] = ((x * .13, 0, HIP_Z), (x * .15, .03, .53), "Hips")
    BONES["Shin." + s] = ((x * .15, .03, .53), (x * .16, 0, ANKLE_Z), "Leg." + s)
    BONES["Foot." + s] = ((x * .16, 0, ANKLE_Z), (x * .16, .10, .02), "Shin." + s)
SWORD_ORIGIN = Vector((0, .5, 1.0))      # 剣は +Z 向きに作る。柄の中心が原点
BLADE_LENGTH = 1.06                      # 柄の中心から切っ先まで
BONES["Sword"] = (tuple(SWORD_ORIGIN), (0, .5, 1.3), "Chest")
CAPE_LINE = ((.16, -.215, 1.46), (.19, -.27, 1.10), (.22, -.33, .74), (.25, -.38, .36))
for s, x in SIDES:
    for i in range(3):
        a, b = CAPE_LINE[i], CAPE_LINE[i + 1]
        BONES["Cape.%s.%d" % (s, i + 1)] = ((x * a[0], a[1], a[2]), (x * b[0], b[1], b[2]), "Chest" if i == 0 else "Cape.%s.%d" % (s, i))


# ---- 形 ---------------------------------------------------------------------------------------------

def plate(name, bone, center, size, rot=(0, 0, 0), taper=1.0, kind=ARMOR, edge=.86, corner=.74):
    """鎧の板。欠けや乱れの無い、角を落とした塊"""
    return chunk(name, bone, center, size, rot=rot, taper=taper, chips=0, jitter=0, kind=kind, edge=edge, corner=corner)


def build_sword():
    """幅広の両手剣。断面はひし形で、先へ細くなる"""
    base = SWORD_ORIGIN
    bm = bmesh.new()
    rings = []
    for z, w, t in ((.14, .070, .024), (.24, .088, .026), (.80, .076, .021), (.95, .052, .015)):
        rings.append([bm.verts.new(base + Vector(v)) for v in ((w, 0, z), (0, t, z), (-w, 0, z), (0, -t, z))])
    tip = bm.verts.new(base + Vector((0, 0, BLADE_LENGTH)))
    for a, b in zip(rings, rings[1:]):
        for i in range(4):
            j = (i + 1) % 4
            bm.faces.new((a[i], a[j], b[j], b[i]))
    for i in range(4):
        bm.faces.new((rings[-1][i], rings[-1][(i + 1) % 4], tip))
    bm.faces.new(rings[0][::-1])
    rig.finish(bm, "blade", "Sword", BLADE, base.z + .14, base.z + BLADE_LENGTH)
    plate("guard", "Sword", base + Vector((0, 0, .115)), (.20, .085, .075), kind=TRIM)
    for x in (-1, 1):
        crystal("quillon%d" % x, "Sword", base + Vector((x * .07, 0, .11)), (x, 0, .28), .15, .036, kind=TRIM)
    plate("grip", "Sword", base + Vector((0, 0, -.04)), (.048, .048, .30), kind=CLOTH)
    plate("pommel", "Sword", base + Vector((0, 0, -.21)), (.085, .085, .08), kind=TRIM)


def build_cape():
    """背中の破れたマント。厚み 2 cm の板。重みは高さと左右で分ける(cape_weights)"""
    cols, rows = 9, 9
    local = random.Random(3)
    tear = [local.uniform(0, .19) for _ in range(cols)]
    bm = bmesh.new()
    layers = []
    for off in (0.0, .02):
        grid = []
        for r in range(rows):
            t = r / (rows - 1)
            row = []
            for c in range(cols):
                u = c / (cols - 1) * 2 - 1
                z = 1.47 - (1.17 - tear[c] * (1.0 if r == rows - 1 else .3 * t)) * t
                y = -.215 - .20 * t + .10 * u * u - .030 * t * math.cos(u * 9)
                row.append(bm.verts.new((u * (.27 + .16 * t), y - off, z)))
            grid.append(row)
        layers.append(grid)
    for k, g in enumerate(layers):
        for r in range(rows - 1):
            for c in range(cols - 1):
                f = (g[r][c], g[r][c + 1], g[r + 1][c + 1], g[r + 1][c])
                bm.faces.new(f if k == 1 else f[::-1])
    a, b = layers
    rim = ([(0, c) for c in range(cols)] + [(r, cols - 1) for r in range(1, rows)]
           + [(rows - 1, c) for c in range(cols - 2, -1, -1)] + [(r, 0) for r in range(rows - 2, 0, -1)])
    for (r0, c0), (r1, c1) in zip(rim, rim[1:] + rim[:1]):
        bm.faces.new((a[r0][c0], a[r1][c1], b[r1][c1], b[r0][c0]))
    rig.finish(bm, "cape", None, CLOTH, .3, 1.47)


def cape_weights(ob):
    """高さで隣り合う 2 本、左右で 2 本に分ける(1 頂点 4 本まで)"""
    groups = {n: ob.vertex_groups.new(name=n) for n in BONES if n.startswith("Cape")}
    for v in ob.data.vertices:
        t = min(2.0, max(0.0, (1.28 - v.co.z) / .37))
        i = min(1, int(t))
        f = t - i
        right = min(1.0, max(0.0, v.co.x / .30 * .5 + .5))
        for s, w in (("L", 1 - right), ("R", right)):
            for k, wk in ((i, 1 - f), (i + 1, f)):
                if w * wk > 1e-3:
                    groups["Cape.%s.%d" % (s, k + 1)].add([v.index], w * wk, 'REPLACE')


def build_body():
    """縦に長い体・横へ開いて立つ 2 本の角・張った肩。上から見るカメラで目立つ頭・肩・剣に形を集める"""
    plate("pelvis", "Hips", (0, 0, .95), (.33, .27, .22), taper=.85)
    plate("belt", "Hips", (0, .01, 1.05), (.32, .27, .075), kind=TRIM)
    plate("buckle", "Hips", (0, .145, 1.05), (.11, .05, .10), kind=TRIM)
    for i, (x, r) in enumerate(((-.155, 16), (.155, -16))):
        plate("tasset%d" % i, "Hips", (x, .075, .85), (.19, .10, .30), rot=(7, r, -x * 170), taper=.66)
        plate("skirt%d" % i, "Hips", (x * 1.32, -.055, .86), (.10, .22, .30), rot=(-4, r * 1.5, 0), taper=.70)
    plate("cloth", "Hips", (0, .135, .82), (.13, .035, .40), rot=(5, 0, 0), taper=1.25, kind=CLOTH)
    plate("waist", "Chest", (0, .0, 1.12), (.26, .22, .20), taper=1.25, kind=MAIL)
    plate("chest", "Chest", (0, .02, 1.33), (.48, .37, .38), rot=(4, 0, 0), taper=1.20)
    plate("chestridge", "Chest", (0, .185, 1.33), (.075, .08, .34), rot=(6, 0, 0), taper=1.5)
    plate("emblem", "Chest", (0, .215, 1.40), (.115, .05, .115), rot=(4, 45, 0), kind=TRIM)
    plate("collar", "Chest", (0, -.01, 1.535), (.36, .34, .10), taper=1.18, kind=TRIM)
    # 頭: 目の面を少し上へ向ける(カメラは上から見る)
    plate("helm", "Head", (0, .02, 1.70), (.25, .30, .30), taper=.84, corner=.70)
    plate("face", "Head", (0, .14, 1.655), (.17, .13, .22), rot=(-6, 0, 0), taper=1.25)
    for x in (-1, 1):
        plate("cheek%d" % x, "Head", (x * .085, .125, 1.65), (.075, .17, .19), rot=(-4, x * -8, x * 12), taper=1.15)
        plate("visor%d" % x, "Head", (x * .052, .213, 1.735), (.098, .045, .036), rot=(-22, x * -9, x * -12), kind=EYE)
    plate("brow", "Head", (0, .165, 1.79), (.25, .12, .06), rot=(-18, 0, 0), kind=TRIM)
    plate("crest", "Head", (0, .0, 1.845), (.045, .32, .11), rot=(-6, 0, 0), kind=TRIM)
    for x in (-1, 1):
        crystal("horn0%d" % x, "Head", (x * .10, .02, 1.78), (x * 1.0, -.10, .30), .19, .054, kind=HORN)
        crystal("horn1%d" % x, "Head", (x * .235, .005, 1.812), (x * .45, -.05, 1.0), .24, .041, kind=HORN)
    for s, x in SIDES:
        plate("pauldron" + s, "Shoulder." + s, (x * .385, 0, 1.505), (.36, .39, .20), rot=(0, x * 20, 0), taper=.70)
        plate("pauldron2" + s, "Shoulder." + s, (x * .45, 0, 1.405), (.25, .35, .11), rot=(0, x * 26, 0), kind=TRIM, taper=.9)
        plate("pauldron3" + s, "UpperArm." + s, (x * .425, 0, 1.31), (.20, .27, .13), rot=(0, x * 14, 0), taper=.9)
        crystal("pspike" + s, "Shoulder." + s, (x * .44, 0, 1.555), (x * .8, -.1, 1), .20, .050, kind=HORN)
        plate("upper" + s, "UpperArm." + s, (x * .345, 0, 1.28), (.14, .16, .32), taper=1.1, kind=MAIL)
        plate("elbow" + s, "Forearm." + s, (x * .375, -.02, 1.12), (.16, .18, .14), kind=TRIM)
        plate("fore" + s, "Forearm." + s, (x * .38, .03, .97), (.17, .19, .27), rot=(8, 0, 0), taper=1.05)
        plate("cuff" + s, "Forearm." + s, (x * .385, .045, .885), (.20, .22, .05), rot=(8, 0, 0), kind=TRIM)
        plate("hand" + s, "Forearm." + s, (x * .39, .06, .80), (.12, .14, .13))
        plate("thigh" + s, "Leg." + s, (x * .14, .01, .73), (.20, .23, .44), taper=1.15)
        plate("joint" + s, "Leg." + s, (x * .15, .02, .53), (.155, .17, .20), kind=MAIL)
        plate("knee" + s, "Shin." + s, (x * .15, .07, .55), (.18, .19, .20), kind=TRIM)
        plate("shin" + s, "Shin." + s, (x * .16, .005, .33), (.205, .24, .43), taper=1.10)
        plate("foot" + s, "Foot." + s, (x * .17, .065, .08), (.215, .40, .16), taper=.72)
        plate("toe" + s, "Foot." + s, (x * .17, .215, .062), (.18, .14, .115), taper=.8, kind=TRIM)
    build_sword()
    build_cape()


def join():
    """塊ごとに骨 1 本の重み(マントだけは分ける)を付け、1 つのメッシュにまとめる"""
    armor = [v.co.copy() for ob, bone in parts if bone not in (None, "Sword") and ob.data.attributes["kind"].data[0].value != HORN
             for v in ob.data.vertices]
    for ob, bone in parts:
        if bone is None:
            cape_weights(ob)
        else:
            ob.vertex_groups.new(name=bone).add(range(len(ob.data.vertices)), 1.0, 'REPLACE')
    bpy.ops.object.select_all(action='DESELECT')
    for ob, _ in parts:
        ob.select_set(True)
    mesh = parts[0][0]
    bpy.context.view_layer.objects.active = mesh
    bpy.ops.object.join()
    mesh.name = "DarkKnight"
    mesh.modifiers.new("Tri", 'TRIANGULATE')
    bpy.ops.object.modifier_apply(modifier="Tri")
    tris = len(mesh.data.polygons)
    bottom = min(v.co.z for v in mesh.data.vertices)
    top = max(c.z for c in armor)
    width = max(c.x for c in armor) - min(c.x for c in armor)
    log("tris=%d verts=%d bottom=%.4f head_top=%.3f horn_top=%.3f width=%.3f"
        % (tris, len(mesh.data.vertices), bottom, top, max(v.co.z for v in mesh.data.vertices), width))
    if tris > MAX_TRIANGLES or abs(bottom) > .005 or abs(top - TARGET_HEAD_TOP) > SIZE_TOLERANCE or abs(width - TARGET_WIDTH) > SIZE_TOLERANCE:
        raise RuntimeError("大きさか三角形の数が目標から外れています")
    return mesh


# ---- 色 ---------------------------------------------------------------------------------------------

# 松明から離れると暗く沈むので、画面で見たい色よりかなり明るく塗る(09 §16.1)
COL_ARMOR_LOW  = srgb("3a2ea6")
COL_ARMOR_HIGH = srgb("7a66ff")
COL_ARMOR_ALT  = srgb("8a7aff")
COL_TRIM_LOW   = srgb("5a5aa0")
COL_TRIM_HIGH  = srgb("a8acdc")
COL_CLOTH_LOW  = srgb("5e0f58")
COL_CLOTH_HIGH = srgb("b02a96")
COL_BLADE_LOW  = srgb("a2b6fa")
COL_BLADE_HIGH = srgb("f4f8ff")
COL_HORN_LOW   = srgb("34286e")
COL_HORN_HIGH  = srgb("c0bce8")
COL_MAIL_LOW   = srgb("1c1650")
COL_MAIL_HIGH  = srgb("3a3088")
COL_TOP        = srgb("9686ff")
COL_EDGE       = srgb("b4a8ff")
COL_CREVICE    = srgb("1c1458")
COL_EYE        = srgb("7a2aa8")
COL_EYE_GLOW   = srgb("b030ff")
COL_RUNE       = srgb("7a28d8")      # 刃の溝の光。目より弱く
BLACK          = (0.0, 0.0, 0.0, 1.0)


def build_material(mesh):
    """焼き付ける色のノード。塊ごとの上下の明暗・面ごとの差・上の面の明るさ・明るい縁・重なりの奥の暗さを重ねる"""
    mat = bpy.data.materials.new("DarkKnightMat")
    mat.use_nodes = True
    g = Nodes(mat.node_tree)
    kind = g.new('ShaderNodeAttribute'); kind.attribute_name = "kind"; kind = kind.outputs['Fac']
    grad = g.new('ShaderNodeAttribute'); grad.attribute_name = "grad"; grad = grad.outputs['Fac']
    geo = g.new('ShaderNodeNewGeometry')
    pos, nrm = geo.outputs['Position'], geo.outputs['True Normal']
    z = g.new('ShaderNodeSeparateXYZ', Vector=pos).outputs['Z']
    nz = g.new('ShaderNodeSeparateXYZ', Vector=nrm).outputs['Z']
    facet = g.new('ShaderNodeTexWhiteNoise', Vector=nrm).outputs['Value']
    blotch = g.new('ShaderNodeTexNoise', Vector=pos, Scale=7.0, Detail=3.0).outputs['Fac']
    fine = g.new('ShaderNodeTexNoise', Vector=pos, Scale=26.0, Detail=2.0).outputs['Fac']
    is_kind = lambda k: g.math('COMPARE', kind, float(k), .1)

    # 鎧: 体の高さと塊の中の上下で明るくし、面ごとに少し変える
    light = g.math('ADD', g.math('MULTIPLY', g.math('DIVIDE', z, 1.8), .45), g.math('MULTIPLY', grad, .55))
    color = g.mix(light, COL_ARMOR_LOW, COL_ARMOR_HIGH)
    color = g.mix(g.math('MULTIPLY', facet, .35), color, COL_ARMOR_ALT)
    for k, lo, hi in ((TRIM, COL_TRIM_LOW, COL_TRIM_HIGH), (CLOTH, COL_CLOTH_LOW, COL_CLOTH_HIGH), (MAIL, COL_MAIL_LOW, COL_MAIL_HIGH), (HORN, COL_HORN_LOW, COL_HORN_HIGH)):
        color = g.mix(is_kind(k), color, g.mix(g.math('ADD', g.math('MULTIPLY', grad, .8), g.math('MULTIPLY', facet, .2)), lo, hi))
    # 刃: 面の向きで明暗を分け(しのぎが線に見える)、切っ先を明るくする
    side = g.new('ShaderNodeSeparateXYZ', Vector=nrm).outputs['X']
    color = g.mix(is_kind(BLADE), color, g.mix(g.math('ADD', g.math('MULTIPLY', g.step(side, -.05, .05), .55), g.math('MULTIPLY', grad, .45)), COL_BLADE_LOW, COL_BLADE_HIGH))
    # 使い込んだむら(布と刃には薄く)
    color = g.mix(g.math('MULTIPLY', g.step(blotch, .52, .70), .22), color, COL_ARMOR_LOW)
    # 脚は暗いまま残し、胸から上を明るくする(暗い所で、頭・肩・胸が先に見えるように)
    color = g.mix(g.math('MULTIPLY', g.math('MULTIPLY', g.step(z, 1.05, .30), .40), g.math('LESS_THAN', kind, .5)), color, COL_MAIL_LOW)
    # 上を向いた面を明るくする
    armor_like = g.math('LESS_THAN', kind, 1.5)
    color = g.mix(g.math('MULTIPLY', g.math('MULTIPLY', g.step(nz, .20, .85), .66), armor_like), color, COL_TOP)
    # 縁の明るい線(布は弱く)
    bevel = g.new('ShaderNodeBevel'); bevel.samples = 16; bevel.inputs['Radius'].default_value = .009
    dot = g.new('ShaderNodeVectorMath'); dot.operation = 'DOT_PRODUCT'
    g.put(dot.inputs[0], bevel.outputs[0]); g.put(dot.inputs[1], nrm)
    edge = g.math('MULTIPLY', g.step(g.math('SUBTRACT', 1.0, dot.outputs['Value']), .004, .05), .85)
    edge = g.math('MULTIPLY', edge, g.step(fine, .26, .50))
    edge = g.math('MULTIPLY', edge, g.math('SUBTRACT', 1.0, g.math('MULTIPLY', is_kind(CLOTH), .65)))
    color = g.mix(edge, color, COL_EDGE)
    # 重なりの奥の暗さ。立ち姿で隠れている面も、動くと見えるので、黒までは落とさない
    ao = g.new('ShaderNodeAmbientOcclusion'); ao.samples = 48; ao.inputs['Distance'].default_value = .11
    color = g.mix(g.math('MULTIPLY', g.step(g.math('SUBTRACT', 1.0, ao.outputs['AO']), .15, .90), .62), color, COL_CREVICE)
    color = g.mix(is_kind(EYE), color, COL_EYE)
    # 刃の中央の溝。柄の側が太く、切っ先の手前で消える(剣は初期姿勢で x = 0 に立っている)
    across = g.math('ABSOLUTE', g.new('ShaderNodeSeparateXYZ', Vector=pos).outputs['X'])
    rune = g.math('LESS_THAN', across, g.math('MULTIPLY', g.math('SUBTRACT', 1.0, g.step(grad, .10, .92)), .015))
    rune = g.math('MULTIPLY', rune, is_kind(BLADE))
    color = g.mix(g.math('MULTIPLY', rune, .8), color, COL_EYE)
    glow = g.mix(is_kind(EYE), g.mix(rune, BLACK, COL_RUNE), COL_EYE_GLOW)

    em = g.new('ShaderNodeEmission', Color=color)
    g.new('ShaderNodeOutputMaterial', Surface=em.outputs[0])
    mesh.data.materials.clear()
    mesh.data.materials.append(mat)
    return mat, g, em, color, glow


# ---- 姿勢 ---------------------------------------------------------------------------------------------

def update():
    bpy.context.view_layer.update()


def rot_z(deg):
    return Quaternion((0, 0, 1), math.radians(deg)).to_matrix()


def aim(pb, head, tail, frame):
    """骨の頭を head に置き、tail へ向ける。ねじれは、初期姿勢を体の向き frame に回した所からの最短の回転"""
    base = frame @ pb.bone.matrix_local.to_3x3()
    axis = base @ Vector((0, 1, 0))
    q = axis.rotation_difference((tail - head).normalized())
    pb.matrix = Matrix.Translation(head) @ (q.to_matrix() @ base).to_4x4()
    update()


def reach(arm, upper, lower, target, pole, frame):
    """2 本の骨を target へ届かせる。pole = 関節を曲げる向き。返り値 = 届かなかった長さ [m]"""
    pa, pb = arm.pose.bones[upper], arm.pose.bones[lower]
    pa.location = (0, 0, 0)
    pa.rotation_quaternion = Quaternion()
    update()
    head = pa.matrix.translation.copy()
    la, lb = pa.bone.length, pb.bone.length
    d = target - head
    length = min(d.length, (la + lb) * .999)
    n = d.normalized()
    ca = (la * la + length * length - lb * lb) / (2 * la * length)
    side = (pole - n * pole.dot(n)).normalized()
    knee = head + n * la * ca + side * la * math.sqrt(max(0.0, 1 - ca * ca))
    aim(pa, head, knee, frame)
    aim(pb, knee, target, frame)
    return d.length - length


STAND = {
    "L": (Vector((-.19, .10, ANKLE_Z)), 8.0, 0.0),
    "R": (Vector((.20, -.10, ANKLE_Z)), -22.0, 0.0),
}
CARRY_GRIP = Vector((.44, .20, 1.08))                      # 右肩に担ぐときの柄の位置と、刃の向き
CARRY_DIR = Vector((.22, -.42, .80)).normalized()
HAND_L = Vector((-.42, .10, .82))
DEFAULT = {
    "th": 0.0, "roll": 0.0, "loc": Vector((0, 0, -.035)),   # 腰の向き [度]・左右の傾き・移動 [m]
    "pitch": 5.0, "chest": 0.0,                             # 胸の前傾・ひねり
    "headp": -3.0, "heady": 0.0,
    "grip": CARRY_GRIP, "dir": CARRY_DIR, "wide": Vector((.42, .22, 0)),   # 柄の位置・刃の向き・刃の幅の向き(腰の向きの空間)
    "elbow": Vector((.8, -.6, -.5)),                        # 右肘を曲げる向き
    "both": 0.0, "hand": HAND_L,                            # 左手が柄を握る割合と、握らないときの位置
    "footL": STAND["L"], "footR": STAND["R"],               # 足首の位置・向き・つま先の角度(体の空間)
    "cape": None,                                           # マント [(後ろへ, 左右へ)] × 3 段 [度]。None なら 0
}
gaps = {}      # アニメ → {"hand": …, "leg": …} 届かなかった長さの最大


def apply_pose(arm, act, **over):
    p = dict(DEFAULT)
    p.update(over)
    b = arm.pose.bones
    frame = rot_z(p["th"])
    turn(b["Hips"], yaw=p["th"], roll=p["roll"], loc=p["loc"])
    turn(b["Chest"], pitch=p["pitch"], yaw=p["chest"])
    turn(b["Head"], pitch=p["headp"], yaw=p["heady"])
    cape = p["cape"] or [(0.0, 0.0)] * 3
    for s, _ in SIDES:
        turn(b["Shoulder." + s])
        for i in range(3):
            turn(b["Cape.%s.%d" % (s, i + 1)], pitch=cape[i][0], roll=cape[i][1])
    update()

    # 剣: 位置と向きを先に決め、両手をそこへ届かせる
    grip = p["loc"] + frame @ p["grip"]
    d = (frame @ p["dir"]).normalized()
    wide = frame @ p["wide"]
    wide = (wide - d * wide.dot(d)).normalized()
    turn_to = Matrix((wide, d.cross(wide), d)).transposed()
    b["Sword"].matrix = Matrix.Translation(grip) @ (turn_to @ b["Sword"].bone.matrix_local.to_3x3()).to_4x4()
    update()
    left = (p["loc"] + frame @ p["hand"]).lerp(grip - d * .13, p["both"])
    g = gaps.setdefault(act, {"hand": 0.0, "leg": 0.0})
    g["hand"] = max(g["hand"], reach(arm, "UpperArm.R", "Forearm.R", grip + d * .02, frame @ p["elbow"], frame),
                    reach(arm, "UpperArm.L", "Forearm.L", left, frame @ Vector((-.8, -.5, -.5)), frame))
    for s, x in SIDES:
        ankle, yaw, toe = p["foot" + s]
        f = rot_z(yaw)
        g["leg"] = max(g["leg"], reach(arm, "Leg." + s, "Shin." + s, ankle, f @ Vector((x * .15, 1, 0)), f))
        pb = b["Foot." + s]
        r = f @ Quaternion((-1, 0, 0), math.radians(toe)).to_matrix()
        pb.matrix = Matrix.Translation(ankle) @ (r @ pb.bone.matrix_local.to_3x3()).to_4x4()
        update()


# ---- アニメ -------------------------------------------------------------------------------------------

def pose_idle(arm, f, P):
    """待機 3.0 秒: 剣を右肩に担いで立つ。胸 → 頭 → 剣の順に遅れて息をする"""
    t = 2 * math.pi * f / P
    wave = lambda lag: math.sin(t - lag) + math.sin(lag)      # 0 コマ目で 0
    apply_pose(arm, "Idle", pitch=5 + 1.2 * wave(0), headp=-3 - 1.4 * wave(.5), heady=3 * wave(.2), loc=Vector((0, 0, -.035 + .006 * wave(0))),
               grip=CARRY_GRIP + Vector((0, 0, .008 * wave(.4))), hand=HAND_L + Vector((0, .008 * wave(.7), .006 * wave(.4))),
               cape=[(1.0 * wave(.6), 1.0 * wave(.3)), (1.6 * wave(1.0), 1.5 * wave(.8)), (2.4 * wave(1.5), 2.2 * wave(1.3))])


WALK_SPEED = 1.8      # Enemy.json の moveSpeed [m/秒]
WALK_FRAMES = 24
STANCE = .55          # 1 周のうち、足が床に着いている割合


def walk_foot(phase, x):
    """周期の中の位相(0〜1)での足首の位置・向き・つま先の角度。0〜STANCE は床の上を一定の速さで後ろへ"""
    half = WALK_SPEED * WALK_FRAMES / FPS * STANCE * .5
    if phase < STANCE:
        y, z, toe = half - 2 * half * phase / STANCE, 0.0, 0.0
        r = max(0.0, (phase / STANCE - .78) / .22)            # 離れる前に、かかとから上がる
        toe = 24 * r * r
        z = .098 * r * r
        y += .022 * r * r
    else:
        u = (phase - STANCE) / (1 - STANCE)
        e = u * u * (3 - 2 * u)
        y = -half + .022 + (2 * half - .022) * e
        z = .098 * (1 - u) ** 2 + .125 * math.sin(math.pi * u)
        toe = 24 * (1 - u) ** 2 - 14 * math.sin(math.pi * u) * u
    return Vector((x * .15, y, ANKLE_Z + z)), -x * 4.0, toe


def pose_walk(arm, f, P):
    """歩き 0.8 秒: 腰を低く、上体を揺らさずに詰める。剣は担いだまま、左腕だけ振る"""
    p = f / P
    c, sw = math.cos(2 * math.pi * p), math.sin(2 * math.pi * p)
    lag = lambda d: math.cos(4 * math.pi * (p - d))
    swing = lambda d: math.sin(2 * math.pi * (p - d))
    apply_pose(arm, "Walk", th=7 * c, roll=2.5 * sw, loc=Vector((.028 * sw, 0, -.098 - .032 * math.cos(4 * math.pi * (p - .08)))),
               pitch=9 + 3.0 * lag(.10), chest=-15 * c, headp=-7 - 2.5 * lag(.18), heady=8 * c,
               grip=CARRY_GRIP + Vector((0, .02 * c, .018 * lag(.12))), dir=CARRY_DIR + Vector((0, .09 * lag(.16), 0)), hand=HAND_L + Vector((.02, .16 * c, .02 * abs(c))),
               footR=walk_foot(p % 1.0, 1), footL=walk_foot((p + .5) % 1.0, -1),
               cape=[(-3 + 2 * lag(.05), 3 * swing(.05)), (3 + 3 * lag(.10), 5 * swing(.12)), (6 + 4 * lag(.16), 7 * swing(.20))])


def slerp_dir(a, b, t):
    return Quaternion().slerp(a.rotation_difference(b), t) @ a


EASE = {
    "s": lambda t: t * t * (3 - 2 * t),        # なめらかに始まり、なめらかに止まる
    "in": lambda t: t ** 2.2,                  # だんだん速く(振り下ろし・突き)
    "out": lambda t: 1 - (1 - t) ** 2.2,       # 速く出て、ゆっくり止まる
    "lin": lambda t: t,
}


def track(f, keys):
    """keys = [(コマ, 前のキーからの動き方, {値})]。書いていない値は、前のキーのまま"""
    state = dict(DEFAULT)
    full = []
    for frame, ease, values in keys:
        state = dict(state)
        state.update(values)
        full.append((frame, ease, state))
    if f <= full[0][0]:
        return full[0][2]
    for (f0, _, a), (f1, ease, b) in zip(full, full[1:]):
        if f > f1:
            continue
        t = EASE[ease]((f - f0) / (f1 - f0))
        out = {}
        for k in a:
            if k in ("footL", "footR"):
                lift = .06 * math.sin(math.pi * t) if (a[k][0] - b[k][0]).length > .05 else 0.0
                out[k] = (a[k][0].lerp(b[k][0], t) + Vector((0, 0, lift)), a[k][1] + (b[k][1] - a[k][1]) * t, a[k][2] + (b[k][2] - a[k][2]) * t)
            elif k == "dir":
                out[k] = slerp_dir(a[k].normalized(), b[k].normalized(), t)
            elif isinstance(a[k], Vector):
                out[k] = a[k].lerp(b[k], t)
            elif a[k] is None:
                out[k] = None
            else:
                out[k] = a[k] + (b[k] - a[k]) * t
        return out
    return full[-1][2]


def foot(x, y, yaw, toe=0.0, up=0.0):
    return Vector((x, y, ANKLE_Z + up)), yaw, toe


THRUST_FRAMES, THRUST_HIT, THRUST_HOLD = 30, 15, 20           # 0.50 秒 = Enemy.json の windup
CLEAVE_FRAMES, CLEAVE_HIT, CLEAVE_HOLD = 45, 24, 36           # 0.80 秒
SPIN_FRAMES, SPIN_HIT, SPIN_END = 36, 18, 27                  # 0.60 秒

THRUST_KEYS = [
    (0, "s", {}),
    # 剣を腰の高さで後ろへ引き、切っ先を相手へ向けて止める
    (8, "s", {"th": -42, "pitch": 10, "headp": -8, "heady": 36, "loc": Vector((.02, -.10, -.13)), "grip": rot_z(42) @ Vector((.40, -.26, 1.50)), "elbow": Vector((.8, -.5, .7)),
              "dir": rot_z(42) @ Vector((.55, .82, -.16)), "wide": rot_z(42) @ Vector((.50, -.24, .50)), "hand": rot_z(42) @ Vector((-.20, .50, 1.22)), "footL": foot(-.18, .20, 8), "footR": foot(.21, -.16, -42)}),
    (11, "s", {"th": -47, "pitch": 12, "heady": 40, "loc": Vector((.02, -.14, -.16)), "grip": rot_z(47) @ Vector((.41, -.32, 1.51)), "dir": rot_z(47) @ Vector((.55, .82, -.16)), "wide": rot_z(47) @ Vector((.50, -.24, .50))}),
    # 左足を踏み込み、腰を前へ出しながら両手で突く
    (THRUST_HIT, "in", {"th": 0, "pitch": 26, "headp": -20, "heady": 0, "loc": Vector((0, .33, -.20)), "grip": Vector((.02, .575, 1.10)), "dir": Vector((0, 1, -.05)), "wide": Vector((1, 0, .5)), "elbow": Vector((.8, -.6, -.5)), "both": 1.0,
                        "footL": foot(-.15, .50, 0), "footR": foot(.19, -.20, -28, 26, .102)}),
    (17, "out", {"pitch": 28, "loc": Vector((0, .345, -.21))}),
    (THRUST_HOLD, "s", {"pitch": 25, "loc": Vector((0, .32, -.20))}),
    (25, "s", {"th": -14, "pitch": 12, "headp": -8, "heady": 10, "loc": Vector((0, .10, -.10)), "grip": Vector((.30, .34, 1.08)), "dir": Vector((.30, .55, .75)), "wide": Vector((1, 0, .2)),
               "both": .35, "footL": foot(-.19, .24, 6), "footR": foot(.20, -.12, -24)}),
    (THRUST_FRAMES, "s", dict(DEFAULT)),
]

CLEAVE_KEYS = [
    (0, "s", {}),
    # 剣を頭の右上へ振りかぶって止める。刃は後ろへ倒さず、平らな面を相手へ見せる(正面から剣の形がそのまま見える)
    (6, "s", {"pitch": 8, "loc": Vector((0, .0, -.10)), "grip": Vector((.34, .26, 1.32)), "dir": Vector((.28, -.12, .95)), "wide": Vector((1, .1, -.2)), "both": .8, "headp": -6}),
    (14, "s", {"pitch": -5, "headp": 0, "loc": Vector((0, -.04, -.06)), "grip": Vector((.19, .19, 1.90)), "dir": Vector((.40, -.20, .90)), "wide": Vector((1, 0, -.4)), "both": 1.0,
               "elbow": Vector((.9, .1, -.4)), "footL": foot(-.19, .16, 8), "footR": foot(.21, -.14, -26)}),
    (21, "s", {"pitch": -9, "headp": 3, "loc": Vector((0, -.07, -.04)), "grip": Vector((.20, .15, 1.91)), "dir": Vector((.44, -.26, .86))}),
    # 0.1 秒で床へ
    (22.6, "in", {"pitch": 6, "headp": -8, "loc": Vector((0, .02, -.08)), "grip": Vector((.10, .42, 1.74)), "dir": Vector((.10, .20, 1.0)), "wide": Vector((.1, -1, .2))}),
    (CLEAVE_HIT, "lin", {"pitch": 43, "headp": -36, "loc": Vector((0, .135, -.26)), "grip": Vector((0, .575, .87)), "dir": Vector((0, 1, -.69)), "wide": Vector((0, .69, 1)),
                         "elbow": Vector((.8, -.6, -.5)), "footL": foot(-.19, .34, 6), "footR": foot(.20, -.20, -26, 14, .058)}),
    (26, "out", {"pitch": 46, "headp": -34, "loc": Vector((0, .14, -.285))}),
    # 刃が床に刺さったまま、頭を下げて肩で息をする
    (31, "s", {"pitch": 44.5, "headp": -22, "loc": Vector((0, .137, -.255))}),
    (CLEAVE_HOLD, "s", {"pitch": 45, "headp": -20, "loc": Vector((0, .135, -.265))}),
    (41, "s", {"pitch": 16, "headp": -10, "loc": Vector((0, .04, -.12)), "grip": Vector((.24, .40, 1.05)), "dir": Vector((.30, .55, .70)), "wide": Vector((.8, .1, .3)), "both": .5,
               "footL": foot(-.19, .16, 8), "footR": foot(.20, -.11, -23)}),
    (CLEAVE_FRAMES, "s", dict(DEFAULT)),
]


def linear(f, keys):
    if f <= keys[0][0]:
        return keys[0][1]
    for (a, va), (b, vb) in zip(keys, keys[1:]):
        if f <= b:
            return va + (vb - va) * (f - a) / (b - a)
    return keys[-1][1]


def spin_state(f):
    """回転斬り 1.2 秒: 剣を右後ろの低い所へ引き、顔は相手に向けたまま止める → 0.60 秒で刃が正面 → そのまま 1 周 → 流れて止まる → 担ぎ直す"""
    P = SPIN_FRAMES
    # 刃の向き(正面 0・左 +)。振り始めから 1 周と少し
    sword = -112 + linear(f, [(12, 0), (15, -7), (16, 18), (17, 60), (18, 104), (19, 182), (20, 252), (21, 312), (22, 360), (23, 396), (24, 420), (25, 436), (27, 452)])
    if f <= 15:
        th = keyed(f, [(0, 0), (12, -58), (15, -66)])
    else:
        th = linear(f, [(15, -66), (16, -30), (17, 18), (18, 66), (19, 128), (20, 196), (21, 258), (22, 306), (23, 336), (24, 352), (26, 360), (36, 360)])
    a = math.radians(sword - th)
    low = Vector((-math.sin(a), math.cos(a), keyed(f, [(12, -.22), (15, -.26), (18, .0), (22, .02), (27, -.12)]))).normalized()
    grip = (rot_z(max(-70, min(70, (sword - th) * .55))) @ Vector((0, .30, 0))
            + Vector((0, 0, keyed(f, [(12, .98), (15, .96), (18, 1.10), (22, 1.10), (27, 1.0)]))))
    both = 1.0
    d = low
    if f < 12:
        both = keyed(f, [(0, 0), (12, 1)])
        grip = CARRY_GRIP.lerp(grip, both) + Vector((.05, 0, .05)) * math.sin(math.pi * both)
        d = slerp_dir(CARRY_DIR, low, both)
    elif f > SPIN_END:
        t = keyed(f, [(SPIN_END, 0), (P, 1)])
        grip = grip.lerp(CARRY_GRIP, t) + Vector((.05, .02, .05)) * math.sin(math.pi * t)
        d = slerp_dir(low, CARRY_DIR, t)
        both = 1 - t
    # 溜めでは刃の平らな面を相手へ見せ、振るときは刃を進む向きへ寝かせる
    level = Vector((-d.y, d.x, 0)).normalized()
    show = keyed(f, [(0, 0), (9, 1), (15, 1), (17, 0)])
    wide_to = level * (1 - show) + (Vector((0, 0, 1)) + level * .25) * show
    rest = DEFAULT["wide"].normalized()
    wide_to = rest.lerp(wide_to, keyed(f, [(0, 0), (6, 1), (SPIN_END, 1), (P, 0)]))
    feet = {}
    wide = keyed(f, [(0, 0), (12, 1), (30, 1), (P, 0)])
    for s, x in SIDES:
        # つま先立ちで体の周りを 1 周する。右が先、左が 2 コマ遅れ
        a0, a1 = (15, 23) if s == "R" else (17, 25)
        psi = 360 * keyed(f, [(a0, 0), (a1, 1)])
        lift = .018 * math.sin(math.pi * min(1, max(0, (f - a0) / (a1 - a0))))
        at, yaw, _ = STAND[s]
        feet[s] = (rot_z(psi) @ (at + Vector((x * .06, -x * .05, 0)) * wide) + Vector((0, 0, lift)), yaw + psi, 0.0)
    look = -th * .85 if f <= 16 else max(-60, min(60, (0 if th < 180 else 360) - th))
    return {
        "th": th, "pitch": keyed(f, [(0, 5), (12, 16), (15, 18), (18, 14), (27, 14), (P, 5)]), "chest": keyed(f, [(0, 0), (15, -14), (18, 6), (27, 16), (P, 0)]),
        "headp": keyed(f, [(0, -3), (12, -12), (27, -10), (P, -3)]), "heady": look, "roll": 0.0,
        "loc": Vector((0, 0, keyed(f, [(0, -.035), (12, -.14), (15, -.16), (18, -.12), (27, -.14), (P, -.035)]))),
        "grip": grip, "dir": d, "wide": wide_to, "elbow": Vector((.8, -.6, -.5)), "both": both, "hand": HAND_L, "footL": feet["L"], "footR": feet["R"], "cape": None,
    }


ATTACKS = {
    "Thrust": (THRUST_FRAMES, THRUST_HIT, THRUST_HOLD, lambda f: track(f, THRUST_KEYS)),
    "Cleave": (CLEAVE_FRAMES, CLEAVE_HIT, CLEAVE_HOLD, lambda f: track(f, CLEAVE_KEYS)),
    "Spin":   (SPIN_FRAMES, SPIN_HIT, SPIN_END, spin_state),
}
capes = {}      # 攻撃 → コマごとのマントの角度


def solve_cape(name):
    """
    攻撃の間のマントの動きを、体の動きから先に計算しておく(決まった形になり、毎回同じに見える。09 §16.3)。
    回る向きの逆へなびき、速く動くほど広がり、体が前へ倒れてもまっすぐ垂れようとする。段ごとに遅れ、止まると行き過ぎて戻る
    """
    P, _, _, state = ATTACKS[name]
    sub = 8
    rows = [[(0.0, 0.0)] * 3]
    pos = [[0.0, 0.0] for _ in range(3)]
    vel = [[0.0, 0.0] for _ in range(3)]
    prev = state(0)
    for f in range(1, P + 1):
        now = state(f)
        spin = (now["th"] - prev["th"]) * FPS / 360.0                      # 毎秒の回転数
        drive = (now["loc"] - prev["loc"]) * FPS                            # 腰の速さ [m/秒]
        lean = now["pitch"] - DEFAULT["pitch"]
        back = min(24.0, abs(spin) * 12.0) + max(-2.0, min(9.0, drive.y * 5.0)) + min(6.0, max(0.0, -drive.z) * 5.0) - lean * .30
        side = max(-16.0, min(16.0, spin * 8.0))
        goal = [(back * k, side * k) for k in (.55, .85, 1.0)]
        for _ in range(sub):
            dt = 1.0 / (FPS * sub)
            for i in range(3):
                rate = (17.0, 14.0, 11.5)[i]
                for a in range(2):
                    acc = (goal[i][a] - pos[i][a]) * rate * rate - vel[i][a] * 2 * .42 * rate
                    vel[i][a] += acc * dt
                    pos[i][a] += vel[i][a] * dt
        # 後ろ足が大きく動く攻撃では、戻りの揺れでマントが脚へ入らないよう、後ろへ残す
        floor = keyed(f, [(0, -9), (12, {"Thrust": 7, "Cleave": -9, "Spin": 9}[name])])
        # 最後は待機の形へ戻す
        fade = 1.0 - keyed(f, [(P - 9, 0), (P, 1)])
        rows.append([(max(floor, pos[i][0]) * fade, pos[i][1] * fade) for i in range(3)])
        prev = now
    capes[name] = rows


def pose_attack(name):
    def pose(arm, f, P):
        state = dict(ATTACKS[name][3](f))
        state["cape"] = capes[name][f]
        apply_pose(arm, name, **state)
    return pose


# ---- 検査 ---------------------------------------------------------------------------------------------

# 攻撃ごとの、切っ先の距離(当たりのコマ)と、届く距離・扇の半角(Enemy.json の range + 主人公の半径 0.4 m・angle / 2)
ATTACK_LIMITS = {"Thrust": ((1.90, 2.00), 2.00, 20.0), "Cleave": ((1.50, 1.70), 1.70, 45.0), "Spin": ((1.30, 1.40), 1.40, 180.0)}


def verify(arm, mesh, acts):
    """書き出す前の数値の検査(09 §16.4 K2)"""
    sc = bpy.context.scene
    names = [g.name for g in mesh.vertex_groups]
    group = [max(v.groups, key=lambda g: g.weight).group for v in mesh.data.vertices]
    ids = lambda pred: [i for i, g in enumerate(group) if pred(names[g])]
    sword, cape = ids(lambda n: n == "Sword"), ids(lambda n: n.startswith("Cape"))
    body = ids(lambda n: n != "Sword")
    core = {names.index(n) for n in ("Hips", "Chest", "Leg.L", "Leg.R", "Shin.L", "Shin.R")}
    core_faces = [tuple(p.vertices) for p in mesh.data.polygons if all(group[i] in core for i in p.vertices)]
    tip = max(sword, key=lambda i: mesh.data.vertices[i].co.z)
    if max(len(v.groups) for v in mesh.data.vertices) > 4 or {names[g.group] for v in mesh.data.vertices for g in v.groups} != set(BONES):
        raise RuntimeError("重みが 4 本を超えるか、頂点の無い骨があります")
    errors, start = [], {}
    for act in acts:
        arm.animation_data.action = act
        name, P = act.name, int(act.frame_range[1] - act.frame_range[0])
        frames, sunk = [], (0.0, -1)
        for f in range(P + 1):
            sc.frame_set(f + 1)
            ev = mesh.evaluated_get(bpy.context.evaluated_depsgraph_get())
            me = ev.to_mesh()
            co = [v.co.copy() for v in me.vertices]
            ev.to_mesh_clear()
            frames.append(co)
            tree = BVHTree.FromPolygons(co, core_faces)
            for i in cape:
                hit, normal, _, dist = tree.find_nearest(co[i])
                if (co[i] - hit).dot(normal) < 0 and dist > sunk[0]:
                    sunk = (dist, f)
        low = min(co[i].z for co in frames for i in body)
        blade_low = min(co[i].z for co in frames for i in sword)
        spread = max(math.hypot(c.x, c.y) for co in frames for c in co)
        loop = max((a - b).length for a, b in zip(frames[0], frames[-1]))
        start[name] = frames[0]
        g = gaps[name]
        log("%s %.2fs low=%.3f blade_low=%.3f spread=%.3f loop=%.4f gap hand=%.3f leg=%.3f cape_in=%.3f(f%d)"
            % (name, P / FPS, low, blade_low, spread, loop, g["hand"], g["leg"], sunk[0], sunk[1]))
        if low < -.01 or blade_low < (-.08 if name == "Cleave" else -.01):
            errors.append("%s: 床に沈む" % name)
        if loop > .001:
            errors.append("%s: 最初と最後が違う" % name)
        if g["hand"] > .01 or g["leg"] > .02:
            errors.append("%s: 手か足が届かない" % name)
        if sunk[0] > .02:
            errors.append("%s: マントが体に入る" % name)
        if name in ("Idle", "Walk") and spread > .80:
            errors.append("%s: 広がりが大きい" % name)
        if name == "Walk":
            down = []
            for s, _ in SIDES:
                sole = ids(lambda n: n == "Foot." + s)
                on = [min(frames[f][i].z for i in sole) < .01 for f in range(P)]
                down.append(on)
                heel = [sum(frames[f][i].y for i in sole) / len(sole) for f in range(P)]
                flat = [max(frames[f][i].z for i in sole) < .16 for f in range(P)]      # かかとが上がる前だけ見る
                for f in range(P):
                    n = (f + 1) % P
                    if on[f - 1] and on[f] and on[n] and flat[f] and flat[n]:
                        v = -(heel[n] - heel[f]) * FPS
                        if abs(v - WALK_SPEED) > WALK_SPEED * .15:
                            errors.append("Walk: %s の足が滑る f%d %.2f m/s" % (s, f, v))
            log("Walk foot down L=%s R=%s" % tuple("".join("#" if o else "." for o in d) for d in down))
            if not all(a or b for a, b in zip(*down)):
                errors.append("Walk: 両足が浮くコマがある")
        if name in ATTACKS:
            _, hit, hold, _ = ATTACKS[name]
            (near, far), limit, half = ATTACK_LIMITS[name]
            dist = [math.hypot(co[tip].x, co[tip].y) for co in frames]
            angle = lambda c: abs(math.degrees(math.atan2(c.x, c.y)))
            over = max(max(math.hypot(co[i].x, co[i].y) for i in sword) for co in frames[hit:hold + 1])
            wide = max(angle(co[i]) for co in frames[hit:hold + 1] for i in sword if math.hypot(co[i].x, co[i].y) > .6)
            log("%s tip at hit=%.3f z=%.3f angle=%.1f reach=%.3f wide=%.1f" % (name, dist[hit], frames[hit][tip].z, angle(frames[hit][tip]), over, wide))
            if not near <= dist[hit] <= far or over > limit + .001:
                errors.append("%s: 切っ先の距離" % name)
            if wide > half or angle(frames[hit][tip]) > 5:
                errors.append("%s: 刃の向き" % name)
            if name == "Thrust" and dist[hit] < max(dist) - .03:
                errors.append("Thrust: 当たりのコマが一番前でない")
            if name == "Cleave" and not next(f for f, co in enumerate(frames) if f > 14 and co[tip].z < .03) == hit:
                errors.append("Cleave: 刃が当たりのコマに床へ着かない")
            if max((a - b).length for a, b in zip(frames[0], start["Idle"])) > .001:
                errors.append("%s: 始まりが待機と違う" % name)
    if errors:
        raise RuntimeError(" / ".join(errors))


# ---- 確かめ用の絵 --------------------------------------------------------------------------------------

def preview(out, arm, acts, g, em, tex):
    os.makedirs(out, exist_ok=True)
    g.put(em.inputs[0], tex.outputs[0])
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_WORKBENCH'
    sc.display.shading.light = 'STUDIO'
    sc.display.shading.color_type = 'TEXTURE'
    sc.view_settings.view_transform = 'Standard'
    sc.render.resolution_x = sc.render.resolution_y = 420
    cd = bpy.data.cameras.new("C"); cd.type = 'ORTHO'; cd.ortho_scale = 3.4
    cam = bpy.data.objects.new("C", cd); sc.collection.objects.link(cam); sc.camera = cam

    def shot(pos, name, target=(0, .25, 1.0)):
        cam.location = Vector(target) + Vector(pos)
        cam.rotation_euler = (-Vector(pos)).to_track_quat('-Z', 'Y').to_euler()
        sc.render.filepath = os.path.join(out, name)
        bpy.ops.render.render(write_still=True)

    arm.animation_data.action = acts[0]
    sc.frame_set(1)
    for i, p in enumerate(((0, 5, .4), (0, 3.2, 3.2), (3.3, 3.6, 2.2), (5, 0, .4), (-3, -4, 2.4))):
        shot(p, "still_%d.png" % i, (0, 0, 1.05))
    for act, frames in ((acts[1], range(0, 24, 3)), (acts[2], (0, 4, 8, 11, 13, 14, 15, 17, 20, 25)),
                        (acts[3], (0, 6, 14, 21, 22, 23, 24, 26, 31, 38)), (acts[4], (0, 6, 12, 15, 16, 17, 18, 19, 21, 24, 27, 31))):
        arm.animation_data.action = act
        for f in frames:
            sc.frame_set(f + 1)
            shot((4.2, 2.6, 1.8), "%s_%02d.png" % (act.name, f))


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    out = argv[argv.index("--preview") + 1] if "--preview" in argv else None
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.render.fps = FPS
    os.makedirs(OUT_DIR, exist_ok=True)
    rig.tag = "knight"
    rng.seed(SEED)
    build_body()
    rig.check_folds(skip=("cape",))
    mesh = join()
    rig.unwrap(mesh)
    arm = rig.build_armature(mesh, "DarkKnightArmature", BONES)
    for name in ATTACKS:
        solve_cape(name)
    acts = [rig.make_action(arm, "Idle", 90, pose_idle), rig.make_action(arm, "Walk", WALK_FRAMES, pose_walk)]
    acts += [rig.make_action(arm, name, ATTACKS[name][0], pose_attack(name)) for name in ATTACKS]
    # 検査に通ってから書き出す(画像だけ新しくなると、UV が合わず色がずれる)
    verify(arm, mesh, acts)
    arm.data.pose_position = 'REST'
    mat, g, em, color, glow = build_material(mesh)
    g.put(em.inputs[0], glow)
    bake(mesh, mat, EMISSIVE)
    g.put(em.inputs[0], color)
    tex = bake(mesh, mat, ALBEDO)
    arm.data.pose_position = 'POSE'
    if out:
        preview(out, arm, acts, g, em, tex)
    rig.export(arm, mesh, DST)
    rig.check_bind(DST)


if __name__ == "__main__":
    main()
