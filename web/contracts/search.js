// Unified site-wide search index schema, pre-tokenization and ranking engine.
import {
  normalizeText, searchWords, parseQuery, scoreFields, matchTerm,
  nearbySpelling, editDistance, qualityScore, objectName, objectSubjects, sameWords,
} from "./search-text.js";

export const SEARCH_INDEX_VERSION = 1;

export const SEARCH_CATEGORIES = Object.freeze([
  Object.freeze({ id: "all", label: "All", types: null }),
  Object.freeze({ id: "parts", label: "Parts", types: Object.freeze(["material", "stock"]) }),
  Object.freeze({ id: "locations", label: "Locations", types: Object.freeze(["location"]) }),
  Object.freeze({ id: "features", label: "Features", types: Object.freeze(["feature"]) }),
  Object.freeze({ id: "plates", label: "Plates", types: Object.freeze(["plate"]) }),
  Object.freeze({ id: "guides", label: "Guides", types: Object.freeze(["guide", "drawing"]) }),
  Object.freeze({ id: "wiring", label: "Wiring & PCB", types: Object.freeze(["wiring", "pcb"]) }),
  Object.freeze({ id: "sims", label: "Sims & Fits", types: Object.freeze(["sim", "fit", "bench"]) }),
  Object.freeze({ id: "changes", label: "Changes", types: Object.freeze(["change", "update"]) }),
  Object.freeze({ id: "pages", label: "Pages", types: Object.freeze(["page"]) }),
]);

export const SEARCH_CATEGORY_BY_ID = Object.freeze(
  Object.fromEntries(SEARCH_CATEGORIES.map((cat) => [cat.id, cat])),
);

const TYPE_TO_CATEGORY = new Map();
for (const cat of SEARCH_CATEGORIES) {
  if (!cat.types) continue;
  for (const type of cat.types) TYPE_TO_CATEGORY.set(type, cat.id);
}

export function categoryForType(type) {
  return TYPE_TO_CATEGORY.get(type) || "pages";
}

const SUBJECT_TYPES = new Set(["material", "location", "plate", "guide"]);
const ASSOCIATED_VIEW_ORDER = new Map([
  ["drawing", 0],
  ["plate", 1],
  ["pcb", 2],
  ["sim", 3],
  ["fit", 4],
  ["bench", 5],
]);

const preparedCache = new WeakMap();

// Pre-tokenizes every index item's fields once so keystroke searches run in <2 ms.
export function prepareSearchIndex(rawIndex) {
  if (!rawIndex || !Array.isArray(rawIndex.items)) {
    return {
      version: SEARCH_INDEX_VERSION,
      builtAt: null,
      entries: [],
      byUid: new Map(),
      byMaterialId: new Map(),
      associatedByMaterialId: new Map(),
      byFeatureKey: new Map(),
      byFeatureKeyNorm: new Map(),
    };
  }
  const cached = preparedCache.get(rawIndex);
  if (cached && cached.itemsRef === rawIndex.items && cached.count === rawIndex.items.length) {
    return cached.prepared;
  }

  const entries = [];
  const byUid = new Map();
  const byMaterialId = new Map();
  const associatedByMaterialId = new Map();
  const byFeatureKey = new Map();
  const byFeatureKeyNorm = new Map();

  for (const item of rawIndex.items) {
    if (!item || typeof item !== "object") continue;
    const category = item.category || categoryForType(item.type);
    const titleText = String(item.title ?? "");
    const titleWords = searchWords(titleText);
    const titleNorm = normalizeText(titleText);

    const fields = [];
    let titleField = null;
    const altSubjects = new Set();

    for (const rawField of item.fields || []) {
      if (!rawField || !rawField.t) continue;
      const words = searchWords(rawField.t);
      if (!words.length) continue;
      const weight = rawField.w ?? rawField.weight ?? 1;
      const field = {
        k: rawField.k || "text",
        w: weight,
        weight,
        t: rawField.t,
        words,
        norm: normalizeText(rawField.t),
        exactBoost: rawField.exactBoost || 0,
        subject: Boolean(rawField.subject),
        label: rawField.label || null,
      };
      if (field.k === "title" && !titleField) titleField = field;
      if (field.subject) {
        for (const s of objectSubjects(objectName(rawField.t))) altSubjects.add(s);
      }
      fields.push(field);
    }

    if (!titleField && titleWords.length) {
      titleField = {
        k: "title", w: 10, weight: 10, t: titleText,
        words: titleWords, norm: titleNorm, exactBoost: 0, subject: false, label: null,
      };
      fields.unshift(titleField);
    }

    const subjects = SUBJECT_TYPES.has(item.type) ? objectSubjects(objectName(titleText)) : [];
    const entry = {
      item,
      category,
      titleField,
      titleWords,
      titleNorm,
      subjects,
      altSubjects: [...altSubjects],
      fields,
    };
    entries.push(entry);

    if (item.uid) byUid.set(item.uid, entry);
    if (item.materialId) {
      const upper = String(item.materialId).toUpperCase();
      if (item.type === "material") {
        byMaterialId.set(upper, entry);
      } else if (ASSOCIATED_VIEW_ORDER.has(item.type)) {
        let list = associatedByMaterialId.get(upper);
        if (!list) { list = []; associatedByMaterialId.set(upper, list); }
        list.push(entry);
      }
    }
    if (item.type === "feature" && item.featureKey) {
      const fk = String(item.featureKey);
      byFeatureKey.set(fk.toLowerCase(), entry);
      const fkNorm = normalizeText(fk);
      if (fkNorm) byFeatureKeyNorm.set(fkNorm, entry);
    }
  }

  for (const list of associatedByMaterialId.values()) {
    list.sort((a, b) => (ASSOCIATED_VIEW_ORDER.get(a.item.type) ?? 99) - (ASSOCIATED_VIEW_ORDER.get(b.item.type) ?? 99)
      || (a.item.title || "").localeCompare(b.item.title || ""));
  }

  const prepared = {
    version: rawIndex.version ?? SEARCH_INDEX_VERSION,
    builtAt: rawIndex.builtAt ?? null,
    entries,
    byUid,
    byMaterialId,
    associatedByMaterialId,
    byFeatureKey,
    byFeatureKeyNorm,
  };
  preparedCache.set(rawIndex, { itemsRef: rawIndex.items, count: rawIndex.items.length, prepared });
  return prepared;
}

