"""Local OS/DCC actions: open in Blender, reveal in Explorer, upload concept, scaffold asset.
Exports: open_in_blender, reveal_in_explorer, save_concept_upload, create_asset_scaffold.
"""
from __future__ import annotations

import json
import re
import subprocess
from pathlib import Path
from typing import Any

from .config import PipelinePaths
from .models import CreateAssetRequest
from .scanner import scan_asset_detail

ALLOWED_IMG_EXTS = {".png", ".jpg", ".jpeg", ".webp"}


def _slugify(name: str) -> str:
    return re.sub(r"[^a-z0-9]+", "_", name.strip().lower()).strip("_")


def _pascal_name(name: str) -> str:
    parts = re.findall(r"[A-Za-z0-9]+", name)
    return "".join(p[:1].upper() + p[1:] for p in parts)


def open_in_blender(paths: PipelinePaths, rel_path: str) -> dict[str, Any]:
    target = paths.resolve_safe(rel_path)
    if not target.is_file() or target.suffix.lower() != ".blend":
        raise ValueError(f"Valid .blend file required: {rel_path}")
    if not paths.blender_exe.is_file():
        raise FileNotFoundError(f"Blender executable not found: {paths.blender_exe}")
    subprocess.Popen([str(paths.blender_exe), str(target)], cwd=str(target.parent))
    return {"ok": True, "opened": rel_path}


def reveal_in_explorer(paths: PipelinePaths, rel_path: str) -> dict[str, Any]:
    target = paths.resolve_safe(rel_path)
    if target.is_file():
        subprocess.Popen(["explorer.exe", f"/select,{target}"])
    elif target.is_dir():
        subprocess.Popen(["explorer.exe", str(target)])
    else:
        raise FileNotFoundError(f"Path not found: {rel_path}")
    return {"ok": True, "revealed": rel_path}


def save_concept_upload(paths: PipelinePaths, asset_id: str, filename: str, content: bytes) -> dict[str, Any]:
    detail = scan_asset_detail(paths, asset_id)
    if detail is None:
        raise ValueError(f"Asset not found: {asset_id}")
    safe_name = Path(filename).name
    ext = Path(safe_name).suffix.lower()
    if ext not in ALLOWED_IMG_EXTS:
        raise ValueError(f"Unsupported image format: {ext}")
    concepts_dir = paths.resolve_safe(detail.raw_dir_rel) / ("Previews" if detail.kind == "animation" else "concepts")
    concepts_dir.mkdir(parents=True, exist_ok=True)
    out_file = concepts_dir / safe_name
    out_file.write_bytes(content)
    return {"ok": True, "rel_path": paths.to_rel(out_file), "size_bytes": len(content)}


def create_asset_scaffold(paths: PipelinePaths, req: CreateAssetRequest) -> dict[str, Any]:
    asset_id = _slugify(req.name)
    folder_name = _pascal_name(req.name)
    if not asset_id or not folder_name:
        raise ValueError("Invalid asset name.")

    kind_map = {
        "outfit": ("outfits", "RawAssets/03_Outfits", "Content/MurimSim/Outfits", ["head", "torso", "hands", "legs", "feet"]),
        "groom": ("grooms", "RawAssets/04_Grooms", "Content/MurimSim/Characters/Grooms", ["scalp", "main", "bangs"]),
        "animation": ("animations", "RawAssets/04_Animations", "Content/MurimSim/Animations", ["locomotion", "combat"]),
    }
    m_sub, raw_base, ue_base, default_slots = kind_map[req.kind]
    manifest_file = paths.manifests_root / m_sub / f"{asset_id}.json"
    if manifest_file.exists():
        raise ValueError(f"Asset manifest already exists: {asset_id}")

    raw_rel = f"{raw_base}/{folder_name}"
    ue_rel = f"{ue_base}/{folder_name}" if req.kind == "outfit" else ue_base
    raw_dir = paths.resolve_safe(raw_rel)

    for sub in ("concepts", "source", "textures", "exports", "qa"):
        (raw_dir / sub).mkdir(parents=True, exist_ok=True)
    if req.kind == "outfit":
        (raw_dir / "exports" / "ClipVolumes").mkdir(parents=True, exist_ok=True)
        (raw_dir / "exports" / "Masks").mkdir(parents=True, exist_ok=True)

    manifest = {
        "id": asset_id,
        "name": req.name.strip(),
        "kind": req.kind,
        "category": req.category.strip() or ("Outfit Set" if req.kind == "outfit" else "Hair"),
        "description": req.description.strip() or f"Standardized {req.kind} pack ready for concepts & Blender source.",
        "raw_dir_rel": raw_rel,
        "ue_content_dir_rel": ue_rel,
        "genders": {
            "male": {
                "enabled": req.male_enabled,
                "blend_rel": f"source/{asset_id}_m.blend" if req.male_enabled else "",
                "body_obj": "SK_Male_MH_Body" if req.kind == "outfit" else "SK_Male_MH_Head",
                "slot_objs": {},
                "mask_names": {},
            },
            "female": {
                "enabled": req.female_enabled,
                "blend_rel": f"source/{asset_id}_f.blend" if req.female_enabled else "",
                "body_obj": "SK_Female_MH_Body" if req.kind == "outfit" else "SK_Female_MH_Head",
                "slot_objs": {},
                "mask_names": {},
            },
        },
        "slots": default_slots,
        "tags": ["NewPack"],
        "ue_option_name": folder_name,
    }
    manifest_file.parent.mkdir(parents=True, exist_ok=True)
    manifest_file.write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    return {"ok": True, "id": asset_id, "manifest_rel": paths.to_rel(manifest_file), "raw_dir_rel": raw_rel}
