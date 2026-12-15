/* ============================================================================
   MurimSim — Studio LookDev Lighting Preset Switcher (Studio / Daylight / Lantern)
   ============================================================================ */

(function (global) {
  "use strict";

  const Core = global.MurimCore;

  const LIGHTING_PRESETS = [
    { id: "studio",   label: "Studio",   title: "Neutral Dark-Mid Slate LookDev Studio" },
    { id: "daylight", label: "Daylight", title: "Outdoor Daylight Sun + Sky Bounce" },
    { id: "lantern",  label: "Lantern",  title: "Warm Murim Interior Lantern + Cool Rim" }
  ];

  function createSection(ctx) {
    const studio = ctx.getStudio() || {};
    const cur = (studio.lightingPreset || "studio").toLowerCase();

    const sec = document.createElement("div");
    sec.className = "section";
    sec.innerHTML = `<div class="section-head"><span class="section-label">Studio Lighting</span></div>`;

    const grid = document.createElement("div");
    grid.className = "btn-grid cols-3";

    LIGHTING_PRESETS.forEach((p) => {
      const btn = document.createElement("button");
      btn.type = "button";
      btn.className = "m-btn" + (cur === p.id ? " active" : "");
      btn.textContent = p.label;
      btn.title = p.title;
      btn.onclick = async () => {
        if (btn.disabled) return;
        btn.disabled = true;
        try {
          const s = await Core.callBridge("setlightingpreset", p.id);
          if (s) {
            ctx.setStudio(s);
            ctx.renderBody();
          }
        } finally {
          btn.disabled = false;
        }
      };
      grid.appendChild(btn);
    });

    sec.appendChild(grid);
    return sec;
  }

  global.MurimStudioLighting = { createSection };
})(window);
