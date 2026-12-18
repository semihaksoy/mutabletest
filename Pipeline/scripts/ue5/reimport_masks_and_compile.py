"""Re-import 3D SM_ClipVol_* clip volumes & legacy BVH masks for an outfit set into UE 5.9 and recompile COs.
Exports: main. Emits PIPELINE_RESULT:<json>.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from mcp_client import UeMcpClient, load_pipeline_config

UE_SCRIPT = r'''
import unreal, asyncio, json

MASK_FILES = {mask_files_json}
CLIPVOL_FILES = {clipvol_files_json}
DEST_PATH = {dest_path_json}
CLIPVOL_DEST_PATH = {clipvol_dest_path_json}
SKEL_PATH = {skel_path_json}
CO_PATHS = {co_paths_json}

skel = unreal.load_asset(SKEL_PATH)
assert skel is not None, f"Skeleton not found: {{SKEL_PATH}}"

tasks = []
imported = []
imported_clipvols = []
for name, fbx_path in MASK_FILES:
    task = unreal.AssetImportTask()
    task.filename = fbx_path
    task.destination_path = DEST_PATH
    task.destination_name = name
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
    tasks.append(task)

for name, fbx_path in CLIPVOL_FILES:
    task = unreal.AssetImportTask()
    task.filename = fbx_path
    task.destination_path = CLIPVOL_DEST_PATH
    task.destination_name = name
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
    tasks.append(task)

if tasks:
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    await asyncio.sleep(0.5)
for name, _ in MASK_FILES:
    sm = unreal.load_asset(f"{{DEST_PATH}}/{{name}}")
    if sm:
        unreal.EditorAssetLibrary.save_loaded_asset(sm, only_if_is_dirty=False)
        imported.append(name)
for name, _ in CLIPVOL_FILES:
    cv = unreal.load_asset(f"{{CLIPVOL_DEST_PATH}}/{{name}}")
    if cv:
        unreal.EditorAssetLibrary.save_loaded_asset(cv, only_if_is_dirty=False)
        imported_clipvols.append(name)

csub = unreal.get_editor_subsystem(unreal.CustomizableObjectScriptingSubsystem)
compiled = {{}}
for co_path in CO_PATHS:
    co = unreal.load_asset(co_path)
    if not co:
        continue
    csub.compile_customizable_object(co)
    for _ in range(80):
        await asyncio.sleep(0.25)
        if co.is_compiled():
            break
    unreal.EditorAssetLibrary.save_loaded_asset(co, only_if_is_dirty=False)
    compiled[co.get_name()] = co.get_parameter_count()

json.dumps({{"ok": True, "imported_masks": imported, "imported_clipvols": imported_clipvols, "compiled_cos": compiled}})
'''


def main() -> None:
    root, cfg = load_pipeline_config()
    p = argparse.ArgumentParser()
    p.add_argument("--outfit", required=True, help="Outfit set folder name (e.g. CrimsonAssassin)")
    p.add_argument("--mcp-url", default=cfg["tools"]["ue_mcp_url"])
    args = p.parse_args()

    exports_dir = root / cfg["raw_assets_root_rel"] / "03_Outfits" / args.outfit / "exports"
    masks_dir = exports_dir / "Masks"
    clipvol_dir = exports_dir / "ClipVolumes"
    mask_files = [(f.stem, str(f)) for f in sorted(masks_dir.glob("*.fbx"))] if masks_dir.is_dir() else []
    clipvol_files = [(f.stem, str(f)) for f in sorted(clipvol_dir.glob("*.fbx"))] if clipvol_dir.is_dir() else []
    if not mask_files and not clipvol_files:
        raise SystemExit(f"No .fbx masks or ClipVolumes found under {exports_dir}")

    dest_path = f"/Game/MurimSim/Outfits/{args.outfit}/Masks"
    clipvol_dest_path = f"/Game/MurimSim/Outfits/{args.outfit}/Masks/ClipVolumes"
    co_paths = [cfg["defaults"]["male_co_asset"], cfg["defaults"]["female_co_asset"]]

    mcp = UeMcpClient(args.mcp_url)
    mcp.connect()
    raw = mcp.exec_python(
        UE_SCRIPT.format(
            mask_files_json=json.dumps(mask_files),
            clipvol_files_json=json.dumps(clipvol_files),
            dest_path_json=json.dumps(dest_path),
            clipvol_dest_path_json=json.dumps(clipvol_dest_path),
            skel_path_json=json.dumps(cfg["defaults"]["male_skeleton_asset"]),
            co_paths_json=json.dumps(co_paths),
        )
    )
    print(f"PIPELINE_RESULT:{raw}")


if __name__ == "__main__":
    main()
