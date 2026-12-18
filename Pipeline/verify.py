"""Single-command deterministic verification gatekeeper for MutableSample.
Exports: main, run_fast_gates, run_build_gate, run_live_ue_gates, check_skills_integrity
"""
from __future__ import annotations

import argparse
import json
import py_compile
import re
import subprocess
import sys
import time
from pathlib import Path
from typing import Any

LEGACY_SKILL_PATTERNS = (
    r"Users\\fatih",
    r"Tools/CharacterPipeline",
    r"Tools\\CharacterPipeline",
    r"RawAssets/CharacterPipeline",
    r"RawAssets\\CharacterPipeline",
    r"docs/character_pipeline",
    r"MurimSim\.uproject",
    r"Lvl_ModularKitShowcase",
    r"Lvl_MurimLivingGym",
    r"MurimSimEditorLibrary",
    r"\.murim_ai",
    r"05_Exports_UE5",
    r"01_Assets",
)

SKILL_MD_MAX_LINES = 130

MACHINE_PATH_PATTERNS = (
    r"C:\\Users\\",
    r"C:/Users/",
    r"C:\\Program Files",
    r"C:/Program Files",
)

SSOT_OWNER_RULES: tuple[tuple[str, str], ...] = (
    ("| **LOD 0**", ".agents/skills/ue5-asset-optimization/SKILL.md"),
    ("Hair_Attr <= 2048", ".agents/skills/ue5-asset-optimization/SKILL.md"),
    ("-DisableAdaptiveUnity", "Source/MutableSample/AGENTS.md"),
)

GOVERNANCE_DOC_RELS = (
    "AGENTS.md",
    "Pipeline/AGENTS.md",
    "Source/MutableSample/AGENTS.md",
)


def _find_project_root() -> tuple[Path, dict[str, Any]]:
    here = Path(__file__).resolve()
    for parent in (here.parent, *here.parents):
        cfg = parent / "Pipeline" / "pipeline_config.json"
        if cfg.is_file():
            return parent, json.loads(cfg.read_text(encoding="utf-8"))
    raise FileNotFoundError("Pipeline/pipeline_config.json not found.")


def _run_cmd(cmd: list[str], cwd: Path) -> tuple[bool, float, str]:
    t0 = time.perf_counter()
    proc = subprocess.run(cmd, cwd=str(cwd), capture_output=True, text=True, encoding="utf-8", errors="replace")
    dt = round(time.perf_counter() - t0, 2)
    tail = "\n".join((proc.stdout + "\n" + proc.stderr).strip().splitlines()[-12:])
    return proc.returncode == 0, dt, tail


