"""End-to-end pytest suite for Murim Character Forge Pipeline Hub.
Covers live MutableSample scanning, path security, scaffold/upload, STALE detection, and line-count gates.
"""
from __future__ import annotations

import json
import os
import time
from pathlib import Path

from fastapi.testclient import TestClient

from Pipeline.hub.server.app import create_app


PROJECT_ROOT = Path(__file__).resolve().parents[3]


def test_live_workspace_scan_and_crimson_detail():
    app = create_app(project_root=PROJECT_ROOT, enable_watcher=False)
    client = TestClient(app)

    cfg = client.get("/api/config")
    assert cfg.status_code == 200
    assert cfg.json()["project_name"] == "MutableSample"
    assert cfg.json()["blender_available"] is True

    listing = client.get("/api/assets")
    assert listing.status_code == 200
    items = listing.json()["items"]
    ids = {a["id"] for a in items}
    assert {"crimson_assassin", "ronin", "murim_highponytail_01", "murim_mocap_core"} <= ids

    detail = client.get("/api/assets/crimson_assassin")
    assert detail.status_code == 200
    d = detail.json()
    assert len(d["files"]["concepts"]) >= 1
    assert len(d["files"]["source"]) >= 2
    assert len(d["files"]["exports"]) >= 6
    assert len(d["files"]["ue_assets"]) >= 10
    assert d["qa_summary"]["total_tests"] >= 48
    assert d["qa_summary"]["failed_tests"] == 0
    assert d["next_action_hint"]
    assert len(d["slot_cards"]) == 5
    assert all(sc["concept_rel"] for sc in d["slot_cards"])
    assert all(st["reason"] for st in d["stages"] if st["state"] != "na")
    assert all(f["short_dir"] for f in d["files"]["source"])

    # Serve a real concept thumbnail safely
    thumb = d["thumbnail_rel"]
    assert thumb
    f_res = client.get("/api/file", params={"path": thumb})
    assert f_res.status_code == 200
    assert f_res.headers["content-type"].startswith("image/")


def test_path_traversal_blocked():
    app = create_app(project_root=PROJECT_ROOT, enable_watcher=False)
    client = TestClient(app)
    res = client.get("/api/file", params={"path": "../../../Windows/win.ini"})
    assert res.status_code == 403


def test_scaffold_upload_and_stale_detection(tmp_path: Path):
    # Prepare isolated mini project
    (tmp_path / "Pipeline" / "manifests" / "outfits").mkdir(parents=True)
    (tmp_path / "RawAssets" / "03_Outfits").mkdir(parents=True)
    (tmp_path / "Content" / "MurimSim" / "Outfits").mkdir(parents=True)
    (tmp_path / "Pipeline" / "pipeline_config.json").write_text(
        json.dumps({
            "project_name": "TempTest",
            "raw_assets_root_rel": "RawAssets",
            "content_root_rel": "Content/MurimSim",
            "pipeline_root_rel": "Pipeline",
            "manifests_dir_rel": "Pipeline/manifests",
            "scripts_dir_rel": "Pipeline/scripts",
            "tools": {},
            "hub": {"host": "127.0.0.1", "port": 8787},
        }),
        encoding="utf-8",
    )

    app = create_app(project_root=tmp_path, enable_watcher=False)
    client = TestClient(app)

    # Create new outfit set
    res = client.post(
        "/api/assets",
        json={"name": "Jade Lotus Robe", "kind": "outfit", "category": "Sect Robe", "description": "Test set"},
    )
    assert res.status_code == 200
    aid = res.json()["id"]
    assert aid == "jade_lotus_robe"

    # Upload concept image
    up = client.post(
        f"/api/assets/{aid}/concepts",
        files={"file": ("concept_front.png", b"\x89PNG\r\n\x1a\nfake", "image/png")},
    )
    assert up.status_code == 200

    # Create source blend + mask FBX -> verify PASS, then bump source blend mtime -> verify STALE!
    raw_set = tmp_path / "RawAssets" / "03_Outfits" / "JadeLotusRobe"
    blend = raw_set / "source" / "jade_lotus_robe_m.blend"
    mask = raw_set / "exports" / "Masks" / "SK_Mask_Body_UnderTorso.fbx"
    blend.write_bytes(b"BLENDER")
    mask.write_bytes(b"FBX")

    t_now = time.time()
    os.utime(blend, (t_now - 30, t_now - 30))
    os.utime(mask, (t_now - 5, t_now - 5))
    d1 = client.get(f"/api/assets/{aid}").json()
    stages1 = {s["id"]: s["state"] for s in d1["stages"]}
    assert stages1["concept"] == "pass"
    assert stages1["male_source"] == "pass"
    assert stages1["bvh_masks"] == "pass"

    # Touch source blend newer than mask -> bvh_masks must flip to STALE!
    os.utime(blend, (t_now + 10, t_now + 10))
    d2 = client.get(f"/api/assets/{aid}").json()
    stages2 = {s["id"]: s["state"] for s in d2["stages"]}
    assert stages2["bvh_masks"] == "stale"
    assert d2["overall_state"] == "stale"


