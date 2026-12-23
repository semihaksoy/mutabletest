"""Read-only pre-export Stage-B QA hard-fail gate and ClipVolume build/audit helpers for UE 5.9 slot promotion (Blender 5.2).
Exports: run_pre_export_qa_gate, evaluate_gate_results, compute_feet_hidden_zone_z_m, audit_existing_clipvol, export_feet_clipvol
"""
from __future__ import annotations

import os
import sys
import tempfile
from pathlib import Path
from typing import Any

# Bare foot/toe/sole/malleolus zone hidden in UE 5.9 by SM_ClipVol_*_UnderFeet_* (LOD 0-3).
# Matches murim-char-clothing-fit/references/stage_b_fitting_recipes.md Section 2.B (Z < 12 cm).
FEET_HIDDEN_FOOT_Z_M = 0.12
FEET_MIN_UNMASKED_COLLAR_M = 0.04


def compute_feet_hidden_zone_z_m(garment_top_z_m: float) -> float:
    """Compute in-memory hidden bare-foot Z ceiling (meters) for Feet QA, keeping >= 4 cm upper collar unmasked."""
    return max(0.0, min(FEET_HIDDEN_FOOT_Z_M, float(garment_top_z_m) - FEET_MIN_UNMASKED_COLLAR_M))


def _ensure_addon_path() -> None:
    addon_dir = Path(os.environ.get("APPDATA", "")) / "Blender Foundation" / "Blender" / "5.2" / "scripts" / "addons"
    if addon_dir.is_dir() and str(addon_dir) not in sys.path:
        sys.path.insert(0, str(addon_dir))


def evaluate_gate_results(
    std_rep: dict[str, Any],
    uv_rep: dict[str, Any],
    obj_name: str,
    rig_rep: dict[str, Any] | None = None,
) -> dict[str, Any]:
    """Pure aggregator: collect blocking hard-fail reasons from standards, UV, rig, and Chaos Cloth QA reports."""
    blocking: list[str] = []

    if not std_rep.get("pass"):
        errs = std_rep.get("errors") or ["audit_garment_standards failed"]
        blocking.extend(f"STANDARDS: {e}" for e in errs)

    if not uv_rep.get("pass"):
        pg = (uv_rep.get("per_garment") or {}).get(obj_name) or {}
        issues = pg.get("issues") or ["audit_uv_and_pbr_health failed"]
        blocking.extend(f"UV: {i}" for i in issues)

    cloth_pass: bool | None = None
    rig_pass: bool | None = None
    if rig_rep is not None:
        rig_pass = bool(rig_rep.get("pass"))
        if not rig_pass:
            hfs = rig_rep.get("hard_failures") or ["run_aaa_rig_and_motion_qa failed"]
            blocking.extend(f"RIG: {h}" for h in hfs)
        cc = rig_rep.get("chaos_cloth_readiness") or {}
        cloth_pass = bool(cc.get("pass", True))
        if not cloth_pass:
            chfs = cc.get("hard_failures") or ["chaos_cloth_readiness failed"]
            blocking.extend(f"CHAOS_CLOTH: {c}" for c in chfs)

    pg_uv = (uv_rep.get("per_garment") or {}).get(obj_name) or {}
    return {
        "pass": len(blocking) == 0,
        "blocking_reasons": blocking,
        "standards_pass": bool(std_rep.get("pass")),
        "uv_pass": bool(uv_rep.get("pass")),
        "uv_p95_stretch": pg_uv.get("p95_stretch"),
        "texture_tier": pg_uv.get("texture_tier", "full_pbr"),
        "rig_pass": rig_pass,
        "chaos_cloth_pass": cloth_pass,
    }


