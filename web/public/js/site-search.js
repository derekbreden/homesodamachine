// Site-wide header search across parts, installed locations, features, print plates, guides, wiring, sims and updates.
import { HSM_EVENTS } from "/contracts/client-events.js";

const DISPLAY_LIMIT = 20;
const CLUE_MAX_LENGTH = 70;
const SVG_NS = "http://www.w3.org/2000/svg";

const ICON_SHAPES = {
  location: [
    ["circle", { cx: "12", cy: "12", r: "6" }],
    ["circle", { cx: "12", cy: "12", r: "1.75" }],
    ["path", { d: "M12 2v4M12 18v4M2 12h4M18 12h4" }],
  ],
  part: [
    ["path", { d: "M12 3 4 7.5v9L12 21l8-4.5v-9L12 3Z" }],
    ["path", { d: "M12 12 4 7.5M12 12l8-4.5M12 12v9" }],
  ],
  feature: [
    ["path", { d: "M4 8V5a1 1 0 0 1 1-1h3M16 4h3a1 1 0 0 1 1 1v3M20 16v3a1 1 0 0 1-1 1h-3M8 20H5a1 1 0 0 1-1-1v-3" }],
    ["circle", { cx: "12", cy: "12", r: "2.5" }],
  ],
  plate: [
    ["path", { d: "M12 3 3 8l9 5 9-5-9-5Z" }],
    ["path", { d: "m3 12.5 9 5 9-5" }],
    ["path", { d: "m3 17 9 5 9-5" }],
  ],
  guide: [
    ["path", { d: "M2 5.5A2.5 2.5 0 0 1 4.5 3H12v17H4.5A2.5 2.5 0 0 0 2 22V5.5Z" }],
    ["path", { d: "M22 5.5A2.5 2.5 0 0 0 19.5 3H12v17h7.5a2.5 2.5 0 0 1 2.5 2V5.5Z" }],
  ],
  drawing: [
    ["path", { d: "M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8Z" }],
    ["path", { d: "M14 2v6h6M8 13h8M8 17h5" }],
  ],
  sim: [
    ["path", { d: "M3 12h3.5l2.5-7 4 14 2.5-7H21" }],
  ],
  wiring: [
    ["path", { d: "M9 3v5M15 3v5M6 8h12v3a6 6 0 0 1-12 0V8ZM12 17v4" }],
  ],
  pcb: [
    ["rect", { x: "7", y: "7", width: "10", height: "10", rx: "1.5" }],
    ["path", { d: "M9 3v4M15 3v4M9 17v4M15 17v4M3 9h4M3 15h4M17 9h4M17 15h4" }],
  ],
  fit: [
    ["path", { d: "M4 6h16M7 6v12l3-3M17 6v12l-3-3M10 10h4" }],
  ],
  change: [
    ["circle", { cx: "12", cy: "12", r: "8.5" }],
    ["path", { d: "M12 7.5V12l3 2" }],
  ],
  page: [
    ["circle", { cx: "12", cy: "12", r: "8.5" }],
    ["path", { d: "m15.5 8.5-2.2 5.3-5.3 2.2 2.2-5.3 5.3-2.2Z" }],
  ],
};

function iconKeyFor(type, category) {
  if (type === "location") return "location";
  if (type === "material" || type === "stock") return "part";
  if (type === "feature") return "feature";
  if (type === "plate") return "plate";
  if (type === "drawing") return "drawing";
  if (type === "guide") return "guide";
  if (type === "sim") return "sim";
  if (type === "wiring") return "wiring";
  if (type === "pcb") return "pcb";
  if (type === "fit" || type === "bench") return "fit";
  if (type === "change" || type === "update") return "change";
  if (category === "parts") return "part";
  if (category === "locations") return "location";
  if (category === "features") return "feature";
  if (category === "plates") return "plate";
  if (category === "guides") return "guide";
  if (category === "wiring") return "wiring";
  if (category === "sims") return "sim";
  if (category === "changes") return "change";
  return "page";
}