def test_new_stage_actions_and_job_builders():
    from Pipeline.hub.server.config import load_paths
    from Pipeline.hub.server.job_builders import build_job_command

    app = create_app(project_root=PROJECT_ROOT, enable_watcher=False)
    client = TestClient(app)

    crimson = client.get("/api/assets/crimson_assassin").json()
    c_actions = {s["id"]: s["action_id"] for s in crimson["stages"]}
    assert c_actions["female_source"] == "transfer_male_to_female"
    assert c_actions["textures"] == "generate_dye_tintmask"
    assert c_actions["bvh_masks"] == "generate_clip_volumes"
    assert c_actions["ue_import"] == "reimport_masks_ue5"
    assert c_actions["qa_gate"] == "run_mask_qa_48"
    assert c_actions["cloth_qa"] == "run_cloth_qa_ue5"

    default_base = client.get("/api/assets/default_base").json()
    db_stages = {s["id"]: s for s in default_base["stages"]}
    assert db_stages["bvh_masks"]["label"] == "5. 3D ClipVol"
    assert db_stages["bvh_masks"]["action_id"] == "generate_clip_volumes"
    assert db_stages["bvh_masks"]["state"] == "pass"

    assert db_stages["ue_import"]["action_id"] == "register_outfit_child_co"

    ronin = client.get("/api/assets/ronin").json()
    r_actions = {s["id"]: s["action_id"] for s in ronin["stages"]}
    assert r_actions["female_source"] == "transfer_male_to_female"
    assert r_actions["ue_import"] == "reimport_masks_ue5"

    pony = client.get("/api/assets/murim_highponytail_01").json()
    p_actions = {s["id"]: s["action_id"] for s in pony["stages"]}
    assert p_actions["qa_gate"] == "run_haircard_qa"

    paths = load_paths(PROJECT_ROOT)
    for aid, asset_id, params in (
        ("ue5_health_check", "", {}),
        ("transfer_male_to_female", "ronin", {}),
        ("generate_dye_tintmask", "crimson_assassin", {}),
        ("generate_bvh_masks", "crimson_assassin", {"gender": "male"}),
        ("generate_clip_volumes", "default_base", {"genders": "M", "dry_run": True}),
        ("register_outfit_child_co", "ronin", {"gender": "both", "dry_run": True}),
        ("reimport_masks_ue5", "crimson_assassin", {}),
        ("run_mask_qa_48", "crimson_assassin", {}),
        ("run_cloth_qa_ue5", "crimson_assassin", {"gender": "both", "cross_set": "DefaultBase"}),
        ("run_haircard_qa", "murim_highponytail_01", {}),
    ):
        label, cmd = build_job_command(paths, aid, asset_id, params)
        assert label and len(cmd) >= 2


