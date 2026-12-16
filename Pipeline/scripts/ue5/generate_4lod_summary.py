"""Live UE 5.9 PIE 4-LOD Telemetry Collector & Master Summary Infographic CLI.
Exports: main, capture_live_4lod_telemetry
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Any

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

from lod_summary_render import render_4lod_infographic
from mcp_client import UeMcpClient, load_pipeline_config


def _parse_args() -> argparse.Namespace:
    p = argparse.ArgumentParser(description="Capture live UE 5.9 PIE 4-LOD stats/renders and build infographic")
    p.add_argument("--outfit", default="CrimsonAssassin", help="Outfit option name on Outfit_* enum parameters")
    p.add_argument("--male-hair", default="Hair_EPIC_M_BobMessy", help="Male hair option for reference shots")
    p.add_argument("--female-hair", default="Hair_Murim_HighPonytail_01", help="Female hair option for reference shots")
    p.add_argument("--out-png", default="", help="Output infographic PNG (default: Pipeline/qa/groom_fit/murim_4lod_master_summary.png)")
    p.add_argument("--work-dir", default="", help="Working directory for raw LOD PNGs & telemetry JSON")
    p.add_argument("--from-json", default="", help="Skip UE 5.9 PIE and re-render PNG from existing telemetry JSON")
    p.add_argument("--dry-run", action="store_true", help="Print resolved config/paths without calling UE 5.9 MCP")
    return p.parse_args()


def _build_ue_capture_script(payload: dict[str, Any]) -> str:
    payload_str = json.dumps(payload)
    return f"""
import unreal, json, asyncio, os

CFG = json.loads({payload_str!r})
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)

if not ues.get_game_world():
    ew = ues.get_editor_world()
    if ew and "Lvl_MurimLobby" not in ew.get_name():
        les.load_level("/Game/MurimSim/Maps/Lvl_MurimLobby")
        await asyncio.sleep(1.0)
    les.editor_request_begin_play()
    for _ in range(80):
        await asyncio.sleep(0.25)
        if ues.get_game_world():
            break
    await asyncio.sleep(1.5)

gw = ues.get_game_world()
ws = None
for _ in range(60):
    ws = next((o for o in unreal.ObjectIterator() if isinstance(o, unreal.MurimLobbyWebUISubsystem) and o.get_outer() == gw), None)
    if ws and ws.get_bridge():
        break
    await asyncio.sleep(0.25)
br = ws.get_bridge()
await asyncio.sleep(0.4)

pc = unreal.GameplayStatics.get_player_controller(gw, 0)
vt = pc.get_view_target()
cam_comp = vt.get_component_by_class(unreal.CameraComponent)

def resolve():
    for a in unreal.GameplayStatics.get_all_actors_of_class(gw, unreal.Actor):
        if "CharacterActor" in a.get_class().get_name():
            body = next((c for c in a.get_components_by_class(unreal.SkeletalMeshComponent) if c.get_name().lower() == "body"), None)
            mut = a.get_component_by_class(unreal.CustomizableSkeletalComponent)
            csync = a.get_component_by_class(unreal.MurimClothSyncComponent)
            return a, body, mut.get_customizable_object_instance() if mut else None, csync
    return None, None, None, None

def aim_camera(char_a, offset_xyz, target_z, fov):
    base = char_a.get_actor_location()
    cam_loc = base + unreal.Vector(*offset_xyz)
    tgt = base + unreal.Vector(0.0, 0.0, float(target_z))
    rot = unreal.MathLibrary.find_look_at_rotation(cam_loc, tgt)
    vt.set_actor_location_and_rotation(cam_loc, rot, False, True)
    if cam_comp:
        cam_comp.set_field_of_view(float(fov))

br.call_method("SetLeftPanelCollapsed", (True,))
br.call_method("SetRightPanelCollapsed", (True,))
br.call_method("SetLightingPreset", ("studio",))

async def configure(gender, params):
    br.call_method("SetGender", (gender,))
    await asyncio.sleep(0.8)
    br.call_method("ResetToAPose")
    br.call_method("SetPhysique", (0.5, 0.0))
    actor, body, coi, csync = resolve()
    co = coi.get_customizable_object()
    for p in ("Outfit_Head", "Outfit_Torso", "Outfit_Hands", "Outfit_Legs", "Outfit_Feet", "HairStyle", "BeardStyle", "MustacheStyle", "EyebrowsStyle"):
        if co.contains_parameter(p):
            coi.set_enum_parameter_selected_option(p, "None")
    for k, v in params.items():
        if co.contains_parameter(k):
            coi.set_enum_parameter_selected_option(k, v)
    prev = body.get_skeletal_mesh_asset()
    coi.update_skeletal_mesh_async(True, True)
    for _ in range(60):
        await asyncio.sleep(0.05)
        if body.get_skeletal_mesh_asset() != prev:
            break
    await asyncio.sleep(0.35)
    if csync:
        csync.sync_if_needed(False)
    await asyncio.sleep(0.2)
    return actor, body

