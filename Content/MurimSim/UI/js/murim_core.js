/* ============================================================================
   MurimSim — Shared Core Utilities (Bridge, Dropdown Manager, Formatters)
   Used by both left_panel.html and right_panel.html (zero duplication)
   ============================================================================ */

(function (global) {
  "use strict";

  const Core = {};

  // ---- UE 5.9 WebBrowser UObject Bridge ----
  Core.getBridge = function () {
    return global.ue && global.ue.murim ? global.ue.murim : null;
  };

  Core.callBridge = async function (method, ...args) {
    const b = Core.getBridge();
    if (!b || typeof b[method] !== "function") return null;
    try {
      const raw = await b[method](...args);
      return typeof raw === "string" && raw.length ? JSON.parse(raw) : raw;
    } catch (err) {
      console.error("Murim bridge error:", method, err);
      return null;
    }
  };

  // ---- Color & Value Formatting ----
  Core.hexToRgba01 = function (hex) {
    const n = parseInt((hex || "#ffffff").replace("#", ""), 16);
    return [((n >> 16) & 255) / 255, ((n >> 8) & 255) / 255, (n & 255) / 255, 1.0];
  };

  Core.normHex = function (h) {
    return (h || "").trim().toLowerCase();
  };

  Core.formatOptionName = function (opt) {
    if (!opt || opt === "None") return "None";
    return opt
      .replace(/^Hair_EPIC_[SML]_/i, "")
      .replace(/^Hair_EPIC_/i, "")
      .replace(/^Beard_EPIC_Goatee_[SML]_/i, "Goatee ")
      .replace(/^Beard_EPIC_[SML]_/i, "")
      .replace(/^Beard_EPIC_/i, "")
      .replace(/^Mustache_EPIC_[SML]_/i, "")
      .replace(/^Mustache_EPIC_/i, "")
      .replace(/^Eyebrows_EPIC_/i, "")
      .replace(/^Hair_Murim_HighPonytail_01$/i, "High Ponytail")
      .replace(/^Hair_Murim_ShortCurtain_01$/i, "Short Curtain")
      .replace(/^Hair_Murim_/i, "")
      .replace(/^Hair_MURIM_/i, "Murim Style ")
      .replace(/^Beard_MURIM_WARRIOR_/i, "Warrior Beard ")
      .replace(/^Beard_MURIM_/i, "Martial Beard ")
      .replace(/^Mustache_MURIM_/i, "Martial Mustache ")
      .replace(/^Eyebrows_[MF]_/i, "")
      .replace(/_0?(\d+)$/, " $1")
      .replace(/_/g, " ")
      .replace(/([a-z])([A-Z])/g, "$1 $2")
      .replace(/\s+/g, " ")
      .trim();
  };

  Core.formatSliderVal = function (v, min, max, fmt) {
    if (fmt === "signed_pct") {
      const pct = Math.round(((v - 0.5) * 2) * 100);
      if (Math.abs(pct) <= 3) return "Normal";
      return pct > 0 ? `+${pct}%` : `${pct}%`;
    }
    if (fmt === "pct") return `${Math.round(v * 100)}%`;
    if (fmt === "centered_pct") {
      const span = Math.max(Math.abs(min), Math.abs(max), 0.001);
      const pct = Math.round((v / span) * 100);
      return pct > 0 ? `+${pct}%` : `${pct}%`;
    }
    if (fmt === "float") return v.toFixed(2);
    if (min < 0 && max > 0) {
      const span = Math.max(Math.abs(min), Math.abs(max), 0.001);
      const pct = Math.round((v / span) * 100);
      return pct > 0 ? `+${pct}%` : `${pct}%`;
    }
    if (min === 0 && max === 1) return `${Math.round(v * 100)}%`;
    return v.toFixed(2);
  };

  Core.updateSliderTrackBg = function (input) {
    const min = parseFloat(input.min);
    const max = parseFloat(input.max);
    const val = parseFloat(input.value);
    const pct = max > min ? ((val - min) / (max - min)) * 100 : 0;
    if (min < 0 && max > 0) {
      const z = ((0 - min) / (max - min)) * 100;
      const lo = Math.min(z, pct), hi = Math.max(z, pct);
      input.style.background = `linear-gradient(90deg, rgba(255,255,255,0.11) ${lo}%, #c9a66b ${lo}%, #e5c88e ${hi}%, rgba(255,255,255,0.11) ${hi}%)`;
    } else {
      input.style.background = `linear-gradient(90deg, #c9a66b 0%, #e5c88e ${pct}%, rgba(255,255,255,0.11) ${pct}%)`;
    }
  };

  // ---- Shared Floating Dropdown Manager ----
  let openItem = null;
  let openPanel = null;
  let openAnchor = null;

  Core.closeDropdown = function () {
    if (openItem) {
      openItem.classList.remove("is-open");
      openItem = null;
    }
    if (openPanel) {
      openPanel.classList.remove("is-open");
      if (openPanel.parentNode) openPanel.parentNode.removeChild(openPanel);
      openPanel = null;
    }
    openAnchor = null;
  };

  Core.positionDropdown = function () {
    if (!openPanel || !openAnchor) return;
    const rect = openAnchor.getBoundingClientRect();
    if (rect.width <= 0 || rect.height <= 0) {
      Core.closeDropdown();
      return;
    }
    const vh = global.innerHeight || 900;
    const pad = 10;
    const gap = 4;
    const spaceBelow = vh - rect.bottom - pad;
    const spaceAbove = rect.top - pad;
    const hasSearch = !!openPanel.querySelector(".cycle-dd-search");
    const searchReserve = hasSearch ? 36 : 6;
    const listEl = openPanel.querySelector(".cycle-dd-list");

    openPanel.style.left = `${Math.round(rect.left)}px`;
    openPanel.style.width = `${Math.round(rect.width)}px`;

    if (spaceBelow >= 170 || spaceBelow >= spaceAbove) {
      openPanel.style.top = `${Math.round(rect.bottom + gap)}px`;
      openPanel.style.bottom = "auto";
      if (listEl) listEl.style.maxHeight = `${Math.max(115, Math.min(255, Math.floor(spaceBelow - searchReserve - gap)))}px`;
    } else {
      openPanel.style.top = "auto";
      openPanel.style.bottom = `${Math.round(vh - rect.top + gap)}px`;
      if (listEl) listEl.style.maxHeight = `${Math.max(115, Math.min(255, Math.floor(spaceAbove - searchReserve - gap)))}px`;
    }
  };

  Core.openDropdown = function (item, panel, anchor) {
    Core.closeDropdown();
    item.classList.add("is-open");
    panel.classList.add("is-open");
    document.body.appendChild(panel);
    openItem = item;
    openPanel = panel;
    openAnchor = anchor;
    Core.positionDropdown();
  };

  Core.bindDropdownDismiss = function (scrollContainerId) {
    document.addEventListener("click", (ev) => {
      if (!openItem) return;
      const inItem = openItem.contains(ev.target);
      const inPanel = openPanel && openPanel.contains(ev.target);
      if (!inItem && !inPanel) Core.closeDropdown();
    });
    document.addEventListener("keydown", (ev) => {
      if (ev.key === "Escape") Core.closeDropdown();
    });
    const sc = scrollContainerId ? document.getElementById(scrollContainerId) : null;
    if (sc) sc.addEventListener("scroll", () => { if (openPanel) Core.closeDropdown(); });
    global.addEventListener("resize", () => { if (openPanel) Core.positionDropdown(); });
  };

  global.MurimCore = Core;
})(window);
