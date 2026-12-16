/* ============================================================================
   MurimSim — Right Studio Panel App Controller (State, Tabs, Telemetry Boot)
   ============================================================================ */

(function (global) {
  "use strict";

  const Core = global.MurimCore;
  const StudioTabs = global.MurimStudioTabs;

  let studio = null;
  let fullState = null;
  let activeTab = "anim";
  let isScrubbing = false;
  let lastAudit = null;
  let camPose = { yaw: 0, pitch: 0, panX: 0, panY: 0 };
  let viewCubeRedrawFn = null;

  Core.bindDropdownDismiss("studioBody");

  function updateHeaderStatus(s) {
    const dot = document.getElementById("statusDot");
    const txt = document.getElementById("statusText");
    dot.className = "status-dot" + (s.animPlaying ? " playing" : (s.animPaused ? " paused" : ""));
    const mode = s.animIndex === 0 ? "Ready" : (s.animPlaying ? "Playing" : (s.animPaused ? "Paused" : "Stopped"));
    txt.textContent = `${s.animName || "A-Pose"} · ${mode}`;
  }

  const ctx = {
    getStudio: () => studio,
    setStudio: (s) => { studio = s; },
    getFullState: () => fullState,
    setFullState: (f) => { fullState = f; },
    getLastAudit: () => lastAudit,
    setLastAudit: (a) => { lastAudit = a; },
    getCamPose: () => camPose,
    setCamPose: (p) => { camPose = p; },
    setScrubbing: (v) => { isScrubbing = v; },
    setViewCubeRedraw: (fn) => { viewCubeRedrawFn = fn; },
    redrawViewCube: () => { if (viewCubeRedrawFn) viewCubeRedrawFn(); },
    updateHeaderStatus,
    renderBody
  };

  function renderBody() {
    Core.closeDropdown();
    const body = document.getElementById("studioBody");
    body.innerHTML = "";
    if (!studio) return;
    if (activeTab === "anim") StudioTabs.renderAnimTab(body, ctx);
    else if (activeTab === "physics") StudioTabs.renderPhysicsTab(body, ctx);
    else StudioTabs.renderQaDevTab(body, ctx);
  }

  document.querySelectorAll("#studioNav .nav-tab").forEach((btn) => {
    btn.onclick = async () => {
      activeTab = btn.dataset.tab;
      document.querySelectorAll("#studioNav .nav-tab").forEach((x) => x.classList.toggle("active", x === btn));
      if (activeTab === "qa" && !fullState) fullState = await Core.callBridge("getfullstatejson");
      renderBody();
    };
  });

  function setCollapsed(isCol, notifyCpp) {
    if (isCol) Core.closeDropdown();
    document.body.classList.toggle("is-collapsed", isCol);
    if (notifyCpp) Core.callBridge("setrightpanelcollapsed", isCol);
  }

  document.getElementById("btnCollapseRight").onclick = () => setCollapsed(true, true);
  document.getElementById("collapsedDock").onclick    = () => setCollapsed(false, true);
  document.getElementById("btnReload").onclick        = () => Core.callBridge("reloadwebui");

  global.onMurimCollapseSync = (_, rightCol) => setCollapsed(!!rightCol, false);
  global.onMurimLodMeshUpdated = async () => {
    if (!studio || activeTab !== "anim") return;
    const s = await Core.callBridge("getstudiostatusjson");
    if (s) { studio = s; renderBody(); }
  };
  global.onMurimLodTelemetry = (lod, tris, dcs, distM, hasTeeth) => {
    if (studio) {
      studio.activeLod = Number(lod) || 0;
      studio.activeTris = Number(tris) || 0;
      studio.activeDrawCalls = Number(dcs) || 0;
      studio.camDistM = Number(distM) || 0;
      studio.hasTeethSection = !!hasTeeth;
    }
    if (global.MurimStudioLod && global.MurimStudioLod.updateBadge) {
      global.MurimStudioLod.updateBadge(Number(lod) || 0, Number(tris) || 0, Number(dcs) || 0, Number(distM) || 0);
    }
  };
  global.onMurimCameraPose = (yaw, pitch, panX, panY) => {
    camPose = { yaw: Number(yaw) || 0, pitch: Number(pitch) || 0, panX: Number(panX) || 0, panY: Number(panY) || 0 };
    if (viewCubeRedrawFn) viewCubeRedrawFn();
  };

  setInterval(async () => {
    if (!studio || !studio.animPlaying || isScrubbing || activeTab !== "anim") return;
    const s = await Core.callBridge("getstudiostatusjson");
    if (s) {
      const playChanged = (!!s.animPlaying !== !!studio.animPlaying) || (s.animIndex !== studio.animIndex);
      studio = s;
      updateHeaderStatus(s);
      const pb = document.getElementById("btnPlayPause");
      if (pb) {
        pb.className = "m-btn " + (s.animPlaying ? "active" : "jade");
        pb.textContent = s.animPlaying ? "❚❚ Pause" : "▶ Play";
      }
      const ro = document.getElementById("timeReadout");
      const tl = document.getElementById("timelineSlider");
      const dur = s.animDuration || 0;
      const cur = s.animTime || 0;
      if (ro) ro.textContent = `${cur.toFixed(2)}s / ${dur.toFixed(2)}s`;
      if (tl) { tl.value = dur > 0.001 ? String(Math.min(1, cur / dur)) : "0"; Core.updateSliderTrackBg(tl); }
      if (playChanged) renderBody();
    }
  }, 250);

  async function boot() {
    for (let i = 0; i < 30; i++) {
      const s = await Core.callBridge("getstudiostatusjson");
      if (s && s.animations) {
        studio = s;
        camPose = { yaw: Number(s.camYaw) || 0, pitch: Number(s.camPitch) || 0, panX: Number(s.camPanX) || 0, panY: Number(s.camPanY) || 0 };
        updateHeaderStatus(s);
        renderBody();
        return;
      }
      await new Promise((r) => setTimeout(r, 200));
    }
  }

  boot();
})(window);
