/* Full-Width 4-Tab Asset Studio Detail View (Pipeline Flow, Parts & Files, Concepts, QA).
   Exports: global.PipelineDetailView */

(function (global) {
  "use strict";

  function el(tag, cls, text) {
    const n = document.createElement(tag);
    if (cls) n.className = cls;
    if (text !== undefined) n.textContent = text;
    return n;
  }

  function cleanImageTitle(filename, assetName) {
    let base = filename.replace(/\.[^.]+$/, "");
    if (/^reference_.*_master$/i.test(base)) return "Master Reference Sheet";
    base = base
      .replace(/^reference_/i, "Reference — ")
      .replace(/_4view_sheet$/i, " — 4-View Sheet")
      .replace(/([a-z])([A-Z])/g, "$1 $2")
      .replace(/_/g, " ")
      .replace(/\s+/g, " ")
      .trim();
    if (assetName) {
      const escaped = assetName.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
      base = base.replace(new RegExp(`^${escaped}\\s+`, "i"), "");
    }
    return base.replace(/\b([a-z])/g, (m) => m.toUpperCase()).replace(/\bQa\b/g, "QA").replace(/\b4-view\b/gi, "4-View");
  }

  function renderGalleryPanel(title, images, cacheToken, onLightbox, assetName) {
    const panel = el("div", "panel");
    const head = el("div", "panel-head");
    head.appendChild(el("div", "panel-title", `${title} (${images.length})`));
    panel.appendChild(head);

    if (images.length) {
      const sorted = images.slice().sort((a, b) => {
        const am = /master|front|turnaround/i.test(a.name) ? 0 : 1;
        const bm = /master|front|turnaround/i.test(b.name) ? 0 : 1;
        return am - bm || a.name.localeCompare(b.name);
      });
      const grid = el("div", "gallery-grid");
      for (const imgEntry of sorted) {
        const tile = el("div", "gallery-tile");
        const box = el("div", "gallery-img-box");
        const img = document.createElement("img");
        img.src = global.PipelineApi.fileUrl(imgEntry.rel_path, cacheToken);
        img.alt = imgEntry.name;
        img.loading = "lazy";
        box.appendChild(img);
        tile.appendChild(box);
        tile.appendChild(el("div", "gallery-cap", cleanImageTitle(imgEntry.name, assetName)));
        tile.onclick = () => onLightbox(imgEntry.name, img.src);
        grid.appendChild(tile);
      }
      panel.appendChild(grid);
    } else {
      panel.appendChild(el("div", "detail-desc", "No images in this section yet."));
    }
    return panel;
  }

  function renderDropzone(assetId, onUpload) {
    const Icons = global.PipelineIcons;
    const dz = el("div", "dropzone");
    const row = el("span", "nav-btn-left");
    row.appendChild(Icons.createIcon("upload"));
    row.appendChild(el("span", "", "Drop concept PNG/JPG here or click to add reference art"));
    dz.appendChild(row);
    const input = document.createElement("input");
    input.type = "file";
    input.accept = ".png,.jpg,.jpeg,.webp";
    input.hidden = true;
    dz.appendChild(input);

    dz.onclick = () => input.click();
    input.onchange = () => { if (input.files && input.files[0]) onUpload(assetId, input.files[0]); };
    dz.ondragover = (e) => { e.preventDefault(); dz.classList.add("drag-over"); };
    dz.ondragleave = () => dz.classList.remove("drag-over");
    dz.ondrop = (e) => {
      e.preventDefault();
      dz.classList.remove("drag-over");
      const f = e.dataTransfer && e.dataTransfer.files && e.dataTransfer.files[0];
      if (f) onUpload(assetId, f);
    };
    return dz;
  }

  function renderQaTab(detail, cacheToken, handlers) {
    const wrap = el("div", "");
    wrap.style.display = "flex";
    wrap.style.flexDirection = "column";
    wrap.style.gap = "16px";

    const panel = el("div", "panel");
    const head = el("div", "panel-head");
    head.appendChild(el("div", "panel-title", "Automated Verification & Proof Sheets"));

    const qaRight = el("div", "file-btns");
    if (detail.qa_summary && detail.qa_summary.total_tests) {
      const ok = detail.qa_summary.failed_tests === 0;
      const passed = detail.qa_summary.total_tests - detail.qa_summary.failed_tests;
      qaRight.appendChild(el("span", `badge badge-${ok ? "pass" : "fail"}`, `${passed}/${detail.qa_summary.total_tests} PASS`));
    }
    if (detail.kind === "outfit") {
      const Icons = global.PipelineIcons;
      const btn = Icons.createButton("btn btn-xs btn-primary", "qa", "Run 48-Case Mask & Anim QA", "");
      btn.onclick = () => handlers.onRunAction(detail.id, "run_mask_qa_48", {});
      qaRight.appendChild(btn);
    } else if (detail.kind === "groom") {
      const Icons = global.PipelineIcons;
      const btn = Icons.createButton("btn btn-xs btn-primary", "spark", "Run 10-Gate Haircard QA", "");
      btn.onclick = () => handlers.onRunAction(detail.id, "run_haircard_qa", {});
      qaRight.appendChild(btn);
    }
    head.appendChild(qaRight);
    panel.appendChild(head);

    const qaImgs = (detail.files.qa || []).filter((f) => f.is_image);
    if (qaImgs.length) {
      const primary = qaImgs[0];
      const heroBox = el("div", "qa-proof-hero");
      const img = document.createElement("img");
      img.src = global.PipelineApi.fileUrl(primary.rel_path, cacheToken);
      img.alt = primary.name;
      heroBox.appendChild(img);
      heroBox.appendChild(el("div", "gallery-cap", `${cleanImageTitle(primary.name, detail.name)} (Click to enlarge)`));
      heroBox.onclick = () => handlers.onLightbox(primary.name, img.src);
      panel.appendChild(heroBox);
      if (qaImgs.length > 1) {
        wrap.appendChild(panel);
        wrap.appendChild(renderGalleryPanel("Additional QA Captures", qaImgs.slice(1), cacheToken, handlers.onLightbox, detail.name));
        return wrap;
      }
    } else {
      panel.appendChild(el("div", "detail-desc", "No QA proof sheets captured for this asset yet."));
    }
    wrap.appendChild(panel);
    return wrap;
  }

  const BACK_LABELS = {
    all: "All Assets",
    outfit: "Outfit Sets",
    groom: "Grooms",
    animation: "Animations",
  };

  function renderTopbarBreadcrumb(state, detail, handlers) {
    const topLeft = document.getElementById("topbarContext");
    topLeft.innerHTML = "";
    const Icons = global.PipelineIcons;
    const back = Icons.createButton("btn btn-xs btn-ghost btn-nowrap", "back", BACK_LABELS[state.filterKind] || "Catalog", "");
    back.id = "btnBackCatalog";
    back.onclick = handlers.onBackToCatalog;
    topLeft.appendChild(back);
    topLeft.appendChild(el("span", "breadcrumb-sep", "/"));

    const sel = document.createElement("select");
    sel.className = "asset-switcher";
    for (const a of state.assets) {
      const opt = document.createElement("option");
      opt.value = a.id;
      opt.textContent = `${a.name} (${a.kind})`;
      opt.selected = a.id === detail.id;
      sel.appendChild(opt);
    }
    sel.onchange = () => handlers.onOpenAsset(sel.value);
    topLeft.appendChild(sel);
  }

  function render(state, handlers) {
    const d = state.selectedDetail;
    if (!d) return;
    renderTopbarBreadcrumb(state, d, handlers);

    const canvas = document.getElementById("mainCanvas");
    canvas.innerHTML = "";

    // 1. Compact Visual Hero Card
    const hero = el("div", "detail-hero-card");
    const thumb = el("div", "hero-thumb");
    if (d.thumbnail_rel) {
      const img = document.createElement("img");
      img.src = global.PipelineApi.fileUrl(d.thumbnail_rel, state.cacheToken);
      img.alt = d.name;
      thumb.appendChild(img);
      thumb.onclick = () => handlers.onLightbox(d.name, img.src);
    } else {
      const ph = el("div", "catalog-thumb-placeholder");
      const phIco = d.kind === "groom" ? "groom" : (d.kind === "animation" ? "motion" : "outfit");
      ph.appendChild(global.PipelineIcons.createIcon(phIco));
      ph.appendChild(el("span", "", d.kind.toUpperCase()));
      thumb.appendChild(ph);
    }
    hero.appendChild(thumb);

    const mid = el("div");
    const Icons = global.PipelineIcons;
    const activeRun = (state.jobs || []).find((j) => j.status === "running" && j.asset_id === d.id) || null;
    const titleRow = el("div", "hero-title-row");
    titleRow.appendChild(el("h1", "detail-title", d.name));
    if (activeRun) {
      const rb = el("span", "badge badge-running badge-with-ico");
      rb.appendChild(Icons.createIcon("spinner", "spin"));
      rb.appendChild(el("span", "", "Running"));
      titleRow.appendChild(rb);
    } else {
      titleRow.appendChild(el("span", `badge badge-${d.overall_state}`, global.PipelineCatalogView.STATE_LABELS[d.overall_state] || d.overall_state));
    }
    titleRow.appendChild(el("span", "badge badge-muted", `${d.progress_pct}%`));
    mid.appendChild(titleRow);
    mid.appendChild(el("p", "detail-desc", d.description || ""));
    mid.appendChild(el("div", "hero-next-hint", activeRun ? `Active Job: ${activeRun.label}` : `Next: ${d.next_action_hint}`));
    hero.appendChild(mid);

    const acts = el("div", "hero-actions");
    const nextActionStage = (d.stages || []).find((s) => s.action_id && (s.state === "fail" || s.state === "stale" || s.state === "todo"));
    if (activeRun) {
      const cta = Icons.createButton("btn btn-running", "spinner", "View Running Logs", "spin");
      cta.onclick = () => handlers.onOpenLogs(activeRun.id);
      acts.appendChild(cta);
    } else if (nextActionStage) {
      const ctaLabel = `${nextActionStage.state === "stale" ? "Rebuild: " : ""}${nextActionStage.action_label}`;
      const cta = Icons.createButton("btn btn-primary", Icons.actionIcon(nextActionStage.action_id), ctaLabel, "");
      cta.onclick = () => handlers.onRunAction(d.id, nextActionStage.action_id, nextActionStage.action_params || {});
      acts.appendChild(cta);
    }
    const rowBtns = el("div", "file-btns");
    const bRaw = Icons.createButton("btn btn-xs", "folder", "Raw Folder", "ico-gold");
    bRaw.onclick = () => handlers.onReveal(d.raw_dir_rel);
    const bUe = Icons.createButton("btn btn-xs", "cube", "UE5 Folder", "ico-ue5");
    bUe.onclick = () => handlers.onReveal(d.ue_content_dir_rel);
    rowBtns.appendChild(bRaw);
    rowBtns.appendChild(bUe);
    acts.appendChild(rowBtns);
    hero.appendChild(acts);
    canvas.appendChild(hero);

    // 2. Clean 4-Tab Bar
    const tabs = [
      ["pipeline", "flow", "1. Pipeline Flow"],
      ["parts", "layers", `2. Parts & Files (${(d.counts.source || 0) + (d.counts.exports || 0) + (d.counts.ue_assets || 0)})`],
      ["concepts", "image", `3. Concepts & Textures (${(d.counts.concepts || 0) + (d.counts.textures || 0)})`],
      ["qa", "clipboard", `4. QA & Proof Sheets (${d.counts.qa || 0})`],
    ];
    const tabBar = el("div", "tab-strip");
    for (const [tid, tico, tlabel] of tabs) {
      const tb = Icons.createButton(`tab-btn${state.detailTab === tid ? " active" : ""}`, tico, tlabel, "");
      tb.dataset.detailTab = tid;
      tb.onclick = () => handlers.onDetailTab(tid);
      tabBar.appendChild(tb);
    }
    canvas.appendChild(tabBar);

    // 3. Active Tab Body
    if (state.detailTab === "pipeline") {
      canvas.appendChild(global.PipelineStepperView.renderFlowPanel(d, state.jobs, handlers.onRunAction, handlers.onOpenLogs));
      // Visual part cards for outfits, compact component chips for grooms/animations
      if (d.slot_cards && d.slot_cards.length) {
        const hasThumbs = d.kind === "outfit" && d.slot_cards.some((s) => s.concept_rel);
        const quickParts = el("div", "panel");
        const qh = el("div", "panel-head");
        qh.appendChild(el("div", "panel-title", d.kind === "outfit" ? "Outfit Parts Quick Jump" : "Component Filters"));
        quickParts.appendChild(qh);
        if (hasThumbs) {
          const pg = el("div", "parts-grid");
          for (const sc of d.slot_cards) {
            const pc = el("div", "part-card");
            pc.onclick = () => handlers.onJumpToPart(sc.slot);
            const pt = el("div", "part-thumb");
            if (sc.concept_rel) {
              const im = document.createElement("img");
              im.src = global.PipelineApi.fileUrl(sc.concept_rel, state.cacheToken);
              im.alt = sc.label;
              pt.appendChild(im);
            } else {
              pt.appendChild(el("span", "catalog-thumb-placeholder", sc.slot.toUpperCase()));
            }
            pc.appendChild(pt);
            const pm = el("div", "part-meta");
            pm.appendChild(el("div", "part-name", sc.label));
            pm.appendChild(el("div", "part-counts", `${sc.total_count} linked files →`));
            pc.appendChild(pm);
            pg.appendChild(pc);
          }
          quickParts.appendChild(pg);
        } else {
          const chips = el("div", "part-chips");
          for (const sc of d.slot_cards) {
            const chip = el("button", "part-chip");
            chip.appendChild(el("span", "", sc.label));
            chip.appendChild(el("span", "part-chip-count", String(sc.total_count)));
            chip.onclick = () => handlers.onJumpToPart(sc.slot);
            chips.appendChild(chip);
          }
          quickParts.appendChild(chips);
        }
        canvas.appendChild(quickParts);
      }
    } else if (state.detailTab === "parts") {
      canvas.appendChild(global.PipelinePartsView.render(d, state.slotFilter, state.cacheToken, handlers));
    } else if (state.detailTab === "concepts") {
      const cImgs = (d.files.concepts || []).filter((f) => f.is_image);
      const cp = renderGalleryPanel("Concept & 4-View Reference Sheets", cImgs, state.cacheToken, handlers.onLightbox, d.name);
      cp.appendChild(renderDropzone(d.id, handlers.onUploadConcept));
      canvas.appendChild(cp);
      const tImgs = (d.files.textures || []).filter((f) => f.is_image);
      if (tImgs.length) {
        canvas.appendChild(renderGalleryPanel("Source PBR & RGB TintMask Textures", tImgs, state.cacheToken, handlers.onLightbox, d.name));
      }
    } else if (state.detailTab === "qa") {
      canvas.appendChild(renderQaTab(d, state.cacheToken, handlers));
    }
  }

  global.PipelineDetailView = { render };
})(window);
