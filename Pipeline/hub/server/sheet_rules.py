"""Sheet/pafta classification, hero selection, and groom UE asset filtering for Pipeline Hub.
Exports: classify_concept_files, classify_qa_files, filter_groom_ue_assets,
         pick_primary_thumbnail, summarize_cloth_qa_reports.
"""
from __future__ import annotations

import re
from typing import Any

from .models import FileEntry

_ARCHIVE_CONCEPT_DIRS = ("sources", "tripo_views", "raw", "archive", "backup")

_ARCHIVE_QA_DIR_TOKENS = (
    "phase1_baseline",
    "phase2_pass",
    "phase2_final",
    "phase2_verified",
    "qf_test",
    "patch_qa",
    "green_cert",
    "ghost_detector_test",
    "infra_qa_verify",
    "preuv_reaudit",
    "/frames",
    "opt1_diag",
    "opt2_diag",
    "opt1_lstraight",
    "opt2_sideswept",
    "mold_align",
    "aaa_diag_renders",
)

_ARCHIVE_QA_FILE_PATTERNS = (
    re.compile(r"^pass\d+_", re.IGNORECASE),
    re.compile(r"before_after", re.IGNORECASE),
    re.compile(r"_pass\d+\.", re.IGNORECASE),
    re.compile(r"patch_compare", re.IGNORECASE),
    re.compile(r"pinch_macro", re.IGNORECASE),
    re.compile(r"all_patches_audit", re.IGNORECASE),
    re.compile(r"step3_postheal", re.IGNORECASE),
    re.compile(r"tripo_preview", re.IGNORECASE),
    re.compile(r"drawstrings_audit", re.IGNORECASE),
)

_SINGLE_ANGLE_RE = re.compile(r"_(front|back|left|right)\.(png|jpg|jpeg|webp)$", re.IGNORECASE)


def _is_archive_concept(entry: FileEntry) -> bool:
    parts = [p.lower() for p in entry.short_dir.replace("\\", "/").split("/") if p]
    return any(tok in parts for tok in _ARCHIVE_CONCEPT_DIRS)


def classify_concept_files(entries: list[FileEntry]) -> list[FileEntry]:
    """Tag concept images as primary 'sheet' or collapsible 'archive' (raw refs / split views)."""
    for e in entries:
        if not e.is_image:
            continue
        if _is_archive_concept(e):
            e.sheet_tier = "archive"
            e.sheet_group = e.short_dir
        else:
            e.sheet_tier = "sheet"
            e.sheet_group = "Concept & 4-View Sheets"
    return entries


def _qa_group_and_order(entry: FileEntry, kind: str) -> tuple[str, int]:
    sd = entry.short_dir.replace("\\", "/").lower()
    nm = entry.name.lower()
    if kind == "groom":
        if "ue5_pie" in sd:
            return "UE5 PIE Final Captures", 10
        if "cycles_preview" in sd:
            return "Cycles Preview Sheets", 20
        if "v13_final" in sd or "final" in sd:
            return "Final Groom Renders", 25
        if "rig_stress" in sd:
            return "Rig Stress & Physics QA", 30
        return "Groom QA Sheets", 40

    if "verified" in nm or "4lod" in nm or "mask_boundary" in nm:
        return "UE5 Verified Proof Sheets", 10
    if "stage_b" in sd or "clipvol" in nm or "neonred" in nm or "neon_red" in nm or "4poses" in nm or "extended_rom" in nm or "gasp_motion" in nm or "tension_heatmap" in nm or "visual_6panel" in nm or "claywire" in nm or "clay_wire" in nm or "xray" in nm:
        return "Stage B — Rig, Motion & ClipVol QA", 20
    if "stage4" in sd or "step4" in nm:
        return "Stage 4 — 2K Bake & PBR", 30
    if "stage3" in sd or "step3" in nm:
        return "Stage 3 — 4K Material & Ghost", 40
    if "stage2" in sd or "step2" in nm:
        return "Stage 2 — UV Audit", 50
    if "stage1b" in sd or "step1b" in nm or "preuv" in nm:
        return "Stage 1B — Pre-UV LP", 60
    if "stage1a" in sd or "step1a" in nm:
        return "Stage 1A — Open HP", 70
    if "stage0" in sd or "step0" in nm:
        return "Stage 0 — Reference Plates", 80
    return "General QA Proof Sheets", 90


def _is_archive_qa(entry: FileEntry, has_pie_final: bool) -> bool:
    sd = "/" + entry.short_dir.replace("\\", "/").strip("/").lower()
    nm = entry.name.lower()
    if any(tok in sd for tok in _ARCHIVE_QA_DIR_TOKENS):
        return True
    if any(pat.search(nm) for pat in _ARCHIVE_QA_FILE_PATTERNS):
        return True
    if "stage0" in sd and _SINGLE_ANGLE_RE.search(nm):
        return True
    if has_pie_final and "ue5_pie" in sd and nm.startswith("pie_") and not nm.startswith("pie_final_"):
        return True
    return False


