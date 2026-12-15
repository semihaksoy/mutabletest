/* ============================================================================
   MurimSim — Creator Tabs: Skin Details (Tattoos/Makeup) and Outfit & Dye
   ============================================================================ */

(function (global) {
  "use strict";

  const Core = global.MurimCore;
  const UI = global.MurimControls;
  const Data = global.MurimCreatorData;
  const Tabs = global.MurimCreatorTabs;
  const H = Tabs._helpers;

  Tabs._renderSkinDetailsSub = function (container, ctx, isFem) {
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
      const activeMk = H.detectMakeupPreset(appState);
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
  };

  // ---- TAB 5: OUTFIT ----
  Tabs.renderOutfitTab = function (container, ctx) {
    const appState = ctx.state;
    const curLoadout = H.detectOutfitLoadout(appState);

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
      const cur = H.detectOutfitLoadout(ctx.state);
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
        currentId: H.detectDyePreset(appState),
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
})(window);
