# -*- coding: utf-8 -*-
"""
スライムの色のテクスチャから白い水玉を消し、周りの青で埋めた下地の色を作る(09 §14.8 S6d)。
水玉はエンジンの流れる模様(M2)でシェーダが描くので、テクスチャには残さない。
できた色は remesh_slime.py が作り直した形へ焼き付ける元にする(09 §14.9 S6e。ゲームはこの画像を直接は使わない)。

  /Applications/Blender.app/Contents/MacOS/Blender -b --python Game/Tools/SlimeRig/remove_spots.py

入力: Game/Assets/modelData/Slime/slime.fbx(UV)・slime_albedo.png
出力(同じフォルダ):
  slime_albedo_base.png … 水玉を消した色
手順(09 §14.8.2。画素を継ぎはぎで直すと、水玉の面の平らな塗りと縁の帯の筋が丸い跡として残ったので、体の色を頂点の色で作り直す):
  (1) 目の面(暗い画素(明るさ < EYE_LUMA_MAX)を含む面)はそのまま残す。
  (2) 水玉の跡の面 = UV の重心の色の赤が WHITE_R_MIN を超える面と、白っぽい画素を含む面(水玉の縁の帯)と、それらに辺で隣り合う面。
  (3) 残りのきれいな面の画素の平均の色を頂点へ集め、色の無い頂点は辺でつながる頂点から外側へ 1 段ずつ埋める。
  (4) 頂点の色を辺でつながる頂点の平均へ SMOOTH_STEPS 回寄せる(体の大きな色の流れは残り、縁の帯や面ごとの段差は消える)。
  (5) 目でない面の UV の三角形を、頂点の色を重心座標で補間して塗る(同じ頂点は UV の継ぎ目の両側で同じ色なので継ぎ目が出ない)。
  (6) 三角形の外(島の外の滲み)は、塗った画素から BLEED_PX 画素だけ 1 画素ずつ広げて埋める(拡大縮小・mip で混ざるため)。
乱数は使わない。Blender 5.2 で書いた(numpy は Blender 同梱の物)。
"""
import bpy, bmesh, os, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
SLIME_DIR = os.path.normpath(os.path.join(HERE, "..", "..", "Assets", "modelData", "Slime"))
SRC_FBX = os.path.join(SLIME_DIR, "slime.fbx")
SRC_ALBEDO = os.path.join(SLIME_DIR, "slime_albedo.png")
DST_ALBEDO = os.path.join(SLIME_DIR, "slime_albedo_base.png")

WHITE_R_MIN = 150         # 白っぽい: 赤の成分がこれを超える(体の青の赤は 80〜143 に、水玉の白は 192 以上に集まる。
                          # 間の 144〜191 は水玉の縁の薄い水色で、これも水玉に入れる。一番低い成分 > 0.7 の判定では縁が残った)
BLACK_MAX = 0.05 * 255    # 色のない画素(UV の島の外の黒): 一番高い成分がこれ以下
EYE_LUMA_MAX = 0.25 * 255 # 目: 明るさ(0.299R + 0.587G + 0.114B)がこれ未満の画素を含む面
SMOOTH_STEPS = 30         # (4) 頂点の色をならす回数
BLEED_PX = 8              # (6) 三角形の外へ広げる画素の数


def load_image(path):
    """画像を (高さ, 幅, 3) の uint8 にする。Blender の画像は下の行から並ぶので、行の番号 = v × 高さ(UV と同じ向き)"""
    img = bpy.data.images.load(path)
    img.colorspace_settings.name = 'Non-Color'   # 書いてある値のまま読む(sRGB → linear に直さない)
    w, h = img.size
    buf = np.empty(w * h * 4, dtype=np.float32)
    img.pixels.foreach_get(buf)
    return np.clip(np.round(buf.reshape(h, w, 4)[:, :, :3] * 255.0), 0, 255).astype(np.uint8)


def save_image(path, rgb):
    """(高さ, 幅, 3) か (高さ, 幅) の uint8 を PNG に書く"""
    h, w = rgb.shape[:2]
    if rgb.ndim == 2:
        rgb = np.repeat(rgb[:, :, None], 3, axis=2)
    rgba = np.concatenate([rgb.astype(np.float32) / 255.0, np.ones((h, w, 1), dtype=np.float32)], axis=2)
    img = bpy.data.images.new(os.path.basename(path), w, h, alpha=False, float_buffer=False)
    img.colorspace_settings.name = 'Non-Color'
    img.pixels.foreach_set(rgba.ravel())
    img.filepath_raw = path
    img.file_format = 'PNG'
    img.save()


