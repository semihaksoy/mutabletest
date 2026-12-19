"""Transactional Stage-B slot promotion (_wip -> canonical master .blend), orphan purge, and UE 5.9 FBX/ClipVol export (Blender 5.2).
Exports: main, promote_slot, export_slot_fbx, export_feet_clipvol
"""
from __future__ import annotations

import argparse
import json
import os
import re
import sys
from pathlib import Path
from typing import Any

CANONICAL_SLOTS = ("Head", "Torso", "Hands", "Legs", "Feet")


def _find_project_root() -> tuple[Path, dict[str, Any]]:
    for parent in Path(__file__).resolve().parents:
        cfg = parent / "Pipeline" / "pipeline_config.json"
        if cfg.is_file():
            return parent, json.loads(cfg.read_text(encoding="utf-8"))
    raise FileNotFoundError("Pipeline/pipeline_config.json not found.")


def _camel_to_snake(name: str) -> str:
    s1 = re.sub(r"(.)([A-Z][a-z]+)", r"\1_\2", name)
    return re.sub(r"([a-z0-9])([A-Z])", r"\1_\2", s1).lower()


def _parse_args() -> argparse.Namespace:
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else sys.argv[1:]
    p = argparse.ArgumentParser(description="Promote Stage-B slot into canonical master .blend and export UE5 FBX + ClipVol")
    p.add_argument("--wip-blend", required=True, help="Source isolated Stage-B .blend (e.g. source/_wip/_work_feet_m.blend)")
    p.add_argument("--set", dest="set_name", required=True, help="Outfit set name in PascalCase (e.g. CrimsonAssassin)")
    p.add_argument("--slot", required=True, choices=CANONICAL_SLOTS, help="Canonical outfit slot")
    p.add_argument("--gender", default="M", choices=("M", "F"), help="Gender suffix (M or F)")
    p.add_argument("--master-blend", default="", help="Optional override for destination master .blend")
    p.add_argument("--export-fbx", action="store_true", help="Export UE 5.9 skeletal mesh FBX to exports/")
    p.add_argument("--export-clipvol", action="store_true", help="Build watertight 3D SM_ClipVol_* FBX and run rim-margin gate")
    p.add_argument("--clipvol-inset-cm", type=float, default=3.6, help="Inset below open boundary loop (cm)")
    p.add_argument("--cleanup-wip", action="store_true", help="Delete --wip-blend after verified promotion and export")
    p.add_argument("--dry-run", action="store_true", help="Print planned paths without running Blender ops")
    return p.parse_args(argv)


def _purge_orphans() -> None:
    import bpy

    for _ in range(4):
        bpy.ops.outliner.orphans_purge(do_local_ids=True, do_linked_ids=True, do_recursive=True)


def _reset_export_state(obj: Any) -> None:
    if obj.data and obj.data.shape_keys:
        for kb in obj.data.shape_keys.key_blocks:
            if kb.name.startswith("Fit_"):
                kb.value = 0.0
    for mod in obj.modifiers:
        if mod.type == "MASK" and any(t in mod.name for t in ("QA_Hide", "Boot", "Glove")):
            mod.show_viewport = False
            mod.show_render = False


def _bind_to_root_world_safe(obj: Any, arm: Any) -> tuple[float, float]:
    """Attach mesh to 0.01-scale MetaHuman root preserving exact meter world coordinates (prevents 100x blow-up)."""
    import bpy
    from mathutils import Matrix

    local_z_max = max(v.co.z for v in obj.data.vertices)
    inv_arm = 1.0 / max(abs(arm.scale.x), 1e-6)
    obj.parent = arm
    obj.matrix_parent_inverse = Matrix.Identity(4)
    obj.location = (0.0, 0.0, 0.0)
    obj.rotation_euler = (0.0, 0.0, 0.0)
    s = inv_arm if local_z_max < 3.0 else 1.0
    obj.scale = (s, s, s)
    bpy.context.view_layer.update()
    wzs = [(obj.matrix_world @ v.co).z for v in obj.data.vertices]
    z_min, z_max = min(wzs), max(wzs)
    if not (0.05 < z_max < 2.25):
        raise RuntimeError(f"World scale sanity check FAILED on {obj.name}: world Z=[{z_min:.3f}, {z_max:.3f}] m")
    return z_min, z_max


