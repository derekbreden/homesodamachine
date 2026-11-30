// Viewer search queries the unified site index with live scene context, match highlights and in-viewer actions.
import { state } from "./state.js";
import { HSM_EVENTS } from "/contracts/client-events.js";
import { searchCatalog, materialIndex, bomCounts, bomCountText, materialForFile, whereUsed } from "/contracts/materials.js";
import { instanceLabel, matchFeatures } from "/contracts/features.js";
import { allInstancesInScene, locationMaterialHash } from "/contracts/material-instances.js";
import { featureUrl } from "/contracts/step-locations.js";
import { COST_KINDS } from "/contracts/part-costs.js";
import { materialHash } from "/contracts/material-tabs.js";
import { searchSite, prepareSearchIndex } from "/contracts/search.js";
import { highlightRanges, parseQuery, scoreFields, searchWords } from "/contracts/search-text.js";

const DEFAULT_FEATURE_FILE = "manifold-layout/enclosure-assembly.step";
const VIEWER_TYPES = Object.freeze([
  "material", "stock", "location", "feature", "plate", "sim", "fit", "bench", "pcb", "drawing",
]);
const TYPE_BADGES = Object.freeze({
  material: "Part",
  stock: "Stock",
  location: "Location",
  feature: "Feature",
  plate: "Plate",
  sim: "Sim",
  fit: "Fit",
  bench: "Bench",
  pcb: "PCB",
  drawing: "Drawing",
  guide: "Guide",
  wiring: "Wiring",
  change: "Change",
  update: "Update",
  page: "Page",
});

const searchView = { panel: "materials" };
const costView = { panel: "materials", tab: "cost" };
const openMaterial = (...args) => import("./material-nav.js").then(module => module.openMaterial(...args));

let nextSearchInstance = 0;
let indexCache = null;
let indexPromise = null;
let indexFailed = false;
let indexRetryAt = 0;
let bomCountCache = null;

function invalidateSearchIndex() {
  indexCache = null;
  indexPromise = null;
  indexFailed = false;
  indexRetryAt = 0;
}

function fetchSearchIndex() {
  if (indexCache) return Promise.resolve(indexCache);
  if (indexPromise) return indexPromise;
  if (Date.now() < indexRetryAt) return Promise.resolve(null);
  indexPromise = fetch("/api/search-index")
    .then(response => {
      if (!response.ok) throw new Error(`Search index returned ${response.status}`);
      return response.json();
    })
    .then(data => {
      if (!data || !Array.isArray(data.items)) throw new Error("Invalid search index");
      indexCache = data;
      indexFailed = false;
      indexPromise = null;
      return data;
    })
    .catch(() => {
      indexPromise = null;
      indexFailed = true;
      indexRetryAt = Date.now() + 15_000;
      return null;
    });
  return indexPromise;
}

function cachedBomCounts(materialId) {
  const catalog = state.materialCatalog;
  const finish = state.faucetFinish;
  if (!catalog || !materialId) return null;
  if (!bomCountCache || bomCountCache.catalog !== catalog || bomCountCache.finish !== finish) {
    bomCountCache = { catalog, finish, map: new Map() };
  }
  if (!bomCountCache.map.has(materialId)) {
    bomCountCache.map.set(materialId, bomCounts(catalog, materialId, { finish }));
  }
  return bomCountCache.map.get(materialId);
}

function sceneNames(group) {
  const head = group?.userData.sharedHead;
  if (head?.meshes) {
    return head.meshes.flatMap(node => node.entries?.map(entry => entry.name) || [node.name]).filter(Boolean);
  }
  return (group?.children || [])
    .filter(mesh => mesh.userData?.side === "front" && mesh.name)
    .map(mesh => mesh.name);
}

