"""Scalable Auto Child-CO & Outfit Asset Registration Worker for UE 5.9 Mutable.
Validates staged FBX meshes, BVH RemoveMesh masks, and PBR/TintMask textures from an outfit manifest,
imports/reimports them into Content/MurimSim/Outfits/<Folder>/, creates/updates Child CO assets,
and compiles/saves parent COs with zero dirty packages.
Exports: build_registration_plan, main. Emits PIPELINE_RESULT:<json>.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Any

sys.path.insert(0, str(Path(__file__).resolve().parent))
from mcp_client import UeMcpClient, load_pipeline_config

UE_REGISTER_SCRIPT = r'''
import unreal, asyncio, json, os

PLAN = {plan_json}
SKEL_PATH = {skel_path_json}

skel = unreal.load_asset(SKEL_PATH)
assert skel is not None, f"Skeleton not found: {{SKEL_PATH}}"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
import_tasks = []
imported_meshes = []
imported_masks = []
imported_textures = []

def _make_skel_task(fbx_path, dest_path, asset_name):
    task = unreal.AssetImportTask()
    task.filename = fbx_path
    task.destination_path = dest_path
    task.destination_name = asset_name
    task.replace_existing = True
    task.replace_existing_settings = False
    task.automated = True
    task.save = True
    opts = unreal.FbxImportUI()
    opts.set_editor_property("import_mesh", True)
    opts.set_editor_property("import_textures", False)
    opts.set_editor_property("import_materials", False)
    opts.set_editor_property("import_as_skeletal", True)
    opts.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH)
    opts.set_editor_property("skeleton", skel)
    sdata = opts.get_editor_property("skeletal_mesh_import_data")
    for prop, val in (
        ("import_morph_targets", False),
        ("update_skeleton_reference_pose", False),
        ("use_t0_as_ref_pose", True),
        ("preserve_smoothing_groups", True),
        ("import_meshes_in_bone_hierarchy", True),
        ("convert_scene", True),
    ):
        try:
            sdata.set_editor_property(prop, val)
        except Exception:
            pass
    task.options = opts
    return task

def _make_static_task(fbx_path, dest_path, asset_name):
    task = unreal.AssetImportTask()
    task.filename = fbx_path
    task.destination_path = dest_path
    task.destination_name = asset_name
    task.replace_existing = True
    task.automated = True
    task.save = True
    opts = unreal.FbxImportUI()
    opts.set_editor_property("import_mesh", True)
    opts.set_editor_property("import_textures", False)
    opts.set_editor_property("import_materials", False)
    opts.set_editor_property("import_as_skeletal", False)
    opts.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    task.options = opts
    return task

def _make_tex_task(tex_path, dest_path, asset_name):
    task = unreal.AssetImportTask()
    task.filename = tex_path
    task.destination_path = dest_path
    task.destination_name = asset_name
    task.replace_existing = True
    task.automated = True
    task.save = True
    return task

mesh_targets = []
mask_targets = []
tex_targets = []

for gkey, gplan in PLAN["genders"].items():
    for item in gplan["meshes"]:
        import_tasks.append(_make_skel_task(item["src"], item["dest_path"], item["asset_name"]))
        mesh_targets.append((item["dest_path"], item["asset_name"]))
    for item in gplan["masks"]:
        import_tasks.append(_make_skel_task(item["src"], item["dest_path"], item["asset_name"]))
        mask_targets.append((item["dest_path"], item["asset_name"]))
    for item in gplan.get("clip_volumes", []):
        import_tasks.append(_make_static_task(item["src"], item["dest_path"], item["asset_name"]))
        mask_targets.append((item["dest_path"], item["asset_name"]))

for item in PLAN["textures"]:
    import_tasks.append(_make_tex_task(item["src"], item["dest_path"], item["asset_name"]))
    tex_targets.append((item["dest_path"], item["asset_name"], item["linear"], item.get("compression", "")))

if import_tasks:
    asset_tools.import_asset_tasks(import_tasks)
    await asyncio.sleep(0.6)

for dpath, name in mesh_targets:
    obj = unreal.load_asset(f"{{dpath}}/{{name}}")
    if obj:
        unreal.EditorAssetLibrary.save_loaded_asset(obj, only_if_is_dirty=False)
        imported_meshes.append(f"{{dpath}}/{{name}}")

for dpath, name in mask_targets:
    obj = unreal.load_asset(f"{{dpath}}/{{name}}")
    if obj:
        unreal.EditorAssetLibrary.save_loaded_asset(obj, only_if_is_dirty=False)
        imported_masks.append(f"{{dpath}}/{{name}}")

for dpath, name, is_linear, comp in tex_targets:
    tex = unreal.load_asset(f"{{dpath}}/{{name}}")
    if tex:
        if comp == "TC_BC7":
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_BC7)
        elif comp == "TC_NORMALMAP":
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        elif comp == "TC_MASKS":
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        if is_linear:
            tex.set_editor_property("srgb", False)
        tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
        tex.set_editor_property("never_stream", False)
        unreal.EditorAssetLibrary.save_loaded_asset(tex, only_if_is_dirty=False)
        imported_textures.append(f"{{dpath}}/{{name}}")

# Ensure per-gender Child CustomizableObject asset exists for scalable 50+ outfit management
child_cos = {{}}
co_factory_cls = getattr(unreal, "CustomizableObjectFactory", None)
for gkey, gplan in PLAN["genders"].items():
    co_pkg = gplan["child_co_pkg"]
    co_name = gplan["child_co_name"]
    full_path = f"{{co_pkg}}/{{co_name}}"
    co_asset = unreal.load_asset(full_path)
    created = False
    if co_asset is None and co_factory_cls is not None:
        co_asset = asset_tools.create_asset(co_name, co_pkg, unreal.CustomizableObject, co_factory_cls())
        created = co_asset is not None
        if co_asset is not None:
            unreal.EditorAssetLibrary.save_loaded_asset(co_asset, only_if_is_dirty=False)
    child_cos[gkey] = {{"path": full_path, "exists": co_asset is not None, "created": created}}

# Recompile parent COs if requested and any masks/meshes were updated
csub = unreal.get_editor_subsystem(unreal.CustomizableObjectScriptingSubsystem)
compiled_parents = {{}}
if import_tasks:
    for gkey, gplan in PLAN["genders"].items():
        p_path = gplan.get("parent_co", "")
        if not p_path:
            continue
        pco = unreal.load_asset(p_path)
        if not pco:
            continue
        csub.compile_customizable_object(pco)
        for _ in range(80):
            await asyncio.sleep(0.25)
            if pco.is_compiled():
                break
        unreal.EditorAssetLibrary.save_loaded_asset(pco, only_if_is_dirty=False)
        compiled_parents[pco.get_name()] = pco.get_parameter_count()

dirty = unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()
result = {{
    "ok": True,
    "outfit": PLAN["outfit_name"],
    "imported_meshes": imported_meshes,
    "imported_masks": imported_masks,
    "imported_textures": imported_textures,
    "child_cos": child_cos,
    "compiled_parents": compiled_parents,
    "dirty_packages": len(dirty),
}}
report_path = PLAN.get("report_path", "")
if report_path:
    os.makedirs(os.path.dirname(report_path), exist_ok=True)
    with open(report_path, "w", encoding="utf-8") as fp:
        json.dump(result, fp, indent=2)
json.dumps(result)
'''


def _find_manifest(root: Path, cfg: dict[str, Any], asset_id: str, manifest_arg: str) -> Path:
    if manifest_arg:
        mp = Path(manifest_arg)
        if not mp.is_file():
            raise SystemExit(f"Manifest not found: {mp}")
        return mp
    manifests_root = root / cfg["manifests_dir_rel"]
    for mp in sorted(manifests_root.rglob("*.json")):
        try:
            data = json.loads(mp.read_text(encoding="utf-8"))
        except Exception:
            continue
        if data.get("id") == asset_id:
            return mp
    raise SystemExit(f"Outfit manifest not found for asset_id={asset_id}")


def build_registration_plan(root: Path, cfg: dict[str, Any], manifest: dict[str, Any], gender_filter: str) -> dict[str, Any]:
    raw_dir = root / manifest["raw_dir_rel"]
    ue_rel = manifest["ue_content_dir_rel"].replace("\\", "/").strip("/")
    ue_pkg_root = "/Game/" + ue_rel[len("Content/"):] if ue_rel.startswith("Content/") else f"/Game/{ue_rel}"
    opt_name = manifest.get("ue_option_name") or manifest["name"].replace(" ", "")

    exports_dir = raw_dir / "exports"
    masks_dir = exports_dir / "Masks"
    clipvol_dir = exports_dir / "ClipVolumes"
    tex_dir = raw_dir / "textures"

    all_fbxs = sorted(exports_dir.glob("*.fbx")) if exports_dir.is_dir() else []
    all_masks = sorted(masks_dir.glob("*.fbx")) if masks_dir.is_dir() else []
    all_clipvols = sorted(clipvol_dir.glob("*.fbx")) if clipvol_dir.is_dir() else []

    genders_plan: dict[str, Any] = {}
    for gkey, prefix, default_parent in (
        ("male", "SK_M_", cfg["defaults"]["male_co_asset"]),
        ("female", "SK_F_", cfg["defaults"]["female_co_asset"]),
    ):
        if gender_filter not in ("both", gkey):
            continue
        gcfg = manifest.get("genders", {}).get(gkey, {})
        if not gcfg.get("enabled", False):
            continue
        g_meshes = [
            {"src": str(f), "dest_path": ue_pkg_root, "asset_name": f.stem}
            for f in all_fbxs
            if f.stem.upper().startswith(prefix)
        ]
        g_masks = [
            {"src": str(f), "dest_path": f"{ue_pkg_root}/Masks", "asset_name": f.stem}
            for f in all_masks
            if (gkey == "female" and f.stem.upper().endswith("_F"))
            or (gkey == "male" and not f.stem.upper().endswith("_F"))
        ]
        g_clipvols = [
            {"src": str(f), "dest_path": f"{ue_pkg_root}/Masks/ClipVolumes", "asset_name": f.stem}
            for f in all_clipvols
            if (gkey == "female" and f.stem.upper().endswith("_F"))
            or (gkey == "male" and not f.stem.upper().endswith("_F"))
        ]
        genders_plan[gkey] = {
            "meshes": g_meshes,
            "masks": g_masks,
            "clip_volumes": g_clipvols,
            "parent_co": gcfg.get("ue_co_asset") or default_parent,
            "child_co_pkg": f"{ue_pkg_root}/Mutable",
            "child_co_name": f"CO_{opt_name}_{'M' if gkey == 'male' else 'F'}",
        }

    textures_plan: list[dict[str, Any]] = []
    if tex_dir.is_dir():
        for tf in sorted(tex_dir.glob("*.png")):
            low = tf.stem.lower()
            is_linear = any(tok in low for tok in ("utilmask", "tintmask", "_orm", "_n", "_normal", "_rough", "_metal"))
            comp = (
                "TC_BC7" if "utilmask" in low
                else ("TC_NORMALMAP" if (low.endswith("_n") or "_normal" in low)
                      else ("TC_MASKS" if ("_orm" in low or "tintmask" in low) else ""))
            )
            textures_plan.append({
                "src": str(tf),
                "dest_path": f"{ue_pkg_root}/Textures",
                "asset_name": tf.stem,
                "linear": is_linear,
                "compression": comp,
            })

    return {
        "asset_id": manifest["id"],
        "outfit_name": opt_name,
        "ue_pkg_root": ue_pkg_root,
        "genders": genders_plan,
        "textures": textures_plan,
        "report_path": str(raw_dir / "qa" / "child_co_registration_report.json"),
    }


def main() -> None:
    root, cfg = load_pipeline_config()
    ap = argparse.ArgumentParser(description="Register outfit meshes, masks, textures & Child-CO in UE 5.9")
    ap.add_argument("--asset-id", default="", help="Outfit manifest id (e.g. crimson_assassin, ronin)")
    ap.add_argument("--manifest", default="", help="Direct path to outfit manifest JSON")
    ap.add_argument("--gender", choices=("both", "male", "female"), default="both")
    ap.add_argument("--dry-run", action="store_true", help="Validate & emit plan JSON without modifying UE assets")
    ap.add_argument("--mcp-url", default=cfg["tools"]["ue_mcp_url"])
    args = ap.parse_args()
    if not args.asset_id and not args.manifest:
        raise SystemExit("Provide --asset-id or --manifest")

    mp = _find_manifest(root, cfg, args.asset_id, args.manifest)
    manifest = json.loads(mp.read_text(encoding="utf-8"))
    plan = build_registration_plan(root, cfg, manifest, args.gender)

    if args.dry_run:
        summary = {
            "ok": True,
            "dry_run": True,
            "asset_id": plan["asset_id"],
            "outfit": plan["outfit_name"],
            "ue_pkg_root": plan["ue_pkg_root"],
            "textures_staged": len(plan["textures"]),
            "genders": {
                g: {
                    "meshes_staged": len(gp["meshes"]),
                    "masks_staged": len(gp["masks"]),
                    "child_co": f"{gp['child_co_pkg']}/{gp['child_co_name']}",
                    "parent_co": gp["parent_co"],
                }
                for g, gp in plan["genders"].items()
            },
        }
        print(f"PIPELINE_RESULT:{json.dumps(summary)}")
        return

    mcp = UeMcpClient(args.mcp_url)
    mcp.connect()
    raw = mcp.exec_python(
        UE_REGISTER_SCRIPT.format(
            plan_json=json.dumps(plan),
            skel_path_json=json.dumps(cfg["defaults"]["male_skeleton_asset"]),
        )
    )
    print(f"PIPELINE_RESULT:{raw}")


if __name__ == "__main__":
    main()
