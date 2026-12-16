# -*- coding: utf-8 -*-
"""
スライムの形を作り直す(09 §14.9 S6e)。元のモデル(生成 AI)は水玉が形の盛り上がりになっていて、ならしても段差が残るので、
ボクセルで作り直してなめらかにし、UV を作り直して色(水玉を消した色。目は元のまま)を焼き付ける。骨は付けない(rig_slime.py)。

  /Applications/Blender.app/Contents/MacOS/Blender -b --python Game/Tools/SlimeRig/remesh_slime.py

入力: Game/Assets/modelData/Slime/slime.fbx(元の形と UV)・slime_albedo_base.png(remove_spots.py が作る水玉を消した色)
出力(同じフォルダ):
  slime_body.fbx          … 作り直した形(三角形。メートル・幅 TARGET_WIDTH・底が原点・ゲームの前を向く。骨なし)
  slime_body_albedo.png   … 新しい UV の色(BAKE_SIZE × BAKE_SIZE)
手順: 大きさと向きを直す → ボクセルで作り直す(VOXEL_SIZE)→ 体積を保ってならす(SMOOTH_ITERATIONS)→ 三角形の数が MAX_TRIANGLES 以下に
なるよう減らす → 三角形にする → もう一度軽くならす → 幅を戻して底を 0 にそろえる → UV を作り直す → 元の形の色を新しい形へ焼き付ける(Cycles の DIFFUSE の色だけ)。
乱数は使わない。Blender 5.2 で書いた。
"""
import bpy, bmesh, math, os
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
SLIME_DIR = os.path.normpath(os.path.join(HERE, "..", "..", "Assets", "modelData", "Slime"))
SRC = os.path.join(SLIME_DIR, "slime.fbx")
SRC_ALBEDO = os.path.join(SLIME_DIR, "slime_albedo_base.png")
DST = os.path.join(SLIME_DIR, "slime_body.fbx")
DST_ALBEDO = os.path.join(SLIME_DIR, "slime_body_albedo.png")

# 大きさと向き(元の FBX は幅 1.9035 m・原点が体の中心・顔が -Y)。ゲームでは補正しないので、ここで幅 TARGET_WIDTH・底が原点・顔が +Y にする
SRC_BOTTOM_Z = -0.6453
SRC_WIDTH = 1.9035
TARGET_WIDTH = 0.8
K = TARGET_WIDTH / SRC_WIDTH

VOXEL_SIZE = 0.012          # ボクセルの大きさ [m](幅 0.8 m を約 66 個)
SMOOTH_ITERATIONS = 30      # 体積を保ってならす回数(水玉の盛り上がりの跡を消す)
MAX_TRIANGLES = 10000       # 今のモデル(三角形 1 万)より重くしない
POST_SMOOTH_ITERATIONS = 10 # 減らしたあとにならす回数
BAKE_SIZE = 2048
BAKE_CAGE = 0.02            # 焼き付けのとき、新しい形から外へ・内へ探す距離 [m]
BAKE_MARGIN = 8             # UV の島の外へ色を広げる画素の数


def load_source():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=SRC)
    src = [o for o in bpy.data.objects if o.type == 'MESH'][0]
    src.name = "SlimeSource"
    src.data.transform(src.matrix_world)
    src.matrix_world = Matrix.Identity(4)
    src.data.transform(Matrix.Translation((0.0, 0.0, -SRC_BOTTOM_Z * K)) @ Matrix.Rotation(math.pi, 4, 'Z') @ Matrix.Scale(K, 4))
    mat = bpy.data.materials.new("SlimeSourceMat")
    mat.use_nodes = True
    tex = mat.node_tree.nodes.new('ShaderNodeTexImage')
    tex.image = bpy.data.images.load(SRC_ALBEDO)
    mat.node_tree.links.new(tex.outputs['Color'], mat.node_tree.nodes['Principled BSDF'].inputs['Base Color'])
    src.data.materials.clear()
    src.data.materials.append(mat)
    return src


def apply_modifier(obj, mod):
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.modifier_apply(modifier=mod.name)


