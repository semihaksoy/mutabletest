"""Strictly additive UE 5.9 setup for FabricPatterns Atlas B (5..8) & Atlas C (9..12) on M_MurimOutfit_PBR.
Imports T_Shared_FabricPatterns_B_RGBA & T_Shared_FabricPatterns_C_RGBA (512px TC_MASKS) and wires PatternStyle 5..12
onto BOTH Full PBR (UseTier1Mask=0) and Tier-1 (UseTier1Mask=1, PatternStyle 1..12) with zero deleted expressions.
Exports: wire_pattern_atlases_bc_in_unreal, main
"""
from __future__ import annotations

import json
import sys
from pathlib import Path
from typing import Any

sys.path.insert(0, str(Path(__file__).resolve().parent))
from mcp_client import UeMcpClient, load_pipeline_config

MAT_PATH = "/Game/MurimSim/Outfits/CrimsonAssassin/Materials/M_MurimOutfit_PBR"
SHARED_DEST = "/Game/MurimSim/Outfits/Shared"


def _find_param(mat: Any, cls_prefix: str, param_name: str, limit: int = 512) -> Any:
    import unreal

    for idx in range(limit):
        obj = unreal.find_object(mat, cls_prefix if idx == 0 else f"{cls_prefix}_{idx}")
        if obj is not None:
            try:
                if str(obj.get_editor_property("parameter_name")) == param_name:
                    return obj
            except Exception:
                pass
    return None


def _import_mask_512(src_png: Path, dest_pkg: str, asset_name: str) -> Any:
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
        raise RuntimeError(f"Failed to import pattern atlas: {full_path}")
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    tex.set_editor_property("srgb", False)
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
    tex.set_editor_property("never_stream", False)
    tex.set_editor_property("max_texture_size", 512)
    unreal.EditorAssetLibrary.save_asset(full_path, only_if_is_dirty=False)
    return tex


def _mk_const(mel: Any, mat: Any, val: float, x: int, y: int) -> Any:
    import unreal

    n = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, x, y)
    n.set_editor_property("r", float(val))
    return n


def _mk_op(mel: Any, mat: Any, cls: Any, a: Any, ap: str, b: Any, bp: str, x: int, y: int) -> Any:
    n = mel.create_material_expression(mat, cls, x, y)
    mel.connect_material_expressions(a, ap, n, "A")
    mel.connect_material_expressions(b, bp, n, "B")
    return n


def _mk_sat(mel: Any, mat: Any, src: Any, pin: str, x: int, y: int) -> Any:
    import unreal

    n = mel.create_material_expression(mat, unreal.MaterialExpressionSaturate, x, y)
    mel.connect_material_expressions(src, pin, n, "")
    return n


def _mk_ch_weight(mel: Any, mat: Any, style_node: Any, k_val: float, x: int, y: int) -> Any:
    """w_k = saturate(1.0 - abs(PatternStyle - k))."""
    import unreal

    sub = _mk_op(mel, mat, unreal.MaterialExpressionSubtract, style_node, "", _mk_const(mel, mat, k_val, x - 340, y), "", x - 220, y)
    ab = mel.create_material_expression(mat, unreal.MaterialExpressionAbs, x - 120, y)
    mel.connect_material_expressions(sub, "", ab, "")
    inv = _mk_op(mel, mat, unreal.MaterialExpressionSubtract, _mk_const(mel, mat, 1.0, x - 120, y + 48), "", ab, "", x - 20, y)
    return _mk_sat(mel, mat, inv, "", x + 80, y)


def _build_4ch_signed(mel: Any, mat: Any, tex_node: Any, style_node: Any, start_idx: int, y0: int) -> Any:
    """Compute signed [-1..+1] pattern value across 4 channels (exact 0.0 outside [start_idx..start_idx+3])."""
    import unreal

    Add, Mul, Sub = unreal.MaterialExpressionAdd, unreal.MaterialExpressionMultiply, unreal.MaterialExpressionSubtract
    ws, vs = [], []
    for i, ch in enumerate(("R", "G", "B", "A")):
        yi = y0 + i * 110
        w = _mk_ch_weight(mel, mat, style_node, float(start_idx + i), -1500, yi)
        v = _mk_op(mel, mat, Mul, tex_node, ch, w, "", -1300, yi)
        ws.append(w)
        vs.append(v)
    vsum = _mk_op(mel, mat, Add, _mk_op(mel, mat, Add, vs[0], "", vs[1], "", -1120, y0 + 50), "", _mk_op(mel, mat, Add, vs[2], "", vs[3], "", -1120, y0 + 260), "", -940, y0 + 150)
    wsum = _mk_sat(mel, mat, _mk_op(mel, mat, Add, _mk_op(mel, mat, Add, ws[0], "", ws[1], "", -1120, y0 + 380), "", _mk_op(mel, mat, Add, ws[2], "", ws[3], "", -1120, y0 + 440), "", -940, y0 + 410), "", -780, y0 + 410)
    return _mk_op(mel, mat, Sub, _mk_op(mel, mat, Mul, vsum, "", _mk_const(mel, mat, 2.0, -940, y0 + 80), "", -760, y0 + 150), "", wsum, "", -580, y0 + 200)


