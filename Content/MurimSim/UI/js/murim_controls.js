/* ============================================================================
   MurimSim — Shared Reusable UI Controls
   CyclerRow, Slider, ColorRow, PresetDropdown, ToggleRow
   ============================================================================ */

(function (global) {
  "use strict";

  const Core = global.MurimCore;
  const Controls = {};
  const sliderTimers = {};

  Controls.createToggleRow = function (title, desc, isOn, onClick) {
    const row = document.createElement("div");
    row.className = "toggle-row" + (isOn ? " is-on" : "");
    row.innerHTML = `
      <div>
        <div class="toggle-title">${title}</div>
        <div class="toggle-desc">${desc}</div>
      </div>
      <div class="switch-track"><div class="switch-thumb"></div></div>`;
    row.onclick = onClick;
    return row;
  };

  Controls.createSlider = function (param, customLabel, onCommitted, fmt) {
    const Data = global.MurimCreatorData || {};
    const friendlyMap = Data.FRIENDLY_NAMES || {};

    const wrap = document.createElement("div");
    wrap.className = "slider-item";
    const min = typeof param.min === "number" ? param.min : 0;
    const max = typeof param.max === "number" ? param.max : 1;
    const cur = typeof param.value === "number" ? param.value : 0;
    const def = typeof param.default === "number" ? param.default : 0;

    const head = document.createElement("div");
    head.className = "slider-head";
    const lbl = document.createElement("span");
    lbl.className = "slider-name";
    lbl.textContent = customLabel || friendlyMap[param.name] || param.friendly || param.name;
    const val = document.createElement("span");
    val.className = "slider-val";
    val.textContent = Core.formatSliderVal(cur, min, max, fmt);
    head.appendChild(lbl);
    head.appendChild(val);

    const input = document.createElement("input");
    input.type = "range";
    input.className = "murim-range";
    input.min = String(min);
    input.max = String(max);
    input.step = "0.01";
    input.value = String(cur);
    Core.updateSliderTrackBg(input);

    const commit = (v, immediate) => {
      param.value = v;
      val.textContent = Core.formatSliderVal(v, min, max, fmt);
      Core.updateSliderTrackBg(input);
      if (sliderTimers[param.name]) clearTimeout(sliderTimers[param.name]);
      const run = async () => {
        const res = await Core.callBridge("setfloatparam", param.name, v);
        if (onCommitted) onCommitted(res, v, immediate);
      };
      if (immediate) run();
      else sliderTimers[param.name] = setTimeout(run, 35);
    };

    input.oninput = () => commit(parseFloat(input.value), false);
    input.onchange = () => commit(parseFloat(input.value), true);
    input.ondblclick = () => { input.value = String(def); commit(def, true); };

    wrap.appendChild(head);
    wrap.appendChild(input);
    return { wrap, input, val };
  };

  Controls.createColorRow = function (param, labelText, showHex) {
    const Data = global.MurimCreatorData || {};
    const swatches = (Data.SWATCHES && Data.SWATCHES[param.name]) || [];

    const row = document.createElement("div");
    row.className = "color-row";

    const head = document.createElement("div");
    head.className = "color-head";
    const lbl = document.createElement("span");
    lbl.className = "slider-name";
    lbl.textContent = labelText || param.friendly || param.name;
    head.appendChild(lbl);

    let hexLbl = null;
    if (showHex) {
      hexLbl = document.createElement("span");
      hexLbl.className = "slider-val";
      hexLbl.textContent = (param.hex || "#FFFFFF").toUpperCase();
      head.appendChild(hexLbl);
    }

    const bar = document.createElement("div");
    bar.className = "swatch-bar";

    const picker = document.createElement("input");
    picker.type = "color";
    picker.className = "murim-color";
    picker.title = "Custom color";
    picker.value = param.hex || "#ffffff";

    const swatchEls = [];
    const syncActiveRing = (hex) => {
      const target = Core.normHex(hex);
      swatchEls.forEach(({ el, h }) => el.classList.toggle("is-active", Core.normHex(h) === target));
    };

    const applyHex = async (hex) => {
      param.hex = hex;
      picker.value = hex;
      if (hexLbl) hexLbl.textContent = hex.toUpperCase();
      syncActiveRing(hex);
      const [r, g, b, a] = Core.hexToRgba01(hex);
      await Core.callBridge("setcolorparam", param.name, r, g, b, a);
    };

    picker.oninput = () => applyHex(picker.value);

    swatches.forEach((hex) => {
      const sw = document.createElement("div");
      sw.className = "swatch";
      sw.style.background = hex;
      sw.onclick = () => applyHex(hex);
      bar.appendChild(sw);
      swatchEls.push({ el: sw, h: hex });
    });
    bar.appendChild(picker);
    syncActiveRing(param.hex || "#ffffff");

    row.appendChild(head);
    row.appendChild(bar);
    return row;
  };

  Controls.createCyclerRow = function (param, labelText, onChanged) {
    const Data = global.MurimCreatorData || {};
    const hasPhysics = Data.hasKawaiiPhysics || (() => false);

    const item = document.createElement("div");
    item.className = "cycler-item";
    const opts = param.options || [];
    const count = opts.length;
    let curIdx = typeof param.selectedIndex === "number" ? param.selectedIndex : 0;
    let curVal = opts[curIdx] || param.value || "None";
    let busy = false;

    const meta = document.createElement("div");
    meta.className = "cycler-meta";
    const nameEl = document.createElement("span");
    nameEl.className = "cycler-name";
    nameEl.textContent = labelText || param.friendly || param.name;
    meta.appendChild(nameEl);

    let idxEl = null;
    if (count > 3) {
      idxEl = document.createElement("span");
      idxEl.className = "cycler-idx";
      idxEl.textContent = `${curIdx + 1} / ${count}`;
      meta.appendChild(idxEl);
    }

    const bar = document.createElement("div");
    bar.className = "cycler-bar";

    const prev = document.createElement("button");
    prev.type = "button";
    prev.className = "cycle-btn";
    prev.innerHTML = "&#8249;";

    const valEl = document.createElement("div");
    valEl.className = "cycle-val" + (curVal === "None" ? " is-none" : "");
    const valText = document.createElement("span");
    valText.className = "cycle-val-text";
    valText.textContent = Core.formatOptionName(curVal);
    const chev = document.createElement("span");
    chev.className = "cycle-chevron";
    chev.innerHTML = "&#9662;";
    valEl.appendChild(valText);
    valEl.appendChild(chev);

    const next = document.createElement("button");
    next.type = "button";
    next.className = "cycle-btn";
    next.innerHTML = "&#8250;";

    const ddPanel = document.createElement("div");
    ddPanel.className = "cycle-dropdown";
    let searchInput = null;
    if (count > 8) {
      searchInput = document.createElement("input");
      searchInput.type = "text";
      searchInput.className = "cycle-dd-search";
      searchInput.placeholder = `Search ${labelText || param.name}...`;
      ddPanel.appendChild(searchInput);
    }
    const ddList = document.createElement("div");
    ddList.className = "cycle-dd-list";
    ddPanel.appendChild(ddList);

    const applyRes = (res) => {
      if (!res || !res.ok) return;
      curIdx = res.index;
      curVal = res.option;
      param.selectedIndex = res.index;
      param.value = res.option;
      if (idxEl) idxEl.textContent = `${res.index + 1} / ${res.count}`;
      valText.textContent = Core.formatOptionName(res.option);
      valEl.className = "cycle-val" + (res.option === "None" ? " is-none" : "");
      if (item.classList.contains("is-open")) renderDropdownOptions(searchInput ? searchInput.value : "");
      if (typeof onChanged === "function") onChanged(res);
    };

    const renderDropdownOptions = (filterText) => {
      const q = (filterText || "").trim().toLowerCase();
      ddList.innerHTML = "";
      let shown = 0, selectedBtn = null;
      opts.forEach((opt, i) => {
        const label = Core.formatOptionName(opt);
        if (q && label.toLowerCase().indexOf(q) === -1 && opt.toLowerCase().indexOf(q) === -1) return;
        shown++;
        const btn = document.createElement("button");
        btn.type = "button";
        const isSel = (opt === curVal);
        btn.className = "cycle-dd-opt" + (isSel ? " is-selected" : "");
        btn.innerHTML = `<span class="cycle-dd-num">${i + 1}.</span><span class="cycle-dd-label">${label}</span>`;
        if (hasPhysics(opt)) {
          const badge = document.createElement("span");
          badge.className = "cycle-dd-badge";
          badge.textContent = "Physics";
          btn.appendChild(badge);
        }
        btn.onclick = async (ev) => {
          ev.stopPropagation();
          Core.closeDropdown();
          applyRes(await Core.callBridge("setenumparam", param.name, opt));
        };
        ddList.appendChild(btn);
        if (isSel) selectedBtn = btn;
      });
      if (shown === 0) {
        ddList.innerHTML = `<div class="cycle-dd-empty">No matching styles</div>`;
      } else if (selectedBtn && !q) {
        requestAnimationFrame(() => { try { selectedBtn.scrollIntoView({ block: "nearest" }); } catch (_) {} });
      }
    };

    if (searchInput) {
      searchInput.oninput = () => renderDropdownOptions(searchInput.value);
      searchInput.onclick = (ev) => ev.stopPropagation();
    }
    prev.onclick = async (ev) => {
      ev.stopPropagation();
      if (busy) return;
      busy = true;
      try { applyRes(await Core.callBridge("cycleenumparam", param.name, -1)); } finally { busy = false; }
    };
    next.onclick = async (ev) => {
      ev.stopPropagation();
      if (busy) return;
      busy = true;
      try { applyRes(await Core.callBridge("cycleenumparam", param.name, +1)); } finally { busy = false; }
    };
    valEl.onclick = (ev) => {
      ev.stopPropagation();
      const willOpen = !item.classList.contains("is-open");
      Core.closeDropdown();
      if (willOpen) {
        if (searchInput) searchInput.value = "";
        renderDropdownOptions("");
        Core.openDropdown(item, ddPanel, bar);
      }
    };

    bar.appendChild(prev);
    bar.appendChild(valEl);
    bar.appendChild(next);
    item.appendChild(meta);
    item.appendChild(bar);
    return item;
  };

  Controls.createPresetDropdown = function ({ label, items, currentId, customLabel, onSelect, searchable = false }) {
    const item = document.createElement("div");
    item.className = "cycler-item";
    const found = items.find((x) => x.id === currentId);
    const curLabel = found ? found.label : (customLabel || "Custom");

    if (label) {
      const meta = document.createElement("div");
      meta.className = "cycler-meta";
      const nameEl = document.createElement("span");
      nameEl.className = "cycler-name";
      nameEl.textContent = label;
      meta.appendChild(nameEl);
      item.appendChild(meta);
    }

    const bar = document.createElement("div");
    bar.className = "cycler-bar";
    const valEl = document.createElement("div");
    valEl.className = "cycle-val";
    valEl.innerHTML = `<span class="cycle-val-text">${curLabel}</span><span class="cycle-chevron">&#9662;</span>`;
    bar.appendChild(valEl);

    const ddPanel = document.createElement("div");
    ddPanel.className = "cycle-dropdown";
    let searchInput = null;
    if (searchable && items.length > 8) {
      searchInput = document.createElement("input");
      searchInput.type = "text";
      searchInput.className = "cycle-dd-search";
      searchInput.placeholder = `Search (${items.length})...`;
      ddPanel.appendChild(searchInput);
    }
    const ddList = document.createElement("div");
    ddList.className = "cycle-dd-list";
    ddPanel.appendChild(ddList);

    const renderList = (qText) => {
      const q = (qText || "").trim().toLowerCase();
      ddList.innerHTML = "";
      let shown = 0;
      items.forEach((opt, i) => {
        if (q && opt.label.toLowerCase().indexOf(q) === -1) return;
        shown++;
        const btn = document.createElement("button");
        btn.type = "button";
        btn.className = "cycle-dd-opt" + (opt.id === currentId ? " is-selected" : "");
        btn.innerHTML = `<span class="cycle-dd-num">${i + 1}.</span><span class="cycle-dd-label">${opt.label}</span>`;
        btn.onclick = async (ev) => {
          ev.stopPropagation();
          Core.closeDropdown();
          await onSelect(opt);
        };
        ddList.appendChild(btn);
      });
      if (shown === 0) ddList.innerHTML = `<div class="cycle-dd-empty">No matching options</div>`;
    };

    if (searchInput) {
      searchInput.oninput = () => renderList(searchInput.value);
      searchInput.onclick = (ev) => ev.stopPropagation();
    }
    valEl.onclick = (ev) => {
      ev.stopPropagation();
      const willOpen = !item.classList.contains("is-open");
      Core.closeDropdown();
      if (willOpen) {
        if (searchInput) searchInput.value = "";
        renderList("");
        Core.openDropdown(item, ddPanel, bar);
      }
    };

    item.appendChild(bar);
    return item;
  };

  global.MurimControls = Controls;
})(window);
