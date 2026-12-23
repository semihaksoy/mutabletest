"""UE 5.9 Editor-side asset importer for general outfits (Textures, MIs, 3-LOD SkeletalMeshes, bound Chaos Cloth, ClipVolumes).
Imported and executed inside Unreal Engine 5.9 Python by export_outfit_to_ue5.py.
Exports: import_outfit_assets.
"""
from __future__ import annotations

import asyncio
import importlib
from typing import Any

SHARED_DEST = "/Game/MurimSim/Outfits/Shared"


def _make_skel_task(fbx_path: str, dest_path: str, asset_name: str, skel: Any) -> Any:
    import unreal

    task = unreal.AssetImportTask()
    task.filename = fbx_path
    task.destination_path = dest_path
    task.destination_name = asset_name
    task.replace_existing = True
    task.replace_existing_settings = False
    task.automated = True
    task.save = False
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
    task.options = opts
    return task


def _make_static_task(fbx_path: str, dest_path: str, asset_name: str) -> Any:
    import unreal

    task = unreal.AssetImportTask()
    task.filename = fbx_path
    task.destination_path = dest_path
    task.destination_name = asset_name
    task.replace_existing = True
    task.automated = True
    task.save = False
    opts = unreal.FbxImportUI()
    opts.set_editor_property("import_mesh", True)
    opts.set_editor_property("import_textures", False)
    opts.set_editor_property("import_materials", False)
    opts.set_editor_property("import_as_skeletal", False)
    opts.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    task.options = opts
    return task


def _make_tex_task(src_path: str, dest_path: str, asset_name: str) -> Any:
    import unreal

    task = unreal.AssetImportTask()
    task.filename = src_path
    task.destination_path = dest_path
    task.destination_name = asset_name
    task.replace_existing = True
    task.automated = True
    task.save = False
    return task


def _enforce_texture_settings(tex: Any, kind: str, max_sz: int) -> None:
    import unreal

    if kind == "N":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("flip_green_channel", False)
    elif kind == "UtilMask":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_BC7)
        tex.set_editor_property("srgb", False)
    elif kind in ("ORM", "TintMask"):
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        tex.set_editor_property("srgb", False)
    else:
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
        tex.set_editor_property("srgb", True)
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
    tex.set_editor_property("never_stream", False)
    tex.set_editor_property("max_texture_size", int(max_sz))
    unreal.EditorAssetLibrary.save_loaded_asset(tex, only_if_is_dirty=False)


def _setup_and_bind_torso_cloth(sm: Any, sm_sub: Any, name: str, is_f: bool, pa_m: Any, ovr: dict[str, float]) -> dict[str, Any]:
    import unreal

    pa = None if is_f else pa_m
    sm.set_editor_property("physics_asset", pa)
    want_cloth = f"Cloth_{name}"

    # Remove stale / duplicate cloth entries before creating and binding one clean cloth asset
    for c in list(sm.get_editor_property("mesh_clothing_assets")):
        try:
            sm_sub.remove_clothing_data(sm, c.get_name())
        except Exception:
            pass

    bounds = sm.get_bounds()
    z_min = float(bounds.origin.z - bounds.box_extent.z)
    pin_z = float(ovr.get("pin_z") or 0.0) or (78.5 if is_f else 84.0)
    swing_z = float(ovr.get("swing_z") or 0.0) or max(z_min + 0.5, 30.0 if is_f else 32.0)

    created = bool(
        unreal.MurimMutableTestLibrary.setup_skirt_chaos_cloth(sm, 1, want_cloth, pa, pin_z, swing_z, 15.0, 1.6)
    )
    bind_err = sm_sub.bind_clothing_data_to_section(sm, want_cloth, 0, 1, 0) if created else "setup_failed"
    using = bool(sm.is_section_using_cloth(1, True))
    return {"created": created, "cloth": want_cloth, "bind_err": str(bind_err or ""), "bound": using, "pin_z": pin_z, "swing_z": round(swing_z, 2)}


