"""Idempotent, strictly additive UE 5.9 setup for TintMask.B Metal detail normal & R/G/B Roughness/Metallic presets.
Reads Pipeline/outfit_material_presets.json, imports T_Shared_SilkWeave_N, wires M_MurimOutfit_PBR without deleting
any existing expressions/GUIDs, and applies presets to outfit Material Instances via UE 5.9 MCP.
Exports: run_in_unreal, apply_outfit_presets_in_unreal, main
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Any

sys.path.insert(0, str(Path(__file__).resolve().parent))
from mcp_client import UeMcpClient, load_pipeline_config
from setup_outfit_tier1_shader import apply_tier1_cav_presets_to_mi, wire_tier1_in_unreal


def _find_tex_param_node(mat: Any, param_name: str) -> Any:
    import unreal

    for idx in range(128):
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


def _mk_lerp(mel: Any, mat: Any, a: Any, a_pin: str, b: Any, b_pin: str, alpha: Any, alpha_pin: str, x: int, y: int) -> Any:
    import unreal

    n = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, x, y)
    mel.connect_material_expressions(a, a_pin, n, "A")
    mel.connect_material_expressions(b, b_pin, n, "B")
    mel.connect_material_expressions(alpha, alpha_pin, n, "Alpha")
    return n


def _mk_mask(mel: Any, mat: Any, r: bool, g: bool, b: bool, x: int, y: int) -> Any:
    import unreal

    n = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, x, y)
    n.set_editor_property("r", r)
    n.set_editor_property("g", g)
    n.set_editor_property("b", b)
    n.set_editor_property("a", False)
    return n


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
        raise RuntimeError(f"Failed to import normal: {full_path}")
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
    tex.set_editor_property("srgb", False)
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
    tex.set_editor_property("never_stream", False)
    tex.set_editor_property("max_texture_size", 512)
    unreal.EditorAssetLibrary.save_asset(full_path, only_if_is_dirty=False)
    return tex


def run_in_unreal(root_str: str) -> dict[str, Any]:
    """Import SilkWeave_N + BrushedMetal_N and wire DetailNormalTex_B + R/G/B Roughness/Metallic presets additively."""
    import unreal

    root = Path(root_str)
    cfg = json.loads((root / "Pipeline" / "outfit_material_presets.json").read_text(encoding="utf-8"))
    mat_path = cfg["master_material"]
    shared_dest = cfg["shared_detail_dir"]
    shared_dir = root / "RawAssets" / "03_Outfits" / "_SharedDetailMaps"

    imported: list[str] = []
    for name in ("T_Shared_SilkWeave_N", "T_Shared_BrushedMetal_N"):
        png = shared_dir / f"{name}.png"
        if png.is_file():
            tex = _import_normal_512(png, shared_dest, name)
            imported.append(tex.get_path_name())

    mat = unreal.load_asset(mat_path)
    if mat is None:
        raise RuntimeError(f"Master outfit material not found: {mat_path}")
    mel = unreal.MaterialEditingLibrary
    existing = {str(s) for s in mel.get_scalar_parameter_names(mat)}
    if "UseMaterialPresets" in existing and "DetailTiling_B" in existing:
        return {"ok": True, "already_wired": True, "material": mat_path, "imported": imported}

    tm_node = _find_tex_param_node(mat, "TintMask")
    wear_node = _find_tex_param_node(mat, "WearGrungeTex")
    if tm_node is None:
        raise RuntimeError(f"TintMask texture param not found on {mat_path}")

    Add, Mul, Sub = (
        unreal.MaterialExpressionAdd,
        unreal.MaterialExpressionMultiply,
        unreal.MaterialExpressionSubtract,
    )
    metal_tex = unreal.load_asset(f"{shared_dest}/T_Shared_BrushedMetal_N")

    # 1. Strictly additive TintMask.B Detail Normal branch (y >= 4000)
    if "DetailTiling_B" not in existing and metal_tex is not None:
        base_n = mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_NORMAL)
        base_n_out = mel.get_material_property_input_node_output_name(mat, unreal.MaterialProperty.MP_NORMAL) or ""
        uv_b = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1720, 4050)
        p_tile_b = _mk_scalar(mel, mat, "DetailTiling_B", 18.0, "Detail", -1500, 4050)
        uv_mul_b = _mk_op(mel, mat, Mul, uv_b, "", p_tile_b, "", -1300, 4050)
        tx_b = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1080, 4050)
        tx_b.set_editor_property("parameter_name", "DetailNormalTex_B")
        tx_b.set_editor_property("group", "Detail")
        tx_b.set_editor_property("texture", metal_tex)
        tx_b.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        mel.connect_material_expressions(uv_mul_b, "", tx_b, "UVs")
        rg_b = _mk_mask(mel, mat, True, True, False, -820, 4050)
        mel.connect_material_expressions(tx_b, "RGB", rg_b, "")
        p_str_b = _mk_scalar(mel, mat, "DetailStrength_B", 0.55, "Detail", -820, 4180)
        w_b = _mk_op(mel, mat, Mul, p_str_b, "", tm_node, "B", -600, 4160)
        det_b = _mk_op(mel, mat, Mul, rg_b, "", w_b, "", -400, 4080)

        base_rg = _mk_mask(mel, mat, True, True, False, -180, 3960)
        base_bz = _mk_mask(mel, mat, False, False, True, -180, 4040)
        mel.connect_material_expressions(base_n, base_n_out, base_rg, "")
        mel.connect_material_expressions(base_n, base_n_out, base_bz, "")
        comb_rg = _mk_op(mel, mat, Add, base_rg, "", det_b, "", 40, 4020)
        comb_rgb = mel.create_material_expression(mat, unreal.MaterialExpressionAppendVector, 220, 4020)
        mel.connect_material_expressions(comb_rg, "", comb_rgb, "A")
        mel.connect_material_expressions(base_bz, "", comb_rgb, "B")
        norm_n = mel.create_material_expression(mat, unreal.MaterialExpressionNormalize, 400, 4020)
        mel.connect_material_expressions(comb_rgb, "", norm_n, "")
        mel.connect_material_property(norm_n, "", unreal.MaterialProperty.MP_NORMAL)

    # 2. Strictly additive R/G/B RoughnessMin/Max & Metallic presets (y >= 4400)
    if "UseMaterialPresets" not in existing:
        base_r = mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_ROUGHNESS)
        base_r_out = mel.get_material_property_input_node_output_name(mat, unreal.MaterialProperty.MP_ROUGHNESS) or ""
        base_m = mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_METALLIC)
        base_m_out = mel.get_material_property_input_node_output_name(mat, unreal.MaterialProperty.MP_METALLIC) or ""
        base_ao = mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
        base_ao_out = mel.get_material_property_input_node_output_name(mat, unreal.MaterialProperty.MP_AMBIENT_OCCLUSION) or ""

        p_use = _mk_scalar(mel, mat, "UseMaterialPresets", 0.0, "MaterialPresets", 420, 4420)
        # Natural pixel distributor in [0..1]: WearGrungeTex.A (0.65) + (1 - AO) * 0.35
        if wear_node is not None and base_ao is not None:
            inv_ao = _mk_op(mel, mat, Sub, _mk_const(mel, mat, 1.0, -1420, 4560), "", base_ao, base_ao_out, -1240, 4580)
            ao_part = _mk_op(mel, mat, Mul, inv_ao, "", _mk_const(mel, mat, 0.35, -1240, 4660), "", -1060, 4580)
            w_part = _mk_op(mel, mat, Mul, wear_node, "A", _mk_const(mel, mat, 0.65, -1240, 4460), "", -1060, 4460)
            r_drv = mel.create_material_expression(mat, unreal.MaterialExpressionSaturate, -880, 4520)
            mel.connect_material_expressions(_mk_op(mel, mat, Add, w_part, "", ao_part, "", -960, 4520), "", r_drv, "")
        elif wear_node is not None:
            r_drv = wear_node
        else:
            r_drv = _mk_const(mel, mat, 0.5, -880, 4520)
        drv_pin = "A" if (wear_node is not None and base_ao is None) else ""

        rmin_r = _mk_scalar(mel, mat, "RoughnessMin_R", 0.85, "MaterialPresets", -700, 4400)
        rmax_r = _mk_scalar(mel, mat, "RoughnessMax_R", 0.96, "MaterialPresets", -700, 4480)
        rmin_g = _mk_scalar(mel, mat, "RoughnessMin_G", 0.45, "MaterialPresets", -700, 4580)
        rmax_g = _mk_scalar(mel, mat, "RoughnessMax_G", 0.65, "MaterialPresets", -700, 4660)
        rmin_b = _mk_scalar(mel, mat, "RoughnessMin_B", 0.18, "MaterialPresets", -700, 4760)
        rmax_b = _mk_scalar(mel, mat, "RoughnessMax_B", 0.40, "MaterialPresets", -700, 4840)

        rz_r = _mk_lerp(mel, mat, rmin_r, "", rmax_r, "", r_drv, drv_pin, -420, 4430)
        rz_g = _mk_lerp(mel, mat, rmin_g, "", rmax_g, "", r_drv, drv_pin, -420, 4610)
        rz_b = _mk_lerp(mel, mat, rmin_b, "", rmax_b, "", r_drv, drv_pin, -420, 4790)
        rz_rg = _mk_lerp(mel, mat, rz_r, "", rz_g, "", tm_node, "G", -140, 4520)
        rz_rgb = _mk_lerp(mel, mat, rz_rg, "", rz_b, "", tm_node, "B", 120, 4620)
        r_out = _mk_lerp(mel, mat, base_r, base_r_out, rz_rgb, "", p_use, "", 640, 4560)
        mel.connect_material_property(r_out, "", unreal.MaterialProperty.MP_ROUGHNESS)

        met_r = _mk_scalar(mel, mat, "Metallic_R", 0.0, "MaterialPresets", -700, 5020)
        met_g = _mk_scalar(mel, mat, "Metallic_G", 0.0, "MaterialPresets", -700, 5100)
        met_b = _mk_scalar(mel, mat, "Metallic_B", 1.0, "MaterialPresets", -700, 5180)
        mz_rg = _mk_lerp(mel, mat, met_r, "", met_g, "", tm_node, "G", -140, 5060)
        mz_rgb = _mk_lerp(mel, mat, mz_rg, "", met_b, "", tm_node, "B", 120, 5120)
        m_out = _mk_lerp(mel, mat, base_m, base_m_out, mz_rgb, "", p_use, "", 640, 5080)
        mel.connect_material_property(m_out, "", unreal.MaterialProperty.MP_METALLIC)

    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(mat_path, only_if_is_dirty=False)
    return {
        "ok": True,
        "already_wired": False,
        "material": mat_path,
        "imported": imported,
        "num_expressions": int(mel.get_num_material_expressions(mat)),
    }


def apply_outfit_presets_in_unreal(root_str: str, outfit: str = "CrimsonAssassin", reimport_bcs: list[str] | None = None) -> dict[str, Any]:
    """Optionally reimport cleaned BC textures and apply Pipeline/outfit_material_presets.json to MI_<Outfit>_<Slot>."""
    import unreal

    root = Path(root_str)
    cfg = json.loads((root / "Pipeline" / "outfit_material_presets.json").read_text(encoding="utf-8"))
    presets = cfg["presets"]
    slot_map = cfg["outfit_defaults"].get(outfit) or {}
    mel = unreal.MaterialEditingLibrary

    reimported: list[str] = []
    if reimport_bcs:
        tex_dir = root / "RawAssets" / "03_Outfits" / outfit / "textures"
        tex_dest = f"/Game/MurimSim/Outfits/{outfit}/Textures"
        tasks = []
        for slot in reimport_bcs:
            name = f"T_{outfit}_{slot}_BC"
            src = tex_dir / f"{name}.png"
            if src.is_file():
                t = unreal.AssetImportTask()
                t.set_editor_property("automated", True)
                t.set_editor_property("filename", str(src))
                t.set_editor_property("destination_path", tex_dest)
                t.set_editor_property("destination_name", name)
                t.set_editor_property("replace_existing", True)
                t.set_editor_property("save", False)
                tasks.append((t, f"{tex_dest}/{name}"))
        if tasks:
            unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t for t, _ in tasks])
            for _, asset_p in tasks:
                tex = unreal.load_asset(asset_p)
                if tex:
                    tex.set_editor_property("srgb", True)
                    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
                    tex.set_editor_property("never_stream", False)
                    unreal.EditorAssetLibrary.save_asset(asset_p, only_if_is_dirty=False)
                    reimported.append(asset_p)

    updated_mis: list[str] = []
    for slot, zones in slot_map.items():
        mi_path = f"/Game/MurimSim/Outfits/{outfit}/Materials/MI_{outfit}_{slot}"
        mi = unreal.load_asset(mi_path)
        if mi is None:
            continue
        mel.set_material_instance_scalar_parameter_value(mi, "UseMaterialPresets", 1.0)
        for ch in ("R", "G", "B"):
            pname = zones.get(ch)
            if not pname or pname not in presets:
                continue
            pr = presets[pname]
            mel.set_material_instance_scalar_parameter_value(mi, f"RoughnessMin_{ch}", float(pr["roughness_min"]))
            mel.set_material_instance_scalar_parameter_value(mi, f"RoughnessMax_{ch}", float(pr["roughness_max"]))
            mel.set_material_instance_scalar_parameter_value(mi, f"Metallic_{ch}", float(pr["metallic"]))
            mel.set_material_instance_scalar_parameter_value(mi, f"Specular_{ch}", float(pr["specular"]))
            mel.set_material_instance_scalar_parameter_value(mi, f"DetailTiling_{ch}", float(pr["detail_tiling"]))
            mel.set_material_instance_scalar_parameter_value(mi, f"DetailStrength_{ch}", float(pr["detail_strength"]))
            tex = unreal.load_asset(pr["detail_normal"])
            if tex is not None:
                mel.set_material_instance_texture_parameter_value(mi, f"DetailNormalTex_{ch}", tex)
        apply_tier1_cav_presets_to_mi(mi, zones, presets)
        mel.update_material_instance(mi)
        unreal.EditorAssetLibrary.save_asset(mi_path, only_if_is_dirty=False)
        updated_mis.append(mi_path)

    return {"ok": True, "reimported_bcs": reimported, "updated_mis": updated_mis}


def main(argv: list[str] | None = None) -> int:
    p = argparse.ArgumentParser(description="Wire UE 5.9 M_MurimOutfit_PBR presets & Tier 1 support via MCP.")
    p.add_argument("--outfit", default="CrimsonAssassin")
    p.add_argument("--reimport-bcs", default="", help="Optional comma-separated slot names to reimport *_BC.png")
    ns = p.parse_args(argv)
    root, cfg = load_pipeline_config()
    bcs = [s.strip() for s in ns.reimport_bcs.split(",") if s.strip()]
    client = UeMcpClient(url=cfg["tools"]["ue_mcp_url"], timeout=240.0)
    client.connect()
    py_code = f"""
