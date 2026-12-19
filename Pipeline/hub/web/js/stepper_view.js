/* Connected visual Blender -> UE5 -> QA flow stepper with crisp 1-line SVG buttons & live running state.
   Exports: global.PipelineStepperView */

(function (global) {
  "use strict";

  const DOMAIN_LABELS = {
    concept: "Concept",
    blender: "Blender",
    ue5: "UE 5.9",
    qa: "QA Gate",
    mocap: "Mocap",
  };

  const STAGE_BTN_LABELS = {
    transfer_male_to_female: "M→F Transfer",
    generate_dye_tintmask: "Gen TintMask",
    generate_bvh_masks: "Gen Masks",
    generate_clip_volumes: "Build ClipVol",
    register_outfit_child_co: "Register CO",
    reimport_masks_ue5: "Re-Import CO",
    run_mask_qa_48: "48-Case QA",
    run_cloth_qa_ue5: "Cloth & LOD QA",
    run_haircard_qa: "AAA Gate QA",
  };

  function el(tag, cls, text) {
    const n = document.createElement(tag);
    if (cls) n.className = cls;
    if (text !== undefined) n.textContent = text;
    return n;
  }

  function findRunningJob(jobs, assetId, actionId, labelToken) {
    if (!actionId) return null;
    return (jobs || []).find((j) => {
      if (j.status !== "running" || j.asset_id !== assetId || j.action_id !== actionId) return false;
      if (labelToken && !(j.label || "").toLowerCase().includes(labelToken)) return false;
      return true;
    }) || null;
  }

  function renderFlowPanel(detail, jobs, onRunAction, onOpenLogs) {
    const Icons = global.PipelineIcons;
    const panel = el("div", "panel");
    const head = el("div", "panel-head");
    head.appendChild(el("div", "panel-title", `End-to-End Pipeline Flow (${detail.progress_pct}% Complete)`));

    if (detail.kind === "outfit" && detail.genders && detail.genders.male) {
      const right = el("div", "file-btns");
      const maskStage = (detail.stages || []).find((s) => s.id === "bvh_masks");
      const usesClipVol = maskStage && maskStage.action_id === "generate_clip_volumes";
      const coRun = findRunningJob(jobs, detail.id, "register_outfit_child_co");

      if (usesClipVol) {
        const cvRun = findRunningJob(jobs, detail.id, "generate_clip_volumes");
        const bcv = Icons.createButton(
          `btn btn-xs ${cvRun ? "btn-running" : "btn-ghost"}`,
          cvRun ? "spinner" : "mask",
          cvRun ? "ClipVolumes..." : "Build 3D ClipVol",
          cvRun ? "spin" : "ico-blender"
        );
        bcv.onclick = () => cvRun
          ? onOpenLogs(cvRun.id)
          : onRunAction(detail.id, "generate_clip_volumes", maskStage.action_params || {});
        right.appendChild(bcv);
      } else {
        const maleRun = findRunningJob(jobs, detail.id, "generate_bvh_masks", "/ male");
        const femRun = findRunningJob(jobs, detail.id, "generate_bvh_masks", "/ female");
        const bm = Icons.createButton(
          `btn btn-xs ${maleRun ? "btn-running" : "btn-ghost"}`,
          maleRun ? "spinner" : "mask",
          maleRun ? "Male Masks..." : "Male Masks",
          maleRun ? "spin" : "ico-blender"
        );
        bm.onclick = () => maleRun ? onOpenLogs(maleRun.id) : onRunAction(detail.id, "generate_bvh_masks", { gender: "male" });
        right.appendChild(bm);

        if (detail.genders.female) {
          const bf = Icons.createButton(
            `btn btn-xs ${femRun ? "btn-running" : "btn-ghost"}`,
            femRun ? "spinner" : "mask",
            femRun ? "Female Masks..." : "Female Masks",
            femRun ? "spin" : "ico-blender"
          );
          bf.onclick = () => femRun ? onOpenLogs(femRun.id) : onRunAction(detail.id, "generate_bvh_masks", { gender: "female" });
          right.appendChild(bf);
        }
      }

      const bco = Icons.createButton(
        `btn btn-xs ${coRun ? "btn-running" : "btn-ghost"}`,
        coRun ? "spinner" : "cube",
        coRun ? "Syncing..." : "Sync Child-CO",
        coRun ? "spin" : "ico-ue5"
      );
      bco.onclick = () => coRun ? onOpenLogs(coRun.id) : onRunAction(detail.id, "register_outfit_child_co", { gender: "both" });
      right.appendChild(bco);
      head.appendChild(right);
    }
    panel.appendChild(head);

    const track = el("div", "flow-track");
    const stages = (detail.stages || []).filter((s) => s.state !== "na");
    stages.forEach((st, idx) => {
      if (idx > 0) track.appendChild(el("div", "flow-arrow", "→"));

      const runningJob = findRunningJob(jobs, detail.id, st.action_id);
      const effState = runningJob ? "running" : st.state;
      const node = el("div", `flow-node state-${effState}`);

      const dom = el("div", "flow-domain");
      const domL = el("span", "flow-domain-left");
      domL.appendChild(el("span", `dot dot-${st.domain || "blender"}`));
      domL.appendChild(el("span", "", DOMAIN_LABELS[st.domain] || st.domain));
      dom.appendChild(domL);

      if (runningJob) {
        const b = el("span", "badge badge-running badge-with-ico");
        b.appendChild(Icons.createIcon("spinner", "spin"));
        b.appendChild(el("span", "", "live"));
        dom.appendChild(b);
      } else {
        dom.appendChild(el("span", `badge badge-${st.state}`, st.state));
      }
      node.appendChild(dom);

      node.appendChild(el("div", "flow-label", st.label));
      node.appendChild(el("div", "flow-detail", runningJob ? runningJob.label : (st.detail || "-")));
      node.appendChild(el("div", "flow-reason", runningJob ? "Running live — click below for console logs." : (st.reason || "")));

      if (st.action_id) {
        if (runningJob) {
          const btn = Icons.createButton("btn btn-xs btn-running", "spinner", "Live Logs", "spin");
          btn.onclick = () => onOpenLogs(runningJob.id);
          node.appendChild(btn);
        } else {
          const cls = st.state === "stale" ? "btn btn-xs btn-warn" : (st.state === "fail" ? "btn btn-xs btn-primary" : "btn btn-xs");
          const txt = STAGE_BTN_LABELS[st.action_id] || st.action_label || "Run";
          const btn = Icons.createButton(cls, Icons.actionIcon(st.action_id), txt, Icons.actionTint(st.action_id));
          btn.title = st.action_label || txt;
          btn.onclick = () => onRunAction(detail.id, st.action_id, st.action_params || {});
          node.appendChild(btn);
        }
      }
      track.appendChild(node);
    });

    panel.appendChild(track);
    return panel;
  }

  global.PipelineStepperView = { renderFlowPanel, findRunningJob };
})(window);
