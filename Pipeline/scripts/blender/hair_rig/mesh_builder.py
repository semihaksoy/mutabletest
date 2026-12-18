"""UE 5.9 HairCard mesh conversion, Marschner PDO vertex color baking & ScalpRoot/Acc UV setup.
Exports: classify_slots, build_ue59_rigged_mesh
"""
from __future__ import annotations

import math

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector


def _smoothstep(edge0: float, edge1: float, x: np.ndarray) -> np.ndarray:
    t = np.clip((x - edge0) / max(edge1 - edge0, 1e-6), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


import re


def classify_slots(me: bpy.types.Mesh) -> dict[int, str]:
    slot_kind: dict[int, str] = {}
    acc_tokens = {"acc", "tie", "ribbon", "pin", "guan", "wrap", "cord", "ring", "jade"}
    for i, m in enumerate(me.materials):
        nm = (m.name if m else "").lower()
        tokens = set(re.split(r"[^a-z0-9]+", nm))
        if "scalp" in tokens or "scalproot" in tokens:
            slot_kind[i] = "scalp"
        elif tokens & acc_tokens:
            slot_kind[i] = "acc"
        else:
            slot_kind[i] = "hair"
    return slot_kind


def _remap_materials(
    me: bpy.types.Mesh, hair_mat_name: str, scalp_mat_name: str, acc_mat_name: str
) -> dict[str, int]:
    slot_kind = classify_slots(me)
    old_mats = list(me.materials)

    def _get_or_clone(target_name: str, fallback_src):
        m = bpy.data.materials.get(target_name)
        if m is not None:
            return m
        if fallback_src is not None:
            mc = fallback_src.copy()
            mc.name = target_name
            return mc
        return bpy.data.materials.new(target_name)

    new_mats = []
    kind_to_new: dict[str, int] = {}
    if any(k == "scalp" for k in slot_kind.values()):
        src_m = next((old_mats[i] for i, k in slot_kind.items() if k == "scalp"), None)
        kind_to_new["scalp"] = len(new_mats)
        new_mats.append(_get_or_clone(scalp_mat_name, src_m))
    if any(k == "acc" for k in slot_kind.values()):
        src_m = next((old_mats[i] for i, k in slot_kind.items() if k == "acc"), None)
        kind_to_new["acc"] = len(new_mats)
        new_mats.append(_get_or_clone(acc_mat_name, src_m))
    src_h = next((old_mats[i] for i, k in slot_kind.items() if k == "hair"), None)
    kind_to_new["hair"] = len(new_mats)
    new_mats.append(_get_or_clone(hair_mat_name, src_h))

    old_p_mats = np.empty(len(me.polygons), dtype=np.int32)
    me.polygons.foreach_get("material_index", old_p_mats)
    new_p_mats = np.array([kind_to_new[slot_kind.get(int(mi), "hair")] for mi in old_p_mats], dtype=np.int32)
    me.materials.clear()
    for nm in new_mats:
        me.materials.append(nm)
    me.polygons.foreach_set("material_index", new_p_mats)
    return kind_to_new


def _compute_scalp_boundary_rings(me: bpy.types.Mesh, scalp_idx: int) -> dict[int, int]:
    if scalp_idx < 0:
        return {}
    bm_sr = bmesh.new()
    bm_sr.from_mesh(me)
    id_lay = bm_sr.verts.layers.int.new("orig_vi")
    for v in bm_sr.verts:
        v[id_lay] = v.index
    del_f = [f for f in bm_sr.faces if f.material_index != scalp_idx]
    if del_f:
        bmesh.ops.delete(bm_sr, geom=del_f, context="FACES")
    loose = [v for v in bm_sr.verts if not v.link_faces]
    if loose:
        bmesh.ops.delete(bm_sr, geom=loose, context="VERTS")
    ring = {v.index: (0 if v.is_boundary else 99) for v in bm_sr.verts}
    for r in range(8):
        for v in bm_sr.verts:
            if ring[v.index] == r:
                for e in v.link_edges:
                    ov = e.other_vert(v)
                    if ring[ov.index] > r + 1:
                        ring[ov.index] = r + 1
    out = {int(v[id_lay]): ring[v.index] for v in bm_sr.verts}
    bm_sr.free()
    return out


def _repair_collapsed_acc_uvs(
    me: bpy.types.Mesh, acc_idx: int, v_loc: np.ndarray, loop_vids: np.ndarray, uv_arr: np.ndarray
) -> None:
    if acc_idx < 0:
        return
    acc_loops = [li for p in me.polygons if p.material_index == acc_idx for li in p.loop_indices]
    if not acc_loops:
        return
    if float(uv_arr[acc_loops, 0].max() - uv_arr[acc_loops, 0].min()) >= 1e-3 and float(
        uv_arr[acc_loops, 1].max() - uv_arr[acc_loops, 1].min()
    ) >= 1e-3:
        return
    acc_vids = sorted({int(loop_vids[li]) for li in acc_loops})
    pts_a = v_loc[acc_vids]
    ctr_a = pts_a.mean(axis=0)
    rel_a = pts_a - ctr_a
    _, eigvecs = np.linalg.eigh((rel_a.T @ rel_a) / max(1, len(rel_a)))
    ax_z, ax_x = eigvecs[:, 0], eigvecs[:, 2]
    ax_y = np.cross(ax_z, ax_x)
    ax_y /= max(1e-6, float(np.linalg.norm(ax_y)))
    r_maj = max(0.25, float(np.median(np.sqrt((rel_a @ ax_x) ** 2 + (rel_a @ ax_y) ** 2))))
    for p in me.polygons:
        if p.material_index != acc_idx:
            continue
        lis = list(p.loop_indices)
        us_p, vs_p = [], []
        for li in lis:
            d = v_loc[int(loop_vids[li])] - ctr_a
            x0, y0, z0 = float(np.dot(d, ax_x)), float(np.dot(d, ax_y)), float(np.dot(d, ax_z))
            us_p.append((math.atan2(y0, x0) + math.pi) / (2.0 * math.pi))
            vs_p.append((math.atan2(z0, math.sqrt(x0 * x0 + y0 * y0) - r_maj) + math.pi) / (2.0 * math.pi))
        if max(us_p) - min(us_p) > 0.5:
            us_p = [u + 1.0 if u < 0.5 else u for u in us_p]
            if min(us_p) > 0.5:
                us_p = [u - 0.5 for u in us_p]
        if max(vs_p) - min(vs_p) > 0.5:
            vs_p = [v + 1.0 if v < 0.5 else v for v in vs_p]
            if min(vs_p) > 0.5:
                vs_p = [v - 0.5 for v in vs_p]
        for li, uu, vv in zip(lis, us_p, vs_p):
            uv_arr[li, 0] = float(np.clip(0.02 + 0.96 * (uu % 1.0001), 0.01, 0.99))
            uv_arr[li, 1] = float(np.clip(0.02 + 0.96 * (vv % 1.0001), 0.01, 0.99))


def _update_blender_preview_material(h_mat) -> None:
    if not (h_mat and h_mat.use_nodes):
        return
    nt = h_mat.node_tree
    img_node = next((n for n in nt.nodes if n.type == "TEX_IMAGE" and n.image), None)
    if img_node is None:
        return
    atlas_img = img_node.image
    nt.nodes.clear()
    out_n = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs["BSDF"], out_n.inputs["Surface"])
    tex_n = nt.nodes.new("ShaderNodeTexImage")
    tex_n.image = atlas_img
    sep_t = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(tex_n.outputs["Color"], sep_t.inputs["Color"])
    vc_n = nt.nodes.new("ShaderNodeVertexColor")
    vc_n.layer_name = "Col"
    sep_vc = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(vc_n.outputs["Color"], sep_vc.inputs["Color"])
    pow_a = nt.nodes.new("ShaderNodeMath")
    pow_a.operation = "POWER"
    pow_a.inputs[1].default_value = 0.44
    nt.links.new(sep_t.outputs["Red"], pow_a.inputs[0])
    mul_a = nt.nodes.new("ShaderNodeMath")
    mul_a.operation = "MULTIPLY"
    nt.links.new(pow_a.outputs["Value"], mul_a.inputs[0])
    nt.links.new(sep_vc.outputs["Red"], mul_a.inputs[1])
    nt.links.new(mul_a.outputs["Value"], bsdf.inputs["Alpha"])
    mix_c = nt.nodes.new("ShaderNodeMix")
    mix_c.data_type = "RGBA"
    mix_c.inputs["A"].default_value = (0.004, 0.004, 0.006, 1.0)
    mix_c.inputs["B"].default_value = (0.014, 0.016, 0.020, 1.0)
    nt.links.new(sep_vc.outputs["Blue"], mix_c.inputs["Factor"])
    nt.links.new(mix_c.outputs["Result"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.68
    if "Specular IOR Level" in bsdf.inputs:
        bsdf.inputs["Specular IOR Level"].default_value = 0.12
    if hasattr(h_mat, "blend_method"):
        h_mat.blend_method = "HASHED"
    if hasattr(h_mat, "surface_render_method"):
        h_mat.surface_render_method = "DITHERED"
    h_mat.use_backface_culling = False


def build_ue59_rigged_mesh(
    src_obj: bpy.types.Object, arm: bpy.types.Object, head_obj: bpy.types.Object,
    out_name: str, hair_mat_name: str, scalp_mat_name: str, acc_mat_name: str, mth_mod
):
    """Clone src_obj into armature cm space, baking UE 5.9 Marschner PDO & ScalpRoot contracts."""
    me_src = src_obj.data
    n_l = len(me_src.loops)
    xform = arm.matrix_world.inverted() @ src_obj.matrix_world
    rot3 = xform.to_3x3().normalized()

    me = me_src.copy()
    me.name = out_name
    me.transform(xform)

    src_nrms = np.empty(n_l * 3, dtype=np.float32)
    me_src.loops.foreach_get("normal", src_nrms)
    new_nrms = src_nrms.reshape(n_l, 3).astype(np.float64) @ np.array(rot3, dtype=np.float64).T
    new_nrms /= np.maximum(1e-8, np.linalg.norm(new_nrms, axis=1, keepdims=True))

    bm_clean = bmesh.new()
    bm_clean.from_mesh(me)
    loose_vs = [v for v in bm_clean.verts if not v.link_faces]
    if loose_vs:
        bmesh.ops.delete(bm_clean, geom=loose_vs, context="VERTS")
        bm_clean.to_mesh(me)
        me.update()
    bm_clean.free()

    n_v, n_l = len(me.vertices), len(me.loops)
    kind_to_new = _remap_materials(me, hair_mat_name, scalp_mat_name, acc_mat_name)
    scalp_idx, acc_idx, hair_idx = kind_to_new.get("scalp", -1), kind_to_new.get("acc", -1), kind_to_new["hair"]

    uv_layer = me.uv_layers[0] if me.uv_layers else me.uv_layers.new(name="UVMap")
    uv_arr = np.empty(n_l * 2, dtype=np.float32)
    uv_layer.data.foreach_get("uv", uv_arr)
    uv_arr = uv_arr.reshape(n_l, 2)

    ca = me.color_attributes[0] if me.color_attributes else me.color_attributes.new(name="Col", type="BYTE_COLOR", domain="CORNER")
    col_arr = np.empty(n_l * 4, dtype=np.float32)
    ca.data.foreach_get("color", col_arr)
    col_arr = col_arr.reshape(n_l, 4)

    v_loc = np.empty(n_v * 3, dtype=np.float32)
    me.vertices.foreach_get("co", v_loc)
    v_loc = v_loc.reshape(n_v, 3).astype(np.float64)

    hlm = mth_mod.get_head_landmarks(mth_mod.world_verts_np(head_obj))
    hctr_w = hlm.get("head_ctr", hlm["ear_mid"])
    hctr_cm = np.array(arm.matrix_world.inverted() @ Vector(hctr_w), dtype=np.float64)
    scalp_ring_v = _compute_scalp_boundary_rings(me, scalp_idx)

    loop_vids = np.empty(n_l, dtype=np.int32)
    me.loops.foreach_get("vertex_index", loop_vids)

    # Detect whether Col.R is already pre-baked alpha (min >= 0.35) vs raw root->tip t ramp (0..1)
    hair_r_vals = col_arr[[li for p in me.polygons if p.material_index == hair_idx for li in p.loop_indices], 0]
    r_is_alpha = bool(len(hair_r_vals) > 0 and float(np.percentile(hair_r_vals, 2)) >= 0.35)

    for p in me.polygons:
        mi, lis = p.material_index, list(p.loop_indices)
        if mi == hair_idx:
            r_raw = col_arr[lis, 0].astype(np.float64)
            if r_is_alpha:
                env = np.clip(r_raw, 0.25, 1.0)
            else:
                env = np.clip((0.20 + 0.80 * _smoothstep(0.00, 0.055, r_raw)) * (1.0 - 0.75 * _smoothstep(0.965, 1.00, r_raw)), 0.20, 1.0)
            col_arr[lis, 0] = env.astype(np.float32)
            col_arr[lis, 1] = np.clip(col_arr[lis, 1], 0.15, 1.0).astype(np.float32) if r_is_alpha else 0.50
            col_arr[lis, 2] = np.clip(col_arr[lis, 2], 0.22, 0.96).astype(np.float32)
            col_arr[lis, 3] = 1.00
        elif mi == scalp_idx:
            for li in lis:
                vi = int(loop_vids[li])
                rd = scalp_ring_v.get(vi, 6)
                t_a = min(1.0, rd / 3.5)
                t_a = t_a * t_a * (3.0 - 2.0 * t_a)
                rel = v_loc[vi] - hctr_cm
                uv_arr[li, 0] = float(0.005 + 0.990 * ((math.atan2(rel[1], rel[0]) + math.pi) / (2.0 * math.pi)))
                uv_arr[li, 1] = float(0.05 + 0.83 * min(1.0, rd / 4.0))
                col_arr[li, :] = (float(t_a), 0.50, 0.35, 1.00)
        elif mi == acc_idx:
            col_arr[lis, :] = (1.00, 1.00, 1.00, 1.00)

    _repair_collapsed_acc_uvs(me, acc_idx, v_loc, loop_vids, uv_arr)
    uv_layer.data.foreach_set("uv", uv_arr.ravel())
    ca.data.foreach_set("color", col_arr.ravel())

    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    me.update()
    try:
        me.normals_split_custom_set(new_nrms.tolist())
    except Exception as exc:
        print(f"[WARN] Custom split normals set warning: {exc}")

    _update_blender_preview_material(me.materials[hair_idx])
    obj = bpy.data.objects.new(out_name, me)
    obj.parent = arm
    obj.parent_type = "OBJECT"
    obj.matrix_parent_inverse = Matrix.Identity(4)
    obj.location = (0.0, 0.0, 0.0)
    obj.rotation_euler = (0.0, 0.0, 0.0)
    obj.scale = (1.0, 1.0, 1.0)
    mod = obj.modifiers.new(name="Armature", type="ARMATURE")
    mod.object = arm
    return obj, kind_to_new
