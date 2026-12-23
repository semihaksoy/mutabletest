"""Strictly additive UE 5.9 Tier-1 Hybrid (2-File: MacroNormal + UtilMask) wiring for M_MurimOutfit_PBR.
Imports shared 512px _Cav micro-albedo maps + neutral fallback UtilMask and adds UseTier1Mask (default 0.0)
without deleting any existing expressions or breaking Mutable parameter GUIDs.
Exports: wire_tier1_in_unreal, apply_tier1_cav_presets_to_mi
"""
from __future__ import annotations

import json
import struct
import zlib
from pathlib import Path
from typing import Any


def _find_param_node(mat: Any, cls_prefix: str, param_name: str, limit: int = 512) -> Any:
    import unreal

    for idx in range(limit):
        cname = cls_prefix if idx == 0 else f"{cls_prefix}_{idx}"
        obj = unreal.find_object(mat, cname)
        if obj is not None:
            try:
                if str(obj.get_editor_property("parameter_name")) == param_name:
                    return obj
            except Exception:
                pass
    return None


def _write_neutral_utilmask_png(path: Path) -> None:
    if path.is_file():
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    w, h = 4, 4
    raw = b"".join(b"\x00" + bytes([0, 0, 255, 128]) * w for _ in range(h))

    def chunk(tag: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def _import_tex_linear(src_png: Path, dest_pkg: str, asset_name: str, compression: Any, max_sz: int) -> Any:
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
        raise RuntimeError(f"Failed to import texture: {full_path}")
    tex.set_editor_property("compression_settings", compression)
    tex.set_editor_property("srgb", False)
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
    tex.set_editor_property("never_stream", False)
    tex.set_editor_property("max_texture_size", int(max_sz))
    unreal.EditorAssetLibrary.save_asset(full_path, only_if_is_dirty=False)
    return tex


def _mk_scalar(mel: Any, mat: Any, name: str, val: float, group: str, x: int, y: int) -> Any:
    import unreal

    n = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", float(val))
    n.set_editor_property("group", group)
    return n


def _mk_vec(mel: Any, mat: Any, name: str, rgba: tuple[float, float, float, float], group: str, x: int, y: int) -> Any:
    import unreal

    n = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, x, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", unreal.LinearColor(*rgba))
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


def _mk_lerp(mel: Any, mat: Any, a: Any, a_pin: str, b: Any, b_pin: str, alpha: Any, alpha_pin: str, x: int, y: int) -> Any:
    import unreal

    n = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, x, y)
    mel.connect_material_expressions(a, a_pin, n, "A")
    mel.connect_material_expressions(b, b_pin, n, "B")
    mel.connect_material_expressions(alpha, alpha_pin, n, "Alpha")
    return n


def _mk_sat(mel: Any, mat: Any, src: Any, pin: str, x: int, y: int) -> Any:
    import unreal

    n = mel.create_material_expression(mat, unreal.MaterialExpressionSaturate, x, y)
    mel.connect_material_expressions(src, pin, n, "")
    return n


def _mk_mask(mel: Any, mat: Any, r: bool, g: bool, b: bool, x: int, y: int) -> Any:
    import unreal

    n = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, x, y)
    n.set_editor_property("r", r)
    n.set_editor_property("g", g)
    n.set_editor_property("b", b)
    n.set_editor_property("a", False)
    return n


def _mk_tex_param(mel: Any, mat: Any, name: str, tex: Any, sampler_type: Any, group: str, x: int, y: int) -> Any:
    import unreal

    n = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("group", group)
    n.set_editor_property("texture", tex)
    n.set_editor_property("sampler_type", sampler_type)
    n.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
    return n


