"""Scans Pipeline/manifests, RawAssets, and Content/MurimSim to build AssetSummary & AssetDetail models.
Exports: scan_all_assets, scan_asset_detail.
"""
from __future__ import annotations

import json
from pathlib import Path
from typing import Any

from .config import PipelinePaths
from .models import AssetDetail, AssetSummary, FileEntry, SlotCard
from .sheet_rules import (
    classify_concept_files,
    classify_qa_files,
    filter_groom_ue_assets,
    pick_primary_thumbnail,
    summarize_cloth_qa_reports,
)
from .stage_rules import compute_anim_stages, compute_groom_stages, compute_outfit_stages, summarize_stages

IMAGE_EXTS = {".png", ".jpg", ".jpeg", ".webp"}
SLOT_TOKENS = (
    "head", "torso", "hands", "legs", "feet",
    "scalp", "ponytail", "bangs", "crown_nape",
    "locomotion", "combat", "interactions",
)
SLOT_LABELS = {
    "head": "Headgear",
    "torso": "Torso / Robe",
    "hands": "Hands / Gloves",
    "legs": "Legs / Trousers",
    "feet": "Feet / Boots",
    "scalp": "Scalp Cap",
    "ponytail": "Ponytail",
    "bangs": "Bangs / Fringe",
    "crown_nape": "Crown / Nape",
    "locomotion": "Locomotion",
    "combat": "Combat",
    "interactions": "Interactions",
}


def _infer_slot(filename: str) -> str:
    low = filename.lower()
    for tok in SLOT_TOKENS:
        if f"_{tok}" in low or f"{tok}_" in low or f"under{tok}" in low or low.startswith(tok):
            return tok
    return ""


def _collect_files(paths: PipelinePaths, folder: Path, base_dir: Path, group: str) -> list[FileEntry]:
    if not folder.is_dir():
        return []
    entries: list[FileEntry] = []
    for f in sorted(folder.rglob("*")):
        if not f.is_file() or f.name.endswith(".blend1"):
            continue
        ext = f.suffix.lower()
        st = f.stat()
        try:
            short_dir = f.parent.relative_to(base_dir).as_posix()
            if short_dir == ".":
                short_dir = folder.name
        except ValueError:
            short_dir = folder.name
        entries.append(
            FileEntry(
                name=f.name,
                rel_path=paths.to_rel(f),
                short_dir=short_dir,
                group=group,
                ext=ext,
                size_bytes=st.st_size,
                mtime=st.st_mtime,
                is_image=ext in IMAGE_EXTS,
                is_blend=ext == ".blend",
                slot_hint=_infer_slot(f.name),
            )
        )
    return entries


def _max_mtime(entries: list[FileEntry]) -> float | None:
    return max((e.mtime for e in entries), default=None)


def _read_latest_qa_json(paths: PipelinePaths, qa_entries: list[FileEntry]) -> dict[str, Any] | None:
    json_files = sorted([e for e in qa_entries if e.ext == ".json"], key=lambda e: e.mtime, reverse=True)
    fallback: dict[str, Any] | None = None
    for jf in json_files:
        try:
            parsed = json.loads(paths.resolve_safe(jf.rel_path).read_text(encoding="utf-8"))
        except Exception:
            continue
        if isinstance(parsed, dict) and ("total_tests" in parsed or "passed_gates" in parsed):
            return parsed
        if fallback is None and isinstance(parsed, dict):
            fallback = parsed
    return fallback


def _read_cloth_qa_reports(paths: PipelinePaths, qa_entries: list[FileEntry]) -> list[dict[str, Any]]:
    reports: list[dict[str, Any]] = []
    for jf in sorted(
        [e for e in qa_entries if e.ext == ".json" and "qa_cpp_clothing" in e.name.lower()],
        key=lambda e: e.name.lower(),
    ):
        try:
            parsed = json.loads(paths.resolve_safe(jf.rel_path).read_text(encoding="utf-8"))
        except Exception as exc:
            reports.append({"_file": jf.name, "ok": False, "_parse_error": str(exc)})
            continue
        if isinstance(parsed, dict):
            reports.append({"_file": jf.name, **parsed})
        else:
            reports.append({"_file": jf.name, "ok": False, "_parse_error": "invalid_json_root"})
    return reports


def _build_slot_cards(slots: list[str], files: dict[str, list[FileEntry]]) -> list[SlotCard]:
    cards: list[SlotCard] = []
    for slot in slots:
        def _match(entry: FileEntry) -> bool:
            return entry.slot_hint == slot or slot in entry.name.lower() or slot in entry.short_dir.lower()

        c_imgs = [e for e in files["concepts"] if e.is_image and e.sheet_tier != "archive" and _match(e)]
        src = [e for e in files["source"] if _match(e)]
        exp = [e for e in files["exports"] if _match(e)]
        tex = [e for e in files["textures"] if _match(e)]
        ue = [e for e in files["ue_assets"] if _match(e)]
        cards.append(
            SlotCard(
                slot=slot,
                label=SLOT_LABELS.get(slot, slot.title()),
                concept_rel=c_imgs[0].rel_path if c_imgs else "",
                source_count=len(src),
                export_count=len(exp),
                texture_count=len(tex),
                ue_count=len(ue),
                total_count=len(c_imgs) + len(src) + len(exp) + len(tex) + len(ue),
            )
        )
    return cards


