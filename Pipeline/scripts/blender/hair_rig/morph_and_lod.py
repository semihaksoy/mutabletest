"""Barycentric MetaHuman morph baking, Fit_UnderHat synthesis & Crowd LOD1 scalp decimation.
Exports: bake_all_morphs_and_underhat, optimize_lod1_scalp
"""
from __future__ import annotations

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree


def _barycentric(p: Vector, a: Vector, b: Vector, c: Vector) -> tuple[float, float, float]:
    v0, v1, v2 = b - a, c - a, p - a
    d00, d01, d11 = v0.dot(v0), v0.dot(v1), v1.dot(v1)
    d20, d21 = v2.dot(v0), v2.dot(v1)
    denom = d00 * d11 - d01 * d01
    if abs(denom) < 1e-12:
        return (1.0, 0.0, 0.0)
    v = max(0.0, min(1.0, (d11 * d20 - d01 * d21) / denom))
    w = max(0.0, min(1.0, (d00 * d21 - d01 * d20) / denom))
    u = max(0.0, min(1.0, 1.0 - v - w))
    s = u + v + w
    return (u / s, v / s, w / s) if s > 1e-8 else (1.0, 0.0, 0.0)


def bake_all_morphs_and_underhat(
    obj: bpy.types.Object, head_obj: bpy.types.Object, arm: bpy.types.Object,
    tail_vset: set[int], p_tie_cm: np.ndarray | None, ear_mid_cm: np.ndarray,
    top_z_cm: float, kind_to_idx: dict[str, int]
) -> int:
    """Transfer head/body/facial morphs from MetaHuman head onto hair and synthesize Fit_UnderHat."""
    me_h = head_obj.data
    if not me_h.shape_keys or "Basis" not in me_h.shape_keys.key_blocks:
        return 0

    xform_h = arm.matrix_world.inverted() @ head_obj.matrix_world
    rot_h = np.array(xform_h.to_3x3(), dtype=np.float64)
    trans_h = np.array(xform_h.translation, dtype=np.float64)

    nh = len(me_h.vertices)
    h_buf = np.empty(nh * 3, dtype=np.float32)
    me_h.shape_keys.key_blocks["Basis"].data.foreach_get("co", h_buf)
    h_basis_loc = h_buf.reshape(nh, 3).astype(np.float64)
    h_basis_cm = h_basis_loc @ rot_h.T + trans_h

    tris = []
    for p in me_h.polygons:
        if p.material_index != 0:
            continue
        vs = list(p.vertices)
        for i in range(1, len(vs) - 1):
            tris.append((vs[0], vs[i], vs[i + 1]))
    h_bvh = BVHTree.FromPolygons([Vector(pt) for pt in h_basis_cm], tris)

    me = obj.data
    nv = len(me.vertices)
    if me.shape_keys is None:
        obj.shape_key_add(name="Basis", from_mix=False)
    kbs = me.shape_keys.key_blocks
    g_buf = np.empty(nv * 3, dtype=np.float32)
    kbs["Basis"].data.foreach_get("co", g_buf)
    g_basis = g_buf.reshape(nv, 3).astype(np.float64)

    v0 = np.zeros(nv, dtype=np.int32)
    v1 = np.zeros(nv, dtype=np.int32)
    v2 = np.zeros(nv, dtype=np.int32)
    bary = np.zeros((nv, 3), dtype=np.float64)
    tie_anchor_pt = Vector(p_tie_cm) if p_tie_cm is not None else Vector((0.0, ear_mid_cm[1] + 3.0, top_z_cm))
    loc_t, _, idx_t, _ = h_bvh.find_nearest(tie_anchor_pt)
    if idx_t is not None:
        tt0, tt1, tt2 = tris[idx_t]
        tb = _barycentric(loc_t, Vector(h_basis_cm[tt0]), Vector(h_basis_cm[tt1]), Vector(h_basis_cm[tt2]))
    else:
        tt0, tt1, tt2, tb = 0, 0, 0, (1.0, 0.0, 0.0)

    for i in range(nv):
        if i in tail_vset:
            v0[i], v1[i], v2[i], bary[i] = tt0, tt1, tt2, tb
            continue
        loc, _, idx, _ = h_bvh.find_nearest(Vector(g_basis[i]))
        if idx is None:
            bary[i] = (1.0, 0.0, 0.0)
            continue
        t0, t1, t2 = tris[idx]
        v0[i], v1[i], v2[i] = t0, t1, t2
        bary[i] = _barycentric(loc, Vector(h_basis_cm[t0]), Vector(h_basis_cm[t1]), Vector(h_basis_cm[t2]))

    b0, b1, b2 = bary[:, 0:1], bary[:, 1:2], bary[:, 2:3]
    baked = 0
    for kb_h in me_h.shape_keys.key_blocks:
        mname = kb_h.name
        if mname == "Basis" or not mname.startswith(("Body", "Face_", "BBPhys_", "SubId_", "Sculpt_")):
            continue
        buf = np.empty(nh * 3, dtype=np.float32)
        kb_h.data.foreach_get("co", buf)
        d_cm = (buf.reshape(nh, 3).astype(np.float64) - h_basis_loc) @ rot_h.T
        d_g = d_cm[v0] * b0 + d_cm[v1] * b1 + d_cm[v2] * b2
        if float(np.max(np.abs(d_g))) < 1e-4:
            continue
        sk = kbs.get(mname) or obj.shape_key_add(name=mname, from_mix=False)
        sk.relative_key = kbs["Basis"]
        sk.data.foreach_set("co", (g_basis + d_g).astype(np.float32).ravel())
        sk.value, sk.slider_min, sk.slider_max = 0.0, 0.0, 1.0
        baked += 1

    scalp_idx = kind_to_idx.get("scalp", -1)
    scalp_vset = {int(vi) for p in me.polygons if p.material_index == scalp_idx for vi in p.vertices} if scalp_idx >= 0 else set()
    uh_co = g_basis.copy()
    hat_z_lo = ear_mid_cm[2] + 5.5
    for i in range(nv):
        if i in scalp_vset or i in tail_vset or g_basis[i, 2] < hat_z_lo:
            continue
        w_z = float(np.clip((g_basis[i, 2] - hat_z_lo) / 4.5, 0.0, 1.0))
        w_z = w_z * w_z * (3.0 - 2.0 * w_z)
        loc, _, _, dist = h_bvh.find_nearest(Vector(g_basis[i]))
        if loc is not None and dist > 0.68:
            l_np = np.array([loc.x, loc.y, loc.z])
            uh_co[i] = g_basis[i] + (l_np + (g_basis[i] - l_np) * (0.68 / dist) - g_basis[i]) * (0.62 * w_z)

    sk_uh = kbs.get("Fit_UnderHat") or obj.shape_key_add(name="Fit_UnderHat", from_mix=False)
    sk_uh.relative_key = kbs["Basis"]
    sk_uh.data.foreach_set("co", uh_co.astype(np.float32).ravel())
    sk_uh.value, sk_uh.slider_min, sk_uh.slider_max = 0.0, 0.0, 1.0

    for kb in kbs:
        kb.value = 0.0
    me.update()
    return baked + 1


