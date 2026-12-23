"""Reimport refreshed M/F outfit FBXs, 3D ClipVolumes & textures, wire variation shader layers, and recompile COs.
Exports: main. Emits PIPELINE_RESULT:<json>.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from mcp_client import UeMcpClient, load_pipeline_config

UE_SYNC_SCRIPT = r'''
import unreal, asyncio, json, os, sys

CFG = {cfg_json}
sys.path.insert(0, CFG["scripts_ue5_dir"])
import setup_outfit_variation_layers

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
outfit = CFG["outfit"]
mesh_dest = f"/Game/MurimSim/Outfits/{{outfit}}/Meshes"
tex_dest = f"/Game/MurimSim/Outfits/{{outfit}}/Textures"
mat_dest = f"/Game/MurimSim/Outfits/{{outfit}}/Materials"
mask_dest = f"/Game/MurimSim/Outfits/{{outfit}}/Masks"
cv_dest = f"/Game/MurimSim/Outfits/{{outfit}}/Masks/ClipVolumes"

# 1. Capture existing Skeleton, Material Slots & PhysicsAsset before reimporting SkeletalMeshes
mesh_meta = {{}}
for name, _ in CFG["meshes"]:
    sm = unreal.load_asset(f"{{mesh_dest}}/{{name}}")
    if sm:
        mats = [m.material_interface for m in sm.get_editor_property("materials")]
        skel = sm.get_editor_property("skeleton")
        pa = sm.get_editor_property("physics_asset")
        mesh_meta[name] = {{"skeleton": skel, "materials": mats, "physics_asset": pa}}

default_skel = unreal.load_asset(CFG["default_skel"])
tasks = []

for name, fbx_path in CFG["meshes"]:
    meta = mesh_meta.get(name, {{}})
    skel = meta.get("skeleton") or default_skel
    t = unreal.AssetImportTask()
    t.filename = fbx_path
    t.destination_path = mesh_dest
    t.destination_name = name
    t.replace_existing = True
    t.replace_existing_settings = False
    t.automated = True
    t.save = False
    opts = unreal.FbxImportUI()
    opts.set_editor_property("import_mesh", True)
    opts.set_editor_property("import_textures", False)
    opts.set_editor_property("import_materials", False)
    opts.set_editor_property("import_as_skeletal", True)
    opts.set_editor_property("import_animations", False)
    opts.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH)
    opts.set_editor_property("skeleton", skel)
    sdata = opts.get_editor_property("skeletal_mesh_import_data")
    for k, v in (
        ("import_morph_targets", True),
        ("update_skeleton_reference_pose", False),
        ("use_t0_as_ref_pose", False),
        ("preserve_smoothing_groups", True),
        ("import_meshes_in_bone_hierarchy", True),
        ("convert_scene", True),
    ):
        try:
            sdata.set_editor_property(k, v)
        except Exception:
            pass
    t.options = opts
    tasks.append(t)

for name, fbx_path in CFG["masks"]:
    is_f = name.endswith("_F")
    skel = (mesh_meta.get(f"SK_F_Torso_{{outfit}}", {{}}).get("skeleton") if is_f else default_skel) or default_skel
    t = unreal.AssetImportTask()
    t.filename = fbx_path
    t.destination_path = mask_dest
    t.destination_name = name
    t.replace_existing = True
    t.replace_existing_settings = False
    t.automated = True
    t.save = False
    opts = unreal.FbxImportUI()
    opts.set_editor_property("import_mesh", True)
    opts.set_editor_property("import_textures", False)
    opts.set_editor_property("import_materials", False)
    opts.set_editor_property("import_as_skeletal", True)
    opts.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH)
    opts.set_editor_property("skeleton", skel)
    t.options = opts
    tasks.append(t)

for name, fbx_path in CFG["clipvols"]:
    t = unreal.AssetImportTask()
    t.filename = fbx_path
    t.destination_path = cv_dest
    t.destination_name = name
    t.replace_existing = True
    t.automated = True
    t.save = False
    opts = unreal.FbxImportUI()
    opts.set_editor_property("import_mesh", True)
    opts.set_editor_property("import_textures", False)
    opts.set_editor_property("import_materials", False)
    opts.set_editor_property("import_as_skeletal", False)
    opts.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    t.options = opts
    tasks.append(t)

for item in CFG["textures"]:
    t = unreal.AssetImportTask()
    t.filename = item["src"]
    t.destination_path = tex_dest
    t.destination_name = item["name"]
    t.replace_existing = True
    t.automated = True
    t.save = False
    tasks.append(t)

if tasks:
    asset_tools.import_asset_tasks(tasks)
    await asyncio.sleep(0.8)

# 2. Enforce Texture compression/sRGB/mipmap/MaxTextureSize budgets & save
tex_ok = []
for item in CFG["textures"]:
    tx = unreal.load_asset(f"{{tex_dest}}/{{item['name']}}")
    if not tx:
        continue
    kind = item["kind"]
    if kind == "N":
        tx.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tx.set_editor_property("srgb", False)
    elif kind == "UtilMask":
        tx.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_BC7)
        tx.set_editor_property("srgb", False)
    elif kind in ("ORM", "TintMask"):
        tx.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        tx.set_editor_property("srgb", False)
    else:
        tx.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
        tx.set_editor_property("srgb", True)
    tx.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
    tx.set_editor_property("never_stream", False)
    tx.set_editor_property("max_texture_size", int(item["max_size"]))
    unreal.EditorAssetLibrary.save_loaded_asset(tx, only_if_is_dirty=False)
    tex_ok.append(item["name"])

# 3. Restore MI_CrimsonAssassin_<Slot> bindings, PhysicsAsset & rebind Chaos Cloth on Torso section 1
mesh_ok = []
cloth_ok = {{}}
for name, _ in CFG["meshes"]:
    sm = unreal.load_asset(f"{{mesh_dest}}/{{name}}")
    if not sm:
        continue
    slot_tok = name.split("_")[2] if len(name.split("_")) >= 3 else ""
    mi = unreal.load_asset(f"{{mat_dest}}/MI_{{outfit}}_{{slot_tok}}")
    cur_mats = list(sm.get_editor_property("materials"))
    meta = mesh_meta.get(name, {{}})
    prev_mats = meta.get("materials") or []
    changed_m = False
    for idx, slot in enumerate(cur_mats):
        target_mi = (prev_mats[idx] if idx < len(prev_mats) and prev_mats[idx] else mi)
        if target_mi and slot.material_interface != target_mi:
            slot.material_interface = target_mi
            changed_m = True
    if changed_m:
        sm.set_editor_property("materials", cur_mats)
    if meta.get("physics_asset") and not sm.get_editor_property("physics_asset"):
        sm.set_editor_property("physics_asset", meta["physics_asset"])

    if slot_tok == "Torso" and len(cur_mats) >= 2:
        is_f = name.startswith("SK_F_")
        pin_z = 78.5 if is_f else 84.0
        swing_z = 30.0 if is_f else 32.0
        pa = sm.get_editor_property("physics_asset")
        sm_sub = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
        want_cloth = f"Cloth_{{name}}"
        for c in list(sm.get_editor_property("mesh_clothing_assets")):
            try:
                sm_sub.remove_clothing_data(sm, c.get_name())
            except Exception:
                pass
        c_ok = unreal.MurimMutableTestLibrary.setup_skirt_chaos_cloth(
            sm, 1, want_cloth, pa, pin_z, swing_z, 15.0, 1.6
        )
        if c_ok:
            sm_sub.bind_clothing_data_to_section(sm, want_cloth, 0, 1, 0)
        cloth_ok[name] = bool(c_ok) and bool(sm.is_section_using_cloth(1, True))

    unreal.EditorAssetLibrary.save_loaded_asset(sm, only_if_is_dirty=False)
    mesh_ok.append(name)

for name, _ in CFG["masks"]:
    m = unreal.load_asset(f"{{mask_dest}}/{{name}}")
    if m:
        unreal.EditorAssetLibrary.save_loaded_asset(m, only_if_is_dirty=False)
for name, _ in CFG["clipvols"]:
    c = unreal.load_asset(f"{{cv_dest}}/{{name}}")
    if c:
        unreal.EditorAssetLibrary.save_loaded_asset(c, only_if_is_dirty=False)

# 4. Wire M_MurimOutfit_PBR variation layers additively
shader_res = setup_outfit_variation_layers.run_in_unreal()

# 5. Wire Upper/Lower slot dye split + variation params onto CO_MurimBase_Male & Female and compile
co_res = {{}}
for co_path in CFG["co_paths"]:
    co = unreal.load_asset(co_path)
    if not co:
        continue
    wired = unreal.MurimMutableTestLibrary.wire_outfit_variation_params_on_co(co, True)
    co_res[co.get_name()] = {{"wired": bool(wired), "compiled": bool(co.is_compiled()), "params": int(co.get_parameter_count())}}

dirty = unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()
json.dumps({{
    "ok": bool(shader_res.get("ok")) and all(v["wired"] and v["compiled"] for v in co_res.values()),
    "meshes": mesh_ok,
    "textures": len(tex_ok),
    "cloth_setup": cloth_ok,
    "shader": shader_res,
    "cos": co_res,
    "dirty_packages": len(dirty),
}})
'''


def main() -> None:
    root, cfg = load_pipeline_config()
    p = argparse.ArgumentParser()
    p.add_argument("--outfit", default="CrimsonAssassin")
    p.add_argument("--mcp-url", default=cfg["tools"]["ue_mcp_url"])
    args = p.parse_args()

    raw_outfit = root / cfg["raw_assets_root_rel"] / "03_Outfits" / args.outfit
    exp_dir = raw_outfit / "exports"
    tex_dir = raw_outfit / "textures"

    meshes = [(f.stem, str(f)) for f in sorted(exp_dir.glob("SK_*.fbx"))]
    masks = [(f.stem, str(f)) for f in sorted((exp_dir / "Masks").glob("*.fbx"))] if (exp_dir / "Masks").is_dir() else []
    clipvols = [(f.stem, str(f)) for f in sorted((exp_dir / "ClipVolumes").glob("*.fbx"))] if (exp_dir / "ClipVolumes").is_dir() else []

    all_pngs = sorted(tex_dir.glob("T_*.png"))
    tier1_slots = {f.stem.split("_")[2] for f in all_pngs if len(f.stem.split("_")) >= 4 and f.stem.endswith("_UtilMask")}
    textures = []
    for f in all_pngs:
        parts = f.stem.split("_")
        slot_tok = parts[2] if len(parts) >= 4 else ""
        kind = parts[-1]
        if slot_tok in tier1_slots:
            max_sz = 512 if slot_tok in ("Hands", "Feet") else 1024
        else:
            max_sz = 1024 if slot_tok in ("Hands", "Feet") else 2048
        textures.append({"name": f.stem, "src": str(f), "kind": kind, "max_size": max_sz})

    payload = {
        "outfit": args.outfit,
        "scripts_ue5_dir": str(Path(__file__).resolve().parent),
        "default_skel": cfg["defaults"]["male_skeleton_asset"],
        "co_paths": [cfg["defaults"]["male_co_asset"], cfg["defaults"]["female_co_asset"]],
        "meshes": meshes,
        "masks": masks,
        "clipvols": clipvols,
        "textures": textures,
    }
    mcp = UeMcpClient(args.mcp_url)
    mcp.connect()
    raw = mcp.exec_python(UE_SYNC_SCRIPT.format(cfg_json=json.dumps(payload)))
    print(f"PIPELINE_RESULT:{raw}")


if __name__ == "__main__":
    raise SystemExit(main())
