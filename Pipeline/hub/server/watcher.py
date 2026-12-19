"""Live filesystem watcher (watchdog) and WebSocket broadcast hub.
Exports: EventBroadcaster, LiveWorkspaceWatcher.
"""
from __future__ import annotations

import asyncio
import threading
import time
from pathlib import Path
from typing import Any

from fastapi import WebSocket
from watchdog.events import FileSystemEvent, FileSystemEventHandler
from watchdog.observers import Observer

from .config import PipelinePaths


class EventBroadcaster:
    """Manages connected WebSocket clients and broadcasts JSON events safely."""

    def __init__(self) -> None:
        self._clients: set[WebSocket] = set()
        self._lock = asyncio.Lock()

    async def connect(self, ws: WebSocket) -> None:
        await ws.accept()
        async with self._lock:
            self._clients.add(ws)

    async def disconnect(self, ws: WebSocket) -> None:
        async with self._lock:
            self._clients.discard(ws)

    async def broadcast(self, payload: dict[str, Any]) -> None:
        async with self._lock:
            targets = list(self._clients)
        stale: list[WebSocket] = []
        for ws in targets:
            try:
                await ws.send_json(payload)
            except Exception:
                stale.append(ws)
        if stale:
            async with self._lock:
                for ws in stale:
                    self._clients.discard(ws)


class _DebouncedHandler(FileSystemEventHandler):
    def __init__(self, paths: PipelinePaths, on_change) -> None:
        self._paths = paths
        self._on_change = on_change
        self._last_sent = 0.0
        self._lock = threading.Lock()

    def on_any_event(self, event: FileSystemEvent) -> None:
        if event.is_directory:
            return
        src = str(getattr(event, "src_path", ""))
        if any(tok in src for tok in ("__pycache__", ".tmp", ".blend1", ".log")):
            return
        now = time.monotonic()
        with self._lock:
            if now - self._last_sent < 0.30:
                return
            self._last_sent = now
        try:
            rel = self._paths.to_rel(Path(src))
        except Exception:
            rel = src
        self._on_change({"type": "fs_changed", "event": event.event_type, "path": rel, "ts": time.time()})


class LiveWorkspaceWatcher:
    """Watches RawAssets, Pipeline/manifests, and UE5 Outfits for instant UI refresh."""

    def __init__(self, paths: PipelinePaths, broadcaster: EventBroadcaster) -> None:
        self._paths = paths
        self._broadcaster = broadcaster
        self._observer: Observer | None = None
        self._loop: asyncio.AbstractEventLoop | None = None

    def start(self, loop: asyncio.AbstractEventLoop) -> None:
        self._loop = loop
        obs = Observer()
        handler = _DebouncedHandler(self._paths, self._schedule_broadcast)
        for folder in (
            self._paths.raw_assets_root,
            self._paths.manifests_root,
            self._paths.content_root / "Outfits",
            self._paths.content_root / "Mutable",
            self._paths.content_root / "Characters" / "Grooms",
            self._paths.content_root / "Animations",
        ):
            if folder.is_dir():
                obs.schedule(handler, str(folder), recursive=True)
        obs.daemon = True
        obs.start()
        self._observer = obs

    def _schedule_broadcast(self, payload: dict[str, Any]) -> None:
        if self._loop and self._loop.is_running():
            asyncio.run_coroutine_threadsafe(self._broadcaster.broadcast(payload), self._loop)

    def stop(self) -> None:
        if self._observer is not None:
            self._observer.stop()
            self._observer.join(timeout=2.0)
            self._observer = None