async def import_outfit_assets(plan: dict[str, Any]) -> dict[str, Any]:
    """Import textures, ClipVolumes, SkeletalMeshes, create/update MIs + 3-LODs + bound Chaos Cloth."""
    import unreal
    import setup_outfit_material_presets as presets_mod

    importlib.reload(presets_mod)
    outfit = plan["outfit"]
    mesh_dest = f"/Game/MurimSim/Outfits/{outfit}/Meshes"
    cv_dest = f"/Game/MurimSim/Outfits/{outfit}/Masks/ClipVolumes"
    tex_dest = f"/Game/MurimSim/Outfits/{outfit}/Textures"
    mat_dest = f"/Game/MurimSim/Outfits/{outfit}/Materials"

    skel = unreal.load_asset(plan["skeleton"])
    pa_m = unreal.load_asset(plan["physics_asset_m"])
    master_mat = unreal.load_asset(plan["master_material"])
    if not skel or not master_mat:
        raise RuntimeError(f"Missing skeleton ({plan['skeleton']}) or master material ({plan['master_material']})")

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    sm_sub = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
    mel = unreal.MaterialEditingLibrary

    # 1. Batch import Textures, ClipVolumes, SkeletalMeshes
    tasks = [_make_tex_task(t["src"], tex_dest, t["name"]) for t in plan["textures"]]
    tasks += [_make_static_task(c["src"], cv_dest, c["name"]) for c in plan["clipvols"]]
    tasks += [_make_skel_task(m["src"], mesh_dest, m["name"], skel) for m in plan["meshes"]]
    if tasks:
        asset_tools.import_asset_tasks(tasks)
        await asyncio.sleep(0.8)

    # 2. Enforce Texture compression/sRGB/mipmap/streaming/MaxTextureSize
    tex_ok = []
    for item in plan["textures"]:
        tx = unreal.load_asset(f"{tex_dest}/{item['name']}")
        if tx:
            _enforce_texture_settings(tx, item["kind"], item["max_size"])
            tex_ok.append(item["name"])

    # 3. Create or update MI_<Outfit>_<Slot> (Full PBR or Tier-1 Hybrid) & apply outfit_material_presets.json
    tex_bc_fb = unreal.load_asset(f"{SHARED_DEST}/T_Shared_Neutral_BC")
    tex_mk_fb = unreal.load_asset(f"{SHARED_DEST}/T_Shared_Neutral_Masks")
    mi_factory = unreal.MaterialInstanceConstantFactoryNew()
    tier1_set = set(plan["tier1_slots"])
    mis_ok = []

    for slot in plan["slots"]:
        mi_name = f"MI_{outfit}_{slot}"
        mi_path = f"{mat_dest}/{mi_name}"
        mi = unreal.load_asset(mi_path) or asset_tools.create_asset(mi_name, mat_dest, unreal.MaterialInstanceConstant, mi_factory)
        mi.set_editor_property("parent", master_mat)
        mel.set_material_instance_scalar_parameter_value(mi, "DyeStrength", 0.0)
        mel.set_material_instance_scalar_parameter_value(mi, "UseMaterialPresets", 1.0)
        tx_n = unreal.load_asset(f"{tex_dest}/T_{outfit}_{slot}_N")
        if tx_n:
            mel.set_material_instance_texture_parameter_value(mi, "NormalTex", tx_n)
        if slot in tier1_set:
            mel.set_material_instance_scalar_parameter_value(mi, "UseTier1Mask", 1.0)
            tx_u = unreal.load_asset(f"{tex_dest}/T_{outfit}_{slot}_UtilMask")
            if tx_u:
                mel.set_material_instance_texture_parameter_value(mi, "UtilMaskTex", tx_u)
            if tex_bc_fb:
                mel.set_material_instance_texture_parameter_value(mi, "BaseColorTex", tex_bc_fb)
            if tex_mk_fb:
                mel.set_material_instance_texture_parameter_value(mi, "ORMTex", tex_mk_fb)
                mel.set_material_instance_texture_parameter_value(mi, "TintMask", tex_mk_fb)
            cols = ((plan.get("tier1_defaults") or {}).get(slot) or {}).get("colors") or {}
            for ch in ("R", "G", "B"):
                col = cols.get(ch)
                if col and len(col) >= 3:
                    mel.set_material_instance_vector_parameter_value(
                        mi, f"Tier1Color_{ch}", unreal.LinearColor(float(col[0]), float(col[1]), float(col[2]), 1.0)
                    )
        else:
            mel.set_material_instance_scalar_parameter_value(mi, "UseTier1Mask", 0.0)
            for pname, suf in (("BaseColorTex", "BC"), ("ORMTex", "ORM"), ("TintMask", "TintMask")):
                tx = unreal.load_asset(f"{tex_dest}/T_{outfit}_{slot}_{suf}")
                if tx:
                    mel.set_material_instance_texture_parameter_value(mi, pname, tx)
        mel.update_material_instance(mi)
        unreal.EditorAssetLibrary.save_loaded_asset(mi, only_if_is_dirty=False)
        mis_ok.append(mi_path)

    presets_res = presets_mod.apply_outfit_presets_in_unreal(plan["root"], outfit, None)

    # 4. Bind MIs, build 3-LOD chains (1.0 / 0.25 / 0.125), setup & bind Chaos Cloth on Torso section 1
    meshes_meta: dict[str, Any] = {}
    for item in plan["meshes"]:
        name, g_tok, slot = item["name"], item["gender"], item["slot"]
        sm = unreal.load_asset(f"{mesh_dest}/{name}")
        if not sm:
            continue
        mi = unreal.load_asset(f"{mat_dest}/MI_{outfit}_{slot}")
        cur_mats = list(sm.get_editor_property("materials"))
        for mslot in cur_mats:
            if mi:
                mslot.material_interface = mi
        sm.set_editor_property("materials", cur_mats)

        morphs = [m.get_name() for m in sm.get_editor_property("morph_targets")]
        remap_flag = ",bRemapMorphTargets=True" if morphs else ""
        if sm_sub.get_lod_count(sm) < 3:
            sm_sub.regenerate_lod(sm, 3, True)
        sm_sub.set_lod_properties(sm, 1, {"ScreenSize": "(Default=0.500000)", "ReductionSettings": f"(NumOfTrianglesPercentage=0.250000{remap_flag})"})
        sm_sub.set_lod_properties(sm, 2, {"ScreenSize": "(Default=0.250000)", "ReductionSettings": f"(NumOfTrianglesPercentage=0.125000,MaxDeviationPercentage=0.750000{remap_flag})"})
        sm_sub.regenerate_lod(sm, 3, False)

        cloth_info = None
        if slot == "Torso" and len(cur_mats) >= 2:
            ovr = (plan.get("cloth_z_override") or {}).get(g_tok) or {}
            cloth_info = _setup_and_bind_torso_cloth(sm, sm_sub, name, g_tok == "F", pa_m, ovr)

        unreal.EditorAssetLibrary.save_loaded_asset(sm, only_if_is_dirty=False)
        meshes_meta[name] = {
            "gender": g_tok, "slot": slot, "lods": int(sm_sub.get_lod_count(sm)),
            "sections": len(cur_mats), "morphs": morphs, "cloth": cloth_info,
        }

    clipvols_ok = []
    for item in plan["clipvols"]:
        c = unreal.load_asset(f"{cv_dest}/{item['name']}")
        if c:
            unreal.EditorAssetLibrary.save_loaded_asset(c, only_if_is_dirty=False)
            clipvols_ok.append(item["name"])

    return {
        "ok": True, "meshes": meshes_meta, "clipvols": clipvols_ok,
        "textures": len(tex_ok), "mis": mis_ok, "presets": presets_res,
    }