function createCategoryIcon(type, category) {
  const svg = document.createElementNS(SVG_NS, "svg");
  svg.setAttribute("viewBox", "0 0 24 24");
  svg.setAttribute("width", "18");
  svg.setAttribute("height", "18");
  svg.setAttribute("fill", "none");
  svg.setAttribute("stroke", "currentColor");
  svg.setAttribute("stroke-width", "1.75");
  svg.setAttribute("stroke-linecap", "round");
  svg.setAttribute("stroke-linejoin", "round");
  svg.setAttribute("aria-hidden", "true");
  const shapes = ICON_SHAPES[iconKeyFor(type, category)] || ICON_SHAPES.page;
  for (const [tag, attrs] of shapes) {
    const node = document.createElementNS(SVG_NS, tag);
    for (const [k, v] of Object.entries(attrs)) node.setAttribute(k, v);
    svg.append(node);
  }
  return svg;
}

function appendHighlighted(parent, text, query, highlightRanges) {
  const str = String(text ?? "");
  if (!str) return;
  const ranges = query && highlightRanges ? highlightRanges(str, query) : [];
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

function snippetAroundMatch(text, query, highlightRanges, maxLen = CLUE_MAX_LENGTH) {
  const str = String(text ?? "").replace(/\s+/g, " ").trim();
  if (str.length <= maxLen) return str;
  const ranges = query && highlightRanges ? highlightRanges(str, query) : [];
  if (!ranges.length) {
    return str.slice(0, maxLen - 1).trimEnd() + "…";
  }
  const [matchStart, matchEnd] = ranges[0];
  let start = Math.max(0, matchStart - Math.floor((maxLen - (matchEnd - matchStart)) / 2));
  let end = Math.min(str.length, start + maxLen);
  if (end - start < maxLen) start = Math.max(0, end - maxLen);
  if (start > 0) {
    const space = str.indexOf(" ", start);
    if (space !== -1 && space < matchStart && space - start < 14) start = space + 1;
  }
  if (end < str.length) {
    const space = str.lastIndexOf(" ", end);
    if (space > matchEnd && end - space < 14) end = space;
  }
  return `${start > 0 ? "…" : ""}${str.slice(start, end).trim()}${end < str.length ? "…" : ""}`;
}

function isEditableTarget(target) {
  if (!(target instanceof Element)) return false;
  return Boolean(target.closest('input, textarea, select, [contenteditable=""], [contenteditable="true"], [contenteditable="plaintext-only"]'))
    || Boolean(target.isContentEditable);
}

function hasOpenDialog() {
  return Boolean(document.querySelector("dialog[open]"));
}

const form = document.getElementById("site-search");
if (form) mountSearch(form);

function mountSearch(form) {
  const input = document.getElementById("site-search-input");
  const status = document.getElementById("site-search-status");
  const results = document.getElementById("site-search-results");
  if (!input || !status || !results) return;

  let indexPromise = null;
  let loadedIndex = null;
  let indexEpoch = 0;
  let contractsPromise = null;
  let loadedContracts = null;
  let timer = null;
  let pending = null;
  let revision = 0;
  let activeCategory = "all";
  let expandedAll = false;
  let activeIndex = -1;
  let resultLinks = [];
  let lastQuery = input.value;

  function ensureContracts() {
    if (loadedContracts) return Promise.resolve(loadedContracts);
    contractsPromise ??= Promise.all([
      import("/contracts/search.js"),
      import("/contracts/search-text.js"),
    ]).then(([search, text]) => {
      loadedContracts = { ...search, ...text };
      return loadedContracts;
    }).catch((error) => {
      contractsPromise = null;
      throw error;
    });
    return contractsPromise;
  }

  function ensureIndex() {
    if (loadedIndex) return Promise.resolve(loadedIndex);
    if (indexPromise) return indexPromise;
    const epoch = indexEpoch;
    indexPromise = fetch("/api/search-index", { cache: "no-cache" })
      .then((response) => {
        if (!response.ok) throw new Error(`Search index returned ${response.status}`);
        return response.json();
      })
      .then((data) => {
        if (epoch === indexEpoch) loadedIndex = data;
        return data;
      })
      .catch((error) => {
        if (epoch === indexEpoch) indexPromise = null;
        throw error;
      });
    return indexPromise;
  }

  function warmUp() {
    Promise.all([ensureIndex(), ensureContracts()])
      .then(([index, contracts]) => {
        if (index && contracts) contracts.prepareSearchIndex(index);
      })
      .catch(() => {});
  }

  function invalidateIndex() {
    ++indexEpoch;
    indexPromise = null;
    loadedIndex = null;
    if (!results.hidden && input.value.trim()) refresh();
  }

  window.addEventListener(HSM_EVENTS.FILES_CHANGED, invalidateIndex);
  window.addEventListener(HSM_EVENTS.DEPLOY, (event) => {
    if (event.detail?.commitChanged !== false) invalidateIndex();
  });

  function show() {
    results.hidden = false;
    input.setAttribute("aria-expanded", "true");
  }

  function hide() {
    ++revision;
    clearTimeout(timer);
    timer = null;
    pending = null;
    resultLinks = [];
    activeIndex = -1;
    results.hidden = true;
    input.setAttribute("aria-expanded", "false");
    input.removeAttribute("aria-activedescendant");
    status.textContent = "";
  }

  function syncActive(scroll = false) {
    for (let i = 0; i < resultLinks.length; i++) {
      resultLinks[i].classList.toggle("is-active", i === activeIndex);
    }
    const active = activeIndex >= 0 ? resultLinks[activeIndex] : null;
    if (active) {
      input.setAttribute("aria-activedescendant", active.id);
      if (scroll) active.scrollIntoView({ block: "nearest" });
    } else {
      input.removeAttribute("aria-activedescendant");
    }
  }

  function renderMessage(text, className = "nav-search-message") {
    resultLinks = [];
    activeIndex = -1;
    input.removeAttribute("aria-activedescendant");
    const p = document.createElement("p");
    p.className = className;
    p.textContent = text;
    results.replaceChildren(p);
    status.textContent = text;
  }

  function buildVisual(item, category) {
    const box = document.createElement("span");
    box.className = "nav-search-visual";
    box.setAttribute("aria-hidden", "true");
    const makeIcon = () => {
      const iconWrap = document.createElement("span");
      iconWrap.className = `nav-search-icon is-${category}`;
      iconWrap.append(createCategoryIcon(item.type, category));
      return iconWrap;
    };
    if (typeof item.thumb === "string" && item.thumb) {
      const img = document.createElement("img");
      img.className = "nav-search-thumb";
      img.src = item.thumb;
      img.alt = "";
      img.loading = "lazy";
      img.decoding = "async";
      img.addEventListener("error", () => box.replaceChildren(makeIcon()), { once: true });
      box.append(img);
    } else {
      box.append(makeIcon());
    }
    return box;
  }

  function buildEntry(hit, index, query, contracts) {
    const { item, match, matchedOn, corrections, unmatched } = hit;
    const category = item.category || contracts.categoryForType(item.type);
    const badgeText = item.badge || contracts.SEARCH_CATEGORY_BY_ID[category]?.label || item.type || "";

    const entry = document.createElement("div");
    entry.className = "nav-search-entry";

    const link = document.createElement("a");
    link.className = "nav-search-item";
    link.id = `site-search-opt-${index}`;
    link.dataset.searchResult = "";
    link.href = item.href || "#";

    const body = document.createElement("span");
    body.className = "nav-search-body";

    const head = document.createElement("span");
    head.className = "nav-search-head";

    const title = document.createElement("strong");
    title.className = "nav-search-title";
    appendHighlighted(title, item.title, query, contracts.highlightRanges);
    head.append(title);

    if (badgeText) {
      const badge = document.createElement("em");
      badge.className = `nav-search-badge is-${category}`;
      badge.textContent = badgeText;
      head.append(badge);
    }
    body.append(head);

    const viewLabels = Array.isArray(item.views)
      ? item.views.map((v) => (typeof v === "string" ? v : v?.label)).filter(Boolean)
      : [];
    const subtitle = typeof item.subtitle === "string" ? item.subtitle.trim() : "";

    if (subtitle || viewLabels.length) {
      const meta = document.createElement("span");
      meta.className = "nav-search-meta";
      if (subtitle) appendHighlighted(meta, subtitle, query, contracts.highlightRanges);
      if (viewLabels.length) {
        if (subtitle) meta.append(document.createTextNode(" · "));
        const views = document.createElement("span");
        views.className = "nav-search-views";
        views.textContent = viewLabels.join(" · ");
        meta.append(views);
      }
      body.append(meta);
    }

    if (match === "suggestion" && corrections?.length) {
      const clue = document.createElement("span");
      clue.className = "nav-search-clue";
      clue.textContent = `Spelling: ${corrections.map((c) => `${c.from} → ${c.to}`).join(", ")}`;
      body.append(clue);
    } else if (match === "suggestion" && unmatched?.length) {
      const clue = document.createElement("span");
      clue.className = "nav-search-clue";
      clue.textContent = `Possible match · unmatched: ${unmatched.join(", ")}`;
      body.append(clue);
    } else if (matchedOn?.text) {
      const clue = document.createElement("span");
      clue.className = "nav-search-clue";
      if (matchedOn.label) {
        const label = document.createElement("span");
        label.className = "nav-search-clue-label";
        label.textContent = `${matchedOn.label}: `;
        clue.append(label);
      }
      const snippet = snippetAroundMatch(matchedOn.text, query, contracts.highlightRanges);
      appendHighlighted(clue, snippet, query, contracts.highlightRanges);
      body.append(clue);
    }

    link.append(buildVisual(item, category), body);
    link.addEventListener("pointerenter", (event) => {
      if (event.pointerType !== "mouse" || activeIndex === index) return;
      activeIndex = index;
      syncActive(false);
    });
    entry.append(link);

    if (item.type === "material" && Array.isArray(item.locations) && item.locations.length) {
      const details = document.createElement("details");
      details.className = "nav-search-locations";
      const summary = document.createElement("summary");
      summary.textContent = item.locations.length === 1
        ? "Installed location"
        : `Installed locations (${item.locations.length})`;
      details.append(summary);
      for (const loc of item.locations) {
        const locLink = document.createElement("a");
        locLink.className = "nav-search-location";
        locLink.href = loc.href || "#";
        const locName = document.createElement("strong");
        appendHighlighted(locName, loc.label ?? loc.title ?? "", query, contracts.highlightRanges);
        locLink.append(locName);
        const assemblyLabel = loc.assemblyLabel ?? loc.meta ?? "";
        if (assemblyLabel) {
          const locAsm = document.createElement("span");
          appendHighlighted(locAsm, assemblyLabel, query, contracts.highlightRanges);
          locLink.append(locAsm);
        }
        details.append(locLink);
      }
      entry.append(details);
    }

    return { entry, link };
  }

  function renderResults(query, contracts, index, { restoreChipFocus = null, preserveScroll = false } = {}) {
    const prevScroll = preserveScroll ? (results.querySelector(".nav-search-list")?.scrollTop || 0) : 0;
    const prevActive = preserveScroll ? activeIndex : 0;

    let result = contracts.searchSite(index, query, {
      category: activeCategory,
      limit: expandedAll ? 0 : DISPLAY_LIMIT,
    });
    if (activeCategory !== "all" && !(result.counts?.[activeCategory] > 0) && result.counts?.all > 0) {
      activeCategory = "all";
      result = contracts.searchSite(index, query, {
        category: activeCategory,
        limit: expandedAll ? 0 : DISPLAY_LIMIT,
      });
    }

    if (!result.total && !result.counts?.all) {
      renderMessage(
        `No matches for "${query}". Try a part name, HSM number, valve code (V-K), print plate, or guide.`,
        "nav-search-empty",
      );
      return;
    }

    const children = [];

    if (result.match === "suggestion") {
      const banner = document.createElement("div");
      banner.className = "nav-search-banner";
      banner.setAttribute("role", "note");
      banner.textContent = "No exact matches — showing closest results";
      children.push(banner);
    }

    const nonEmptyCategories = contracts.SEARCH_CATEGORIES.filter(
      (cat) => cat.id !== "all" && (result.counts?.[cat.id] || 0) > 0,
    );
    if (nonEmptyCategories.length >= 2) {
      const filters = document.createElement("div");
      filters.className = "nav-search-filters";
      filters.setAttribute("role", "group");
      filters.setAttribute("aria-label", "Filter results by category");

      const chips = [
        { id: "all", label: "All", count: result.counts.all },
        ...nonEmptyCategories.map((cat) => ({
          id: cat.id,
          label: cat.label,
          count: result.counts[cat.id],
        })),
      ];

      for (const chipData of chips) {
        const chip = document.createElement("button");
        chip.type = "button";
        chip.className = "nav-search-chip";
        chip.dataset.category = chipData.id;
        chip.setAttribute("aria-pressed", chipData.id === activeCategory ? "true" : "false");
        const label = document.createElement("span");
        label.textContent = chipData.label;
        const count = document.createElement("span");
        count.className = "nav-search-chip-count";
        count.textContent = String(chipData.count);
        chip.append(label, document.createTextNode(" "), count);
        chip.addEventListener("mousedown", (event) => event.preventDefault());
        chip.addEventListener("click", (event) => {
          if (activeCategory === chipData.id) return;
          activeCategory = chipData.id;
          expandedAll = false;
          renderResults(query, contracts, index, {
            restoreChipFocus: event.detail === 0 ? chipData.id : null,
          });
        });
        filters.append(chip);
      }
      children.push(filters);
    }

    const list = document.createElement("div");
    list.className = "nav-search-list";
    resultLinks = [];
    result.hits.forEach((hit, i) => {
      const { entry, link } = buildEntry(hit, i, query, contracts);
      resultLinks.push(link);
      list.append(entry);
    });

    const expandAll = () => {
      expandedAll = true;
      renderResults(query, contracts, index, { preserveScroll: true });
    };

    const truncated = result.total > result.hits.length;
    if (truncated) {
      const more = document.createElement("button");
      more.type = "button";
      more.className = "nav-search-more";
      more.textContent = `Show all ${result.total} results`;
      more.addEventListener("mousedown", (event) => event.preventDefault());
      more.addEventListener("click", expandAll);
      list.append(more);
    }
    children.push(list);

    const footer = document.createElement("div");
    footer.className = "nav-search-footer";

    const footerCount = document.createElement("span");
    footerCount.className = "nav-search-footer-count";
    if (truncated) {
      footerCount.append(document.createTextNode(`Showing ${result.hits.length} of ${result.total} results`));
      const footerMore = document.createElement("button");
      footerMore.type = "button";
      footerMore.className = "nav-search-footer-more";
      footerMore.textContent = "Show all";
      footerMore.addEventListener("mousedown", (event) => event.preventDefault());
      footerMore.addEventListener("click", expandAll);
      footerCount.append(footerMore);
    } else {
      footerCount.textContent = `${result.total} result${result.total === 1 ? "" : "s"}`;
    }
    footer.append(footerCount);

    const hints = document.createElement("span");
    hints.className = "nav-search-hints";
    hints.setAttribute("aria-hidden", "true");
    const addHint = (key, label, sep) => {
      if (sep) hints.append(document.createTextNode(" · "));
      const kbd = document.createElement("kbd");
      kbd.textContent = key;
      hints.append(kbd, document.createTextNode(` ${label}`));
    };
    addHint("↑↓", "move", false);
    addHint("↵", "open", true);
    addHint("esc", "close", true);
    footer.append(hints);

    children.push(footer);
    results.replaceChildren(...children);

    activeIndex = resultLinks.length
      ? Math.min(Math.max(prevActive, 0), resultLinks.length - 1)
      : -1;
    syncActive(false);

    if (preserveScroll) list.scrollTop = prevScroll;
    if (restoreChipFocus) {
      const activeChip = results.querySelector(`.nav-search-chip[data-category="${restoreChipFocus}"]`);
      activeChip?.focus({ preventScroll: true });
    }
    const pressedChip = results.querySelector('.nav-search-chip[aria-pressed="true"]');
    pressedChip?.scrollIntoView({ inline: "nearest", block: "nearest" });

    status.textContent = `${result.total} result${result.total === 1 ? "" : "s"}${result.match === "suggestion" ? ", closest matches" : ""}`;
  }

  async function update() {
    clearTimeout(timer);
    timer = null;
    const query = input.value.trim();
    if (!query) {
      hide();
      return;
    }
    const request = ++revision;
    show();

    if (loadedIndex && loadedContracts) {
      try {
        renderResults(query, loadedContracts, loadedIndex);
      } catch {
        if (request === revision) renderMessage("Search is unavailable. Try again.");
      } finally {
        if (request === revision) pending = null;
      }
      return;
    }

    renderMessage("Searching…");
    try {
      const [index, contracts] = await Promise.all([ensureIndex(), ensureContracts()]);
      if (request !== revision) return;
      renderResults(query, contracts, index);
    } catch {
      if (request === revision) renderMessage("Search is unavailable. Try again.");
    } finally {
      if (request === revision) pending = null;
    }
  }

  function refresh() {
    pending = update();
    return pending;
  }

  function focusSearch() {
    input.focus();
    input.select();
    warmUp();
    if (input.value.trim() && results.hidden) refresh();
  }

  input.addEventListener("input", () => {
    warmUp();
    if (input.value !== lastQuery) {
      lastQuery = input.value;
      activeCategory = "all";
      expandedAll = false;
    }
    ++revision;
    clearTimeout(timer);
    timer = null;
    pending = null;
    if (!input.value.trim()) {
      hide();
    } else if (loadedIndex && loadedContracts) {
      refresh();
    } else {
      timer = setTimeout(refresh, 60);
    }
  });

  input.addEventListener("focus", () => {
    warmUp();
    if (input.value.trim() && results.hidden) refresh();
  });

  form.addEventListener("submit", async (event) => {
    event.preventDefault();
    if (!input.value.trim()) {
      input.focus();
      return;
    }
    if (results.hidden || timer || pending) {
      await (pending || refresh());
    }
    const target = (activeIndex >= 0 && resultLinks[activeIndex]) || resultLinks[0];
    if (target) target.click();
    else input.focus();
  });

  form.addEventListener("keydown", (event) => {
    if (event.key === "Escape") {
      if (results.hidden && !input.value) return;
      event.preventDefault();
      event.stopPropagation();
      input.value = "";
      lastQuery = "";
      activeCategory = "all";
      expandedAll = false;
      hide();
      input.focus();
      return;
    }
    if (event.key === "ArrowDown" || event.key === "ArrowUp") {
      if (results.hidden) {
        if (input.value.trim()) {
          event.preventDefault();
          refresh();
        }
        return;
      }
      if (!resultLinks.length) return;
      event.preventDefault();
      if (event.key === "ArrowDown") {
        activeIndex = activeIndex < resultLinks.length - 1 ? activeIndex + 1 : 0;
      } else {
        activeIndex = activeIndex > 0 ? activeIndex - 1 : resultLinks.length - 1;
      }
      syncActive(true);
      if (document.activeElement !== input) input.focus({ preventScroll: true });
    }
  });

  results.addEventListener("click", (event) => {
    const link = event.target.closest?.("a[href]");
    if (!link) return;
    if (event.button !== 0 || event.metaKey || event.ctrlKey || event.shiftKey || event.altKey) return;
    if (link.target || link.hasAttribute("download")) return;
    const url = new URL(link.href, location.href);
    if (url.origin === location.origin && url.pathname === location.pathname && url.hash) {
      setTimeout(() => {
        input.value = "";
        lastQuery = "";
        activeCategory = "all";
        expandedAll = false;
        hide();
      }, 0);
    }
  });

  document.addEventListener("keydown", (event) => {
    if (event.defaultPrevented || event.isComposing || hasOpenDialog()) return;
    if ((event.metaKey || event.ctrlKey) && !event.altKey && !event.shiftKey && event.key.toLowerCase() === "k") {
      event.preventDefault();
      focusSearch();
      return;
    }
    if (event.key === "/" && !event.metaKey && !event.ctrlKey && !event.altKey && !isEditableTarget(event.target)) {
      event.preventDefault();
      focusSearch();
    }
  });

  function dismissOutside(event) {
    if (!results.hidden && !form.contains(event.target)) hide();
  }

  document.addEventListener("focusin", dismissOutside);
  document.addEventListener("pointerdown", dismissOutside);

  if (input.value.trim()) {
    warmUp();
    refresh();
    input.focus({ preventScroll: true });
  }
}