function featureToSearchItem(feature, file, activeAssembly) {
  const targetFile = feature.file || file || DEFAULT_FEATURE_FILE;
  const bodyLabel = instanceLabel(feature.body);
  const fields = [
    { k: "title", w: 10, t: feature.label },
    ...(feature.id ? [{ k: "id", w: 8, t: feature.id }] : []),
    ...(feature.key ? [{ k: "key", w: 8, t: feature.key }] : []),
  ];
  const relatedLabels = new Set([
    ...(feature.relatedLabels || []),
    ...(feature.related || []).map(instanceLabel),
  ]);
  for (const label of relatedLabels) {
    if (label) fields.push({ k: "related", w: 6, t: label, label: "Near" });
  }
  for (const raw of feature.related || []) {
    if (raw) fields.push({ k: "related", w: 5, t: raw, label: "Near" });
  }
  if (bodyLabel) fields.push({ k: "body", w: 2, t: bodyLabel, label: "Part" });
  if (feature.body) fields.push({ k: "body", w: 2, t: feature.body, label: "Body" });
  return {
    uid: `feature:${feature.key}`,
    type: "feature",
    category: "features",
    badge: "Feature",
    title: feature.label,
    subtitle: `Feature of ${bodyLabel}`,
    href: featureUrl(feature.key, targetFile),
    assemblyId: activeAssembly || null,
    file: targetFile,
    featureKey: feature.key,
    fields,
  };
}

function appendHighlighted(parent, text, query) {
  const str = String(text ?? "");
  const ranges = query ? highlightRanges(str, query) : [];
  if (!ranges.length) {
    parent.append(document.createTextNode(str));
    return;
  }
  let pos = 0;
  for (const [start, end] of ranges) {
    if (start > pos) parent.append(document.createTextNode(str.slice(pos, start)));
    const mark = document.createElement("mark");
    mark.textContent = str.slice(start, end);
    parent.append(mark);
    pos = end;
  }
  if (pos < str.length) parent.append(document.createTextNode(str.slice(pos)));
}

function navigateToUrl(href) {
  const url = new URL(href, location.origin);
  if (url.origin === location.origin && url.pathname === location.pathname && url.search === location.search && url.hash) {
    location.hash = url.hash;
  } else {
    location.href = url.href;
  }
}

function multiAssemblyMaterial(catalog, materialId) {
  if (!catalog || !materialId) return false;
  const roots = new Set((catalog.roots || []).filter(rootId => rootId !== materialId));
  if (roots.size < 2) return false;
  const matched = new Set();
  for (const row of whereUsed(catalog, materialId, { finish: state.faucetFinish })) {
    if (roots.has(row.material.id)) matched.add(row.material.id);
    if (matched.size > 1) return true;
  }
  return false;
}