def check_skills_integrity(root: Path) -> dict[str, Any]:
    """Validate skills frontmatter, line caps, cross-doc links, AGENTS.md sync, portability, and SSOT ownership."""
    t0 = time.perf_counter()
    skills_dir = root / ".agents" / "skills"
    rules_dir = root / ".agents" / "rules"
    errors: list[str] = []
    skill_dirs = sorted(d for d in skills_dir.iterdir() if d.is_dir()) if skills_dir.is_dir() else []
    if not skill_dirs:
        errors.append("No project skills found under .agents/skills/")

    for sd in skill_dirs:
        sm = sd / "SKILL.md"
        if not sm.is_file():
            errors.append(f"Missing SKILL.md in {sd.name}")
            continue
        txt = sm.read_text(encoding="utf-8")
        line_count = len(txt.splitlines())
        if line_count > SKILL_MD_MAX_LINES:
            errors.append(f"{sd.name}/SKILL.md exceeds {SKILL_MD_MAX_LINES}-line cap ({line_count})")
        m = re.match(r"^---\r?\n(.*?)\r?\n---\r?\n", txt, re.S)
        if not m:
            errors.append(f"Missing YAML frontmatter in {sd.name}/SKILL.md")
        else:
            nm = re.search(r"^name:\s*(\S+)", m.group(1), re.M)
            dm = re.search(r"^description:", m.group(1), re.M)
            if not nm or nm.group(1) != sd.name:
                errors.append(f"Frontmatter name mismatch in {sd.name}/SKILL.md")
            if not dm:
                errors.append(f"Missing description in {sd.name}/SKILL.md")

    # Sync check: every skill dir must be registered in root AGENTS.md, and vice versa
    agents_md = root / "AGENTS.md"
    if agents_md.is_file():
        agents_txt = agents_md.read_text(encoding="utf-8")
        registered = set(re.findall(r"\.agents/skills/([a-z0-9_-]+)/SKILL\.md", agents_txt))
        on_disk = {d.name for d in skill_dirs}
        for missing_reg in sorted(on_disk - registered):
            errors.append(f"Skill '{missing_reg}' missing from AGENTS.md ownership table")
        for stale_reg in sorted(registered - on_disk):
            errors.append(f"Stale skill '{stale_reg}' listed in AGENTS.md does not exist")

    # Collect all skill, rule, and root governance Markdown docs
    gov_docs: list[Path] = []
    for rel in GOVERNANCE_DOC_RELS:
        p = root / rel
        if p.is_file():
            gov_docs.append(p)
    if rules_dir.is_dir():
        gov_docs.extend(sorted(rules_dir.rglob("*.md")))
    skill_mds = sorted(skills_dir.rglob("*.md")) if skills_dir.is_dir() else []
    gov_docs.extend(skill_mds)

    for f in gov_docs:
        txt = f.read_text(encoding="utf-8")
        rel = f.relative_to(root).as_posix()
        for _, target in re.findall(r"\[([^\]]+)\]\(([^)]+)\)", txt):
            if target.startswith(("http://", "https://", "mailto:", "#")):
                continue
            if not (f.parent / target.split("#")[0]).resolve().exists():
                errors.append(f"Broken link in {rel}: {target}")
        for pat in MACHINE_PATH_PATTERNS:
            if re.search(pat, txt, re.I):
                errors.append(f"Hardcoded machine path '{pat}' in {rel}")
        for marker, owner_rel in SSOT_OWNER_RULES:
            if marker in txt and rel != owner_rel:
                errors.append(f"SSOT duplication '{marker}' in {rel} (owner: {owner_rel})")
        if f in skill_mds:
            for pat in LEGACY_SKILL_PATTERNS:
                if re.search(pat, txt, re.I):
                    errors.append(f"Legacy path pattern '{pat}' in {rel}")

    py_count = 0
    for pyf in sorted(skills_dir.rglob("*.py")) if skills_dir.is_dir() else []:
        py_count += 1
        try:
            py_compile.compile(str(pyf), doraise=True)
        except py_compile.PyCompileError as exc:
            errors.append(f"py_compile failed on {pyf.name}: {exc}")

    return {
        "gate": "skills_integrity",
        "ok": len(errors) == 0,
        "seconds": round(time.perf_counter() - t0, 2),
        "detail": f"{len(skill_dirs)} skills, {len(gov_docs)} docs, {py_count} py" if not errors else "; ".join(errors[:5]),
    }


def _check_pipeline_py_compile(root: Path) -> dict[str, Any]:
    t0 = time.perf_counter()
    skip = {".venv", "__pycache__", ".pytest_cache"}
    errors: list[str] = []
    count = 0
    for f in sorted((root / "Pipeline").rglob("*.py")):
        if any(p in skip for p in f.parts):
            continue
        count += 1
        try:
            py_compile.compile(str(f), doraise=True)
        except py_compile.PyCompileError as exc:
            errors.append(f"{f.relative_to(root).as_posix()}: {exc.msg}")
    return {
        "gate": "pipeline_py_compile",
        "ok": len(errors) == 0,
        "seconds": round(time.perf_counter() - t0, 2),
        "detail": f"{count} scripts compiled cleanly" if not errors else "; ".join(errors[:5]),
    }


def _check_no_live_coding_patches(root: Path) -> dict[str, Any]:
    t0 = time.perf_counter()
    bin_dir = root / "Binaries" / "Win64"
    patches = sorted(p.name for p in bin_dir.glob("*.patch_*.dll")) if bin_dir.is_dir() else []
    return {
        "gate": "no_live_coding_patches",
        "ok": len(patches) == 0,
        "seconds": round(time.perf_counter() - t0, 2),
        "detail": "0 .patch_*.dll files" if not patches else f"Found Live Coding patches: {', '.join(patches[:5])}",
    }


def run_fast_gates(root: Path, py_exe: str) -> list[dict[str, Any]]:
    """Run all offline deterministic gates (pytest + line caps + skill integrity + py_compile + patch guard)."""
    ok, dt, tail = _run_cmd([py_exe, "-m", "pytest", "Pipeline/hub/tests", "-v"], root)
    summary_line = next((ln for ln in reversed(tail.splitlines()) if "passed" in ln or "failed" in ln), tail.splitlines()[-1] if tail else "")
    return [
        {"gate": "pytest_hub_and_caps", "ok": ok, "seconds": dt, "detail": summary_line.strip("= ")},
        check_skills_integrity(root),
        _check_pipeline_py_compile(root),
        _check_no_live_coding_patches(root),
    ]


