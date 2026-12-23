"""Pipeline stage state evaluation (PASS/STALE/TODO/FAIL) and stage action wiring.
Exports: compute_outfit_stages, compute_groom_stages, compute_anim_stages, summarize_stages.
"""
from __future__ import annotations

from typing import Any

from .models import FileEntry, StageInfo, StageState


def _max_mtime(entries: list[FileEntry]) -> float | None:
    return max((e.mtime for e in entries), default=None)


def _evaluate_cloth_qa_stage(
    cloth_qa_files: list[FileEntry],
    cloth_qa_reports: list[dict[str, Any]] | None,
    ue_mtime: float | None,
) -> tuple[StageState, str, str, float | None]:
    cloth_qa_mtime = _max_mtime(cloth_qa_files)
    if cloth_qa_mtime is None:
        return "todo", "Not verified yet", "Run live UE 5.9 C++ 3D Cloth, Flicker, Recovery & LOD Parity QA.", None

    reports = cloth_qa_reports or []
    fail_tags: list[str] = []
    total_scenarios = 0
    for rep in reports:
        fname = str(rep.get("_file", "report"))
        tag = "female" if "female" in fname.lower() else ("male" if "male" in fname.lower() else fname)
        if rep.get("_parse_error"):
            fail_tags.append(f"{tag}:parse_error")
            continue
        sub_fails: list[str] = []
        n_total = int(rep.get("total", 0))
        n_failed = int(rep.get("failed", 0))
        total_scenarios += n_total
        if n_failed > 0:
            sub_fails.append(f"{n_failed}/{n_total} scen")
        for key, label in (
            ("lod_parity", "lod"),
            ("lod1_live", "lod1"),
            ("cloth_flicker", "flicker"),
            ("cloth_recovery", "recovery"),
            ("cross_set", "cross_set"),
        ):
            sub = rep.get(key)
            if isinstance(sub, dict) and sub.get("passed") is False:
                sub_fails.append(label)
        if not bool(rep.get("ok", False)) or sub_fails:
            fail_tags.append(f"{tag}({', '.join(sub_fails) or 'ok=false'})")

    if fail_tags:
        return (
            "fail",
            f"FAIL · {'; '.join(fail_tags)}",
            "Live UE 5.9 C++ Cloth/LOD QA failed — inspect qa_cpp_clothing_*.json.",
            cloth_qa_mtime,
        )
    if ue_mtime and ue_mtime > cloth_qa_mtime + 2.0:
        return (
            "stale",
            f"STALE ({len(cloth_qa_files)} report(s))",
            "UE5 assets changed after last live C++ Cloth & LOD QA run.",
            cloth_qa_mtime,
        )
    if reports:
        return (
            "pass",
            f"{len(reports)}/{len(reports)} PASS ({total_scenarios} scen)",
            "Live UE 5.9 C++ 3D Cloth, Flicker, Recovery & LOD Parity QA passed.",
            cloth_qa_mtime,
        )
    return "todo", "Unparsed report", "Re-run live UE 5.9 C++ Cloth & LOD QA.", cloth_qa_mtime


def _pick_gender_blends(
    manifest: dict[str, Any],
    master_blends: list[FileEntry],
    gender: str,
) -> list[FileEntry]:
    token = "_m." if gender == "male" else "_f."
    matches = [e for e in master_blends if token in e.name.lower()]
    blend_rel = str(manifest.get("genders", {}).get(gender, {}).get("blend_rel", "")).replace("\\", "/").lower()
    if blend_rel:
        preferred = [e for e in matches if e.rel_path.lower().endswith(blend_rel)]
        if preferred:
            return preferred + [e for e in matches if e not in preferred]
    return matches


def _clipvol_action_params(manifest: dict[str, Any]) -> dict[str, str]:
    genders_cfg = manifest.get("genders", {})
    g_codes = [code for key, code in (("male", "M"), ("female", "F")) if genders_cfg.get(key, {}).get("enabled")]
    slot_map = {"torso": "UnderTorso", "legs": "UnderLegs", "feet": "UnderFeet"}
    slot_keys: list[str] = []
    for gcfg in genders_cfg.values():
        for sk in gcfg.get("mask_names", {}):
            mapped = slot_map.get(str(sk).lower())
            if mapped and mapped not in slot_keys:
                slot_keys.append(mapped)
    return {
        "genders": ",".join(g_codes) if g_codes else "M,F",
        "slots": ",".join(slot_keys) if slot_keys else "UnderTorso,UnderLegs,UnderFeet",
    }


