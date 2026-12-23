"""Live UE 5.9 PIE Visual Verification Showcase for Outfit Variation Layers & M/F CrimsonAssassin Parity.
Captures 6 labeled scenarios (Baseline M/F, Upper/Lower Split Dye + Silk Brocade, Travel-Worn Quilted Bandit,
and Seeded C++ Randomizer NPCs) and stitches them into a single high-res 3x2 contact sheet.
Exports: main. Emits PIPELINE_RESULT:<json>.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Any

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent))
from mcp_client import UeMcpClient, load_pipeline_config

UE_SHOWCASE_SCRIPT = r'''
import unreal, json, asyncio, os

CFG = {cfg_json}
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

def aim(char_a, offset_xyz=(0.0, 275.0, 92.0), target_z=88.0, fov=40.0, yaw=12.0):
    char_a.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=0.0, yaw=float(yaw)), False)
    base = char_a.get_actor_location()
    cam_loc = base + unreal.Vector(*offset_xyz)
    tgt = base + unreal.Vector(0.0, 0.0, float(target_z))
    rot = unreal.MathLibrary.find_look_at_rotation(cam_loc, tgt)
    vt.set_actor_location_and_rotation(cam_loc, rot, False, True)
    if cam_comp:
        cam_comp.set_field_of_view(float(fov))

br.call_method("SetLeftPanelCollapsed", (True,))
br.call_method("SetRightPanelCollapsed", (True,))
br.call_method("SetLightingPreset", ("daylight",))
br.call_method("SetForcedLod", (0,))

def srgb_lin(hx):
    r = ((hx >> 16) & 0xFF) / 255.0
    g = ((hx >> 8) & 0xFF) / 255.0
    b = (hx & 0xFF) / 255.0
    return unreal.LinearColor(pow(r, 2.2), pow(g, 2.2), pow(b, 2.2), 1.0)

async def apply_and_snap(shot):
    br.call_method("SetGender", (shot["gender"],))
    await asyncio.sleep(0.9)
    br.call_method("ResetToAPose")
    br.call_method("SetPhysique", (0.5, 0.0))
    actor, body, coi, csync = resolve()
    co = coi.get_customizable_object()

    if shot.get("randomizer"):
        req = unreal.MurimNpcGenRequest()
        req.seed = int(shot["randomizer"]["seed"])
        req.region = unreal.MurimCharacterRandomizerLibrary.parse_region(shot["randomizer"]["region"])
        req.archetype = unreal.MurimCharacterRandomizerLibrary.parse_archetype(shot["randomizer"]["archetype"])
        req.gender = unreal.MurimGenderChoice.KEEP_CURRENT
        req.include_outfit = True
        req.include_grooms = True
        req.include_details = True
        unreal.MurimCharacterRandomizerLibrary.apply_random_npc_to_instance(coi, actor, req, True)
    else:
        for p, v in shot.get("enums", {{}}).items():
            if co.contains_parameter(p):
                coi.set_enum_parameter_selected_option(p, v)
        for p, v in shot.get("floats", {{}}).items():
            if co.contains_parameter(p):
                coi.set_float_parameter_selected_option(p, float(v))
        for p, hx in shot.get("colors", {{}}).items():
            if co.contains_parameter(p):
                coi.set_color_parameter_selected_option(p, srgb_lin(int(hx)))
        coi.update_skeletal_mesh_async(True, True)

    await asyncio.sleep(1.1)
    if csync:
        csync.sync_if_needed(False)
    await asyncio.sleep(0.35)
    aim(actor, yaw=shot.get("yaw", 14.0))
    await asyncio.sleep(0.35)
    out_p = os.path.join(CFG["work_dir"], f"{{shot['id']}}.png")
    unreal.MurimMutableTestLibrary.capture_active_viewport_to_png(out_p)
    await asyncio.sleep(0.15)
    return out_p

os.makedirs(CFG["work_dir"], exist_ok=True)
snaps = []
for s in CFG["shots"]:
    p = await apply_and_snap(s)
    snaps.append({{"id": s["id"], "label": s["label"], "path": p, "exists": os.path.isfile(p)}})

les.editor_request_end_play()
await asyncio.sleep(0.8)
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
dirty_cnt = len(unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages())
json.dumps({{"ok": all(x["exists"] for x in snaps), "shots": snaps, "dirty_packages": dirty_cnt}})
'''


def _stitch_sheet(shots: list[dict[str, Any]], out_png: Path) -> None:
    tw, th, pad, bar = 640, 720, 14, 42
    sheet = Image.new("RGB", (tw * 3 + pad * 4, (th + bar) * 2 + pad * 3), (18, 20, 26))
    draw = ImageDraw.Draw(sheet)
    font = ImageFont.load_default()
    for fp in (Path(r"C:\Windows\Fonts\segoeuib.ttf"), Path(r"C:\Windows\Fonts\segoeui.ttf")):
        if fp.exists():
            font = ImageFont.truetype(str(fp), 20)
            break
    for idx, s in enumerate(shots[:6]):
        col, row = idx % 3, idx // 3
        x0 = pad + col * (tw + pad)
        y0 = pad + row * (th + bar + pad)
        im = Image.open(s["path"]).convert("RGB")
        # Center-crop portrait framing around character
        iw, ih = im.size
        crop_w = int(ih * (tw / float(th)))
        cx = iw // 2
        cropped = im.crop((max(0, cx - crop_w // 2), 0, min(iw, cx + crop_w // 2), ih)).resize((tw, th), Image.Resampling.LANCZOS)
        sheet.paste(cropped, (x0, y0 + bar))
        draw.rectangle([x0, y0, x0 + tw, y0 + bar], fill=(32, 36, 46))
        draw.text((x0 + 12, y0 + 10), s["label"], fill=(242, 244, 248), font=font)
    out_png.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(out_png)


def main() -> int:
    root, cfg = load_pipeline_config()
    ap = argparse.ArgumentParser()
    ap.add_argument("--out-png", default=str(root / "RawAssets/03_Outfits/CrimsonAssassin/qa/ue5_variation_showcase.png"))
    ap.add_argument("--work-dir", default=str(root / "RawAssets/03_Outfits/CrimsonAssassin/qa/variation_shots"))
    ap.add_argument("--mcp-url", default=cfg["tools"]["ue_mcp_url"])
    args = ap.parse_args()

    full_enums = {
        "Outfit_Head": "CrimsonAssassin", "Outfit_Torso": "CrimsonAssassin",
        "Outfit_Hands": "CrimsonAssassin", "Outfit_Legs": "CrimsonAssassin", "Outfit_Feet": "CrimsonAssassin",
    }
    no_hood = dict(full_enums, Outfit_Head="None", HairStyle="Hair_EPIC_M_BobMessy")
    f_no_hood = dict(full_enums, Outfit_Head="None", HairStyle="Hair_Murim_HighPonytail_01")
    neutral_floats = {
        "DyeStrength": 0.0, "LowerDyeStrength": 0.0, "PatternStyle": 0.0, "PatternStrength": 0.0,
        "TrimPatternStrength": 0.0, "FabricRoughnessBias": 0.0, "FabricFade": 0.0,
        "HemDirtAmount": 0.0, "GrungeAmount": 0.0,
    }

    shots = [
        {"id": "01_m_base", "label": "1. Male Baseline (New Set, 0.0 Defaults)", "gender": "male", "enums": full_enums, "floats": neutral_floats},
        {"id": "02_m_jade_brocade", "label": "2. Male Split-Dye Teal + Silk Brocade", "gender": "male", "enums": no_hood,
         "floats": {**neutral_floats, "DyeStrength": 1.0, "LowerDyeStrength": 1.0, "PatternStyle": 3.0, "PatternStrength": 0.85, "PatternTiling": 11.0, "TrimPatternStrength": 0.85, "FabricRoughnessBias": -0.22},
         "colors": {"DyePrimaryRGB": 0x267486, "DyeSecondaryRGB": 0xD8BC68, "DyeAccentRGB": 0x242228, "LowerDyePrimaryRGB": 0x222228, "LowerDyeSecondaryRGB": 0x363028, "LowerDyeAccentRGB": 0x1E1A18}},
        {"id": "03_m_bandit_dirt", "label": "3. Male Quilted + Hem Mud + Sun Fade", "gender": "male", "enums": full_enums,
         "floats": {**neutral_floats, "DyeStrength": 0.95, "LowerDyeStrength": 1.0, "PatternStyle": 2.0, "PatternStrength": 0.85, "PatternTiling": 10.0, "FabricRoughnessBias": 0.14, "FabricFade": 0.48, "HemDirtAmount": 0.88, "GrungeAmount": 0.45},
         "colors": {"DyePrimaryRGB": 0x5C4E3C, "DyeSecondaryRGB": 0x382E24, "DyeAccentRGB": 0x26201A, "LowerDyePrimaryRGB": 0x2A2622, "LowerDyeSecondaryRGB": 0x3A3228, "LowerDyeAccentRGB": 0x201C18, "DirtTintRGB": 0x866E4A}},
        {"id": "04_f_base", "label": "4. Female M->F Baseline (New Set, 0.0)", "gender": "female", "enums": full_enums, "floats": neutral_floats},
        {"id": "05_f_indigo_brocade", "label": "5. Female Split-Dye Indigo + Gold Trim", "gender": "female", "enums": f_no_hood,
         "floats": {**neutral_floats, "DyeStrength": 1.0, "LowerDyeStrength": 1.0, "PatternStyle": 4.0, "PatternStrength": 0.80, "PatternTiling": 12.0, "TrimPatternStrength": 0.90, "FabricRoughnessBias": -0.20, "HemDirtAmount": 0.25},
         "colors": {"DyePrimaryRGB": 0x2F4168, "DyeSecondaryRGB": 0xDFC476, "DyeAccentRGB": 0x242026, "LowerDyePrimaryRGB": 0x20222A, "LowerDyeSecondaryRGB": 0x38322E, "LowerDyeAccentRGB": 0x1E1A18, "DirtTintRGB": 0x382C20}},
        {"id": "06_m_randomizer", "label": "6. C++ Randomizer (Desert Brute Seed 77)", "gender": "male",
         "randomizer": {"seed": 77, "region": "WesternDesert", "archetype": "IronBodyBrute"}},
    ]

    mcp = UeMcpClient(args.mcp_url)
    mcp.connect()
    raw = mcp.exec_python(UE_SHOWCASE_SCRIPT.format(cfg_json=json.dumps({"work_dir": args.work_dir, "shots": shots})))
    data = json.loads(raw)
    if data.get("ok"):
        _stitch_sheet(data["shots"], Path(args.out_png))
        data["sheet_png"] = args.out_png
    print("PIPELINE_RESULT:" + json.dumps(data, ensure_ascii=False))
    return 0 if data.get("ok") else 1


if __name__ == "__main__":
    raise SystemExit(main())