def build_body(src):
    body = src.copy()
    body.data = src.data.copy()
    body.name = "SlimeBody"
    bpy.context.scene.collection.objects.link(body)
    for name in ("custom_normal", "sharp_edge"):   # 元の形の分割法線と鋭い辺は持ち込まない
        attr = body.data.attributes.get(name)
        if attr is not None:
            body.data.attributes.remove(attr)

    m = body.modifiers.new("Remesh", 'REMESH')
    m.mode = 'VOXEL'
    m.voxel_size = VOXEL_SIZE
    m.use_smooth_shade = True
    apply_modifier(body, m)

    m = body.modifiers.new("Smooth", 'LAPLACIANSMOOTH')
    m.iterations = SMOOTH_ITERATIONS
    m.lambda_factor = 1.0
    m.use_volume_preserve = True
    apply_modifier(body, m)

    # 三角形の数(四角形は 2 枚に数える)を MAX_TRIANGLES 以下にする
    tris = sum(len(p.vertices) - 2 for p in body.data.polygons)
    if tris > MAX_TRIANGLES:
        m = body.modifiers.new("Decimate", 'DECIMATE')
        m.decimate_type = 'COLLAPSE'
        m.ratio = MAX_TRIANGLES / tris * 0.98
        apply_modifier(body, m)

    m = body.modifiers.new("Triangulate", 'TRIANGULATE')
    apply_modifier(body, m)

    # 減らすと細い三角形の折れ目が残るので、もう一度軽く体積を保ってならす
    m = body.modifiers.new("Smooth2", 'LAPLACIANSMOOTH')
    m.iterations = POST_SMOOTH_ITERATIONS
    m.lambda_factor = 1.0
    m.use_volume_preserve = True
    apply_modifier(body, m)

    # ならすと少し縮むので、幅を TARGET_WIDTH に戻し(縦横同じ倍率)、底を 0 にそろえる
    xs = [v.co.x for v in body.data.vertices]
    body.data.transform(Matrix.Scale(TARGET_WIDTH / (max(xs) - min(xs)), 4))
    min_z = min(v.co.z for v in body.data.vertices)
    body.data.transform(Matrix.Translation((0.0, 0.0, -min_z)))
    for p in body.data.polygons:
        p.use_smooth = True
    body.data.update()
    return body


def make_uv(body):
    bpy.ops.object.select_all(action='DESELECT')
    body.select_set(True)
    bpy.context.view_layer.objects.active = body
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=0.01)
    bpy.ops.object.mode_set(mode='OBJECT')


def count_uv_islands(body):
    bm = bmesh.new()
    bm.from_mesh(body.data)
    uv = bm.loops.layers.uv.active
    bm.faces.ensure_lookup_table()
    seen = set()
    islands = 0
    for f in bm.faces:
        if f.index in seen:
            continue
        islands += 1
        stack = [f]
        seen.add(f.index)
        while stack:
            cur = stack.pop()
            for e in cur.edges:
                for g in e.link_faces:
                    if g.index in seen:
                        continue
                    # 辺の両端の UV が両方の面で同じならつながっている
                    same = all((next(l for l in cur.loops if l.vert == v)[uv].uv - next(l for l in g.loops if l.vert == v)[uv].uv).length < 1e-6 for v in e.verts)
                    if same:
                        seen.add(g.index)
                        stack.append(g)
    bm.free()
    return islands


def bake(src, body):
    img = bpy.data.images.new("SlimeBodyAlbedo", BAKE_SIZE, BAKE_SIZE, alpha=False)
    mat = bpy.data.materials.new("SlimeBodyMat")
    mat.use_nodes = True
    node = mat.node_tree.nodes.new('ShaderNodeTexImage')
    node.image = img
    mat.node_tree.nodes.active = node
    body.data.materials.clear()
    body.data.materials.append(mat)

    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'
    sc.cycles.device = 'CPU'
    sc.cycles.samples = 1
    sc.cycles.seed = 0
    bpy.ops.object.select_all(action='DESELECT')
    src.select_set(True)
    body.select_set(True)
    bpy.context.view_layer.objects.active = body
    bpy.ops.object.bake(type='DIFFUSE', pass_filter={'COLOR'}, use_selected_to_active=True,
                        cage_extrusion=BAKE_CAGE, max_ray_distance=BAKE_CAGE * 2.0, margin=BAKE_MARGIN)
    img.filepath_raw = DST_ALBEDO
    img.file_format = 'PNG'
    img.save()


def export(body):
    bpy.ops.object.select_all(action='DESELECT')
    body.select_set(True)
    bpy.context.view_layer.objects.active = body
    # 単位と軸は rig_slime.py と同じ(エンジンは FBX の単位を変換しない)
    bpy.ops.export_scene.fbx(filepath=DST, use_selection=True, object_types={'MESH'},
                             apply_scale_options='FBX_SCALE_UNITS', axis_forward='-Z', axis_up='Y', path_mode='STRIP')


def main():
    src = load_source()
    body = build_body(src)
    make_uv(body)
    xs = [v.co.x for v in body.data.vertices]
    zs = [v.co.z for v in body.data.vertices]
    print("[remesh] triangles=%d verts=%d uv_islands=%d width=%.3f height=%.3f bottom=%.4f" % (
        len(body.data.polygons), len(body.data.vertices), count_uv_islands(body), max(xs) - min(xs), max(zs) - min(zs), min(zs)))
    bake(src, body)
    print("[remesh] baked %s" % DST_ALBEDO)
    export(body)
    print("[remesh] exported %s" % DST)


if __name__ == "__main__":
    main()
