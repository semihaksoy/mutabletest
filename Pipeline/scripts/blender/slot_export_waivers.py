"""Scoped evidence-backed visual waivers and UE 5.9 UnderLegs/UnderTorso ClipVolume masking for pre-export Stage-B QA.
Exports: WAIVABLE_RULES, load_visual_waivers, apply_scoped_visual_waivers, apply_legs_hidden_zone_mask, apply_torso_hidden_zone_mask
"""
from __future__ import annotations

import json
import math
from pathlib import Path
from typing import Any

# ONLY design-ambiguous rules are eligible for evidence-backed visual waivers.
# Technical hard-fails (N-gon, SI, razor-fold, oversized limb polys, Fresnel, craters, UV, RIG,
# Chaos Cloth, weight bleed, stretch) are NEVER waivable and will always be rejected.
WAIVABLE_RULES: dict[str, tuple[str, ...]] = {
    "L11_SKIRT_SLIT": ("STANDARDS: L11 Open boundary U/C-notches detected",),
    "L6B_SHOULDER_CAP_OVERHANG": (
        "STANDARDS: L6B Sleeve/limb pinched crease edges",
        "STANDARDS: L6B Inward-folded limb sleeve faces",
    ),
}


def load_visual_waivers(outfit_dir: Path) -> list[dict[str, Any]]:
    """Read optional `RawAssets/03_Outfits/<Set>/qa/visual_waivers.json` (returns [] if absent)."""
    wf = outfit_dir / "qa" / "visual_waivers.json"
    if not wf.is_file():
        return []
    try:
        data = json.loads(wf.read_text(encoding="utf-8"))
    except Exception:
        return []
    if isinstance(data, dict):
        items = data.get("waivers") or []
    elif isinstance(data, list):
        items = data
    else:
        return []
    return [w for w in items if isinstance(w, dict)]


def _verify_spatial_guard(rule: str, slot: str, ob: Any, arm: Any) -> tuple[bool, str]:
    """Enforce geometric scope guards so a design waiver can NEVER hide a real mid-sleeve or bowtie defect."""
    if ob is None:
        return True, "no_live_mesh"
    if rule == "L11_SKIRT_SLIT":
        from murim_auto_tailor.qa_surface_defects import detect_boundary_notches

        bn = detect_boundary_notches(ob)
        if int(bn.get("bowtie_count") or 0) > 0 or int(bn.get("u_notch_count") or 0) > 0:
            return False, f"non-slit defect present (bowtie={bn.get('bowtie_count')}, u_notch={bn.get('u_notch_count')})"
        return True, f"slit_only(count={bn.get('slit_count')})"

    if rule == "L6B_SHOULDER_CAP_OVERHANG":
        if slot not in ("Torso", "Robe"):
            return False, f"L6B_SHOULDER_CAP_OVERHANG is valid only on Torso/Robe (got {slot})"
        import bmesh
        from murim_auto_tailor.ops_cuff_cloth import resolve_bone_axis_world

        # Full un-truncated bmesh scan proving ZERO mid-sleeve/elbow defects exist outside shoulder cap (|X|>=30cm)
        bm = bmesh.new()
        bm.from_mesh(ob.data)
        bm.transform(ob.matrix_world)
        bm.verts.ensure_lookup_table()
        bm.edges.ensure_lookup_table()
        bm.faces.ensure_lookup_table()
        bm.normal_update()
        try:
            # Exclude 4-ring open wrist-cuff boundary matching qa_bake_and_fold.py
            bnd_pts = [v.co.copy() for v in bm.verts if v.is_boundary]
            rim = {v.index for v in bm.verts if v.is_boundary}
            cur = set(rim)
            for ring_i in range(4):
                nxt = set()
                for vi in cur:
                    for le in bm.verts[vi].link_edges:
                        ov = le.other_vert(bm.verts[vi])
                        if ov.index in rim:
                            continue
                        if ring_i < 3 or (bnd_pts and min((ov.co - bp).length for bp in bnd_pts) <= 0.038):
                            nxt.add(ov.index)
                rim.update(nxt)
                cur = nxt

            arm_axes: dict[str, Any] = {}
            if arm is not None and arm.type == "ARMATURE":
                for side in ("l", "r"):
                    try:
                        p_ua = arm.matrix_world @ arm.pose.bones[f"upperarm_{side}"].head
                        p_la, d_la, fa_len = resolve_bone_axis_world(arm, f"lowerarm_{side}", f"hand_{side}")
                        arm_axes[side] = (p_ua, (p_la - p_ua).normalized(), p_la, d_la, fa_len)
                    except Exception:
                        pass

            mid_pinch = 0
            for e in bm.edges:
                if len(e.link_faces) != 2 or e.verts[0].index in rim or e.verts[1].index in rim:
                    continue
                mid = (e.verts[0].co + e.verts[1].co) * 0.5
                if abs(mid.x) < 0.30 or mid.z <= 0.95:
                    continue
                f0, f1 = e.link_faces[0], e.link_faces[1]
                if f0.normal.length > 1e-6 and f1.normal.length > 1e-6:
                    if math.degrees(f0.normal.angle(f1.normal, 0.0)) >= 70.0:
                        mid_pinch += 1

            mid_inward = 0
            for f in bm.faces:
                if any(v.index in rim for v in f.verts) or f.calc_area() * 1e6 < 12.0:
                    continue
                c = f.calc_center_median()
                if abs(c.x) < 0.30 or c.z <= 0.95:
                    continue
                side = "l" if c.x > 0.0 else "r"
                if side not in arm_axes:
                    continue
                p_ua, d_ua, p_la, d_la, _ = arm_axes[side]
                t_la = (c - p_la).dot(d_la)
                proj = (p_la + d_la * t_la) if t_la >= 0.0 else (p_ua + d_ua * (c - p_ua).dot(d_ua))
                rad = c - proj
                if rad.length >= 0.015 and float(f.normal.dot(rad.normalized())) < -0.04:
                    mid_inward += 1

            if mid_pinch > 0 or mid_inward > 0:
                return False, f"mid-sleeve defect outside shoulder cap (pinch={mid_pinch}, inward={mid_inward})"
            return True, "shoulder_cap_only(|X|<30cm)"
        finally:
            bm.free()

    return False, f"unrecognized rule: {rule}"