function emptyCounts() {
  const counts = { all: 0 };
  for (const cat of SEARCH_CATEGORIES) {
    if (cat.id !== "all") counts[cat.id] = 0;
  }
  return counts;
}

function computeCounts(hits) {
  const counts = emptyCounts();
  counts.all = hits.length;
  for (const hit of hits) {
    const cat = hit.item.category || categoryForType(hit.item.type);
    if (Object.hasOwn(counts, cat)) counts[cat]++;
  }
  return counts;
}

function compareHits(a, b) {
  return b.score - a.score
    || (b.item.date || "").localeCompare(a.item.date || "")
    || (a.item.title || "").localeCompare(b.item.title || "")
    || (a.item.uid || "").localeCompare(b.item.uid || "");
}

function finalizeResult(query, matchKind, allHits, category, limit) {
  const counts = computeCounts(allHits);
  const filtered = category && category !== "all"
    ? allHits.filter((hit) => (hit.item.category || categoryForType(hit.item.type)) === category)
    : allHits;
  const hits = limit > 0 ? filtered.slice(0, limit) : filtered;
  return {
    query,
    match: allHits.length ? matchKind : "none",
    total: filtered.length,
    counts,
    hits,
  };
}

function wholeFieldMatch(parsed, field) {
  if (!field.words.length) return false;
  if (sameWords(parsed.queryWords, field.words)) return true;
  if (field.norm && parsed.norm && field.norm === parsed.norm) return true;
  if (parsed.queryWords.length && field.words.length) {
    const qJoined = parsed.queryWords.join("");
    const fJoined = field.words.join("");
    if (qJoined === fJoined && (/^[a-z]{2,}$/.test(qJoined) || /^\d{4,}$/.test(qJoined))) {
      return true;
    }
  }
  return false;
}

function pickMatchedOn(matchedFields) {
  if (matchedFields.every((m) => m.field.k === "title")) return null;
  let best = null;
  for (const m of matchedFields) {
    if (m.field.k === "title" || !m.field.label || !m.field.t) continue;
    if (!best || m.pts > best.pts || (m.pts === best.pts && m.weight > best.weight)) {
      best = m;
    }
  }
  return best ? { label: best.field.label, text: best.field.t } : null;
}

function basePriority(entry, parsed) {
  const item = entry.item;
  const queryMatchesCopy = Boolean(item.genericCopy) && (
    parsed.queryWords.some((w) => /^\d+$/.test(w) && entry.titleWords.includes(w))
    || (parsed.terms.length >= 2 && entry.titleField && scoreFields(parsed, [entry.titleField]).score > 0)
  );
  if (typeof item.priority === "number") {
    if (item.genericCopy && queryMatchesCopy && item.priority < 0) return 0;
    return item.priority;
  }
  if (item.genericCopy) return queryMatchesCopy ? 0 : -8;
  if (item.type === "change" || item.type === "update") return -5;
  return 0;
}

