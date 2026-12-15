/* ============================================================================
   MurimSim — Right Studio Panel App (Animation, Physics, 3D Audit Tools)
   ============================================================================ */

(function (global) {
  "use strict";

  const Core = global.MurimCore;
  const UI = global.MurimControls;
  const ViewCube = global.MurimViewCube;

  const SPEEDS = [0.5, 1.0, 1.5];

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

  function createAnimDropdown() {
    const anims = (studio && studio.animations) || [];
    const curIdx = typeof studio.animIndex === "number" ? studio.animIndex : 0;
    const curAnim = anims.find((a) => a.index === curIdx) || anims[0] || { index: 0, name: "A-Pose", category: "Base" };

    const item = document.createElement("div");
    item.className = "cycler-item";
    item.innerHTML = `<div class="cycler-meta"><span class="cycler-name">Animation Clip</span><span class="cycler-idx">${curIdx + 1} / ${anims.length}</span></div>`;

    const bar = document.createElement("div");
    bar.className = "cycler-bar";

    const prev = document.createElement("button");
    prev.type = "button"; prev.className = "cycle-btn"; prev.innerHTML = "&#8249;";
    const valEl = document.createElement("div");
    valEl.className = "cycle-val";
    valEl.innerHTML = `<span class="cycle-val-text">${curAnim.name}</span><span class="cycle-chevron">&#9662;</span>`;
    const next = document.createElement("button");
    next.type = "button"; next.className = "cycle-btn"; next.innerHTML = "&#8250;";

    const ddPanel = document.createElement("div");
    ddPanel.className = "cycle-dropdown";
    const searchInput = document.createElement("input");
    searchInput.type = "text"; searchInput.className = "cycle-dd-search";
    searchInput.placeholder = `Search animation (${anims.length})...`;
    ddPanel.appendChild(searchInput);
    const ddList = document.createElement("div");
    ddList.className = "cycle-dd-list";
    ddPanel.appendChild(ddList);

    const selectAnim = async (idx) => {
      const s = await Core.callBridge("selectanimation", idx, idx > 0);
      if (s) { studio = s; updateHeaderStatus(s); renderBody(); }
    };

    const renderList = (qText) => {
      const q = (qText || "").trim().toLowerCase();
      ddList.innerHTML = "";
      let shown = 0, selBtn = null;
      anims.forEach((a, i) => {
        if (q && a.name.toLowerCase().indexOf(q) === -1 && (a.category || "").toLowerCase().indexOf(q) === -1) return;
        shown++;
        const btn = document.createElement("button");
        btn.type = "button";
        const isSel = a.index === curIdx;
        btn.className = "cycle-dd-opt" + (isSel ? " is-selected" : "");
        btn.innerHTML = `<span class="cycle-dd-num">${i + 1}.</span><span class="cycle-dd-label">${a.name}</span><span class="cat-tag">${a.category || "Clip"}</span>`;
        btn.onclick = async (ev) => {
          ev.stopPropagation();
          Core.closeDropdown();
          await selectAnim(a.index);
        };
        ddList.appendChild(btn);
        if (isSel) selBtn = btn;
      });
      if (shown === 0) ddList.innerHTML = `<div class="cycle-dd-empty">No matching clips</div>`;
      else if (selBtn && !q) requestAnimationFrame(() => { try { selBtn.scrollIntoView({ block: "nearest" }); } catch (_) {} });
    };

    searchInput.oninput = () => renderList(searchInput.value);
    searchInput.onclick = (ev) => ev.stopPropagation();
    prev.onclick = async (ev) => { ev.stopPropagation(); if (anims.length) await selectAnim((curIdx - 1 + anims.length) % anims.length); };
    next.onclick = async (ev) => { ev.stopPropagation(); if (anims.length) await selectAnim((curIdx + 1) % anims.length); };
    valEl.onclick = (ev) => {
      ev.stopPropagation();
      const willOpen = !item.classList.contains("is-open");
      Core.closeDropdown();
      if (willOpen) {
        searchInput.value = "";
        renderList("");
        Core.openDropdown(item, ddPanel, bar);
      }
    };

    bar.appendChild(prev); bar.appendChild(valEl); bar.appendChild(next);
    item.appendChild(bar);
    return item;
  }

  function renderAnimTab(container) {
    const clipSec = document.createElement("div");
    clipSec.className = "section";
    clipSec.innerHTML = `<div class="section-head"><span class="section-label">Animation</span></div>`;
    clipSec.appendChild(createAnimDropdown());
    container.appendChild(clipSec);

    const playSec = document.createElement("div");
    playSec.className = "section";
    playSec.innerHTML = `<div class="section-head"><span class="section-label">Playback</span></div>`;

    const trans = document.createElement("div");
    trans.className = "btn-grid cols-2";

    const playPauseBtn = document.createElement("button");
    playPauseBtn.type = "button";
    playPauseBtn.id = "btnPlayPause";
    playPauseBtn.className = "m-btn " + (studio.animPlaying ? "active" : "jade");
    playPauseBtn.textContent = studio.animPlaying ? "❚❚ Pause" : "▶ Play";
    playPauseBtn.onclick = async () => {
      if (playPauseBtn.disabled) return;
      playPauseBtn.disabled = true;
      try {
        const s = await Core.callBridge(studio.animPlaying ? "pauseanimation" : "playanimation");
        if (s) { studio = s; updateHeaderStatus(s); renderBody(); }
      } finally {
        playPauseBtn.disabled = false;
      }
    };

    const aposeBtn = document.createElement("button");
    aposeBtn.type = "button";
    aposeBtn.className = "m-btn";
    aposeBtn.textContent = "■ A-Pose";
    aposeBtn.onclick = async () => {
      if (aposeBtn.disabled) return;
      aposeBtn.disabled = true;
      try {
        const s = await Core.callBridge("resettoapose");
        if (s) { studio = s; updateHeaderStatus(s); renderBody(); }
      } finally {
        aposeBtn.disabled = false;
      }
    };

    trans.appendChild(playPauseBtn);
    trans.appendChild(aposeBtn);
    playSec.appendChild(trans);

    const dur = studio.animDuration || 0;
    const cur = studio.animTime || 0;
    const tlBox = document.createElement("div");
    tlBox.className = "timeline-row";
    tlBox.innerHTML = `
      <div class="timeline-meta">
        <span style="color:var(--text-secondary)">Timeline</span>
        <span class="slider-val" id="timeReadout">${cur.toFixed(2)}s / ${dur.toFixed(2)}s</span>
      </div>`;
    const tl = document.createElement("input");
    tl.type = "range"; tl.id = "timelineSlider"; tl.className = "murim-range";
    tl.min = "0"; tl.max = "1"; tl.step = "0.005";
    tl.value = dur > 0.001 ? String(Math.min(1, cur / dur)) : "0";
    Core.updateSliderTrackBg(tl);

    let scrubTimer = null;
    tl.onpointerdown = () => { isScrubbing = true; };
    tl.onpointerup   = () => { isScrubbing = false; };
    tl.oninput = () => {
      Core.updateSliderTrackBg(tl);
      const norm = parseFloat(tl.value);
      if (scrubTimer) clearTimeout(scrubTimer);
      scrubTimer = setTimeout(async () => {
        const s = await Core.callBridge("scrubanimation", norm);
        if (s) {
          studio = s;
          updateHeaderStatus(s);
          const ro = document.getElementById("timeReadout");
          if (ro) ro.textContent = `${(s.animTime || 0).toFixed(2)}s / ${(s.animDuration || 0).toFixed(2)}s`;
        }
      }, 25);
    };
    tlBox.appendChild(tl);

    const spdRow = document.createElement("div");
    spdRow.className = "speed-row";
    spdRow.innerHTML = `<span style="font-size:11px;color:var(--text-muted)">Speed</span>`;
    const spdBtns = document.createElement("div");
    spdBtns.className = "speed-btns";
    SPEEDS.forEach((sp) => {
      const b = document.createElement("button");
      b.type = "button";
      b.className = "mini-pill" + (Math.abs((studio.animSpeed || 1) - sp) < 0.05 ? " active" : "");
      b.textContent = `${sp}×`;
      b.onclick = async () => {
        const s = await Core.callBridge("setanimspeed", sp);
        if (s) { studio = s; renderBody(); }
      };
      spdBtns.appendChild(b);
    });
    spdRow.appendChild(spdBtns);
    tlBox.appendChild(spdRow);
    playSec.appendChild(tlBox);
    container.appendChild(playSec);

    // 3D Camera ViewCube Section
    const camSec = document.createElement("div");
    camSec.className = "section";
    camSec.innerHTML = `<div class="section-head"><span class="section-label">Camera View</span><button class="mini-pill" id="btnResetCam" type="button">Reset</button></div>`;
    camSec.querySelector("#btnResetCam").onclick = async () => {
      const s = await Core.callBridge("setcamerapreset", "reset");
      if (s) {
        studio = s;
        camPose = { yaw: 0, pitch: 0, panX: 0, panY: 0 };
        if (viewCubeRedrawFn) viewCubeRedrawFn();
      }
    };

    const vc = ViewCube.create(() => camPose, (p) => { camPose = p; }, (s) => { studio = s; });
    viewCubeRedrawFn = vc.redraw;
    camSec.appendChild(vc.element);

    const zoomRow = document.createElement("div");
    zoomRow.className = "btn-grid cols-2";
    zoomRow.style.marginTop = "6px";
    [
      { id: "body", label: "Full Body" },
      { id: "head", label: "Face Close-Up" }
    ].forEach((c) => {
      const b = document.createElement("button");
      b.type = "button";
      b.className = "m-btn" + (studio.camPreset === c.id ? " active" : "");
      b.textContent = c.label;
      b.onclick = async () => {
        const s = await Core.callBridge("setcamerapreset", c.id);
        if (s) { studio = s; renderBody(); }
      };
      zoomRow.appendChild(b);
    });
    camSec.appendChild(zoomRow);
    container.appendChild(camSec);
  }

  function renderPhysicsTab(container) {
    const physSec = document.createElement("div");
    physSec.className = "section";
    physSec.innerHTML = `<div class="section-head"><span class="section-label">Cloth &amp; Hair Physics</span></div>`;

    physSec.appendChild(UI.createToggleRow(
      "Cloth Simulation", "Real-time Chaos Cloth solver", !!studio.clothEnabled,
      async () => { const s = await Core.callBridge("setclothenabled", !studio.clothEnabled); if (s) { studio = s; renderBody(); } }
    ));
    physSec.appendChild(UI.createToggleRow(
      "Capsule Collision", "Leg & torso collision capsules", !!studio.capPhysicsEnabled,
      async () => { const s = await Core.callBridge("setcapphysicsenabled", !studio.capPhysicsEnabled); if (s) { studio = s; renderBody(); } }
    ));
    physSec.appendChild(UI.createToggleRow(
      "Backstop Constraint", "Prevents inward cloth collapse", !!studio.backstopEnabled,
      async () => { const s = await Core.callBridge("setbackstopenabled", !studio.backstopEnabled); if (s) { studio = s; renderBody(); } }
    ));
    physSec.appendChild(UI.createToggleRow(
      "Debug Capsules", "Show 3D collision wireframe", !!studio.drawCapsules,
      async () => { const s = await Core.callBridge("setdrawcapsules", !studio.drawCapsules); if (s) { studio = s; renderBody(); } }
    ));
    container.appendChild(physSec);
  }

  function renderQaDevTab(container) {
    const qaSec = document.createElement("div");
    qaSec.className = "section";
    qaSec.innerHTML = `<div class="section-head"><span class="section-label">3D Audit</span></div>`;

    const btns = document.createElement("div");
    btns.className = "btn-grid cols-2";
    const runBtn = document.createElement("button");
    runBtn.type = "button"; runBtn.className = "m-btn jade"; runBtn.textContent = "Run 3D Scan";
    const clrBtn = document.createElement("button");
    clrBtn.type = "button"; clrBtn.className = "m-btn"; clrBtn.textContent = "Clear";
    btns.appendChild(runBtn); btns.appendChild(clrBtn);
    qaSec.appendChild(btns);

    const badges = document.createElement("div");
    badges.className = "audit-badges";
    const list = document.createElement("div");
    list.className = "audit-list";

    function paintAudit(r) {
      if (!r) {
        badges.innerHTML = `<span class="pill-badge">Not scanned</span>`;
        list.innerHTML = "";
        return;
      }
      badges.innerHTML = `
        <span class="pill-badge ${r.penetrationPassed ? "pass" : "fail"}">Clipping: ${r.penetrationPassed ? "PASS" : "FAIL"}</span>
        <span class="pill-badge ${r.capsulePassed ? "pass" : "fail"}">Capsules: ${r.capsulePassed ? "PASS" : "FAIL"}</span>
        <span class="pill-badge ${r.topoPassed ? "pass" : "fail"}">Stretch: ${r.topoPassed ? "PASS" : "FAIL"}</span>`;
      const items = [];
      (r.penetrations || []).forEach((p) => items.push(`<div class="audit-item">${p.pair}: ${p.severe}v (${p.maxMm.toFixed(1)}mm @ ${p.bone})</div>`));
      (r.capsules || []).filter((c) => !c.passed).forEach((c) => items.push(`<div class="audit-item">Cap ${c.region}: ${c.pctOut.toFixed(0)}% out (+${c.maxMm.toFixed(1)}mm)</div>`));
      if (r.stretchEdges > 0) items.push(`<div class="audit-item">Stretch: ${r.stretchEdges} edges (${r.maxStretch.toFixed(2)}x)</div>`);
      if (r.staticSpikes > 0) items.push(`<div class="audit-item">Static Spikes: ${r.staticSpikes}</div>`);
      if (!items.length) items.push(`<div class="audit-item ok">All 3D checks passed!</div>`);
      list.innerHTML = items.join("");
    }

    paintAudit(lastAudit);
    runBtn.onclick = async () => {
      badges.innerHTML = `<span class="pill-badge">Scanning...</span>`;
      const r = await Core.callBridge("runquick3daudit", true);
      if (r && r.ok) { lastAudit = r; paintAudit(r); }
    };
    clrBtn.onclick = () => Core.callBridge("clearauditmarkers");
    qaSec.appendChild(badges); qaSec.appendChild(list);
    container.appendChild(qaSec);

    const devSec = document.createElement("div");
    devSec.className = "section";
    devSec.innerHTML = `<div class="section-head"><span class="section-label">Overrides</span></div>`;

    const reshapeP = fullState && fullState.params ? fullState.params["ClothingReshape"] : null;
    if (reshapeP) {
      const isOn = reshapeP.value === "On";
      devSec.appendChild(UI.createToggleRow(
        "Clothing Reshape", "Mutable body-to-garment cage fit", isOn,
        async () => {
          const res = await Core.callBridge("setenumparam", "ClothingReshape", isOn ? "Off" : "On");
          if (res && res.ok) { reshapeP.value = res.option; renderBody(); }
        }
      ));
    }

    const modP = fullState && fullState.params ? fullState.params["UseModestyShorts"] : null;
    if (modP) {
      const isOn = (modP.value || 0) >= 0.5;
      devSec.appendChild(UI.createToggleRow(
        "Modesty Shorts", "Base underwear shader layer", isOn,
        async () => {
          const target = isOn ? 0.0 : 1.0;
          const res = await Core.callBridge("setfloatparam", "UseModestyShorts", target);
          if (res && res.ok) { modP.value = target; renderBody(); }
        }
      ));
    }

    const resetAllBtn = document.createElement("button");
    resetAllBtn.type = "button"; resetAllBtn.className = "m-btn"; resetAllBtn.textContent = "Reset Character";
    resetAllBtn.onclick = async () => {
      const full = await Core.callBridge("resetallparams");
      if (full && full.ready) fullState = full;
      await Core.callBridge("reloadwebui");
    };
    devSec.appendChild(resetAllBtn);
    container.appendChild(devSec);
  }

  function renderBody() {
    Core.closeDropdown();
    const body = document.getElementById("studioBody");
    body.innerHTML = "";
    if (!studio) return;
    if (activeTab === "anim") renderAnimTab(body);
    else if (activeTab === "physics") renderPhysicsTab(body);
    else renderQaDevTab(body);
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
