/* ============================================================================
   MurimSim — Shared CyclerRow & Searchable PresetDropdown Controls
   ============================================================================ */

(function (global) {
  "use strict";

  const Core = global.MurimCore;
  const Controls = global.MurimControls || {};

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
