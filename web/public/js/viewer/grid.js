// Guide cards link to documents and use their published covers.

import { state } from "./state.js";
import {
  parseQuery, scoreFields, searchWords, matchTerm, nearbySpelling, editDistance, qualityScore,
} from "/contracts/search-text.js";

// Guides — the PDFs this site hands over whole (/api/documents,
// web/contracts/documents.js), less the engineering drawings: a drawing is a
// document some material tags `engineering-drawing`, and that material's panel
// shows it. One card each: the cover, the title, the page and byte count, and
// an href that opens the in-app document reader.
//
// The cover is a committed PNG beside the PDF, served by the same `/thumbs/`
// route every other picture under hardware/ comes through — no thumbnail to
// render, nothing to mount lazily.
function readableBytes(n) {
  return n >= 1024 * 1024 ? `${(n / (1024 * 1024)).toFixed(1)} MB` : `${Math.round(n / 1024)} KB`;
}

function spellingFallbackScore(parsed, fields) {
  const { terms } = parsed;
  if (!terms.length || !fields.length) return 0;
  const maxCorrections = terms.length >= 2 ? 2 : 1;
  let score = 0;
  let corrections = 0;
  for (const term of terms) {
    let bestExact = 0;
    for (const field of fields) {
      const m = matchTerm(term, field.words);
      if (!m) continue;
      bestExact = Math.max(bestExact, qualityScore(field.weight, m.kind, m.synonym));
    }
    if (bestExact > 0) { score += bestExact; continue; }
    const typed = term[0];
    let bestSpell = null;
    if (typed.length === 1 && /^[a-z]{4,}$/.test(typed[0].word)) {
      const needle = typed[0].word;
      for (const field of fields) {
        for (const word of field.words) {
          if (!nearbySpelling(needle, word)) continue;
          const dist = editDistance(needle, word, 2);
          if (!bestSpell || field.weight > bestSpell.weight
            || (field.weight === bestSpell.weight && dist < bestSpell.dist)) {
            bestSpell = { weight: field.weight, dist };
          }
        }
      }
    }
    if (!bestSpell) return 0;
    corrections++;
    if (corrections > maxCorrections) return 0;
    score += Math.max(0.1, bestSpell.weight - 1.0);
  }
  return score;
}

export function buildGrid() {
  state.gridEl.replaceChildren();
  const drawings = new Set();
  for (const material of state.materialCatalog?.materials || []) for (const doc of material.documents || []) {
    if (doc.kind === "engineering-drawing") drawings.add(doc.path);
  }
  const guides = (state.documents || []).filter(doc => !drawings.has(doc.path));
  const node = (tag, className, text) => {
    const el = document.createElement(tag);
    if (className) el.className = className;
    if (text != null) el.textContent = text;
    return el;
  };
  if (!guides.length) {
    state.gridEl.append(node("p", "empty-state", "No guides yet."));
    return;
  }
  const search = node("div", "material-search");
  const label = node("label", "", "Find a guide");
  const input = node("input"); input.type = "search"; input.autocomplete = "off";
  input.placeholder = "Title or subject…"; input.value = new URLSearchParams(location.search).get("q") || "";
  input.setAttribute("aria-label", "Find a guide");
  label.append(input); search.append(label);
  const status = node("p", "document-search-status"); status.setAttribute("role", "status");
  document.getElementById("document-search-slot").replaceChildren(search, status);
  const shelf = node("div", "doc-shelf");
  const cards = guides.map((doc, order) => {
    const card = node("a", "card card-doc");
    card.href = "/read/" + doc.path.split("/").map(encodeURIComponent).join("/");
    let cover;
    if (doc.cover) {
      cover = node("img", "doc-cover"); cover.src = "/thumbs/" + doc.cover; cover.alt = ""; cover.loading = "lazy";
      if (doc.coverSize) [cover.width, cover.height] = doc.coverSize;
    } else {
      cover = node("div", "doc-cover placeholder", "PDF"); cover.setAttribute("aria-hidden", "true");
    }
    const caption = node("div", "label card-caption");
    const nameRow = node("span", "name-row"); nameRow.append(node("span", "name", doc.title));
    caption.append(nameRow, node("span", "dir", doc.subtitle || ""),
      node("span", "doc-scale", (doc.pages ? doc.pages + (doc.pages === 1 ? " page · " : " pages · ") : "") + readableBytes(doc.bytes)));
    card.append(cover, caption);
    const fields = [
      { weight: 10, words: searchWords(doc.title) },
      { weight: 6, words: searchWords(doc.subtitle) },
    ].filter(field => field.words.length);
    return { card, fields, order };
  });
  shelf.append(...cards.map(item => item.card));
  const empty = node("div", "document-empty"); empty.append(node("p", "", "No guides match this search."));
  const clear = node("button", "", "Clear search"); clear.type = "button";
  clear.addEventListener("click", () => { input.value = ""; render(); input.focus(); });
  empty.append(clear); state.gridEl.append(shelf, empty);
  function render() {
    const raw = input.value.trim();
    let shown = 0;
    let suggested = false;
    if (!raw) {
      for (const item of cards) item.card.hidden = false;
      shelf.replaceChildren(...cards.map(item => item.card));
      shown = cards.length;
    } else {
      const parsed = parseQuery(raw);
      let scored = [];
      if (parsed.terms.length) {
        for (const item of cards) {
          const res = scoreFields(parsed, item.fields);
          if (res.score > 0) scored.push({ item, score: res.score });
        }
        if (!scored.length) {
          for (const item of cards) {
            const score = spellingFallbackScore(parsed, item.fields);
            if (score > 0) scored.push({ item, score });
          }
          suggested = scored.length > 0;
        }
      }
      scored.sort((a, b) => b.score - a.score || a.item.order - b.item.order);
      const visible = new Set(scored.map(hit => hit.item));
      for (const item of cards) item.card.hidden = !visible.has(item);
      shelf.replaceChildren(
        ...scored.map(hit => hit.item.card),
        ...cards.filter(item => !visible.has(item)).map(item => item.card),
      );
      shown = scored.length;
    }
    empty.hidden = shown > 0;
    status.textContent = (suggested ? "Closest match · " : "") + shown + (shown === 1 ? " guide" : " guides");
    const url = new URL(location.href);
    if (raw) url.searchParams.set("q", raw); else url.searchParams.delete("q");
    if (url.href !== location.href) history.replaceState(history.state, "", url);
  }
  input.addEventListener("input", render);
  input.addEventListener("keydown", event => { if (event.key === "Escape") { input.value = ""; render(); } });
  render();
}
