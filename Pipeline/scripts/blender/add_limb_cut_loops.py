"""Idempotent Blender 5.2 CLI to insert 1.2 cm limb cut-loops on Torso forearms (elbow->wrist) and Legs shins (knee->ankle).
Ensures UE 5.9 Mutable ClipMorph tapers & clips cleanly at any boot/glove height without abrupt steps or shading bands.
Default mode is read-only --dry-run; pass --apply (and optionally --export-fbx) to modify blends & re-export FBXs.
Exports: slice_outfit_limbs_in_blender, main
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
from pathlib import Path
from typing import Any

SLOT_LIMB_CFG: dict[str, dict[str, Any]] = {
    "Torso": {
        "pairs": (("lowerarm_l", "hand_l"), ("lowerarm_r", "hand_r")),
        "max_rad_cm": 11.5, "x_min_cm": 14.0,
        "bones": ("lowerarm", "hand", "upperarm"), "only_mat_zero": True,
    },
    "Legs": {
        "pairs": (("calf_l", "foot_l"), ("calf_r", "foot_r")),
        "max_rad_cm": 14.5, "x_min_cm": 1.5,
        "bones": ("calf", "foot", "thigh", "ball"), "only_mat_zero": False,
    },
}


def _load_config() -> tuple[Path, dict[str, Any]]:
    root = Path(__file__).resolve().parents[3]
    return root, json.loads((root / "Pipeline" / "pipeline_config.json").read_text(encoding="utf-8"))


def _in_blender() -> bool:
    try:
        import bpy  # noqa: F401
        return True
    except ImportError:
        return False


def _limb_vert_mask(
    bm: Any, deform_layer: Any, vg_names: list[str], mesh_mw: Any, orig_m: Any, axis_u: Any,
    span_m: float, x_sign: float, x_min_m: float, max_rad_m: float, bones: tuple[str, ...], only_m0: bool,
) -> set[int]:
    """Return vertex indices strictly inside the target limb tube (never torso/skirt)."""
    gids = {i for i, nm in enumerate(vg_names) if any(t in nm.lower() for t in bones)}
    m0_verts = {v.index for f in bm.faces if f.material_index == 0 for v in f.verts} if only_m0 else None
    valid: set[int] = set()
    for v in bm.verts:
        if m0_verts is not None and v.index not in m0_verts:
            continue
        p = mesh_mw @ v.co
        if p.x * x_sign < x_min_m:
            continue
        rel = p - orig_m
        t = rel.dot(axis_u)
        if t < -0.02 or t > span_m + 0.03 or (rel - axis_u * t).length > max_rad_m:
            continue
        if deform_layer is not None and gids:
            if sum(w for gid, w in v[deform_layer].items() if gid in gids) < 0.25:
                continue
        valid.add(v.index)
    return valid


def _max_axis_edge_cm(bm: Any, mesh_mw: Any, orig_m: Any, axis_u: Any, valid: set[int], d_lo: float, d_hi: float) -> float:
    mx = 0.0
    for e in bm.edges:
        v0, v1 = e.verts[0], e.verts[1]
        if v0.index not in valid or v1.index not in valid:
            continue
        d0, d1 = ((mesh_mw @ v0.co) - orig_m).dot(axis_u), ((mesh_mw @ v1.co) - orig_m).dot(axis_u)
        if (d_lo <= d0 <= d_hi) or (d_lo <= d1 <= d_hi):
            mx = max(mx, abs(d0 - d1) * 100.0)
    return round(mx, 2)


def _shape_key_deltas_mm(me: Any) -> dict[str, float]:
    if not me.shape_keys or len(me.shape_keys.key_blocks) < 2:
        return {}
    basis = me.shape_keys.key_blocks[0].data
    return {
        kb.name: round(max(((kb.data[i].co - basis[i].co).length for i in range(len(basis))), default=0.0) * 1000.0, 2)
        for kb in me.shape_keys.key_blocks[1:]
    }


def _slice_mesh_limb_pair(obj: Any, arm: Any, cfg: dict[str, Any], step_cm: float, apply: bool) -> dict[str, Any]:
    import bmesh
    import bpy

    me, arm_mw, mesh_mw = obj.data, arm.matrix_world, obj.matrix_world
    mesh_inv = mesh_mw.inverted()
    vg_names = [vg.name for vg in obj.vertex_groups]
    sk_before = _shape_key_deltas_mm(me)

    if apply:
        obj.hide_viewport = False
        obj.hide_set(False)
        for o in bpy.data.objects:
            o.select_set(False)
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        if me.shape_keys:
            obj.active_shape_key_index = 0
            for kb in me.shape_keys.key_blocks[1:]:
                kb.value = 0.0
        bpy.ops.object.mode_set(mode="EDIT")
        bm = bmesh.from_edit_mesh(me)
    else:
        bm = bmesh.new()
        bm.from_mesh(me)
    bm.verts.ensure_lookup_table()
    bm.edges.ensure_lookup_table()
    bm.faces.ensure_lookup_table()
    deform_layer = bm.verts.layers.deform.active

    v_before, f_before = len(bm.verts), len(bm.faces)
    step_m, max_rad_m, x_min_m = step_cm / 100.0, cfg["max_rad_cm"] / 100.0, cfg["x_min_cm"] / 100.0
    bones, only_m0 = cfg["bones"], cfg["only_mat_zero"]
    sides: dict[str, Any] = {}
    planes_cut = 0

    for parent_b, child_b in cfg["pairs"]:
        pb, cb = arm.data.bones.get(parent_b), arm.data.bones.get(child_b)
        if pb is None or cb is None:
            continue
        orig_w, child_w = arm_mw @ pb.head_local, arm_mw @ cb.head_local
        vec_w = child_w - orig_w
        span_m = vec_w.length
        if span_m < 0.05:
            continue
        axis_w = vec_w.normalized()
        x_sign = 1.0 if orig_w.x >= 0.0 else -1.0
        d_lo_m, d_hi_m = 0.008, max(0.008 + step_m, span_m - 0.015)

        valid_0 = _limb_vert_mask(bm, deform_layer, vg_names, mesh_mw, orig_w, axis_w, span_m, x_sign, x_min_m, max_rad_m, bones, only_m0)
        max_before = _max_axis_edge_cm(bm, mesh_mw, orig_w, axis_w, valid_0, d_lo_m, d_hi_m)

        dists: list[float] = []
        cur = d_lo_m
        while cur <= d_hi_m:
            dists.append(cur)
            cur += step_m

        cut_side = 0
        if apply and valid_0:
            plane_no_local = (mesh_inv.to_3x3() @ axis_w).normalized()
            for d_m in dists:
                bm.verts.index_update()
                valid_now = _limb_vert_mask(bm, deform_layer, vg_names, mesh_mw, orig_w, axis_w, span_m, x_sign, x_min_m, max_rad_m, bones, only_m0)
                c_edges, c_faces, needs_cut = set(), set(), False
                for e in bm.edges:
                    v0, v1 = e.verts[0], e.verts[1]
                    if v0.index not in valid_now or v1.index not in valid_now:
                        continue
                    t0 = ((mesh_mw @ v0.co) - orig_w).dot(axis_w) - d_m
                    t1 = ((mesh_mw @ v1.co) - orig_w).dot(axis_w) - d_m
                    if (t0 < -0.0015 and t1 > 0.0015) or (t1 < -0.0015 and t0 > 0.0015):
                        if abs(t0 - t1) > step_m * 1.25:
                            needs_cut = True
                        c_edges.add(e)
                        for f in e.link_faces:
                            if not only_m0 or f.material_index == 0:
                                c_faces.add(f)
                if not needs_cut or not c_edges:
                    continue
                res = bmesh.ops.bisect_plane(
                    bm, geom=list(c_edges) + list(c_faces), dist=0.0012,
                    plane_co=mesh_inv @ (orig_w + axis_w * d_m), plane_no=plane_no_local,
                    use_snap_center=False, clear_inner=False, clear_outer=False,
                )
                for g in res.get("geom", []):
                    if isinstance(g, bmesh.types.BMFace):
                        g.smooth = True
                cut_side += 1
                planes_cut += 1

        if apply:
            ngons = [f for f in bm.faces if len(f.verts) > 4]
            if ngons:
                for f in bmesh.ops.triangulate(bm, faces=ngons, quad_method="BEAUTY", ngon_method="BEAUTY").get("faces", []):
                    f.smooth = True
            bm.verts.index_update()
            valid_a = _limb_vert_mask(bm, deform_layer, vg_names, mesh_mw, orig_w, axis_w, span_m, x_sign, x_min_m, max_rad_m, bones, only_m0)
            max_after = _max_axis_edge_cm(bm, mesh_mw, orig_w, axis_w, valid_a, d_lo_m, d_hi_m)
        else:
            max_after = max_before

        sides[parent_b] = {
            "span_cm": round(span_m * 100.0, 2), "target_planes": len(dists), "planes_cut": cut_side,
            "max_edge_before_cm": max_before, "max_edge_after_cm": max_after,
        }

    ngon_after, v_after, f_after = sum(1 for f in bm.faces if len(f.verts) > 4), len(bm.verts), len(bm.faces)
    if apply:
        if planes_cut > 0:
            bm.normal_update()
            bmesh.update_edit_mesh(me, loop_triangles=True, destructive=True)
        bpy.ops.object.mode_set(mode="OBJECT")
        me.update()
    else:
        bm.free()

    return {
        "mesh": obj.name, "verts_before": v_before, "verts_after": v_after,
        "faces_before": f_before, "faces_after": f_after, "planes_cut": planes_cut, "ngons_after": ngon_after,
        "shape_keys_before_mm": sk_before, "shape_keys_after_mm": _shape_key_deltas_mm(me), "sides": sides,
    }


def _export_fbx(arm: Any, obj: Any, fbx_path: Path) -> float:
    import bpy

    if obj.data.shape_keys:
        for kb in obj.data.shape_keys.key_blocks[1:]:
            kb.value = 0.0
    for o in bpy.data.objects:
        o.select_set(False)
    for target in (arm, obj):
        target.hide_viewport = False
        target.hide_set(False)
        target.select_set(True)
    bpy.context.view_layer.objects.active = obj
    fbx_path.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.export_scene.fbx(
        filepath=str(fbx_path), use_selection=True, object_types={"ARMATURE", "MESH"},
        use_mesh_modifiers=True, use_mesh_modifiers_render=True, mesh_smooth_type="FACE",
        use_tspace=True, add_leaf_bones=False, primary_bone_axis="Y", secondary_bone_axis="X",
        use_armature_deform_only=False, bake_anim=False, apply_scale_options="FBX_SCALE_NONE",
        colors_type="SRGB", path_mode="AUTO",
    )
    return round(fbx_path.stat().st_size / 1024.0, 1)


def slice_outfit_limbs_in_blender(
    root: Path, outfit: str, genders: list[str], slots: list[str], step_cm: float, apply: bool, export_fbx: bool
) -> dict[str, Any]:
    import bpy

    snake = "".join(("_" + c.lower()) if (c.isupper() and i > 0) else c.lower() for i, c in enumerate(outfit))
    src_dir = root / "RawAssets" / "03_Outfits" / outfit / "source"
    exp_dir = root / "RawAssets" / "03_Outfits" / outfit / "exports"
    results: dict[str, Any] = {"outfit": outfit, "step_cm": step_cm, "apply": apply, "genders": {}}

    for g_tok in genders:
        blend_p = src_dir / f"{snake}_{g_tok.lower()}.blend"
        if not blend_p.is_file():
            results["genders"][g_tok] = {"error": f"Blend not found: {blend_p}"}
            continue
        bpy.ops.wm.open_mainfile(filepath=str(blend_p))
        g_res: dict[str, Any] = {"blend": str(blend_p), "slots": {}}
        any_cut = False
        for slot in slots:
            cfg = SLOT_LIMB_CFG.get(slot)
            obj = bpy.data.objects.get(f"SK_{g_tok}_{slot}_{outfit}")
            if not cfg or obj is None or obj.type != "MESH":
                continue
            arm = obj.find_armature() or next((o for o in bpy.data.objects if o.type == "ARMATURE"), None)
            if arm is None:
                continue
            info = _slice_mesh_limb_pair(obj, arm, cfg, step_cm, apply)
            any_cut = any_cut or info["planes_cut"] > 0
            if apply and export_fbx:
                info["fbx_kb"] = _export_fbx(arm, obj, exp_dir / f"SK_{g_tok}_{slot}_{outfit}.fbx")
            g_res["slots"][slot] = info
        if apply and any_cut:
            bpy.ops.wm.save_as_mainfile(filepath=str(blend_p))
            g_res["saved"] = True
        results["genders"][g_tok] = g_res
    return results


def main(argv: list[str] | None = None) -> int:
    raw = (sys.argv[1:] if argv is None else argv)
    if "--" in raw:
        raw = raw[raw.index("--") + 1:]
    p = argparse.ArgumentParser(description="Insert 1.2 cm limb cut-loops on Torso forearms & Legs shins.")
    p.add_argument("--outfit", required=True, help="Outfit name (e.g. Ronin, CrimsonAssassin)")
    p.add_argument("--gender", default="both", choices=("M", "F", "both"))
    p.add_argument("--slots", default="Torso,Legs", help="Comma-separated slots (Torso,Legs)")
    p.add_argument("--step-cm", type=float, default=1.2, help="Loop spacing in cm (default: 1.2)")
    p.add_argument("--apply", action="store_true", help="Actually bisect meshes & save blends (default: dry-run)")
    p.add_argument("--export-fbx", action="store_true", help="Re-export modified SK_* FBXs when --apply is set")
    ns = p.parse_args(raw)

    root, cfg = _load_config()
    if not _in_blender():
        cmd = [cfg["tools"]["blender_exe"], "--background", "--python", str(Path(__file__).resolve()), "--"] + raw
        return int(subprocess.run(cmd, check=False).returncode)

    genders = ["M", "F"] if ns.gender == "both" else [ns.gender]
    slots = [s.strip() for s in ns.slots.split(",") if s.strip()]
    res = slice_outfit_limbs_in_blender(root, ns.outfit, genders, slots, ns.step_cm, ns.apply, ns.export_fbx)
    print("PIPELINE_RESULT:" + json.dumps({"ok": True, **res}, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
