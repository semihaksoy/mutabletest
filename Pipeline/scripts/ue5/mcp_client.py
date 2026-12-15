"""Lightweight standalone UE 5.9 Streamable-HTTP MCP client.
Exports: UeMcpClient, load_pipeline_config.
"""
from __future__ import annotations

import json
import urllib.error
import urllib.request
from pathlib import Path
from typing import Any


def load_pipeline_config() -> tuple[Path, dict[str, Any]]:
    """Locate MutableSample root and parse Pipeline/pipeline_config.json."""
    here = Path(__file__).resolve()
    for parent in here.parents:
        cfg_path = parent / "Pipeline" / "pipeline_config.json"
        if cfg_path.is_file():
            return parent, json.loads(cfg_path.read_text(encoding="utf-8"))
    raise FileNotFoundError("Pipeline/pipeline_config.json not found in parent tree.")


class UeMcpClient:
    """Minimal zero-dependency JSON-RPC client for UE 5.9 native MCP server."""

    def __init__(self, url: str = "http://127.0.0.1:8000/mcp", timeout: float = 180.0):
        self.url = url
        self.timeout = timeout
        self.session_id: str | None = None
        self._req_id = 0

    def _rpc(self, method: str, params: dict[str, Any] | None = None) -> dict[str, Any]:
        self._req_id += 1
        payload = {"jsonrpc": "2.0", "id": self._req_id, "method": method}
        if params is not None:
            payload["params"] = params
        headers = {
            "Content-Type": "application/json",
            "Accept": "application/json, text/event-stream",
        }
        if self.session_id:
            headers["Mcp-Session-Id"] = self.session_id

        req = urllib.request.Request(
            self.url,
            data=json.dumps(payload).encode("utf-8"),
            headers=headers,
            method="POST",
        )
        with urllib.request.urlopen(req, timeout=self.timeout) as resp:
            sid = resp.headers.get("Mcp-Session-Id")
            if sid:
                self.session_id = sid
            raw = resp.read().decode("utf-8", errors="replace").strip()

        if raw.startswith("event:") or "\ndata:" in raw:
            for line in reversed(raw.splitlines()):
                if line.startswith("data:"):
                    return json.loads(line[5:].strip())
        return json.loads(raw) if raw else {}

    def connect(self) -> None:
        self._rpc(
            "initialize",
            {
                "protocolVersion": "2025-03-26",
                "capabilities": {},
                "clientInfo": {"name": "MurimPipelineHub", "version": "1.0"},
            },
        )
        # Ensure execute_python read_me contract is satisfied once per session
        self.call_tool(
            "editor_toolset.toolsets.python_scripting.PythonScriptingTools",
            "read_me",
            {},
        )

    def call_tool(self, toolset_name: str, tool_name: str, arguments: dict[str, Any]) -> Any:
        res = self._rpc(
            "tools/call",
            {
                "name": "call_tool",
                "arguments": {
                    "toolset_name": toolset_name,
                    "tool_name": tool_name,
                    "arguments": arguments,
                },
            },
        )
        if "error" in res:
            raise RuntimeError(f"MCP error: {res['error']}")
        result = res.get("result", {})
        if result.get("isError"):
            raise RuntimeError(f"MCP tool error: {result}")
        structured = result.get("structuredContent")
        if isinstance(structured, dict) and "returnValue" in structured:
            return structured["returnValue"]
        for item in result.get("content", []):
            if item.get("type") == "text":
                txt = item.get("text", "")
                try:
                    parsed = json.loads(txt)
                    if isinstance(parsed, dict) and "returnValue" in parsed:
                        return parsed["returnValue"]
                except Exception:
                    pass
                return txt
        return ""

    def exec_python(self, script: str) -> str:
        val = self.call_tool(
            "editor_toolset.toolsets.python_scripting.PythonScriptingTools",
            "execute_python",
            {"script": {"content": script, "language": "Python"}},
        )
        return val if isinstance(val, str) else json.dumps(val)
