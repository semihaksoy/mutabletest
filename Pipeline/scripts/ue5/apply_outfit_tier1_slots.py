"""Apply Tier-1 Hybrid (2-File: MacroNormal + UtilMask) textures & calibrated colors to UE 5.9 outfit MIs.
Imports T_<Outfit>_<Slot>_UtilMask (TC_BC7, linear) and optional 1K/512 _N, creates tiny 4x4 neutral fallback
textures for unused Full-PBR samplers (0 MB VRAM, 0 sampler warnings), sets UseTier1Mask=1.0, and compiles COs.
Exports: apply_tier1_slots_in_unreal, main
"""
from __future__ import annotations

import argparse
import json
import struct
import sys
import zlib
from pathlib import Path
from typing import Any

sys.path.insert(0, str(Path(__file__).resolve().parent))
from mcp_client import UeMcpClient, load_pipeline_config

SHARED_DEST = "/Game/MurimSim/Outfits/Shared"


def _write_4x4_png(path: Path, rgba: tuple[int, int, int, int]) -> None:
    if path.is_file():
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    w, h = 4, 4
    raw = b"".join(b"\x00" + bytes(rgba) * w for _ in range(h))

    def chunk(tag: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def _import_tex(src: Path, dest_pkg: str, name: str, comp: Any, srgb: bool, max_sz: int) -> Any:
    import unreal

    full = f"{dest_pkg}/{name}"
    t = unreal.AssetImportTask()
    t.set_editor_property("automated", True)
    t.set_editor_property("filename", str(src))
    t.set_editor_property("destination_path", dest_pkg)
    t.set_editor_property("destination_name", name)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("save", False)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    tex = unreal.load_asset(full)
    if tex is None:
        raise RuntimeError(f"Failed to import texture: {full}")
    tex.set_editor_property("compression_settings", comp)
    tex.set_editor_property("srgb", bool(srgb))
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
    tex.set_editor_property("never_stream", False)
    tex.set_editor_property("max_texture_size", int(max_sz))
    unreal.EditorAssetLibrary.save_asset(full, only_if_is_dirty=False)
    return tex


def apply_tier1_slots_in_unreal(root_str: str, cfg: dict[str, Any]) -> dict[str, Any]:
    """Import Tier-1 N + UtilMask textures and configure MI_<Outfit>_<Slot> with UseTier1Mask=1.0."""
    import unreal

    root = Path(root_str)
    outfit = str(cfg["outfit"])
    src_dir = Path(cfg["src_dir"])
    tex_dest = f"/Game/MurimSim/Outfits/{outfit}/Textures"
    mat_dest = f"/Game/MurimSim/Outfits/{outfit}/Materials"
    shared_raw = root / "RawAssets" / "03_Outfits" / "_SharedDetailMaps"

    # Ensure tiny 4x4 sampler-compatible fallback textures exist (0 MB VRAM, 0 warnings)
    bc_fb_png = shared_raw / "T_Shared_Neutral_BC.png"
    mk_fb_png = shared_raw / "T_Shared_Neutral_Masks.png"
    _write_4x4_png(bc_fb_png, (128, 128, 128, 255))
    _write_4x4_png(mk_fb_png, (255, 0, 0, 255))
    tex_bc_fb = unreal.load_asset(f"{SHARED_DEST}/T_Shared_Neutral_BC") or _import_tex(
        bc_fb_png, SHARED_DEST, "T_Shared_Neutral_BC", unreal.TextureCompressionSettings.TC_DEFAULT, True, 4
    )
    tex_mk_fb = unreal.load_asset(f"{SHARED_DEST}/T_Shared_Neutral_Masks") or _import_tex(
        mk_fb_png, SHARED_DEST, "T_Shared_Neutral_Masks", unreal.TextureCompressionSettings.TC_MASKS, False, 4
    )

    mel = unreal.MaterialEditingLibrary
    updated: list[dict[str, Any]] = []
    for slot_cfg in cfg["slots"]:
        slot = str(slot_cfg["slot"])
        max_sz = int(slot_cfg.get("max_size", 512 if slot in ("Hands", "Feet") else 1024))
        u_png = src_dir / f"T_{outfit}_{slot}_UtilMask.png"
        n_png = src_dir / f"T_{outfit}_{slot}_N.png"
        if not u_png.is_file():
            raise FileNotFoundError(f"Missing UtilMask PNG: {u_png}")
        tex_u = _import_tex(u_png, tex_dest, f"T_{outfit}_{slot}_UtilMask", unreal.TextureCompressionSettings.TC_BC7, False, max_sz)
        tex_n = None
        if n_png.is_file():
            tex_n = _import_tex(n_png, tex_dest, f"T_{outfit}_{slot}_N", unreal.TextureCompressionSettings.TC_NORMALMAP, False, max_sz)
        else:
            tex_n = unreal.load_asset(f"{tex_dest}/T_{outfit}_{slot}_N")
            if tex_n:
                tex_n.set_editor_property("max_texture_size", max_sz)
                unreal.EditorAssetLibrary.save_loaded_asset(tex_n, only_if_is_dirty=False)

        mi_path = f"{mat_dest}/MI_{outfit}_{slot}"
        mi = unreal.load_asset(mi_path)
        if mi is None:
            raise RuntimeError(f"Material Instance not found: {mi_path}")

        mel.set_material_instance_scalar_parameter_value(mi, "UseTier1Mask", 1.0)
        mel.set_material_instance_scalar_parameter_value(mi, "UseMaterialPresets", 1.0)
        mel.set_material_instance_texture_parameter_value(mi, "UtilMaskTex", tex_u)
        if tex_n:
            mel.set_material_instance_texture_parameter_value(mi, "NormalTex", tex_n)
        if cfg.get("detach_full_pbr_refs", True):
            mel.set_material_instance_texture_parameter_value(mi, "BaseColorTex", tex_bc_fb)
            mel.set_material_instance_texture_parameter_value(mi, "ORMTex", tex_mk_fb)
            mel.set_material_instance_texture_parameter_value(mi, "TintMask", tex_mk_fb)

        for ch in ("R", "G", "B"):
            col = (slot_cfg.get("colors") or {}).get(ch)
            if col and len(col) >= 3:
                mel.set_material_instance_vector_parameter_value(
                    mi, f"Tier1Color_{ch}", unreal.LinearColor(float(col[0]), float(col[1]), float(col[2]), 1.0)
                )
        for sk, sv in (slot_cfg.get("scalars") or {}).items():
            mel.set_material_instance_scalar_parameter_value(mi, str(sk), float(sv))

        mel.update_material_instance(mi)
        unreal.EditorAssetLibrary.save_asset(mi_path, only_if_is_dirty=False)
        updated.append({"slot": slot, "mi": mi_path, "max_size": max_sz, "utilmask": tex_u.get_path_name()})

    return {"ok": True, "outfit": outfit, "updated": updated}


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Apply Tier-1 textures & calibrated parameters to UE 5.9 outfit MIs.")
    ap.add_argument("--config-json", required=True, help="JSON string or file path with outfit/src_dir/slots config.")
    ap.add_argument("--mcp-url", default="")
    ns = ap.parse_args(argv)
    root, pcfg = load_pipeline_config()
    raw_cfg = Path(ns.config_json).read_text(encoding="utf-8-sig") if Path(ns.config_json).is_file() else ns.config_json
    cfg = json.loads(raw_cfg)

    client = UeMcpClient(url=ns.mcp_url or pcfg["tools"]["ue_mcp_url"], timeout=240.0)
    client.connect()
    py_code = f"""
import json, sys, asyncio, unreal
sys.path.insert(0, {json.dumps(str(root / "Pipeline" / "scripts" / "ue5"))})
import importlib, apply_outfit_tier1_slots as mod
importlib.reload(mod)
r = mod.apply_tier1_slots_in_unreal({json.dumps(str(root))}, json.loads({json.dumps(json.dumps(cfg))}))
co_sub = unreal.get_editor_subsystem(unreal.CustomizableObjectScriptingSubsystem)
compiled = []
for co_p in ["/Game/MurimSim/Mutable/CO_MurimBase_Male", "/Game/MurimSim/Mutable/CO_MurimBase_Female"]:
    co = unreal.load_asset(co_p)
    if co and co_sub:
        await co_sub.compile_customizable_object(co, True)
        compiled.append({{"co": co_p, "is_compiled": bool(co.is_compiled())}})
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
dirty = len(unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages())
json.dumps({{"apply": r, "compiled": compiled, "dirty_packages": dirty}})
"""
    raw = client.exec_python(py_code)
    print("PIPELINE_RESULT:" + json.dumps({"ok": True, "raw": raw}, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