def load_mesh():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=SRC_FBX)
    mesh = [o for o in bpy.data.objects if o.type == 'MESH'][0]
    bm = bmesh.new()
    bm.from_mesh(mesh.data)
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
    bm.faces.ensure_lookup_table()
    return bm


def face_uvs(bm):
    """面ごとの UV の三角形 (面の数, 3, 2)"""
    uv_layer = bm.loops.layers.uv.active
    return np.array([[loop[uv_layer].uv[:] for loop in f.loops] for f in bm.faces], dtype=np.float64)


def raster_triangle(tri_px, w, h):
    """画素の中心が三角形 (3, 2)[画素の単位] の中にある画素の (行, 列) を返す"""
    x0 = max(int(np.floor(tri_px[:, 0].min())), 0); x1 = min(int(np.ceil(tri_px[:, 0].max())), w - 1)
    y0 = max(int(np.floor(tri_px[:, 1].min())), 0); y1 = min(int(np.ceil(tri_px[:, 1].max())), h - 1)
    if x1 < x0 or y1 < y0:
        return np.empty(0, dtype=np.int64), np.empty(0, dtype=np.int64)
    xs, ys = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
    (ax, ay), (bx, by), (cx, cy) = tri_px
    def edge(px, py, qx, qy):
        return (qx - px) * (ys - py) - (qy - py) * (xs - px)
    e0, e1, e2 = edge(ax, ay, bx, by), edge(bx, by, cx, cy), edge(cx, cy, ax, ay)
    inside = ((e0 >= 0) & (e1 >= 0) & (e2 >= 0)) | ((e0 <= 0) & (e1 <= 0) & (e2 <= 0))
    rows, cols = np.nonzero(inside)
    return rows + y0, cols + x0


def raster_bary(tri_px, w, h):
    """三角形の中の画素の (行, 列) と重心座標 (n, 3) を返す"""
    rows, cols = raster_triangle(tri_px, w, h)
    if len(rows) == 0:
        return rows, cols, np.empty((0, 3))
    (ax, ay), (bx, by), (cx, cy) = tri_px
    px = cols + 0.5; py = rows + 0.5
    det = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
    if abs(det) < 1e-12:
        l0 = np.full(len(rows), 1.0 / 3); l1 = l0.copy()
    else:
        l0 = ((by - cy) * (px - cx) + (cx - bx) * (py - cy)) / det
        l1 = ((cy - ay) * (px - cx) + (ax - cx) * (py - cy)) / det
    bary = np.clip(np.stack([l0, l1, 1.0 - l0 - l1], axis=1), 0.0, 1.0)
    bary /= bary.sum(axis=1, keepdims=True)
    return rows, cols, bary


def shift(a, dy, dx):
    """a を (dy, dx) だけずらす(端は回り込まず、空いた所は 0)"""
    out = np.zeros_like(a)
    h, w = a.shape[:2]
    ys, yd = (slice(0, h - dy), slice(dy, h)) if dy >= 0 else (slice(-dy, h), slice(0, h + dy))
    xs, xd = (slice(0, w - dx), slice(dx, w)) if dx >= 0 else (slice(-dx, w), slice(0, w + dx))
    out[yd, xd] = a[ys, xs]
    return out


def dilate_fill(img, filled, steps):
    """filled の画素から steps 画素だけ、周りの平均の色で 1 画素ずつ広げる。広げた画素の印を返す"""
    h, w = filled.shape
    grown = np.zeros_like(filled)
    for _ in range(steps):
        acc = np.zeros((h, w, 3), dtype=np.float64)
        cnt = np.zeros((h, w), dtype=np.float64)
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                if dy == 0 and dx == 0:
                    continue
                g = shift(filled, dy, dx)
                c = shift(img, dy, dx).astype(np.float64)
                acc += c * g[:, :, None]
                cnt += g
        new = ~filled & (cnt > 0)
        img[new] = np.round(acc[new] / cnt[new][:, None]).astype(np.uint8)
        filled |= new
        grown |= new
    return grown


