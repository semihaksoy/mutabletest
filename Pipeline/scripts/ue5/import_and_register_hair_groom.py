"""UE 5.9 MCP Hair Groom Importer (LOD0/1/2 strip-aware FBX) & CO_MurimBase Registration Worker.
Exports: run_import_and_register, main. Emits PIPELINE_RESULT:<json>.
"""
from __future__ import annotations

import argparse
import json
import sys
import tempfile
from pathlib import Path
from typing import Any

sys.path.insert(0, str(Path(__file__).resolve().parent))
from mcp_client import UeMcpClient, load_pipeline_config

UE_IMPORT_AND_REGISTER = r'''
import unreal, asyncio, json, re

CFG = json.loads({cfg_json!r})
skel = unreal.load_asset(CFG["skeleton"])
assert skel is not None, f"Missing skeleton: {{CFG['skeleton']}}"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
skel_sub = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
co_sub = unreal.get_editor_subsystem(unreal.CustomizableObjectScriptingSubsystem)
lvl_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
if lvl_sub.is_in_play_in_editor():
    lvl_sub.editor_request_end_play()
    for _ in range(40):
        await asyncio.sleep(0.25)
        if not lvl_sub.is_in_play_in_editor():
            break

# 1. Import LOD0 FBX with MorphTargets + VertexColor REPLACE + Normals&Tangents
task = unreal.AssetImportTask()
task.filename = CFG["lod0_fbx"]
task.destination_path = CFG["dest_path"]
task.destination_name = CFG["asset_name"]
task.replace_existing = True
task.replace_existing_settings = False
task.automated = True
task.save = True
task.factory = unreal.FbxFactory()
opts = unreal.FbxImportUI()
opts.set_editor_property("import_mesh", True)
opts.set_editor_property("import_textures", False)
opts.set_editor_property("import_materials", False)
opts.set_editor_property("import_as_skeletal", True)
opts.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH)
opts.set_editor_property("skeleton", skel)
sdata = opts.get_editor_property("skeletal_mesh_import_data")
for prop, val in (
    ("import_morph_targets", True),
    ("update_skeleton_reference_pose", False),
    ("use_t0_as_ref_pose", True),
    ("preserve_smoothing_groups", True),
    ("import_meshes_in_bone_hierarchy", True),
    ("convert_scene", True),
    ("vertex_color_import_option", unreal.VertexColorImportOption.REPLACE),
    ("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS),
):
    try:
        sdata.set_editor_property(prop, val)
    except Exception:
        pass
task.options = opts
asset_tools.import_asset_tasks([task])
await asyncio.sleep(0.8)

mesh_pkg = f"{{CFG['dest_path']}}/{{CFG['asset_name']}}"
sm = unreal.load_asset(mesh_pkg)
assert sm is not None, f"Failed to import SkeletalMesh: {{mesh_pkg}}"

# 2. Import strip-aware custom LOD1 & LOD2 (NEVER auto-decimate!)
if CFG.get("lod1_fbx"):
    await skel_sub.import_lod_from_file(sm, 1, CFG["lod1_fbx"])
if CFG.get("lod2_fbx"):
    await skel_sub.import_lod_from_file(sm, 2, CFG["lod2_fbx"])

# 3. Assign verified Material Instances on SkeletalMesh slots & set ScreenSizes / bRemoveDegenerates=False
mi_scalp = unreal.load_asset(CFG["mi_scalp"])
mi_lod0 = unreal.load_asset(CFG["mi_lod0"])
assert mi_scalp and mi_lod0, "Missing hair or scalp MaterialInstanceConstant"
mats = list(sm.materials)
for m in mats:
    sn = str(m.material_slot_name).lower()
    m.material_interface = mi_scalp if "scalp" in sn else mi_lod0
sm.set_editor_property("materials", mats)

screen_sizes = CFG.get("screen_sizes", [1.0, 0.52, 0.28])
for li, ss in enumerate(screen_sizes[:skel_sub.get_lod_count(sm)]):
    skel_sub.set_lod_properties(sm, li, {{
        "ScreenSize": f"(Default={{ss:.6f}})",
        "BuildSettings": "(bRemoveDegenerates=False)",
    }})

unreal.EditorAssetLibrary.save_loaded_asset(sm, only_if_is_dirty=False)
sm_lods = []
for li in range(skel_sub.get_lod_count(sm)):
    secs = skel_sub.list_sections(sm, li)
    sm_lods.append({{"lod": li, "sections": [(str(s.material_slot_name), int(s.num_triangles)) for s in secs]}})

# 4. Register in CO_MurimBase_Male (idempotent)
co = unreal.load_asset(CFG["co_asset"])
assert co is not None, f"Missing CO: {{CFG['co_asset']}}"
ginfo = co_sub.get_graph_info(co)
option_name = CFG["option_name"]

# Find HairStyle switch + enum node dynamically
enum_node = None
switch_node = None
for lk in ginfo.links:
    if lk.input_pin_path.endswith(".Switch Parameter"):
        src = lk.output_pin_path.split(".")[0]
        ni = co_sub.get_node_info(co, src)
        if 'Value="HairStyle"' in str(ni):
            enum_node = src
            switch_node = lk.input_pin_path.split(".")[0]
            break
assert enum_node and switch_node, "Could not locate HairStyle enum/switch in CO"

# Append option_name to Enum Values if not already present
ni_enum = co_sub.get_node_info(co, enum_node)
cur_vals = next((p.value for p in ni_enum.properties if p.name == "Values"), "")
assert cur_vals.startswith("(") and cur_vals.endswith(")"), f"Unexpected Enum Values: {{cur_vals}}"
if f'Name="{{option_name}}"' not in cur_vals:
    new_vals = cur_vals[:-1] + f',(Name="{{option_name}}"))'
    co_sub.set_node_properties(co, enum_node, {{"Values": new_vals}})
    # Force CONodeSwitch to reconstruct its pins from the updated Enum Parameter
    co_sub.add_link(co, f"{{enum_node}}.Enum", f"{{switch_node}}.Switch Parameter")

# Check if option_name is already linked on switch_node (avoid duplicating nodes on re-run)
ginfo = co_sub.get_graph_info(co)
already_linked = any(lk.input_pin_path == f"{{switch_node}}.{{option_name}}" for lk in ginfo.links)

created = {{}}
if not already_linked:
    max_y = max((n.position.y for n in ginfo.nodes), default=13000.0)
    base_y = max(float(CFG.get("graph_y", 0.0)), max_y + 600.0)
    n_sm = co_sub.add_node(
        co,
        "UCustomizableObjectNodeSkeletalMesh",
        {{"SkeletalMesh": f"{{mesh_pkg}}.{{CFG['asset_name']}}"}},
        unreal.Vector2D(-1800.0, base_y),
    ).name
    created["sk_node"] = n_sm

    def _add_sec(mi_path, y_pos, mesh_pin, has_sp_tint):
        mi_obj_name = mi_path.split("/")[-1]
        sn = co_sub.add_node(
            co,
            "UCONodeSkeletalMeshSection",
            {{
                "Material": f"/Script/Engine.MaterialInstanceConstant'{{mi_path}}.{{mi_obj_name}}'",
                "Tags": '("Hair")',
            }},
            unreal.Vector2D(-1220.0, y_pos),
        ).name
        co_sub.add_link(co, f"{{n_sm}}.{{mesh_pin}}", f"{{sn}}.Mesh_Input_Pin")
        co_sub.add_link(co, "CustomizableObjectNodeColorParameter_18.Color", f"{{sn}}.Hair_Tint_RGB")
        co_sub.add_link(co, "CustomizableObjectNodeFloatParameter_194.Float", f"{{sn}}.SaltPepper_Mix")
        if has_sp_tint:
            co_sub.add_link(co, "CustomizableObjectNodeColorParameter_19.Color", f"{{sn}}.SaltPepper_Tint_RGB")
        return sn

    s0_scalp = _add_sec(CFG["mi_scalp"], base_y, "LOD 0 - Section 0 - Mesh", False)
    s0_hair  = _add_sec(CFG["mi_lod0"],  base_y + 180.0, "LOD 0 - Section 1 - Mesh", True)
    s1_scalp = _add_sec(CFG["mi_scalp"], base_y + 360.0, "LOD 1 - Section 0 - Mesh", False)
    s1_hair  = _add_sec(CFG["mi_lod1"],  base_y + 540.0, "LOD 1 - Section 1 - Mesh", True)
    s2_hair  = _add_sec(CFG["mi_lod2"],  base_y + 720.0, "LOD 2 - Section 0 - Mesh", True)

    n_mk = co_sub.add_node(
        co, "UCONodeSkeletalMeshMake_V2", {{}}, unreal.Vector2D(-840.0, base_y)
    ).name
    # Add LOD 1, LOD 2, LOD 3 array input pins on SkeletalMeshMake_V2
    for _ in range(3):
        co_sub.add_pin(co, n_mk)
    co_sub.add_link(co, f"{{s0_scalp}}.Mesh Section_Output_Pin", f"{{n_mk}}.LOD 0")
    co_sub.add_link(co, f"{{s0_hair}}.Mesh Section_Output_Pin",  f"{{n_mk}}.LOD 0")
    co_sub.add_link(co, f"{{s1_scalp}}.Mesh Section_Output_Pin", f"{{n_mk}}.LOD 1")
    co_sub.add_link(co, f"{{s1_hair}}.Mesh Section_Output_Pin",  f"{{n_mk}}.LOD 1")
    co_sub.add_link(co, f"{{s2_hair}}.Mesh Section_Output_Pin",  f"{{n_mk}}.LOD 2")
    co_sub.add_link(co, f"{{s2_hair}}.Mesh Section_Output_Pin",  f"{{n_mk}}.LOD 3")

    n_rs = co_sub.add_node(
        co,
        "UCONodeSkeletalMeshReshape",
        {{
            "bReshapeVertices": "True",
            "bRecomputeNormals": "False",
            "bApplyLaplacianSmoothing": "False",
            "bReshapePose": "False",
            "bReshapePhysics": "False",
        }},
        unreal.Vector2D(-740.0, base_y),
    ).name
    co_sub.add_link(co, f"{{n_mk}}.Skeletal Mesh", f"{{n_rs}}.Base Skeletal Mesh")
    co_sub.add_link(co, "CONodeSkeletalMeshMake_V2_0.Skeletal Mesh", f"{{n_rs}}.Base Shape")
    co_sub.add_link(co, "CONodeSkeletalMeshMorph_77.Skeletal Mesh", f"{{n_rs}}.Target Shape")
    co_sub.add_link(co, f"{{n_rs}}.Skeletal Mesh", f"{{switch_node}}.{{option_name}}")
    created.update({{"make_node": n_mk, "reshape_node": n_rs, "sections": [s0_scalp, s0_hair, s1_scalp, s1_hair, s2_hair]}})

# 5. Async CO Compilation Gate + Save All Dirty Packages
comp_res = await co_sub.compile_customizable_object(co, True)
unreal.EditorAssetLibrary.save_loaded_asset(co, only_if_is_dirty=False)
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
dirty_cnt = len(unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages())

out = {{
    "ok": bool(co.is_compiled()),
    "mesh_pkg": mesh_pkg,
    "morph_count": len(sm.get_all_morph_target_names()),
    "sm_lods": sm_lods,
    "option_name": option_name,
    "already_linked": already_linked,
    "created": created,
    "compile_result": str(comp_res),
    "is_compiled": bool(co.is_compiled()),
    "dirty_packages": dirty_cnt,
}}
with open(CFG["out_json"], "w", encoding="utf-8") as f:
    json.dump(out, f, indent=2)
'''