def test_cloth_qa_stage_reads_json_pass_fail_and_stale(tmp_path: Path):
    # Live workspace check: CrimsonAssassin's qa_cpp_clothing_male.json has ok=false -> must NEVER be green PASS!
    live_app = create_app(project_root=PROJECT_ROOT, enable_watcher=False)
    live_client = TestClient(live_app)
    c_stages = {s["id"]: s for s in live_client.get("/api/assets/crimson_assassin").json()["stages"]}
    assert c_stages["cloth_qa"]["state"] == "fail"
    assert any(tok in c_stages["cloth_qa"]["detail"].lower() for tok in ("flicker", "recovery", "lod1", "scen"))

    # Isolated tmp project: verify FAIL -> PASS -> STALE transitions for qa_cpp_clothing_*.json
    (tmp_path / "Pipeline" / "manifests" / "outfits").mkdir(parents=True)
    (tmp_path / "RawAssets" / "03_Outfits").mkdir(parents=True)
    (tmp_path / "Content" / "MurimSim" / "Outfits").mkdir(parents=True)
    (tmp_path / "Pipeline" / "pipeline_config.json").write_text(
        json.dumps({
            "project_name": "TempCloth",
            "raw_assets_root_rel": "RawAssets",
            "content_root_rel": "Content/MurimSim",
            "pipeline_root_rel": "Pipeline",
            "manifests_dir_rel": "Pipeline/manifests",
            "scripts_dir_rel": "Pipeline/scripts",
            "tools": {},
            "hub": {"host": "127.0.0.1", "port": 8787},
        }),
        encoding="utf-8",
    )
    app = create_app(project_root=tmp_path, enable_watcher=False)
    client = TestClient(app)
    aid = client.post("/api/assets", json={"name": "Cloud Silk", "kind": "outfit"}).json()["id"]
    qa_dir = tmp_path / "RawAssets" / "03_Outfits" / "CloudSilk" / "qa"
    ue_dir = tmp_path / "Content" / "MurimSim" / "Outfits" / "CloudSilk"
    qa_dir.mkdir(parents=True, exist_ok=True)
    ue_dir.mkdir(parents=True, exist_ok=True)
    ue_asset = ue_dir / "SK_M_Torso_CloudSilk.uasset"
    ue_asset.write_bytes(b"UE")
    rep_path = qa_dir / "qa_cpp_clothing_male.json"
    t_now = time.time()
    os.utime(ue_asset, (t_now - 30, t_now - 30))

    rep_path.write_text(json.dumps({
        "ok": False, "total": 8, "failed": 1,
        "lod_parity": {"passed": True}, "lod1_live": {"passed": False},
        "cloth_flicker": {"passed": True}, "cloth_recovery": {"passed": True},
    }), encoding="utf-8")
    os.utime(rep_path, (t_now - 5, t_now - 5))
    s_fail = {s["id"]: s for s in client.get(f"/api/assets/{aid}").json()["stages"]}["cloth_qa"]
    assert s_fail["state"] == "fail" and "lod1" in s_fail["detail"].lower()

    rep_path.write_text(json.dumps({
        "ok": True, "total": 8, "failed": 0,
        "lod_parity": {"passed": True}, "lod1_live": {"passed": True},
        "cloth_flicker": {"passed": True}, "cloth_recovery": {"passed": True},
    }), encoding="utf-8")
    os.utime(rep_path, (t_now - 5, t_now - 5))
    s_pass = {s["id"]: s for s in client.get(f"/api/assets/{aid}").json()["stages"]}["cloth_qa"]
    assert s_pass["state"] == "pass" and "PASS" in s_pass["detail"]

    os.utime(ue_asset, (t_now + 10, t_now + 10))
    s_stale = {s["id"]: s for s in client.get(f"/api/assets/{aid}").json()["stages"]}["cloth_qa"]
    assert s_stale["state"] == "stale"


def test_pipeline_code_standard_line_caps_and_zero_legacy_paths():
    pipeline_dir = PROJECT_ROOT / "Pipeline"
    oversized = []
    legacy_hits = []
    skip_parts = {".venv", "__pycache__", ".pytest_cache"}
    for ext in ("*.py", "*.html", "*.css", "*.js"):
        for f in pipeline_dir.rglob(ext):
            if any(part in skip_parts for part in f.parts):
                continue
            text = f.read_text(encoding="utf-8")
            lines = len(text.splitlines())
            if lines > 350:
                oversized.append((f.relative_to(pipeline_dir).as_posix(), lines))
            if ext == "*.py" and "C:\\Projects\\MurimSim" in text and f.name != "test_hub_api.py":
                legacy_hits.append(f.relative_to(pipeline_dir).as_posix())
    assert not oversized, f"Pipeline files exceed 350-line cap: {oversized}"
    assert not legacy_hits, f"Hardcoded legacy C:\\Projects\\MurimSim paths found: {legacy_hits}"


def test_lobby_ui_and_cpp_strict_line_caps():
    # Zero grandfathered exceptions: ALL Lobby UI files <= 350 lines, ALL C++ files <= 550 lines.
    ui_dir = PROJECT_ROOT / "Content" / "MurimSim" / "UI"
    ui_violations = []
    for ext in ("*.html", "*.css", "*.js"):
        for f in ui_dir.rglob(ext):
            rel = f.relative_to(ui_dir).as_posix()
            lines = len(f.read_text(encoding="utf-8").splitlines())
            if lines > 350:
                ui_violations.append((rel, lines, 350))
    assert not ui_violations, f"Lobby UI files exceed 350-line cap: {ui_violations}"

    cpp_dir = PROJECT_ROOT / "Source" / "MutableSample"
    cpp_violations = []
    for ext in ("*.h", "*.cpp"):
        for f in cpp_dir.rglob(ext):
            rel = f.relative_to(cpp_dir).as_posix()
            lines = len(f.read_text(encoding="utf-8").splitlines())
            if lines > 550:
                cpp_violations.append((rel, lines, 550))
    assert not cpp_violations, f"C++ files exceed 550-line cap: {cpp_violations}"
