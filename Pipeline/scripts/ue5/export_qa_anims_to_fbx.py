"""Export retargeted UE 5.9 MetaHuman QA animations to RawAssets/04_Animations/Exports_UE5/*.fbx for Blender Motion QA.
Exports: DEFAULT_QA_ANIMS, main. Emits PIPELINE_RESULT:<json>.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from mcp_client import UeMcpClient, load_pipeline_config

DEFAULT_QA_ANIMS: tuple[str, ...] = (
    "/Game/MurimSim/Animations/AS_Katana_Combo",
    "/Game/MurimSim/Animations/GASP/AS_GASP_Run",
    "/Game/MurimSim/Animations/GASP/AS_GASP_CrouchWalk",
    "/Game/MurimSim/Animations/GASP/AS_GASP_SitBench",
    "/Game/MurimSim/Animations/GASP/AS_GASP_ClimbHigh",
)

UE_EXPORT_SCRIPT = r'''
import unreal, json, os

ASSETS = {assets_json}
OUT_DIR = {out_dir_json}
os.makedirs(OUT_DIR, exist_ok=True)

exported = []
failed = []
for asset_path in ASSETS:
    anim = unreal.load_asset(asset_path)
    if anim is None:
        failed.append({{"asset": asset_path, "error": "not_found"}})
        continue
    name = anim.get_name()
    fbx_path = os.path.join(OUT_DIR, f"{{name}}.fbx")
    task = unreal.AssetExportTask()
    task.object = anim
    task.filename = fbx_path
    task.automated = True
    task.prompt = False
    task.replace_identical = True
    opts = unreal.FbxExportOption()
    opts.fbx_export_compatibility = unreal.FbxExportCompatibility.FBX_2020
    opts.ascii = False
    opts.force_front_x_axis = False
    opts.export_preview_mesh = False
    opts.export_local_time = True
    task.options = opts
    ok = unreal.Exporter.run_asset_export_task(task)
    if ok and os.path.isfile(fbx_path) and os.path.getsize(fbx_path) > 1024:
        exported.append({{"asset": asset_path, "fbx": fbx_path, "bytes": os.path.getsize(fbx_path)}})
    else:
        failed.append({{"asset": asset_path, "fbx": fbx_path, "error": "export_failed"}})

json.dumps({{"ok": len(failed) == 0 and len(exported) > 0, "exported": exported, "failed": failed}})
'''


def main() -> None:
    root, cfg = load_pipeline_config()
    ap = argparse.ArgumentParser(description="Export UE 5.9 QA animations to Blender-ready FBXs")
    ap.add_argument("--assets", default="", help="Comma-separated /Game/... anim asset paths (default: 5 core QA anims)")
    ap.add_argument("--out-dir", default="", help="Output directory (default: RawAssets/04_Animations/Exports_UE5)")
    ap.add_argument("--mcp-url", default=cfg["tools"]["ue_mcp_url"])
    args = ap.parse_args()

    assets = [a.strip() for a in args.assets.split(",") if a.strip()] if args.assets else list(DEFAULT_QA_ANIMS)
    out_dir = Path(args.out_dir) if args.out_dir else (root / cfg["raw_assets_root_rel"] / "04_Animations" / "Exports_UE5")

    mcp = UeMcpClient(args.mcp_url, timeout=180.0)
    mcp.connect()
    raw = mcp.exec_python(
        UE_EXPORT_SCRIPT.format(assets_json=json.dumps(assets), out_dir_json=json.dumps(str(out_dir)))
    )
    print(f"PIPELINE_RESULT:{raw}")


if __name__ == "__main__":
    main()