def wire_pattern_atlases_bc_in_unreal(root_str: str) -> dict[str, Any]:
    """Import Atlas B + C and wire PatternStyle 5..12 (Full PBR) and 1..12 (Tier-1) strictly additively."""
    import unreal

    root = Path(root_str)
    shared_dir = root / "RawAssets" / "03_Outfits" / "_SharedDetailMaps"
    pb_png = shared_dir / "T_Shared_FabricPatterns_B_RGBA.png"
    pc_png = shared_dir / "T_Shared_FabricPatterns_C_RGBA.png"
    for fp in (pb_png, pc_png):
        if not fp.is_file():
            raise FileNotFoundError(f"Missing pattern atlas PNG: {fp}")

    tex_b = _import_mask_512(pb_png, SHARED_DEST, "T_Shared_FabricPatterns_B_RGBA")
    tex_c = _import_mask_512(pc_png, SHARED_DEST, "T_Shared_FabricPatterns_C_RGBA")

    mat = unreal.load_asset(MAT_PATH)
    if mat is None:
        raise RuntimeError(f"Master material not found: {MAT_PATH}")
    mel = unreal.MaterialEditingLibrary
    existing_tex = {str(x) for x in mel.get_texture_parameter_names(mat)}
    if "FabricPatternsTex_B" in existing_tex and "FabricPatternsTex_C" in existing_tex:
        return {"ok": True, "already_wired": True, "material": MAT_PATH, "atlases": [tex_b.get_path_name(), tex_c.get_path_name()]}

    p_style = _find_param(mat, "MaterialExpressionScalarParameter", "PatternStyle")
    p_str = _find_param(mat, "MaterialExpressionScalarParameter", "PatternStrength")
    p_tile = _find_param(mat, "MaterialExpressionScalarParameter", "PatternTiling")
    tm_node = _find_param(mat, "MaterialExpressionTextureSampleParameter2D", "TintMask")
    tx_pat_a = _find_param(mat, "MaterialExpressionTextureSampleParameter2D", "FabricPatternsTex")
    tx_util = _find_param(mat, "MaterialExpressionTextureSampleParameter2D", "UtilMaskTex")
    if any(x is None for x in (p_style, p_str, p_tile, tm_node, tx_pat_a, tx_util)):
        raise RuntimeError("Missing base Variation/Tier1 parameters on M_MurimOutfit_PBR")

    MP = unreal.MaterialProperty
    bc_lerp = mel.get_material_property_input_node(mat, MP.MP_BASE_COLOR)
    r_lerp = mel.get_material_property_input_node(mat, MP.MP_ROUGHNESS)
    bc_ins = mel.get_inputs_for_material_expression(mat, bc_lerp)
    r_ins = mel.get_inputs_for_material_expression(mat, r_lerp)
    if len(bc_ins) < 2 or len(r_ins) < 2:
        raise RuntimeError("Expected UseTier1Mask Lerp on MP_BASE_COLOR and MP_ROUGHNESS")
    full_bc_in, t1_bc_in = bc_ins[0], bc_ins[1]
    full_r_in, t1_r_in = r_ins[0], r_ins[1]

    Add, Sub, Mul = unreal.MaterialExpressionAdd, unreal.MaterialExpressionSubtract, unreal.MaterialExpressionMultiply

    # Sample Atlas B (5..8) and Atlas C (9..12) using shared PatternTiling UV (y >= 9400)
    uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -2400, 9600)
    uv_pat = _mk_op(mel, mat, Mul, uv, "", p_tile, "", -2200, 9600)

    def _mk_atlas_sample(pname: str, tex: Any, y: int) -> Any:
        n = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1960, y)
        n.set_editor_property("parameter_name", pname)
        n.set_editor_property("group", "Variation")
        n.set_editor_property("texture", tex)
        n.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
        n.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
        mel.connect_material_expressions(uv_pat, "", n, "UVs")
        return n

    tx_b = _mk_atlas_sample("FabricPatternsTex_B", tex_b, 9500)
    tx_c = _mk_atlas_sample("FabricPatternsTex_C", tex_c, 10100)

    pat_s_b = _build_4ch_signed(mel, mat, tx_b, p_style, 5, 9450)
    pat_s_c = _build_4ch_signed(mel, mat, tx_c, p_style, 9, 10050)
    pat_s_bc = _mk_op(mel, mat, Add, pat_s_b, "", pat_s_c, "", -360, 9750)

    # Also evaluate Atlas A (1..4) cleanly for Tier-1 so Tier-1 supports ALL 12 patterns (1..12)!
    pat_s_a = _build_4ch_signed(mel, mat, tx_pat_a, p_style, 1, 10650)
    pat_s_all = _mk_op(mel, mat, Add, pat_s_a, "", pat_s_bc, "", -160, 10200)

    # 1. Full PBR branch (UseTier1Mask=0): add Atlas B+C (5..12) on TintMask.R (0.0 diff for 0..4!)
    amp_full = _mk_op(mel, mat, Mul, p_str, "", tm_node, "R", -160, 9560)
    bc_fac_full = _mk_op(mel, mat, Add, _mk_const(mel, mat, 1.0, 40, 9480), "", _mk_op(mel, mat, Mul, pat_s_bc, "", _mk_op(mel, mat, Mul, amp_full, "", _mk_const(mel, mat, 0.30, -160, 9480), "", 40, 9560), "", 240, 9560), "", 440, 9520)
    new_full_bc = _mk_op(mel, mat, Mul, full_bc_in, "", bc_fac_full, "", 660, 9520)
    mel.connect_material_expressions(new_full_bc, "", bc_lerp, "A")

    r_delta_full = _mk_op(mel, mat, Mul, pat_s_bc, "", _mk_op(mel, mat, Mul, amp_full, "", _mk_const(mel, mat, -0.14, -160, 9660), "", 40, 9680), "", 240, 9680)
    r_full_clamp = mel.create_material_expression(mat, unreal.MaterialExpressionClamp, 660, 9680)
    r_full_clamp.set_editor_property("min_default", 0.06)
    r_full_clamp.set_editor_property("max_default", 0.98)
    mel.connect_material_expressions(_mk_op(mel, mat, Add, full_r_in, "", r_delta_full, "", 440, 9680), "", r_full_clamp, "")
    mel.connect_material_expressions(r_full_clamp, "", r_lerp, "A")

    # 2. Tier-1 branch (UseTier1Mask=1): apply ALL 12 patterns (1..12) on z0 = saturate(1 - UtilMask.R - UtilMask.G)
    z0_t1 = _mk_sat(mel, mat, _mk_op(mel, mat, Sub, _mk_const(mel, mat, 1.0, -360, 10440), "", _mk_op(mel, mat, Add, tx_util, "R", tx_util, "G", -360, 10520), "", -180, 10480), "", 0, 10480)
    amp_t1 = _mk_op(mel, mat, Mul, p_str, "", z0_t1, "", 160, 10440)
    bc_fac_t1 = _mk_op(mel, mat, Add, _mk_const(mel, mat, 1.0, 340, 10200), "", _mk_op(mel, mat, Mul, pat_s_all, "", _mk_op(mel, mat, Mul, amp_t1, "", _mk_const(mel, mat, 0.34, 160, 10340), "", 340, 10340), "", 520, 10260), "", 700, 10240)
    new_t1_bc = _mk_op(mel, mat, Mul, t1_bc_in, "", bc_fac_t1, "", 900, 10240)
    mel.connect_material_expressions(new_t1_bc, "", bc_lerp, "B")

    r_delta_t1 = _mk_op(mel, mat, Mul, pat_s_all, "", _mk_op(mel, mat, Mul, amp_t1, "", _mk_const(mel, mat, -0.14, 160, 10560), "", 340, 10560), "", 520, 10500)
    r_t1_clamp = mel.create_material_expression(mat, unreal.MaterialExpressionClamp, 900, 10500)
    r_t1_clamp.set_editor_property("min_default", 0.06)
    r_t1_clamp.set_editor_property("max_default", 0.98)
    mel.connect_material_expressions(_mk_op(mel, mat, Add, t1_r_in, "", r_delta_t1, "", 700, 10500), "", r_t1_clamp, "")
    mel.connect_material_expressions(r_t1_clamp, "", r_lerp, "B")

    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(MAT_PATH, only_if_is_dirty=False)
    return {
        "ok": True,
        "already_wired": False,
        "material": MAT_PATH,
        "atlases": [tex_b.get_path_name(), tex_c.get_path_name()],
        "num_expressions": int(mel.get_num_material_expressions(mat)),
    }