def compute_outfit_stages(
    manifest: dict[str, Any],
    files: dict[str, list[FileEntry]],
    qa_summary: dict[str, Any] | None,
    cloth_qa_reports: list[dict[str, Any]] | None = None,
) -> list[StageInfo]:
    concepts = [e for e in files["concepts"] if e.is_image and e.sheet_tier != "archive"] or [
        e for e in files["concepts"] if e.is_image
    ]
    blends = [e for e in files["source"] if e.is_blend]
    master_blends = [
        e for e in blends
        if "bake" not in e.short_dir.lower()
        and "_baked" not in e.name.lower()
        and not e.name.lower().startswith("_staging")
        and "_backup" not in e.name.lower()
    ]
    male_blends = _pick_gender_blends(manifest, master_blends, "male")
    female_blends = _pick_gender_blends(manifest, master_blends, "female")
    female_enabled = bool(manifest.get("genders", {}).get("female", {}).get("enabled", True))
    textures = [e for e in files["textures"] if e.is_image]
    bc_textures = [e for e in textures if e.name.lower().endswith("_bc.png")]
    tint_masks = [e for e in textures if "tintmask" in e.name.lower()]
    util_masks = [e for e in textures if "utilmask" in e.name.lower()]
    clip_vols = [e for e in files["exports"] if e.ext == ".fbx" and ("clipvol" in e.rel_path.lower() or "clipvolumes" in e.rel_path.lower())]
    legacy_masks = [e for e in files["exports"] if e.ext == ".fbx" and "mask" in e.rel_path.lower()]
    has_legacy_manifest = any(
        str(v).startswith("SK_Mask_")
        for g in manifest.get("genders", {}).values()
        for v in g.get("mask_names", {}).values()
    )
    uses_clipvol = not has_legacy_manifest
    masks = clip_vols if clip_vols else legacy_masks
    ue_assets = files["ue_assets"]
    qa_files = files["qa"]

    src_mtime = _max_mtime(male_blends + female_blends)
    mask_mtime = _max_mtime(masks)
    ue_mtime = _max_mtime(ue_assets)
    mask_qa_files = [e for e in qa_files if e.ext == ".json" and "mask_boundary_48" in e.name.lower()]
    qa_mtime = _max_mtime(mask_qa_files) or _max_mtime(qa_files)

    mask_state: StageState = "todo"
    mask_reason = "Generate watertight 3D SM_ClipVol_* clip volumes (LOD 0–3)." if uses_clipvol else "Generate BVH masks / 3D ClipVolumes from Blender source."
    if mask_mtime is not None:
        if src_mtime and src_mtime > mask_mtime + 2.0:
            mask_state = "stale"
            mask_reason = "Source .blend changed after last mask / ClipVolume export."
        else:
            mask_state = "pass"
            mask_reason = "3D ClipVolumes are up to date with source .blend." if clip_vols else "Masks are up to date with source .blend."

    ue_state: StageState = "todo"
    ue_reason = "Register Child-CO & import meshes/masks into UE 5.9."
    if ue_mtime is not None:
        if mask_mtime and mask_mtime > ue_mtime + 2.0:
            ue_state = "stale"
            ue_reason = "Mask FBX exported newer than UE5 .uasset — re-import & compile CO."
        elif src_mtime and src_mtime > ue_mtime + 2.0:
            ue_state = "stale"
            ue_reason = "Blender source updated after UE5 import."
        else:
            ue_state = "pass"
            ue_reason = "UE5 meshes, masks & CO are synchronized."

    ue_action_id = ""
    ue_action_label = ""
    if ue_assets and masks:
        ue_action_id = "reimport_masks_ue5"
        ue_action_label = "Re-Import & Compile"
    elif male_blends or masks or textures:
        ue_action_id = "register_outfit_child_co"
        ue_action_label = "Register Child-CO"

    qa_state: StageState = "todo"
    qa_detail = "Not verified yet"
    qa_reason = "Run 48-scenario Leave-One-Out + Animated Mask QA Gate."
    if qa_summary and "total_tests" in qa_summary:
        failed = int(qa_summary.get("failed_tests", 0))
        rigid_fails = len(qa_summary.get("rigid_pen_fails", []))
        total = int(qa_summary.get("total_tests", 0))
        if failed > 0 or rigid_fails > 0:
            qa_state = "fail"
            qa_detail = f"FAIL ({failed} mask / {rigid_fails} rigid)"
            qa_reason = "Inspect failed cases and regenerate masks."
        elif ue_mtime and qa_mtime and ue_mtime > qa_mtime + 2.0:
            qa_state = "stale"
            qa_detail = f"STALE (prev {total}/{total})"
            qa_reason = "UE5 assets changed after last QA run."
        else:
            qa_state = "pass"
            qa_detail = f"{total}/{total} PASS"
            qa_reason = "All 48 Leave-One-Out, animated & physique cases passed."

    female_state: StageState = "pass" if female_blends else ("na" if not female_enabled else "todo")
    tex_tags = [t for t in (f"{len(tint_masks)} dye" if tint_masks else "", f"{len(util_masks)} tier1" if util_masks else "") if t]
    tex_detail = (f"{len(textures)} map(s)" + (f" · {' · '.join(tex_tags)}" if tex_tags else "")) if textures else "No source textures"

    cloth_qa_files = [e for e in qa_files if e.ext == ".json" and "qa_cpp_clothing" in e.name.lower()]
    cloth_state, cloth_detail, cloth_reason, cloth_qa_mtime = _evaluate_cloth_qa_stage(
        cloth_qa_files, cloth_qa_reports, ue_mtime
    )

    mask_label = "5. 3D ClipVol" if uses_clipvol else "5. BVH Masks"
    mask_detail = (
        f"{len(clip_vols)} ClipVol FBX" if (uses_clipvol and clip_vols)
        else (f"{len(clip_vols)} ClipVol · {len(legacy_masks)} Mask" if (clip_vols and legacy_masks)
              else (f"{len(masks)} mask FBX" if masks else "Not generated"))
    )
    mask_action_id = ("generate_clip_volumes" if uses_clipvol else "generate_bvh_masks") if male_blends else ""
    mask_action_label = "Build ClipVolumes" if uses_clipvol else "Generate Masks"

    return [
        StageInfo(id="concept", label="1. Concept", domain="concept", state="pass" if concepts else "todo",
                  detail=f"{len(concepts)} sheet(s)" if concepts else "Add concept images",
                  reason="Drop concept art in Concepts tab." if not concepts else "Reference art ready."),
        StageInfo(id="male_source", label="2. Male Rig", domain="blender", state="pass" if male_blends else "todo",
                  detail=male_blends[0].name if male_blends else "Missing Male .blend",
                  reason="Author Male fit on Normal Base in Blender." if not male_blends else "Male Blender source ready."),
        StageInfo(id="female_source", label="3. Female Fit", domain="blender", state=female_state,
                  detail=female_blends[0].name if female_blends else "Pending M→F",
                  reason="Transfer Male fit to Female template." if not female_blends else "Female Blender source ready.",
                  action_id="transfer_male_to_female" if (male_blends and female_enabled) else "",
                  action_label="M→F Transfer"),
        StageInfo(id="textures", label="4. PBR & Dye", domain="blender", state="pass" if textures else "todo",
                  detail=tex_detail,
                  reason="Bake BC/N/ORM + RGB TintMask." if not textures else "Textures & dye masks ready.",
                  action_id="generate_dye_tintmask" if bc_textures else "",
                  action_label="Gen TintMask"),
        StageInfo(id="bvh_masks", label=mask_label, domain="blender", state=mask_state,
                  detail=mask_detail, reason=mask_reason,
                  action_id=mask_action_id, action_label=mask_action_label,
                  action_params=_clipvol_action_params(manifest) if uses_clipvol else {"gender": "male"},
                  mtime=mask_mtime),
        StageInfo(id="ue_import", label="6. UE5 & CO", domain="ue5", state=ue_state,
                  detail=f"{len(ue_assets)} .uasset" if ue_assets else "Not imported", reason=ue_reason,
                  action_id=ue_action_id, action_label=ue_action_label, mtime=ue_mtime),
        StageInfo(id="qa_gate", label="7. 48-Case QA", domain="qa", state=qa_state,
                  detail=qa_detail, reason=qa_reason,
                  action_id="run_mask_qa_48" if ue_assets else "", action_label="Run 48-Case QA", mtime=qa_mtime),
        StageInfo(id="cloth_qa", label="8. Cloth & LOD QA", domain="qa", state=cloth_state,
                  detail=cloth_detail, reason=cloth_reason,
                  action_id="run_cloth_qa_ue5" if ue_assets else "", action_label="Run Cloth QA", mtime=cloth_qa_mtime),
    ]


