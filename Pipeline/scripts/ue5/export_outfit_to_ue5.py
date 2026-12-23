"""General, set-agnostic UE 5.9 Outfit Exporter & Mutable CO Wiring CLI (default --dry-run; opt-in --apply).
Discovers FBXs, watertight 3D SM_ClipVol_* volumes, Full-PBR / Tier-1 textures, and manifest tags for any outfit,
then imports assets, creates/updates MIs + 3-LODs + bound Chaos Cloth, and wires CO_MurimBase_{Male,Female} via MCP.
Exports: build_export_plan, main. Emits PIPELINE_RESULT:<json>.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Any

sys.path.insert(0, str(Path(__file__).resolve().parent))
from mcp_client import UeMcpClient, load_pipeline_config

CANONICAL_SLOTS = ("Head", "Torso", "Hands", "Legs", "Feet")


def _find_manifest(root: Path, cfg: dict[str, Any], outfit_name: str) -> dict[str, Any]:
    manifests_dir = root / cfg["manifests_dir_rel"] / "outfits"
    if not manifests_dir.is_dir():
        return {}
    low = outfit_name.lower()
    for mp in sorted(manifests_dir.glob("*.json")):
        try:
            data = json.loads(mp.read_text(encoding="utf-8"))
        except Exception:
            continue
        opt = str(data.get("ue_option_name") or "").lower()
        raw_tail = Path(str(data.get("raw_dir_rel") or "")).name.lower()
        aid = str(data.get("id") or "").replace("_", "").lower()
        if low in (opt, raw_tail, aid):
            return data
    return {}


def build_export_plan(
    root: Path,
    cfg: dict[str, Any],
    outfit: str,
    gender_filter: str = "both",
    full_face_helmet: bool | None = None,
    pin_z_m: float = 0.0,
    swing_z_m: float = 0.0,
    pin_z_f: float = 0.0,
    swing_z_f: float = 0.0,
    skip_co_wire: bool = False,
    no_compile: bool = False,
) -> dict[str, Any]:
    """Scan RawAssets/03_Outfits/<outfit> and build a deterministic, set-agnostic UE 5.9 export plan."""
    raw_dir = root / cfg["raw_assets_root_rel"] / "03_Outfits" / outfit
    if not raw_dir.is_dir():
        raise FileNotFoundError(f"Outfit raw directory not found: {raw_dir}")

    manifest = _find_manifest(root, cfg, outfit)
    presets_path = root / "Pipeline" / "outfit_material_presets.json"
    presets_cfg = json.loads(presets_path.read_text(encoding="utf-8")) if presets_path.is_file() else {}

    exp_dir = raw_dir / "exports"
    cv_dir = exp_dir / "ClipVolumes"
    tex_dir = raw_dir / "textures"

    want_genders = ("M", "F") if gender_filter == "both" else (("M",) if gender_filter == "male" else ("F",))
    meshes: list[dict[str, Any]] = []
    if exp_dir.is_dir():
        for fbx in sorted(exp_dir.glob("SK_*.fbx")):
            parts = fbx.stem.split("_")
            if len(parts) >= 4 and parts[1] in want_genders and parts[2] in CANONICAL_SLOTS:
                meshes.append({"name": fbx.stem, "src": str(fbx), "gender": parts[1], "slot": parts[2]})

    clipvols: list[dict[str, Any]] = []
    if cv_dir.is_dir():
        for fbx in sorted(cv_dir.glob("SM_ClipVol_*.fbx")):
            parts = fbx.stem.split("_")
            g_tok = parts[-1] if parts else ""
            if g_tok not in want_genders:
                continue
            under_tok = next((p for p in parts if p.startswith("Under")), "")
            slot = under_tok[5:] if under_tok.startswith("Under") else ""
            if slot in CANONICAL_SLOTS:
                clipvols.append({"name": fbx.stem, "src": str(fbx), "gender": g_tok, "slot": slot})

    all_pngs = sorted(tex_dir.glob("T_*.png")) if tex_dir.is_dir() else []
    tier1_slots = sorted({
        p.stem.split("_")[2]
        for p in all_pngs
        if len(p.stem.split("_")) >= 4 and p.stem.endswith("_UtilMask") and p.stem.split("_")[2] in CANONICAL_SLOTS
    })
    textures: list[dict[str, Any]] = []
    t1_defaults = (presets_cfg.get("tier1_defaults") or {}).get(outfit) or {}
    for png in all_pngs:
        parts = png.stem.split("_")
        if len(parts) < 4 or parts[2] not in CANONICAL_SLOTS:
            continue
        slot, kind = parts[2], parts[-1]
        if slot in tier1_slots:
            if kind not in ("N", "UtilMask"):
                continue
            max_sz = int((t1_defaults.get(slot) or {}).get("max_size", 512 if slot in ("Hands", "Feet") else 1024))
        else:
            max_sz = 1024 if slot in ("Hands", "Feet") else 2048
        textures.append({"name": png.stem, "src": str(png), "slot": slot, "kind": kind, "max_size": max_sz})

    tags = {str(t) for t in manifest.get("tags", [])}
    is_full_face = ("FullFaceHelmet" in tags) if full_face_helmet is None else bool(full_face_helmet)
    slots_present = sorted({m["slot"] for m in meshes}, key=lambda s: CANONICAL_SLOTS.index(s))

    return {
        "root": str(root),
        "scripts_ue5_dir": str(Path(__file__).resolve().parent),
        "outfit": outfit,
        "genders": list(want_genders),
        "slots": slots_present,
        "master_material": presets_cfg.get(
            "master_material", "/Game/MurimSim/Outfits/CrimsonAssassin/Materials/M_MurimOutfit_PBR"
        ),
        "skeleton": cfg["defaults"]["male_skeleton_asset"],
        "physics_asset_m": "/Game/MurimSim/Characters/Base/Male/SK_Male_MH_PhysicsAsset",
        "co_paths": {
            "M": cfg["defaults"]["male_co_asset"],
            "F": cfg["defaults"]["female_co_asset"],
        },
        "meshes": meshes,
        "clipvols": clipvols,
        "textures": textures,
        "tier1_slots": tier1_slots,
        "tier1_defaults": t1_defaults,
        "full_face_helmet": is_full_face,
        "cloth_z_override": {
            "M": {"pin_z": pin_z_m, "swing_z": swing_z_m},
            "F": {"pin_z": pin_z_f, "swing_z": swing_z_f},
        },
        "skip_co_wire": bool(skip_co_wire),
        "no_compile": bool(no_compile),
    }


def _build_ue_driver(plan: dict[str, Any]) -> str:
    return (
        "import asyncio, importlib, json, sys, unreal\n"
        f"PLAN = json.loads({json.dumps(json.dumps(plan))})\n"
        "sys.path.insert(0, PLAN['scripts_ue5_dir'])\n"
        "import outfit_ue5_import, outfit_ue5_co_wire\n"
        "importlib.reload(outfit_ue5_import)\n"
        "importlib.reload(outfit_ue5_co_wire)\n"
        "les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)\n"
        "if les and les.is_in_play_in_editor():\n"
        "    les.editor_request_end_play()\n"
        "    await asyncio.sleep(0.5)\n"
        "imp_res = await outfit_ue5_import.import_outfit_assets(PLAN)\n"
        "wire_res = {'skipped': True}\n"
        "if not PLAN['skip_co_wire']:\n"
        "    wire_res = await outfit_ue5_co_wire.wire_outfit_into_cos(PLAN, imp_res)\n"
        "unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)\n"
        "dirty = len(unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages())\n"
        "ok = bool(imp_res.get('ok')) and (PLAN['skip_co_wire'] or bool(wire_res.get('ok')))\n"
        "json.dumps({'ok': ok, 'outfit': PLAN['outfit'], 'import': imp_res, 'co_wire': wire_res, 'dirty_packages': dirty})\n"
    )


def main(argv: list[str] | None = None) -> int:
    root, cfg = load_pipeline_config()
    ap = argparse.ArgumentParser(
        description="General UE 5.9 Outfit Exporter & Mutable CO Wiring CLI (safe --dry-run by default; pass --apply to mutate UE assets)."
    )
    ap.add_argument("--outfit", required=True, help="Outfit folder name under RawAssets/03_Outfits/ (e.g. Ronin, CrimsonAssassin)")
    ap.add_argument("--gender", choices=("both", "male", "female"), default="both")
    ap.add_argument("--apply", action="store_true", help="Opt-in: execute UE 5.9 import, Chaos Cloth bind, CO wiring, and compile via MCP.")
    ap.add_argument("--full-face-helmet", dest="full_face_helmet", action="store_true", default=None, help="Enable FullFaceHelmet HeadSkin/Eyes/Eyebrows hide rule.")
    ap.add_argument("--open-face-head", dest="full_face_helmet", action="store_false", help="Force open-face Head (never hide HeadSkin/Eyes).")
    ap.add_argument("--pin-z-m", type=float, default=0.0, help="Optional Male Torso cloth PinAboveZCm override (0 = auto from mesh bounds).")
    ap.add_argument("--swing-z-m", type=float, default=0.0, help="Optional Male Torso cloth FullSwingZCm override (0 = auto from mesh bounds).")
    ap.add_argument("--pin-z-f", type=float, default=0.0, help="Optional Female Torso cloth PinAboveZCm override (0 = auto from mesh bounds).")
    ap.add_argument("--swing-z-f", type=float, default=0.0, help="Optional Female Torso cloth FullSwingZCm override (0 = auto from mesh bounds).")
    ap.add_argument("--skip-co-wire", action="store_true", help="Import/update UE assets & Chaos Cloth only without modifying CO graphs.")
    ap.add_argument("--no-compile", action="store_true", help="Wire CO graphs without triggering final CO compile.")
    ap.add_argument("--mcp-url", default=cfg["tools"]["ue_mcp_url"])
    args = ap.parse_args(argv)

    plan = build_export_plan(
        root, cfg, args.outfit, args.gender, args.full_face_helmet,
        args.pin_z_m, args.swing_z_m, args.pin_z_f, args.swing_z_f,
        args.skip_co_wire, args.no_compile,
    )

    if not args.apply:
        summary = {
            "ok": True,
            "dry_run": True,
            "outfit": plan["outfit"],
            "genders": plan["genders"],
            "slots": plan["slots"],
            "tier1_slots": plan["tier1_slots"],
            "full_face_helmet": plan["full_face_helmet"],
            "meshes_staged": len(plan["meshes"]),
            "clipvols_staged": len(plan["clipvols"]),
            "textures_staged": len(plan["textures"]),
            "hint": "Re-run with --apply while UE 5.9 Editor MCP is running to execute import and CO wiring.",
        }
        print(f"PIPELINE_RESULT:{json.dumps(summary)}")
        return 0

    mcp = UeMcpClient(args.mcp_url, timeout=300.0)
    mcp.connect()
    raw = mcp.exec_python(_build_ue_driver(plan))
    print(f"PIPELINE_RESULT:{raw}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