def run_build_gate(root: Path, cfg: dict[str, Any]) -> dict[str, Any]:
    """Run clean Win64 Development Unity C++ build via Build.bat (requires UnrealEditor.exe closed)."""
    proc = subprocess.run(
        ["powershell", "-NoProfile", "-Command", "Get-Process UnrealEditor -ErrorAction SilentlyContinue | Measure-Object | Select-Object -ExpandProperty Count"],
        capture_output=True, text=True,
    )
    if proc.stdout.strip().isdigit() and int(proc.stdout.strip()) > 0:
        return {"gate": "ue5_unity_build", "ok": False, "seconds": 0.0, "detail": "UnrealEditor.exe is running; close Editor before Build.bat"}

    build_bat = cfg.get("tools", {}).get("ue_build_bat", "")
    uproject = str(root / cfg.get("uproject_rel", "MutableSample.uproject"))
    if not build_bat or not Path(build_bat).is_file():
        return {"gate": "ue5_unity_build", "ok": False, "seconds": 0.0, "detail": f"Build.bat not found: {build_bat}"}

    ok, dt, tail = _run_cmd(
        [build_bat, "MutableSampleEditor", "Win64", "Development", f"-Project={uproject}", "-WaitMutex", "-FromMsBuild", "-DisableAdaptiveUnity"],
        root,
    )
    last = tail.splitlines()[-1] if tail else ""
    return {"gate": "ue5_unity_build", "ok": ok, "seconds": dt, "detail": last}


def run_live_ue_gates(root: Path, py_exe: str) -> list[dict[str, Any]]:
    """Run live UE 5.9 MCP verification gates (requires UnrealEditor.exe running with MCP on port 8000)."""
    checks = [
        ("ue5_co_health", "Pipeline/scripts/ue5/run_quick_co_health_check.py"),
        ("ue5_groom_texture_budget", "Pipeline/scripts/ue5/check_groom_texture_budget.py"),
        ("ue5_groom_material_parity", "Pipeline/scripts/ue5/check_groom_material_parity.py"),
    ]
    out: list[dict[str, Any]] = []
    for name, rel in checks:
        ok, dt, tail = _run_cmd([py_exe, rel], root)
        res_line = next((ln for ln in reversed(tail.splitlines()) if ln.startswith("PIPELINE_RESULT:")), tail.splitlines()[-1] if tail else "")
        out.append({"gate": name, "ok": ok, "seconds": dt, "detail": res_line[:140]})
    return out


def _parse_args() -> argparse.Namespace:
    p = argparse.ArgumentParser(description="Single-command MutableSample verification gatekeeper")
    p.add_argument("--fast", action="store_true", help="Run fast offline gates (default when no mode flag given)")
    p.add_argument("--build", action="store_true", help="Also run Win64 Unity C++ Build.bat (Editor must be closed)")
    p.add_argument("--live", action="store_true", help="Also run live UE 5.9 MCP gates (Editor must be open)")
    p.add_argument("--all", action="store_true", help="Run fast + build + live gates")
    p.add_argument("--json", action="store_true", help="Print compact JSON output only")
    return p.parse_args()


def main() -> None:
    args = _parse_args()
    root, cfg = _find_project_root()
    venv_py = root / "Pipeline" / ".venv" / "Scripts" / "python.exe"
    py_exe = str(venv_py) if venv_py.is_file() else sys.executable

    run_build = args.build or args.all
    run_live = args.live or args.all
    results = run_fast_gates(root, py_exe)
    if run_build:
        results.append(run_build_gate(root, cfg))
    if run_live:
        results.extend(run_live_ue_gates(root, py_exe))

    all_ok = all(r["ok"] for r in results)
    if not args.json:
        print("=== MutableSample Verify Gatekeeper ===")
        for r in results:
            tag = "PASS" if r["ok"] else "FAIL"
            print(f"  [{tag}] {r['gate']:26s} ({r['seconds']:5.2f}s)  {r['detail']}")
        print(f"OVERALL: {'PASS' if all_ok else 'FAIL'} ({sum(1 for r in results if r['ok'])}/{len(results)})")

    print("PIPELINE_RESULT:" + json.dumps({"ok": all_ok, "stage": "verify", "passed": sum(1 for r in results if r["ok"]), "total": len(results), "gates": results}))
    raise SystemExit(0 if all_ok else 1)


if __name__ == "__main__":
    main()
