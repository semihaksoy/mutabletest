"""Ponytail medial spine detection, hair_tail_01..05 KawaiiPhysics bones & smooth skinning.
Exports: TAIL_BONE_NAMES, detect_tail_islands_and_spine, add_tail_bones_to_armature, skin_hair_mesh
"""
from __future__ import annotations

import bmesh
import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

TAIL_BONE_NAMES = [f"hair_tail_{i:02d}" for i in range(1, 6)]


def detect_tail_islands_and_spine(
    obj: bpy.types.Object, arm: bpy.types.Object, head_obj: bpy.types.Object, kind_to_idx: dict[str, int], mth_mod
):
    """Auto-detect hanging tail / ponytail vertices & medial spine in armature-local cm space."""
    me = obj.data
    n_v = len(me.vertices)
    v_cm = np.empty(n_v * 3, dtype=np.float32)
    me.vertices.foreach_get("co", v_cm)
    v_cm = v_cm.reshape(n_v, 3).astype(np.float64)

    hair_idx = kind_to_idx["hair"]
    acc_idx = kind_to_idx.get("acc", -1)

    hlm = mth_mod.get_head_landmarks(mth_mod.world_verts_np(head_obj))
    inv_arm = arm.matrix_world.inverted()
    ear_mid_cm = np.array(inv_arm @ Vector(hlm["ear_mid"]), dtype=np.float64)
    top_z_cm = float((inv_arm @ Vector(hlm["mx"])).z)

    acc_verts = set()
    if acc_idx >= 0:
        for p in me.polygons:
            if p.material_index == acc_idx:
                acc_verts.update(int(vi) for vi in p.vertices)
    p_tie_cm = v_cm[sorted(acc_verts)].mean(axis=0) if acc_verts else None

    hair_polys = [i for i, p in enumerate(me.polygons) if p.material_index == hair_idx]
    par = np.arange(n_v, dtype=np.int32)

    def _find(x: int) -> int:
        while par[x] != x:
            par[x] = par[par[x]]
            x = par[x]
        return x

    for pi in hair_polys:
        vs = me.polygons[pi].vertices
        r0 = _find(int(vs[0]))
        for vi in vs[1:]:
            ri = _find(int(vi))
            if ri != r0:
                par[ri] = r0

    isl_verts: dict[int, set[int]] = {}
    for pi in hair_polys:
        r = _find(int(me.polygons[pi].vertices[0]))
        isl_verts.setdefault(r, set()).update(int(vi) for vi in me.polygons[pi].vertices)

    bm_hb = bmesh.new()
    bm_hb.from_mesh(head_obj.data)
    bm_hb.transform(arm.matrix_world.inverted() @ head_obj.matrix_world)
    head_bvh_cm = BVHTree.FromBMesh(bm_hb, epsilon=1e-4)
    bm_hb.free()

    tail_vset: set[int] = set()
    tail_island_count = 0
    for vset in isl_verts.values():
        pts = v_cm[sorted(vset)]
        z_span = float(pts[:, 2].max() - pts[:, 2].min())
        if z_span < 14.0 or float(pts[:, 1].mean()) <= (ear_mid_cm[1] + 2.0) or float(pts[:, 2].min()) >= (ear_mid_cm[2] - 2.0):
            continue
        max_d_cm = max(
            (head_bvh_cm.find_nearest(Vector((float(p[0]), float(p[1]), float(p[2]))))[3] for p in pts[::2]),
            default=0.0,
        )
        if max_d_cm >= 3.8:
            tail_vset.update(vset)
            tail_island_count += 1

    if len(tail_vset) < 30:
        return set(), None, p_tie_cm, ear_mid_cm, top_z_cm

    t_pts = v_cm[sorted(tail_vset)]
    z_hi = float(t_pts[:, 2].max())
    z_lo = float(np.percentile(t_pts[:, 2], 4))
    z_start = (p_tie_cm[2] + 1.2) if p_tie_cm is not None else (z_hi - 3.5)
    z_start = min(z_hi - 1.5, max(z_start, z_lo + 12.0))

    n_bones = len(TAIL_BONE_NAMES)
    z_knots = np.linspace(z_start, z_lo, n_bones + 1)
    spine_cm = np.zeros((n_bones + 1, 3), dtype=np.float64)
    for k, zk in enumerate(z_knots):
        band = t_pts[np.abs(t_pts[:, 2] - zk) <= 2.4]
        if len(band) < 6:
            band = t_pts[np.argsort(np.abs(t_pts[:, 2] - zk))[:16]]
        med = np.median(band, axis=0)
        spine_cm[k] = (med[0] if abs(med[0]) > 1.2 else 0.0, med[1], zk)

    for _ in range(4):
        spine_cm[1:-1, 1] = 0.50 * spine_cm[1:-1, 1] + 0.25 * (spine_cm[:-2, 1] + spine_cm[2:, 1])

    print(f"[TailChain] Detected {tail_island_count} tail islands ({len(tail_vset)} verts), Z=[{z_start:.1f} -> {z_lo:.1f}] cm")
    return tail_vset, spine_cm, p_tie_cm, ear_mid_cm, top_z_cm


