"""Thin FastAPI REST and WebSocket route definitions for Murim Pipeline Hub.
Exports: create_router.
"""
from __future__ import annotations

import mimetypes
from fastapi import APIRouter, File, HTTPException, Query, UploadFile, WebSocket, WebSocketDisconnect
from fastapi.responses import FileResponse

from .actions import create_asset_scaffold, open_in_blender, reveal_in_explorer, save_concept_upload
from .config import PipelinePaths
from .jobs import JobManager
from .models import CreateAssetRequest, PathActionRequest, RunJobRequest
from .scanner import scan_all_assets, scan_asset_detail
from .watcher import EventBroadcaster


def create_router(paths: PipelinePaths, broadcaster: EventBroadcaster, jobs: JobManager) -> APIRouter:
    router = APIRouter()

    @router.get("/api/config")
    def get_config():
        return {
            "project_name": paths.raw_config.get("project_name", "MutableSample"),
            "project_root": str(paths.project_root),
            "raw_assets_root": str(paths.raw_assets_root),
            "content_root": str(paths.content_root),
            "blender_available": paths.blender_exe.is_file(),
            "ue_editor_available": paths.ue_editor_exe.is_file(),
            "ue_mcp_url": paths.ue_mcp_url,
            "hub_port": paths.hub_port,
        }

    @router.get("/api/assets")
    def list_assets(kind: str | None = None, state: str | None = None, q: str | None = None):
        items = scan_all_assets(paths)
        if kind and kind != "all":
            items = [a for a in items if a.kind == kind]
        if state and state != "all":
            items = [a for a in items if a.overall_state == state]
        if q:
            low = q.strip().lower()
            items = [
                a for a in items
                if low in a.name.lower() or low in a.category.lower() or any(low in t.lower() for t in a.tags)
            ]
        return {"items": [a.model_dump() for a in items], "total": len(items)}

    @router.get("/api/assets/{asset_id}")
    def get_asset(asset_id: str):
        detail = scan_asset_detail(paths, asset_id)
        if detail is None:
            raise HTTPException(status_code=404, detail=f"Asset not found: {asset_id}")
        return detail.model_dump()

    @router.post("/api/assets")
    async def create_asset(req: CreateAssetRequest):
        try:
            res = create_asset_scaffold(paths, req)
            await broadcaster.broadcast({"type": "asset_created", "asset_id": res["id"]})
            return res
        except ValueError as exc:
            raise HTTPException(status_code=400, detail=str(exc)) from exc

    @router.post("/api/assets/{asset_id}/concepts")
    async def upload_concept(asset_id: str, file: UploadFile = File(...)):
        try:
            data = await file.read()
            res = save_concept_upload(paths, asset_id, file.filename or "concept.png", data)
            await broadcaster.broadcast({"type": "fs_changed", "path": res["rel_path"]})
            return res
        except ValueError as exc:
            raise HTTPException(status_code=400, detail=str(exc)) from exc

    @router.get("/api/file")
    def serve_local_file(path: str = Query(..., description="Project-relative path")):
        try:
            target = paths.resolve_safe(path)
        except ValueError as exc:
            raise HTTPException(status_code=403, detail=str(exc)) from exc
        if not target.is_file():
            raise HTTPException(status_code=404, detail="File not found")
        mime, _ = mimetypes.guess_type(str(target))
        return FileResponse(target, media_type=mime or "application/octet-stream")

    @router.post("/api/actions/open-blender")
    def act_open_blender(req: PathActionRequest):
        try:
            return open_in_blender(paths, req.rel_path)
        except (ValueError, FileNotFoundError) as exc:
            raise HTTPException(status_code=400, detail=str(exc)) from exc

    @router.post("/api/actions/reveal")
    def act_reveal(req: PathActionRequest):
        try:
            return reveal_in_explorer(paths, req.rel_path)
        except (ValueError, FileNotFoundError) as exc:
            raise HTTPException(status_code=400, detail=str(exc)) from exc

    @router.get("/api/jobs")
    def list_jobs():
        return {"items": [j.model_dump() for j in jobs.list_jobs()]}

    @router.get("/api/jobs/{job_id}")
    def get_job(job_id: str):
        job = jobs.get_job(job_id)
        if job is None:
            raise HTTPException(status_code=404, detail="Job not found")
        return job.model_dump()

    @router.post("/api/jobs")
    async def run_job(req: RunJobRequest):
        try:
            job = await jobs.start_job(req.action_id, req.asset_id, req.params)
            return job.model_dump()
        except ValueError as exc:
            raise HTTPException(status_code=400, detail=str(exc)) from exc

    @router.websocket("/ws")
    async def ws_endpoint(ws: WebSocket):
        await broadcaster.connect(ws)
        try:
            while True:
                await ws.receive_text()
        except WebSocketDisconnect:
            await broadcaster.disconnect(ws)
        except Exception:
            await broadcaster.disconnect(ws)

    return router