def main():
    albedo = load_image(SRC_ALBEDO)
    h, w = albedo.shape[:2]
    whiteish = albedo[:, :, 0] > WHITE_R_MIN
    luma = albedo[:, :, 0] * 0.299 + albedo[:, :, 1] * 0.587 + albedo[:, :, 2] * 0.114
    dark = (luma < EYE_LUMA_MAX) & (albedo.max(axis=2) > BLACK_MAX)

    bm = load_mesh()
    bm.verts.ensure_lookup_table()
    uvs = face_uvs(bm)
    n_faces = len(bm.faces)
    scale = np.array([w, h], dtype=np.float64)
    face_verts = np.array([[v.index for v in f.verts] for f in bm.faces], dtype=np.int64)

    # 面ごとの画素と重心座標
    rasters = [raster_bary(uvs[i] * scale, w, h) for i in range(n_faces)]

    # (1) 目の面、(2) 水玉の跡の面
    cen = uvs.mean(axis=1)
    cx = np.clip((cen[:, 0] * w).astype(np.int64), 0, w - 1)
    cy = np.clip((cen[:, 1] * h).astype(np.int64), 0, h - 1)
    is_eye = np.array([len(r) > 0 and dark[r, c].any() for r, c, _ in rasters])
    dirty = np.array([(albedo[cy[i], cx[i], 0] > WHITE_R_MIN) or (len(rasters[i][0]) > 0 and whiteish[rasters[i][0], rasters[i][1]].any())
                      for i in range(n_faces)]) & ~is_eye
    neighbors = [[e_f.index for e in f.edges for e_f in e.link_faces if e_f.index != f.index] for f in bm.faces]
    ring = np.array([any(dirty[j] for j in neighbors[i]) for i in range(n_faces)]) & ~is_eye
    dirty |= ring
    print("[spots] faces=%d eye_faces=%d dirty_faces=%d" % (n_faces, int(is_eye.sum()), int(dirty.sum())))

    # (3) きれいな面の色を頂点へ集める
    n_verts = len(bm.verts)
    vsum = np.zeros((n_verts, 3)); vcnt = np.zeros(n_verts)
    for i in np.nonzero(~dirty & ~is_eye)[0]:
        rows, cols, _ = rasters[i]
        c = albedo[rows, cols].mean(axis=0) if len(rows) > 0 else albedo[cy[i], cx[i]].astype(np.float64)
        for v in face_verts[i]:
            vsum[v] += c; vcnt[v] += 1
    known = vcnt > 0
    vcol = np.zeros((n_verts, 3)); vcol[known] = vsum[known] / vcnt[known][:, None]
    vnbr = [[e.other_vert(v).index for e in v.link_edges] for v in bm.verts]
    steps = 0
    while not known.all():
        layer = {}
        for v in np.nonzero(~known)[0]:
            ns = [u for u in vnbr[v] if known[u]]
            if ns:
                layer[v] = vcol[ns].mean(axis=0)
        if not layer:
            break
        for v, c in layer.items():
            vcol[v] = c; known[v] = True
        steps += 1
    print("[spots] fill_steps=%d unknown_verts=%d" % (steps, int((~known).sum())))

    # (4) 頂点の色をならす
    for _ in range(SMOOTH_STEPS):
        vcol = np.array([vcol[ns].mean(axis=0) if ns else vcol[k] for k, ns in enumerate(vnbr)])

    # (5) 目でない面を頂点の色で塗る。目の面は元の画素のまま
    out = albedo.copy()
    painted = np.zeros((h, w), dtype=bool)
    mask = np.zeros((h, w), dtype=bool)
    eye_pixels = np.zeros((h, w), dtype=bool)
    for i in range(n_faces):
        rows, cols, bary = rasters[i]
        if len(rows) == 0:
            continue
        if is_eye[i]:
            painted[rows, cols] = True
            eye_pixels[rows, cols] = True
            continue
        c = bary @ vcol[face_verts[i]]
        out[rows, cols] = np.clip(np.round(c), 0, 255).astype(np.uint8)
        painted[rows, cols] = True
        if dirty[i]:
            mask[rows, cols] = True

    # (6) 三角形の外の滲み: 塗った画素から BLEED_PX 画素だけ広げ、その外は黒
    keep = painted.copy()
    out[~keep] = 0
    grown = dilate_fill(out, keep, BLEED_PX)
    # 印の滲み: 印の画素から BLEED_PX 画素の中で、広げた画素
    m = mask.copy()
    for _ in range(BLEED_PX):
        m |= (shift(m, 1, 0) | shift(m, -1, 0) | shift(m, 0, 1) | shift(m, 0, -1)) & grown
    mask = m

    # 目の光(白い点)と、目の画素から広げた滲みは残してよい
    near_eye = eye_pixels.copy()
    for _ in range(BLEED_PX):
        near_eye |= shift(near_eye, 1, 0) | shift(near_eye, -1, 0) | shift(near_eye, 0, 1) | shift(near_eye, 0, -1)
    remain = int(((out[:, :, 0] > WHITE_R_MIN) & ~near_eye).sum())
    print("[spots] whiteish_remaining=%d rebuilt_pixels=%d" % (remain, int(mask.sum())))
    save_image(DST_ALBEDO, out)
    print("[spots] wrote %s" % DST_ALBEDO)


if __name__ == "__main__":
    main()