import json, sys, asyncio, unreal
sys.path.insert(0, {json.dumps(str(root / "Pipeline" / "scripts" / "ue5"))})
import importlib, setup_outfit_tier1_shader as t1_mod, setup_outfit_material_presets as mod
importlib.reload(t1_mod)
importlib.reload(mod)
r1 = mod.run_in_unreal({json.dumps(str(root))})
rt1 = t1_mod.wire_tier1_in_unreal({json.dumps(str(root))})
r2 = mod.apply_outfit_presets_in_unreal({json.dumps(str(root))}, {json.dumps(ns.outfit)}, {json.dumps(bcs)})
# Recompile CO_MurimBase_Male & Female cleanly and await completion
co_sub = unreal.get_editor_subsystem(unreal.CustomizableObjectScriptingSubsystem)
compiled = []
for co_p in ["/Game/MurimSim/Mutable/CO_MurimBase_Male", "/Game/MurimSim/Mutable/CO_MurimBase_Female"]:
    co = unreal.load_asset(co_p)
    if co and co_sub:
        await co_sub.compile_customizable_object(co, True)
        compiled.append({{"co": co_p, "is_compiled": bool(co.is_compiled())}})
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
dirty = len(unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages())
json.dumps({{"setup": r1, "tier1": rt1, "apply": r2, "compiled": compiled, "dirty_packages": dirty}})
"""
    raw = client.exec_python(py_code)
    print("PIPELINE_RESULT:" + json.dumps({"ok": True, "raw": raw}, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
