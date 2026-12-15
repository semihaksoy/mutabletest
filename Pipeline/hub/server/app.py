"""FastAPI application entry point for Murim Character Forge Pipeline Hub.
Exports: create_app, app.
"""
from __future__ import annotations

import asyncio
from contextlib import asynccontextmanager
from pathlib import Path

from fastapi import FastAPI
from fastapi.responses import FileResponse
from fastapi.staticfiles import StaticFiles

from .config import load_paths
from .jobs import JobManager
from .routes import create_router
from .watcher import EventBroadcaster, LiveWorkspaceWatcher


def create_app(project_root: Path | None = None, enable_watcher: bool = True) -> FastAPI:
    paths = load_paths(project_root)
    broadcaster = EventBroadcaster()
    jobs = JobManager(paths, broadcaster)
    watcher = LiveWorkspaceWatcher(paths, broadcaster)

    @asynccontextmanager
    async def lifespan(_app: FastAPI):
        if enable_watcher:
            watcher.start(asyncio.get_running_loop())
        try:
            yield
        finally:
            if enable_watcher:
                watcher.stop()

    application = FastAPI(title="Murim Character Forge Pipeline Hub", version="1.0.0", lifespan=lifespan)
    application.include_router(create_router(paths, broadcaster, jobs))

    if paths.web_root.is_dir():
        application.mount("/static", StaticFiles(directory=str(paths.web_root)), name="static")

        @application.get("/")
        def serve_index():
            return FileResponse(paths.web_root / "index.html")

    return application


app = create_app()