def _calibrate_existing_tier1(mel: Any, mat: Any, existing: set[str]) -> bool:
    """Idempotent strictly-additive calibration for already-wired Tier 1 nodes (0 deletions)."""
    import unreal

    changed = False
    for idx in range(512):
        cobj = unreal.find_object(mat, "MaterialExpressionConstant" if idx == 0 else f"MaterialExpressionConstant_{idx}")
        if cobj is not None:
            val = float(cobj.get_editor_property("r"))
            if abs(val - 0.032) < 1e-4:
                cobj.set_editor_property("r", 0.003)
                changed = True
            elif abs(val - 1.24) < 1e-4:
                cobj.set_editor_property("r", 1.16)
                changed = True
    for sname, sval in (("Tier1AOStrength", 0.90), ("Tier1CreaseStrength", 0.26), ("Tier1EdgeWearScale", 0.35), ("Tier1AlbedoGain", 0.26)):
        sobj = _find_param_node(mat, "MaterialExpressionScalarParameter", sname)
        if sobj is not None and abs(float(sobj.get_editor_property("default_value")) - sval) > 1e-4:
            sobj.set_editor_property("default_value", sval)
            changed = True
    if "Tier1AlbedoGain" not in existing:
        bc_lerp = mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_BASE_COLOR)
        ins = mel.get_inputs_for_material_expression(mat, bc_lerp) if bc_lerp is not None else []
        t1_in = ins[1] if len(ins) >= 2 else None
        if t1_in is not None:
            p_gain = _mk_scalar(mel, mat, "Tier1AlbedoGain", 0.26, "Tier1", 920, 6360)
            scaled = _mk_op(mel, mat, unreal.MaterialExpressionMultiply, t1_in, "", p_gain, "", 1080, 6280)
            mel.connect_material_expressions(scaled, "", bc_lerp, "B")
            changed = True
    if "FullPBRMicroAlbedoScale" not in existing:
        bc_lerp = mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_BASE_COLOR)
        ins = mel.get_inputs_for_material_expression(mat, bc_lerp) if bc_lerp is not None else []
        tm = _find_param_node(mat, "MaterialExpressionTextureSampleParameter2D", "TintMask")
        cavs = {c: _find_param_node(mat, "MaterialExpressionTextureSampleParameter2D", f"DetailCavTex_{c}") for c in ("R", "G", "B")}
        cons = {c: _find_param_node(mat, "MaterialExpressionScalarParameter", f"MicroAlbedoContrast_{c}") for c in ("R", "G", "B")}
        if len(ins) >= 2 and ins[0] and tm and all(cavs.values()) and all(cons.values()):
            Add, Sub, Mul = unreal.MaterialExpressionAdd, unreal.MaterialExpressionSubtract, unreal.MaterialExpressionMultiply
            terms = [
                _mk_op(mel, mat, Mul, _mk_op(mel, mat, Mul, _mk_op(mel, mat, Sub, cavs[c], "R", _mk_const(mel, mat, 0.5, -1800, 11260 + i * 180), "", -1580, 11200 + i * 180), "", cons[c], "", -1360, 11200 + i * 180), "", tm, c, -1140, 11200 + i * 180)
                for i, c in enumerate(("R", "G", "B"))
            ]
            s_rgb = _mk_op(mel, mat, Add, _mk_op(mel, mat, Add, terms[0], "", terms[1], "", -900, 11280), "", terms[2], "", -700, 11360)
            p_sc = _mk_scalar(mel, mat, "FullPBRMicroAlbedoScale", 1.35, "Detail", -700, 11520)
            fac = _mk_op(mel, mat, Add, _mk_const(mel, mat, 1.0, -460, 11280), "", _mk_op(mel, mat, Mul, s_rgb, "", p_sc, "", -460, 11400), "", -240, 11360)
            cl = mel.create_material_expression(mat, unreal.MaterialExpressionClamp, -40, 11360)
            cl.set_editor_property("min_default", 0.55)
            cl.set_editor_property("max_default", 1.45)
            mel.connect_material_expressions(fac, "", cl, "")
            mel.connect_material_expressions(_mk_op(mel, mat, Mul, ins[0], "", cl, "", 200, 11320), "", bc_lerp, "A")
            changed = True
    return changed


