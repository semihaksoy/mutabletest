"""Idempotent, strictly additive UE 5.9 setup for shared 512px Fabric Pattern & Wear/Dirt layers on M_MurimOutfit_PBR.
NEVER deletes existing material expressions or breaks CO parameter GUIDs. Routes PreSkinnedPosition
strictly through MaterialExpressionVertexInterpolator (UE 5.9 pixel-shader safety).
Exports: main, run_in_unreal
"""
from __future__ import annotations

import json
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
    raise FileNotFoundError("Pipeline/pipeline_config.json not found.")


def _import_mask_rgba_512(src_png: Path, dest_pkg: str, asset_name: str) -> Any:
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
        raise RuntimeError(f"Failed to import shared RGBA mask atlas: {full_path}")
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    tex.set_editor_property("srgb", False)
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
    tex.set_editor_property("never_stream", False)
    tex.set_editor_property("max_texture_size", 512)
    unreal.EditorAssetLibrary.save_asset(full_path, only_if_is_dirty=False)
    return tex


def _find_tex_param_node(mat: Any, param_name: str) -> Any:
    import unreal

    for idx in range(96):
        cname = "MaterialExpressionTextureSampleParameter2D" if idx == 0 else f"MaterialExpressionTextureSampleParameter2D_{idx}"
        obj = unreal.find_object(mat, cname)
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


def _mk_const(mel: Any, mat: Any, val: float, x: int, y: int) -> Any:
    import unreal

    n = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, x, y)
    n.set_editor_property("r", float(val))
    return n


def _mk_op(mel: Any, mat: Any, cls: Any, a: Any, a_pin: str, b: Any, b_pin: str, x: int, y: int) -> Any:
    n = mel.create_material_expression(mat, cls, x, y)
    mel.connect_material_expressions(a, a_pin, n, "A")
    mel.connect_material_expressions(b, b_pin, n, "B")
    return n


def _mk_sat(mel: Any, mat: Any, src: Any, src_pin: str, x: int, y: int) -> Any:
    import unreal

    n = mel.create_material_expression(mat, unreal.MaterialExpressionSaturate, x, y)
    mel.connect_material_expressions(src, src_pin, n, "")
    return n


def _mk_lerp(mel: Any, mat: Any, a: Any, a_pin: str, b: Any, b_pin: str, alpha: Any, alpha_pin: str, x: int, y: int) -> Any:
    import unreal

    n = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, x, y)
    mel.connect_material_expressions(a, a_pin, n, "A")
    mel.connect_material_expressions(b, b_pin, n, "B")
    mel.connect_material_expressions(alpha, alpha_pin, n, "Alpha")
    return n


def _mk_channel_weight(mel: Any, mat: Any, style_node: Any, idx_val: float, x: int, y: int) -> Any:
    """Compute w_k = saturate(1.0 - abs(PatternStyle - k))."""
    import unreal

    c_k = _mk_const(mel, mat, idx_val, x - 420, y)
    sub = _mk_op(mel, mat, unreal.MaterialExpressionSubtract, style_node, "", c_k, "", x - 280, y)
    ab = mel.create_material_expression(mat, unreal.MaterialExpressionAbs, x - 160, y)
    mel.connect_material_expressions(sub, "", ab, "")
    c_1 = _mk_const(mel, mat, 1.0, x - 160, y + 60)
    inv = _mk_op(mel, mat, unreal.MaterialExpressionSubtract, c_1, "", ab, "", x - 40, y)
    return _mk_sat(mel, mat, inv, "", x + 80, y)