def promote_slot(
    wip_blend: Path, master_blend: Path, template_blend: Path, obj_name: str, gender: str, slot: str
) -> dict[str, Any]:
    import bpy

    created_new = not master_blend.is_file()
    bpy.ops.wm.open_mainfile(filepath=str(template_blend if created_new else master_blend))
    if created_new:
        for col in [c for c in bpy.data.collections if c.name.startswith("Template_")]:
            for o in list(col.objects):
                bpy.data.objects.remove(o, do_unlink=True)
            bpy.data.collections.remove(col)

    body_name = "SK_Male_MH_Body" if gender == "M" else "SK_Female_MH_Body"
    arm = bpy.data.objects.get("root") or next((o for o in bpy.data.objects if o.type == "ARMATURE"), None)
    body = bpy.data.objects.get(body_name)
    if arm is None or body is None:
        raise RuntimeError(f"Master blend missing armature or {body_name}")

    old_obj = bpy.data.objects.get(obj_name)
    old_mats = list(old_obj.data.materials) if (old_obj and old_obj.type == "MESH") else []
    if old_obj is not None:
        bpy.data.objects.remove(old_obj, do_unlink=True)
    for m in old_mats:
        if m is not None and m.users == 0:
            bpy.data.materials.remove(m)
    _purge_orphans()

    with bpy.data.libraries.load(str(wip_blend), link=False) as (data_from, data_to):
        if obj_name not in data_from.objects:
            raise RuntimeError(f"Object {obj_name} not found in {wip_blend}")
        data_to.objects = [obj_name]

    new_obj = data_to.objects[0]
    if new_obj is None:
        raise RuntimeError(f"Failed to append {obj_name} from {wip_blend}")
    bpy.context.scene.collection.objects.link(new_obj)
    new_obj.name = obj_name
    new_obj.data.name = obj_name
    for m in new_obj.data.materials:
        if m is not None and re.search(r"\.\d{3}$", m.name):
            base_m = re.sub(r"\.\d{3}$", "", m.name)
            if base_m not in bpy.data.materials:
                m.name = base_m

    for extra in [o for o in bpy.data.objects if o.type == "ARMATURE" and o != arm]:
        bpy.data.objects.remove(extra, do_unlink=True)

    z_min, z_max = _bind_to_root_world_safe(new_obj, arm)
    arm_mod = next((m for m in new_obj.modifiers if m.type == "ARMATURE"), None) or new_obj.modifiers.new("Armature", "ARMATURE")
    arm_mod.object = arm
    arm_mod.use_deform_preserve_volume = False

    prefix = f"SK_{gender}_"
    all_garments = [o for o in bpy.data.objects if o.type == "MESH" and o.name.startswith(prefix)]
    for g in all_garments:
        _reset_export_state(g)
    _purge_orphans()
    master_blend.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=str(master_blend))

    modular: dict[str, Any] = {"skipped": True}
    addon_dir = Path(os.environ.get("APPDATA", "")) / "Blender Foundation" / "Blender" / "5.2" / "scripts" / "addons"
    if addon_dir.is_dir():
        if str(addon_dir) not in sys.path:
            sys.path.insert(0, str(addon_dir))
        try:
            from murim_auto_tailor import qa_modular_uv

            mrep = qa_modular_uv.audit_modular_clothing_standard(all_garments, arm, [body], run_swap_tests=True)
            modular = {
                "pass": mrep.get("pass"),
                "slot_failures": [f for f in mrep.get("failures", []) if slot in f],
                "all_failures": mrep.get("failures", []),
            }
        except Exception as exc:
            modular = {"skipped": True, "error": str(exc)}

    return {
        "master_blend": str(master_blend), "created_new": created_new, "object": new_obj.name,
        "tris": sum(len(p.vertices) - 2 for p in new_obj.data.polygons),
        "world_z_cm": [round(z_min * 100.0, 2), round(z_max * 100.0, 2)],
        "materials": [m.name for m in new_obj.data.materials if m],
        "color_attrs": [a.name for a in new_obj.data.color_attributes],
        "garments_in_master": sorted(g.name for g in all_garments),
        "modular_check": modular,
    }