def wire_tier1_in_unreal(root_str: str) -> dict[str, Any]:
    """Import shared 512px _Cav maps + neutral UtilMask and wire UseTier1Mask additively onto M_MurimOutfit_PBR."""
    import unreal

    root = Path(root_str)
    cfg = json.loads((root / "Pipeline" / "outfit_material_presets.json").read_text(encoding="utf-8"))
    mat_path, shared_dest = cfg["master_material"], cfg["shared_detail_dir"]
    shared_dir = root / "RawAssets" / "03_Outfits" / "_SharedDetailMaps"

    imported: list[str] = []
    for name in ("T_Shared_LinenWeave_Cav", "T_Shared_SilkWeave_Cav", "T_Shared_LeatherGrain_Cav", "T_Shared_BrushedMetal_Cav"):
        png = shared_dir / f"{name}.png"
        if png.is_file():
            imported.append(_import_tex_linear(png, shared_dest, name, unreal.TextureCompressionSettings.TC_GRAYSCALE, 512).get_path_name())

    neutral_png = shared_dir / "T_Shared_Neutral_UtilMask.png"
    _write_neutral_utilmask_png(neutral_png)
    neutral_tex = _import_tex_linear(neutral_png, shared_dest, "T_Shared_Neutral_UtilMask", unreal.TextureCompressionSettings.TC_BC7, 64)
    imported.append(neutral_tex.get_path_name())

    mat = unreal.load_asset(mat_path)
    if mat is None:
        raise RuntimeError(f"Master outfit material not found: {mat_path}")
    mel = unreal.MaterialEditingLibrary
    existing = {str(s) for s in mel.get_scalar_parameter_names(mat)}
    if "UseTier1Mask" in existing:
        cal = _calibrate_existing_tier1(mel, mat, existing)
        if cal:
            mel.recompile_material(mat)
            unreal.EditorAssetLibrary.save_asset(mat_path, only_if_is_dirty=False)
        return {"ok": True, "already_wired": True, "calibrated": cal, "material": mat_path, "imported": imported}

    req_tex = {k: _find_param_node(mat, "MaterialExpressionTextureSampleParameter2D", k) for k in ("NormalTex", "DetailNormalTex_R", "DetailNormalTex_G", "DetailNormalTex_B", "WearGrungeTex")}
    req_sc = {k: _find_param_node(mat, "MaterialExpressionScalarParameter", k) for k in (
        "DyeStrength", "DetailTiling_R", "DetailTiling_G", "DetailTiling_B", "DetailStrength_R", "DetailStrength_G", "DetailStrength_B",
        "RoughnessMin_R", "RoughnessMax_R", "RoughnessMin_G", "RoughnessMax_G", "RoughnessMin_B", "RoughnessMax_B",
        "Metallic_R", "Metallic_G", "Metallic_B", "Specular_R", "Specular_G", "Specular_B",
    )}
    req_vec = {k: _find_param_node(mat, "MaterialExpressionVectorParameter", k) for k in ("DyePrimaryRGB", "DyeSecondaryRGB", "DyeAccentRGB")}
    missing = [k for k, v in {**req_tex, **req_sc, **req_vec}.items() if v is None]
    if missing:
        raise RuntimeError(f"Missing expected M_MurimOutfit_PBR nodes before Tier 1 wiring: {missing}")

    MP = unreal.MaterialProperty
    pins = {mp: (mel.get_material_property_input_node(mat, mp), mel.get_material_property_input_node_output_name(mat, mp) or "")
            for mp in (MP.MP_BASE_COLOR, MP.MP_ROUGHNESS, MP.MP_METALLIC, MP.MP_SPECULAR, MP.MP_NORMAL, MP.MP_AMBIENT_OCCLUSION)}
    Add, Sub, Mul = unreal.MaterialExpressionAdd, unreal.MaterialExpressionSubtract, unreal.MaterialExpressionMultiply
    tex_lin_cav = unreal.load_asset(f"{shared_dest}/T_Shared_LinenWeave_Cav")
    tex_lth_cav = unreal.load_asset(f"{shared_dest}/T_Shared_LeatherGrain_Cav")
    tex_met_cav = unreal.load_asset(f"{shared_dest}/T_Shared_BrushedMetal_Cav")

    # 1. UtilMask Sampler & Partition-of-Unity Zones (y >= 5600)
    p_use_t1 = _mk_scalar(mel, mat, "UseTier1Mask", 0.0, "Tier1", 1040, 5600)
    tx_util = _mk_tex_param(mel, mat, "UtilMaskTex", neutral_tex, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR, "Tier1", -2200, 5600)
    z0 = _mk_sat(mel, mat, _mk_op(mel, mat, Sub, _mk_const(mel, mat, 1.0, -1960, 5520), "", _mk_op(mel, mat, Add, tx_util, "R", tx_util, "G", -1960, 5600), "", -1780, 5560), "", -1620, 5560)

    # 2. Zone Colors (with automatic Mutable Dye override when DyeStrength > 0)
    col_r = _mk_lerp(mel, mat, _mk_vec(mel, mat, "Tier1Color_R", (0.20, 0.26, 0.34, 1.0), "Tier1", -1900, 5820), "RGB", req_vec["DyePrimaryRGB"], "RGB", req_sc["DyeStrength"], "", -1560, 5820)
    col_g = _mk_lerp(mel, mat, _mk_vec(mel, mat, "Tier1Color_G", (0.18, 0.12, 0.08, 1.0), "Tier1", -1900, 5980), "RGB", req_vec["DyeSecondaryRGB"], "RGB", req_sc["DyeStrength"], "", -1560, 5980)
    col_b = _mk_lerp(mel, mat, _mk_vec(mel, mat, "Tier1Color_B", (0.48, 0.50, 0.54, 1.0), "Tier1", -1900, 6140), "RGB", req_vec["DyeAccentRGB"], "RGB", req_sc["DyeStrength"], "", -1560, 6140)
    zone_col = _mk_lerp(mel, mat, _mk_lerp(mel, mat, col_r, "", col_g, "", tx_util, "R", -1280, 5900), "", col_b, "", tx_util, "G", -1040, 6000)

    # 3. Shared 512px _Cav Micro-Albedo Breakup (reuses DetailTiling_{R,G,B})
    uv_t1 = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -2420, 6480)
    cav_terms = []
    for idx, (ch, ctex, def_c, wn, wp) in enumerate((("R", tex_lin_cav, 0.20, z0, ""), ("G", tex_lth_cav, 0.16, tx_util, "R"), ("B", tex_met_cav, 0.12, tx_util, "G"))):
        y0 = 6360 + idx * 180
        tx_c = _mk_tex_param(mel, mat, f"DetailCavTex_{ch}", ctex, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE, "Tier1", -1940, y0)
        mel.connect_material_expressions(_mk_op(mel, mat, Mul, uv_t1, "", req_sc[f"DetailTiling_{ch}"], "", -2160, y0), "", tx_c, "UVs")
        sc_c = _mk_op(mel, mat, Mul, _mk_op(mel, mat, Sub, tx_c, "R", _mk_const(mel, mat, 0.5, -1940, y0 + 80), "", -1680, y0), "", _mk_scalar(mel, mat, f"MicroAlbedoContrast_{ch}", def_c, "Tier1", -1680, y0 + 80), "", -1460, y0)
        cav_terms.append(_mk_op(mel, mat, Mul, sc_c, "", wn, wp, -1240, y0))
    micro_delta = _mk_op(mel, mat, Add, _mk_op(mel, mat, Add, cav_terms[0], "", cav_terms[1], "", -1020, 6440), "", cav_terms[2], "", -840, 6520)
    micro_fac = _mk_op(mel, mat, Add, _mk_const(mel, mat, 1.0, -840, 6420), "", micro_delta, "", -660, 6480)

    # 4. Curvature Edge Wear + Crease Grounding + Real Cycles AO + AlbedoGain Parity
    curv_s = _mk_op(mel, mat, Mul, _mk_op(mel, mat, Sub, tx_util, "A", _mk_const(mel, mat, 0.5, -1460, 6960), "", -1280, 6960), "", _mk_const(mel, mat, 2.0, -1280, 7040), "", -1100, 6960)
    wear_mod = _mk_op(mel, mat, Add, _mk_const(mel, mat, 0.55, -1280, 7140), "", _mk_op(mel, mat, Mul, req_tex["WearGrungeTex"], "B", _mk_const(mel, mat, 0.90, -1280, 7220), "", -1100, 7180), "", -920, 7140)
    ridge = _mk_op(mel, mat, Mul, _mk_sat(mel, mat, curv_s, "", -920, 6920), "", wear_mod, "", -720, 6960)
    valley = _mk_sat(mel, mat, _mk_op(mel, mat, Mul, curv_s, "", _mk_const(mel, mat, -1.0, -1100, 7060), "", -920, 7020), "", -720, 7060)
    cw_z = _mk_lerp(mel, mat, _mk_lerp(mel, mat, _mk_scalar(mel, mat, "CurvatureWear_R", 0.22, "Tier1", -1100, 7340), "", _mk_scalar(mel, mat, "CurvatureWear_G", 0.28, "Tier1", -1100, 7420), "", tx_util, "R", -820, 7380), "", _mk_scalar(mel, mat, "CurvatureWear_B", 0.30, "Tier1", -1100, 7500), "", tx_util, "G", -620, 7440)
    p_ao_str, p_cr_str = _mk_scalar(mel, mat, "Tier1AOStrength", 0.90, "Tier1", -620, 7560), _mk_scalar(mel, mat, "Tier1CreaseStrength", 0.26, "Tier1", -620, 7640)
    p_ew_scl, p_gain = _mk_scalar(mel, mat, "Tier1EdgeWearScale", 0.35, "Tier1", -620, 7720), _mk_scalar(mel, mat, "Tier1AlbedoGain", 0.26, "Tier1", 760, 6420)

    bc_cr = _mk_op(mel, mat, Mul, _mk_op(mel, mat, Mul, zone_col, "", micro_fac, "", -380, 6080), "", _mk_op(mel, mat, Sub, _mk_const(mel, mat, 1.0, -380, 7000), "", _mk_op(mel, mat, Mul, valley, "", p_cr_str, "", -380, 7080), "", -180, 7040), "", 20, 6160)
    bc_lift = _mk_op(mel, mat, Add, _mk_op(mel, mat, Mul, bc_cr, "", _mk_const(mel, mat, 1.16, 20, 6280), "", 200, 6260), "", _mk_const(mel, mat, 0.003, 200, 6340), "", 380, 6260)
    bc_wear = _mk_lerp(mel, mat, bc_cr, "", bc_lift, "", _mk_sat(mel, mat, _mk_op(mel, mat, Mul, _mk_op(mel, mat, Mul, ridge, "", cw_z, "", -200, 7360), "", p_ew_scl, "", 20, 7360), "", 220, 7360), "", 560, 6200)
    t1_bc_final = _mk_op(mel, mat, Mul, _mk_op(mel, mat, Mul, bc_wear, "", _mk_lerp(mel, mat, _mk_const(mel, mat, 1.0, 380, 7520), "", tx_util, "B", p_ao_str, "", 560, 7520), "", 760, 6280), "", p_gain, "", 960, 6280)
    mel.connect_material_property(_mk_lerp(mel, mat, *pins[MP.MP_BASE_COLOR], t1_bc_final, "", p_use_t1, "", 1240, 6220), "", MP.MP_BASE_COLOR)
    mel.connect_material_property(_mk_lerp(mel, mat, *pins[MP.MP_AMBIENT_OCCLUSION], tx_util, "B", p_use_t1, "", 1240, 6400), "", MP.MP_AMBIENT_OCCLUSION)

    # 5. Tier-1 Roughness / Metallic / Specular (UtilMask zones + Curvature & AO cavity modulation)
    inv_ao = _mk_op(mel, mat, Sub, _mk_const(mel, mat, 1.0, -380, 7900), "", tx_util, "B", -200, 7900)
    r_drv1 = _mk_op(mel, mat, Add, _mk_op(mel, mat, Mul, req_tex["WearGrungeTex"], "A", _mk_const(mel, mat, 0.55, -380, 7800), "", -200, 7800), "", _mk_op(mel, mat, Mul, inv_ao, "", _mk_const(mel, mat, 0.35, -200, 7980), "", 0, 7900), "", 180, 7840)
    r_drv2 = _mk_op(mel, mat, Sub, _mk_op(mel, mat, Add, r_drv1, "", _mk_op(mel, mat, Mul, valley, "", _mk_const(mel, mat, 0.20, 0, 8040), "", 180, 8000), "", 360, 7900), "", _mk_op(mel, mat, Mul, ridge, "", _mk_const(mel, mat, 0.14, 180, 8100), "", 360, 8080), "", 540, 7960)
    r_drv_t1 = _mk_sat(mel, mat, _mk_op(mel, mat, Sub, r_drv2, "", _mk_op(mel, mat, Mul, micro_delta, "", _mk_const(mel, mat, 0.25, 360, 8180), "", 540, 8140), "", 700, 8000), "", 860, 8000)
    t1_r = _mk_lerp(mel, mat, _mk_lerp(mel, mat, _mk_lerp(mel, mat, req_sc["RoughnessMin_R"], "", req_sc["RoughnessMax_R"], "", r_drv_t1, "", 1020, 7820), "", _mk_lerp(mel, mat, req_sc["RoughnessMin_G"], "", req_sc["RoughnessMax_G"], "", r_drv_t1, "", 1020, 7940), "", tx_util, "R", 1200, 7880), "", _mk_lerp(mel, mat, req_sc["RoughnessMin_B"], "", req_sc["RoughnessMax_B"], "", r_drv_t1, "", 1020, 8060), "", tx_util, "G", 1360, 7960)
    mel.connect_material_property(_mk_lerp(mel, mat, *pins[MP.MP_ROUGHNESS], t1_r, "", p_use_t1, "", 1560, 7960), "", MP.MP_ROUGHNESS)

    t1_m = _mk_lerp(mel, mat, _mk_lerp(mel, mat, req_sc["Metallic_R"], "", req_sc["Metallic_G"], "", tx_util, "R", 1200, 8220), "", req_sc["Metallic_B"], "", tx_util, "G", 1360, 8260)
    mel.connect_material_property(_mk_lerp(mel, mat, *pins[MP.MP_METALLIC], t1_m, "", p_use_t1, "", 1560, 8260), "", MP.MP_METALLIC)
    t1_sp_ao = _mk_op(mel, mat, Mul, _mk_lerp(mel, mat, _mk_lerp(mel, mat, req_sc["Specular_R"], "", req_sc["Specular_G"], "", tx_util, "R", 1200, 8440), "", req_sc["Specular_B"], "", tx_util, "G", 1360, 8480), "", _mk_lerp(mel, mat, _mk_const(mel, mat, 0.55, 1200, 8580), "", _mk_const(mel, mat, 1.0, 1200, 8640), "", tx_util, "B", 1360, 8600), "", 1460, 8520)
    mel.connect_material_property(_mk_lerp(mel, mat, *pins[MP.MP_SPECULAR], t1_sp_ao, "", p_use_t1, "", 1640, 8520), "", MP.MP_SPECULAR)

    # 6. Tier-1 Normal (reuses NormalTex + DetailNormalTex_{R,G,B} weighted by UtilMask zones)
    d_norms = []
    for idx, (ch, wn, wp) in enumerate((("R", z0, ""), ("G", tx_util, "R"), ("B", tx_util, "G"))):
        yn = 8800 + idx * 140
        rg = _mk_mask(mel, mat, True, True, False, 520, yn)
        mel.connect_material_expressions(req_tex[f"DetailNormalTex_{ch}"], "RGB", rg, "")
        d_norms.append(_mk_op(mel, mat, Mul, rg, "", _mk_op(mel, mat, Mul, req_sc[f"DetailStrength_{ch}"], "", wn, wp, 520, yn + 60), "", 740, yn))
    det_rg = _mk_op(mel, mat, Add, _mk_op(mel, mat, Add, d_norms[0], "", d_norms[1], "", 920, 8860), "", d_norms[2], "", 1080, 8940)
    n_rg, n_bz = _mk_mask(mel, mat, True, True, False, 920, 9100), _mk_mask(mel, mat, False, False, True, 920, 9180)
    mel.connect_material_expressions(req_tex["NormalTex"], "RGB", n_rg, "")
    mel.connect_material_expressions(req_tex["NormalTex"], "RGB", n_bz, "")
    comb_n = mel.create_material_expression(mat, unreal.MaterialExpressionAppendVector, 1260, 9020)
    mel.connect_material_expressions(_mk_op(mel, mat, Add, n_rg, "", det_rg, "", 1120, 9020), "", comb_n, "A")
    mel.connect_material_expressions(n_bz, "", comb_n, "B")
    t1_n = mel.create_material_expression(mat, unreal.MaterialExpressionNormalize, 1420, 9020)
    mel.connect_material_expressions(comb_n, "", t1_n, "")
    mel.connect_material_property(_mk_lerp(mel, mat, *pins[MP.MP_NORMAL], t1_n, "", p_use_t1, "", 1640, 9020), "", MP.MP_NORMAL)

    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(mat_path, only_if_is_dirty=False)
    return {"ok": True, "already_wired": False, "material": mat_path, "imported": imported, "num_expressions": int(mel.get_num_material_expressions(mat))}


def apply_tier1_cav_presets_to_mi(mi: Any, zones: dict[str, str], presets: dict[str, Any]) -> None:
    """Apply DetailCavTex_{R,G,B}, MicroAlbedoContrast_{R,G,B}, and CurvatureWear_{R,G,B} onto a Material Instance."""
    import unreal

    mel = unreal.MaterialEditingLibrary
    for ch in ("R", "G", "B"):
        pname = zones.get(ch)
        if not pname or pname not in presets:
            continue
        pr = presets[pname]
        if "micro_albedo_contrast" in pr:
            mel.set_material_instance_scalar_parameter_value(mi, f"MicroAlbedoContrast_{ch}", float(pr["micro_albedo_contrast"]))
        if "curvature_wear" in pr:
            mel.set_material_instance_scalar_parameter_value(mi, f"CurvatureWear_{ch}", float(pr["curvature_wear"]))
        cav_p = pr.get("detail_cavity")
        if cav_p:
            tex = unreal.load_asset(cav_p)
            if tex is not None:
                mel.set_material_instance_texture_parameter_value(mi, f"DetailCavTex_{ch}", tex)
