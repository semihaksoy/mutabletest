"""One-command safe Google Drive backup for MutableSample (git bundle + cache-free mirror + LFS archive).
Exports: main, resolve_backup_root, create_git_bundle, sync_mirror, sync_lfs_archive, run_backup
"""
from __future__ import annotations

import argparse
import datetime as dt
import json
import os
import subprocess
import sys
import time
from pathlib import Path
from typing import Any

DEFAULT_BACKUP_DIR_NAME = "MutableSample_Backups"
DEFAULT_DRIVE_ROOTS = (
    "G:/Drive'ım",
    "G:/My Drive",
)

EXCLUDE_DIRS = (
    ".git",
    "Intermediate",
    "DerivedDataCache",
    "Binaries",
    "Saved",
    "Build",
    ".vs",
    ".idea",
    ".vscode",
    ".pytest_cache",
    "__pycache__",
    ".venv",
    "runtime_logs",
)

EXCLUDE_FILES = (
    "*.tmp",
    "*.log",
    "*.pdb",
    "*.patch_*",
    "*.ilk",
    "*.obj",
    "*.pch",
    "*.blend1",
    "*.blend2",
    "Thumbs.db",
    "Desktop.ini",
)


def _find_project_root() -> Path:
    here = Path(__file__).resolve()
    for parent in (here.parent, *here.parents):
        if (parent / "Pipeline" / "pipeline_config.json").is_file():
            return parent
    raise FileNotFoundError("Pipeline/pipeline_config.json not found.")


def resolve_backup_root(dest_arg: str | None = None) -> Path:
    """Resolve Google Drive backup destination from CLI arg, env var, or mounted Drive root."""
    if dest_arg:
        return Path(dest_arg).expanduser().resolve()
    env_dest = os.environ.get("MURIM_GDRIVE_BACKUP_DIR", "").strip()
    if env_dest:
        return Path(env_dest).expanduser().resolve()
    for candidate in DEFAULT_DRIVE_ROOTS:
        root = Path(candidate)
        if root.is_dir():
            return root / DEFAULT_BACKUP_DIR_NAME
    raise FileNotFoundError(
        "Google Drive mount not found (checked G:/Drive'ım, G:/My Drive). "
        "Pass --dest <path> or set MURIM_GDRIVE_BACKUP_DIR."
    )


def _git_info(project_root: Path) -> dict[str, Any]:
    def _run(args: list[str]) -> str:
        p = subprocess.run(["git", *args], cwd=str(project_root), capture_output=True, text=True, check=False)
        return p.stdout.strip()

    dirty_lines = [ln for ln in _run(["status", "--porcelain"]).splitlines() if ln.strip()]
    return {
        "branch": _run(["rev-parse", "--abbrev-ref", "HEAD"]) or "unknown",
        "head_sha": _run(["rev-parse", "--short", "HEAD"]) or "unknown",
        "commit_count": int(_run(["rev-list", "--all", "--count"]) or "0"),
        "dirty_count": len(dirty_lines),
    }


def create_git_bundle(
    project_root: Path,
    bundles_dir: Path,
    stamp: str,
    keep_bundles: int = 10,
    dry_run: bool = False,
) -> dict[str, Any]:
    """Pack full Git history (--all) into a single corruption-proof bundle file."""
    t0 = time.perf_counter()
    bundle_path = bundles_dir / f"MutableSample_{stamp}.bundle"
    if dry_run:
        return {"ok": True, "dry_run": True, "path": str(bundle_path), "size_mb": 0.0, "seconds": 0.0}

    bundles_dir.mkdir(parents=True, exist_ok=True)
    proc = subprocess.run(
        ["git", "bundle", "create", str(bundle_path), "--all"],
        cwd=str(project_root),
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
    )
    ok = proc.returncode == 0 and bundle_path.is_file()
    size_mb = round(bundle_path.stat().st_size / (1024 * 1024), 2) if ok else 0.0

    pruned: list[str] = []
    if ok and keep_bundles > 0:
        existing = sorted(bundles_dir.glob("MutableSample_*.bundle"), key=lambda p: p.stat().st_mtime, reverse=True)
        for old in existing[keep_bundles:]:
            old.unlink(missing_ok=True)
            pruned.append(old.name)

    return {
        "ok": ok,
        "path": str(bundle_path),
        "size_mb": size_mb,
        "pruned_old": pruned,
        "seconds": round(time.perf_counter() - t0, 2),
        "error": "" if ok else (proc.stderr.strip() or proc.stdout.strip()),
    }


def _run_robocopy(cmd: list[str]) -> tuple[bool, int, str]:
    proc = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace")
    # Robocopy exit codes 0..7 indicate success/partial copy without failure; >=8 indicates error.
    ok = proc.returncode < 8
    tail = "\n".join((proc.stdout + "\n" + proc.stderr).strip().splitlines()[-10:])
    return ok, proc.returncode, tail


