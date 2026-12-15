/* REST & WebSocket client for Murim Pipeline Hub.
   Exports: global.PipelineApi */

(function (global) {
  "use strict";

  async function reqJson(url, opts) {
    const res = await fetch(url, opts);
    const data = await res.json().catch(() => ({}));
    if (!res.ok) {
      throw new Error(data.detail || `HTTP ${res.status}`);
    }
    return data;
  }

  function fileUrl(relPath, cacheBust) {
    const base = `/api/file?path=${encodeURIComponent(relPath)}`;
    return cacheBust ? `${base}&v=${cacheBust}` : base;
  }

  function connectWs(onMessage, onStateChange) {
    const proto = location.protocol === "https:" ? "wss:" : "ws:";
    const url = `${proto}//${location.host}/ws`;
    let ws = null;
    let closed = false;

    function open() {
      if (closed) return;
      ws = new WebSocket(url);
      ws.onopen = () => onStateChange(true);
      ws.onmessage = (ev) => {
        try { onMessage(JSON.parse(ev.data)); } catch (_) {}
      };
      ws.onclose = () => {
        onStateChange(false);
        if (!closed) setTimeout(open, 2000);
      };
      ws.onerror = () => { try { ws.close(); } catch (_) {} };
    }

    open();
    return () => { closed = true; if (ws) ws.close(); };
  }

  global.PipelineApi = {
    getConfig: () => reqJson("/api/config"),
    listAssets: (params) => {
      const q = new URLSearchParams(params || {}).toString();
      return reqJson(`/api/assets${q ? "?" + q : ""}`);
    },
    getAsset: (id) => reqJson(`/api/assets/${encodeURIComponent(id)}`),
    createAsset: (body) => reqJson("/api/assets", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify(body),
    }),
    uploadConcept: (assetId, file) => {
      const fd = new FormData();
      fd.append("file", file);
      return reqJson(`/api/assets/${encodeURIComponent(assetId)}/concepts`, { method: "POST", body: fd });
    },
    openBlender: (relPath) => reqJson("/api/actions/open-blender", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ rel_path: relPath }),
    }),
    revealPath: (relPath) => reqJson("/api/actions/reveal", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ rel_path: relPath }),
    }),
    listJobs: () => reqJson("/api/jobs"),
    runJob: (assetId, actionId, params) => reqJson("/api/jobs", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ asset_id: assetId, action_id: actionId, params: params || {} }),
    }),
    fileUrl,
    connectWs,
  };
})(window);