function fallbackSearch(query, { activeAssembly, activeOwner, activeFile, mountedInstancesList, liveFeatures }) {
  const catalog = state.materialCatalog;
  const catalogById = materialIndex(catalog);
  const exactHsm = /^hsm[-\s]*\d+$/i.test(query);
  const strippedFeature = query.replace(/^\s*feature\s*:\s*/i, "").trim();
  const exactFeature = strippedFeature.includes("::");
  const file = activeFile || DEFAULT_FEATURE_FILE;

  if (exactFeature) {
    const matched = matchFeatures(query, liveFeatures);
    if (matched.length) {
      return {
        query,
        match: "exact",
        total: matched.length,
        hits: matched.map(f => ({
          item: featureToSearchItem(f, file, activeAssembly),
          score: 1e9,
          match: "exact",
          matchedOn: null,
          corrections: [],
          unmatched: [],
        })),
      };
    }
  }

  const catalogHits = catalog ? searchCatalog(catalog, query) : [];
  const exactHits = [];
  const suggestedHits = [];

  for (const hit of catalogHits) {
    if (hit.material) {
      const m = hit.material;
      const entry = {
        item: {
          uid: `material:${m.id}`,
          type: "material",
          category: "parts",
          badge: "Part",
          title: m.description,
          subtitle: `${m.id} · ${m.kind}`,
          href: "/parts#" + materialHash(m.id, searchView),
          materialId: m.id,
        },
        score: hit.score || 0,
        match: hit.match || "exact",
        matchedOn: hit.matchedOn || null,
        corrections: hit.corrections || [],
        unmatched: hit.unmatched || [],
      };
      if (entry.match === "suggestion") suggestedHits.push(entry);
      else exactHits.push(entry);
    } else if (hit.line) {
      const holder = hit.line.holders[0]?.id;
      const users = hit.line.holders.map(h => catalogById.get(h.id)?.description).filter(Boolean);
      const kinds = COST_KINDS.filter(kind => hit.line.kinds.has(kind.id))
        .map((kind, i) => i ? kind.label.toLowerCase() : kind.label).join(" and ");
      exactHits.push({
        item: {
          uid: `stock:${hit.line.label}`,
          type: "stock",
          category: "parts",
          badge: "Stock",
          title: hit.line.label,
          subtitle: users.length ? `${kinds} for ${users[0]}${users.length > 1 ? ` +${users.length - 1} more` : ""}` : kinds,
          href: holder ? "/parts#" + materialHash(holder, costView) : "/parts",
          materialId: holder || null,
        },
        score: hit.score || 0,
        match: "exact",
        matchedOn: null,
        corrections: [],
        unmatched: [],
      });
    }
  }

  if (!exactHsm) {
    const parsed = parseQuery(query);
    if (activeAssembly && mountedInstancesList.length && parsed.terms.length) {
      for (const inst of mountedInstancesList) {
        const fields = [
          { weight: 10, words: searchWords(inst.label) },
          { weight: 6, words: searchWords(inst.name) },
        ].filter(f => f.words.length);
        const res = scoreFields(parsed, fields);
        if (!res.score) continue;
        const mat = catalogById.get(inst.material);
        const subtitle = [mat?.description, activeOwner?.description].filter(Boolean).join(" · ");
        const multiAssembly = multiAssemblyMaterial(catalog, inst.material);
        exactHits.push({
          item: {
            uid: `location:${activeAssembly}:${inst.name}`,
            type: "location",
            category: "locations",
            badge: "Location",
            title: inst.label,
            subtitle,
            href: "/parts#" + locationMaterialHash(inst.material, {
              assembly: activeAssembly,
              instance: inst.name,
              multiAssembly,
            }),
            materialId: inst.material,
            assemblyId: activeAssembly,
            file,
            instance: inst.name,
            multiAssembly,
            authored: inst.authored,
          },
          score: res.score + (inst.authored ? 8 : -4),
          match: "exact",
          matchedOn: null,
          corrections: [],
          unmatched: [],
        });
      }
    }

    const featureHits = matchFeatures(query, liveFeatures);
    for (let i = 0; i < featureHits.length; i++) {
      exactHits.push({
        item: featureToSearchItem(featureHits[i], file, activeAssembly),
        score: Math.max(1, 20 - i * 0.1),
        match: "exact",
        matchedOn: null,
        corrections: [],
        unmatched: [],
      });
    }
  }

  if (exactHits.length) {
    exactHits.sort((a, b) => b.score - a.score || (a.item.title || "").localeCompare(b.item.title || ""));
    return { query, match: "exact", total: exactHits.length, hits: exactHits.slice(0, 40) };
  }
  return {
    query,
    match: suggestedHits.length ? "suggestion" : "none",
    total: suggestedHits.length,
    hits: suggestedHits.slice(0, 40),
  };
}

