/* Browser History API (pushState/popstate + URL hash) router for native Back/Forward.
   Exports: global.PipelineRouter */

(function (global) {
  "use strict";

  let currentKey = "";
  let onRouteCallback = null;

  function normalize(route) {
    return {
      viewMode: route && route.viewMode === "detail" && route.selectedId ? "detail" : "catalog",
      selectedId: (route && route.selectedId) || null,
      detailTab: (route && route.detailTab) || "pipeline",
      filterKind: (route && route.filterKind) || "all",
      filterState: (route && route.filterState) || "all",
      searchQuery: (route && route.searchQuery) || "",
      slotFilter: (route && route.slotFilter) || "all",
    };
  }

  function toHash(route) {
    const r = normalize(route);
    const params = new URLSearchParams();
    if (r.viewMode === "detail") {
      if (r.slotFilter && r.slotFilter !== "all") params.set("slot", r.slotFilter);
      if (r.filterKind && r.filterKind !== "all") params.set("from", r.filterKind);
      const q = params.toString();
      return `#asset/${encodeURIComponent(r.selectedId)}/${encodeURIComponent(r.detailTab)}${q ? `?${q}` : ""}`;
    }
    if (r.filterState && r.filterState !== "all") params.set("state", r.filterState);
    if (r.searchQuery) params.set("q", r.searchQuery);
    const q = params.toString();
    return `#catalog/${encodeURIComponent(r.filterKind)}${q ? `?${q}` : ""}`;
  }

  function parseLocation() {
    const raw = (window.location.hash || "").replace(/^#\/?/, "");
    if (!raw) return normalize({});
    const [pathPart, queryPart] = raw.split("?");
    const parts = pathPart.split("/").filter(Boolean).map(decodeURIComponent);
    const params = new URLSearchParams(queryPart || "");
    if (parts[0] === "asset" && parts[1]) {
      return normalize({
        viewMode: "detail",
        selectedId: parts[1],
        detailTab: parts[2] || "pipeline",
        slotFilter: params.get("slot") || "all",
        filterKind: params.get("from") || "all",
      });
    }
    if (parts[0] === "catalog") {
      return normalize({
        viewMode: "catalog",
        filterKind: parts[1] || "all",
        filterState: params.get("state") || "all",
        searchQuery: params.get("q") || "",
      });
    }
    return normalize({});
  }

  function push(route, replaceOnly) {
    const r = normalize(route);
    const hash = toHash(r);
    if (!replaceOnly && hash === currentKey) return;
    if (replaceOnly) window.history.replaceState({ route: r }, "", hash);
    else window.history.pushState({ route: r }, "", hash);
    currentKey = hash;
  }

  function init(onApplyRoute) {
    onRouteCallback = onApplyRoute;
    const initial = parseLocation();
    currentKey = toHash(initial);
    window.history.replaceState({ route: initial }, "", currentKey);

    window.addEventListener("popstate", (ev) => {
      const target = ev.state && ev.state.route ? normalize(ev.state.route) : parseLocation();
      currentKey = toHash(target);
      if (onRouteCallback) onRouteCallback(target);
    });

    return initial;
  }

  global.PipelineRouter = { init, push, parseLocation };
})(window);