def apply_scoped_visual_waivers(
    blocking: list[str],
    slot: str,
    outfit_dir: Path | None,
    ob: Any = None,
    arm: Any = None,
) -> tuple[list[str], list[dict[str, Any]], list[dict[str, Any]]]:
    """Validate and apply scoped, evidence-backed visual waivers from `<outfit_dir>/qa/visual_waivers.json`."""
    if not blocking or outfit_dir is None:
        return list(blocking), [], []

    waivers = load_visual_waivers(outfit_dir)
    if not waivers:
        return list(blocking), [], []

    valid_by_rule: dict[str, dict[str, Any]] = {}
    rejected: list[dict[str, Any]] = []
    for w in waivers:
        w_slot = str(w.get("slot") or "")
        if w_slot != slot:
            continue
        rule = str(w.get("rule") or "")
        if rule not in WAIVABLE_RULES:
            rejected.append({"rule": rule, "slot": w_slot, "error": "Rule is non-waivable hard-fail"})
            continue
        reason = str(w.get("reason") or "").strip()
        approved_by = str(w.get("approved_by") or "").strip()
        ev_rel = str(w.get("evidence_image") or "").strip()
        if not reason or not approved_by or not ev_rel:
            rejected.append({"rule": rule, "slot": w_slot, "error": "Missing reason, approved_by, or evidence_image"})
            continue
        ev_path = (outfit_dir / ev_rel).resolve()
        if not ev_path.is_file() or ev_path.stat().st_size < 1024:
            rejected.append({"rule": rule, "slot": w_slot, "error": f"Evidence PNG missing/empty: {ev_rel}"})
            continue
        ok_guard, guard_msg = _verify_spatial_guard(rule, slot, ob, arm)
        if not ok_guard:
            rejected.append({"rule": rule, "slot": w_slot, "error": f"Spatial guard rejected waiver: {guard_msg}"})
            continue
        valid_by_rule[rule] = {
            "rule": rule,
            "slot": w_slot,
            "reason": reason,
            "evidence_image": ev_rel,
            "approved_by": approved_by,
            "date": str(w.get("date") or ""),
            "guard": guard_msg,
        }

    remaining: list[str] = []
    applied: list[dict[str, Any]] = []
    for br in blocking:
        matched_rule = None
        for rule, prefixes in WAIVABLE_RULES.items():
            if rule in valid_by_rule and any(br.startswith(p) for p in prefixes):
                matched_rule = rule
                break
        if matched_rule is not None:
            entry = dict(valid_by_rule[matched_rule])
            entry["waived_reason"] = br
            applied.append(entry)
        else:
            remaining.append(br)
    return remaining, applied, rejected