function contextBoost(item, activeAssembly, activeFile) {
  if ((activeAssembly && item.assemblyId === activeAssembly) || (activeFile && item.file === activeFile)) {
    return 4;
  }
  return 0;
}

// Unified search across all indexed site entities with category counts, context boosts and suggestions.
export function searchSite(rawIndex, query, options = {}) {
  const {
    category = "all",
    limit = 60,
    activeAssembly = null,
    activeFile = null,
    types = null,
    excludeTypes = null,
    exactIdOnly = false,
  } = options;

  const rawQuery = String(query ?? "").trim();
  if (!rawQuery || !rawIndex?.items?.length) {
    return { query: rawQuery, match: "none", total: 0, counts: emptyCounts(), hits: [] };
  }

  const prepared = prepareSearchIndex(rawIndex);
  const typeAllow = types ? (types instanceof Set ? types : new Set(types)) : null;
  const typeExclude = excludeTypes ? (excludeTypes instanceof Set ? excludeTypes : new Set(excludeTypes)) : null;
  const allowed = (item) => (!typeAllow || typeAllow.has(item.type)) && (!typeExclude || !typeExclude.has(item.type));

  // Fast Path A: HSM material number (exact or leading-zero typing prefix).
  const hsmMatch = rawQuery.match(/^hsm[-\s]*(\d+)$/i);
  if (hsmMatch) {
    const rawDigits = hsmMatch[1];
    const canonical = "HSM-" + String(Number(rawDigits)).padStart(4, "0");
    if (rawDigits.startsWith("0") && rawDigits.length < 4) {
      const prefixHits = [];
      for (const [id, entry] of prepared.byMaterialId) {
        if (!allowed(entry.item)) continue;
        if (id === canonical) {
          prefixHits.push({ item: entry.item, score: 1e9, match: "exact", matchedOn: null, corrections: [], unmatched: [] });
        } else if (id.slice(4).startsWith(rawDigits)) {
          prefixHits.push({
            item: entry.item,
            score: 1000 - Number(id.slice(4)),
            match: "exact",
            matchedOn: null,
            corrections: [],
            unmatched: [],
          });
        }
      }
      if (prefixHits.length) {
        prefixHits.sort(compareHits);
        return finalizeResult(rawQuery, "exact", prefixHits, category, limit);
      }
    } else {
      const exactEntry = prepared.byMaterialId.get(canonical);
      if (exactEntry) {
        const idHits = [];
        if (allowed(exactEntry.item)) {
          idHits.push({ item: exactEntry.item, score: 1e9, match: "exact", matchedOn: null, corrections: [], unmatched: [] });
        }
        if (!exactIdOnly) {
          const associated = prepared.associatedByMaterialId.get(canonical) || [];
          associated.forEach((assoc, idx) => {
            if (!allowed(assoc.item)) return;
            idHits.push({
              item: assoc.item,
              score: 500 - idx,
              match: "exact",
              matchedOn: { label: "Part", text: canonical },
              corrections: [],
              unmatched: [],
            });
          });
        }
        if (idHits.length) {
          idHits.sort(compareHits);
          return finalizeResult(rawQuery, "exact", idHits, category, limit);
        }
      }
    }
  }

  // Fast Path B: Exact feature key (body::id, with optional leading feature:).
  const strippedFeature = rawQuery.replace(/^\s*feature\s*:\s*/i, "").trim();
  if (strippedFeature.includes("::")) {
    const featEntry = prepared.byFeatureKey.get(strippedFeature.toLowerCase())
      || prepared.byFeatureKeyNorm.get(normalizeText(strippedFeature));
    if (featEntry && allowed(featEntry.item)) {
      const featHits = [{
        item: featEntry.item,
        score: 1e9,
        match: "exact",
        matchedOn: null,
        corrections: [],
        unmatched: [],
      }];
      return finalizeResult(rawQuery, "exact", featHits, category, limit);
    }
  }

  const parsed = parseQuery(strippedFeature || rawQuery);
  if (!parsed.terms.length) {
    return { query: rawQuery, match: "none", total: 0, counts: emptyCounts(), hits: [] };
  }

  const { terms, joinedPairs } = parsed;
  const subjectMatch = (subjects) => {
    if (!subjects.length) return 0;
    let matched = 0;
    for (const subject of subjects) {
      const ok = terms.some((term) => {
        const m = matchTerm(term, [subject]);
        return m && (m.kind === "exact" || m.kind === "compound");
      }) || joinedPairs.some((pair) => pair.joined === subject);
      if (ok) matched++;
    }
    return matched / subjects.length;
  };

  const allHits = [];
  for (const entry of prepared.entries) {
    if (!allowed(entry.item)) continue;
    const res = scoreFields(parsed, entry.fields);
    if (!res.score) continue;

    let score = res.score;
    if (entry.titleField && wholeFieldMatch(parsed, entry.titleField)) score += 35;

    let maxExactBoost = 0;
    for (const field of entry.fields) {
      if (field.exactBoost > maxExactBoost && wholeFieldMatch(parsed, field)) {
        maxExactBoost = field.exactBoost;
      }
    }
    score += maxExactBoost;

    if (entry.subjects.length || entry.altSubjects.length) {
      score += Math.max(12 * subjectMatch(entry.subjects), 6 * subjectMatch(entry.altSubjects));
    }

    score += basePriority(entry, parsed);
    score += contextBoost(entry.item, activeAssembly, activeFile);

    const matchedOn = pickMatchedOn(res.matchedFields);
    allHits.push({
      item: entry.item,
      score,
      match: "exact",
      matchedOn,
      corrections: [],
      unmatched: [],
    });
  }

  if (allHits.length) {
    allHits.sort(compareHits);
    return finalizeResult(rawQuery, "exact", allHits, category, limit);
  }

  // Suggestion fallback when no exact match exists across any category.
  const maxCorrections = terms.length >= 2 ? 2 : 1;
  const suggestions = [];
  for (const entry of prepared.entries) {
    if (!allowed(entry.item)) continue;
    let score = 0, matched = 0;
    const corrections = [], unmatched = [], matchedFields = [];

    for (let i = 0; i < terms.length; i++) {
      const term = terms[i];
      let bestExact = null;
      for (const field of entry.fields) {
        const m = matchTerm(term, field.words);
        if (!m) continue;
        const pts = qualityScore(field.weight, m.kind, m.synonym);
        if (!bestExact || pts > bestExact.pts || (pts === bestExact.pts && field.weight > bestExact.weight)) {
          bestExact = { pts, weight: field.weight, field, kind: m.kind, synonym: m.synonym, termIndex: i, span: 1 };
        }
      }
      if (bestExact) {
        score += bestExact.pts;
        matched++;
        matchedFields.push(bestExact);
        continue;
      }

      const typed = term[0];
      let bestSpell = null;
      if (typed.length === 1 && /^[a-z]{4,}$/.test(typed[0].word)) {
        const needle = typed[0].word;
        for (const field of entry.fields) {
          for (const word of field.words) {
            if (!nearbySpelling(needle, word)) continue;
            const dist = editDistance(needle, word, 2);
            if (!bestSpell || field.weight > bestSpell.weight
              || (field.weight === bestSpell.weight && (dist < bestSpell.dist || (dist === bestSpell.dist && word < bestSpell.word)))) {
              bestSpell = { word, weight: field.weight, dist, field };
            }
          }
        }
      }
      if (bestSpell) {
        corrections.push({ from: typed[0].word, to: bestSpell.word });
        const pts = Math.max(0.1, bestSpell.weight - 1.0);
        score += pts;
        matched++;
        matchedFields.push({ pts, weight: bestSpell.weight, field: bestSpell.field, kind: "spelling", synonym: false, termIndex: i, span: 1 });
      } else {
        unmatched.push(typed.map(({ word }) => word).join(" "));
      }
    }

    if (!matched || corrections.length > maxCorrections || unmatched.length > 1) continue;
    if (unmatched.length && (terms.length < 2 || corrections.length)) continue;

    score += basePriority(entry, parsed);
    score += contextBoost(entry.item, activeAssembly, activeFile);

    let matchedOn = null;
    if (!matchedFields.every((m) => m.field.k === "title")) {
      let bestOther = null;
      for (const m of matchedFields) {
        if (m.field.k === "title" || !m.field.label || !m.field.t) continue;
        if (!bestOther || m.pts > bestOther.pts || (m.pts === bestOther.pts && m.weight > bestOther.weight)) bestOther = m;
      }
      if (bestOther) matchedOn = { label: bestOther.field.label, text: bestOther.field.t };
    }

    suggestions.push({
      item: entry.item,
      score,
      match: "suggestion",
      matchedOn,
      corrections,
      unmatched,
    });
  }

  suggestions.sort((a, b) => a.unmatched.length - b.unmatched.length
    || a.corrections.length - b.corrections.length
    || compareHits(a, b));
  return finalizeResult(rawQuery, "suggestion", suggestions, category, limit);
}