def _prepare_feet_hidden_zone_eval(body: Any, ob: Any) -> tuple[Any, float]:
    """In-memory-only Feet QA setup: mask bare foot below Z_cut (<= 12 cm) hidden by UE 5.9 SM_ClipVol_*_UnderFeet_*.

    Returns `(body_for_standards, cut_z_m)` where `body_for_standards` is a temporary cropped body copy (`Z >= cut_z_m`)
    so raw-mesh standards checks (incl. `audit_limb_cuff_concentricity`) gate only the visible shin/calf/collar while
    the real `body` receives a temporary inverted MASK modifier (`_PreExport_Feet_Z12`) for rig/motion penetration QA.
    Never saves `blend_path`.
    """
    import bmesh
    import bpy

    garment_top_z = max((ob.matrix_world @ v.co).z for v in ob.data.vertices) if ob.data.vertices else 0.0
    cut_z = compute_feet_hidden_zone_z_m(garment_top_z)
    if cut_z <= 0.01:
        return body, 0.0

    # 1. Temporary in-memory MASK modifier on real `body` for rig/motion evaluated penetration QA (Z < cut_z only).
    # Prefix MUST start with "QA_" so `audit_weight_bleed_and_symmetry` ignores it as a non-deform vertex group.
    vg_name = "QA_PreExport_Feet_Z12"
    vg = body.vertex_groups.get(vg_name) or body.vertex_groups.new(name=vg_name)
    mw_b = body.matrix_world
    foot_vidxs = [v.index for v in body.data.vertices if (mw_b @ v.co).z < cut_z]
    if foot_vidxs:
        vg.add(foot_vidxs, 1.0, "REPLACE")
        mask_mod = body.modifiers.new(vg_name, "MASK")
        mask_mod.vertex_group = vg_name
        mask_mod.invert_vertex_group = True
        mask_mod.show_viewport = True
        mask_mod.show_render = True

    # 2. Temporary in-memory cropped copy (`Z >= cut_z`) for static standards checks that read raw `b.data`
    body_std = body.copy()
    body_std.data = body.data.copy()
    body_std.name = "_PreExport_BodyStd_Feet"
    body_std.modifiers.clear()
    bpy.context.scene.collection.objects.link(body_std)
    bm = bmesh.new()
    bm.from_mesh(body_std.data)
    to_del = [f for f in bm.faces if max((mw_b @ v.co).z for v in f.verts) < cut_z]
    if to_del:
        bmesh.ops.delete(bm, geom=to_del, context="FACES")
        loose = [v for v in bm.verts if not v.link_faces]
        if loose:
            bmesh.ops.delete(bm, geom=loose, context="VERTS")
    bm.to_mesh(body_std.data)
    bm.free()
    body_std.data.update()
    bpy.context.view_layer.update()
    return body_std, cut_z


