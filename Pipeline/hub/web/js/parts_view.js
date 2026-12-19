/* Visual Part/Slot Selector Cards + Decluttered Working Files & Collapsible Raw/Bake Archive.
   Exports: global.PipelinePartsView */

(function (global) {
  "use strict";

  function el(tag, cls, text) {
    const n = document.createElement(tag);
    if (cls) n.className = cls;
    if (text !== undefined) n.textContent = text;
    return n;
  }

  function fmtBytes(b) {
    if (b >= 1048576) return `${(b / 1048576).toFixed(1)} MB`;
    if (b >= 1024) return `${(b / 1024).toFixed(0)} KB`;
    return `${b} B`;
  }

  function isArchiveSource(f) {
    const dir = (f.short_dir || "").toLowerCase();
    const name = (f.name || "").toLowerCase();
    return dir.includes("raw") || dir.includes("bake") || name.includes("_baked")
      || name.includes("highpoly") || name.startsWith("raw_") || name.startsWith("_staging");
  }

  function isUeTexture(f) {
    const dir = (f.short_dir || "").toLowerCase();
    const name = (f.name || "").toLowerCase();
    return dir.includes("textures") || name.startsWith("t_");
  }

  function matchesSlot(f, slotFilter, allowShared) {
    if (slotFilter === "all") return true;
    const hit = f.slot_hint === slotFilter || f.name.toLowerCase().includes(slotFilter);
    return allowShared ? (!f.slot_hint || hit) : hit;
  }

  function renderFileRow(f, cacheToken, handlers) {
    const Icons = global.PipelineIcons;
    const row = el("div", "file-row");
    row.appendChild(el("span", "badge badge-muted", f.slot_hint || f.ext.replace(".", "") || "file"));

    const nameCol = el("div", "file-name-col");
    nameCol.appendChild(el("span", "file-name", f.name));
    nameCol.appendChild(el("span", "file-dir", f.short_dir || f.rel_path));
    row.appendChild(nameCol);

    row.appendChild(el("span", "file-size", fmtBytes(f.size_bytes)));

    const btns = el("div", "file-btns");
    if (f.is_blend) {
      const ob = Icons.createButton("btn btn-xs btn-accent-blender", "blender", "Open Blender", "ico-blender");
      ob.onclick = () => handlers.onOpenBlender(f.rel_path);
      btns.appendChild(ob);
    }
    if (f.is_image) {
      const pv = Icons.createButton("btn btn-xs", "eye", "Preview", "ico-gold");
      pv.onclick = () => handlers.onLightbox(f.name, global.PipelineApi.fileUrl(f.rel_path, cacheToken));
      btns.appendChild(pv);
    }
    const rv = Icons.createButton("btn btn-xs btn-ghost", "folder", "Folder", "");
    rv.onclick = () => handlers.onReveal(f.rel_path);
    btns.appendChild(rv);
    row.appendChild(btns);
    return row;
  }

  function appendGroup(container, title, list, cacheToken, handlers) {
    if (!list.length) return 0;
    container.appendChild(el("div", "file-group-head", `${title} (${list.length})`));
    for (const f of list) container.appendChild(renderFileRow(f, cacheToken, handlers));
    return list.length;
  }

  function render(detail, slotFilter, cacheToken, handlers) {
    const Icons = global.PipelineIcons;
    const wrap = el("div", "");
    wrap.style.display = "flex";
    wrap.style.flexDirection = "column";
    wrap.style.gap = "16px";

    // 1. Visual Part Cards (Head/Torso/Hands/Legs/Feet or component chips)
    if (detail.slot_cards && detail.slot_cards.length) {
      const partPanel = el("div", "panel");
      const head = el("div", "panel-head");
      head.appendChild(el("div", "panel-title", "Select a Part to Filter Linked Files"));
      const isAll = slotFilter === "all";
      const resetBtn = Icons.createButton(
        `btn btn-xs ${isAll ? "btn-active-soft" : "btn-ghost"}`,
        isAll ? "layers" : "close",
        isAll ? "Showing Entire Set" : "Clear Part Filter",
        ""
      );
      resetBtn.onclick = () => handlers.onSlotFilter("all");
      head.appendChild(resetBtn);
      partPanel.appendChild(head);

      const hasThumbs = detail.kind === "outfit" && detail.slot_cards.some((s) => s.concept_rel);
      if (hasThumbs) {
        const grid = el("div", "parts-grid");
        for (const sc of detail.slot_cards) {
          const card = el("div", `part-card${slotFilter === sc.slot ? " active" : ""}`);
          card.dataset.slotCard = sc.slot;
          card.onclick = () => handlers.onSlotFilter(slotFilter === sc.slot ? "all" : sc.slot);
          const thumb = el("div", "part-thumb");
          if (sc.concept_rel) {
            const img = document.createElement("img");
            img.src = global.PipelineApi.fileUrl(sc.concept_rel, cacheToken);
            img.alt = sc.label;
            img.loading = "lazy";
            thumb.appendChild(img);
          } else {
            thumb.appendChild(el("span", "catalog-thumb-placeholder", sc.slot.toUpperCase()));
          }
          card.appendChild(thumb);
          const meta = el("div", "part-meta");
          meta.appendChild(el("div", "part-name", sc.label));
          meta.appendChild(el("div", "part-counts", `${sc.export_count} exp • ${sc.texture_count} tex • ${sc.ue_count} UE`));
          card.appendChild(meta);
          grid.appendChild(card);
        }
        partPanel.appendChild(grid);
      } else {
        const chips = el("div", "part-chips");
        for (const sc of detail.slot_cards) {
          const chip = el("button", `part-chip${slotFilter === sc.slot ? " active" : ""}`);
          chip.dataset.slotCard = sc.slot;
          chip.appendChild(el("span", "", sc.label));
          chip.appendChild(el("span", "part-chip-count", String(sc.total_count)));
          chip.onclick = () => handlers.onSlotFilter(slotFilter === sc.slot ? "all" : sc.slot);
          chips.appendChild(chip);
        }
        partPanel.appendChild(chips);
      }
      wrap.appendChild(partPanel);
    }

    // 2. Partition into Primary Working Files vs Collapsible Bake/Raw/Internal Archive
    //    (Source Textures live in Tab 3; QA reports live in Tab 4 — zero duplication!)
    const allSrc = detail.files.source || [];
    const allExp = detail.files.exports || [];
    const allUe = detail.files.ue_assets || [];

    const masterScenes = allSrc.filter((f) => !isArchiveSource(f) && matchesSlot(f, slotFilter, true));
    const exportsList = allExp.filter((f) => matchesSlot(f, slotFilter, false));
    const ueCore = allUe.filter((f) => !isUeTexture(f) && matchesSlot(f, slotFilter, false));

    const bakeScenes = allSrc.filter((f) => isArchiveSource(f) && f.is_blend && matchesSlot(f, slotFilter, false));
    const rawInputs = allSrc.filter((f) => isArchiveSource(f) && !f.is_blend && matchesSlot(f, slotFilter, false));
    const ueTextures = allUe.filter((f) => isUeTexture(f) && matchesSlot(f, slotFilter, false));
    const ueShared = slotFilter === "all" ? [] : allUe.filter((f) => !isUeTexture(f) && !f.slot_hint && !f.name.toLowerCase().includes(slotFilter));

    const filePanel = el("div", "panel");
    const fHead = el("div", "panel-head");
    const activeLabel = slotFilter === "all" ? "Active Working Files (Set)" : `Active Working Files — ${slotFilter.toUpperCase()}`;
    fHead.appendChild(el("div", "panel-title", activeLabel));
    fHead.appendChild(el("span", "part-counts", "Textures → Tab 3 • QA → Tab 4"));
    filePanel.appendChild(fHead);

    const table = el("div", "file-table");
    let shown = 0;
    shown += appendGroup(table, "Master Blender Assembly Scenes", masterScenes, cacheToken, handlers);
    shown += appendGroup(table, "Exports & 3D ClipVolumes / Masks", exportsList, cacheToken, handlers);
    shown += appendGroup(table, "UE 5.9 Meshes, Materials & ClipVolumes", ueCore, cacheToken, handlers);
    if (!shown) {
      table.appendChild(el("div", "detail-desc", "No active working files linked to this part yet."));
    }
    filePanel.appendChild(table);

    // 3. Collapsible AAA Archive Drawer (Bake scenes, Raw high-poly, UE imported textures)
    const archiveTotal = bakeScenes.length + rawInputs.length + ueTextures.length + ueShared.length;
    if (archiveTotal > 0) {
      const details = document.createElement("details");
      details.className = "archive-accordion";
      const summary = document.createElement("summary");
      summary.className = "archive-summary";
      const sumLeft = el("span", "nav-btn-left");
      sumLeft.appendChild(Icons.createIcon("chevron", "archive-chev"));
      sumLeft.appendChild(Icons.createIcon("archive", "ico-gold"));
      sumLeft.appendChild(el("span", "", `Bake, Raw & Internal Engine Files (${archiveTotal})`));
      summary.appendChild(sumLeft);
      const partsDesc = [];
      if (bakeScenes.length) partsDesc.push(`${bakeScenes.length} bake`);
      if (rawInputs.length) partsDesc.push(`${rawInputs.length} raw/HP`);
      if (ueTextures.length) partsDesc.push(`${ueTextures.length} UE tex`);
      if (ueShared.length) partsDesc.push(`${ueShared.length} shared UE`);
      summary.appendChild(el("span", "part-counts", partsDesc.join(" · ")));
      details.appendChild(summary);

      const archTable = el("div", "file-table archive-body");
      appendGroup(archTable, "Per-Part Bake Scenes (Stage-A)", bakeScenes, cacheToken, handlers);
      appendGroup(archTable, "Raw & High-Poly Source Meshes", rawInputs, cacheToken, handlers);
      appendGroup(archTable, "UE 5.9 Imported Textures (.uasset)", ueTextures, cacheToken, handlers);
      appendGroup(archTable, "Shared Set UE Materials / Masks", ueShared, cacheToken, handlers);
      details.appendChild(archTable);
      filePanel.appendChild(details);
    }

    wrap.appendChild(filePanel);
    return wrap;
  }

  global.PipelinePartsView = { render };
})(window);
