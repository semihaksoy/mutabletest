"""Idempotent, strictly additive UE 5.9 setup for shared 512px Detail Normals & Specular on M_MurimOutfit_PBR.
Exports: main, run_in_unreal
"""
from __future__ import annotations

import json
import os
import sys
from pathlib import Path
from typing import Any

MAT_PATH = "/Game/MurimSim/Outfits/CrimsonAssassin/Materials/M_MurimOutfit_PBR"
SHARED_DEST = "/Game/MurimSim/Outfits/Shared"


def _find_project_root() -> Path:
    here = Path(__file__).resolve()
    for p in (here.parent, *here.parents):
        if (p / "Pipeline" / "pipeline_config.json").is_file():
            return p
    return Path(r"C:\Projects\MutableSample")


def _import_normal_512(src_png: Path, dest_pkg: str, asset_name: str) -> Any:
    import unreal

    full_path = f"{dest_pkg}/{asset_name}"
    task = unreal.AssetImportTask()
    task.set_editor_property("automated", True)
    task.set_editor_property("destination_name", asset_name)
    task.set_editor_property("destination_path", dest_pkg)
    task.set_editor_property("filename", str(src_png))
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    tex = unreal.load_asset(full_path)
    if tex is None:
        raise RuntimeError(f"Failed to import shared detail normal: {full_path}")
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
    tex.set_editor_property("srgb", False)
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
    tex.set_editor_property("never_stream", False)
    tex.set_editor_property("max_texture_size", 512)
    unreal.EditorAssetLibrary.save_asset(full_path, only_if_is_dirty=False)
    return tex


def _find_tex_param_node(mat: Any, param_name: str) -> Any:
    import unreal

    for idx in range(64):
        cand_name = "MaterialExpressionTextureSampleParameter2D" if idx == 0 else f"MaterialExpressionTextureSampleParameter2D_{idx}"
        obj = unreal.find_object(mat, cand_name)
        if obj is not None:
            try:
                if str(obj.get_editor_property("parameter_name")) == param_name:
                    return obj
            except Exception:
                pass
    return None


def _mk_scalar(mel: Any, mat: Any, name: str, val: float, group: str, x: int, y: int) -> Any:
    import unreal

    n = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", float(val))
    n.set_editor_property("group", group)
    return n


def _mk_mask(mel: Any, mat: Any, r: bool, g: bool, b: bool, x: int, y: int) -> Any:
    import unreal

    n = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, x, y)
    n.set_editor_property("r", r)
    n.set_editor_property("g", g)
    n.set_editor_property("b", b)
    n.set_editor_property("a", False)
    return n


def _mk_detail_branch(
    mel: Any, mat: Any, uv_node: Any, tex_asset: Any,
    tex_param: str, tile_param: str, tile_val: float,
    str_param: str, str_val: float, mask_node: Any, mask_pin: str, y0: int,
) -> Any:
    import unreal

    p_tile = _mk_scalar(mel, mat, tile_param, tile_val, "Detail", -1500, y0)
    uv_mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -1300, y0)
    mel.connect_material_expressions(uv_node, "", uv_mul, "A")
    mel.connect_material_expressions(p_tile, "", uv_mul, "B")

    tx = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1080, y0)
    tx.set_editor_property("parameter_name", tex_param)
    tx.set_editor_property("group", "Detail")
    tx.set_editor_property("texture", tex_asset)
    tx.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    mel.connect_material_expressions(uv_mul, "", tx, "UVs")

    rg = _mk_mask(mel, mat, True, True, False, -820, y0)
    mel.connect_material_expressions(tx, "RGB", rg, "")

    p_str = _mk_scalar(mel, mat, str_param, str_val, "Detail", -820, y0 + 130)
    w_mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -600, y0 + 110)
    mel.connect_material_expressions(p_str, "", w_mul, "A")
    mel.connect_material_expressions(mask_node, mask_pin, w_mul, "B")

    sc_mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -400, y0 + 30)
    mel.connect_material_expressions(rg, "", sc_mul, "A")
    mel.connect_material_expressions(w_mul, "", sc_mul, "B")
    return sc_mul


