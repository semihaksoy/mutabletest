/* ============================================================================
   MurimSim — Studio LOD Preview Switcher (Auto / LOD0..LOD3 + Live Tri/DC + Teeth)
   Exports: window.MurimStudioLod = { createSection }
   ============================================================================ */

(function (global) {
  "use strict";

  const Core = global.MurimCore;
  const UI = global.MurimControls;

  const LOD_MODES = [
    { mode: -1, label: "Auto", title: "Automatic distance-based LOD" },
    { mode: 0,  label: "0",    title: "Force LOD 0 (Close-up / Dialogue)" },
    { mode: 1,  label: "1",    title: "Force LOD 1 (Mid gameplay)" },
    { mode: 2,  label: "2",    title: "Force LOD 2 (Town / Group combat)" },
    { mode: 3,  label: "3",    title: "Force LOD 3 (Far crowd)" }
  ];

  function fmtTris(n) {
    if (!n || n <= 0) return "0";
    return n >= 1000 ? (n / 1000).toFixed(1) + "K" : String(n);
  }

  function fmtBadge(lod, tris, dcs, distM) {
    const d = typeof distM === "number" && distM > 0 ? ` · ${distM.toFixed(1)}m` : "";
    return `L${lod} · ${fmtTris(tris)} · ${dcs} DC${d}`;
  }

  function updateBadge(lod, tris, dcs, distM) {
    const el = document.getElementById("lodStatsPill");
    if (el) el.textContent = fmtBadge(lod, tris, dcs, distM);
  }

  function createSection(ctx) {
    const studio = ctx.getStudio() || {};
    const forced = typeof studio.forcedLod === "number" ? studio.forcedLod : -1;
    const activeLod = typeof studio.activeLod === "number" ? studio.activeLod : 0;
    const lodCount = typeof studio.lodCount === "number" ? studio.lodCount : 1;
    const tris = typeof studio.activeTris === "number" ? studio.activeTris : 0;
    const dcs = typeof studio.activeDrawCalls === "number" ? studio.activeDrawCalls : 0;
    const distM = typeof studio.camDistM === "number" ? studio.camDistM : 0;
    const teethOn = studio.teethVisible !== false;

    const sec = document.createElement("div");
    sec.className = "section";
    const badgeTxt = fmtBadge(activeLod, tris, dcs, distM);
    sec.innerHTML =
      `<div class="section-head">` +
      `<span class="section-label">LOD Preview</span>` +
      `<span class="lod-stats-pill" id="lodStatsPill">${badgeTxt}</span>` +
      `</div>`;

    const grid = document.createElement("div");
    grid.className = "btn-grid cols-5";

    LOD_MODES.forEach((item) => {
      const btn = document.createElement("button");
      btn.type = "button";
      const unavailable = item.mode >= 0 && lodCount > 0 && item.mode >= lodCount;
      btn.className = "m-btn" + (forced === item.mode ? " active" : "");
      btn.textContent = item.label;
      btn.title = unavailable ? `LOD ${item.mode} not built on active mesh (${lodCount} LODs)` : item.title;
      btn.disabled = unavailable;
      btn.onclick = async () => {
        if (btn.disabled) return;
        btn.disabled = true;
        try {
          const s = await Core.callBridge("setforcedlod", item.mode);
          if (s) {
            ctx.setStudio(s);
            ctx.renderBody();
          }
        } finally {
          btn.disabled = unavailable;
        }
      };
      grid.appendChild(btn);
    });

    sec.appendChild(grid);

    const teethRow = UI.createToggleRow(
      "Teeth (Dialogue)",
      studio.hasTeethSection ? "Hide when mouth is closed" : "Culled in current LOD",
      teethOn,
      async () => {
        const s = await Core.callBridge("setteethvisible", !teethOn);
        if (s) {
          ctx.setStudio(s);
          ctx.renderBody();
        }
      }
    );
    teethRow.style.marginTop = "6px";
    sec.appendChild(teethRow);

    return sec;
  }

  global.MurimStudioLod = { createSection, updateBadge };
})(window);
