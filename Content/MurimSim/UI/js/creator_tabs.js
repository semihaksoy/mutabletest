/* ============================================================================
   MurimSim — Character Creator Shared Detectors & Headgear Strip
   Tab renderers attach in creator_tab_body_face.js, creator_tab_hair_skin.js,
   and creator_tab_details_outfit.js.
   ============================================================================ */

(function (global) {
  "use strict";

  const Core = global.MurimCore;
  const Data = global.MurimCreatorData;
  const Tabs = global.MurimCreatorTabs || {};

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

  Tabs._helpers = {
    detectOutfitLoadout,
    detectPhysiquePreset,
    detectFaceArchetype,
    detectExpression,
    detectMakeupPreset,
    detectDyePreset,
    createHeadgearStrip
  };

  global.MurimCreatorTabs = Tabs;
})(window);