def compute_groom_stages(
    files: dict[str, list[FileEntry]],
    qa_summary: dict[str, Any] | None = None,
) -> list[StageInfo]:
    concepts = [e for e in files["concepts"] if e.is_image]
    sources = files["source"]
    blends = [e for e in sources if e.is_blend]
    exports = files["exports"]
    ue_assets = files["ue_assets"]
    qa_files = files["qa"]

    qa_state: StageState = "pass" if qa_files else "todo"
    qa_detail = f"{len(qa_files)} artifact(s)" if qa_files else "Run 10-gate QA"
    qa_reason = "v13 forensic & rig stress proof sheets ready." if qa_files else "Run Blender 10-Gate Haircard AAA QA."
    if qa_summary and "passed_gates" in qa_summary and "total_gates" in qa_summary:
        passed_g = int(qa_summary["passed_gates"])
        total_g = int(qa_summary["total_gates"])
        ok = bool(qa_summary.get("overall_passed", passed_g == total_g))
        qa_state = "pass" if ok else "fail"
        qa_detail = f"{passed_g}/{total_g} {'PASS' if ok else 'FAIL'}"
        qa_reason = "All 10 Blender haircard AAA gates passed." if ok else f"Failed: {', '.join(qa_summary.get('failed_gates', []))}"

    return [
        StageInfo(id="concept", label="1. Concept", domain="concept", state="pass" if concepts else "todo",
                  detail=f"{len(concepts)} ref(s)", reason="Hair reference turnaround ready." if concepts else "Add hair concept."),
        StageInfo(id="source", label="2. Mold & Groom", domain="blender", state="pass" if sources else "todo",
                  detail=f"{len(sources)} source(s)", reason="Blender hair mold & strands present." if sources else "Create scalp mold."),
        StageInfo(id="exports", label="3. Haircards & Rig", domain="blender", state="pass" if exports else "todo",
                  detail=f"{len(exports)} export(s)", reason="Haircard mesh & KawaiiPhysics rig exported." if exports else "Export UE5 haircards."),
        StageInfo(id="ue_import", label="4. UE5 Groom", domain="ue5", state="pass" if ue_assets else "todo",
                  detail=f"{len(ue_assets)} .uasset", reason="Imported into UE 5.9 Grooms." if ue_assets else "Import into UE5."),
        StageInfo(id="qa_gate", label="5. Scalp & Rig QA", domain="qa", state=qa_state,
                  detail=qa_detail, reason=qa_reason,
                  action_id="run_haircard_qa" if blends else "", action_label="Run AAA Gate",
                  mtime=_max_mtime(qa_files)),
    ]


