/* Full-width Catalog Grid & clickable Status KPI bar with live running badges.
   Exports: global.PipelineCatalogView */

(function (global) {
  "use strict";

  const KIND_TITLES = {
    all: "All Project Assets",
    outfit: "Outfit Sets (5-Part Modular)",
    groom: "Grooms, Hair & Facial Hair",
    animation: "Animations & Mocap",
  };

  const STATE_LABELS = {
    pass: "Ready",
    stale: "Needs Rebuild",
    fail: "Failed",
    todo: "In Progress",
  };

  function el(tag, cls, text) {
    const n = document.createElement(tag);
    if (cls) n.className = cls;
    if (text !== undefined) n.textContent = text;
    return n;
  }

  function updateSidebarCounts(assets) {
    const byKind = { outfit: 0, groom: 0, animation: 0 };
    for (const a of assets) if (byKind[a.kind] !== undefined) byKind[a.kind]++;
    document.getElementById("cntAll").textContent = String(assets.length);
    document.getElementById("cntOutfit").textContent = String(byKind.outfit);
    document.getElementById("cntGroom").textContent = String(byKind.groom);
    document.getElementById("cntAnimation").textContent = String(byKind.animation);
  }

  function filterByKindAndSearch(state) {
    return state.assets.filter((a) => {
      if (state.filterKind !== "all" && a.kind !== state.filterKind) return false;
      if (state.searchQuery) {
        const q = state.searchQuery.toLowerCase();
        const hit = a.name.toLowerCase().includes(q)
          || a.category.toLowerCase().includes(q)
          || (a.tags || []).some((t) => t.toLowerCase().includes(q));
        if (!hit) return false;
      }
      return true;
    });
  }

  function renderKpiStrip(scopedAssets, activeState, onFilterState) {
    const counts = { all: scopedAssets.length, pass: 0, stale: 0, todo: 0, fail: 0 };
    for (const a of scopedAssets) {
      if (counts[a.overall_state] !== undefined) counts[a.overall_state]++;
    }

    const specs = [
      ["all", "Total in View", ""],
      ["pass", "Ready", "pass"],
      ["stale", "Needs Rebuild", "stale"],
      ["todo", "In Progress", ""],
      ["fail", "Failed QA", "fail"],
    ];

    const strip = el("div", "kpi-strip");
    for (const [key, label, valCls] of specs) {
      const card = el("div", `kpi-card${activeState === key ? " active" : ""}`);
      card.dataset.kpiState = key;
      card.onclick = () => onFilterState(key);
      card.appendChild(el("span", "kpi-label", label));
      card.appendChild(el("span", `kpi-val ${valCls}`, String(counts[key])));
      strip.appendChild(card);
    }
    return strip;
  }

  function render(state, handlers) {
    const Icons = global.PipelineIcons;
    updateSidebarCounts(state.assets);

    const topLeft = document.getElementById("topbarContext");
    topLeft.innerHTML = "";
    topLeft.appendChild(el("span", "breadcrumb-title", KIND_TITLES[state.filterKind] || "Assets"));

    const canvas = document.getElementById("mainCanvas");
    canvas.innerHTML = "";

    const scoped = filterByKindAndSearch(state);
    canvas.appendChild(renderKpiStrip(scoped, state.filterState, handlers.onFilterState));

    const visible = state.filterState === "all"
      ? scoped
      : scoped.filter((a) => a.overall_state === state.filterState);

    if (!visible.length) {
      const empty = el("div", "panel");
      empty.appendChild(el("div", "detail-desc", "No assets match this status filter. Click 'Total in View' above to see all items in this category."));
      canvas.appendChild(empty);
      return;
    }

    const runningByAsset = {};
    for (const j of state.jobs || []) {
      if (j.status === "running" && j.asset_id && !runningByAsset[j.asset_id]) {
        runningByAsset[j.asset_id] = j;
      }
    }

    const grid = el("div", "catalog-grid");
    for (const asset of visible) {
      const runJob = runningByAsset[asset.id] || null;
      const card = el("div", `catalog-card${runJob ? " is-running" : ""}`);
      card.dataset.assetId = asset.id;
      card.onclick = () => handlers.onOpenAsset(asset.id);

      const thumb = el("div", "catalog-thumb");
      thumb.appendChild(el("span", "badge badge-muted catalog-kind-tag", asset.kind));
      if (runJob) {
        const rb = el("span", "badge badge-running badge-with-ico catalog-thumb-badge");
        rb.appendChild(Icons.createIcon("spinner", "spin"));
        rb.appendChild(el("span", "", "Running"));
        thumb.appendChild(rb);
      } else {
        thumb.appendChild(el("span", `badge badge-${asset.overall_state} catalog-thumb-badge`, STATE_LABELS[asset.overall_state] || asset.overall_state));
      }

      if (asset.thumbnail_rel) {
        const img = document.createElement("img");
        img.src = global.PipelineApi.fileUrl(asset.thumbnail_rel, state.cacheToken);
        img.alt = asset.name;
        img.loading = "lazy";
        thumb.appendChild(img);
      } else {
        const ph = el("div", "catalog-thumb-placeholder");
        const phIco = asset.kind === "groom" ? "groom" : (asset.kind === "animation" ? "motion" : "outfit");
        ph.appendChild(Icons.createIcon(phIco));
        ph.appendChild(el("span", "", "NO CONCEPT ART YET"));
        thumb.appendChild(ph);
      }
      card.appendChild(thumb);

      const body = el("div", "catalog-body");
      body.appendChild(el("div", "catalog-title", asset.name));
      body.appendChild(el("div", "catalog-sub", `${asset.category || asset.kind} • ${asset.progress_pct}% Complete`));

      const pips = el("div", "stage-dots");
      for (const st of asset.stages || []) {
        if (st.state === "na") continue;
        const isStageRun = runJob && st.action_id && runJob.action_id === st.action_id;
        const pip = el("span", `stage-pip ${isStageRun ? "stale" : st.state}`);
        pip.title = `${st.label}: ${isStageRun ? "Running..." : st.detail}`;
        pips.appendChild(pip);
      }
      body.appendChild(pips);

      body.appendChild(el("div", "catalog-hint", runJob ? `Running now: ${runJob.label}` : (asset.next_action_hint || "")));

      const foot = el("div", "catalog-foot");
      const gStr = [asset.genders.male ? "Male" : "", asset.genders.female ? "Female" : ""].filter(Boolean).join(" + ");
      foot.appendChild(el("span", "", gStr || asset.kind));
      foot.appendChild(el("span", "", `${asset.counts.source || 0} src • ${asset.counts.ue_assets || 0} UE5 →`));
      body.appendChild(foot);

      card.appendChild(body);
      grid.appendChild(card);
    }
    canvas.appendChild(grid);
  }

  global.PipelineCatalogView = { render, updateSidebarCounts, KIND_TITLES, STATE_LABELS };
})(window);