def sync_mirror(project_root: Path, mirror_dir: Path, dry_run: bool = False) -> dict[str, Any]:
    """Mirror live workspace (excluding .git and regenerable UE/Python caches) to Google Drive."""
    t0 = time.perf_counter()
    if not dry_run:
        mirror_dir.mkdir(parents=True, exist_ok=True)
    cmd = [
        "robocopy",
        str(project_root),
        str(mirror_dir),
        "/MIR",
        "/FFT",
        "/R:1",
        "/W:1",
        "/MT:8",
        "/NFL",
        "/NDL",
        "/NP",
        "/XD",
        *EXCLUDE_DIRS,
        "/XF",
        *EXCLUDE_FILES,
    ]
    if dry_run:
        cmd.append("/L")
    ok, rc, tail = _run_robocopy(cmd)
    return {
        "ok": ok,
        "dry_run": dry_run,
        "dest": str(mirror_dir),
        "robocopy_rc": rc,
        "seconds": round(time.perf_counter() - t0, 2),
        "summary_tail": tail,
    }


def sync_lfs_archive(project_root: Path, lfs_archive_dir: Path, dry_run: bool = False) -> dict[str, Any]:
    """Preserve any local .git/lfs/objects additively (never deletes archived blobs)."""
    t0 = time.perf_counter()
    src = project_root / ".git" / "lfs" / "objects"
    if not src.is_dir():
        return {"ok": True, "skipped": True, "reason": "No local .git/lfs/objects directory"}
    if not dry_run:
        lfs_archive_dir.mkdir(parents=True, exist_ok=True)
    cmd = [
        "robocopy",
        str(src),
        str(lfs_archive_dir),
        "/E",
        "/XO",
        "/FFT",
        "/R:1",
        "/W:1",
        "/MT:4",
        "/NFL",
        "/NDL",
        "/NP",
    ]
    if dry_run:
        cmd.append("/L")
    ok, rc, tail = _run_robocopy(cmd)
    return {
        "ok": ok,
        "dry_run": dry_run,
        "dest": str(lfs_archive_dir),
        "robocopy_rc": rc,
        "seconds": round(time.perf_counter() - t0, 2),
        "summary_tail": tail,
    }


def run_backup(args: argparse.Namespace) -> dict[str, Any]:
    """Execute configured Google Drive backup steps and write backup manifest."""
    t_total = time.perf_counter()
    project_root = _find_project_root()
    backup_root = resolve_backup_root(args.dest)
    stamp = dt.datetime.now().strftime("%Y%m%d_%H%M%S")
    git_meta = _git_info(project_root)

    steps: dict[str, Any] = {}
    if not args.skip_bundle:
        steps["git_bundle"] = create_git_bundle(
            project_root, backup_root / "bundles", stamp, keep_bundles=args.keep_bundles, dry_run=args.dry_run
        )
    if not args.skip_mirror:
        steps["workspace_mirror"] = sync_mirror(project_root, backup_root / "mirror", dry_run=args.dry_run)
    if args.include_lfs_archive:
        steps["lfs_archive"] = sync_lfs_archive(project_root, backup_root / "lfs_archive", dry_run=args.dry_run)

    all_ok = all(s.get("ok", False) for s in steps.values()) if steps else True
    report = {
        "ok": all_ok,
        "stage": "gdrive_backup",
        "timestamp": stamp,
        "dry_run": bool(args.dry_run),
        "project_root": str(project_root),
        "backup_root": str(backup_root),
        "git": git_meta,
        "total_seconds": round(time.perf_counter() - t_total, 2),
        "steps": steps,
    }
    if not args.dry_run and all_ok:
        backup_root.mkdir(parents=True, exist_ok=True)
        (backup_root / "last_backup.json").write_text(json.dumps(report, indent=2, ensure_ascii=False), encoding="utf-8")
    return report


def _parse_args() -> argparse.Namespace:
    p = argparse.ArgumentParser(description="Safe Google Drive backup for MutableSample (git bundle + cache-free mirror)")
    p.add_argument("--dest", default="", help="Override destination folder (default: auto-detect Google Drive)")
    p.add_argument("--dry-run", action="store_true", help="Preview operations without writing files")
    p.add_argument("--skip-bundle", action="store_true", help="Skip git bundle creation")
    p.add_argument("--skip-mirror", action="store_true", help="Skip workspace mirror robocopy")
    p.add_argument("--include-lfs-archive", action="store_true", help="Also copy local .git/lfs/objects additively")
    p.add_argument("--keep-bundles", type=int, default=10, help="Number of recent git bundles to retain (0 = keep all)")
    return p.parse_args()


def main() -> None:
    args = _parse_args()
    report = run_backup(args)
    print(f"=== MutableSample Google Drive Backup ({'DRY-RUN' if args.dry_run else 'LIVE'}) ===")
    print(f"  Destination : {report['backup_root']}")
    print(f"  Git HEAD    : {report['git']['branch']} @ {report['git']['head_sha']} (commits={report['git']['commit_count']}, dirty={report['git']['dirty_count']})")
    for name, data in report["steps"].items():
        tag = "PASS" if data.get("ok") else "FAIL"
        extra = f"{data.get('size_mb', '')} MB" if "size_mb" in data else f"rc={data.get('robocopy_rc', '-')}"
        print(f"  [{tag}] {name:18s} ({data.get('seconds', 0):6.2f}s)  {extra}")
    print(f"OVERALL: {'PASS' if report['ok'] else 'FAIL'} ({report['total_seconds']}s)")
    print("PIPELINE_RESULT:" + json.dumps(report, ensure_ascii=False))
    raise SystemExit(0 if report["ok"] else 1)


if __name__ == "__main__":
    main()