def run_in_unreal() -> dict[str, Any]:
    """Import shared 512px detail normals and wire additively into M_MurimOutfit_PBR."""
    import unreal

    root = _find_project_root()
    shared_dir = root / "RawAssets" / "03_Outfits" / "_SharedDetailMaps"
    lin_png = shared_dir / "T_Shared_LinenWeave_N.png"
    lth_png = shared_dir / "T_Shared_LeatherGrain_N.png"
    for fp in (lin_png, lth_png):
        if not fp.is_file():
            raise FileNotFoundError(f"Missing shared detail normal PNG: {fp}")

    tex_lin = _import_normal_512(lin_png, SHARED_DEST, "T_Shared_LinenWeave_N")
    tex_lth = _import_normal_512(lth_png, SHARED_DEST, "T_Shared_LeatherGrain_N")

    mat = unreal.load_asset(MAT_PATH)
    if mat is None:
        raise RuntimeError(f"Master outfit material not found: {MAT_PATH}")
    mel = unreal.MaterialEditingLibrary
    existing_scalars = {str(s) for s in mel.get_scalar_parameter_names(mat)}
    if "DetailTiling_R" in existing_scalars:
        return {
            "ok": True,
            "already_wired": True,
            "material": MAT_PATH,
            "shared_textures": [tex_lin.get_path_name(), tex_lth.get_path_name()],
        }

    base_n = mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_NORMAL)
    base_n_out = mel.get_material_property_input_node_output_name(mat, unreal.MaterialProperty.MP_NORMAL) or "RGB"
    tm_node = _find_tex_param_node(mat, "TintMask")
    if base_n is None or tm_node is None:
        raise RuntimeError(f"Expected NormalTex ({base_n}) and TintMask ({tm_node}) on {MAT_PATH}")

    # Strictly additive: ZERO deletion of existing expressions / parameter GUIDs!
    uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1720, 920)
    det_r = _mk_detail_branch(
        mel, mat, uv, tex_lin, "DetailNormalTex_R", "DetailTiling_R", 22.0,
        "DetailStrength_R", 0.70, tm_node, "R", 760,
    )
    det_g = _mk_detail_branch(
        mel, mat, uv, tex_lth, "DetailNormalTex_G", "DetailTiling_G", 16.0,
        "DetailStrength_G", 0.65, tm_node, "G", 1080,
    )

    det_sum = mel.create_material_expression(mat, unreal.MaterialExpressionAdd, -180, 900)
    mel.connect_material_expressions(det_r, "", det_sum, "A")
    mel.connect_material_expressions(det_g, "", det_sum, "B")

    base_rg = _mk_mask(mel, mat, True, True, False, -180, 660)
    base_b = _mk_mask(mel, mat, False, False, True, -180, 740)
    mel.connect_material_expressions(base_n, base_n_out, base_rg, "")
    mel.connect_material_expressions(base_n, base_n_out, base_b, "")

    comb_rg = mel.create_material_expression(mat, unreal.MaterialExpressionAdd, 40, 760)
    mel.connect_material_expressions(base_rg, "", comb_rg, "A")
    mel.connect_material_expressions(det_sum, "", comb_rg, "B")

    comb_rgb = mel.create_material_expression(mat, unreal.MaterialExpressionAppendVector, 220, 760)
    mel.connect_material_expressions(comb_rg, "", comb_rgb, "A")
    mel.connect_material_expressions(base_b, "", comb_rgb, "B")

    norm_n = mel.create_material_expression(mat, unreal.MaterialExpressionNormalize, 400, 760)
    mel.connect_material_expressions(comb_rgb, "", norm_n, "")
    mel.connect_material_property(norm_n, "", unreal.MaterialProperty.MP_NORMAL)

    # Zone-aware Specular (kills plastic GGX sheen on cloth while preserving leather/metal!)
    sp_r = _mk_scalar(mel, mat, "Specular_R", 0.14, "Detail", -400, 1420)
    sp_g = _mk_scalar(mel, mat, "Specular_G", 0.45, "Detail", -400, 1520)
    sp_b = _mk_scalar(mel, mat, "Specular_B", 0.50, "Detail", -400, 1620)
    lerp_rg = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -140, 1460)
    mel.connect_material_expressions(sp_r, "", lerp_rg, "A")
    mel.connect_material_expressions(sp_g, "", lerp_rg, "B")
    mel.connect_material_expressions(tm_node, "G", lerp_rg, "Alpha")

    lerp_rgb = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, 100, 1520)
    mel.connect_material_expressions(lerp_rg, "", lerp_rgb, "A")
    mel.connect_material_expressions(sp_b, "", lerp_rgb, "B")
    mel.connect_material_expressions(tm_node, "B", lerp_rgb, "Alpha")
    mel.connect_material_property(lerp_rgb, "", unreal.MaterialProperty.MP_SPECULAR)

    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(MAT_PATH, only_if_is_dirty=False)
    return {
        "ok": True,
        "already_wired": False,
        "material": MAT_PATH,
        "shared_textures": [tex_lin.get_path_name(), tex_lth.get_path_name()],
        "tex_params": [str(x) for x in mel.get_texture_parameter_names(mat)],
        "scalar_params": [str(x) for x in mel.get_scalar_parameter_names(mat)],
        "num_expressions": int(mel.get_num_material_expressions(mat)),
    }


def main() -> int:
    if "--dry-run" in sys.argv:
        root = _find_project_root()
        res = {
            "ok": True,
            "dry_run": True,
            "material": MAT_PATH,
            "shared_dir": str(root / "RawAssets" / "03_Outfits" / "_SharedDetailMaps"),
        }
    else:
        res = run_in_unreal()
    print("PIPELINE_RESULT:" + json.dumps(res, ensure_ascii=False))
    return 0 if res.get("ok") else 1


if __name__ == "__main__":
    raise SystemExit(main())
