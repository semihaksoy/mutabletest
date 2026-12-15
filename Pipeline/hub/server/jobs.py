"""Async job runner for Blender headless & UE 5.9 MCP workers with live log streaming.
Exports: JobManager.
"""
from __future__ import annotations

import asyncio
import json
import time
import uuid
from typing import Any

from .config import PipelinePaths
from .job_builders import build_job_command
from .models import JobRecord
from .watcher import EventBroadcaster


class JobManager:
    """Runs safe whitelisted pipeline commands with WebSocket log streaming."""

    def __init__(self, paths: PipelinePaths, broadcaster: EventBroadcaster) -> None:
        self._paths = paths
        self._broadcaster = broadcaster
        self._jobs: list[JobRecord] = []
        self._max_history = 40

    def list_jobs(self) -> list[JobRecord]:
        return list(reversed(self._jobs))

    def get_job(self, job_id: str) -> JobRecord | None:
        return next((j for j in self._jobs if j.id == job_id), None)

    def _build_command(self, action_id: str, asset_id: str, params: dict[str, Any]) -> tuple[str, list[str]]:
        return build_job_command(self._paths, action_id, asset_id, params)

    async def start_job(self, action_id: str, asset_id: str, params: dict[str, Any]) -> JobRecord:
        label, cmd = self._build_command(action_id, asset_id, params)
        job = JobRecord(
            id=uuid.uuid4().hex[:10],
            action_id=action_id,
            asset_id=asset_id,
            label=label,
            status="running",
            started_at=time.time(),
            logs=[f"$ {' '.join(cmd)}"],
        )
        self._jobs.append(job)
        if len(self._jobs) > self._max_history:
            self._jobs = self._jobs[-self._max_history :]

        await self._broadcaster.broadcast({"type": "job_started", "job": job.model_dump()})
        asyncio.create_task(self._execute(job, cmd))
        return job

    async def _execute(self, job: JobRecord, cmd: list[str]) -> None:
        try:
            proc = await asyncio.create_subprocess_exec(
                *cmd,
                stdout=asyncio.subprocess.PIPE,
                stderr=asyncio.subprocess.STDOUT,
                cwd=str(self._paths.project_root),
            )
            assert proc.stdout is not None
            while True:
                raw_line = await proc.stdout.readline()
                if not raw_line:
                    break
                line = raw_line.decode("utf-8", errors="replace").rstrip("\r\n")
                if not line:
                    continue
                job.logs.append(line)
                if len(job.logs) > 400:
                    job.logs = job.logs[-400:]
                if line.startswith("PIPELINE_RESULT:"):
                    try:
                        job.result = json.loads(line[len("PIPELINE_RESULT:") :].strip())
                    except Exception:
                        pass
                await self._broadcaster.broadcast({"type": "job_log", "job_id": job.id, "line": line})

            rc = await proc.wait()
            job.exit_code = rc
            job.status = "succeeded" if rc == 0 else "failed"
        except Exception as exc:
            job.logs.append(f"[ERROR] {exc}")
            job.exit_code = -1
            job.status = "failed"
        finally:
            job.finished_at = time.time()
            await self._broadcaster.broadcast({"type": "job_finished", "job": job.model_dump()})
