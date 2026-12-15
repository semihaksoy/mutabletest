/* Bottom live job queue, streaming console drawer & topbar active-job pill.
   Exports: global.PipelineJobDrawer */

(function (global) {
  "use strict";

  function el(tag, cls, text) {
    const n = document.createElement(tag);
    if (cls) n.className = cls;
    if (text !== undefined) n.textContent = text;
    return n;
  }

  function stateToBadge(status) {
    if (status === "succeeded") return "pass";
    if (status === "failed") return "fail";
    if (status === "running") return "running";
    return "muted";
  }

  function openDrawer() {
    const dr = document.getElementById("jobDrawer");
    dr.classList.remove("hidden-idle", "collapsed");
  }

  function closeDrawer() {
    document.getElementById("jobDrawer").classList.add("hidden-idle");
  }

  function toggleDrawer() {
    const dr = document.getElementById("jobDrawer");
    if (dr.classList.contains("hidden-idle")) dr.classList.remove("hidden-idle", "collapsed");
    else dr.classList.add("hidden-idle");
  }

  function renderTopbarActivePill(runningJobs, onOpenJob) {
    const pill = document.getElementById("activeJobPill");
    const toggleBtn = document.getElementById("btnToggleJobs");
    const badge = document.getElementById("jobBadge");
    const Icons = global.PipelineIcons;

    if (runningJobs.length > 0) {
      const first = runningJobs[0];
      pill.classList.remove("hidden");
      pill.innerHTML = "";
      pill.appendChild(Icons.createIcon("spinner", "spin"));
      const txt = runningJobs.length > 1
        ? `${runningJobs.length} Running: ${first.label}`
        : `Running: ${first.label}`;
      pill.appendChild(el("span", "", txt));
      pill.onclick = () => onOpenJob(first.id);

      toggleBtn.classList.add("btn-jobs-active");
      badge.className = "badge badge-running";
      badge.textContent = `${runningJobs.length} live`;
    } else {
      pill.classList.add("hidden");
      pill.innerHTML = "";
      toggleBtn.classList.remove("btn-jobs-active");
      badge.className = "badge badge-muted";
    }
  }

  function render(state, onSelectJob, onOpenJob) {
    const Icons = global.PipelineIcons;
    const jobs = state.jobs || [];
    const runningJobs = jobs.filter((j) => j.status === "running");

    renderTopbarActivePill(runningJobs, onOpenJob || ((jid) => { onSelectJob(jid); openDrawer(); }));
    if (runningJobs.length === 0) {
      document.getElementById("jobBadge").textContent = String(jobs.length);
    }

    document.getElementById("drawerStatus").textContent = runningJobs.length
      ? `${runningJobs.length} job(s) running...`
      : (jobs.length ? `Last: ${jobs[0].label} (${jobs[0].status})` : "No jobs yet");

    const listEl = document.getElementById("jobList");
    listEl.innerHTML = "";
    if (!jobs.length) {
      listEl.appendChild(el("div", "job-empty", "No recent jobs. Run any pipeline stage or UE 5.9 Health Check to stream live logs here."));
    }
    for (const j of jobs) {
      const item = el("div", `job-item${j.id === state.activeJobId ? " active" : ""}`);
      item.onclick = () => onSelectJob(j.id);
      const top = el("div", "job-item-head");
      const nameWrap = el("span", "job-item-title");
      const isRun = j.status === "running";
      nameWrap.appendChild(Icons.createIcon(isRun ? "spinner" : Icons.actionIcon(j.action_id), isRun ? "spin" : Icons.actionTint(j.action_id)));
      nameWrap.appendChild(el("span", "", j.label));
      top.appendChild(nameWrap);
      top.appendChild(el("span", `badge badge-${stateToBadge(j.status)}`, isRun ? "live" : j.status));
      item.appendChild(top);
      item.appendChild(el("div", "part-counts", `${j.action_id} • ${j.asset_id || "global"}`));
      listEl.appendChild(item);
    }

    const active = jobs.find((j) => j.id === state.activeJobId) || jobs[0];
    const consoleEl = document.getElementById("jobConsole");
    if (active) {
      consoleEl.textContent = (active.logs || []).join("\n") || "Waiting for output...";
      consoleEl.scrollTop = consoleEl.scrollHeight;
    } else {
      consoleEl.textContent = "No jobs have run in this session yet.";
    }
  }

  global.PipelineJobDrawer = { render, openDrawer, closeDrawer, toggleDrawer };
})(window);
