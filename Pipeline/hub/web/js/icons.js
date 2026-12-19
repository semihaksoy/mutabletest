/* Custom 16x16 crisp studio SVG icon library for Murim Pipeline Hub (zero external CDN).
   Exports: global.PipelineIcons */

(function (global) {
  "use strict";

  const SVG_NS = "http://www.w3.org/2000/svg";

  const PATHS = {
    grid: '<rect x="2.2" y="2.2" width="4.8" height="4.8" rx="1"/><rect x="9" y="2.2" width="4.8" height="4.8" rx="1"/><rect x="2.2" y="9" width="4.8" height="4.8" rx="1"/><rect x="9" y="9" width="4.8" height="4.8" rx="1"/>',
    outfit: '<path d="M5.4 2.4 8 4.2 10.6 2.4 14 4.9 12.4 7.4 11 6.6V13.8H5V6.6L3.6 7.4 2 4.9z"/>',
    groom: '<path d="M4.2 13.4c-.6-2.4-.4-5.6 1-7.8C6.4 3.7 8.4 2.6 11 2.4c-1.4 1.4-2 3-2 4.8 1.3-.9 2.8-1.1 4.2-.6-1.2 1.1-1.9 2.6-2 4.3"/><path d="M6.8 13.4c.1-2.5.9-4.7 2.4-6.3"/>',
    motion: '<circle cx="11.2" cy="3.4" r="1.4"/><path d="M3.2 13.2 6.4 9.6 9.1 10.5 11.4 7.2"/><path d="M5.4 6.9 8.6 5.8 10.8 7.4"/><path d="M2.2 9.6h2.1"/>',
    back: '<path d="M10.4 3.4 5.8 8l4.6 4.6"/>',
    chevron: '<path d="m6 3.5 4.5 4.5L6 12.5"/>',
    archive: '<rect x="2.2" y="2.8" width="11.6" height="3" rx="0.8"/><path d="M3.2 5.8v6.6a1 1 0 0 0 1 1h7.6a1 1 0 0 0 1-1V5.8M6.5 9h3"/>',
    plus: '<path d="M8 3.2v9.6M3.2 8h9.6"/>',
    refresh: '<path d="M13 8a5 5 0 1 1-1.4-3.5"/><path d="M13 2.7v2.7h-2.7"/>',
    terminal: '<rect x="2" y="2.8" width="12" height="10.4" rx="1.8"/><path d="m4.8 6.2 2.1 1.8-2.1 1.8M8.5 9.8h2.7"/>',
    pulse: '<path d="M1.8 8.2h2.7l1.5-3.8 2.6 7.2 1.8-3.4h3.8"/>',
    folder: '<path d="M2.2 4.5a1.2 1.2 0 0 1 1.2-1.2h3l1.4 1.5h4.8a1.2 1.2 0 0 1 1.2 1.2v5.8a1.2 1.2 0 0 1-1.2 1.2H3.4a1.2 1.2 0 0 1-1.2-1.2z"/>',
    blender: '<circle cx="9.2" cy="9" r="3.4"/><circle cx="9.2" cy="9" r="1.1" fill="currentColor" stroke="none"/><path d="M6.2 7.5 2.4 5.4M6.2 10.4 2.8 12.6M9.3 5.6 7.1 2.4"/>',
    eye: '<path d="M1.8 8s2.4-4 6.2-4 6.2 4 6.2 4-2.4 4-6.2 4-6.2-4-6.2-4z"/><circle cx="8" cy="8" r="1.7"/>',
    upload: '<path d="M8 10.6V3.2M5.2 6 8 3.2 10.8 6"/><path d="M2.8 11.2v1.6a1 1 0 0 0 1 1h8.4a1 1 0 0 0 1-1v-1.6"/>',
    close: '<path d="m4.2 4.2 7.6 7.6M11.8 4.2l-7.6 7.6"/>',
    spinner: '<circle cx="8" cy="8" r="5.5" stroke-opacity="0.22"/><path d="M8 2.5A5.5 5.5 0 0 1 13.5 8"/>',
    transfer: '<path d="M2.4 5.4h9.4M9.4 3l2.4 2.4-2.4 2.4"/><path d="M13.6 10.6H4.2M6.6 8.2 4.2 10.6 6.6 13"/>',
    palette: '<path d="M8 2.3C5.2 5.4 3.5 7.5 3.5 9.7a4.5 4.5 0 1 0 9 0C12.5 7.5 10.8 5.4 8 2.3z"/><circle cx="6.6" cy="9.8" r="0.85" fill="currentColor" stroke="none"/><circle cx="9.5" cy="9.8" r="0.85" fill="currentColor" stroke="none"/><circle cx="8" cy="7.4" r="0.85" fill="currentColor" stroke="none"/>',
    mask: '<rect x="2.4" y="2.4" width="11.2" height="11.2" rx="2"/><circle cx="8" cy="8" r="2.7"/><path d="M8 2.4v2.9M8 10.7v2.9M2.4 8h2.9M10.7 8h2.9"/>',
    cube: '<path d="M8 2.2 13.2 5.1v5.8L8 13.8 2.8 10.9V5.1z"/><path d="M2.8 5.1 8 8l5.2-2.9M8 8v5.8"/>',
    import: '<path d="M8 2.2v6.6M5.5 6.4 8 8.8l2.5-2.4"/><path d="M3 10.2v2.4a1.2 1.2 0 0 0 1.2 1.2h7.6a1.2 1.2 0 0 0 1.2-1.2v-2.4"/>',
    qa: '<path d="M8 2.2 13 4.3v3.5c0 3.1-2.1 5.2-5 6.2-2.9-1-5-3.1-5-6.2V4.3z"/><path d="m5.6 8.1 1.7 1.7 3.3-3.4"/>',
    spark: '<path d="m8 2 1.4 4.1L13.5 7.5l-4.1 1.4L8 13l-1.4-4.1L2.5 7.5l4.1-1.4z"/>',
    flow: '<rect x="2" y="2.6" width="4.6" height="4.2" rx="1"/><rect x="9.4" y="9.2" width="4.6" height="4.2" rx="1"/><path d="M6.6 4.7h3.2A1.8 1.8 0 0 1 11.6 6.5v2.7M9.6 7.5l2 1.8 2-1.8"/>',
    layers: '<path d="m8 2.5 5.4 2.8L8 8.1 2.6 5.3z"/><path d="m2.6 8.2 5.4 2.8 5.4-2.8"/><path d="m2.6 11 5.4 2.8 5.4-2.8"/>',
    image: '<rect x="2.2" y="3" width="11.6" height="10" rx="1.6"/><circle cx="5.6" cy="6.2" r="1"/><path d="m3.5 11.4 3.1-3 2.2 2 1.8-1.6 2 2.6"/>',
    clipboard: '<rect x="3.2" y="3.2" width="9.6" height="10.8" rx="1.4"/><path d="M6 2.2h4v2H6zM5.6 8.5l1.6 1.6 3.2-3.2"/>',
  };

  const ACTION_ICON_MAP = {
    ue5_health_check: "pulse",
    transfer_male_to_female: "transfer",
    generate_dye_tintmask: "palette",
    generate_bvh_masks: "mask",
    generate_clip_volumes: "mask",
    register_outfit_child_co: "cube",
    reimport_masks_ue5: "import",
    run_mask_qa_48: "qa",
    run_cloth_qa_ue5: "qa",
    run_haircard_qa: "spark",
  };

  const ACTION_TINT_MAP = {
    transfer_male_to_female: "ico-blender",
    generate_dye_tintmask: "ico-gold",
    generate_bvh_masks: "ico-blender",
    generate_clip_volumes: "ico-blender",
    register_outfit_child_co: "ico-ue5",
    reimport_masks_ue5: "ico-ue5",
    run_mask_qa_48: "ico-qa",
    run_cloth_qa_ue5: "ico-qa",
    run_haircard_qa: "ico-qa",
  };

  function createIcon(name, extraCls) {
    const svg = document.createElementNS(SVG_NS, "svg");
    svg.setAttribute("viewBox", "0 0 16 16");
    svg.setAttribute("width", "14");
    svg.setAttribute("height", "14");
    svg.setAttribute("fill", "none");
    svg.setAttribute("stroke", "currentColor");
    svg.setAttribute("stroke-width", "1.65");
    svg.setAttribute("stroke-linecap", "round");
    svg.setAttribute("stroke-linejoin", "round");
    svg.setAttribute("aria-hidden", "true");
    svg.setAttribute("class", `ui-ico${extraCls ? " " + extraCls : ""}`);
    svg.innerHTML = PATHS[name] || PATHS.spark;
    return svg;
  }

  function actionIcon(actionId) {
    return ACTION_ICON_MAP[actionId] || "spark";
  }

  function actionTint(actionId) {
    return ACTION_TINT_MAP[actionId] || "";
  }

  function createButton(cls, iconName, text, iconCls) {
    const btn = document.createElement("button");
    btn.className = cls;
    if (iconName) btn.appendChild(createIcon(iconName, iconCls || ""));
    if (text !== undefined && text !== "") {
      const span = document.createElement("span");
      span.textContent = text;
      btn.appendChild(span);
    }
    return btn;
  }

  function prependIcon(el, iconName, iconCls) {
    if (!el || !iconName || el.querySelector(".ui-ico")) return;
    el.insertBefore(createIcon(iconName, iconCls || ""), el.firstChild);
  }

  global.PipelineIcons = { createIcon, actionIcon, actionTint, createButton, prependIcon };
})(window);
