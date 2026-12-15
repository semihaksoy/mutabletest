/* ============================================================================
   MurimSim — NPC Forge Studio Mode (Paket 3 Deterministic Generator + Dev Tools)
   ============================================================================ */

(function (global) {
  "use strict";

  const Core = global.MurimCore;
  const UI = global.MurimControls;
  const Data = global.MurimCreatorData;
  const NpcForge = {};

  NpcForge.render = function (container, ctx) {
    const appState = ctx.state;
    const cfg = ctx.npc;

    // 1. Regional & Archetype Deterministic Generator
    const genSec = document.createElement("div");
    genSec.className = "section";
    genSec.innerHTML = `<div class="section-head"><span class="section-label">NPC Generator</span><span class="pill-badge">Seeded C++</span></div>`;

    const gRow = document.createElement("div");
    gRow.className = "btn-grid cols-3";
    ["Any", "Male", "Female"].forEach((g) => {
      const b = document.createElement("button");
      b.type = "button";
      b.className = "m-btn" + (cfg.gender === g ? " active" : "");
      b.textContent = g === "Any" ? "Any Gender" : g;
      b.onclick = () => { cfg.gender = g; ctx.renderBody(); };
      gRow.appendChild(b);
    });
    genSec.appendChild(gRow);

    genSec.appendChild(UI.createPresetDropdown({
      label: "Murim Region",
      items: Data.NPC_REGIONS,
      currentId: cfg.region,
      onSelect: async (it) => { cfg.region = it.id; ctx.renderBody(); }
    }));

    const archLbl = document.createElement("div");
    archLbl.className = "cycler-name";
    archLbl.textContent = "Archetype";
    genSec.appendChild(archLbl);

    const archGrid = document.createElement("div");
    archGrid.className = "btn-grid cols-3";
    Data.NPC_ARCHETYPES.forEach((a) => {
      const b = document.createElement("button");
      b.type = "button";
      b.className = "m-btn" + (cfg.archetype === a.id ? " active" : "");
      b.textContent = a.label;
      b.onclick = () => { cfg.archetype = a.id; ctx.renderBody(); };
      archGrid.appendChild(b);
    });
    genSec.appendChild(archGrid);

    const cWrap = document.createElement("div");
    cWrap.className = "slider-item";
    cWrap.innerHTML = `
      <div class="slider-head">
        <span class="slider-name">Feature Variation</span>
        <span class="slider-val" id="chaosVal">${cfg.chaos.toFixed(2)}×</span>
      </div>`;
    const cInp = document.createElement("input");
    cInp.type = "range"; cInp.className = "murim-range";
    cInp.min = "0.25"; cInp.max = "1.50"; cInp.step = "0.05";
    cInp.value = String(cfg.chaos);
    Core.updateSliderTrackBg(cInp);
    cInp.oninput = () => {
      cfg.chaos = parseFloat(cInp.value);
      cWrap.querySelector("#chaosVal").textContent = `${cfg.chaos.toFixed(2)}×`;
      Core.updateSliderTrackBg(cInp);
    };
    cWrap.appendChild(cInp);
    genSec.appendChild(cWrap);

    const seedMeta = document.createElement("div");
    seedMeta.className = "cycler-meta";
    seedMeta.innerHTML = `<span class="cycler-name">Deterministic Seed</span><span class="cycler-idx">Same seed = exact NPC</span>`;
    genSec.appendChild(seedMeta);

    const seedRow = document.createElement("div");
    seedRow.className = "seed-row";
    const seedInp = document.createElement("input");
    seedInp.type = "number";
    seedInp.className = "seed-input";
    seedInp.value = String(cfg.seed);
    seedInp.onchange = () => {
      const parsed = parseInt(seedInp.value, 10);
      if (!Number.isNaN(parsed)) cfg.seed = Math.max(1, parsed);
    };
    const btnApplySeed = document.createElement("button");
    btnApplySeed.type = "button";
    btnApplySeed.className = "m-btn";
    btnApplySeed.textContent = "Apply";
    btnApplySeed.onclick = () => ctx.runNpcGeneration(parseInt(seedInp.value, 10));

    const btnNextSeed = document.createElement("button");
    btnNextSeed.type = "button";
    btnNextSeed.className = "m-btn jade";
    btnNextSeed.textContent = "Next Roll";
    btnNextSeed.onclick = () => ctx.runNpcGeneration(Math.floor(1000 + Math.random() * 98999));

    seedRow.appendChild(seedInp);
    seedRow.appendChild(btnApplySeed);
    seedRow.appendChild(btnNextSeed);
    genSec.appendChild(seedRow);

    genSec.appendChild(UI.createToggleRow(
      "Randomize Outfit & Dye",
      "Keep off to inspect body, skin & tattoos",
      cfg.includeOutfit,
      () => { cfg.includeOutfit = !cfg.includeOutfit; ctx.renderBody(); }
    ));
    container.appendChild(genSec);

    // 2. Quick 1-Click Archetype Spot-Check Strip
    const qSec = document.createElement("div");
    qSec.className = "section";
    qSec.innerHTML = `<div class="section-head"><span class="section-label">Quick Archetype Roll</span></div>`;
    const qGrid = document.createElement("div");
    qGrid.className = "btn-grid cols-4";
    [
      { lbl: "Disciple",  arch: "SectDisciple"  },
      { lbl: "Brute",     arch: "IronBodyBrute" },
      { lbl: "Assassin",  arch: "SwiftAssassin" },
      { lbl: "Elder 75+", arch: "AgedElder"     }
    ].forEach((q) => {
      const b = document.createElement("button");
      b.type = "button";
      b.className = "m-btn";
      b.textContent = q.lbl;
      b.onclick = () => {
        cfg.archetype = q.arch;
        ctx.runNpcGeneration(Math.floor(1000 + Math.random() * 98999));
      };
      qGrid.appendChild(b);
    });
    qSec.appendChild(qGrid);
    container.appendChild(qSec);

    // 3. Live Generated DNA Telemetry Card
    const dna = appState && appState.lastDna ? appState.lastDna : null;
    if (dna) {
      const card = document.createElement("div");
      card.className = "dna-card";
      const heritageTxt = dna.secondaryHeritage
        ? `${dna.primaryHeritage} (${Math.round(dna.primaryWeight * 100)}%) + ${dna.secondaryHeritage}`
        : `${dna.primaryHeritage} (${Math.round(dna.primaryWeight * 100)}%)`;
      const regLabel = Data.SHORT_REGION_LABELS[dna.region] || dna.region;
      const archLabel = Data.SHORT_ARCH_LABELS[dna.archetype] || dna.archetype;
      card.innerHTML = `
        <div class="dna-header">
          <span class="dna-title">Active DNA · #${dna.seed}</span>
          <span class="pill-badge ${dna.invariantsPassed ? "pass" : "fail"}">${dna.invariantsPassed ? "VALID" : "CHECK"}</span>
        </div>
        <div class="dna-grid">
          <div class="dna-kv"><span class="dna-k">Region</span><span class="dna-v">${regLabel}</span></div>
          <div class="dna-kv"><span class="dna-k">Archetype</span><span class="dna-v">${archLabel}</span></div>
          <div class="dna-kv"><span class="dna-k">Gender</span><span class="dna-v">${dna.gender}</span></div>
          <div class="dna-kv"><span class="dna-k">Height</span><span class="dna-v">${Math.round(dna.heightCm)} cm</span></div>
          <div class="dna-kv"><span class="dna-k">Age</span><span class="dna-v">${dna.ageStage} (${Math.round(dna.ageWeight * 100)}%)</span></div>
          <div class="dna-kv"><span class="dna-k">Iris / Comp</span><span class="dna-v">#${dna.irisStyle + 1} / #${dna.complexionIndex + 1}</span></div>
        </div>
        <div class="dna-kv"><span class="dna-k">Heritage</span><span class="dna-v">${heritageTxt}</span></div>
        <div class="dna-kv"><span class="dna-k">Hair</span><span class="dna-v">${Core.formatOptionName(dna.hairStyle)}</span></div>`;
      container.appendChild(card);
    }

    // 4. Dev Inspector Drawer A: Active Body Morph Weights
    const phys = appState.physique || { fat: 0.5, muscle: 0, weights: {} };
    const w = phys.weights || {};
    const morphDrawer = document.createElement("div");
    morphDrawer.className = "drawer" + (ctx.ui.devMorphDrawerOpen ? "" : " is-closed");
    morphDrawer.innerHTML = `
      <div class="drawer-head"><span>Body Morph Weights (Dev)</span><span>${ctx.ui.devMorphDrawerOpen ? "−" : "+"}</span></div>
      <div class="drawer-body"></div>`;
    morphDrawer.firstElementChild.onclick = () => {
      ctx.ui.devMorphDrawerOpen = !ctx.ui.devMorphDrawerOpen;
      morphDrawer.classList.toggle("is-closed", !ctx.ui.devMorphDrawerOpen);
      morphDrawer.firstElementChild.lastElementChild.textContent = ctx.ui.devMorphDrawerOpen ? "−" : "+";
    };
    const mRows = [
      ["Skinny",     w.skinny || 0,    1.0],
      ["Heroic",     w.heroic || 0,    1.0],
      ["Fat",        w.fat || 0,       1.0],
      ["Bulky",      w.bulky || 0,     1.0],
      ["MuscleDef",  w.muscleDef || 0, 1.0],
      ["Face Fat",   w.faceFat || 0,   1.0],
      ["Face Gaunt", w.faceGaunt || 0, 1.8]
    ];
    morphDrawer.lastElementChild.innerHTML = mRows.map(([k, v, sc]) => `
      <div class="morph-bar-row">
        <span style="color:var(--text-secondary)">${k}</span>
        <div class="morph-bar-track"><div class="morph-bar-fill" style="width:${Math.min(100, (Math.abs(v) / sc) * 100).toFixed(1)}%"></div></div>
        <span class="slider-val">${v.toFixed(2)}</span>
      </div>`).join("");
    container.appendChild(morphDrawer);

    // 5. Dev Inspector Drawer B: 45 Heritage & Scan Genetics
    const faceStateObj = (appState.states || []).find((s) => s.name === "Face Shape");
    const advParams = ((faceStateObj && faceStateObj.params) || [])
      .filter((pn) => pn.startsWith("SubId_") || pn.startsWith("Scan_") || pn === "Face_Layer1_Mix")
      .map((pn) => appState.params[pn])
      .filter(Boolean);

    const genDrawer = document.createElement("div");
    genDrawer.className = "drawer" + (ctx.ui.devGeneticsDrawerOpen ? "" : " is-closed");
    genDrawer.innerHTML = `<div class="drawer-head"><span>Heritage &amp; Scan Genetics (${advParams.length})</span><span>${ctx.ui.devGeneticsDrawerOpen ? "−" : "+"}</span></div>`;
    const gBody = document.createElement("div");
    gBody.className = "drawer-body";
    genDrawer.firstElementChild.onclick = () => {
      ctx.ui.devGeneticsDrawerOpen = !ctx.ui.devGeneticsDrawerOpen;
      genDrawer.classList.toggle("is-closed", !ctx.ui.devGeneticsDrawerOpen);
      genDrawer.firstElementChild.lastElementChild.textContent = ctx.ui.devGeneticsDrawerOpen ? "−" : "+";
    };

    const search = document.createElement("input");
    search.type = "text";
    search.className = "search-box";
    search.placeholder = "Filter blends (Steppe, EARef, Scan)...";
    search.value = ctx.ui.devGeneticsSearch;
    search.oninput = () => {
      ctx.ui.devGeneticsSearch = search.value.trim().toLowerCase();
      ctx.renderBody();
      const again = container.querySelector(".search-box");
      if (again) { again.focus(); again.selectionStart = again.selectionEnd = again.value.length; }
    };
    gBody.appendChild(search);

    const sGrid = document.createElement("div");
    sGrid.className = "slider-grid-2";
    advParams
      .filter((p) => !ctx.ui.devGeneticsSearch || p.name.toLowerCase().includes(ctx.ui.devGeneticsSearch))
      .forEach((p) => {
        const cleanLbl = p.name.replace(/^SubId_/, "").replace(/^Scan_/, "Scan ").replace(/_/g, " ");
        sGrid.appendChild(UI.createSlider(p, cleanLbl, null, "float").wrap);
      });
    gBody.appendChild(sGrid);
    genDrawer.appendChild(gBody);
    container.appendChild(genDrawer);

    // 6. Dev Inspector Drawer C: DNA JSON Snapshot
    if (dna) {
      const jsonDrawer = document.createElement("div");
      jsonDrawer.className = "drawer" + (ctx.ui.devDnaJsonDrawerOpen ? "" : " is-closed");
      jsonDrawer.innerHTML = `<div class="drawer-head"><span>DNA Telemetry JSON</span><span>${ctx.ui.devDnaJsonDrawerOpen ? "−" : "+"}</span></div>`;
      const jBody = document.createElement("div");
      jBody.className = "drawer-body";
      jsonDrawer.firstElementChild.onclick = () => {
        ctx.ui.devDnaJsonDrawerOpen = !ctx.ui.devDnaJsonDrawerOpen;
        jsonDrawer.classList.toggle("is-closed", !ctx.ui.devDnaJsonDrawerOpen);
        jsonDrawer.firstElementChild.lastElementChild.textContent = ctx.ui.devDnaJsonDrawerOpen ? "−" : "+";
      };
      const pre = document.createElement("pre");
      pre.className = "code-box";
      pre.textContent = JSON.stringify(dna, null, 2);
      jBody.appendChild(pre);
      jsonDrawer.appendChild(jBody);
      container.appendChild(jsonDrawer);
    }
  };

  global.MurimNpcForge = NpcForge;
})(window);