def add_tail_bones_to_armature(arm: bpy.types.Object, spine_cm: np.ndarray) -> list[str]:
    """Add shared hair_tail_01..05 KawaiiPhysics/AnimDynamics deform bones under head."""
    if bpy.context.mode != "OBJECT":
        bpy.ops.object.mode_set(mode="OBJECT")
    bpy.ops.object.select_all(action="DESELECT")
    arm.hide_viewport = False
    arm.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="EDIT")

    eb = arm.data.edit_bones
    head_eb = eb.get("head")
    if head_eb is None:
        bpy.ops.object.mode_set(mode="OBJECT")
        raise RuntimeError("Missing 'head' bone in armature!")

    for bn in TAIL_BONE_NAMES:
        old = eb.get(bn)
        if old is not None:
            eb.remove(old)

    parent_eb = head_eb
    created = []
    for i, bn in enumerate(TAIL_BONE_NAMES):
        b = eb.new(bn)
        b.head = Vector(spine_cm[i])
        b.tail = Vector(spine_cm[i + 1])
        b.roll = 0.0
        b.use_deform = True
        b.parent = parent_eb
        b.use_connect = i > 0
        parent_eb = b
        created.append(bn)

    bpy.ops.object.mode_set(mode="OBJECT")
    return created


def skin_hair_mesh(
    obj: bpy.types.Object, tail_vset: set[int], spine_cm: np.ndarray | None,
    p_tie_cm: np.ndarray | None, ear_mid_cm: np.ndarray
) -> None:
    """Apply smooth, normalized, max-4-influence skin weights for head, neck_01, and hair_tail_01..05."""
    me = obj.data
    n_v = len(me.vertices)
    v_cm = np.empty(n_v * 3, dtype=np.float32)
    me.vertices.foreach_get("co", v_cm)
    v_cm = v_cm.reshape(n_v, 3).astype(np.float64)

    obj.vertex_groups.clear()
    vg_head = obj.vertex_groups.new(name="head")
    vg_neck = obj.vertex_groups.new(name="neck_01")
    vg_tails = [obj.vertex_groups.new(name=bn) for bn in TAIL_BONE_NAMES] if spine_cm is not None else []

    if spine_cm is not None:
        z_top_bone = float(spine_cm[0, 2])
        z_bot_bone = float(spine_cm[-1, 2])
        y_tie = float(p_tie_cm[1]) if p_tie_cm is not None else float(spine_cm[0, 1] - 3.0)
        n_b = len(vg_tails)
        anchor_z = np.array(
            [z_top_bone + 2.5] + [0.5 * (spine_cm[i, 2] + spine_cm[i + 1, 2]) for i in range(n_b)],
            dtype=np.float64,
        )
        sigma = max(2.5, (z_top_bone - z_bot_bone) / n_b) * 0.72

    for vi in range(n_v):
        p = v_cm[vi]
        if spine_cm is not None and vi in tail_vset:
            if p[2] >= (z_top_bone + 1.8) or (p[2] >= z_top_bone - 0.5 and p[1] < y_tie + 2.5):
                vg_head.add([vi], 1.0, "REPLACE")
                continue
            raw_w = np.exp(-0.5 * ((p[2] - anchor_z) / sigma) ** 2)
            if p[2] <= anchor_z[-1]:
                raw_w[:] = 0.0
                raw_w[-1] = 1.0
            top_idx = np.argsort(raw_w)[::-1][:3]
            w_sel = raw_w[top_idx]
            w_sum = float(w_sel.sum())
            if w_sum <= 1e-8:
                vg_head.add([vi], 1.0, "REPLACE")
            else:
                w_sel /= w_sum
                for idx_a, wv in zip(top_idx, w_sel):
                    if wv < 0.005:
                        continue
                    (vg_head if idx_a == 0 else vg_tails[int(idx_a) - 1]).add([vi], float(wv), "REPLACE")
        else:
            if p[2] < (ear_mid_cm[2] - 3.5) and p[1] > (ear_mid_cm[1] + 2.0):
                t_n = float(np.clip(((ear_mid_cm[2] - 3.5) - p[2]) / 4.5, 0.0, 1.0))
                w_neck = 0.22 * (t_n * t_n * (3.0 - 2.0 * t_n))
                vg_head.add([vi], 1.0 - w_neck, "REPLACE")
                vg_neck.add([vi], w_neck, "REPLACE")
            else:
                vg_head.add([vi], 1.0, "REPLACE")

    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.vertex_group_limit_total(group_select_mode="ALL", limit=4)
    bpy.ops.object.vertex_group_normalize_all(group_select_mode="ALL", lock_active=False)