def run_pre_export_qa_gate(
    blend_path: Path, obj_name: str, gender: str, slot: str, run_rig_qa: bool = True
) -> dict[str, Any]:
    """Read-only pre-export gate on a .blend slot: hard-fails if Standards, UV, Rig, or Chaos Cloth checks fail."""
    import bpy

    _ensure_addon_path()
    from murim_auto_tailor.qa_modular_uv import audit_uv_and_pbr_health
    from murim_auto_tailor.qa_rig_runner import run_aaa_rig_and_motion_qa
    from murim_auto_tailor.qa_standards_audit import audit_garment_standards

    bpy.ops.wm.open_mainfile(filepath=str(blend_path))
    body_name = "SK_Male_MH_Body" if gender == "M" else "SK_Female_MH_Body"
    arm = bpy.data.objects.get("root") or next((o for o in bpy.data.objects if o.type == "ARMATURE"), None)
    body = bpy.data.objects.get(body_name)
    ob = bpy.data.objects.get(obj_name)
    if arm is None or body is None or ob is None:
        missing = [n for n, o in (("root", arm), (body_name, body), (obj_name, ob)) if o is None]
        return {
            "pass": False,
            "blocking_reasons": [f"SETUP: missing required object(s) in {blend_path.name}: {missing}"],
            "standards_pass": False,
            "uv_pass": False,
            "uv_p95_stretch": None,
            "rig_pass": False if run_rig_qa else None,
            "chaos_cloth_pass": False if run_rig_qa else None,
        }

    # Evaluate against unmasked bare body in-memory only (never saves/mutates blend_path);
    # for Feet, mask only the bare foot/toe/sole zone (Z < 12 cm) clipped in UE 5.9 by SM_ClipVol_*_UnderFeet_*.
    for mod in body.modifiers:
        if mod.type == "MASK":
            mod.show_viewport = False
            mod.show_render = False
    ob.hide_viewport = False
    body.hide_viewport = False
    bpy.context.view_layer.update()

    body_for_std = body
    feet_hidden_z_cm: float | None = None
    if slot == "Feet":
        body_for_std, cut_z = _prepare_feet_hidden_zone_eval(body, ob)
        feet_hidden_z_cm = round(cut_z * 100.0, 2)

    head_name = "SK_Male_MH_Head" if gender == "M" else "SK_Female_MH_Head"
    head_obj = bpy.data.objects.get(head_name)
    is_closed_mask = (slot == "Head") and bool(ob.get("murim_full_face_helmet", False))
    std_colliders = [body_for_std, head_obj] if (slot == "Head" and not is_closed_mask and head_obj is not None) else [body_for_std]
    rig_colliders = [body, head_obj] if (slot == "Head" and not is_closed_mask and head_obj is not None) else [body]

    try:
        # Open-face/eye-slit Head hoods expose eyes inside the hood bbox (matches qa_standards_audit.py:529),
        # while exact tri-vs-tri BVH overlap with Body/MH_Head remains a strict hard-fail below.
        std_rep = audit_garment_standards(
            ob, arm, std_colliders, slot=slot, max_poke_verts_allowed=(150 if slot == "Head" else 0)
        )
        tri_ov = int((std_rep.get("metrics") or {}).get("tri_overlap_pairs") or 0)
        if slot == "Head" and tri_ov > 0:
            std_rep.setdefault("errors", []).append(
                f"Exact tri-vs-tri BVH overlap with body/head layers: {tri_ov} pairs"
            )
            std_rep["pass"] = False
    finally:
        if body_for_std is not body:
            tmp_mesh = body_for_std.data
            bpy.data.objects.remove(body_for_std, do_unlink=True)
            if tmp_mesh.users == 0:
                bpy.data.meshes.remove(tmp_mesh)

    uv_rep = audit_uv_and_pbr_health([ob])

    rig_rep: dict[str, Any] | None = None
    legs_hidden_z_cm: list[float] | None = None
    torso_hidden_info: dict[str, Any] | None = None
    outfit_dir = Path(blend_path).resolve().parent.parent
    from slot_export_waivers import (
        apply_legs_hidden_zone_mask,
        apply_scoped_visual_waivers,
        apply_torso_hidden_zone_mask,
    )

    if run_rig_qa:
        if slot == "Legs":
            legs_hidden_z_cm = apply_legs_hidden_zone_mask(body, ob, FEET_MIN_UNMASKED_COLLAR_M)
            bpy.context.view_layer.update()
        elif slot in ("Torso", "Robe"):
            torso_hidden_info = apply_torso_hidden_zone_mask(body, ob, outfit_dir, gender)
            bpy.context.view_layer.update()
        with tempfile.TemporaryDirectory(prefix="murim_pre_export_qa_") as tmp_dir:
            rig_rep = run_aaa_rig_and_motion_qa(
                arm, [ob], rig_colliders, out_dir=tmp_dir, render_sheets=False,
                prefix="pre_export_gate", include_gasp_anims=True,
            )

    res = evaluate_gate_results(std_rep, uv_rep, obj_name, rig_rep)
    rem_blocking, applied_waivers, rejected_waivers = apply_scoped_visual_waivers(
        res["blocking_reasons"], slot, outfit_dir, ob=ob, arm=arm
    )
    if applied_waivers or rejected_waivers:
        res["blocking_reasons"] = rem_blocking
        res["pass"] = len(rem_blocking) == 0
        if applied_waivers:
            res["waived_reasons"] = applied_waivers
            if not any(b.startswith("STANDARDS:") for b in rem_blocking):
                res["standards_pass"] = True
        if rejected_waivers:
            res["rejected_waivers"] = rejected_waivers
    if feet_hidden_z_cm is not None:
        res["feet_hidden_zone_z_cm"] = feet_hidden_z_cm
    if legs_hidden_z_cm is not None:
        res["legs_hidden_zone_z_cm"] = legs_hidden_z_cm
    if torso_hidden_info is not None:
        res["torso_hidden_zone"] = torso_hidden_info
    return res


def audit_existing_clipvol(
    cv_fbx: Path,
    garment_fbx: Path,
    min_inset_cm: float = 3.0,
) -> dict[str, Any]:
    """Read-only watertight + rim-margin hard audit for an existing SM_ClipVol_* FBX (Torso, Legs, etc.)."""
    script_dir = Path(__file__).resolve().parent
    if str(script_dir) not in sys.path:
        sys.path.insert(0, str(script_dir))
    from generate_clip_volumes import audit_clip_volume_rim_margin

    if not cv_fbx.is_file():
        return {
            "fbx": str(cv_fbx),
            "pass": False,
            "error": f"ClipVolume FBX not found: {cv_fbx}. Generate it first with generate_clip_volumes.py.",
        }
    rim_audit = audit_clip_volume_rim_margin(cv_fbx, garment_fbx, min_inset_cm=min_inset_cm)
    return {
        "fbx": str(cv_fbx),
        "watertight": bool(rim_audit.get("watertight")),
        "boundary_edges": rim_audit.get("boundary_edges"),
        "non_manifold_edges": rim_audit.get("non_manifold_edges"),
        "rim_margin_audit": rim_audit,
        "pass": bool(rim_audit.get("pass")),
    }


