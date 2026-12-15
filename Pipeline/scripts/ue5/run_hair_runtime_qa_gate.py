"""UE 5.9 Live PIE Hair & Groom Runtime QA Gate (MutableSample).
Verifies hair section presence, HideHair headgear switching, and face-morph neck seam gap over MCP.
Exports: main. Emits PIPELINE_RESULT:<json>.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from mcp_client import UeMcpClient, load_pipeline_config

UE_HAIR_QA_SCRIPT = r'''
import unreal, asyncio, json, os

HAIR_OPTION = {hair_option_json}
OUT_JSON = {out_json_path}
CO_PATH = {co_path_json}

les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)

if not les.is_in_play_in_editor():
    les.editor_request_begin_play()
    for _ in range(40):
        await asyncio.sleep(0.25)
        if les.is_in_play_in_editor():
            break
await asyncio.sleep(2.0)

gw = ues.get_game_world()
assert gw is not None, "PIE world not available!"
char_act = next(a for a in unreal.GameplayStatics.get_all_actors_of_class(gw, unreal.Actor) if a.get_components_by_class(unreal.CustomizableSkeletalComponent))
body_comp = next(c for c in char_act.get_components_by_class(unreal.SkeletalMeshComponent) if c.get_name() == "Body")
body_csk = next(c for c in char_act.get_components_by_class(unreal.CustomizableSkeletalComponent) if "Body" in c.get_name())

co = unreal.load_asset(CO_PATH)
coi = co.create_instance()
body_csk.set_customizable_object_instance(coi)

# 1. Hair visible without headgear
coi.set_enum_parameter_selected_option("Outfit_Head", "None")
coi.set_enum_parameter_selected_option("HairStyle", HAIR_OPTION)
coi.update_skeletal_mesh_async(True, True)
await asyncio.sleep(1.0)
rep_open = json.loads(unreal.MurimClothingAuditLibrary.audit_live_skeletal_mesh3d(body_comp, 3.0, 8, False, 1.0, "", unreal.MurimAnimationTier.TIER1_CORE).json_report)
open_verts = rep_open.get("total_lod0_verts", 0)
neck_gap = json.loads(unreal.MurimClothingAuditLibrary.measure_neck_seam_gap_mm_json(body_comp))

# 2. Headgear hides hair cleanly
coi.set_enum_parameter_selected_option("Outfit_Head", "CrimsonAssassin")
coi.update_skeletal_mesh_async(True, True)
await asyncio.sleep(1.0)
rep_hood = json.loads(unreal.MurimClothingAuditLibrary.audit_live_skeletal_mesh3d(body_comp, 3.0, 8, False, 1.0, "", unreal.MurimAnimationTier.TIER1_CORE).json_report)
hood_hair_secs = [s for s in rep_hood.get("sections", []) if "hair" in (s.get("slot", "") + s.get("mat", "")).lower()]

les.editor_request_end_play()
await asyncio.sleep(0.4)

neck_max = float(neck_gap.get("max_gap_mm", 0.0))
ok = (open_verts > 0) and (len(hood_hair_secs) == 0) and (neck_max <= 1.2)
result = {{
    "ok": ok,
    "hair_option": HAIR_OPTION,
    "open_lod0_verts": open_verts,
    "hair_sections_under_hood": len(hood_hair_secs),
    "neck_seam_max_mm": round(neck_max, 3),
}}
os.makedirs(os.path.dirname(OUT_JSON), exist_ok=True)
with open(OUT_JSON, "w", encoding="utf-8") as fp:
    json.dump(result, fp, indent=2)
json.dumps(result)
'''


def main() -> None:
    root, cfg = load_pipeline_config()
    ap = argparse.ArgumentParser(description="Run UE 5.9 Live PIE Hair Runtime QA Gate")
    ap.add_argument("--hair", default="HighPonytail_01")
    ap.add_argument("--gender", choices=("male", "female"), default="male")
    ap.add_argument("--mcp-url", default=cfg["tools"]["ue_mcp_url"])
    ap.add_argument("--out-json", default="")
    args = ap.parse_args()

    co_path = cfg["defaults"]["male_co_asset"] if args.gender == "male" else cfg["defaults"]["female_co_asset"]
    out_json = (
        Path(args.out_json)
        if args.out_json
        else root / cfg["raw_assets_root_rel"] / "04_Grooms" / "Murim_HighPonytail_01" / "qa" / f"qa_live_hair_{args.hair}.json"
    )
    mcp = UeMcpClient(args.mcp_url)
    mcp.connect()
    raw = mcp.exec_python(
        UE_HAIR_QA_SCRIPT.format(
            hair_option_json=json.dumps(args.hair),
            out_json_path=json.dumps(str(out_json)),
            co_path_json=json.dumps(co_path),
        )
    )
    print(f"PIPELINE_RESULT:{raw}")
    if not json.loads(raw).get("ok"):
        raise SystemExit(1)


if __name__ == "__main__":
    main()