def _build_asset_detail(paths: PipelinePaths, manifest_path: Path) -> AssetDetail:
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    kind = manifest["kind"]
    raw_dir = paths.resolve_safe(manifest["raw_dir_rel"])
    ue_dir = paths.resolve_safe(manifest["ue_content_dir_rel"])

    if kind == "animation":
        files = {
            "concepts": _collect_files(paths, raw_dir / "Previews", raw_dir, "concepts"),
            "source": (
                _collect_files(paths, raw_dir / "Master_Rigs", raw_dir, "source")
                + _collect_files(paths, raw_dir / "Raw_Mocap", raw_dir, "source")
                + _collect_files(paths, raw_dir / "Work_Cascadeur", raw_dir, "source")
            ),
            "textures": [],
            "exports": _collect_files(paths, raw_dir / "Exports_UE5", raw_dir, "exports"),
            "qa": [],
            "ue_assets": _collect_files(paths, ue_dir, ue_dir, "ue_assets"),
        }
        qa_summary = None
        cloth_qa_summary = None
        stages = compute_anim_stages(files)
    else:
        ue_entries = _collect_files(paths, ue_dir, ue_dir, "ue_assets")
        if kind == "groom":
            ue_entries = filter_groom_ue_assets(ue_entries, manifest)
        files = {
            "concepts": classify_concept_files(_collect_files(paths, raw_dir / "concepts", raw_dir, "concepts")),
            "source": _collect_files(paths, raw_dir / "source", raw_dir, "source"),
            "textures": _collect_files(paths, raw_dir / "textures", raw_dir, "textures"),
            "exports": _collect_files(paths, raw_dir / "exports", raw_dir, "exports"),
            "qa": classify_qa_files(_collect_files(paths, raw_dir / "qa", raw_dir, "qa"), kind),
            "ue_assets": ue_entries,
        }
        qa_summary = _read_latest_qa_json(paths, files["qa"])
        cloth_qa_reports = _read_cloth_qa_reports(paths, files["qa"]) if kind == "outfit" else []
        cloth_qa_summary = summarize_cloth_qa_reports(cloth_qa_reports) if kind == "outfit" else None
        stages = (
            compute_outfit_stages(manifest, files, qa_summary, cloth_qa_reports=cloth_qa_reports)
            if kind == "outfit"
            else compute_groom_stages(files, qa_summary)
        )

    overall, pct, next_hint = summarize_stages(stages)
    all_entries = [e for group in files.values() for e in group]
    slots = list(manifest.get("slots", []))
    return AssetDetail(
        id=manifest["id"],
        name=manifest["name"],
        kind=kind,
        category=manifest.get("category", ""),
        description=manifest.get("description", ""),
        overall_state=overall,
        progress_pct=pct,
        thumbnail_rel=pick_primary_thumbnail(files["concepts"], files["qa"]),
        tags=list(manifest.get("tags", [])),
        genders={g: bool(cfg.get("enabled", False)) for g, cfg in manifest.get("genders", {}).items()},
        counts={k: len(v) for k, v in files.items()},
        stages=stages,
        next_action_hint=next_hint,
        last_modified=_max_mtime(all_entries) or manifest_path.stat().st_mtime,
        raw_dir_rel=manifest["raw_dir_rel"],
        ue_content_dir_rel=manifest["ue_content_dir_rel"],
        ue_option_name=manifest.get("ue_option_name", ""),
        slots=slots,
        slot_cards=_build_slot_cards(slots, files),
        manifest=manifest,
        files=files,
        qa_summary=qa_summary,
        cloth_qa_summary=cloth_qa_summary,
    )


def scan_all_assets(paths: PipelinePaths) -> list[AssetSummary]:
    if not paths.manifests_root.is_dir():
        return []
    summaries = [
        AssetSummary(**_build_asset_detail(paths, mp).model_dump(include=set(AssetSummary.model_fields)))
        for mp in sorted(paths.manifests_root.rglob("*.json"))
    ]
    summaries.sort(key=lambda a: ({"outfit": 0, "groom": 1, "animation": 2}.get(a.kind, 9), -a.progress_pct, a.name))
    return summaries


def scan_asset_detail(paths: PipelinePaths, asset_id: str) -> AssetDetail | None:
    if not paths.manifests_root.is_dir():
        return None
    for mp in paths.manifests_root.rglob("*.json"):
        try:
            data = json.loads(mp.read_text(encoding="utf-8"))
        except Exception:
            continue
        if data.get("id") == asset_id:
            return _build_asset_detail(paths, mp)
    return None
