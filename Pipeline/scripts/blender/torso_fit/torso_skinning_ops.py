"""Opt-in Stage-B sleeved Torso body-parity skinning with C1 ribcage batwing taper, upperarm-safe clavicle bridge, and Chaos Cloth skirt locking.
Exports: skin_torso_body_parity
"""
from __future__ import annotations

import math

import bpy
from mathutils import Matrix, Vector, kdtree
import numpy as np

from .sleeve_armpit_ops import _world_verts, bone_head_world, smoothstep

UPPER_BODY_BONES = frozenset({
    "pelvis", "spine_01", "spine_02", "spine_03", "spine_04", "spine_05", "neck_01", "neck_02",
    "clavicle_l", "upperarm_l", "upperarm_twist_01_l", "upperarm_twist_02_l",
    "lowerarm_l", "lowerarm_twist_01_l", "lowerarm_twist_02_l", "hand_l",
    "clavicle_r", "upperarm_r", "upperarm_twist_01_r", "upperarm_twist_02_r",
    "lowerarm_r", "lowerarm_twist_01_r", "lowerarm_twist_02_r", "hand_r",
})


def skin_torso_body_parity(
    ob: bpy.types.Object,
    arm: bpy.types.Object,
    body: bpy.types.Object,
    clavicle_bridge_frac: float = 0.40,
    cloth_material_index: int = 1,
    armpit_smooth_iters: int = 28,
    consolidate_rear_shoulder_slots: bool = False,
    lock_cloth_seam_pelvis: bool = False,
) -> dict[str, int]:
    """Pure KDTree bare-body weight parity (incl. hand_l/r & neck_01/02) + C1 ribcage batwing taper + upperarm-safe clavicle bridge + 100% pelvis Chaos Cloth.

    Opt-in flags (default=False, agent-supervised only):
      - consolidate_rear_shoulder_slots: fold spine_03 -> spine_04 in the rear-shoulder ring (keeps spine_05 intact)
        to prevent 6-bone UE5 top-4 truncation cliffs on high-scye armpits.
      - lock_cloth_seam_pelvis: lock ALL vertices touching cloth_material_index (including the shared waist seam)
        to pelvis=1.0 to eliminate >5% Chaos Cloth waist-seam taffy stretch while keeping Cloth_Skirt on pure cloth only.
    """
    from murim_auto_tailor.mcp_fitting import lock_vertices_to_bones
    from murim_auto_tailor.mcp_weights_qa import _smooth_vgroup_matrix

    allowed = set(UPPER_BODY_BONES) & set(arm.data.bones.keys())
    ua = bone_head_world(arm, "upperarm_l")
    pel = bone_head_world(arm, "pelvis")
    ua_x, ua_z, pel_z = abs(float(ua[0])), float(ua[2]), float(pel[2])

    mw_b = body.matrix_world
    b_vg_names = {vg.index: vg.name for vg in body.vertex_groups}
    b_pts_list: list[Vector] = []
    b_w_list: list[dict[str, float]] = []
    rib_pts: list[Vector] = []
    arm_pts: list[Vector] = []

    for v in body.data.vertices:
        wmap: dict[str, float] = {}
        tot = 0.0
        for g in v.groups:
            bn = b_vg_names.get(g.group)
            if bn in allowed and g.weight > 1e-4:
                wmap[bn] = g.weight
                tot += g.weight
        if tot < 0.20:
            continue
        wmap = {k: val / tot for k, val in wmap.items()}
        p = mw_b @ v.co
        b_pts_list.append(p)
        b_w_list.append(wmap)
        spw = sum(val for bn, val in wmap.items() if bn.startswith(("spine", "pelvis")))
        uaw = sum(val for bn, val in wmap.items() if ("upperarm" in bn or "lowerarm" in bn))
        if spw > 0.60 and p.z > pel_z + 0.04:
            rib_pts.append(p)
        if uaw > 0.60:
            arm_pts.append(p)

    def _build_kd(pts: list[Vector]) -> kdtree.KDTree:
        kd = kdtree.KDTree(len(pts))
        for i, pt in enumerate(pts):
            kd.insert(pt, i)
        kd.balance()
        return kd

    kd_d = _build_kd(b_pts_list)
    kd_rib = _build_kd(rib_pts)
    kd_arm = _build_kd(arm_pts)

    ob.vertex_groups.clear()
    V = _world_verts(ob)
    cloth_v: set[int] = set()
    soft_v: set[int] = set()
    for poly in ob.data.polygons:
        if cloth_material_index >= 0 and poly.material_index == cloth_material_index:
            cloth_v.update(poly.vertices)
        else:
            soft_v.update(poly.vertices)

    vgs = {bn: ob.vertex_groups.new(name=bn) for bn in sorted(allowed)}
    inv_2s2 = 0.5 / (0.012 * 0.012)

    for vi in range(len(V)):
        p = Vector(V[vi])
        nbrs = kd_d.find_n(p, 12)
        if not nbrs:
            continue
        d_min = float(nbrs[0][2])
        d_cap = d_min + 0.016
        acc: dict[str, float] = {}
        for _co, bi, dist in nbrs:
            if dist > d_cap:
                continue
            dd = max(0.0, float(dist) - d_min)
            kw = math.exp(-(dd * dd) * inv_2s2)
            if kw >= 1e-5:
                for bn, bw in b_w_list[bi].items():
                    acc[bn] = acc.get(bn, 0.0) + kw * bw
        if not acc:
            acc = dict(b_w_list[nbrs[0][1]])

        if p.x > 0.025:
            acc = {k: val for k, val in acc.items() if not k.endswith("_r")}
        elif p.x < -0.025:
            acc = {k: val for k, val in acc.items() if not k.endswith("_l")}

        # Smooth C1 ribcage batwing taper below armpit (zero binary cliff)
        if pel_z + 0.06 <= p.z <= ua_z - 0.088 and ua_x - 0.086 <= abs(p.x) <= ua_x + 0.049:
            d_rib = kd_rib.find(p)[2]
            d_arm_skin = kd_arm.find(p)[2]
            rib_taper = float(smoothstep(0.048, 0.062, d_arm_skin) * smoothstep(0.005, 0.018, d_arm_skin - d_rib))
            if rib_taper > 0.01:
                for k in list(acc.keys()):
                    if "upperarm" in k or "lowerarm" in k:
                        acc[k] *= (1.0 - rib_taper)
                acc = {k: val for k, val in acc.items() if val > 1e-5} or {"spine_04": 0.5, "spine_05": 0.5}

        s0 = sum(acc.values()) or 1.0
        acc = {k: val / s0 for k, val in acc.items()}

        # Upperarm-safe clavicle gusset bridge (strictly gated by upperarm < 0.76 -> zero bicep/Run/SitBench pokes!)
        ua_w_cur = sum(val for bn, val in acc.items() if "upperarm" in bn)
        if clavicle_bridge_frac > 0.0 and ua_z - 0.178 <= p.z <= ua_z - 0.028 and ua_x - 0.026 <= abs(p.x) <= ua_x + 0.038 and ua_w_cur < 0.76:
            side = "l" if p.x > 0 else "r"
            w_cb = float(
                smoothstep(ua_x - 0.026, ua_x - 0.002, abs(p.x))
                * (1.0 - smoothstep(ua_x + 0.016, ua_x + 0.038, abs(p.x)))
                * smoothstep(ua_z - 0.178, ua_z - 0.138, p.z)
                * (1.0 - smoothstep(ua_z - 0.068, ua_z - 0.028, p.z))
                * (1.0 - smoothstep(0.36, 0.76, ua_w_cur))
            )
            if w_cb > 0.01:
                frac = clavicle_bridge_frac * w_cb
                cb_name = f"clavicle_{side}"
                for k in list(acc.keys()):
                    acc[k] *= (1.0 - frac)
                acc[cb_name] = acc.get(cb_name, 0.0) + frac

        if consolidate_rear_shoulder_slots and acc.get("spine_03", 0.0) > 1e-5 and "spine_04" in allowed:
            wy_ok = float(smoothstep(-0.025, 0.015, p.y))
            w_s3 = float(
                smoothstep(0.140, 0.172, abs(p.x))
                * (1.0 - smoothstep(0.213, 0.245, abs(p.x)))
                * smoothstep(1.225, 1.260, p.z)
                * (1.0 - smoothstep(1.415, 1.450, p.z))
            ) * wy_ok
            if w_s3 > 0.01:
                dv = acc["spine_03"] * w_s3
                acc["spine_03"] -= dv
                acc["spine_04"] = acc.get("spine_04", 0.0) + dv

        items = sorted(acc.items(), key=lambda kv: -kv[1])[:4]
        s_val = sum(val for _, val in items) or 1.0
        items = [(k, val / s_val) for k, val in items if (val / s_val) >= 0.005] or [("spine_04", 1.0)]
        s2 = sum(val for _, val in items)
        for k, val in items:
            vgs[k].add([vi], val / s2, "REPLACE")

    armpit_mask = np.zeros(len(V), dtype=bool)
    for vi in (soft_v - cloth_v):
        p = Vector(V[vi])
        if ua_z - 0.208 <= p.z <= ua_z - 0.038 and ua_x - 0.034 <= abs(p.x) <= ua_x + 0.072:
            d_rib = kd_rib.find(p)[2]
            d_arm_skin = kd_arm.find(p)[2]
            if not (d_arm_skin >= 0.055 and d_rib < d_arm_skin - 0.010):
                armpit_mask[vi] = True
    if armpit_smooth_iters > 0 and armpit_mask.any():
        _smooth_vgroup_matrix(ob, arm, armpit_mask, iters=armpit_smooth_iters, alpha=0.43, max_influences=4)

    elbow_mask = (V[:, 2] >= ua_z - 0.348) & (V[:, 2] <= ua_z - 0.068) & (np.abs(V[:, 0]) >= ua_x + 0.104) & (np.abs(V[:, 0]) <= ua_x + 0.234)
    for vi in cloth_v:
        elbow_mask[vi] = False
    if elbow_mask.any():
        _smooth_vgroup_matrix(ob, arm, elbow_mask, iters=5, alpha=0.32, max_influences=4)

    pure_cloth = sorted(cloth_v - soft_v)
    all_cloth = sorted(cloth_v)
    if lock_cloth_seam_pelvis and all_cloth:
        lock_vertices_to_bones(ob, all_cloth, {"pelvis": 1.0})
    elif pure_cloth:
        lock_vertices_to_bones(ob, [vi for vi in pure_cloth if V[vi, 2] < pel_z + 0.015], {"pelvis": 1.0})
        waist_seam = (V[:, 2] >= pel_z + 0.005) & (V[:, 2] <= pel_z + 0.065) & (np.abs(V[:, 0]) < ua_x + 0.154)
        _smooth_vgroup_matrix(ob, arm, waist_seam, iters=4, alpha=0.35, max_influences=4)
        lock_vertices_to_bones(ob, [vi for vi in pure_cloth if V[vi, 2] < pel_z], {"pelvis": 1.0})

    vg_by_idx = {vg.index: vg for vg in ob.vertex_groups}
    for v in ob.data.vertices:
        ws = sorted(((vg_by_idx[g.group], g.weight) for g in v.groups if g.weight > 0.0), key=lambda kv: -kv[1])
        keep = [(vg, w) for vg, w in ws[:4] if w >= 0.005] or [(vgs["spine_04"], 1.0)]
        keep_ids = {vg.index for vg, _ in keep}
        for vg, _ in ws:
            if vg.index not in keep_ids:
                vg.remove([v.index])
        s = sum(w for _, w in keep)
        for vg, w in keep:
            vg.add([v.index], w / s, "REPLACE")

    if pure_cloth:
        ob.vertex_groups.new(name="Cloth_Skirt").add(pure_cloth, 1.0, "REPLACE")

    inv_arm = 1.0 / max(abs(arm.scale.x), 1e-6)
    ob.parent = arm
    ob.matrix_parent_inverse = Matrix.Identity(4)
    ob.location = (0.0, 0.0, 0.0)
    ob.rotation_euler = (0.0, 0.0, 0.0)
    ob.scale = (inv_arm, inv_arm, inv_arm)
    arm_mod = next((m for m in ob.modifiers if m.type == "ARMATURE"), None) or ob.modifiers.new("Armature", "ARMATURE")
    arm_mod.object = arm
    arm_mod.use_deform_preserve_volume = False
    bpy.context.view_layer.update()
    return {
        "cloth_pelvis_verts": len(all_cloth) if lock_cloth_seam_pelvis else len(pure_cloth),
        "armpit_smoothed": int(armpit_mask.sum()),
    }
