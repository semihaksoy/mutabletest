"""UE 5.9 MCP remote operations for the 3D Groom Fit QA scanner."""
from __future__ import annotations

import json
from pathlib import Path
from typing import Any

from scripts.ue5.mcp_client import UeMcpClient

STRESS_POSES: list[dict[str, Any]] = [
    {"name": "Base", "morphs": {}},
    {
        "name": "SubId_Mix",
        "morphs": {"SubId_EARef_01": 0.65, "SubId_EAStr_02": 0.35, "Face_Gaunt": 0.35},
    },
    {
        "name": "Heavy_Wide",
        "morphs": {
            "Face_Fat": 0.85,
            "Sculpt_JawWidth": 0.70,
            "Sculpt_BrowRidge": 0.65,
            "Sculpt_Cheekbone": 0.55,
        },
    },
    {
        "name": "Gaunt_Narrow",
        "morphs": {
            "Face_Gaunt": 0.85,
            "Sculpt_JawWidth": -0.60,
            "Sculpt_Cheekbone": -0.50,
            "Sculpt_ChinProjection": -0.40,
        },
    },
]


def setup_pie_and_list_options(mcp: UeMcpClient) -> dict[str, Any]:
    code = """
import unreal, json, asyncio

les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
ew = ues.get_editor_world()
if ew and "Lvl_MurimLobby" not in ew.get_name() and not ues.get_game_world():
    les.load_level("/Game/MurimSim/Maps/Lvl_MurimLobby")
    await asyncio.sleep(1.0)

if not ues.get_game_world():
    les.editor_request_begin_play()
    for _ in range(80):
        await asyncio.sleep(0.25)
        if ues.get_game_world():
            break

gw = ues.get_game_world()
if not gw:
    raise RuntimeError("Could not start PIE game world")

ws = None
for _ in range(60):
    ws = next((o for o in unreal.ObjectIterator() if isinstance(o, unreal.MurimLobbyWebUISubsystem) and o.get_outer() == gw), None)
    if ws and ws.get_bridge():
        break
    await asyncio.sleep(0.25)
if not ws or not ws.get_bridge():
    raise RuntimeError(f"MurimLobbyWebUISubsystem not ready in {{gw.get_name()}}")

br = ws.get_bridge()
br.call_method("SetLeftPanelCollapsed", (True,))
br.call_method("SetRightPanelCollapsed", (True,))
br.call_method("SetLightingPreset", ("studio",))
br.call_method("SetCameraPreset", ("head",))
await asyncio.sleep(1.2)

opts = {}
for gender, path in [("Male", "/Game/MurimSim/Mutable/CO_MurimBase_Male"), ("Female", "/Game/MurimSim/Mutable/CO_MurimBase_Female")]:
    co = unreal.load_asset(path)
    gdict = {}
    if co:
        for pn in ["HairStyle", "BeardStyle", "MustacheStyle", "EyebrowsStyle"]:
            if co.contains_parameter(pn):
                n = co.get_enum_parameter_num_values(pn)
                gdict[pn] = [co.get_enum_parameter_value(pn, j) for j in range(n) if co.get_enum_parameter_value(pn, j) != "None"]
    opts[gender] = gdict

json.dumps({"ok": True, "options": opts})
"""
    return json.loads(mcp.exec_python(code))


def scan_gender_batch(
    mcp: UeMcpClient,
    gender: str,
    bundles: list[dict[str, str]],
    poses: list[dict[str, Any]],
) -> list[dict[str, Any]]:
    payload = json.dumps({"gender": gender, "bundles": bundles, "poses": poses})
    code = f"""
import unreal, json, asyncio

CFG = json.loads({payload!r})
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
gw = ues.get_game_world()
ws = next((o for o in unreal.ObjectIterator() if isinstance(o, unreal.MurimLobbyWebUISubsystem) and o.get_outer() == gw), None)
br = ws.get_bridge()

async def wait_mesh_ready(comp, prev_mesh, timeout=4.0):
    elapsed = 0.0
    while elapsed < timeout:
        await asyncio.sleep(0.06)
        elapsed += 0.06
        cur = comp.get_skeletal_mesh_asset()
        if cur and cur != prev_mesh:
            await asyncio.sleep(0.04)
            return cur
    await asyncio.sleep(0.06)
    return comp.get_skeletal_mesh_asset()

def resolve_actor_and_coi():
    for a in unreal.GameplayStatics.get_all_actors_of_class(gw, unreal.Actor):
        if "CharacterActor" in a.get_class().get_name():
            body = None
            for c in a.get_components_by_class(unreal.SkeletalMeshComponent):
                if c.get_name().lower() == "body" or body is None:
                    body = c
            mut = a.get_component_by_class(unreal.CustomizableSkeletalComponent)
            return a, body, mut.get_customizable_object_instance() if mut else None
    return None, None, None

br.call_method("SetGender", (CFG["gender"],))
await asyncio.sleep(0.9)
br.call_method("ResetToAPose")
br.call_method("SetCameraPreset", ("head",))
await asyncio.sleep(0.35)

_, body, coi = resolve_actor_and_coi()
co = coi.get_customizable_object()

for p_clear in ["Headgear", "Head", "Hood"]:
    if co.contains_parameter(p_clear):
        coi.set_enum_parameter_selected_option(p_clear, "None")

reset_floats = []
for i in range(co.get_parameter_count()):
    pn = co.get_parameter_name(i)
    if pn.startswith(("SubId_", "Sculpt_", "Face_")) and "ENUM" not in str(co.get_parameter_type_by_name(pn)).upper():
        reset_floats.append(pn)

results = []
for b in CFG["bundles"]:
    for param_name, opt_val in b.items():
        if co.contains_parameter(param_name):
            coi.set_enum_parameter_selected_option(param_name, opt_val)
    for pose in CFG["poses"]:
        for pn in reset_floats:
            coi.set_float_parameter_selected_option(pn, 0.0)
        for pn, val in pose["morphs"].items():
            if co.contains_parameter(pn):
                coi.set_float_parameter_selected_option(pn, float(val))
        prev = body.get_skeletal_mesh_asset()
        coi.update_skeletal_mesh_async(True, True)
        await wait_mesh_ready(body, prev)
        rep = unreal.MurimClothingAuditLibrary.audit_live_groom_fit3d(body, 3.0, 12, 5.5, False, 0.0)
        results.append({{"bundle": b, "pose": pose["name"], "report": json.loads(rep.summary_json)}})

json.dumps(results)
"""
    return json.loads(mcp.exec_python(code))


