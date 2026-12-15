/* ============================================================================
   MurimSim — Left Panel App Bootstrapper (Creator & NPC Forge Controller)
   ============================================================================ */

(function (global) {
  "use strict";

  const Core = global.MurimCore;
  const Data = global.MurimCreatorData;
  const Tabs = global.MurimCreatorTabs;
  const NpcForge = global.MurimNpcForge;

  Core.bindDropdownDismiss("contentBody");

  const ctx = {
    state: null,
    ui: {
      mode: "player",          // "player" | "npc"
      activeMainTab: "body",   // body | face | hair | skin | outfit
      skinSubTab: "complexion",// complexion | details | eyes
      faceSubTab: "preset",    // preset | sculpt | expression
      exprIntensity: 0.75,
      savedHeadOption: null,
      dyeDrawerOpen: false,
      advEyeDrawerOpen: false,
      advExprDrawerOpen: false,
      devMorphDrawerOpen: false,
      devGeneticsDrawerOpen: false,
      devDnaJsonDrawerOpen: false,
      devGeneticsSearch: ""
    },
    npc: {
      gender: "Any",
      region: "CentralPlains",
      archetype: "SectDisciple",
      seed: 1042,
      chaos: 1.0,
      includeOutfit: false
    },
    setState: (s) => { ctx.state = s; },
    renderBody: () => renderBody(),
    runNpcGeneration: (seed) => runNpcGeneration(seed)
  };

  function getCurrentMutableState() {
    if (ctx.ui.mode === "npc") return "Outfit";
    if (ctx.ui.activeMainTab === "face") {
      if (ctx.ui.faceSubTab === "sculpt") return "Face Sculpt";
      if (ctx.ui.faceSubTab === "expression") return "Expression";
      return "Face Shape";
    }
    const t = Data.MAIN_TABS.find((x) => x.id === ctx.ui.activeMainTab);
    return t ? t.state : "Body";
  }

  function syncIdentityBar() {
    const curG = (ctx.state && ctx.state.gender) || "Male";
    document.querySelectorAll("#genderSeg .gender-pill").forEach((btn) => {
      btn.classList.toggle("active", btn.dataset.gender === curG);
    });
  }

  function renderNavBar() {
    const nav = document.getElementById("navBar");
    nav.innerHTML = "";
    Data.MAIN_TABS.forEach((tab) => {
      const btn = document.createElement("button");
      btn.type = "button";
      btn.className = "nav-tab" + (tab.id === ctx.ui.activeMainTab ? " active" : "");
      btn.textContent = tab.label;
      btn.onclick = async () => {
        ctx.ui.activeMainTab = tab.id;
        renderChrome();
        renderBody();
        await Core.callBridge("switchstate", getCurrentMutableState());
      };
      nav.appendChild(btn);
    });
  }

  function renderChrome() {
    const isNpc = (ctx.ui.mode === "npc");
    document.getElementById("btnModePlayer").classList.toggle("active", !isNpc);
    document.getElementById("btnModeNpc").classList.toggle("active", isNpc);
    document.getElementById("identityBar").style.display = isNpc ? "none" : "flex";
    document.getElementById("navBar").style.display = isNpc ? "none" : "flex";

    const seal = document.getElementById("brandSeal");
    const title = document.getElementById("brandTitle");
    const sub = document.getElementById("activeTabSubtitle");
    const footer = document.getElementById("panelFooter");

    if (isNpc) {
      seal.textContent = "鑄";
      seal.style.background = "linear-gradient(135deg, #2b8a6b, #164839)";
      title.textContent = "NPC Forge Studio";
      sub.textContent = "7 Regions · 5 Archetypes · Seeded DNA";
      footer.innerHTML = `
        <div class="btn-grid cols-2">
          <button class="m-btn jade" id="btnFooterRollNpc" type="button" style="padding:8px 10px;">Generate NPC</button>
          <button class="m-btn" id="btnFooterEditInCreator" type="button" style="padding:8px 10px;">Fine-Tune</button>
        </div>`;
      footer.querySelector("#btnFooterRollNpc").onclick = () => runNpcGeneration(Math.floor(1000 + Math.random() * 98999));
      footer.querySelector("#btnFooterEditInCreator").onclick = () => setUiMode("player");
    } else {
      seal.textContent = "武";
      seal.style.background = "";
      title.textContent = "Character Creator";
      const cur = Data.MAIN_TABS.find((t) => t.id === ctx.ui.activeMainTab);
      sub.textContent = cur ? cur.sub : "";
      footer.innerHTML = `<button class="m-btn primary" id="btnConfirm" type="button">Confirm Character</button>`;
      footer.querySelector("#btnConfirm").onclick = () => Core.callBridge("confirmcharacter");
    }

    syncIdentityBar();
    renderNavBar();
  }

  function renderBody() {
    Core.closeDropdown();
    const body = document.getElementById("contentBody");
    body.innerHTML = "";
    if (!ctx.state || !ctx.state.ready) {
      body.innerHTML = `<div class="panel-subtitle">Waiting for character instance...</div>`;
      return;
    }
    if (ctx.ui.mode === "npc") {
      NpcForge.render(body, ctx);
      return;
    }
    if (ctx.ui.activeMainTab === "body") Tabs.renderBodyTab(body, ctx);
    else if (ctx.ui.activeMainTab === "face") Tabs.renderFaceTab(body, ctx);
    else if (ctx.ui.activeMainTab === "hair") Tabs.renderHairTab(body, ctx);
    else if (ctx.ui.activeMainTab === "skin") Tabs.renderSkinTab(body, ctx);
    else if (ctx.ui.activeMainTab === "outfit") Tabs.renderOutfitTab(body, ctx);
  }

  function setUiMode(mode) {
    ctx.ui.mode = (mode === "npc") ? "npc" : "player";
    renderChrome();
    renderBody();
  }

  async function runNpcGeneration(overrideSeed) {
    if (typeof overrideSeed === "number" && !Number.isNaN(overrideSeed)) {
      ctx.npc.seed = Math.max(1, Math.floor(overrideSeed));
    }
    const full = await Core.callBridge(
      "generaterandomnpc",
      ctx.npc.region,
      ctx.npc.archetype,
      ctx.npc.gender,
      ctx.npc.seed,
      ctx.npc.chaos,
      ctx.npc.includeOutfit
    );
    if (full && full.ready) {
      ctx.state = full;
      syncIdentityBar();
      renderBody();
    }
  }

  function setCollapsed(isCol, notifyCpp) {
    if (isCol) Core.closeDropdown();
    document.body.classList.toggle("is-collapsed", isCol);
    if (notifyCpp) Core.callBridge("setleftpanelcollapsed", isCol);
  }

  // ---- Wire Static Shell Controls ----
  document.getElementById("btnModePlayer").onclick = () => setUiMode("player");
  document.getElementById("btnModeNpc").onclick    = () => setUiMode("npc");
  document.getElementById("btnCollapseLeft").onclick = () => setCollapsed(true, true);
  document.getElementById("collapsedDock").onclick   = () => setCollapsed(false, true);

  document.querySelectorAll("#genderSeg .gender-pill").forEach((btn) => {
    btn.onclick = async () => {
      const g = btn.dataset.gender;
      if (!ctx.state || ctx.state.gender === g) return;
      btn.disabled = true;
      const full = await Core.callBridge("setgender", g);
      if (full && full.ready) { ctx.state = full; renderChrome(); renderBody(); }
      btn.disabled = false;
    };
  });

  document.getElementById("btnQuickRoll").onclick = async () => {
    const full = await Core.callBridge("quickplayerrandomize");
    if (full && full.ready) { ctx.state = full; renderChrome(); renderBody(); }
  };

  document.getElementById("btnResetTab").onclick = async () => {
    if (ctx.ui.mode === "npc") {
      const full = await Core.callBridge("resetallparams");
      if (full && full.ready) { ctx.state = full; renderChrome(); renderBody(); }
      return;
    }
    const full = await Core.callBridge("resetstateparams", getCurrentMutableState());
    if (full && full.ready) { ctx.state = full; renderChrome(); renderBody(); }
  };

  global.onMurimCollapseSync = (leftCol) => setCollapsed(!!leftCol, false);

  // Automation / QA Inspection Hooks
  global.murimUI = {
    setMode: (m) => setUiMode(m),
    setTab: async (tabId, subId) => {
      ctx.ui.mode = "player";
      ctx.ui.activeMainTab = tabId;
      if (tabId === "skin" && subId) ctx.ui.skinSubTab = subId;
      if (tabId === "face" && subId) ctx.ui.faceSubTab = subId;
      renderChrome();
      renderBody();
      await Core.callBridge("switchstate", getCurrentMutableState());
    },
    setGender: async (g) => {
      const full = await Core.callBridge("setgender", g);
      if (full && full.ready) { ctx.state = full; renderChrome(); renderBody(); }
    },
    generateNpc: async (region, arch, gender, seed, chaos, outfit) => {
      ctx.npc.region = region || ctx.npc.region;
      ctx.npc.archetype = arch || ctx.npc.archetype;
      ctx.npc.gender = gender || ctx.npc.gender;
      ctx.npc.chaos = typeof chaos === "number" ? chaos : ctx.npc.chaos;
      ctx.npc.includeOutfit = !!outfit;
      await runNpcGeneration(typeof seed === "number" ? seed : ctx.npc.seed);
    },
    refresh: async () => {
      const data = await Core.callBridge("getfullstatejson");
      if (data && data.ready) { ctx.state = data; renderChrome(); renderBody(); }
    }
  };

  async function boot() {
    for (let i = 0; i < 60; i++) {
      const data = await Core.callBridge("getfullstatejson");
      if (data && data.ready && data.params && Object.keys(data.params).length > 20) {
        ctx.state = data;
        renderChrome();
        renderBody();
        return;
      }
      await new Promise((r) => setTimeout(r, 200));
    }
  }

  boot();
})(window);
