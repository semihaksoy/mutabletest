"""Unit tests for deterministic skill and governance doc guards in Pipeline/verify.py.
Exports: test_live_skills_integrity_passes, test_skill_line_cap_enforced,
         test_machine_path_and_broken_link_blocked, test_agents_registry_sync_and_ssot_guard
"""
from __future__ import annotations

from pathlib import Path

from Pipeline.verify import SKILL_MD_MAX_LINES, check_skills_integrity

PROJECT_ROOT = Path(__file__).resolve().parents[3]


def _make_mini_workspace(tmp_path: Path, skill_body: str = "Body line.\n", extra_agents: str = "") -> Path:
    """Create a minimal valid skill + AGENTS.md + rule tree for isolated guard testing."""
    skill_dir = tmp_path / ".agents" / "skills" / "sample-skill"
    skill_dir.mkdir(parents=True)
    (skill_dir / "SKILL.md").write_text(
        "---\nname: sample-skill\ndescription: Sample skill.\n---\n\n# Sample\n" + skill_body,
        encoding="utf-8",
    )
    rules_dir = tmp_path / ".agents" / "rules"
    rules_dir.mkdir(parents=True)
    (rules_dir / "sample.md").write_text("# Rule\nSee [skill](../skills/sample-skill/SKILL.md).\n", encoding="utf-8")
    (tmp_path / "AGENTS.md").write_text(
        "# Project\n- [sample-skill](.agents/skills/sample-skill/SKILL.md)\n" + extra_agents,
        encoding="utf-8",
    )
    return tmp_path


def test_live_skills_integrity_passes():
    res = check_skills_integrity(PROJECT_ROOT)
    assert res["ok"] is True, res["detail"]
    assert "5 skills" in res["detail"]


def test_skill_line_cap_enforced(tmp_path: Path):
    ok_root = _make_mini_workspace(tmp_path)
    assert check_skills_integrity(ok_root)["ok"] is True

    bloated = "".join(f"line {i}\n" for i in range(SKILL_MD_MAX_LINES + 5))
    (ok_root / ".agents" / "skills" / "sample-skill" / "SKILL.md").write_text(
        "---\nname: sample-skill\ndescription: Sample skill.\n---\n" + bloated,
        encoding="utf-8",
    )
    res = check_skills_integrity(ok_root)
    assert res["ok"] is False
    assert "exceeds" in res["detail"]


def test_machine_path_and_broken_link_blocked(tmp_path: Path):
    root = _make_mini_workspace(
        tmp_path,
        extra_agents="Broken [missing](docs/does_not_exist.md) and C:\\Users\\dev\\file.uproject\n",
    )
    res = check_skills_integrity(root)
    assert res["ok"] is False
    assert "Broken link in AGENTS.md" in res["detail"]
    assert "Hardcoded machine path" in res["detail"]


def test_agents_registry_sync_and_ssot_guard(tmp_path: Path):
    root = _make_mini_workspace(
        tmp_path,
        skill_body="Copied table row: | **LOD 0** | 1.00 |\n",
        extra_agents="- [ghost](.agents/skills/ghost-skill/SKILL.md)\n",
    )
    orphan = root / ".agents" / "skills" / "unlisted-skill"
    orphan.mkdir(parents=True)
    (orphan / "SKILL.md").write_text(
        "---\nname: unlisted-skill\ndescription: Unlisted.\n---\n\n# Unlisted\n",
        encoding="utf-8",
    )
    res = check_skills_integrity(root)
    assert res["ok"] is False
    assert "unlisted-skill" in res["detail"]
    assert "ghost-skill" in res["detail"]
    assert "SSOT duplication" in res["detail"]