def _hero_score(entry: FileEntry, kind: str) -> tuple[int, str]:
    nm = entry.name.lower()
    sd = entry.short_dir.replace("\\", "/").lower()
    if kind == "groom":
        if "4view_strip" in nm or "contact_sheet" in nm or "summary" in nm:
            return (0, nm)
        if "pie_final_01" in nm or "pie_final_02" in nm:
            return (1, nm)
        if "v13_final" in sd and ("02_front34" in nm or "01_front" in nm):
            return (2, nm)
        if "cycles_preview" in sd and ("02_front34" in nm or "01_front" in nm):
            return (3, nm)
        if "01_front" in nm:
            return (4, nm)
        return (5, nm)

    if "mask_boundary_48_verified" in nm or "4lod_summary" in nm:
        return (0, nm)
    if "verified" in nm and sd == "qa":
        return (1, nm)
    if "clipvol_proof" in nm or "visual_6panel" in nm:
        return (2, nm)
    if "stage4_claynormal_and_pbr" in nm or "step4_claynormal_and_pbr" in nm:
        return (3, nm)
    if "4poses_textured" in nm or "pbr_standalone_6view" in nm or "pbr_template_6view" in nm:
        return (4, nm)
    if "neonred" in nm or "neon_red" in nm:
        return (5, nm)
    return (6, nm)


def classify_qa_files(entries: list[FileEntry], kind: str) -> list[FileEntry]:
    """Classify QA images into hero / primary proof sheets / debug archive and sort cleanly."""
    imgs = [e for e in entries if e.is_image]
    non_imgs = [e for e in entries if not e.is_image]
    if not imgs:
        return entries

    has_pie_final = any("pie_final_" in e.name.lower() for e in imgs)
    primary: list[FileEntry] = []
    archive: list[FileEntry] = []

    for e in imgs:
        if _is_archive_qa(e, has_pie_final):
            e.sheet_tier = "archive"
            e.sheet_group = e.short_dir
            archive.append(e)
        else:
            grp, _ = _qa_group_and_order(e, kind)
            e.sheet_tier = "sheet"
            e.sheet_group = grp
            primary.append(e)

    if not primary and archive:
        # Fallback: promote best candidate if every image was in an archive folder
        best = min(archive, key=lambda e: _hero_score(e, kind))
        best.sheet_tier = "hero"
        best.sheet_group = _qa_group_and_order(best, kind)[0]
        archive.remove(best)
        primary.append(best)
    elif primary:
        best = min(primary, key=lambda e: _hero_score(e, kind))
        best.sheet_tier = "hero"
        primary.sort(key=lambda e: (0 if e.sheet_tier == "hero" else 1, _qa_group_and_order(e, kind)[1], e.name.lower()))

    archive.sort(key=lambda e: (e.short_dir.lower(), e.name.lower()))
    return primary + archive + non_imgs


def pick_primary_thumbnail(concepts: list[FileEntry], qa_files: list[FileEntry]) -> str:
    """Pick cleanest catalog thumbnail: primary master/4-view concept first, then QA hero."""
    primary_c = [e for e in concepts if e.is_image and e.sheet_tier != "archive"]
    pool = primary_c or [e for e in concepts if e.is_image]
    for e in pool:
        if any(k in e.name.lower() for k in ("master", "concept", "turnaround", "front")):
            return e.rel_path
    if pool:
        return pool[0].rel_path
    hero = next((e for e in qa_files if e.is_image and e.sheet_tier == "hero"), None)
    if hero:
        return hero.rel_path
    qa_imgs = [e for e in qa_files if e.is_image]
    return qa_imgs[0].rel_path if qa_imgs else ""


def filter_groom_ue_assets(entries: list[FileEntry], manifest: dict[str, Any]) -> list[FileEntry]:
    """Filter shared Content/MurimSim/Characters/Grooms .uassets down to this groom only."""
    ue_rel = str(manifest.get("ue_content_dir_rel", "")).replace("\\", "/").rstrip("/").lower()
    if not ue_rel.endswith("/grooms"):
        return entries

    tokens: set[str] = set()
    for raw in (
        manifest.get("id", ""),
        manifest.get("ue_option_name", ""),
        str(manifest.get("raw_dir_rel", "")).replace("\\", "/").rstrip("/").split("/")[-1],
    ):
        val = str(raw).strip().lower()
        if not val:
            continue
        tokens.add(val)
        for prefix in ("hair_", "beard_", "murim_", "mh_sk_hair_"):
            if val.startswith(prefix) and len(val) > len(prefix) + 3:
                tokens.add(val[len(prefix):])

    matched = [e for e in entries if any(tok in e.name.lower() or tok in e.short_dir.lower() for tok in tokens)]
    return matched


def summarize_cloth_qa_reports(reports: list[dict[str, Any]]) -> dict[str, Any] | None:
    """Aggregate qa_cpp_clothing_*.json reports into a compact UI summary badge payload."""
    if not reports:
        return None
    total_scen = 0
    failed_scen = 0
    all_ok = True
    failed_checks: list[str] = []
    for rep in reports:
        fname = str(rep.get("_file", "report")).lower()
        tag = "F" if "female" in fname else ("M" if "male" in fname else "?")
        total_scen += int(rep.get("total", 0))
        failed_scen += int(rep.get("failed", 0))
        if not bool(rep.get("ok", False)) or rep.get("_parse_error"):
            all_ok = False
        for key, label in (
            ("lod_parity", "lod"),
            ("lod1_live", "lod1"),
            ("cloth_flicker", "flicker"),
            ("cloth_recovery", "recovery"),
            ("cross_set", "cross_set"),
        ):
            sub = rep.get(key)
            if isinstance(sub, dict) and sub.get("passed") is False:
                all_ok = False
                failed_checks.append(f"{tag}:{label}")
    return {
        "ok": all_ok,
        "reports": len(reports),
        "total": total_scen,
        "failed": failed_scen,
        "failed_checks": failed_checks,
    }