def compute_anim_stages(files: dict[str, list[FileEntry]]) -> list[StageInfo]:
    rigs = [e for e in files["source"] if "master_rigs" in e.rel_path.lower()]
    raw_mc = [e for e in files["source"] if "raw_mocap" in e.rel_path.lower()]
    casc = [e for e in files["source"] if "work_cascadeur" in e.rel_path.lower()]
    ue_anims = files["ue_assets"]
    return [
        StageInfo(id="rigs", label="1. Master Rigs", domain="mocap", state="pass" if rigs else "todo",
                  detail=f"{len(rigs)} rig(s)", reason="Cascadeur master & katana rigs present."),
        StageInfo(id="raw_mocap", label="2. Raw Mocap", domain="mocap", state="pass" if raw_mc else "todo",
                  detail=f"{len(raw_mc)} take(s)", reason="Raw mocap FBX/BVH captures ready."),
        StageInfo(id="cascadeur", label="3. Cascadeur", domain="mocap", state="pass" if casc else "todo",
                  detail=f"{len(casc)} scene(s)", reason="AutoPhysics/Fulcrum cleaned .casc scenes."),
        StageInfo(id="ue_import", label="4. UE5 Anims", domain="ue5", state="pass" if ue_anims else "todo",
                  detail=f"{len(ue_anims)} .uasset", reason="Imported AnimSequences ready for PIE & QA."),
    ]


def summarize_stages(stages: list[StageInfo]) -> tuple[StageState, int, str]:
    active = [s for s in stages if s.state != "na"]
    if not active:
        return "todo", 0, "Add files to begin."
    passed = sum(1 for s in active if s.state == "pass")
    pct = int(round(100 * passed / len(active)))
    for target in ("fail", "stale", "todo"):
        hit = next((s for s in active if s.state == target), None)
        if hit:
            return target, pct, f"{hit.label}: {hit.reason or hit.detail}"
    return "pass", 100, "All pipeline stages verified & up to date."
