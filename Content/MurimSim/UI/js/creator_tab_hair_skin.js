/* ============================================================================
   MurimSim — Creator Tabs: Hair and Skin (Tone & Age, Eyes)
   ============================================================================ */

(function (global) {
  "use strict";

  const Core = global.MurimCore;
  const UI = global.MurimControls;
  const Data = global.MurimCreatorData;
  const Tabs = global.MurimCreatorTabs;
  const H = Tabs._helpers;

  // ---- TAB 3: HAIR ----
  Tabs.renderHairTab = function (container, ctx) {
    const appState = ctx.state;
    const strip = H.createHeadgearStrip(ctx);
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
    const strip = H.createHeadgearStrip(ctx);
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
      Tabs._renderSkinDetailsSub(container, ctx, isFem);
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
})(window);