def export_feet_clipvol(
    master_blend: Path, obj_name: str, gender: str, out_fbx: Path, garment_fbx: Path, inset_cm: float
) -> dict[str, Any]:
    """Build watertight 3D SM_ClipVol_* FBX for Feet from canonical master blend and enforce rim-margin gate."""
    import bmesh
    import bpy

    script_dir = Path(__file__).resolve().parent
    if str(script_dir) not in sys.path:
        sys.path.insert(0, str(script_dir))
    from generate_clip_volumes import audit_clip_volume_rim_margin

    bpy.ops.wm.open_mainfile(filepath=str(master_blend))
    body = bpy.data.objects.get("SK_Male_MH_Body" if gender == "M" else "SK_Female_MH_Body")
    garment = bpy.data.objects.get(obj_name)
    if body is None or garment is None:
        raise RuntimeError(f"Missing base body or {obj_name} in {master_blend}")

    bm_g = bmesh.new()
    bm_g.from_mesh(garment.data)
    bm_g.transform(garment.matrix_world)
    bnd_zs = [v.co.z for e in bm_g.edges if e.is_boundary for v in e.verts]
    g_top_z = max(v.co.z for v in bm_g.verts)
    bm_g.free()
    cut_z = (min(bnd_zs) if bnd_zs else g_top_z - 0.025) - (inset_cm / 100.0)
    if not (0.05 < cut_z < 0.45):
        raise RuntimeError(f"Feet ClipVol cut_z sanity check FAILED: {cut_z:.3f} m")

    bm = bmesh.new()
    bm.from_mesh(body.data)
    bm.transform(body.matrix_world)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if max(v.co.z for v in f.verts) > cut_z], context="FACES")
    loose = [v for v in bm.verts if not v.link_faces]
    if loose:
        bmesh.ops.delete(bm, geom=loose, context="VERTS")

    me = bpy.data.meshes.new(out_fbx.stem)
    bm.to_mesh(me)
    bm.free()
    cv = bpy.data.objects.new(out_fbx.stem, me)
    bpy.context.scene.collection.objects.link(cv)
    bpy.ops.object.select_all(action="DESELECT")
    cv.select_set(True)
    bpy.context.view_layer.objects.active = cv

    sol = cv.modifiers.new("Solidify", "SOLIDIFY")
    sol.thickness, sol.offset, sol.use_even_offset = 0.022, 0.0, True
    bpy.ops.object.modifier_apply(modifier=sol.name)

    rem = cv.modifiers.new("Remesh", "REMESH")
    rem.mode, rem.voxel_size = "VOXEL", 0.007
    bpy.ops.object.modifier_apply(modifier=rem.name)

    if len(cv.data.polygons) > 1800:
        dec = cv.modifiers.new("Decimate", "DECIMATE")
        dec.ratio = 1800.0 / float(len(cv.data.polygons))
        bpy.ops.object.modifier_apply(modifier=dec.name)

    bm_c = bmesh.new()
    bm_c.from_mesh(cv.data)
    b_edges = sum(1 for e in bm_c.edges if e.is_boundary)
    nm_edges = sum(1 for e in bm_c.edges if not e.is_manifold)
    tris = sum(len(f.verts) - 2 for f in bm_c.faces)
    bm_c.free()

    out_fbx.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.export_scene.fbx(
        filepath=str(out_fbx), use_selection=True, object_types={"MESH"},
        mesh_smooth_type="FACE", apply_scale_options="FBX_SCALE_NONE", axis_forward="-Y", axis_up="Z",
    )
    rim_audit = audit_clip_volume_rim_margin(out_fbx, garment_fbx, min_inset_cm=3.0)
    return {
        "fbx": str(out_fbx), "tris": tris, "cut_z_cm": round(cut_z * 100.0, 2),
        "boundary_edges": b_edges, "non_manifold_edges": nm_edges,
        "watertight": (b_edges == 0 and nm_edges == 0), "rim_margin_audit": rim_audit,
        "pass": (b_edges == 0 and nm_edges == 0 and bool(rim_audit.get("pass"))),
    }