def export_slot_fbx(master_blend: Path, obj_name: str, out_fbx: Path) -> dict[str, Any]:
    import bpy

    bpy.ops.wm.open_mainfile(filepath=str(master_blend))
    arm = bpy.data.objects.get("root") or next((o for o in bpy.data.objects if o.type == "ARMATURE"), None)
    obj = bpy.data.objects.get(obj_name)
    if arm is None or obj is None:
        raise RuntimeError(f"Cannot export {obj_name}: missing armature or mesh in {master_blend}")

    _reset_export_state(obj)
    obj.hide_viewport, arm.hide_viewport = False, False
    bpy.ops.object.select_all(action="DESELECT")
    arm.select_set(True)
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj

    out_fbx.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.export_scene.fbx(
        filepath=str(out_fbx), use_selection=True, object_types={"ARMATURE", "MESH"},
        apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE", axis_forward="-Z", axis_up="Y",
        mesh_smooth_type="FACE", use_mesh_modifiers=True, use_triangles=True, use_tspace=True,
        add_leaf_bones=False, use_armature_deform_only=False, primary_bone_axis="Y", secondary_bone_axis="X",
        armature_nodetype="NULL", bake_anim=False,
    )

    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(out_fbx))
    imp_arm = next((o for o in bpy.context.scene.objects if o.type == "ARMATURE"), None)
    imp_mesh = next((o for o in bpy.context.scene.objects if o.type == "MESH"), None)
    wzs = [(imp_mesh.matrix_world @ v.co).z for v in imp_mesh.data.vertices] if imp_mesh else [0.0]
    sk_names = [k.name for k in imp_mesh.data.shape_keys.key_blocks] if (imp_mesh and imp_mesh.data.shape_keys) else []
    forbidden = [k for k in sk_names if k.startswith("Body")]
    z_ok = 0.05 < max(wzs) < 2.25
    return {
        "fbx": str(out_fbx), "bytes": out_fbx.stat().st_size,
        "bones": len(imp_arm.data.bones) if imp_arm else 0,
        "tris": sum(len(p.vertices) - 2 for p in imp_mesh.data.polygons) if imp_mesh else 0,
        "reimport_world_z_cm": [round(min(wzs) * 100.0, 2), round(max(wzs) * 100.0, 2)],
        "materials": [m.name for m in imp_mesh.data.materials if m] if imp_mesh else [],
        "color_attrs": [a.name for a in imp_mesh.data.color_attributes] if imp_mesh else [],
        "forbidden_body_morphs": forbidden,
        "pass": (imp_arm is not None and len(imp_arm.data.bones) == 92 and imp_mesh is not None and not forbidden and z_ok),
    }


def export_feet_clipvol(
    master_blend: Path, obj_name: str, gender: str, out_fbx: Path, garment_fbx: Path, inset_cm: float
) -> dict[str, Any]:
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


def main() -> None:
    args = _parse_args()
    root, cfg = _find_project_root()
    raw_root = root / cfg.get("raw_assets_root_rel", "RawAssets")
    outfit_dir = raw_root / "03_Outfits" / args.set_name
    obj_name = f"SK_{args.gender}_{args.slot}_{args.set_name}"
    wip_blend = Path(args.wip_blend).resolve()
    master_blend = Path(args.master_blend).resolve() if args.master_blend else (outfit_dir / "source" / f"{_camel_to_snake(args.set_name)}_{args.gender.lower()}.blend")
    template_blend = raw_root / "02_Templates" / f"Outfit_Template_{args.gender}.blend"
    out_fbx = outfit_dir / "exports" / f"{obj_name}.fbx"
    out_clipvol = outfit_dir / "exports" / "ClipVolumes" / f"SM_ClipVol_{args.set_name}_Under{args.slot}_{args.gender}.fbx"

    if args.dry_run:
        print("PIPELINE_RESULT:" + json.dumps({"ok": True, "dry_run": True, "object": obj_name, "master_blend": str(master_blend), "out_fbx": str(out_fbx), "out_clipvol": str(out_clipvol)}))
        return
    if not wip_blend.is_file():
        raise FileNotFoundError(f"WIP blend not found: {wip_blend}")

    promo = promote_slot(wip_blend, master_blend, template_blend, obj_name, args.gender, args.slot)
    fbx_res = export_slot_fbx(master_blend, obj_name, out_fbx) if args.export_fbx else None
    cv_res = None
    if args.export_clipvol:
        if args.slot != "Feet":
            raise NotImplementedError("Auto ClipVol export currently supports Feet; use generate_clip_volumes.py for other slots.")
        if not out_fbx.is_file():
            raise RuntimeError("--export-clipvol requires --export-fbx (or existing garment FBX).")
        cv_res = export_feet_clipvol(master_blend, obj_name, args.gender, out_clipvol, out_fbx, args.clipvol_inset_cm)

    ok = (fbx_res is None or fbx_res["pass"]) and (cv_res is None or cv_res["pass"])
    wip_cleaned = False
    if ok and args.cleanup_wip and wip_blend.is_file():
        wip_blend.unlink()
        wip_cleaned = True
        if wip_blend.parent.name == "_wip" and not any(wip_blend.parent.iterdir()):
            wip_blend.parent.rmdir()

    print("PIPELINE_RESULT:" + json.dumps({"ok": ok, "stage": "promote_fitted_slot", "promotion": promo, "fbx": fbx_res, "clipvol": cv_res, "wip_cleaned": wip_cleaned}))
    if not ok:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
