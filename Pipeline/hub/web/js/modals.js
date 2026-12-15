/* Lightbox image viewer, New Asset Pack modal, and toast notification helper.
   Exports: global.PipelineModals */

(function (global) {
  "use strict";

  function toast(msg) {
    const stack = document.getElementById("toastStack");
    const item = document.createElement("div");
    item.className = "toast";
    item.textContent = msg;
    stack.appendChild(item);
    setTimeout(() => item.remove(), 3400);
  }

  function openLightbox(title, src) {
    document.getElementById("lightboxTitle").textContent = title;
    document.getElementById("lightboxImg").src = src;
    document.getElementById("lightboxModal").classList.remove("hidden");
  }

  function closeLightbox() {
    document.getElementById("lightboxModal").classList.add("hidden");
  }

  function openNewAssetModal() {
    document.getElementById("newAssetModal").classList.remove("hidden");
  }

  function closeNewAssetModal() {
    document.getElementById("newAssetModal").classList.add("hidden");
    document.getElementById("newAssetForm").reset();
  }

  function wire(onCreateAsset) {
    document.getElementById("btnCloseLightbox").onclick = closeLightbox;
    document.getElementById("lightboxModal").onclick = (e) => {
      if (e.target.id === "lightboxModal") closeLightbox();
    };
    document.getElementById("btnNewAsset").onclick = openNewAssetModal;
    document.getElementById("btnCancelNew").onclick = closeNewAssetModal;
    const closeNew = document.getElementById("btnCloseNew");
    if (closeNew) closeNew.onclick = closeNewAssetModal;
    document.getElementById("newAssetModal").onclick = (e) => {
      if (e.target.id === "newAssetModal") closeNewAssetModal();
    };
    document.addEventListener("keydown", (e) => {
      if (e.key === "Escape") { closeLightbox(); closeNewAssetModal(); }
    });

    document.getElementById("newAssetForm").onsubmit = async (e) => {
      e.preventDefault();
      const fd = new FormData(e.target);
      const body = {
        name: String(fd.get("name") || "").trim(),
        kind: String(fd.get("kind") || "outfit"),
        category: String(fd.get("category") || "").trim(),
        description: String(fd.get("description") || "").trim(),
        male_enabled: fd.get("male_enabled") === "on",
        female_enabled: fd.get("female_enabled") === "on",
      };
      try {
        await onCreateAsset(body);
        closeNewAssetModal();
      } catch (err) {
        toast(`Create failed: ${err.message}`);
      }
    };
  }

  global.PipelineModals = { wire, openLightbox, closeLightbox, toast };
})(window);