def optimize_lod1_scalp(
    lod1_obj: bpy.types.Object, lod1_meta: dict, exp_col, arm, head_obj, p_tie_cm, ear_mid_cm, top_z_cm
) -> None:
    """Decimate dense ScalpRoot submesh on Crowd LOD1 while preserving all shape keys."""
    scalp_idx = next((i for i, m in enumerate(lod1_obj.data.materials) if m and "scalp" in m.name.lower()), -1)
    if scalp_idx < 0:
        return
    sr_f_cnt = sum(1 for p in lod1_obj.data.polygons if p.material_index == scalp_idx)
    if sr_f_cnt <= 1800:
        return

    bm_sr = bmesh.new()
    bm_sr.from_mesh(lod1_obj.data)
    bmesh.ops.delete(bm_sr, geom=[f for f in bm_sr.faces if f.material_index != scalp_idx], context="FACES")
    bmesh.ops.delete(bm_sr, geom=[v for v in bm_sr.verts if not v.link_faces], context="VERTS")
    me_sr = bpy.data.meshes.new("_TmpLOD1Scalp")
    bm_sr.to_mesh(me_sr)
    bm_sr.free()

    o_sr = bpy.data.objects.new("_TmpLOD1Scalp", me_sr)
    exp_col.objects.link(o_sr)
    o_sr.parent, o_sr.parent_type = arm, "OBJECT"
    o_sr.matrix_parent_inverse = Matrix.Identity(4)
    o_sr.location = o_sr.rotation_euler = (0.0, 0.0, 0.0)
    o_sr.scale = (1.0, 1.0, 1.0)
    bpy.context.view_layer.update()

    mod_d = o_sr.modifiers.new("Dec", "DECIMATE")
    mod_d.ratio = max(0.08, 1000.0 / float(sr_f_cnt))
    bpy.ops.object.select_all(action="DESELECT")
    o_sr.select_set(True)
    bpy.context.view_layer.objects.active = o_sr
    bpy.ops.object.modifier_apply(modifier=mod_d.name)

    o_sr.vertex_groups.clear()
    o_sr.vertex_groups.new(name="head").add(list(range(len(o_sr.data.vertices))), 1.0, "REPLACE")
    bake_all_morphs_and_underhat(o_sr, head_obj, arm, set(), p_tie_cm, ear_mid_cm, top_z_cm, {"scalp": 0})

    bpy.ops.object.select_all(action="DESELECT")
    lod1_obj.select_set(True)
    bpy.context.view_layer.objects.active = lod1_obj
    bpy.ops.object.mode_set(mode="EDIT")
    bm_ed = bmesh.from_edit_mesh(lod1_obj.data)
    bmesh.ops.delete(bm_ed, geom=[f for f in bm_ed.faces if f.material_index == scalp_idx], context="FACES")
    bmesh.update_edit_mesh(lod1_obj.data)
    bpy.ops.object.mode_set(mode="OBJECT")

    o_sr.data.materials.clear()
    for m in lod1_obj.data.materials:
        o_sr.data.materials.append(m)
    for p in o_sr.data.polygons:
        p.material_index = scalp_idx

    bpy.ops.object.select_all(action="DESELECT")
    o_sr.select_set(True)
    lod1_obj.select_set(True)
    bpy.context.view_layer.objects.active = lod1_obj
    bpy.ops.object.join()
    for kb in lod1_obj.data.shape_keys.key_blocks:
        kb.value = 0.0
    lod1_meta["new_lod_tris"] = sum(max(1, len(p.vertices) - 2) for p in lod1_obj.data.polygons)
    lod1_meta["reduction_pct"] = round(100.0 * (1.0 - lod1_meta["new_lod_tris"] / max(1, lod1_meta["lod0_tris"])), 1)
