/* ============================================================================
   MurimSim — Player Character Creator Tabs (Body, Face, Hair, Skin, Outfit)
   ============================================================================ */

(function (global) {
  "use strict";

  const Core = global.MurimCore;
  const UI = global.MurimControls;
  const Data = global.MurimCreatorData;
  const Tabs = {};

  // ---- Derived Live Preset Detectors ----
  function detectOutfitLoadout(appState) {
    const p = (appState && appState.params) || {};
    const on = (k) => !!(p[k] && p[k].value && p[k].value !== "None");
    const h = on("Outfit_Head"), t = on("Outfit_Torso"), g = on("Outfit_Hands"), l = on("Outfit_Legs"), f = on("Outfit_Feet");
    if (h && t && g && l && f) return "full";
    if (!h && t && g && l && f) return "no_hood";
    if (!h && !t && !g && !l && !f) return "undress";
    return "custom";
  }

  function detectPhysiquePreset(fat, mus) {
    for (const pr of Data.PHYSIQUE_PRESETS) {
      if (Math.abs(fat - pr.fat) < 0.08 && Math.abs(mus - pr.muscle) < 0.08) return pr.id;
    }
    return null;
  }

  function detectFaceArchetype(appState) {
    const p = (appState && appState.params) || {};
    const anySub = Object.keys(p).some(
      (k) => (k.startsWith("SubId_") || k.startsWith("Scan_")) && Math.abs(Number(p[k].value || 0)) > 0.02
    );
    if (!anySub) return "default";
    for (const a of Data.FACE_ARCHETYPES) {
      if (a.id === "default") continue;
      if (Object.entries(a.weights).every(([k, w]) => p[k] && Math.abs(Number(p[k].value || 0) - w) < 0.06)) {
        return a.id;
      }
    }
    return "custom";
  }

  function detectExpression(appState) {
    const p = (appState && appState.params) || {};
    let bestId = "neutral", bestV = 0.03;
    for (const e of Data.EXPRESSIONS) {
      if (!e.param || !p[e.param]) continue;
      const val = Number(p[e.param].value || 0);
      if (val > bestV) { bestV = val; bestId = e.id; }
    }
    return { id: bestId, intensity: bestId === "neutral" ? 0 : bestV };
  }

  function detectMakeupPreset(appState) {
    const p = (appState && appState.params) || {};
    const g = (k) => Number((p[k] && p[k].value) || 0);
    const lip = g("LipstickIntensity"), blu = g("BlushIntensity"), shd = g("EyeshadowIntensity"), lin = g("EyelinerIntensity");
    if (lip < 0.02 && blu < 0.02 && shd < 0.02 && lin < 0.02) return "none";
    for (const pr of Data.MK_PRESETS) {
      if (pr.id === "none") continue;
      if (Math.abs(lip - pr.lip) < 0.07 && Math.abs(blu - pr.blu) < 0.07 &&
          Math.abs(shd - pr.shd) < 0.07 && Math.abs(lin - pr.lin) < 0.07) {
        return pr.id;
      }
    }
    return "custom";
  }

  function detectDyePreset(appState) {
    const p = (appState && appState.params) || {};
    if (Number((p["DyeStrength"] && p["DyeStrength"].value) || 0) < 0.04) return "Default";
    const c1 = Core.normHex(p["DyePrimaryRGB"] && p["DyePrimaryRGB"].hex);
    for (const dp of Data.DYE_PRESETS) {
      if (dp.id !== "Default" && Core.normHex(dp.c1) === c1) return dp.id;
    }
    return "Custom";
  }

  function createHeadgearStrip(ctx) {
    const headP = ctx.state && ctx.state.params ? ctx.state.params["Outfit_Head"] : null;
    if (!headP) return null;
    const isWearing = headP.value && headP.value !== "None";
    if (!isWearing && !ctx.ui.savedHeadOption) return null;

    const strip = document.createElement("div");
    strip.className = "context-strip";
    strip.innerHTML = `<span>${isWearing ? "Headgear covers face & hair" : "Headgear hidden for preview"}</span>`;
    const btn = document.createElement("button");
    btn.type = "button";
    btn.className = "mini-pill" + (isWearing ? " active" : "");
    btn.textContent = isWearing ? "Hide Hood" : "Restore";
    btn.onclick = async () => {
      if (isWearing) {
        ctx.ui.savedHeadOption = headP.value;
        const res = await Core.callBridge("setenumparam", "Outfit_Head", "None");
        if (res && res.ok) { headP.value = res.option; headP.selectedIndex = res.index; ctx.renderBody(); }
      } else if (ctx.ui.savedHeadOption) {
        const target = ctx.ui.savedHeadOption;
        ctx.ui.savedHeadOption = null;
        const res = await Core.callBridge("setenumparam", "Outfit_Head", target);
        if (res && res.ok) { headP.value = res.option; headP.selectedIndex = res.index; ctx.renderBody(); }
      }
    };
    strip.appendChild(btn);
    return strip;
  }

  // ---- TAB 1: BODY ----
  Tabs.renderBodyTab = function (container, ctx) {
    const appState = ctx.state;
    const curGender = appState.gender || "Male";
    const phys = appState.physique || { fat: 0.5, muscle: 0, weights: {} };
    const fatP = appState.params["PhysiqueFat"] || { name: "PhysiqueFat", min: 0, max: 1, value: phys.fat, default: 0.5 };
    const musP = appState.params["PhysiqueMuscle"] || { name: "PhysiqueMuscle", min: 0, max: 1, value: phys.muscle, default: 0 };

    const matSec = document.createElement("div");
    matSec.className = "section";
    matSec.innerHTML = `<div class="section-head"><span class="section-label">Physique</span></div>`;

    const pad = document.createElement("div");
    pad.className = "physique-pad";
    pad.innerHTML = `
      <span class="pad-corner tl">Lean Athletic</span>
      <span class="pad-corner tr">Titan</span>
      <span class="pad-corner bl">Slender</span>
      <span class="pad-corner br">Heavy</span>
      <div class="pad-reticle" id="padReticle"></div>`;
    matSec.appendChild(pad);

    const activeBuildId = detectPhysiquePreset(phys.fat, phys.muscle);
    const presetsRow = document.createElement("div");
    presetsRow.className = "btn-grid cols-5";
    const presetBtns = [];
    Data.PHYSIQUE_PRESETS.forEach((pr) => {
      const b = document.createElement("button");
      b.type = "button";
      b.className = "m-btn" + (activeBuildId === pr.id ? " active" : "");
      b.textContent = pr.label;
      b.onclick = () => applyPhys(pr.fat, pr.muscle, true);
      presetsRow.appendChild(b);
      presetBtns.push({ id: pr.id, el: b });
    });
    matSec.appendChild(presetsRow);
    container.appendChild(matSec);

    const slSec = document.createElement("div");
    slSec.className = "section";
    slSec.innerHTML = `<div class="section-head"><span class="section-label">Proportions</span></div>`;

    const reticle = pad.querySelector("#padReticle");

    function syncVisuals(fat, muscle, weights) {
      reticle.style.left = `${Math.max(0, Math.min(1, fat)) * 100}%`;
      reticle.style.top  = `${(1.0 - Math.max(0, Math.min(1, muscle))) * 100}%`;
      const curPreset = detectPhysiquePreset(fat, muscle);
      presetBtns.forEach(({ id, el }) => el.classList.toggle("active", id === curPreset));
      if (weights && appState.params) {
        if (typeof weights.faceFat === "number" && appState.params["Face_Fat"]) appState.params["Face_Fat"].value = weights.faceFat;
        if (typeof weights.faceGaunt === "number" && appState.params["Face_Gaunt"]) appState.params["Face_Gaunt"].value = weights.faceGaunt;
      }
    }

    const fatSl = UI.createSlider(fatP, "Build (Slender ↔ Heavy)", (res) => {
      if (res && res.physique) {
        appState.physique = res.physique;
        syncVisuals(res.physique.fat, res.physique.muscle, res.physique.weights);
      }
    }, "signed_pct");
    const musSl = UI.createSlider(musP, "Muscle Tone", (res) => {
      if (res && res.physique) {
        appState.physique = res.physique;
        syncVisuals(res.physique.fat, res.physique.muscle, res.physique.weights);
      }
    }, "pct");

    slSec.appendChild(fatSl.wrap);
    slSec.appendChild(musSl.wrap);

    // Height slider
    const curH = typeof appState.heightScale === "number" ? appState.heightScale : 1.0;
    const baseCm = typeof appState.baseHeightCm === "number" ? appState.baseHeightCm : (curGender === "Female" ? 168.3 : 180.0);
    const hWrap = document.createElement("div");
    hWrap.className = "slider-item";
    const fmtHeight = (s) => `${(baseCm * s).toFixed(0)} cm`;
    hWrap.innerHTML = `<div class="slider-head"><span class="slider-name">Height</span><span class="slider-val">${fmtHeight(curH)}</span></div>`;
    const hVal = hWrap.querySelector(".slider-val");
    const hInp = document.createElement("input");
    hInp.type = "range";
    hInp.className = "murim-range";
    hInp.min = "0.92"; hInp.max = "1.08"; hInp.step = "0.005";
    hInp.value = String(curH);
    Core.updateSliderTrackBg(hInp);

    let hTimer = null;
    const applyHeight = (s, imm) => {
      s = Math.max(0.92, Math.min(1.08, s));
      appState.heightScale = s;
      hInp.value = String(s);
      hVal.textContent = fmtHeight(s);
      Core.updateSliderTrackBg(hInp);
      if (hTimer) clearTimeout(hTimer);
      const send = async () => {
        const res = await Core.callBridge("setheightscale", s);
        if (res && res.ok) {
          appState.heightScale = res.heightScale;
          appState.heightCm = res.heightCm;
          hVal.textContent = fmtHeight(res.heightScale);
        }
      };
      if (imm) send(); else hTimer = setTimeout(send, 30);
    };
    hInp.oninput = () => applyHeight(parseFloat(hInp.value), false);
    hInp.onchange = () => applyHeight(parseFloat(hInp.value), true);
    hInp.ondblclick = () => applyHeight(1.0, true);
    hWrap.appendChild(hInp);
    slSec.appendChild(hWrap);
    container.appendChild(slSec);

    let padTimer = null;
    const applyPhys = (fat, muscle, immediate) => {
      fat = Math.max(0, Math.min(1, fat));
      muscle = Math.max(0, Math.min(1, muscle));
      fatP.value = fat; musP.value = muscle;
      fatSl.input.value = String(fat); fatSl.val.textContent = Core.formatSliderVal(fat, 0, 1, "signed_pct"); Core.updateSliderTrackBg(fatSl.input);
      musSl.input.value = String(muscle); musSl.val.textContent = Core.formatSliderVal(muscle, 0, 1, "pct"); Core.updateSliderTrackBg(musSl.input);
      syncVisuals(fat, muscle, null);
      if (padTimer) clearTimeout(padTimer);
      const run = async () => {
        const res = await Core.callBridge("setphysique", fat, muscle);
        if (res && res.physique) {
          appState.physique = res.physique;
          syncVisuals(res.physique.fat, res.physique.muscle, res.physique.weights);
        }
      };
      if (immediate) run(); else padTimer = setTimeout(run, 35);
    };

    let dragging = false;
    const fromPtr = (ev, imm) => {
      const r = pad.getBoundingClientRect();
      applyPhys((ev.clientX - r.left) / r.width, 1.0 - (ev.clientY - r.top) / r.height, imm);
    };
    pad.onpointerdown = (e) => { dragging = true; pad.setPointerCapture(e.pointerId); fromPtr(e, false); };
    pad.onpointermove = (e) => { if (dragging) fromPtr(e, false); };
    pad.onpointerup   = (e) => { if (dragging) { dragging = false; fromPtr(e, true); } };

    syncVisuals(typeof phys.fat === "number" ? phys.fat : 0.5, phys.muscle || 0, phys.weights || {});
  };

  // ---- TAB 2: FACE (Shape | Sculpt | Pose) ----
  Tabs.renderFaceTab = function (container, ctx) {
    const appState = ctx.state;
    const strip = createHeadgearStrip(ctx);
    if (strip) container.appendChild(strip);

    const subBar = document.createElement("div");
    subBar.className = "subtab-bar";
    [
      { id: "preset",     label: "Shape",  state: "Face Shape" },
      { id: "sculpt",     label: "Sculpt", state: "Face Sculpt" },
      { id: "expression", label: "Pose",   state: "Expression" }
    ].forEach((st) => {
      const b = document.createElement("button");
      b.type = "button";
      b.className = "subtab-btn" + (ctx.ui.faceSubTab === st.id ? " active" : "");
      b.textContent = st.label;
      b.onclick = async () => {
        ctx.ui.faceSubTab = st.id;
        ctx.renderBody();
        await Core.callBridge("switchstate", st.state);
      };
      subBar.appendChild(b);
    });
    container.appendChild(subBar);

    if (ctx.ui.faceSubTab === "preset") {
      const archSec = document.createElement("div");
      archSec.className = "section";
      archSec.innerHTML = `<div class="section-head"><span class="section-label">Face Heritage</span></div>`;
      archSec.appendChild(UI.createPresetDropdown({
        items: Data.FACE_ARCHETYPES,
        currentId: detectFaceArchetype(appState),
        customLabel: "Custom Heritage Mix",
        onSelect: async (arch) => {
          const full = await Core.callBridge("resetstateparams", "Face Shape");
          if (full && full.ready) ctx.setState(full);
          for (const [pn, val] of Object.entries(arch.weights)) {
            await Core.callBridge("setfloatparam", pn, val);
            if (ctx.state.params[pn]) ctx.state.params[pn].value = val;
          }
          ctx.renderBody();
        }
      }));
      container.appendChild(archSec);

      const primSec = document.createElement("div");
      primSec.className = "section";
      primSec.innerHTML = `<div class="section-head"><span class="section-label">Facial Structure</span></div>`;
      const pGrid = document.createElement("div");
      pGrid.className = "slider-grid-2";
      ["Face_Fat", "Face_Gaunt", "Face_Asymmetry"].forEach((pn) => {
        if (appState.params[pn]) {
          pGrid.appendChild(UI.createSlider(appState.params[pn], null, (res) => {
            if (res && res.physique) appState.physique = res.physique;
          }, "centered_pct").wrap);
        }
      });
      primSec.appendChild(pGrid);
      container.appendChild(primSec);
    } else if (ctx.ui.faceSubTab === "sculpt") {
      Data.SCULPT_GROUPS.forEach((grp) => {
        const sec = document.createElement("div");
        sec.className = "section";
        sec.innerHTML = `<div class="section-head"><span class="section-label">${grp.title}</span></div>`;
        const grid = document.createElement("div");
        grid.className = "slider-grid-2";
        grp.params.forEach((pn) => {
          if (appState.params[pn]) grid.appendChild(UI.createSlider(appState.params[pn], null, null, "centered_pct").wrap);
        });
        sec.appendChild(grid);
        container.appendChild(sec);
      });
    } else {
      const curExp = detectExpression(appState);
      const expSec = document.createElement("div");
      expSec.className = "section";
      expSec.innerHTML = `<div class="section-head"><span class="section-label">Expression Preview</span></div>`;

      const applyExpression = async (exprId, intensity) => {
        ctx.ui.exprIntensity = intensity;
        for (const e of Data.EXPRESSIONS) {
          if (e.param && appState.params[e.param]) {
            const target = (e.id === exprId) ? intensity : 0.0;
            appState.params[e.param].value = target;
            await Core.callBridge("setfloatparam", e.param, target);
          }
        }
      };

      expSec.appendChild(UI.createPresetDropdown({
        items: Data.EXPRESSIONS,
        currentId: curExp.id,
        onSelect: async (e) => {
          await applyExpression(e.id, e.id === "neutral" ? 0.0 : Math.max(0.25, ctx.ui.exprIntensity || 0.75));
          ctx.renderBody();
        }
      }));

      if (curExp.id !== "neutral") {
        const intItem = document.createElement("div");
        intItem.className = "slider-item";
        intItem.innerHTML = `
          <div class="slider-head">
            <span class="slider-name">Intensity</span>
            <span class="slider-val" id="exprIntVal">${Math.round(curExp.intensity * 100)}%</span>
          </div>`;
        const intInput = document.createElement("input");
        intInput.type = "range"; intInput.className = "murim-range";
        intInput.min = "0"; intInput.max = "1"; intInput.step = "0.01";
        intInput.value = String(curExp.intensity);
        Core.updateSliderTrackBg(intInput);
        let expTimer = null;
        intInput.oninput = () => {
          const v = parseFloat(intInput.value);
          ctx.ui.exprIntensity = v;
          intItem.querySelector("#exprIntVal").textContent = `${Math.round(v * 100)}%`;
          Core.updateSliderTrackBg(intInput);
          const cur = Data.EXPRESSIONS.find((x) => x.id === curExp.id);
          if (cur && cur.param) {
            if (appState.params[cur.param]) appState.params[cur.param].value = v;
            if (expTimer) clearTimeout(expTimer);
            expTimer = setTimeout(() => Core.callBridge("setfloatparam", cur.param, v), 35);
          }
        };
        intItem.appendChild(intInput);
        expSec.appendChild(intItem);
      }
      container.appendChild(expSec);

      const drawer = document.createElement("div");
      drawer.className = "drawer" + (ctx.ui.advExprDrawerOpen ? "" : " is-closed");
      drawer.innerHTML = `<div class="drawer-head"><span>Fine Eye &amp; Brow Controls</span><span>${ctx.ui.advExprDrawerOpen ? "−" : "+"}</span></div>`;
      const dBody = document.createElement("div");
      dBody.className = "drawer-body";
      drawer.firstElementChild.onclick = () => {
        ctx.ui.advExprDrawerOpen = !ctx.ui.advExprDrawerOpen;
        drawer.classList.toggle("is-closed", !ctx.ui.advExprDrawerOpen);
        drawer.firstElementChild.lastElementChild.textContent = ctx.ui.advExprDrawerOpen ? "−" : "+";
      };
      const mGrid = document.createElement("div");
      mGrid.className = "slider-grid-2";
      ["Expr_02_Squint", "EyeBlink", "EyeBlink_L", "EyeBlink_R", "Expr_BrowUp", "Expr_BrowDown"].forEach((pn) => {
        if (appState.params[pn]) mGrid.appendChild(UI.createSlider(appState.params[pn], null, null, "pct").wrap);
      });
      dBody.appendChild(mGrid);
      drawer.appendChild(dBody);
      container.appendChild(drawer);
    }
  };

  // ---- TAB 3: HAIR ----
  Tabs.renderHairTab = function (container, ctx) {
    const appState = ctx.state;
    const strip = createHeadgearStrip(ctx);
    if (strip) container.appendChild(strip);
    const isFem = (appState.gender || "Male").toLowerCase() === "female";

    const stylesSec = document.createElement("div");
    stylesSec.className = "section";
    stylesSec.innerHTML = `<div class="section-head"><span class="section-label">Hair &amp; Facial Hair</span></div>`;
    Data.GROOM_SLOTS.forEach((s) => {
      const p = appState.params[s.param];
      if (p) stylesSec.appendChild(UI.createCyclerRow(p, s.label));
    });
    if (!isFem && appState.params["StubbleIntensity"]) {
      stylesSec.appendChild(UI.createSlider(appState.params["StubbleIntensity"], "Stubble", null, "pct").wrap);
    }
    container.appendChild(stylesSec);

    const colSec = document.createElement("div");
    colSec.className = "section";
    colSec.innerHTML = `<div class="section-head"><span class="section-label">Hair Color</span></div>`;
    if (appState.params["Hair_Tint_RGB"]) colSec.appendChild(UI.createColorRow(appState.params["Hair_Tint_RGB"], "Base Shade", false));

    const spParam = appState.params["SaltPepper_Mix"];
    if (spParam) {
      const grayShadeHolder = document.createElement("div");
      const updateGrayVis = (v) => { grayShadeHolder.style.display = v > 0.04 ? "block" : "none"; };
      colSec.appendChild(UI.createSlider(spParam, "Graying (Salt & Silver)", (_res, v) => updateGrayVis(v), "pct").wrap);
      if (appState.params["SaltPepper_Tint_RGB"]) {
        grayShadeHolder.appendChild(UI.createColorRow(appState.params["SaltPepper_Tint_RGB"], "Silver Tone", false));
        updateGrayVis(Number(spParam.value || 0));
        colSec.appendChild(grayShadeHolder);
      }
    }
    container.appendChild(colSec);
  };

  // ---- TAB 4: SKIN (Tone & Age | Details | Eyes) ----
  Tabs.renderSkinTab = function (container, ctx) {
    const appState = ctx.state;
    const strip = createHeadgearStrip(ctx);
    if (strip) container.appendChild(strip);

    const subBar = document.createElement("div");
    subBar.className = "subtab-bar";
    [
      { id: "complexion", label: "Tone & Age" },
      { id: "details",    label: "Details" },
      { id: "eyes",       label: "Eyes" }
    ].forEach((st) => {
      const b = document.createElement("button");
      b.type = "button";
      b.className = "subtab-btn" + (ctx.ui.skinSubTab === st.id ? " active" : "");
      b.textContent = st.label;
      b.onclick = () => { ctx.ui.skinSubTab = st.id; ctx.renderBody(); };
      subBar.appendChild(b);
    });
    container.appendChild(subBar);

    const isFem = (appState.gender || "Male").toLowerCase() === "female";

    if (ctx.ui.skinSubTab === "complexion") {
      renderSkinToneSub(container, ctx, isFem);
    } else if (ctx.ui.skinSubTab === "details") {
      renderSkinDetailsSub(container, ctx, isFem);
    } else {
      renderSkinEyesSub(container, ctx);
    }
  };

  function renderSkinToneSub(container, ctx, isFem) {
    const appState = ctx.state;
    const toneSec = document.createElement("div");
    toneSec.className = "section";
    if (appState.params["SkinTintRGB"]) toneSec.appendChild(UI.createColorRow(appState.params["SkinTintRGB"], "Skin Tone", false));

    const toneGrid = document.createElement("div");
    toneGrid.className = "slider-grid-2";
    if (appState.params["Melanin"]) toneGrid.appendChild(UI.createSlider(appState.params["Melanin"], "Melanin", null, "pct").wrap);
    if (appState.params["SkinRoughness"]) toneGrid.appendChild(UI.createSlider(appState.params["SkinRoughness"], "Skin Matte", null, "pct").wrap);
    toneSec.appendChild(toneGrid);
    container.appendChild(toneSec);

    const idxParam = appState.params["FaceSkinIndex"];
    const mixParam = appState.params["FaceSkinMix"];
    if (idxParam && mixParam) {
      const names = isFem
        ? ["Porcelain Smooth", "Soft Rose", "Warm Velvet", "Natural Peach", "Sun-Kissed Clear", "Blushed Fair", "Radiant Warm", "Olive Satin"]
        : ["Clean Smooth", "Fair Natural", "Warm Balanced", "Soft Rosy", "Sun-Kissed", "Olive Matte", "Youthful Clear", "Rugged Martial"];
      const maxIdx = Math.min(names.length - 1, Math.round(idxParam.max || 7));
      const curMix = Number(mixParam.value || 0);
      const curIdx = Math.max(0, Math.min(maxIdx, Math.round(idxParam.value || 0)));
      const currentCompId = curMix < 0.01 ? "base" : String(curIdx);
      const compItems = [{ id: "base", label: "Default Base" }].concat(
        names.slice(0, maxIdx + 1).map((nm, i) => ({ id: String(i), label: nm }))
      );

      const compCard = document.createElement("div");
      compCard.className = "group-card";
      compCard.appendChild(UI.createPresetDropdown({
        label: "Complexion",
        items: compItems,
        currentId: currentCompId,
        onSelect: async (item) => {
          if (item.id === "base") {
            mixParam.value = 0.0;
            await Core.callBridge("setfloatparam", "FaceSkinMix", 0.0);
          } else {
            const newIdx = Number(item.id);
            const newMix = curMix < 0.05 ? 1.0 : curMix;
            idxParam.value = newIdx;
            mixParam.value = newMix;
            await Core.callBridge("setfloatparam", "FaceSkinIndex", newIdx);
            await Core.callBridge("setfloatparam", "FaceSkinMix", newMix);
          }
          ctx.renderBody();
        }
      }));
      if (currentCompId !== "base") compCard.appendChild(UI.createSlider(mixParam, "Blend Strength", null, "pct").wrap);
      container.appendChild(compCard);
    }

    const ageParam = appState.params["AgeWeight"];
    const wrkDepthParam = appState.params["AgeNormalStrength"];
    const wrkStyleParam = appState.params["WrinkleStyle"];
    if (ageParam) {
      const stageLabel = (v) => {
        const pct = Math.round(v * 100);
        if (v < 0.22) return `Young · ${pct}%`;
        if (v < 0.52) return `Mature · ${pct}%`;
        if (v < 0.80) return `Elder · ${pct}%`;
        return `Grandmaster · ${pct}%`;
      };

      const ageCard = document.createElement("div");
      ageCard.className = "group-card";
      const ageHead = document.createElement("div");
      ageHead.className = "section-head";
      ageHead.innerHTML = `<span class="section-label">Aging</span><span class="pill-badge" id="ageStagePill">${stageLabel(Number(ageParam.value || 0))}</span>`;
      ageCard.appendChild(ageHead);

      const ageDetailBox = document.createElement("div");
      ageDetailBox.style.display = Number(ageParam.value || 0) > 0.05 ? "flex" : "none";
      ageDetailBox.style.flexDirection = "column";
      ageDetailBox.style.gap = "8px";

      ageCard.appendChild(UI.createSlider(ageParam, "Age", (res, v) => {
        ageHead.querySelector("#ageStagePill").textContent = stageLabel(v);
        ageDetailBox.style.display = v > 0.05 ? "flex" : "none";
        if (res && res.hybridSync && appState.params) {
          Object.entries(res.hybridSync).forEach(([k, val]) => {
            if (appState.params[k]) appState.params[k].value = val;
          });
        }
        if (res && res.physique) appState.physique = res.physique;
      }, "pct").wrap);

      if (wrkStyleParam) {
        const wNames = isFem
          ? ["Balanced", "Weathered", "Fine Radiating", "Graceful"]
          : ["Balanced", "Weathered", "Deep Laugh", "Gentle"];
        const curStyle = Math.max(0, Math.min(3, Math.round(wrkStyleParam.value || 0)));
        const wsGrid = document.createElement("div");
        wsGrid.className = "btn-grid cols-2";
        wNames.forEach((lbl, idx) => {
          const wb = document.createElement("button");
          wb.type = "button";
          wb.className = "m-btn" + (curStyle === idx ? " active" : "");
          wb.textContent = lbl;
          wb.onclick = async () => {
            wrkStyleParam.value = idx;
            await Core.callBridge("setfloatparam", "WrinkleStyle", idx);
            ctx.renderBody();
          };
          wsGrid.appendChild(wb);
        });
        ageDetailBox.appendChild(wsGrid);
      }
      if (wrkDepthParam) ageDetailBox.appendChild(UI.createSlider(wrkDepthParam, "Wrinkle Depth", null, "pct").wrap);
      ageCard.appendChild(ageDetailBox);
      container.appendChild(ageCard);
    }
  }

  function renderSkinDetailsSub(container, ctx, isFem) {
    const appState = ctx.state;
    const btStP = appState.params["BodyTattooStyle"];
    const btOpP = appState.params["BodyTattooOpacity"];
    const ftStP = appState.params["FaceTattooStyle"];
    const ftOpP = appState.params["FaceTattooOpacity"];
    const tatColP = appState.params["TattooInkColor"];
    const scarP = appState.params["ScarIntensity"];

    if (btStP || ftStP || scarP) {
      const markCard = document.createElement("div");
      markCard.className = "group-card";
      markCard.innerHTML = `<div class="section-head"><span class="section-label">Markings &amp; Scars</span></div>`;
      const hasBodyTat = btStP && Number(btStP.value || 0) > 0.5;
      const hasFaceTat = ftStP && Number(ftStP.value || 0) > 0.5;

      if (btStP) {
        markCard.appendChild(UI.createPresetDropdown({
          label: "Body Tattoo",
          items: Data.BODY_TATS,
          currentId: String(Math.max(0, Math.min(8, Math.round(btStP.value || 0)))),
          onSelect: async (it) => {
            btStP.value = Number(it.id);
            await Core.callBridge("setfloatparam", "BodyTattooStyle", btStP.value);
            ctx.renderBody();
          }
        }));
        if (btOpP && hasBodyTat) markCard.appendChild(UI.createSlider(btOpP, "Body Ink Opacity", null, "pct").wrap);
      }
      if (ftStP) {
        markCard.appendChild(UI.createPresetDropdown({
          label: "Face Marking",
          items: Data.FACE_TATS,
          currentId: String(Math.max(0, Math.min(4, Math.round(ftStP.value || 0)))),
          onSelect: async (it) => {
            ftStP.value = Number(it.id);
            await Core.callBridge("setfloatparam", "FaceTattooStyle", ftStP.value);
            ctx.renderBody();
          }
        }));
        if (ftOpP && hasFaceTat) markCard.appendChild(UI.createSlider(ftOpP, "Face Ink Opacity", null, "pct").wrap);
      }
      if (tatColP && (hasBodyTat || hasFaceTat)) markCard.appendChild(UI.createColorRow(tatColP, "Ink Color", false));
      if (scarP) markCard.appendChild(UI.createSlider(scarP, "Battle Scars", null, "pct").wrap);
      container.appendChild(markCard);
    }

    const frIntP = appState.params["FrecklesIntensity"];
    const frStP  = appState.params["FrecklesStyle"];
    if (frIntP) {
      const frCard = document.createElement("div");
      frCard.className = "group-card";
      const frGrid = document.createElement("div");
      frGrid.className = "btn-grid cols-2";
      frGrid.style.display = Number(frIntP.value || 0) > 0.02 ? "grid" : "none";
      frCard.appendChild(UI.createSlider(frIntP, "Freckles", (_res, v) => { frGrid.style.display = v > 0.02 ? "grid" : "none"; }, "pct").wrap);
      if (frStP) {
        const curFr = Math.max(0, Math.min(3, Math.round(frStP.value || 0)));
        ["Nose & Cheeks", "Fine Light", "Natural", "Sun-Kissed"].forEach((lbl, idx) => {
          const b = document.createElement("button");
          b.type = "button";
          b.className = "m-btn" + (curFr === idx ? " active" : "");
          b.textContent = lbl;
          b.onclick = async () => {
            frStP.value = idx;
            await Core.callBridge("setfloatparam", "FrecklesStyle", idx);
            ctx.renderBody();
          };
          frGrid.appendChild(b);
        });
        frCard.appendChild(frGrid);
      }
      container.appendChild(frCard);
    }

    const bhIntP = appState.params["BodyHairIntensity"];
    const bhStP  = appState.params["BodyHairStyle"];
    if (!isFem && bhIntP) {
      const bhCard = document.createElement("div");
      bhCard.className = "group-card";
      const bhHolder = document.createElement("div");
      bhHolder.style.display = Number(bhIntP.value || 0) > 0.02 ? "block" : "none";
      bhCard.appendChild(UI.createSlider(bhIntP, "Body Hair", (_res, v) => { bhHolder.style.display = v > 0.02 ? "block" : "none"; }, "pct").wrap);
      if (bhStP) {
        bhHolder.appendChild(UI.createPresetDropdown({
          label: "Coverage",
          items: Data.BODY_HAIR_STYLES,
          currentId: String(Math.max(0, Math.min(4, Math.round(bhStP.value || 0)))),
          onSelect: async (it) => {
            bhStP.value = Number(it.id);
            await Core.callBridge("setfloatparam", "BodyHairStyle", bhStP.value);
            ctx.renderBody();
          }
        }));
        bhCard.appendChild(bhHolder);
      }
      container.appendChild(bhCard);
    }

    const lipIntP = appState.params["LipstickIntensity"];
    if (isFem && lipIntP) {
      const mkCard = document.createElement("div");
      mkCard.className = "group-card";
      mkCard.innerHTML = `<div class="section-head"><span class="section-label">Makeup</span></div>`;
      const activeMk = detectMakeupPreset(appState);
      const mkBar = document.createElement("div");
      mkBar.className = "btn-grid cols-5";
      Data.MK_PRESETS.forEach((pr) => {
        const b = document.createElement("button");
        b.type = "button";
        b.className = "m-btn mk-preset-btn" + (activeMk === pr.id ? " active" : "");
        b.textContent = pr.label;
        b.onclick = async () => {
          const setF = async (k, v) => { if (appState.params[k]) { appState.params[k].value = v; await Core.callBridge("setfloatparam", k, v); } };
          const setC = async (k, hx) => { if (appState.params[k]) { appState.params[k].hex = hx; const [r, g, bl, a] = Core.hexToRgba01(hx); await Core.callBridge("setcolorparam", k, r, g, bl, a); } };
          await setF("LipstickIntensity", pr.lip);   await setC("LipstickColor", pr.lipC);
          await setF("BlushIntensity", pr.blu);      await setC("BlushColor", pr.bluC);
          await setF("EyeshadowIntensity", pr.shd);  await setC("EyeshadowColor", pr.shdC);
          await setF("EyelinerIntensity", pr.lin);   await setC("EyelinerColor", pr.linC);
          ctx.renderBody();
        };
        mkBar.appendChild(b);
      });
      mkCard.appendChild(mkBar);

      [
        { f: "LipstickIntensity",  c: "LipstickColor",  lbl: "Lipstick" },
        { f: "BlushIntensity",     c: "BlushColor",     lbl: "Blush" },
        { f: "EyeshadowIntensity", c: "EyeshadowColor", lbl: "Eyeshadow" },
        { f: "EyelinerIntensity",  c: "EyelinerColor",  lbl: "Eyeliner" }
      ].forEach((m) => {
        const fp = appState.params[m.f], cp = appState.params[m.c];
        if (!fp) return;
        const colHolder = document.createElement("div");
        colHolder.style.display = Number(fp.value || 0) > 0.02 ? "block" : "none";
        mkCard.appendChild(UI.createSlider(fp, m.lbl, (_res, v) => { colHolder.style.display = v > 0.02 ? "block" : "none"; }, "pct").wrap);
        if (cp) { colHolder.appendChild(UI.createColorRow(cp, `${m.lbl} Shade`, false)); mkCard.appendChild(colHolder); }
      });
      container.appendChild(mkCard);
    }
  }

  function renderSkinEyesSub(container, ctx) {
    const appState = ctx.state;
    const sec = document.createElement("div");
    sec.className = "section";

    const irisStP = appState.params["IrisStyle"];
    if (irisStP) {
      sec.appendChild(UI.createPresetDropdown({
        label: "Iris Pattern",
        items: Data.IRIS_PATTERNS,
        currentId: String(Math.max(0, Math.min(8, Math.round(irisStP.value || 0)))),
        onSelect: async (it) => {
          irisStP.value = Number(it.id);
          await Core.callBridge("setfloatparam", "IrisStyle", irisStP.value);
          ctx.renderBody();
        }
      }));
    }
    if (appState.params["IrisColor"]) sec.appendChild(UI.createColorRow(appState.params["IrisColor"], "Iris Color", false));

    const primEyeGrid = document.createElement("div");
    primEyeGrid.className = "slider-grid-2";
    if (appState.params["IrisRadiusUV"]) primEyeGrid.appendChild(UI.createSlider(appState.params["IrisRadiusUV"], "Iris Size", null, "float").wrap);
    if (appState.params["PupilScale"]) primEyeGrid.appendChild(UI.createSlider(appState.params["PupilScale"], "Pupil Size", null, "pct").wrap);
    sec.appendChild(primEyeGrid);
    container.appendChild(sec);

    const eyeDrawer = document.createElement("div");
    eyeDrawer.className = "drawer" + (ctx.ui.advEyeDrawerOpen ? "" : " is-closed");
    eyeDrawer.innerHTML = `<div class="drawer-head"><span>Sclera &amp; Detail</span><span>${ctx.ui.advEyeDrawerOpen ? "−" : "+"}</span></div>`;
    const eBody = document.createElement("div");
    eBody.className = "drawer-body";
    eyeDrawer.firstElementChild.onclick = () => {
      ctx.ui.advEyeDrawerOpen = !ctx.ui.advEyeDrawerOpen;
      eyeDrawer.classList.toggle("is-closed", !ctx.ui.advEyeDrawerOpen);
      eyeDrawer.firstElementChild.lastElementChild.textContent = ctx.ui.advEyeDrawerOpen ? "−" : "+";
    };
    if (appState.params["ScleraColor"]) eBody.appendChild(UI.createColorRow(appState.params["ScleraColor"], "Sclera Tint", false));
    const advEyeGrid = document.createElement("div");
    advEyeGrid.className = "slider-grid-2";
    ["LimbalRing", "ScleraWear", "ScleraVeins"].forEach((pn) => {
      if (appState.params[pn]) advEyeGrid.appendChild(UI.createSlider(appState.params[pn], null, null, "pct").wrap);
    });
    eBody.appendChild(advEyeGrid);
    eyeDrawer.appendChild(eBody);
    container.appendChild(eyeDrawer);
  }

  // ---- TAB 5: OUTFIT ----
  Tabs.renderOutfitTab = function (container, ctx) {
    const appState = ctx.state;
    const curLoadout = detectOutfitLoadout(appState);

    const prevSec = document.createElement("div");
    prevSec.className = "section";
    prevSec.innerHTML = `<div class="section-head"><span class="section-label">Attire Preview</span></div>`;
    const prevGrid = document.createElement("div");
    prevGrid.className = "btn-grid cols-3";
    const prevBtns = [];
    [
      { id: "full",    label: "Full Set" },
      { id: "no_hood", label: "No Hood" },
      { id: "undress", label: "Base Body" }
    ].forEach((pr) => {
      const b = document.createElement("button");
      b.type = "button";
      b.className = "m-btn" + (curLoadout === pr.id ? " active" : "");
      b.textContent = pr.label;
      b.onclick = async () => {
        const full = await Core.callBridge("applyoutfitpreset", pr.id);
        if (full && full.ready) { ctx.setState(full); ctx.renderBody(); }
      };
      prevGrid.appendChild(b);
      prevBtns.push({ id: pr.id, el: b });
    });
    prevSec.appendChild(prevGrid);
    container.appendChild(prevSec);

    const syncLoadoutPills = () => {
      const cur = detectOutfitLoadout(ctx.state);
      prevBtns.forEach(({ id, el }) => el.classList.toggle("active", id === cur));
    };

    const slotsSec = document.createElement("div");
    slotsSec.className = "section";
    slotsSec.innerHTML = `<div class="section-head"><span class="section-label">Garments</span></div>`;
    Data.OUTFIT_SLOTS.forEach((s) => {
      const p = appState.params[s.param];
      if (p) slotsSec.appendChild(UI.createCyclerRow(p, s.label, syncLoadoutPills));
    });
    container.appendChild(slotsSec);

    const dyeStrP = appState.params["DyeStrength"];
    const dyeP1 = appState.params["DyePrimaryRGB"];
    const dyeP2 = appState.params["DyeSecondaryRGB"];
    const dyeP3 = appState.params["DyeAccentRGB"];
    if (dyeStrP && dyeP1) {
      const drawer = document.createElement("div");
      drawer.className = "drawer" + (ctx.ui.dyeDrawerOpen ? "" : " is-closed");
      drawer.innerHTML = `<div class="drawer-head"><span>Outfit Dye · ${Math.round((dyeStrP.value || 0) * 100)}%</span><span>${ctx.ui.dyeDrawerOpen ? "−" : "+"}</span></div>`;
      const dBody = document.createElement("div");
      dBody.className = "drawer-body";
      drawer.firstElementChild.onclick = () => {
        ctx.ui.dyeDrawerOpen = !ctx.ui.dyeDrawerOpen;
        drawer.classList.toggle("is-closed", !ctx.ui.dyeDrawerOpen);
        drawer.firstElementChild.lastElementChild.textContent = ctx.ui.dyeDrawerOpen ? "−" : "+";
      };

      dBody.appendChild(UI.createPresetDropdown({
        label: "Palette",
        items: Data.DYE_PRESETS,
        currentId: detectDyePreset(appState),
        customLabel: "Custom Dye",
        onSelect: async (dp) => {
          const [r1, g1, b1] = Core.hexToRgba01(dp.c1);
          const [r2, g2, b2] = Core.hexToRgba01(dp.c2);
          const [r3, g3, b3] = Core.hexToRgba01(dp.c3);
          const full = await Core.callBridge("applydyepreset", dp.s, r1, g1, b1, r2, g2, b2, r3, g3, b3);
          if (full && full.ready) { ctx.setState(full); ctx.renderBody(); }
        }
      }));

      const strSl = UI.createSlider(dyeStrP, "Dye Intensity", (_res, v) => {
        drawer.firstElementChild.firstElementChild.textContent = `Outfit Dye · ${Math.round(v * 100)}%`;
      }, "pct");
      dBody.appendChild(strSl.wrap);

      const pickRow = document.createElement("div");
      pickRow.className = "dye-pick-row";
      [
        { p: dyeP1, lbl: "Primary" },
        { p: dyeP2, lbl: "Sash" },
        { p: dyeP3, lbl: "Accent" }
      ].forEach((item) => {
        if (!item.p) return;
        const box = document.createElement("label");
        box.className = "dye-pick-box";
        const inp = document.createElement("input");
        inp.type = "color";
        inp.className = "murim-color";
        inp.value = item.p.hex || "#ffffff";
        inp.oninput = async () => {
          item.p.hex = inp.value;
          const [r, g, b, a] = Core.hexToRgba01(inp.value);
          await Core.callBridge("setcolorparam", item.p.name, r, g, b, a);
          if ((dyeStrP.value || 0) < 0.05) {
            dyeStrP.value = 1.0;
            strSl.input.value = "1"; strSl.val.textContent = "100%"; Core.updateSliderTrackBg(strSl.input);
            drawer.firstElementChild.firstElementChild.textContent = "Outfit Dye · 100%";
            await Core.callBridge("setfloatparam", "DyeStrength", 1.0);
          }
        };
        box.appendChild(inp);
        const sp = document.createElement("span");
        sp.textContent = item.lbl;
        box.appendChild(sp);
        pickRow.appendChild(box);
      });
      dBody.appendChild(pickRow);
      drawer.appendChild(dBody);
      container.appendChild(drawer);
    }
  };

  global.MurimCreatorTabs = Tabs;
})(window);
