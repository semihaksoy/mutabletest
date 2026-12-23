"""Watertight 3D Clip Volume (SM_ClipVol_*) Generator & Rim-Inset Gate for UE 5.9 LOD 0-3 ClipWithMesh (Blender 5.2).
Exports: main, build_clip_volume, audit_clip_volume_rim_margin
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Any


def _find_project_root() -> tuple[Path, dict[str, Any]]:
    here = Path(__file__).resolve()
    for parent in here.parents:
        cfg = parent / "Pipeline" / "pipeline_config.json"
        if cfg.is_file():
            return parent, json.loads(cfg.read_text(encoding="utf-8"))
    raise FileNotFoundError("Pipeline/pipeline_config.json not found.")


def _parse_args() -> argparse.Namespace:
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else sys.argv[1:]
    p = argparse.ArgumentParser(description="Build watertight 3D SM_ClipVol_* FBXs from mask FBXs (Blender 5.2)")
    p.add_argument("--set", dest="set_name", required=True, help="Outfit set name (e.g. CrimsonAssassin)")
    p.add_argument("--slots", default="UnderTorso,UnderLegs,UnderFeet", help="Comma-separated mask slot keys")
    p.add_argument("--genders", default="M,F", help="Comma-separated gender suffixes (M,F)")
    p.add_argument("--in-dir", default="", help="Source mask FBX directory (default: RawAssets/03_Outfits/<Set>/exports/Masks)")
    p.add_argument("--out-dir", default="", help="Output ClipVolumes FBX directory")
    p.add_argument("--torso-thickness", type=float, default=0.016, help="Total solidify thickness in meters for Torso (+/-0.8cm)")
    p.add_argument("--limbs-thickness", type=float, default=0.022, help="Total solidify thickness in meters for Legs/Feet (+/-1.1cm)")
    p.add_argument("--feet-voxel", type=float, default=0.007, help="Voxel size in meters for Feet")
    p.add_argument("--default-voxel", type=float, default=0.009, help="Voxel size in meters for Torso/Legs")
    p.add_argument("--feet-target-faces", type=int, default=1800, help="Target face count for Feet decimate")
    p.add_argument("--default-target-faces", type=int, default=2600, help="Target face count for Torso/Legs decimate")
    p.add_argument("--report-json", default="", help="Optional JSON report path")
    p.add_argument("--dry-run", action="store_true", help="Validate planned paths without running Blender ops")
    return p.parse_args(argv)


def build_clip_volume(
    src_fbx: Path,
    out_fbx: Path,
    asset_name: str,
    thickness_m: float,
    voxel_m: float,
    target_faces: int,
) -> dict[str, Any]:
    """Import a mask FBX, solidify -> voxel remesh -> decimate -> assert watertight -> export StaticMesh FBX."""
    import bmesh
    import bpy

    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(src_fbx))

    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    if not meshes:
        raise RuntimeError(f"No mesh objects found in {src_fbx}")

    bpy.ops.object.select_all(action="DESELECT")
    for m in meshes:
        m.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    if len(meshes) > 1:
        bpy.ops.object.join()
    obj = bpy.context.view_layer.objects.active

    for mod in list(obj.modifiers):
        obj.modifiers.remove(mod)
    if obj.parent:
        mat = obj.matrix_world.copy()
        obj.parent = None
        obj.matrix_world = mat
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    zs = [v.co.z for v in obj.data.vertices]
    unit = 100.0 if (zs and max(abs(z) for z in zs) > 5.0) else 1.0

    sol = obj.modifiers.new("Solidify", "SOLIDIFY")
    sol.thickness = thickness_m * unit
    sol.offset = 0.0
    sol.use_even_offset = True
    sol.use_rim = True
    bpy.ops.object.modifier_apply(modifier=sol.name)

    rem = obj.modifiers.new("Remesh", "REMESH")
    rem.mode = "VOXEL"
    rem.voxel_size = voxel_m * unit
    rem.adaptivity = voxel_m * unit * 0.5
    bpy.ops.object.modifier_apply(modifier=rem.name)

    cur_faces = len(obj.data.polygons)
    if cur_faces > target_faces:
        dec = obj.modifiers.new("Decimate", "DECIMATE")
        dec.ratio = max(0.03, min(1.0, target_faces / float(cur_faces)))
        bpy.ops.object.modifier_apply(modifier=dec.name)

    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    boundary_edges = sum(1 for e in bm.edges if e.is_boundary)
    non_manifold_edges = sum(1 for e in bm.edges if not e.is_manifold)
    n_verts = len(bm.verts)
    n_tris = len(bm.faces)
    bm.to_mesh(obj.data)
    bm.free()

    for o in list(bpy.context.scene.objects):
        if o != obj:
            bpy.data.objects.remove(o, do_unlink=True)
    obj.name = asset_name
    obj.data.materials.clear()

    out_fbx.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.fbx(
        filepath=str(out_fbx),
        use_selection=True,
        object_types={"MESH"},
        mesh_smooth_type="FACE",
        apply_scale_options="FBX_SCALE_NONE",
        axis_forward="-Y",
        axis_up="Z",
    )

    watertight = (boundary_edges == 0 and non_manifold_edges == 0)
    return {
        "asset_name": asset_name,
        "src_fbx": str(src_fbx),
        "out_fbx": str(out_fbx),
        "verts": n_verts,
        "tris": n_tris,
        "boundary_edges": boundary_edges,
        "non_manifold_edges": non_manifold_edges,
        "watertight": watertight,
    }


def audit_clip_volume_rim_margin(
    clipvol_fbx: Path,
    garment_fbx: Path,
    min_inset_cm: float = 3.0,
) -> dict[str, Any]:
    """Verify watertight SM_ClipVol_* stays >= min_inset_cm inside every open garment boundary rim (zero sliver holes)."""
    import bmesh
    import bpy
    from mathutils import Vector, kdtree

    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(clipvol_fbx))
    cv_objs = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    if not cv_objs:
        return {"pass": False, "error": f"No mesh in {clipvol_fbx}"}
    bm_c = bmesh.new()
    bm_c.from_mesh(cv_objs[0].data)
    bm_c.transform(cv_objs[0].matrix_world)
    bnd_e = sum(1 for e in bm_c.edges if e.is_boundary)
    nm_e = sum(1 for e in bm_c.edges if not e.is_manifold)
    cv_pts = [v.co.copy() for v in bm_c.verts]
    bm_c.free()

    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(garment_fbx))
    g_objs = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    if not g_objs:
        return {"pass": False, "error": f"No mesh in {garment_fbx}"}
    bm_g = bmesh.new()
    bm_g.from_mesh(g_objs[0].data)
    bm_g.transform(g_objs[0].matrix_world)
    # Group open boundary loops and measure per-loop closest distance from ClipVol
    visited: set[int] = set()
    loops_info: list[dict[str, Any]] = []
    bm_g.edges.ensure_lookup_table()
    kd_cv = kdtree.KDTree(len(cv_pts))
    for i, p in enumerate(cv_pts):
        kd_cv.insert(p, i)
    kd_cv.balance()

    cv_zmin = min(p.z for p in cv_pts)
    cv_zmax = max(p.z for p in cv_pts)
    unit_to_cm = 1.0 if (cv_zmax - cv_zmin) > 10.0 else 100.0

    for e in bm_g.edges:
        if not e.is_boundary or e.index in visited:
            continue
        stack, lp_verts = [e], []
        visited.add(e.index)
        while stack:
            cur = stack.pop()
            for v in cur.verts:
                lp_verts.append(v.co.copy())
                for le in v.link_edges:
                    if le.is_boundary and le.index not in visited:
                        visited.add(le.index)
                        stack.append(le)
        if len(lp_verts) < 6:
            continue
        dists_cm = [kd_cv.find(p)[2] * unit_to_cm for p in lp_verts]
        mean_z = sum(p.z for p in lp_verts) / len(lp_verts) * unit_to_cm
        loops_info.append({
            "verts": len(lp_verts),
            "mean_z_cm": round(mean_z, 2),
            "min_dist_to_clipvol_cm": round(min(dists_cm), 2),
            "p10_dist_cm": round(sorted(dists_cm)[max(0, int(0.10 * len(dists_cm)))], 2),
        })
    bm_g.free()

    watertight = (bnd_e == 0 and nm_e == 0)
    worst_cm = min((l["min_dist_to_clipvol_cm"] for l in loops_info), default=99.0)
    violations = [l for l in loops_info if l["min_dist_to_clipvol_cm"] < min_inset_cm]
    return {
        "pass": bool(watertight and len(violations) == 0),
        "watertight": watertight,
        "boundary_edges": bnd_e,
        "non_manifold_edges": nm_e,
        "clipvol_z_cm": [round(cv_zmin * unit_to_cm, 2), round(cv_zmax * unit_to_cm, 2)],
        "min_inset_required_cm": min_inset_cm,
        "worst_rim_dist_cm": round(worst_cm, 2),
        "open_loops": loops_info,
        "violations": violations,
    }


def main() -> None:
    args = _parse_args()
    root, cfg = _find_project_root()
    raw_root = root / cfg.get("raw_assets_root_rel", "RawAssets")
    outfit_exports = raw_root / "03_Outfits" / args.set_name / "exports"
    in_dir = Path(args.in_dir) if args.in_dir else (outfit_exports / "Masks")
    out_dir = Path(args.out_dir) if args.out_dir else (outfit_exports / "ClipVolumes")

    slots = [s.strip() for s in args.slots.split(",") if s.strip()]
    genders = [g.strip().upper() for g in args.genders.split(",") if g.strip()]

    plan: list[tuple[str, Path, Path, str, float, float, int]] = []
    missing: list[str] = []
    for g in genders:
        for slot in slots:
            key = f"{slot}_{g}"
            src = in_dir / f"SK_Mask_{args.set_name}_{key}.fbx"
            asset_name = f"SM_ClipVol_{args.set_name}_{key}"
            dst = out_dir / f"{asset_name}.fbx"
            is_hands = "hands" in slot.lower()
            is_feet = "feet" in slot.lower()
            thick = args.torso_thickness if ("torso" in slot.lower() or is_hands) else args.limbs_thickness
            vox = 0.006 if is_hands else (args.feet_voxel if is_feet else args.default_voxel)
            t_faces = args.feet_target_faces if (is_feet or is_hands) else args.default_target_faces
            if not src.is_file():
                missing.append(str(src))
            plan.append((key, src, dst, asset_name, thick, vox, t_faces))

    if args.dry_run:
        payload = {
            "ok": len(missing) == 0,
            "stage": "clip_volumes",
            "dry_run": True,
            "set": args.set_name,
            "planned": [{"key": k, "src": str(s), "out": str(d), "exists": s.is_file()} for k, s, d, *_ in plan],
            "missing": missing,
        }
        print("PIPELINE_RESULT:" + json.dumps(payload))
        raise SystemExit(0 if payload["ok"] else 1)

    if missing:
        print("PIPELINE_RESULT:" + json.dumps({"ok": False, "stage": "clip_volumes", "missing": missing}))
        raise SystemExit(1)

    results: dict[str, Any] = {}
    all_ok = True
    for key, src, dst, asset_name, thick, vox, t_faces in plan:
        res = build_clip_volume(src, dst, asset_name, thick, vox, t_faces)
        # Auto-audit rim-inset margin if matching garment FBX exists
        slot_clean = key.split("_")[0].replace("Under", "")
        g_tok = key.split("_")[-1]
        g_fbx = outfit_exports / f"SK_{g_tok}_{slot_clean}_{args.set_name}.fbx"
        if g_fbx.is_file():
            min_in = 2.0 if slot_clean.lower() == "hands" else 3.0
            res["rim_margin_audit"] = audit_clip_volume_rim_margin(dst, g_fbx, min_inset_cm=min_in)
            all_ok = all_ok and res["rim_margin_audit"]["pass"]
        results[key] = res
        all_ok = all_ok and res["watertight"]

    if args.report_json:
        rp = Path(args.report_json)
        rp.parent.mkdir(parents=True, exist_ok=True)
        rp.write_text(json.dumps(results, indent=2), encoding="utf-8")

    print("PIPELINE_RESULT:" + json.dumps({"ok": all_ok, "stage": "clip_volumes", "set": args.set_name, "volumes": results}))
    if not all_ok:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