def run_in_unreal() -> dict[str, Any]:
    """Import shared 512px Pattern & Wear atlases and wire additively into M_MurimOutfit_PBR."""
    import unreal

    root = _find_project_root()
    shared_dir = root / "RawAssets" / "03_Outfits" / "_SharedDetailMaps"
    pat_png = shared_dir / "T_Shared_FabricPatterns_RGBA.png"
    wear_png = shared_dir / "T_Shared_WearGrunge_RGBA.png"
    for fp in (pat_png, wear_png):
        if not fp.is_file():
            raise FileNotFoundError(f"Missing shared variation atlas PNG: {fp}")

    tex_pat = _import_mask_rgba_512(pat_png, SHARED_DEST, "T_Shared_FabricPatterns_RGBA")
    tex_wear = _import_mask_rgba_512(wear_png, SHARED_DEST, "T_Shared_WearGrunge_RGBA")

    mat = unreal.load_asset(MAT_PATH)
    if mat is None:
        raise RuntimeError(f"Master outfit material not found: {MAT_PATH}")
    mel = unreal.MaterialEditingLibrary
    existing_scalars = {str(s) for s in mel.get_scalar_parameter_names(mat)}
    if "PatternStyle" in existing_scalars:
        return {
            "ok": True,
            "already_wired": True,
            "material": MAT_PATH,
            "shared_textures": [tex_pat.get_path_name(), tex_wear.get_path_name()],
        }

    base_bc = mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_BASE_COLOR)
    base_bc_out = mel.get_material_property_input_node_output_name(mat, unreal.MaterialProperty.MP_BASE_COLOR) or ""
    base_r = mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_ROUGHNESS)
    base_r_out = mel.get_material_property_input_node_output_name(mat, unreal.MaterialProperty.MP_ROUGHNESS) or ""
    tm_node = _find_tex_param_node(mat, "TintMask")
    if base_bc is None or base_r is None or tm_node is None:
        raise RuntimeError(f"Expected BaseColor ({base_bc}), Roughness ({base_r}), TintMask ({tm_node}) on {MAT_PATH}")

    Add, Mul, Sub, Div = (
        unreal.MaterialExpressionAdd,
        unreal.MaterialExpressionMultiply,
        unreal.MaterialExpressionSubtract,
        unreal.MaterialExpressionDivide,
    )

    # Strictly additive block positioned below existing Detail Normal block (y >= 1800)
    uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -2400, 2000)

    # --- 1. Fabric Pattern Atlas (1 sampler, 4 selectable channels) ---
    p_style = _mk_scalar(mel, mat, "PatternStyle", 0.0, "Variation", -2200, 1820)
    p_str = _mk_scalar(mel, mat, "PatternStrength", 0.0, "Variation", -1500, 1820)
    p_tile = _mk_scalar(mel, mat, "PatternTiling", 10.0, "Variation", -2200, 2000)
    p_trim = _mk_scalar(mel, mat, "TrimPatternStrength", 0.0, "Variation", -1500, 2320)

    uv_pat = _mk_op(mel, mat, Mul, uv, "", p_tile, "", -2000, 2000)
    tx_pat = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1800, 2000)
    tx_pat.set_editor_property("parameter_name", "FabricPatternsTex")
    tx_pat.set_editor_property("group", "Variation")
    tx_pat.set_editor_property("texture", tex_pat)
    tx_pat.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    mel.connect_material_expressions(uv_pat, "", tx_pat, "UVs")

    w1 = _mk_channel_weight(mel, mat, p_style, 1.0, -1620, 1900)
    w2 = _mk_channel_weight(mel, mat, p_style, 2.0, -1620, 2020)
    w3 = _mk_channel_weight(mel, mat, p_style, 3.0, -1620, 2140)
    w4 = _mk_channel_weight(mel, mat, p_style, 4.0, -1620, 2260)

    v1 = _mk_op(mel, mat, Mul, tx_pat, "R", w1, "", -1420, 1900)
    v2 = _mk_op(mel, mat, Mul, tx_pat, "G", w2, "", -1420, 2020)
    v3 = _mk_op(mel, mat, Mul, tx_pat, "B", w3, "", -1420, 2140)
    v4 = _mk_op(mel, mat, Mul, tx_pat, "A", w4, "", -1420, 2260)

    s12 = _mk_op(mel, mat, Add, v1, "", v2, "", -1240, 1960)
    s34 = _mk_op(mel, mat, Add, v3, "", v4, "", -1240, 2180)
    pat_val = _mk_op(mel, mat, Add, s12, "", s34, "", -1080, 2060)

    ws12 = _mk_op(mel, mat, Add, w1, "", w2, "", -1240, 2320)
    ws34 = _mk_op(mel, mat, Add, w3, "", w4, "", -1240, 2420)
    w_sum = _mk_sat(mel, mat, _mk_op(mel, mat, Add, ws12, "", ws34, "", -1080, 2360), "", -940, 2360)

    # pat_signed = pat_val * 2.0 - w_sum (exact 0.0 when PatternStyle == 0!)
    c_2 = _mk_const(mel, mat, 2.0, -1080, 1960)
    pat_2 = _mk_op(mel, mat, Mul, pat_val, "", c_2, "", -920, 2040)
    pat_signed = _mk_op(mel, mat, Sub, pat_2, "", w_sum, "", -760, 2080)

    # Main cloth pattern factor on TintMask.R
    pat_amp = _mk_op(mel, mat, Mul, p_str, "", tm_node, "R", -760, 1880)
    pat_bc_d = _mk_op(mel, mat, Mul, pat_signed, "", _mk_op(mel, mat, Mul, pat_amp, "", _mk_const(mel, mat, 0.30, -760, 1800), "", -580, 1880), "", -420, 1960)
    pat_bc_fac = _mk_op(mel, mat, Add, _mk_const(mel, mat, 1.0, -420, 1860), "", pat_bc_d, "", -240, 1960)

    # Trim pattern on TintMask.G using channel A (Meander/Brocade trim)
    trim_s = _mk_op(mel, mat, Sub, _mk_op(mel, mat, Mul, tx_pat, "A", c_2, "", -920, 2480), "", _mk_const(mel, mat, 1.0, -920, 2560), "", -760, 2500)
    trim_amp = _mk_op(mel, mat, Mul, p_trim, "", tm_node, "G", -760, 2620)
    trim_bc_d = _mk_op(mel, mat, Mul, trim_s, "", _mk_op(mel, mat, Mul, trim_amp, "", _mk_const(mel, mat, 0.36, -760, 2700), "", -580, 2620), "", -420, 2540)
    trim_bc_fac = _mk_op(mel, mat, Add, _mk_const(mel, mat, 1.0, -420, 2440), "", trim_bc_d, "", -240, 2540)

    bc_pat = _mk_op(mel, mat, Mul, _mk_op(mel, mat, Mul, base_bc, base_bc_out, pat_bc_fac, "", -40, 1960), "", trim_bc_fac, "", 120, 2060)

    # --- 2. Wear / Grunge / Sun-Fade + PreSkinnedPosition.Z Hem Dirt (1 sampler) ---
    uv_wear = _mk_op(mel, mat, Mul, uv, "", _mk_const(mel, mat, 3.5, -2200, 2860), "", -2000, 2860)
    tx_wear = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1800, 2860)
    tx_wear.set_editor_property("parameter_name", "WearGrungeTex")
    tx_wear.set_editor_property("group", "Variation")
    tx_wear.set_editor_property("texture", tex_wear)
    tx_wear.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    mel.connect_material_expressions(uv_wear, "", tx_wear, "UVs")

    p_fade = _mk_scalar(mel, mat, "FabricFade", 0.0, "Variation", -1500, 2800)
    p_dirt = _mk_scalar(mel, mat, "HemDirtAmount", 0.0, "Variation", -1500, 3040)
    p_grunge = _mk_scalar(mel, mat, "GrungeAmount", 0.0, "Variation", -1500, 3220)
    p_rbias = _mk_scalar(mel, mat, "FabricRoughnessBias", 0.0, "Variation", -1500, 3400)
    p_dirt_col = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -1500, 3540)
    p_dirt_col.set_editor_property("parameter_name", "DirtTintRGB")
    p_dirt_col.set_editor_property("group", "Variation")
    p_dirt_col.set_editor_property("default_value", unreal.LinearColor(0.18, 0.14, 0.10, 1.0))

    # Sun-fade desaturation + gentle lift on cloth+trim (R+G)
    rg_mask = _mk_sat(mel, mat, _mk_op(mel, mat, Add, tm_node, "R", tm_node, "G", -1220, 2760), "", -1060, 2760)
    fade_mod = _mk_op(mel, mat, Add, _mk_const(mel, mat, 0.65, -1220, 2860), "", _mk_op(mel, mat, Mul, tx_wear, "B", _mk_const(mel, mat, 0.55, -1220, 2940), "", -1060, 2880), "", -900, 2860)
    fade_alpha = _mk_sat(mel, mat, _mk_op(mel, mat, Mul, _mk_op(mel, mat, Mul, p_fade, "", fade_mod, "", -720, 2840), "", rg_mask, "", -560, 2840), "", -400, 2840)

    desat = mel.create_material_expression(mat, unreal.MaterialExpressionDesaturation, 300, 2120)
    mel.connect_material_expressions(bc_pat, "", desat, "")
    mel.connect_material_expressions(fade_alpha, "", desat, "Fraction")
    bc_lifted = _mk_op(mel, mat, Add, _mk_op(mel, mat, Mul, desat, "", _mk_const(mel, mat, 1.12, 300, 2240), "", 460, 2220), "", _mk_const(mel, mat, 0.02, 460, 2320), "", 620, 2220)
    bc_faded = _mk_lerp(mel, mat, desat, "", bc_lifted, "", _mk_op(mel, mat, Mul, fade_alpha, "", _mk_const(mel, mat, 0.40, 460, 2400), "", 620, 2380), "", 800, 2160)

    # PreSkinnedPosition.Z -> VertexInterpolator (MANDATORY UE 5.9 pixel-shader safety!)
    psp = mel.create_material_expression(mat, unreal.MaterialExpressionPreSkinnedPosition, -2200, 3140)
    vinterp = mel.create_material_expression(mat, unreal.MaterialExpressionVertexInterpolator, -1980, 3140)
    mel.connect_material_expressions(psp, "", vinterp, "")
    mask_z = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -1760, 3140)
    mask_z.set_editor_property("r", False)
    mask_z.set_editor_property("g", False)
    mask_z.set_editor_property("b", True)
    mask_z.set_editor_property("a", False)
    mel.connect_material_expressions(vinterp, "", mask_z, "")

    z_norm = _mk_sat(mel, mat, _mk_op(mel, mat, Div, _mk_op(mel, mat, Sub, mask_z, "", _mk_const(mel, mat, 8.0, -1760, 3240), "", -1560, 3140), "", _mk_const(mel, mat, 52.0, -1560, 3240), "", -1380, 3140), "", -1220, 3140)
    hem_grad = _mk_op(mel, mat, Sub, _mk_const(mel, mat, 1.0, -1220, 3060), "", z_norm, "", -1040, 3120)
    mud_pat = _mk_op(mel, mat, Add, _mk_const(mel, mat, 0.35, -1040, 3240), "", _mk_op(mel, mat, Mul, tx_wear, "R", _mk_const(mel, mat, 1.15, -1040, 3320), "", -880, 3260), "", -720, 3240)
    hem_mask = _mk_sat(mel, mat, _mk_op(mel, mat, Mul, _mk_op(mel, mat, Mul, hem_grad, "", mud_pat, "", -540, 3160), "", p_dirt, "", -380, 3160), "", -220, 3160)

    grunge_mask = _mk_sat(mel, mat, _mk_op(mel, mat, Mul, _mk_op(mel, mat, Mul, tx_wear, "G", p_grunge, "", -540, 3340), "", _mk_const(mel, mat, 0.72, -540, 3420), "", -380, 3340), "", -220, 3340)
    dirt_total = _mk_sat(mel, mat, _mk_op(mel, mat, Add, hem_mask, "", grunge_mask, "", -40, 3240), "", 120, 3240)

    dirt_shade = _mk_op(mel, mat, Add, _mk_const(mel, mat, 0.75, -1220, 3600), "", _mk_op(mel, mat, Mul, tx_wear, "A", _mk_const(mel, mat, 0.45, -1220, 3680), "", -1060, 3620), "", -900, 3600)
    dirt_col = _mk_op(mel, mat, Mul, p_dirt_col, "RGB", dirt_shade, "", -720, 3560)
    final_bc = _mk_lerp(mel, mat, bc_faded, "", dirt_col, "", dirt_total, "", 1020, 2240)
    mel.connect_material_property(final_bc, "", unreal.MaterialProperty.MP_BASE_COLOR)

    # --- 3. Roughness modulation (FabricRoughnessBias + Pattern Sheen + Fade + Matte Dirt) ---
    r_bias = _mk_op(mel, mat, Mul, p_rbias, "", tm_node, "R", -420, 3480)
    r_pat = _mk_op(mel, mat, Mul, pat_signed, "", _mk_op(mel, mat, Mul, pat_amp, "", _mk_const(mel, mat, -0.14, -420, 3580), "", -240, 3560), "", -60, 3520)
    r_fade = _mk_op(mel, mat, Mul, fade_alpha, "", _mk_const(mel, mat, 0.12, -240, 3680), "", -60, 3660)
    r_sum1 = _mk_op(mel, mat, Add, base_r, base_r_out, r_bias, "", 220, 3480)
    r_sum2 = _mk_op(mel, mat, Add, r_sum1, "", _mk_op(mel, mat, Add, r_pat, "", r_fade, "", 220, 3600), "", 400, 3520)
    r_clamped = mel.create_material_expression(mat, unreal.MaterialExpressionClamp, 580, 3520)
    r_clamped.set_editor_property("min_default", 0.06)
    r_clamped.set_editor_property("max_default", 0.98)
    mel.connect_material_expressions(r_sum2, "", r_clamped, "")
    final_r = _mk_lerp(mel, mat, r_clamped, "", _mk_const(mel, mat, 0.94, 580, 3640), "", dirt_total, "", 800, 3520)
    mel.connect_material_property(final_r, "", unreal.MaterialProperty.MP_ROUGHNESS)

    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(MAT_PATH, only_if_is_dirty=False)
    return {
        "ok": True,
        "already_wired": False,
        "material": MAT_PATH,
        "shared_textures": [tex_pat.get_path_name(), tex_wear.get_path_name()],
        "scalar_params": [str(x) for x in mel.get_scalar_parameter_names(mat)],
        "vector_params": [str(x) for x in mel.get_vector_parameter_names(mat)],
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