def main() -> int:
    root, cfg = load_pipeline_config()
    client = UeMcpClient(url=cfg["tools"]["ue_mcp_url"], timeout=240.0)
    client.connect()
    py_code = f"""
import json, sys, asyncio, unreal
sys.path.insert(0, {json.dumps(str(root / "Pipeline" / "scripts" / "ue5"))})
import importlib, setup_outfit_pattern_atlases_bc as mod
importlib.reload(mod)
r = mod.wire_pattern_atlases_bc_in_unreal({json.dumps(str(root))})
co_sub = unreal.get_editor_subsystem(unreal.CustomizableObjectScriptingSubsystem)
compiled = []
for co_p in ["/Game/MurimSim/Mutable/CO_MurimBase_Male", "/Game/MurimSim/Mutable/CO_MurimBase_Female"]:
    co = unreal.load_asset(co_p)
    if co and co_sub:
        await co_sub.compile_customizable_object(co, True)
        compiled.append({{"co": co_p, "is_compiled": bool(co.is_compiled())}})
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
dirty = len(unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages())
json.dumps({{"wire": r, "compiled": compiled, "dirty_packages": dirty}})
"""
    raw = client.exec_python(py_code)
    print("PIPELINE_RESULT:" + json.dumps({"ok": True, "raw": raw}, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