// The model companion searches the unified index with live mounted-scene context and direct in-viewer actions.
export function makeMaterialSearch({
  compact = false,
  featuresInView = () => [],
  catalogPending = () => false,
  navigate = open => open(),
} = {}) {
  const idPrefix = `ms-${++nextSearchInstance}-`;
  let disposed = false;
  let activeIndex = -1;
  let lastQuery = "";
  let instancesCache = null;
  let mergedIndexCache = null;
  let fallbackRemote = { file: null, features: [], instances: [], pending: false };

  const host = document.createElement("div");
  host.className = "material-search" + (compact ? " compact" : "");
  const label = document.createElement("label");
  label.textContent = compact ? "Find" : "Find a part or feature";
  const input = document.createElement("input");
  input.type = "search";
  input.placeholder = "Part, location, feature…";
  input.setAttribute("aria-label", "Find a part, location or feature");
  input.autocomplete = "off";
  const results = document.createElement("div");
  results.className = "material-search-results";
  results.hidden = true;
  const status = document.createElement("p");
  status.className = "material-search-status";
  status.setAttribute("role", "status");
  label.append(input);
  host.append(label, status, results);

  function mountedInstances(activeAssembly) {
    const catalog = state.materialCatalog;
    const group = state.currentGroup;
    if (!catalog || !activeAssembly) return { list: [], byMaterial: new Map() };
    const head = group?.userData.sharedHead || null;
    const finish = state.faucetFinish;
    const childCount = head ? 0 : (group?.children?.length || 0);
    const remoteCount = group ? 0 : fallbackRemote.instances.length;
    if (
      !instancesCache
      || instancesCache.catalog !== catalog
      || instancesCache.assembly !== activeAssembly
      || instancesCache.group !== group
      || instancesCache.head !== head
      || instancesCache.finish !== finish
      || instancesCache.childCount !== childCount
      || instancesCache.remoteCount !== remoteCount
    ) {
      const names = group ? sceneNames(group) : fallbackRemote.instances;
      const list = allInstancesInScene(catalog, activeAssembly, names, { finish });
      const byMaterial = new Map();
      for (const inst of list) {
        let bucket = byMaterial.get(inst.material);
        if (!bucket) { bucket = []; byMaterial.set(inst.material, bucket); }
        bucket.push(inst);
      }
      instancesCache = { catalog, assembly: activeAssembly, group, head, finish, childCount, remoteCount, list, byMaterial };
    }
    return instancesCache;
  }

  function indexWithLiveFeatures(baseIndex, activeFile, activeAssembly) {
    const live = featuresInView() || [];
    if (!live.length) return baseIndex;
    const prepared = prepareSearchIndex(baseIndex);
    const missing = [];
    for (const feature of live) {
      if (!feature?.key) continue;
      if (prepared.byFeatureKey.has(feature.key.toLowerCase())) continue;
      missing.push(feature);
    }
    if (!missing.length) return baseIndex;
    const sig = `${activeFile || ""}|${missing.map(f => f.key).join("\n")}`;
    if (mergedIndexCache && mergedIndexCache.base === baseIndex && mergedIndexCache.sig === sig) {
      return mergedIndexCache.index;
    }
    const extra = missing.map(f => featureToSearchItem(f, activeFile, activeAssembly));
    const index = { version: baseIndex.version, builtAt: baseIndex.builtAt, items: [...baseIndex.items, ...extra] };
    mergedIndexCache = { base: baseIndex, sig, index };
    return index;
  }

  function primaryLinks() {
    return [...results.querySelectorAll("a[data-primary-result]")];
  }

  function setActive(index) {
    const links = primaryLinks();
    links.forEach((link, i) => link.classList.toggle("is-active", i === index));
    activeIndex = index;
    if (index >= 0 && links[index]) {
      links[index].scrollIntoView({ block: "nearest" });
      input.setAttribute("aria-activedescendant", links[index].id);
    } else {
      input.removeAttribute("aria-activedescendant");
    }
  }

  function hideResults() {
    results.hidden = true;
    activeIndex = -1;
    input.removeAttribute("aria-activedescendant");
    if (!input.value.trim()) {
      results.replaceChildren();
      status.textContent = "";
    }
  }

  function closeIfOpen() {
    if (results.hidden && !(host.contains(document.activeElement) && input.value)) return false;
    const hadFocus = host.contains(document.activeElement);
    input.value = "";
    lastQuery = "";
    results.replaceChildren();
    status.textContent = "";
    hideResults();
    if (hadFocus) input.focus({ preventScroll: true });
    return true;
  }

  function actionForItem(item, activeFile) {
    const catalogById = materialIndex(state.materialCatalog);
    if (item.type === "material" && item.materialId) {
      const href = "/parts#" + materialHash(item.materialId, searchView);
      return { href, open: () => openMaterial(item.materialId, true, searchView) };
    }
    if (item.type === "stock") {
      const rawId = item.materialId || item.href?.match(/#material:([^?&]+)/)?.[1];
      if (rawId) {
        const id = decodeURIComponent(rawId);
        const href = "/parts#" + materialHash(id, costView);
        return { href, open: () => openMaterial(id, true, costView) };
      }
    }
    if (item.type === "location" && item.materialId && item.instance) {
      const multiAssembly = Boolean(item.multiAssembly);
      const view = {
        tab: "location",
        panel: "materials",
        instance: item.instance,
        ...(multiAssembly && item.assemblyId ? { assembly: item.assemblyId } : {}),
      };
      const href = "/parts#" + locationMaterialHash(item.materialId, {
        assembly: item.assemblyId || null,
        instance: item.instance,
        multiAssembly,
      });
      return { href, open: () => openMaterial(item.materialId, true, view) };
    }
    if (item.type === "location" && item.assemblyId && item.instance) {
      const view = { instance: item.instance };
      const href = "/parts#" + materialHash(item.assemblyId, view);
      return { href, open: () => openMaterial(item.assemblyId, true, view) };
    }
    if (item.type === "feature" && item.featureKey) {
      const file = item.file || activeFile || DEFAULT_FEATURE_FILE;
      const href = featureUrl(item.featureKey, file);
      return {
        href,
        open: async () => {
          if (state.mountedDetail?.file === file) {
            const { selectComponent } = await import("./component-picker.js");
            selectComponent(item.featureKey);
            const { findWhenMounted } = await import("./pick-find.js");
            findWhenMounted(file, `feature: ${item.featureKey}`);
          } else {
            const url = new URL(href, location.origin);
            if (location.pathname === url.pathname && url.hash) location.hash = url.hash;
            else location.href = url.href;
          }
        },
      };
    }
    if (item.type === "plate" && item.materialId) {
      const view = { view: "print" };
      const href = item.href || "/parts#" + materialHash(item.materialId, view);
      return { href, open: () => openMaterial(item.materialId, true, view) };
    }
    if (item.type === "sim" && item.materialId) {
      const view = { view: "sim", ...(item.viewParam ? { simId: item.viewParam } : {}) };
      const href = item.href || "/parts#" + materialHash(item.materialId, view);
      return { href, open: () => openMaterial(item.materialId, true, view) };
    }
    if (item.type === "fit" && item.materialId) {
      const view = { view: "fit", ...(item.viewParam ? { fitHost: item.viewParam } : {}) };
      const href = item.href || "/parts#" + materialHash(item.materialId, view);
      return { href, open: () => openMaterial(item.materialId, true, view) };
    }
    if (item.type === "bench" && item.materialId) {
      const view = { view: "bench", ...(item.viewParam ? { benchCase: item.viewParam } : {}) };
      const href = item.href || "/parts#" + materialHash(item.materialId, view);
      return { href, open: () => openMaterial(item.materialId, true, view) };
    }
    if (item.type === "pcb" && item.materialId) {
      const view = { view: "pcb" };
      const href = item.href || "/parts#" + materialHash(item.materialId, view);
      return { href, open: () => openMaterial(item.materialId, true, view) };
    }
    if (item.type === "drawing" && item.materialId) {
      const mat = catalogById.get(item.materialId);
      const hasDrawing = mat?.documents?.some(doc => doc.kind === "engineering-drawing" && doc.path.endsWith(".pdf"));
      if (hasDrawing) {
        const docPath = item.path || (item.href?.startsWith("/read/") ? decodeURIComponent(item.href.slice(6).split("?")[0]) : null);
        const href = item.href || "/parts#" + materialHash(item.materialId, searchView);
        return {
          href,
          open: () => openMaterial(item.materialId, true, { panel: "materials", view: "drawing", ...(docPath ? { drawingPath: docPath } : {}) }),
        };
      }
    }
    const href = item.href || "/parts";
    return { href, open: () => navigateToUrl(href) };
  }

  function bindNavigation(link, open) {
    link.addEventListener("click", (event) => {
      if (event.metaKey || event.ctrlKey || event.shiftKey || event.altKey) return;
      event.preventDefault();
      input.value = "";
      lastQuery = "";
      results.replaceChildren();
      status.textContent = "";
      hideResults();
      navigate(open);
    });
  }

  function installedAction(assembly, instance, labelText, destination, { multiAssembly = false } = {}) {
    const materialId = instance.material;
    const view = {
      tab: "location",
      panel: "materials",
      instance: instance.name,
      ...(multiAssembly ? { assembly } : {}),
    };
    const link = document.createElement("a");
    link.href = `/parts#${locationMaterialHash(materialId, { assembly, instance: instance.name, multiAssembly })}`;
    const title = document.createElement("strong");
    title.textContent = labelText;
    link.append(title);
    bindNavigation(link, () => openMaterial(materialId, true, view));
    destination.append(link);
    return link;
  }

  function renderPrimaryLink({ item, hit, href, open, metaText, query, optionIndex, destination }) {
    const link = document.createElement("a");
    link.href = href;
    link.id = `${idPrefix}${optionIndex}`;
    link.dataset.primaryResult = "";

    const head = document.createElement("span");
    head.className = "material-search-head";
    const title = document.createElement("strong");
    appendHighlighted(title, item.title, query);
    head.append(title);

    const badgeLabel = item.badge || TYPE_BADGES[item.type] || "";
    if (badgeLabel) {
      const badge = document.createElement("span");
      badge.className = "material-search-badge";
      badge.dataset.type = item.type || "page";
      badge.textContent = badgeLabel;
      head.append(badge);
    }
    link.append(head);

    if (metaText) {
      const meta = document.createElement("span");
      meta.className = "material-search-meta";
      meta.textContent = metaText;
      link.append(meta);
    }

    const clue = buildClue(hit, item, query);
    if (clue) link.append(clue);

    bindNavigation(link, open);
    destination.append(link);
    return link;
  }

  function buildClue(hit, item, query) {
    const el = document.createElement("span");
    el.className = "material-search-clue";
    if (hit.match === "suggestion") {
      if (hit.unmatched?.length) {
        el.textContent = `Possible match · unmatched: ${hit.unmatched.join(", ")}`;
        return el;
      }
      if (hit.corrections?.length) {
        el.textContent = `Spelling: ${hit.corrections.map(({ from, to }) => `${from} → ${to}`).join(", ")}`;
        return el;
      }
    }
    if (hit.matchedOn?.text) {
      if (hit.matchedOn.text.toLowerCase() === String(item.title || "").toLowerCase()) return null;
      el.append(document.createTextNode(`${hit.matchedOn.label}: `));
      appendHighlighted(el, hit.matchedOn.text, query);
      return el;
    }
    return null;
  }

  function renderBanner(text) {
    const banner = document.createElement("p");
    banner.className = "material-search-banner";
    banner.textContent = text;
    results.append(banner);
  }

  function renderEmpty(text) {
    const empty = document.createElement("p");
    empty.className = "material-search-empty";
    empty.textContent = text;
    results.append(empty);
  }

  function update() {
    if (disposed) return;
    const expanded = new Set(
      [...results.querySelectorAll(".material-search-locations[open]")]
        .map(node => node.closest(".material-search-entry")?.dataset.material)
        .filter(Boolean),
    );
    const query = input.value.trim();
    const sameQuery = query === lastQuery;
    const previousActive = sameQuery ? activeIndex : -1;
    lastQuery = query;

    results.replaceChildren();
    if (!query) {
      hideResults();
      return;
    }
    results.hidden = false;

    if (!indexCache) {
      fetchSearchIndex().then(loaded => {
        if (!disposed && loaded && input.value.trim()) update();
      });
    }

    const activeFile = state.mountedDetail?.sourceFile || state.mountedDetail?.file || null;
    const activeOwner = activeFile ? materialForFile(state.materialCatalog, activeFile) : null;
    const activeAssembly = activeOwner?.kind === "assembly" ? activeOwner.id : null;
    const { list: mountedList, byMaterial: mountedByMaterial } = mountedInstances(activeAssembly);

    if (!indexCache && catalogPending() && !state.materialCatalog?.materials?.length) {
      renderEmpty("Loading…");
      status.textContent = "Loading…";
      setActive(-1);
      return;
    }

    let searchResult;
    let fromFullSite = false;

    if (indexCache) {
      const index = indexWithLiveFeatures(indexCache, activeFile, activeAssembly);
      searchResult = searchSite(index, query, {
        types: VIEWER_TYPES,
        activeAssembly,
        activeFile,
        exactIdOnly: true,
        limit: 40,
      });
      if (!searchResult.hits.length || searchResult.match !== "exact") {
        const full = searchSite(index, query, {
          activeAssembly,
          activeFile,
          exactIdOnly: true,
          limit: 40,
        });
        if ((!searchResult.hits.length && full.hits.length) || (searchResult.match !== "exact" && full.match === "exact")) {
          searchResult = full;
          fromFullSite = true;
        }
      }
    } else {
      const featureFile = activeFile || DEFAULT_FEATURE_FILE;
      if (indexFailed && !fallbackRemote.pending && fallbackRemote.file !== featureFile) {
        const request = { file: featureFile, features: [], instances: [], pending: true };
        fallbackRemote = request;
        fetch(`/api/features?file=${encodeURIComponent(featureFile)}`)
          .then(r => (r.ok ? r.json() : { features: [], instances: [] }))
          .then(data => {
            if (fallbackRemote !== request) return;
            request.features = data.features || [];
            request.instances = data.instances || [];
            request.pending = false;
            if (!disposed && !indexCache && input.value.trim()) update();
          })
          .catch(() => { if (fallbackRemote === request) request.pending = false; });
      }
      const combinedFeatures = new Map(fallbackRemote.features.map(f => [f.key, f]));
      for (const f of featuresInView() || []) combinedFeatures.set(f.key, f);
      searchResult = fallbackSearch(query, {
        activeAssembly,
        activeOwner,
        activeFile,
        mountedInstancesList: mountedList,
        liveFeatures: [...combinedFeatures.values()],
      });
    }

    const hits = searchResult.hits || [];
    const total = searchResult.total || hits.length;
    const suggested = searchResult.match === "suggestion";

    if (!hits.length) {
      renderEmpty("No matches. Try a part name, designator, feature, or HSM number.");
      status.textContent = "No matches. Try another description or part number.";
      setActive(-1);
      return;
    }

    if (suggested) {
      const hasUnmatched = hits.some(h => h.unmatched?.length);
      renderBanner(hasUnmatched
        ? "No exact matches — showing closest partial matches"
        : "No exact matches — showing closest spelling matches");
    } else if (fromFullSite) {
      renderBanner("No 3D or part matches — showing site-wide results");
    }

    const noun = suggested
      ? (total === 1 ? "possible match" : "possible matches")
      : (total === 1 ? "result" : "results");
    status.textContent = `${suggested ? "No exact matches · " : ""}${total} ${noun}${total > hits.length ? ` · showing the first ${hits.length}` : ""}`;

    const catalogById = materialIndex(state.materialCatalog);
    let optionIndex = 0;

    for (const hit of hits) {
      const item = hit.item;
      const { href, open } = actionForItem(item, activeFile);

      if (item.type === "material" && item.materialId) {
        const materialId = item.materialId;
        const m = catalogById.get(materialId);
        let metaText = m ? `${m.id} · ${m.kind}` : (item.subtitle || materialId);
        const counts = m ? cachedBomCounts(materialId) : null;
        if (counts?.total) metaText += " · " + bomCountText(counts);

        const entry = document.createElement("div");
        entry.className = "material-search-entry";
        entry.dataset.material = materialId;
        results.append(entry);

        renderPrimaryLink({ item, hit, href, open, metaText, query, optionIndex: optionIndex++, destination: entry });

        if (activeAssembly && activeOwner) {
          const instances = mountedByMaterial.get(materialId) || [];
          const multiAssembly = Array.isArray(item.locations)
            ? item.locations.some(loc => loc.multiAssembly)
            : multiAssemblyMaterial(state.materialCatalog, materialId);
          if (instances.length > 1) {
            const locations = document.createElement("details");
            locations.className = "material-search-locations";
            locations.open = expanded.has(materialId);
            const summary = document.createElement("summary");
            summary.textContent = `Show installed locations in ${activeOwner.description}`;
            locations.append(summary);
            for (const instance of instances) {
              installedAction(activeAssembly, instance, instance.label, locations, { multiAssembly })
                .classList.add("material-search-location");
            }
            entry.append(locations);
          } else if (instances.length === 1) {
            installedAction(activeAssembly, instances[0], `Show in ${activeOwner.description}`, entry, { multiAssembly })
              .classList.add("material-search-installed");
          }
        }
        continue;
      }

      renderPrimaryLink({
        item,
        hit,
        href,
        open,
        metaText: item.subtitle || item.meta || "",
        query,
        optionIndex: optionIndex++,
        destination: results,
      });
    }

    const links = primaryLinks();
    if (previousActive >= 0 && links.length) {
      setActive(Math.min(previousActive, links.length - 1));
    } else {
      setActive(-1);
    }
  }

  function dismissOutside(event) {
    if (!host.contains(event.target)) hideResults();
  }

  function onFilesChanged() {
    invalidateSearchIndex();
    fallbackRemote = { file: null, features: [], instances: [], pending: false };
    if (!disposed && input.value.trim()) update();
  }

  input.addEventListener("input", update);
  input.addEventListener("focus", () => {
    if (input.value.trim() && results.hidden) update();
  });
  host.addEventListener("keydown", (event) => {
    if (event.key === "Escape") {
      if (closeIfOpen()) {
        event.preventDefault();
        event.stopPropagation();
      }
      return;
    }
    if (event.key === "ArrowDown" || event.key === "ArrowUp") {
      if (results.hidden) {
        if (input.value.trim()) update();
        else return;
      }
      const links = primaryLinks();
      if (!links.length) return;
      event.preventDefault();
      const focusedIndex = links.indexOf(document.activeElement);
      const current = focusedIndex >= 0 ? focusedIndex : activeIndex;
      const next = event.key === "ArrowDown"
        ? (current < links.length - 1 ? current + 1 : 0)
        : (current > 0 ? current - 1 : links.length - 1);
      setActive(next);
      if (focusedIndex >= 0) links[next].focus();
      return;
    }
    if (event.key === "Enter") {
      if (event.target !== input) return;
      if (results.hidden && input.value.trim()) update();
      const links = primaryLinks();
      if (!links.length) return;
      event.preventDefault();
      const target = (activeIndex >= 0 && links[activeIndex]) || links[0];
      target.click();
    }
  });

  // A tap on iOS can blur the field before a result link activates, so dismissal tracks outside events.
  document.addEventListener("focusin", dismissOutside);
  document.addEventListener("pointerdown", dismissOutside);
  window.addEventListener(HSM_EVENTS.FILES_CHANGED, onFilesChanged);

  host.hasQuery = () => Boolean(input.value.trim());
  host.closeIfOpen = closeIfOpen;
  host.refresh = () => { if (input.value.trim() || !results.hidden) update(); };
  host.dispose = () => {
    disposed = true;
    document.removeEventListener("focusin", dismissOutside);
    document.removeEventListener("pointerdown", dismissOutside);
    window.removeEventListener(HSM_EVENTS.FILES_CHANGED, onFilesChanged);
  };
  return host;
}
