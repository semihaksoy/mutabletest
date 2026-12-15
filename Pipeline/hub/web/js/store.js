/* Central reactive state store for Murim Pipeline Hub (Catalog <-> Detail routing).
   Exports: global.PipelineStore */

(function (global) {
  "use strict";

  const state = {
    config: null,
    assets: [],
    viewMode: "catalog",     // "catalog" | "detail"
    detailTab: "pipeline",   // "pipeline" | "parts" | "concepts" | "qa"
    selectedId: null,
    selectedDetail: null,
    filterKind: "all",
    filterState: "all",
    searchQuery: "",
    slotFilter: "all",
    jobs: [],
    activeJobId: null,
    drawerOpen: false,
    wsOnline: false,
    cacheToken: Date.now(),
  };

  const listeners = new Set();

  function notify(topic) {
    for (const fn of listeners) {
      try { fn(state, topic); } catch (err) { console.error(err); }
    }
  }

  global.PipelineStore = {
    get: () => state,
    subscribe(fn) {
      listeners.add(fn);
      return () => listeners.delete(fn);
    },
    set(patch, topic) {
      Object.assign(state, patch);
      notify(topic || "state");
    },
    upsertJob(job) {
      const idx = state.jobs.findIndex((j) => j.id === job.id);
      if (idx >= 0) state.jobs[idx] = job;
      else state.jobs.unshift(job);
      if (!state.activeJobId) state.activeJobId = job.id;
      notify("jobs");
    },
    appendJobLog(jobId, line) {
      const job = state.jobs.find((j) => j.id === jobId);
      if (!job) return;
      job.logs.push(line);
      if (job.logs.length > 400) job.logs.shift();
      notify("job_log");
    },
  };
})(window);
