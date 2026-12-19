/* Proof Sheet Gallery, Stage-Grouped QA Tab, and Collapsible Archive Renderers.
   Exports: global.PipelineQaView */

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
    return base
      .replace(/\b([a-z])/g, (m) => m.toUpperCase())
      .replace(/\bQa\b/g, "QA")
      .replace(/\bUv\b/g, "UV")
      .replace(/\bPbr\b/g, "PBR")
      .replace(/\bHp\b/g, "HP")
      .replace(/\bLp\b/g, "LP")
      .replace(/\bLod(\d)\b/g, "LOD$1")
      .replace(/\b4-view\b/gi, "4-View");
  }

  function renderImageGrid(images, cacheToken, onLightbox, assetName, showSubdir) {
    const grid = el("div", "gallery-grid");
    for (const imgEntry of images) {
      const tile = el("div", "gallery-tile");
      const box = el("div", "gallery-img-box");
      const img = document.createElement("img");
      img.src = global.PipelineApi.fileUrl(imgEntry.rel_path, cacheToken);
      img.alt = imgEntry.name;
      img.loading = "lazy";
      box.appendChild(img);
      tile.appendChild(box);
      const title = cleanImageTitle(imgEntry.name, assetName);
      tile.appendChild(el("div", "gallery-cap", title));
      if (showSubdir && imgEntry.short_dir && imgEntry.short_dir !== "qa" && imgEntry.short_dir !== "concepts") {
        tile.appendChild(el("div", "gallery-subcap", imgEntry.short_dir));
      }
      const lbLabel = imgEntry.short_dir ? `${imgEntry.short_dir} / ${imgEntry.name}` : imgEntry.name;
      tile.onclick = () => onLightbox(lbLabel, img.src);
      grid.appendChild(tile);
    }
    return grid;
  }

  function renderGalleryPanel(title, images, cacheToken, onLightbox, assetName, sortMasterFirst) {
    const panel = el("div", "panel");
    const head = el("div", "panel-head");
    head.appendChild(el("div", "panel-title", `${title} (${images.length})`));
    panel.appendChild(head);

    if (images.length) {
      const list = sortMasterFirst
        ? images.slice().sort((a, b) => {
          const am = /master|front|turnaround/i.test(a.name) ? 0 : 1;
          const bm = /master|front|turnaround/i.test(b.name) ? 0 : 1;
          return am - bm || a.name.localeCompare(b.name);
        })
        : images;
      panel.appendChild(renderImageGrid(list, cacheToken, onLightbox, assetName, false));
    } else {
      panel.appendChild(el("div", "detail-desc", "No images in this section yet."));
    }
    return panel;
  }

  function renderArchiveGallery(title, images, cacheToken, onLightbox, assetName) {
    const Icons = global.PipelineIcons;
    const details = document.createElement("details");
    details.className = "archive-accordion";
    const summary = document.createElement("summary");
    summary.className = "archive-summary";
    const left = el("span", "nav-btn-left");
    left.appendChild(Icons.createIcon("chevron", "archive-chev"));
    left.appendChild(Icons.createIcon("archive", "ico-gold"));
    left.appendChild(el("span", "", `${title} (${images.length})`));
    summary.appendChild(left);

    const byDir = new Map();
    for (const img of images) {
      const key = img.short_dir || "archive";
      if (!byDir.has(key)) byDir.set(key, []);
      byDir.get(key).push(img);
    }
    summary.appendChild(el("span", "part-counts", `${byDir.size} folder(s)`));
    details.appendChild(summary);

    const body = el("div", "archive-body qa-archive-body");
    for (const [dirName, groupImgs] of byDir.entries()) {
      body.appendChild(el("div", "qa-group-title", `${dirName} (${groupImgs.length})`));
      body.appendChild(renderImageGrid(groupImgs, cacheToken, onLightbox, assetName, false));
    }
    details.appendChild(body);
    return details;
  }

  function renderQaTab(detail, cacheToken, handlers) {
    const Icons = global.PipelineIcons;
    const wrap = el("div", "");
    wrap.style.display = "flex";
    wrap.style.flexDirection = "column";
    wrap.style.gap = "16px";

    const panel = el("div", "panel");
    const head = el("div", "panel-head");
    head.appendChild(el("div", "panel-title", "Automated Verification & Primary Proof Sheet"));

    const qaRight = el("div", "file-btns");
    if (detail.qa_summary && detail.qa_summary.total_tests) {
      const ok = detail.qa_summary.failed_tests === 0;
      const passed = detail.qa_summary.total_tests - detail.qa_summary.failed_tests;
      qaRight.appendChild(el("span", `badge badge-${ok ? "pass" : "fail"}`, `Mask ${passed}/${detail.qa_summary.total_tests}`));
    } else if (detail.qa_summary && detail.qa_summary.total_gates) {
      const ok = Boolean(detail.qa_summary.overall_passed);
      qaRight.appendChild(el("span", `badge badge-${ok ? "pass" : "fail"}`, `AAA ${detail.qa_summary.passed_gates}/${detail.qa_summary.total_gates}`));
    }
    if (detail.cloth_qa_summary) {
      const cs = detail.cloth_qa_summary;
      const cLbl = cs.ok
        ? `Cloth ${cs.total - cs.failed}/${cs.total} PASS`
        : `Cloth FAIL (${cs.failed}/${cs.total})`;
      qaRight.appendChild(el("span", `badge badge-${cs.ok ? "pass" : "fail"}`, cLbl));
    }

    if (detail.kind === "outfit") {
      const btnMask = Icons.createButton("btn btn-xs btn-primary", "qa", "48-Case Mask QA", "");
      btnMask.onclick = () => handlers.onRunAction(detail.id, "run_mask_qa_48", {});
      qaRight.appendChild(btnMask);
      const btnCloth = Icons.createButton("btn btn-xs btn-ghost", "qa", "Cloth & LOD QA", "ico-qa");
      btnCloth.onclick = () => handlers.onRunAction(detail.id, "run_cloth_qa_ue5", {});
      qaRight.appendChild(btnCloth);
    } else if (detail.kind === "groom") {
      const btn = Icons.createButton("btn btn-xs btn-primary", "spark", "Run 10-Gate Haircard QA", "");
      btn.onclick = () => handlers.onRunAction(detail.id, "run_haircard_qa", {});
      qaRight.appendChild(btn);
    }
    head.appendChild(qaRight);
    panel.appendChild(head);

    const qaImgs = (detail.files.qa || []).filter((f) => f.is_image);
    const heroImg = qaImgs.find((f) => f.sheet_tier === "hero") || qaImgs[0] || null;
    const primarySheets = qaImgs.filter((f) => f !== heroImg && f.sheet_tier !== "archive");
    const archiveImgs = qaImgs.filter((f) => f !== heroImg && f.sheet_tier === "archive");

    if (heroImg) {
      const heroBox = el("div", "qa-proof-hero");
      const img = document.createElement("img");
      img.src = global.PipelineApi.fileUrl(heroImg.rel_path, cacheToken);
      img.alt = heroImg.name;
      heroBox.appendChild(img);
      const capText = `${cleanImageTitle(heroImg.name, detail.name)} — ${heroImg.sheet_group || heroImg.short_dir} (Click to enlarge)`;
      heroBox.appendChild(el("div", "gallery-cap", capText));
      heroBox.onclick = () => handlers.onLightbox(`${heroImg.short_dir} / ${heroImg.name}`, img.src);
      panel.appendChild(heroBox);
    } else {
      panel.appendChild(el("div", "detail-desc", "No QA proof sheets captured for this asset yet."));
    }
    wrap.appendChild(panel);

    if (primarySheets.length) {
      const groups = new Map();
      for (const s of primarySheets) {
        const g = s.sheet_group || "Proof Sheets";
        if (!groups.has(g)) groups.set(g, []);
        groups.get(g).push(s);
      }
      const sheetsPanel = el("div", "panel");
      const sh = el("div", "panel-head");
      sh.appendChild(el("div", "panel-title", `Stage Proof Sheets (${primarySheets.length})`));
      sh.appendChild(el("span", "part-counts", `${groups.size} stage group(s)`));
      sheetsPanel.appendChild(sh);
      for (const [gName, gList] of groups.entries()) {
        sheetsPanel.appendChild(el("div", "qa-group-title", `${gName} (${gList.length})`));
        sheetsPanel.appendChild(renderImageGrid(gList, cacheToken, handlers.onLightbox, detail.name, true));
      }
      wrap.appendChild(sheetsPanel);
    }

    if (archiveImgs.length) {
      wrap.appendChild(
        renderArchiveGallery(
          "Debug, Diagnostic & Iteration Archive",
          archiveImgs,
          cacheToken,
          handlers.onLightbox,
          detail.name
        )
      );
    }
    return wrap;
  }

  global.PipelineQaView = { cleanImageTitle, renderGalleryPanel, renderArchiveGallery, renderQaTab };
})(window);