def apply_legs_hidden_zone_mask(body: Any, ob: Any, rim_margin_m: float = 0.04) -> list[float] | None:
    """In-memory-only Legs rig-QA mask matching UE 5.9 SM_ClipVol_*_UnderLegs_* (keeps >=4 cm waist/ankle rims & arms bare)."""
    if not ob.data.vertices:
        return None
    zs = [(ob.matrix_world @ v.co).z for v in ob.data.vertices]
    z_lo, z_hi = min(zs) + rim_margin_m, max(zs) - rim_margin_m
    if z_hi - z_lo <= 0.10:
        return None
    vg_name = "QA_PreExport_Legs_Hidden"
    vg = body.vertex_groups.get(vg_name) or body.vertex_groups.new(name=vg_name)
    mw_b = body.matrix_world
    vidxs = [v.index for v in body.data.vertices if z_lo <= (mw_b @ v.co).z <= z_hi and abs((mw_b @ v.co).x) <= 0.24]
    if not vidxs:
        return None
    vg.add(vidxs, 1.0, "REPLACE")
    m = body.modifiers.new(vg_name, "MASK")
    m.vertex_group, m.invert_vertex_group, m.show_viewport, m.show_render = vg_name, True, True, True
    return [round(z_lo * 100.0, 2), round(z_hi * 100.0, 2)]


def apply_torso_hidden_zone_mask(
    body: Any,
    ob: Any,
    outfit_dir: Path | None,
    gender: str,
) -> dict[str, Any] | None:
    """In-memory-only Torso rig-QA mask matching UE 5.9 SM_ClipVol_*_UnderTorso_* (keeps neck/wrists/hips bare)."""
    import bmesh
    import bpy
    from mathutils import Vector, bvhtree

    clipped_vidxs: list[int] = []
    source_tag = "none"
    cv_fbx: Path | None = None
    if outfit_dir is not None:
        cv_dir = outfit_dir / "exports" / "ClipVolumes"
        if cv_dir.is_dir():
            cands = sorted(cv_dir.glob(f"SM_ClipVol_*_UnderTorso_{gender}.fbx"))
            if cands:
                cv_fbx = cands[0]

    mw_b = body.matrix_world
    if cv_fbx is not None and cv_fbx.is_file():
        before = set(bpy.data.objects)
        bpy.ops.import_scene.fbx(filepath=str(cv_fbx))
        imported = [o for o in bpy.data.objects if o not in before]
        cv = next((o for o in imported if o.type == "MESH"), None)
        if cv is not None:
            bm_cv = bmesh.new()
            bm_cv.from_mesh(cv.data)
            bm_cv.transform(cv.matrix_world)
            bmesh.ops.triangulate(bm_cv, faces=bm_cv.faces)
            bvh_cv = bvhtree.BVHTree.FromBMesh(bm_cv)
            ray_d = Vector((1.0, 0.0, 0.0))
            for v in body.data.vertices:
                origin = mw_b @ v.co
                hits = 0
                for _ in range(16):
                    loc, _nrm, _idx, _dist = bvh_cv.ray_cast(origin, ray_d)
                    if loc is None:
                        break
                    hits += 1
                    origin = loc + ray_d * 1e-4
                if (hits % 2) == 1:
                    clipped_vidxs.append(v.index)
            bm_cv.free()
            source_tag = cv_fbx.name
        for o in imported:
            me = o.data if o.type == "MESH" else None
            bpy.data.objects.remove(o, do_unlink=True)
            if me is not None and me.users == 0:
                bpy.data.meshes.remove(me)
    else:
        # Conservative fallback when ClipVol FBX not yet generated: inner chest/upper-torso core (>=5 cm rim inset)
        if ob.data.vertices:
            zs = [(ob.matrix_world @ v.co).z for v in ob.data.vertices]
            z_lo, z_hi = max(1.02, min(zs) + 0.06), max(zs) - 0.08
            if z_hi - z_lo > 0.12:
                clipped_vidxs = [
                    v.index for v in body.data.vertices
                    if z_lo <= (mw_b @ v.co).z <= z_hi and abs((mw_b @ v.co).x) <= 0.28
                ]
                source_tag = "conservative_core_fallback"

    if not clipped_vidxs:
        return None
    vg_name = "QA_PreExport_Torso_Hidden"
    vg = body.vertex_groups.get(vg_name) or body.vertex_groups.new(name=vg_name)
    vg.add(clipped_vidxs, 1.0, "REPLACE")
    m = body.modifiers.new(vg_name, "MASK")
    m.vertex_group, m.invert_vertex_group, m.show_viewport, m.show_render = vg_name, True, True, True
    return {"source": source_tag, "clipped_verts": len(clipped_vidxs)}
