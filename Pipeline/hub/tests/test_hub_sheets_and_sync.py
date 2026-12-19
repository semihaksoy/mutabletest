"""Pytest coverage for Pipeline Hub sheet/pafta classification, groom UE filtering, and ClipVol sync.
Exports: pytest test cases.
"""
from __future__ import annotations

from pathlib import Path

from fastapi.testclient import TestClient

from Pipeline.hub.server.app import create_app
from Pipeline.hub.server.config import load_paths
from Pipeline.hub.server.job_builders import build_job_command

PROJECT_ROOT = Path(__file__).resolve().parents[3]


def test_qa_hero_sheets_and_archive_separation():
    app = create_app(project_root=PROJECT_ROOT, enable_watcher=False)
    client = TestClient(app)

    # Static qa_view.js must serve cleanly
    assert client.get("/static/js/qa_view.js").status_code == 200

    # 1. CrimsonAssassin: verified 48-case hero, qf_test/phase1 archived, cloth_qa_summary present
    crimson = client.get("/api/assets/crimson_assassin").json()
    c_qa = [f for f in crimson["files"]["qa"] if f["is_image"]]
    c_hero = [f for f in c_qa if f["sheet_tier"] == "hero"]
    assert len(c_hero) == 1
    assert c_hero[0]["name"] == "qa_mask_boundary_48_verified.png"
    c_arch = {f["rel_path"] for f in c_qa if f["sheet_tier"] == "archive"}
    assert any("qf_test" in p for p in c_arch)
    assert any("phase1_baseline" in p for p in c_arch)
    assert crimson["cloth_qa_summary"] is not None
    assert crimson["cloth_qa_summary"]["ok"] is False

    # Male Rig must pick crimson_assassin_m.blend (never _staging_*)
    c_stages = {s["id"]: s for s in crimson["stages"]}
    assert c_stages["male_source"]["detail"] == "crimson_assassin_m.blend"
    assert c_stages["bvh_masks"]["label"] == "5. 3D ClipVol"
    assert c_stages["bvh_masks"]["action_id"] == "generate_clip_volumes"

    # 2. DefaultBase: hero must be a high-priority proof sheet (not Step1B_360_Iso_A), debug dirs archived
    db = client.get("/api/assets/default_base").json()
    db_qa = [f for f in db["files"]["qa"] if f["is_image"]]
    db_hero = [f for f in db_qa if f["sheet_tier"] == "hero"]
    assert len(db_hero) == 1
    assert db_hero[0]["name"] in ("DefaultBase_M_Legs_ClipVol_Proof.png", "DefaultBase_M_Legs_Visual_6Panel.png")
    db_arch = {f["rel_path"] for f in db_qa if f["sheet_tier"] == "archive"}
    assert any("ghost_detector_test" in p for p in db_arch)
    assert any("infra_qa_verify" in p for p in db_arch)

    # 3. ShortCurtain: hero is 4-view strip, opt1/opt2/mold_align archived
    sc = client.get("/api/assets/murim_shortcurtain_01").json()
    sc_qa = [f for f in sc["files"]["qa"] if f["is_image"]]
    sc_hero = [f for f in sc_qa if f["sheet_tier"] == "hero"]
    assert len(sc_hero) == 1
    assert sc_hero[0]["name"] == "shortcurtain_4view_strip.png"
    sc_arch = {f["rel_path"] for f in sc_qa if f["sheet_tier"] == "archive"}
    assert any("mold_align" in p for p in sc_arch)
    assert any("opt1_" in p for p in sc_arch)
    assert any("tripo_views" in f["rel_path"] and f["sheet_tier"] == "archive" for f in sc["files"]["concepts"])

    # 4. HighPonytail: hero is front/front34 final render, frames/ archived
    hp = client.get("/api/assets/murim_highponytail_01").json()
    hp_qa = [f for f in hp["files"]["qa"] if f["is_image"]]
    hp_hero = [f for f in hp_qa if f["sheet_tier"] == "hero"]
    assert len(hp_hero) == 1
    assert "v13_final" in hp_hero[0]["short_dir"]
    assert hp_hero[0]["name"].startswith(("01_", "02_"))
    assert all(f["sheet_tier"] == "archive" for f in hp_qa if "frames" in f["short_dir"])

    # 5. Concept raw sources archived for DemonSectElder & IndigoScholarMartial
    indigo = client.get("/api/assets/indigo_scholar_martial").json()
    i_concepts = [f for f in indigo["files"]["concepts"] if f["is_image"]]
    assert sum(1 for f in i_concepts if f["sheet_tier"] == "sheet") == 1
    assert sum(1 for f in i_concepts if f["sheet_tier"] == "archive") >= 5


def test_groom_ue_asset_filtering_and_clipvol_slot_inference():
    app = create_app(project_root=PROJECT_ROOT, enable_watcher=False)
    client = TestClient(app)

    hp = client.get("/api/assets/murim_highponytail_01").json()
    sc = client.get("/api/assets/murim_shortcurtain_01").json()
    assert 1 <= len(hp["files"]["ue_assets"]) <= 6
    assert all("highponytail" in f["name"].lower() for f in hp["files"]["ue_assets"])
    assert 1 <= len(sc["files"]["ue_assets"]) <= 6
    assert all("shortcurtain" in f["name"].lower() for f in sc["files"]["ue_assets"])

    paths = load_paths(PROJECT_ROOT)
    _, cmd = build_job_command(paths, "generate_clip_volumes", "default_base", {})
    slots_val = cmd[cmd.index("--slots") + 1]
    assert "UnderLegs" in slots_val and "UnderTorso" in slots_val and "UnderFeet" not in slots_val
