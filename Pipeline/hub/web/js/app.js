/* Main Pipeline Hub frontend bootstrapper & Catalog <-> Studio Detail router.
   Exports: boots on DOMContentLoaded. */

(function (global) {
  "use strict";

  const Api = global.PipelineApi;
  const Store = global.PipelineStore;
  const Router = global.PipelineRouter;
  const Modals = global.PipelineModals;
  let refreshTimer = null;

  function routeSnapshot(st) {
    return {
      viewMode: st.viewMode,
      selectedId: st.selectedId,
      detailTab: st.detailTab,
      filterKind: st.filterKind,
      filterState: st.filterState,
      searchQuery: st.searchQuery,
      slotFilter: st.slotFilter,
    };
  }

  async function applyRoute(route, mode) {
    const st = Store.get();
    const merged = Object.assign(routeSnapshot(st), route);
    let detail = null;
    if (merged.viewMode === "detail" && merged.selectedId) {
      if (st.selectedDetail && st.selectedDetail.id === merged.selectedId) {
        detail = st.selectedDetail;
      } else {
        try {
          detail = await Api.getAsset(merged.selectedId);
        } catch (_err) {
          merged.viewMode = "catalog";
          merged.selectedId = null;
        }
      }
    }
    const searchEl = document.getElementById("searchInput");
    if (searchEl && searchEl.value !== (merged.searchQuery || "")) {
      searchEl.value = merged.searchQuery || "";
    }
    Store.set(Object.assign({}, merged, { selectedDetail: detail }), "nav");
    if (mode === "push") Router.push(merged, false);
    else if (mode === "replace") Router.push(merged, true);
  }

  async function refreshAll(preserveSelection, bootRoute) {
    const [cfg, listRes, jobsRes] = await Promise.all([
      Api.getConfig(),
      Api.listAssets(),
      Api.listJobs(),
    ]);
    const st = bootRoute ? Object.assign(routeSnapshot(Store.get()), bootRoute) : Store.get();
    let detail = null;
    let viewMode = "catalog";
    if ((preserveSelection || bootRoute) && st.viewMode === "detail" && st.selectedId) {
      if (listRes.items.some((a) => a.id === st.selectedId)) {
        detail = await Api.getAsset(st.selectedId);
        viewMode = "detail";
      }
    }
    const searchEl = document.getElementById("searchInput");
    if (bootRoute && searchEl) searchEl.value = st.searchQuery || "";
    const jobs = jobsRes.items || [];
    const runningJob = jobs.find((j) => j.status === "running");
    Store.set({
      config: cfg,
      assets: listRes.items,
      selectedId: detail ? detail.id : null,
      selectedDetail: detail,
      viewMode,
      detailTab: st.detailTab || "pipeline",
      filterKind: st.filterKind || "all",
      filterState: st.filterState || "all",
      searchQuery: st.searchQuery || "",
      slotFilter: st.slotFilter || "all",
      jobs,
      activeJobId: runningJob ? runningJob.id : Store.get().activeJobId,
      cacheToken: Date.now(),
    }, "refresh");
    if (bootRoute && runningJob) global.PipelineJobDrawer.openDrawer();
  }

  async function openAsset(id, initialTab, initialSlot) {
    await applyRoute({
      viewMode: "detail",
      selectedId: id,
      detailTab: initialTab || "pipeline",
      slotFilter: initialSlot || "all",
    }, "push");
  }

  async function runAction(assetId, actionId, params) {
    try {
      const job = await Api.runJob(assetId, actionId, params);
      Store.upsertJob(job);
      Store.set({ activeJobId: job.id }, "jobs");
      global.PipelineJobDrawer.openDrawer();
      Modals.toast(`Started: ${job.label}`);
    } catch (err) {
      Modals.toast(`Job error: ${err.message}`);
    }
  }

  function renderHeaderEnv(state) {
    const dot = document.getElementById("wsDot");
    dot.classList.toggle("online", state.wsOnline);
    document.getElementById("wsLabel").textContent = state.wsOnline ? "Live Watcher Active" : "Reconnecting...";
    if (!state.config) return;
    document.getElementById("projectNameSub").textContent = state.config.project_name;
    const pills = document.getElementById("toolPills");
    pills.innerHTML = "";
    const mk = (lbl, ok) => {
      const s = document.createElement("span");
      s.className = `badge badge-${ok ? "pass" : "fail"}`;
      s.textContent = lbl;
      pills.appendChild(s);
    };
    mk("Blender 5.2", state.config.blender_available);
    mk("UE 5.9", state.config.ue_editor_available);
  }

  function scheduleLiveRefresh() {
    clearTimeout(refreshTimer);
    refreshTimer = setTimeout(() => refreshAll(true).catch(console.error), 320);
  }

  function openJobLogs(jobId) {
    if (jobId) Store.set({ activeJobId: jobId }, "job_log");
    global.PipelineJobDrawer.openDrawer();
  }

  function renderAll(state, topic) {
    renderHeaderEnv(state);
    global.PipelineJobDrawer.render(state, (jid) => Store.set({ activeJobId: jid }, "job_log"), openJobLogs);
    if (topic === "job_log") return;

    // Sync sidebar active item
    document.querySelectorAll("#kindNav .nav-btn").forEach((b) => {
      b.classList.toggle("active", b.dataset.kind === state.filterKind);
    });

    if (state.viewMode === "detail" && state.selectedDetail) {
      global.PipelineCatalogView.updateSidebarCounts(state.assets);
      global.PipelineDetailView.render(state, {
        onBackToCatalog: () => applyRoute({ viewMode: "catalog", selectedId: null }, "push"),
        onOpenAsset: (id) => openAsset(id),
        onDetailTab: (tab) => applyRoute({ detailTab: tab }, "push"),
        onJumpToPart: (slot) => applyRoute({ detailTab: "parts", slotFilter: slot }, "push"),
        onSlotFilter: (slot) => applyRoute({ slotFilter: slot }, "push"),
        onOpenBlender: (p) => Api.openBlender(p).then(() => Modals.toast(`Opening in Blender: ${p}`)).catch((e) => Modals.toast(e.message)),
        onReveal: (p) => Api.revealPath(p).catch((e) => Modals.toast(e.message)),
        onUploadConcept: async (aid, file) => {
          await Api.uploadConcept(aid, file);
          Modals.toast(`Uploaded concept: ${file.name}`);
          await refreshAll(true);
        },
        onLightbox: Modals.openLightbox,
        onRunAction: runAction,
        onOpenLogs: openJobLogs,
      });
    } else {
      global.PipelineCatalogView.render(state, {
        onOpenAsset: (id) => openAsset(id),
        onFilterState: (stKey) => applyRoute({ viewMode: "catalog", filterState: stKey }, "push"),
      });
    }
  }

  function wireControls() {
    document.getElementById("brandHome").onclick = () => {
      applyRoute({ viewMode: "catalog", selectedId: null, filterKind: "all", filterState: "all", searchQuery: "" }, "push");
    };
    document.getElementById("kindNav").onclick = (e) => {
      const btn = e.target.closest("[data-kind]");
      if (!btn) return;
      // Clicking ANY workspace nav item ALWAYS switches the full main canvas to that category!
      applyRoute({ viewMode: "catalog", selectedId: null, filterKind: btn.dataset.kind, filterState: "all" }, "push");
    };
    document.getElementById("searchInput").oninput = (e) => {
      applyRoute({ viewMode: "catalog", selectedId: null, searchQuery: e.target.value }, "replace");
    };
    document.getElementById("btnRefresh").onclick = () => refreshAll(true).then(() => Modals.toast("Refreshed"));
    document.getElementById("btnToggleJobs").onclick = global.PipelineJobDrawer.toggleDrawer;
    document.getElementById("btnCloseDrawer").onclick = (e) => { e.stopPropagation(); global.PipelineJobDrawer.closeDrawer(); };
    document.getElementById("btnUeHealth").onclick = () => runAction("global", "ue5_health_check", {});

    Modals.wire(async (body) => {
      const res = await Api.createAsset(body);
      Modals.toast(`Created asset pack: ${res.id}`);
      await refreshAll(false);
      await openAsset(res.id, "concepts");
    });
  }

  function hydrateStaticIcons() {
    const Icons = global.PipelineIcons;
    document.querySelectorAll("[data-ico]").forEach((node) => {
      Icons.prependIcon(node, node.dataset.ico, "");
    });
  }

  document.addEventListener("DOMContentLoaded", () => {
    hydrateStaticIcons();
    wireControls();
    Store.subscribe(renderAll);
    const bootRoute = Router.init((route) => {
      applyRoute(route, "none").catch((e) => Modals.toast(`Nav error: ${e.message}`));
    });

    Api.connectWs(
      (msg) => {
        if (msg.type === "fs_changed" || msg.type === "asset_created") scheduleLiveRefresh();
        else if (msg.type === "job_started" || msg.type === "job_finished") {
          Store.upsertJob(msg.job);
          if (msg.type === "job_finished") {
            Modals.toast(`${msg.job.label}: ${msg.job.status.toUpperCase()}`);
            scheduleLiveRefresh();
          }
        } else if (msg.type === "job_log") {
          Store.appendJobLog(msg.job_id, msg.line);
        }
      },
      (online) => Store.set({ wsOnline: online }, "ws")
    );

    refreshAll(false, bootRoute).catch((e) => Modals.toast(`Boot error: ${e.message}`));
  });
})(window);
