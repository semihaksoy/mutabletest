"""Read-only 3-layer Outfit Surface, Mask, 3D UV-Seam & UE 5.9 Buffer Visualization QA runner.
Checks MI/BC hygiene (~0% FP), 3D UV-seam TintMask continuity (~1-3% FP via Blender), and captures a 4x4
Lit/Unlit/Metallic/Roughness X-Ray contact sheet across Front/Back/Left/Right in Lvl_MurimLobby PIE.
Exports: main. Emits PIPELINE_RESULT:<json>.
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import Any

from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parent))
from mcp_client import UeMcpClient, load_pipeline_config

SLOT_CAMERA: dict[str, tuple[str, float, float]] = {
    "Head": ("head", -6.0, 22.0),
    "Torso": ("body", -4.0, 22.0),
    "Hands": ("body", -6.0, 26.0),
    "Legs": ("body", -14.0, 30.0),
    "Feet": ("body", -22.0, 24.0),
}

BLENDER_SEAM_SNIPPET = r'''
import bpy, bmesh, json, sys, numpy as np
cfg = json.loads(sys.argv[-1])
bpy.ops.wm.open_mainfile(filepath=cfg["blend"])

def load_rgb(path):
    if not path: return None
    img = bpy.data.images.load(path)
    w, h = img.size[0], img.size[1]
    arr = np.empty(w * h * 4, dtype=np.float32)
    img.pixels.foreach_get(arr)
    return arr.reshape((h, w, 4))[:, :, :3]

tm = load_rgb(cfg["tintmask"])
bc = load_rgb(cfg.get("bc", ""))
th, tw = tm.shape[0], tm.shape[1]
bh, bw = (bc.shape[0], bc.shape[1]) if bc is not None else (0, 0)

def sample_ch(u, v):
    x = max(0, min(tw - 1, int((u % 1.0) * (tw - 1))))
    y = max(0, min(th - 1, int((v % 1.0) * (th - 1))))
    r, g, b = tm[y, x]
    if r < 0.12 and g < 0.12 and b < 0.12: return -1
    return 0 if (r >= g and r >= b) else (1 if g >= b else 2)

def sample_bc(u, v):
    if bc is None: return np.zeros(3)
    x = max(0, min(bw - 1, int((u % 1.0) * (bw - 1))))
    y = max(0, min(bh - 1, int((v % 1.0) * (bh - 1))))
    return bc[y, x]

mesh_obj = None
for o in bpy.data.objects:
    if o.type == "MESH" and (cfg["slot"].lower() in o.name.lower() or len(bpy.data.objects) <= 3):
        if len(o.data.polygons) > 200:
            mesh_obj = o
            break
if mesh_obj is None:
    print("SEAM_JSON:" + json.dumps({"ok": False, "error": "No matching mesh object in blend"}))
    raise SystemExit(0)

bm = bmesh.new()
bm.from_mesh(mesh_obj.data)
uv_lay = bm.loops.layers.uv.active
seam_edges = 0
mismatch_same_bc = []
mismatch_all = 0
for e in bm.edges:
    if len(e.link_faces) != 2: continue
    f0, f1 = e.link_faces[0], e.link_faces[1]
    l0 = [l for l in f0.loops if l.vert in e.verts]
    l1 = [l for l in f1.loops if l.vert in e.verts]
    if len(l0) != 2 or len(l1) != 2: continue
    u0 = sum(l[uv_lay].uv.x for l in l0) * 0.5
    v0 = sum(l[uv_lay].uv.y for l in l0) * 0.5
    u1 = sum(l[uv_lay].uv.x for l in l1) * 0.5
    v1 = sum(l[uv_lay].uv.y for l in l1) * 0.5
    if abs(u0 - u1) + abs(v0 - v1) < 0.015: continue
    seam_edges += 1
    c0, c1 = sample_ch(u0, v0), sample_ch(u1, v1)
    if c0 != c1 and c0 >= 0 and c1 >= 0:
        mismatch_all += 1
        dbc = float(np.abs(sample_bc(u0, v0) - sample_bc(u1, v1)).mean() * 255.0) if bc is not None else 0.0
        if bc is None or dbc < 26.0:
            co = (e.verts[0].co + e.verts[1].co) * 0.5
            mismatch_same_bc.append({"ch": [c0, c1], "dbc": round(dbc, 1), "x": round(co.x, 3), "y": round(co.y, 3), "z": round(co.z, 3)})
bm.free()
print("SEAM_JSON:" + json.dumps({
    "ok": True, "mesh": mesh_obj.name, "seam_edges": seam_edges,
    "channel_mismatch_total": mismatch_all,
    "suspect_same_color_seam_edges": len(mismatch_same_bc),
    "samples": mismatch_same_bc[:12],
}))
'''

UE_BUFFER_SCRIPT = r'''
import unreal, json, asyncio, os

CFG = {cfg_json}
mel = unreal.MaterialEditingLibrary
mi_path = f"/Game/MurimSim/Outfits/{{CFG['outfit']}}/Materials/MI_{{CFG['outfit']}}_{{CFG['slot']}}"
bc_path = f"/Game/MurimSim/Outfits/{{CFG['outfit']}}/Textures/T_{{CFG['outfit']}}_{{CFG['slot']}}_BC"
n_path = f"/Game/MurimSim/Outfits/{{CFG['outfit']}}/Textures/T_{{CFG['outfit']}}_{{CFG['slot']}}_N"
mi = unreal.load_asset(mi_path)
bc_tex = unreal.load_asset(bc_path)
n_tex = unreal.load_asset(n_path)

hygiene = {{"mi_path": mi_path, "mi_found": mi is not None, "warnings": [], "hard_fails": []}}
if n_tex:
    flip_g = bool(n_tex.get_editor_property("flip_green_channel"))
    hygiene["normal_flip_green_channel"] = flip_g
    if flip_g:
        hygiene["hard_fails"].append(f"{{n_path}} has flip_green_channel=True (double-flips DirectX -Y normal map!)")
if mi:
    use_t1 = float(mel.get_material_instance_scalar_parameter_value(mi, "UseTier1Mask"))
    use_pr = float(mel.get_material_instance_scalar_parameter_value(mi, "UseMaterialPresets"))
    fp_cav = float(mel.get_material_instance_scalar_parameter_value(mi, "FullPBRMicroAlbedoScale"))
    dn = {{}}
    for ch in ("R", "G", "B"):
        t = mel.get_material_instance_texture_parameter_value(mi, f"DetailNormalTex_{{ch}}")
        dn[ch] = t.get_name() if t else None
    hygiene.update({{"UseTier1Mask": use_t1, "UseMaterialPresets": use_pr, "FullPBRMicroAlbedoScale": fp_cav, "DetailNormals": dn}})
    if use_pr < 0.5:
        hygiene["hard_fails"].append("UseMaterialPresets != 1.0")
    if use_t1 < 0.5 and fp_cav <= 0.0:
        hygiene["warnings"].append("Full PBR slot has FullPBRMicroAlbedoScale <= 0.0")
    if bc_tex and use_t1 < 0.5:
        comp = str(bc_tex.get_editor_property("compression_settings"))
        hygiene["bc_compression"] = comp
        if "TC_BC7" not in comp:
            hygiene["warnings"].append(f"BC uses {{comp}} instead of TC_BC7 (risk of dark-cloth chroma banding)")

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
        if ues.get_game_world(): break
    await asyncio.sleep(1.4)

gw = ues.get_game_world()
ws = None
for _ in range(60):
    ws = next((o for o in unreal.ObjectIterator() if isinstance(o, unreal.MurimLobbyWebUISubsystem) and o.get_outer() == gw), None)
    if ws and ws.get_bridge(): break
    await asyncio.sleep(0.25)
br = ws.get_bridge()
await asyncio.sleep(0.4)

br.call_method("SetLeftPanelCollapsed", (True,))
br.call_method("SetRightPanelCollapsed", (True,))
br.call_method("SetLightingPreset", ("studio",))
br.call_method("SetForcedLod", (0,))
br.call_method("SetGender", (CFG["gender"],))
await asyncio.sleep(0.9)
br.call_method("ResetToAPose")
br.call_method("SetPhysique", (0.5, 0.0))

coi = csync = None
for a in unreal.GameplayStatics.get_all_actors_of_class(gw, unreal.Actor):
    if "CharacterActor" in a.get_class().get_name():
        coi = a.get_component_by_class(unreal.CustomizableSkeletalComponent).get_customizable_object_instance()
        csync = a.get_component_by_class(unreal.MurimClothSyncComponent)
        break
co = coi.get_customizable_object()
equip = {{"Outfit_Head": "None", "Outfit_Torso": "None", "Outfit_Hands": "None", "Outfit_Legs": "None", "Outfit_Feet": "None"}}
equip[f"Outfit_{{CFG['slot']}}"] = CFG["outfit"]
if CFG["slot"] == "Torso":
    equip["Outfit_Legs"] = CFG["outfit"]
for p, v in equip.items():
    if co.contains_parameter(p):
        coi.set_enum_parameter_selected_option(p, v)
for p in ("DyeStrength", "LowerDyeStrength", "PatternStrength", "TrimPatternStrength", "FabricFade", "HemDirtAmount", "GrungeAmount"):
    if co.contains_parameter(p):
        coi.set_float_parameter_selected_option(p, 0.0)
coi.update_skeletal_mesh_async(True, True)
await asyncio.sleep(1.4)
if csync:
    csync.sync_if_needed(False)
await asyncio.sleep(0.4)

pc = unreal.GameplayStatics.get_player_controller(gw, 0)
cam = pc.get_view_target().get_component_by_class(unreal.CameraComponent)
angles = [("front", 0.0), ("back", 180.0), ("left", -85.0), ("right", 85.0)]
modes = [
    ("lit", ["ShowFlag.VisualizeBuffer 0", "viewmode lit"]),
    ("unlit", ["ShowFlag.VisualizeBuffer 0", "viewmode unlit"]),
    ("metallic", ["viewmode lit", "ShowFlag.VisualizeBuffer 1", "r.BufferVisualizationTarget Metallic"]),
    ("roughness", ["ShowFlag.VisualizeBuffer 1", "r.BufferVisualizationTarget Roughness"]),
]

snaps = {{}}
for aname, yaw in angles:
    br.call_method("SetCameraPreset", (CFG["cam_preset"],))
    br.call_method("SetCameraOrbit", (float(yaw), float(CFG["cam_pitch"])))
    if cam: cam.set_field_of_view(float(CFG["cam_fov"]))
    await asyncio.sleep(1.0)
    for mname, cmds in modes:
        for c in cmds:
            unreal.SystemLibrary.execute_console_command(gw, c, pc)
        await asyncio.sleep(0.32)
        p = os.path.join(CFG["work_dir"], f"{{aname}}_{{mname}}.png")
        unreal.MurimMutableTestLibrary.capture_active_viewport_to_png(p)
        snaps[f"{{aname}}_{{mname}}"] = p

unreal.SystemLibrary.execute_console_command(gw, "ShowFlag.VisualizeBuffer 0", pc)
unreal.SystemLibrary.execute_console_command(gw, "viewmode lit", pc)
await asyncio.sleep(0.25)
les.editor_request_end_play()
await asyncio.sleep(0.7)
json.dumps({{"ok": True, "hygiene": hygiene, "snaps": snaps}})
'''


def _check_tintmask_png(path: Path) -> dict[str, Any]:
    if not path.is_file():
        return {"found": False}
    im = Image.open(path).convert("RGB")
    px = list(im.getdata())
    n = len(px)
    r = sum(1 for a, b, c in px if a > 128)
    g = sum(1 for a, b, c in px if b > 128)
    b = sum(1 for a, b, c in px if c > 128)
    blk = sum(1 for a, b, c in px if a < 32 and b < 32 and c < 32)
    return {
        "found": True, "size": list(im.size),
        "R_pct": round(r / n * 100, 2), "G_pct": round(g / n * 100, 2),
        "B_pct": round(b / n * 100, 2), "black_unpainted_pct": round(blk / n * 100, 4),
    }


def _run_blender_seam_check(blender_exe: str, blend_path: Path, tm_path: Path, bc_path: Path | None, slot: str) -> dict[str, Any]:
    if not blend_path.is_file() or not tm_path.is_file():
        return {"skipped": True, "reason": f"Missing {blend_path.name} or {tm_path.name}"}
    payload = json.dumps({"blend": str(blend_path), "tintmask": str(tm_path), "bc": str(bc_path) if bc_path and bc_path.is_file() else "", "slot": slot})
    with tempfile.NamedTemporaryFile("w", suffix=".py", delete=False, encoding="utf-8") as tf:
        tf.write(BLENDER_SEAM_SNIPPET)
        script_p = Path(tf.name)
    try:
        proc = subprocess.run([blender_exe, "--background", "--python", str(script_p), "--", payload], capture_output=True, text=True, timeout=90)
        for line in proc.stdout.splitlines():
            if line.startswith("SEAM_JSON:"):
                return json.loads(line[10:])
        return {"ok": False, "stderr_tail": proc.stderr[-400:]}
    finally:
        script_p.unlink(missing_ok=True)


def _stitch_4x4(snaps: dict[str, str], out_png: Path, title_prefix: str) -> None:
    angles = [("front", "Front"), ("back", "Back"), ("left", "Left"), ("right", "Right")]
    modes = [("lit", "Lit (Studio)"), ("unlit", "BaseColor (Unlit)"), ("metallic", "Metallic"), ("roughness", "Roughness")]
    first = Image.open(snaps["front_lit"]).convert("RGB")
    w, h = first.size
    crop_w = int(w * 0.56)
    x0 = (w - crop_w) // 2
    tw, th = 520, int(520 * h / crop_w)
    sheet = Image.new("RGB", (tw * 4, th * 4), (16, 18, 22))
    for r, (mkey, mlbl) in enumerate(modes):
        for c, (akey, albl) in enumerate(angles):
            im = Image.open(snaps[f"{akey}_{mkey}"]).convert("RGB")
            cr = im.crop((x0, 0, x0 + crop_w, h)).resize((tw, th), Image.Resampling.LANCZOS)
            dr = ImageDraw.Draw(cr)
            dr.rectangle([(0, 0), (tw, 28)], fill=(14, 16, 22))
            dr.text((8, 7), f"{title_prefix} | {albl} - {mlbl}", fill=(242, 244, 248))
            sheet.paste(cr, (c * tw, r * th))
    out_png.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(out_png)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Read-only 3-layer Outfit Surface, Mask, UV-Seam & Buffer QA.")
    ap.add_argument("--outfit", required=True)
    ap.add_argument("--slot", required=True, choices=["Head", "Torso", "Hands", "Legs", "Feet"])
    ap.add_argument("--gender", default="male", choices=["male", "female"])
    ap.add_argument("--skip-seam", action="store_true")
    args = ap.parse_args(argv)

    root, cfg = load_pipeline_config()
    outfit_dir = root / "RawAssets" / "03_Outfits" / args.outfit
    tm_path = outfit_dir / "textures" / f"T_{args.outfit}_{args.slot}_TintMask.png"
    bc_path = outfit_dir / "textures" / f"T_{args.outfit}_{args.slot}_BC.png"
    baked_blend = outfit_dir / "source" / "bake" / f"{args.outfit}_{args.slot}_baked.blend"
    out_sheet = outfit_dir / "qa" / f"ue5_surface_qa_{args.slot}.png"

    tm_stats = _check_tintmask_png(tm_path)
    seam_res = {"skipped": True} if args.skip_seam else _run_blender_seam_check(cfg["tools"]["blender_exe"], baked_blend, tm_path, bc_path, args.slot)

    cam_preset, cam_pitch, cam_fov = SLOT_CAMERA[args.slot]
    with tempfile.TemporaryDirectory(prefix="murim_surface_qa_") as tmp_dir:
        ue_cfg = {"outfit": args.outfit, "slot": args.slot, "gender": args.gender, "cam_preset": cam_preset, "cam_pitch": cam_pitch, "cam_fov": cam_fov, "work_dir": tmp_dir}
        client = UeMcpClient(cfg["tools"]["ue_mcp_url"], timeout=180.0)
        client.connect()
        ue_res = json.loads(client.exec_python(UE_BUFFER_SCRIPT.format(cfg_json=json.dumps(ue_cfg))))
        _stitch_4x4(ue_res["snaps"], out_sheet, f"{args.outfit} {args.slot}")

    hard_fails = list(ue_res["hygiene"].get("hard_fails", []))
    if tm_stats.get("found") and tm_stats["black_unpainted_pct"] > 0.0:
        hard_fails.append(f"TintMask has {tm_stats['black_unpainted_pct']}% unpainted black pixels")
    if seam_res.get("ok") and seam_res.get("suspect_same_color_seam_edges", 0) > 0:
        hard_fails.append(f"3D UV-seam TintMask break on {seam_res['suspect_same_color_seam_edges']} same-color edges")

    result = {
        "ok": len(hard_fails) == 0, "outfit": args.outfit, "slot": args.slot,
        "hard_fails": hard_fails, "warnings": ue_res["hygiene"].get("warnings", []),
        "hygiene": ue_res["hygiene"], "tintmask_stats": tm_stats, "uv_seam_check": seam_res,
        "buffer_sheet": str(out_sheet),
    }
    print("PIPELINE_RESULT:" + json.dumps(result, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