def run_import_and_register(cfg: dict[str, Any]) -> dict[str, Any]:
    mcp = UeMcpClient(timeout=300.0)
    mcp.connect()
    with tempfile.NamedTemporaryFile(suffix=".json", delete=False) as tf:
        out_json = tf.name
    cfg["out_json"] = out_json
    script = UE_IMPORT_AND_REGISTER.format(cfg_json=json.dumps(cfg))
    mcp.exec_python(script)
    data = json.loads(Path(out_json).read_text(encoding="utf-8"))
    Path(out_json).unlink(missing_ok=True)
    return data


def main() -> None:
    root, pcfg = load_pipeline_config()
    ap = argparse.ArgumentParser(description="Import Hair Groom LOD0/1/2 FBX & register in CO")
    ap.add_argument("--lod0-fbx", required=True)
    ap.add_argument("--lod1-fbx", required=True)
    ap.add_argument("--lod2-fbx", required=True)
    ap.add_argument("--asset-name", required=True)
    ap.add_argument("--dest-path", default="/Game/MurimSim/Characters/Grooms/Male/Hair")
    ap.add_argument("--option-name", required=True)
    ap.add_argument("--mi-lod0", required=True)
    ap.add_argument("--mi-lod1", required=True)
    ap.add_argument("--mi-lod2", required=True)
    ap.add_argument("--mi-scalp", default="/Game/MurimSim/Characters/Materials/Hair/MI_HR_Cycles_ScalpRoot")
    ap.add_argument("--co-asset", default=pcfg["defaults"]["male_co_asset"])
    ap.add_argument("--skeleton", default=pcfg["defaults"]["male_skeleton_asset"])
    ap.add_argument("--graph-y", type=float, default=13240.0)
    args = ap.parse_args()

    cfg = {
        "lod0_fbx": str(Path(args.lod0_fbx).resolve()),
        "lod1_fbx": str(Path(args.lod1_fbx).resolve()),
        "lod2_fbx": str(Path(args.lod2_fbx).resolve()),
        "asset_name": args.asset_name,
        "dest_path": args.dest_path,
        "option_name": args.option_name,
        "mi_lod0": args.mi_lod0,
        "mi_lod1": args.mi_lod1,
        "mi_lod2": args.mi_lod2,
        "mi_scalp": args.mi_scalp,
        "co_asset": args.co_asset,
        "skeleton": args.skeleton,
        "graph_y": args.graph_y,
        "screen_sizes": [1.0, 0.52, 0.28],
    }
    res = run_import_and_register(cfg)
    print(json.dumps(res, indent=2))
    print("PIPELINE_RESULT:" + json.dumps({"ok": res.get("ok", False), "stage": "ue5_import_register_hair", "mesh": res.get("mesh_pkg"), "option": args.option_name}))


if __name__ == "__main__":
    main()
