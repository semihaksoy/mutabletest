"""Strictly additive UE 5.9 Tier-1 Variation Parity (TrimPattern, SunFade, HemDirt, Grunge, RoughnessBias).
Reuses existing M_MurimOutfit_PBR variation parameters onto the UseTier1Mask=1 branch with zero deleted
expressions and zero broken Mutable parameter GUIDs. Routes PreSkinnedPosition via VertexInterpolator.
Exports: wire_tier1_variation_parity_in_unreal, main
"""
from __future__ import annotations

import json
import sys
from pathlib import Path
from typing import Any

sys.path.insert(0, str(Path(__file__).resolve().parent))
from mcp_client import UeMcpClient, load_pipeline_config

MAT_PATH = "/Game/MurimSim/Outfits/CrimsonAssassin/Materials/M_MurimOutfit_PBR"


def _find_param(mat: Any, cls_prefix: str, param_name: str, limit: int = 1024) -> Any:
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


def _mk_lerp(mel: Any, mat: Any, a: Any, ap: str, b: Any, bp: str, alpha: Any, alp: str, x: int, y: int) -> Any:
    import unreal

    n = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, x, y)
    mel.connect_material_expressions(a, ap, n, "A")
    mel.connect_material_expressions(b, bp, n, "B")
    mel.connect_material_expressions(alpha, alp, n, "Alpha")
    return n