def capture_flagged_shots(
    mcp: UeMcpClient,
    gender: str,
    flagged: list[dict[str, Any]],
    shots_dir: Path,
) -> dict[str, str]:
    if not flagged:
        return {}
    shots_dir.mkdir(parents=True, exist_ok=True)
    jobs = []
    for item in flagged:
        fname = f"{gender}_{item['category']}_{item['option']}_{item['worst_pose']}.png"
        jobs.append({
            "key": f"{gender}:{item['category']}:{item['option']}",
            "param": item["param"],
            "option": item["option"],
            "morphs": next((p["morphs"] for p in STRESS_POSES if p["name"] == item["worst_pose"]), {}),
            "out_path": str((shots_dir / fname).resolve()),
        })

    payload = json.dumps({"gender": gender, "jobs": jobs})
    code = f"""
import unreal, json, asyncio

CFG = json.loads({payload!r})
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
gw = ues.get_game_world()
ws = next((o for o in unreal.ObjectIterator() if isinstance(o, unreal.MurimLobbyWebUISubsystem) and o.get_outer() == gw), None)
br = ws.get_bridge()

br.call_method("SetGender", (CFG["gender"],))
await asyncio.sleep(0.8)
br.call_method("SetLeftPanelCollapsed", (True,))
br.call_method("SetRightPanelCollapsed", (True,))
br.call_method("SetLightingPreset", ("studio",))
br.call_method("SetCameraPreset", ("head",))
await asyncio.sleep(1.2)

body, coi = None, None
for a in unreal.GameplayStatics.get_all_actors_of_class(gw, unreal.Actor):
    if "CharacterActor" in a.get_class().get_name():
        for c in a.get_components_by_class(unreal.SkeletalMeshComponent):
            if c.get_name().lower() == "body" or body is None:
                body = c
        mut = a.get_component_by_class(unreal.CustomizableSkeletalComponent)
        coi = mut.get_customizable_object_instance() if mut else None
        break

co = coi.get_customizable_object()
reset_floats = [
    co.get_parameter_name(i)
    for i in range(co.get_parameter_count())
    if co.get_parameter_name(i).startswith(("SubId_", "Sculpt_", "Face_"))
    and "ENUM" not in str(co.get_parameter_type_by_name(co.get_parameter_name(i))).upper()
]

captured = {{}}
for j in CFG["jobs"]:
    for gp in ["HairStyle", "BeardStyle", "MustacheStyle", "EyebrowsStyle", "Headgear"]:
        if co.contains_parameter(gp):
            coi.set_enum_parameter_selected_option(gp, "None")
    if co.contains_parameter(j["param"]):
        coi.set_enum_parameter_selected_option(j["param"], j["option"])
    for pn in reset_floats:
        coi.set_float_parameter_selected_option(pn, 0.0)
    for pn, val in j["morphs"].items():
        if co.contains_parameter(pn):
            coi.set_float_parameter_selected_option(pn, float(val))
    prev = body.get_skeletal_mesh_asset()
    coi.update_skeletal_mesh_async(True, True)
    for _ in range(50):
        await asyncio.sleep(0.06)
        if body.get_skeletal_mesh_asset() != prev:
            break
    await asyncio.sleep(0.18)
    ok = unreal.MurimMutableTestLibrary.capture_active_viewport_to_png(j["out_path"])
    if ok:
        captured[j["key"]] = j["out_path"]

json.dumps(captured)
"""
    return json.loads(mcp.exec_python(code))
