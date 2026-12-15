"""Quick UE 5.9 MCP health & CustomizableObject parameter check.
Exports: main. Emits PIPELINE_RESULT:<json>.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from mcp_client import UeMcpClient, load_pipeline_config

UE_HEALTH_SCRIPT = r'''
import unreal, json

co_m = unreal.load_asset({co_male_json})
co_f = unreal.load_asset({co_female_json})
dirty = unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
json.dumps({{
    "ok": bool(co_m and co_f),
    "in_pie": bool(les.is_in_play_in_editor()),
    "dirty_packages": len(dirty),
    "male_params": co_m.get_parameter_count() if co_m else 0,
    "female_params": co_f.get_parameter_count() if co_f else 0,
}})
'''


def main() -> None:
    _, cfg = load_pipeline_config()
    p = argparse.ArgumentParser()
    p.add_argument("--mcp-url", default=cfg["tools"]["ue_mcp_url"])
    args = p.parse_args()

    mcp = UeMcpClient(args.mcp_url)
    mcp.connect()
    raw = mcp.exec_python(
        UE_HEALTH_SCRIPT.format(
            co_male_json=json.dumps(cfg["defaults"]["male_co_asset"]),
            co_female_json=json.dumps(cfg["defaults"]["female_co_asset"]),
        )
    )
    print(f"PIPELINE_RESULT:{raw}")


if __name__ == "__main__":
    main()