async def measure(prefix, actor, body, snap=False, anim_idx=None, cam_xyz=(0.0, 235.0, 94.0), tgt_z=90.0, fov=42.0, yaw=0.0):
    rec = {{}}
    for lod in (0, 1, 2, 3):
        st = json.loads(br.call_method("SetForcedLod", (lod,)))
        if anim_idx is not None:
            br.call_method("SelectAnimation", (int(anim_idx), True))
            actor.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=0.0, yaw=float(yaw)), False)
            aim_camera(actor, cam_xyz, tgt_z, fov)
            await asyncio.sleep(1.0)
        else:
            actor.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=0.0, yaw=float(yaw)), False)
            aim_camera(actor, cam_xyz, tgt_z, fov)
            await asyncio.sleep(0.25)
        actor.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=0.0, yaw=float(yaw)), False)
        aim_camera(actor, cam_xyz, tgt_z, fov)
        entry = {{
            "tris": int(st.get("activeTris", 0)),
            "dc": int(st.get("activeDrawCalls", 0)),
            "cloth_on": not bool(body.get_editor_property("disable_cloth_simulation")),
        }}
        if snap:
            p_out = os.path.join(CFG["work_dir"], f"{{prefix}}_lod{{lod}}.png")
            unreal.MurimMutableTestLibrary.capture_active_viewport_to_png(p_out)
            entry["img"] = p_out
        rec[f"lod{{lod}}"] = entry
    actor.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=0.0, yaw=0.0), False)
    return rec

outfit = CFG["outfit"]
m_groom = {{
    "HairStyle": CFG["male_hair"],
    "BeardStyle": "Beard_EPIC_L_Full",
    "MustacheStyle": "Mustache_EPIC_L_Full",
    "EyebrowsStyle": "Eyebrows_M_Thick",
}}
m_outfit = dict(m_groom)
m_outfit.update({{"Outfit_Torso": outfit, "Outfit_Legs": outfit, "Outfit_Hands": outfit, "Outfit_Feet": outfit}})
f_outfit = {{
    "HairStyle": CFG["female_hair"],
    "EyebrowsStyle": "Eyebrows_M_Natural",
    "Outfit_Torso": outfit,
    "Outfit_Legs": outfit,
    "Outfit_Hands": outfit,
    "Outfit_Feet": outfit,
}}

data = {{}}
a, b = await configure("Male", {{}})
data["male_bare_no_groom"] = await measure("m_bare0", a, b, snap=False)
a, b = await configure("Male", m_groom)
data["male_bare_groom"] = await measure("m_bare_groom", a, b, snap=True, anim_idx=None, cam_xyz=(0.0, 235.0, 96.0), tgt_z=92.0, fov=44.0, yaw=0.0)
a, b = await configure("Male", m_outfit)
data["male_outfit_groom"] = await measure("m_outfit", a, b, snap=True, anim_idx=3, cam_xyz=(0.0, 225.0, 92.0), tgt_z=86.0, fov=42.0, yaw=38.0)
a, b = await configure("Female", {{}})
data["female_bare_no_groom"] = await measure("f_bare0", a, b, snap=False)
a, b = await configure("Female", f_outfit)
data["female_outfit_hair"] = await measure("f_outfit", a, b, snap=True, anim_idx=3, cam_xyz=(0.0, 215.0, 88.0), tgt_z=84.0, fov=42.0, yaw=38.0)

br.call_method("ResetToAPose")
br.call_method("SetGender", ("Male",))
await asyncio.sleep(0.6)
br.call_method("SetForcedLod", (-1,))
a, _, _, _ = resolve()
aim_camera(a, (0.0, 320.0, 100.0), 95.0, 42.0)
br.call_method("SetLeftPanelCollapsed", (False,))
br.call_method("SetRightPanelCollapsed", (False,))
json.dumps(data)
"""


def capture_live_4lod_telemetry(
    mcp_url: str, work_dir: Path, outfit: str, male_hair: str, female_hair: str
) -> dict[str, Any]:
    work_dir.mkdir(parents=True, exist_ok=True)
    mcp = UeMcpClient(url=mcp_url)
    mcp.connect()
    script = _build_ue_capture_script({
        "work_dir": str(work_dir),
        "outfit": outfit,
        "male_hair": male_hair,
        "female_hair": female_hair,
    })
    data = json.loads(mcp.exec_python(script))
    (work_dir / "live_summary_data.json").write_text(json.dumps(data, indent=2), encoding="utf-8")
    return data


def main() -> None:
    args = _parse_args()
    root, cfg = load_pipeline_config()
    mcp_url = cfg.get("tools", {}).get("ue_mcp_url", "http://127.0.0.1:8000/mcp")
    qa_dir = root / "Pipeline" / "qa" / "groom_fit"
    out_png = Path(args.out_png) if args.out_png else (qa_dir / "murim_4lod_master_summary.png")
    work_dir = Path(args.work_dir) if args.work_dir else (qa_dir / "tmp_4lod_summary")

    if args.dry_run:
        print("PIPELINE_RESULT:" + json.dumps({
            "ok": True,
            "stage": "4lod_summary",
            "dry_run": True,
            "outfit": args.outfit,
            "mcp_url": mcp_url,
            "out_png": str(out_png),
            "work_dir": str(work_dir),
        }))
        return

    if args.from_json:
        data = json.loads(Path(args.from_json).read_text(encoding="utf-8"))
        # Back-compat key mapping for legacy telemetry JSON files
        if "male_crimson_groom" in data and "male_outfit_groom" not in data:
            data["male_outfit_groom"] = data["male_crimson_groom"]
        if "female_crimson_pony" in data and "female_outfit_hair" not in data:
            data["female_outfit_hair"] = data["female_crimson_pony"]
    else:
        data = capture_live_4lod_telemetry(mcp_url, work_dir, args.outfit, args.male_hair, args.female_hair)

    w, h = render_4lod_infographic(data, out_png, outfit_name=args.outfit)
    summary = {k: {lk: (lv["tris"], lv["dc"]) for lk, lv in v.items()} for k, v in data.items()}
    print("PIPELINE_RESULT:" + json.dumps({
        "ok": True,
        "stage": "4lod_summary",
        "outfit": args.outfit,
        "out_png": str(out_png),
        "size": [w, h],
        "telemetry": summary,
    }))


if __name__ == "__main__":
    main()
