"""Loads Pipeline/pipeline_config.json and resolves safe project-scoped paths.
Exports: PipelinePaths, load_paths.
"""
from __future__ import annotations

import json
import os
from dataclasses import dataclass
from pathlib import Path
from typing import Any


@dataclass(frozen=True)
class PipelinePaths:
    project_root: Path
    raw_assets_root: Path
    content_root: Path
    pipeline_root: Path
    manifests_root: Path
    scripts_root: Path
    web_root: Path
    python_exe: Path
    blender_exe: Path
    ue_editor_exe: Path
    ue_build_bat: Path
    ue_mcp_url: str
    cascadeur_mcp_url: str
    hub_host: str
    hub_port: int
    raw_config: dict[str, Any]

    def resolve_safe(self, rel_path: str) -> Path:
        """Resolve a project-relative path and block any traversal outside project_root."""
        cleaned = rel_path.replace("\\", "/").lstrip("/")
        target = (self.project_root / cleaned).resolve()
        root_resolved = self.project_root.resolve()
        try:
            target.relative_to(root_resolved)
        except ValueError as exc:
            raise ValueError(f"Path escapes project root: {rel_path}") from exc
        return target

    def to_rel(self, abs_path: Path) -> str:
        return abs_path.resolve().relative_to(self.project_root.resolve()).as_posix()


def load_paths(project_root_override: Path | None = None) -> PipelinePaths:
    """Resolve project root (env MURIM_PIPELINE_ROOT or auto-discovery) and load config."""
    if project_root_override is not None:
        root = project_root_override.resolve()
    elif os.environ.get("MURIM_PIPELINE_ROOT"):
        root = Path(os.environ["MURIM_PIPELINE_ROOT"]).resolve()
    else:
        here = Path(__file__).resolve()
        root = next(
            (p for p in here.parents if (p / "Pipeline" / "pipeline_config.json").is_file()),
            here.parents[3],
        )

    cfg_path = root / "Pipeline" / "pipeline_config.json"
    cfg = json.loads(cfg_path.read_text(encoding="utf-8"))
    tools = cfg.get("tools", {})
    hub = cfg.get("hub", {})

    venv_py = root / "Pipeline" / ".venv" / "Scripts" / "python.exe"
    python_exe = venv_py if venv_py.is_file() else Path(os.sys.executable)

    return PipelinePaths(
        project_root=root,
        raw_assets_root=(root / cfg.get("raw_assets_root_rel", "RawAssets")).resolve(),
        content_root=(root / cfg.get("content_root_rel", "Content/MurimSim")).resolve(),
        pipeline_root=(root / cfg.get("pipeline_root_rel", "Pipeline")).resolve(),
        manifests_root=(root / cfg.get("manifests_dir_rel", "Pipeline/manifests")).resolve(),
        scripts_root=(root / cfg.get("scripts_dir_rel", "Pipeline/scripts")).resolve(),
        web_root=(root / "Pipeline" / "hub" / "web").resolve(),
        python_exe=python_exe,
        blender_exe=Path(tools.get("blender_exe", "")),
        ue_editor_exe=Path(tools.get("ue_editor_exe", "")),
        ue_build_bat=Path(tools.get("ue_build_bat", "")),
        ue_mcp_url=str(tools.get("ue_mcp_url", "http://127.0.0.1:8000/mcp")),
        cascadeur_mcp_url=str(tools.get("cascadeur_mcp_url", "http://127.0.0.1:8765/mcp")),
        hub_host=str(hub.get("host", "127.0.0.1")),
        hub_port=int(hub.get("port", 8787)),
        raw_config=cfg,
    )