def wire_tier1_variation_parity_in_unreal() -> dict[str, Any]:
    """Wire TrimPattern, FabricFade, HemDirt, Grunge & FabricRoughnessBias onto UseTier1Mask=1 branch."""
    import unreal

    mat = unreal.load_asset(MAT_PATH)
    if mat is None:
        raise RuntimeError(f"Master outfit material not found: {MAT_PATH}")
    mel = unreal.MaterialEditingLibrary
    existing_sc = {str(x) for x in mel.get_scalar_parameter_names(mat)}
    if "Tier1VariationParityWired" in existing_sc:
        return {"ok": True, "already_wired": True, "material": MAT_PATH}

    req_sc = {
        k: _find_param(mat, "MaterialExpressionScalarParameter", k)
        for k in ("TrimPatternStrength", "FabricFade", "HemDirtAmount", "GrungeAmount", "FabricRoughnessBias")
    }
    req_tex = {
        k: _find_param(mat, "MaterialExpressionTextureSampleParameter2D", k)
        for k in ("UtilMaskTex", "FabricPatternsTex", "WearGrungeTex")
    }
    p_dirt_col = _find_param(mat, "MaterialExpressionVectorParameter", "DirtTintRGB")
    missing = [k for k, v in {**req_sc, **req_tex, "DirtTintRGB": p_dirt_col}.items() if v is None]
    if missing:
        raise RuntimeError(f"Missing required M_MurimOutfit_PBR nodes: {missing}")

    MP = unreal.MaterialProperty
    bc_lerp = mel.get_material_property_input_node(mat, MP.MP_BASE_COLOR)
    r_lerp = mel.get_material_property_input_node(mat, MP.MP_ROUGHNESS)
    bc_ins = mel.get_inputs_for_material_expression(mat, bc_lerp)
    r_ins = mel.get_inputs_for_material_expression(mat, r_lerp)
    if len(bc_ins) < 2 or len(r_ins) < 2:
        raise RuntimeError("Expected UseTier1Mask Lerp on MP_BASE_COLOR and MP_ROUGHNESS")
    t1_bc_in, t1_r_in = bc_ins[1], r_ins[1]

    Add, Sub, Mul, Div = (
        unreal.MaterialExpressionAdd,
        unreal.MaterialExpressionSubtract,
        unreal.MaterialExpressionMultiply,
        unreal.MaterialExpressionDivide,
    )
    tx_util, tx_pat, tx_wear = req_tex["UtilMaskTex"], req_tex["FabricPatternsTex"], req_tex["WearGrungeTex"]

    # Sentinel scalar (idempotency guard, default 1.0, y >= 11200)
    sent = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -2400, 11200)
    sent.set_editor_property("parameter_name", "Tier1VariationParityWired")
    sent.set_editor_property("default_value", 1.0)
    sent.set_editor_property("group", "Tier1")

    # Zone 0 (main cloth) = saturate(1 - UtilMask.R - UtilMask.G); Zone 0+1 (cloth+trim) = saturate(1 - UtilMask.G)
    z0 = _mk_sat(mel, mat, _mk_op(mel, mat, Sub, _mk_const(mel, mat, 1.0, -2100, 11300), "", _mk_op(mel, mat, Add, tx_util, "R", tx_util, "G", -2100, 11380), "", -1920, 11340), "", -1760, 11340)
    rg_mask = _mk_sat(mel, mat, _mk_op(mel, mat, Sub, _mk_const(mel, mat, 1.0, -2100, 11520), "", tx_util, "G", -1920, 11520), "", -1760, 11520)

    # 1. Trim Pattern on Zone 1 (UtilMask.R) using FabricPatternsTex.A
    trim_s = _mk_op(mel, mat, Sub, _mk_op(mel, mat, Mul, tx_pat, "A", _mk_const(mel, mat, 2.0, -1560, 11200), "", -1380, 11200), "", _mk_const(mel, mat, 1.0, -1380, 11280), "", -1200, 11220)
    trim_amp = _mk_op(mel, mat, Mul, req_sc["TrimPatternStrength"], "", tx_util, "R", -1200, 11340)
    trim_fac = _mk_op(mel, mat, Add, _mk_const(mel, mat, 1.0, -860, 11200), "", _mk_op(mel, mat, Mul, trim_s, "", _mk_op(mel, mat, Mul, trim_amp, "", _mk_const(mel, mat, 0.36, -1200, 11420), "", -1020, 11340), "", -860, 11280), "", -680, 11240)
    bc_trim = _mk_op(mel, mat, Mul, t1_bc_in, "", trim_fac, "", -460, 11240)

    # 2. Sun-Fade desaturation + gentle lift on cloth+trim (rg_mask)
    fade_mod = _mk_op(mel, mat, Add, _mk_const(mel, mat, 0.65, -1560, 11540), "", _mk_op(mel, mat, Mul, tx_wear, "B", _mk_const(mel, mat, 0.55, -1560, 11620), "", -1380, 11560), "", -1200, 11540)
    fade_alpha = _mk_sat(mel, mat, _mk_op(mel, mat, Mul, _mk_op(mel, mat, Mul, req_sc["FabricFade"], "", fade_mod, "", -1000, 11540), "", rg_mask, "", -820, 11540), "", -640, 11540)
    desat = mel.create_material_expression(mat, unreal.MaterialExpressionDesaturation, -240, 11280)
    mel.connect_material_expressions(bc_trim, "", desat, "")
    mel.connect_material_expressions(fade_alpha, "", desat, "Fraction")
    bc_lift = _mk_op(mel, mat, Add, _mk_op(mel, mat, Mul, desat, "", _mk_const(mel, mat, 1.12, -240, 11400), "", -60, 11380), "", _mk_const(mel, mat, 0.02, -60, 11460), "", 120, 11380)
    bc_faded = _mk_lerp(mel, mat, desat, "", bc_lift, "", _mk_op(mel, mat, Mul, fade_alpha, "", _mk_const(mel, mat, 0.40, -60, 11540), "", 120, 11520), "", 320, 11320)

    # 3. PreSkinnedPosition.Z -> VertexInterpolator Hem Dirt + Travel Grunge
    psp = mel.create_material_expression(mat, unreal.MaterialExpressionPreSkinnedPosition, -2100, 11840)
    vinterp = mel.create_material_expression(mat, unreal.MaterialExpressionVertexInterpolator, -1880, 11840)
    mel.connect_material_expressions(psp, "", vinterp, "")
    mask_z = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -1660, 11840)
    mask_z.set_editor_property("r", False)
    mask_z.set_editor_property("g", False)
    mask_z.set_editor_property("b", True)
    mask_z.set_editor_property("a", False)
    mel.connect_material_expressions(vinterp, "", mask_z, "")

    z_norm = _mk_sat(mel, mat, _mk_op(mel, mat, Div, _mk_op(mel, mat, Sub, mask_z, "", _mk_const(mel, mat, 8.0, -1660, 11940), "", -1460, 11840), "", _mk_const(mel, mat, 52.0, -1460, 11940), "", -1280, 11840), "", -1120, 11840)
    hem_grad = _mk_op(mel, mat, Sub, _mk_const(mel, mat, 1.0, -1120, 11760), "", z_norm, "", -940, 11820)
    mud_pat = _mk_op(mel, mat, Add, _mk_const(mel, mat, 0.35, -940, 11940), "", _mk_op(mel, mat, Mul, tx_wear, "R", _mk_const(mel, mat, 1.15, -940, 12020), "", -780, 11960), "", -620, 11940)
    hem_mask = _mk_sat(mel, mat, _mk_op(mel, mat, Mul, _mk_op(mel, mat, Mul, hem_grad, "", mud_pat, "", -440, 11860), "", req_sc["HemDirtAmount"], "", -280, 11860), "", -120, 11860)
    grunge_mask = _mk_sat(mel, mat, _mk_op(mel, mat, Mul, _mk_op(mel, mat, Mul, tx_wear, "G", req_sc["GrungeAmount"], "", -440, 12040), "", _mk_const(mel, mat, 0.72, -440, 12120), "", -280, 12040), "", -120, 12040)
    dirt_total = _mk_sat(mel, mat, _mk_op(mel, mat, Add, hem_mask, "", grunge_mask, "", 60, 11940), "", 220, 11940)

    dirt_shade = _mk_op(mel, mat, Add, _mk_const(mel, mat, 0.75, -620, 12220), "", _mk_op(mel, mat, Mul, tx_wear, "A", _mk_const(mel, mat, 0.45, -620, 12300), "", -460, 12240), "", -300, 12220)
    dirt_col = _mk_op(mel, mat, Mul, p_dirt_col, "RGB", dirt_shade, "", -100, 12220)
    final_t1_bc = _mk_lerp(mel, mat, bc_faded, "", dirt_col, "", dirt_total, "", 580, 11380)
    mel.connect_material_expressions(final_t1_bc, "", bc_lerp, "B")

    # 4. Roughness parity: FabricRoughnessBias * z0 + fade * 0.12 -> clamp -> lerp toward 0.94 dirt
    r_bias = _mk_op(mel, mat, Mul, req_sc["FabricRoughnessBias"], "", z0, "", -120, 12440)
    r_fade = _mk_op(mel, mat, Mul, fade_alpha, "", _mk_const(mel, mat, 0.12, -120, 12540), "", 60, 12500)
    r_sum = _mk_op(mel, mat, Add, _mk_op(mel, mat, Add, t1_r_in, "", r_bias, "", 240, 12440), "", r_fade, "", 420, 12480)
    r_clamped = mel.create_material_expression(mat, unreal.MaterialExpressionClamp, 600, 12480)
    r_clamped.set_editor_property("min_default", 0.06)
    r_clamped.set_editor_property("max_default", 0.98)
    mel.connect_material_expressions(r_sum, "", r_clamped, "")
    final_t1_r = _mk_lerp(mel, mat, r_clamped, "", _mk_const(mel, mat, 0.94, 600, 12580), "", dirt_total, "", 820, 12480)
    mel.connect_material_expressions(final_t1_r, "", r_lerp, "B")

    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(MAT_PATH, only_if_is_dirty=False)
    return {"ok": True, "already_wired": False, "material": MAT_PATH, "num_expressions": int(mel.get_num_material_expressions(mat))}


def main() -> int:
    root, cfg = load_pipeline_config()
    client = UeMcpClient(url=cfg["tools"]["ue_mcp_url"], timeout=240.0)
    client.connect()
    py_code = f"""
import json, sys, asyncio, unreal
sys.path.insert(0, {json.dumps(str(root / "Pipeline" / "scripts" / "ue5"))})
import importlib, setup_outfit_tier1_variation_parity as mod
importlib.reload(mod)
r = mod.wire_tier1_variation_parity_in_unreal()
co_sub = unreal.get_editor_subsystem(unreal.CustomizableObjectScriptingSubsystem)
compiled = []
for co_p in ["/Game/MurimSim/Mutable/CO_MurimBase_Male", "/Game/MurimSim/Mutable/CO_MurimBase_Female"]:
    co = unreal.load_asset(co_p)
    if co and co_sub:
        await co_sub.compile_customizable_object(co, True)
        compiled.append({{"co": co_p, "is_compiled": bool(co.is_compiled())}})
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
dirty = len(unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages())
json.dumps({{"parity": r, "compiled": compiled, "dirty_packages": dirty}})
"""
    raw = client.exec_python(py_code)
    print("PIPELINE_RESULT:" + json.dumps({"ok": True, "raw": raw}, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
