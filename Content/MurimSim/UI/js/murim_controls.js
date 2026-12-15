/* ============================================================================
   MurimSim — Shared Reusable UI Controls (Toggle, Slider, ColorRow)
   Dropdown/Cycler widgets live in murim_dropdowns.js.
   ============================================================================ */

(function (global) {
  "use strict";

  const Core = global.MurimCore;
  const Controls = global.MurimControls || {};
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

  global.MurimControls = Controls;
})(window);
