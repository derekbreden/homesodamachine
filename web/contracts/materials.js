// Engineering identities and relationships. Files are representations of materials;
// neither file names nor CAD solid counts allocate identities or quantities.
import { stepLocation } from "./step-locations.js";
import { instanceBody, instanceLabel } from "./features.js";
import {
  searchWords, searchTerms, termsMatch, parseQuery, scoreFields,
  matchTerm, nearbySpelling, editDistance, qualityScore,
  objectName, objectSubjects, sameWords,
} from "./search-text.js";
export { searchWords, searchTerms, termsMatch };
// A catalog response owns its lookup tables for as long as that revision is in use.
const catalogIndexes = new WeakMap();
function catalogIndex(catalog) {
  const materials = catalog?.materials;
  if (!materials) return null;
  let entry = catalogIndexes.get(materials);
  if (!entry || entry.count !== materials.length) {
    const byId = new Map(materials.map(material => [material.id, material]));
    entry = { count: materials.length, byId, bodyBindings: new Map(), derivedContexts: new Map(), locationAssemblies: null };
    catalogIndexes.set(materials, entry);
  }
  return entry;
}
export function materialIndex(catalog) {
  return catalogIndex(catalog)?.byId || new Map();
}

export function materialForFile(catalog, file) {
  file = stepLocation(file).file;
  return catalog?.materials?.find((m) => m.models?.some((model) => model.file === file && !model.context)) || null;
}

export function ownStepModel(catalog, id) {
  const models = materialIndex(catalog).get(id)?.models?.filter((m) => !m.type || m.type === "step") || [];
  return models.find((m) => !m.context) || null;
}

// Modeled assemblies that carry BOM geometry: root assemblies first (cost_root
// leading), then subassemblies or variants with their own STEP files.
export function locationAssemblies(catalog) {
  const entry = catalogIndex(catalog);
  if (!entry) return { roots: [], fallbacks: [] };
  if (entry.locationAssemblies) return entry.locationAssemblies;
  const rootOrder = [];
  if (catalog.cost_root) rootOrder.push(catalog.cost_root);
  for (const id of catalog.roots || []) if (!rootOrder.includes(id)) rootOrder.push(id);
  const rootSet = new Set(rootOrder);
  const roots = [];
  for (const id of rootOrder) {
    const material = entry.byId.get(id);
    const model = ownStepModel(catalog, id);
    if (material?.bom?.items?.length && model) roots.push({ id, material, model });
  }
  const fallbacks = [];
  for (const material of catalog.materials || []) {
    if (rootSet.has(material.id) || !material.bom?.items?.length) continue;
    const model = ownStepModel(catalog, material.id);
    if (model) fallbacks.push({ id: material.id, material, model });
  }
  entry.locationAssemblies = { roots, fallbacks };
  return entry.locationAssemblies;
}

function derivedContextModels(catalog, options = {}) {
  const entry = catalogIndex(catalog);
  if (!entry) return new Map();
  const key = JSON.stringify(options);
  if (entry.derivedContexts.has(key)) return entry.derivedContexts.get(key);
  const derived = new Map();
  const { roots, fallbacks } = locationAssemblies(catalog);
  for (const { id, model } of [...roots, ...fallbacks]) {
    for (const row of explodeBom(catalog, id, options)) {
      if (derived.has(row.material.id)) continue;
      if (occurrenceBindings(catalog, row.path, options).size > 0) {
        derived.set(row.material.id, { ...model, context: true });
      }
    }
  }
  entry.derivedContexts.set(key, derived);
  return derived;
}

export function hasDrawnLocation(catalog, id, options = {}) {
  return derivedContextModels(catalog, options).has(id);
}

// The site lists a model only when a material names it.
export function numberedModels(catalog, files) {
  const named = new Set((catalog?.materials || []).flatMap((m) => (m.models || []).map((model) => stepLocation(model.file).file)));
  return files.filter((file) => named.has(file));
}

// A context names an enclosing assembly to inspect, while the selected material
// retains its own identity and BOM. It does not claim the enclosing CAD file.
export function modelForMaterial(catalog, id, seen = new Set()) {
  if (seen.has(id)) return null;
  const material = materialIndex(catalog).get(id);
  const models = material?.models?.filter((m) => !m.type || m.type === "step") || [];
  const own = models.find((m) => !m.context) || models[0];
  if (own) return own;
  for (const context of material?.contexts || []) {
    const model = modelForMaterial(catalog, context.material, new Set([...seen, id]));
    if (model) return { ...model, context: true };
  }
  return derivedContextModels(catalog).get(id) || null;
}

export function bomItems(material, options = {}) {
  return (material?.bom?.items || []).filter((item) =>
    !item.when || Object.entries(item.when).every(([key, value]) => !options[key] || options[key] === value));
}

const ASIN_RE = /^B0[A-Z0-9]{8}$/i;
const CAD_SLUG_RE = /^[a-z0-9]+(?:-[a-z0-9]+){2,}$/i;
const GENERIC_BODY_RE = /(?:^|[-_])(?:screw|insert|washer|fastener)s?(?:[-_]\d+)?$|^cap-clamp-(?:top|bottom)-\d+$/i;

const SUPPLIER_HOSTS = new Map([
  ["amazon.com", { text: "Amazon" }],
  ["belmetric.com", { text: "BelMetric" }],
  ["freshwatersystems.com", { text: "Fresh Water Systems", words: ["fws", "freshwatersystems"] }],
  ["midwestbev.com", { text: "Midwest Beverage" }],
  ["draftwarehouse.com", { text: "Draft Warehouse" }],
  ["pisco.com", { text: "PISCO" }],
  ["lcsc.com", { text: "LCSC" }],
  ["riteav.com", { text: "RiteAV" }],
  ["kjmagnetics.com", { text: "K&J Magnetics" }],
  ["mouser.com", { text: "Mouser" }],
  ["boltsandnuts.com", { text: "BoltsandNuts" }],
  ["digikey.com", { text: "Digi-Key" }],
  ["mcmaster.com", { text: "McMaster-Carr" }],
  ["sendcutsend.com", { text: "SendCutSend" }],
  ["onlinemetals.com", { text: "OnlineMetals" }],
  ["jlcpcb.com", { text: "JLCPCB" }],
  ["bambulab.com", { text: "Bambu Lab" }],
]);

function supplierInfo(href) {
  if (!href) return null;
  try {
    const host = new URL(href).hostname.toLowerCase().replace(/^(?:www|shop)\./, "");
    const found = SUPPLIER_HOSTS.get(host) || (() => {
      const parts = host.split(".");
      const domain = parts.length >= 2 ? parts.slice(-2).join(".") : host;
      return SUPPLIER_HOSTS.get(domain) || (parts.length >= 2 ? { text: parts[parts.length - 2] } : { text: host });
    })();
    return { text: found.text, words: found.words || searchWords(found.text) };
  } catch {
    return null;
  }
}

function modelStem(file) {
  const base = stepLocation(file).file.split("/").at(-1) || "";
  return base.replace(/\.(?:step|stp|glb|gltf|dxf|stl|obj)$/i, "");
}

function classifyAlias(alias) {
  if (ASIN_RE.test(alias)) return "asin";
  if (/[\/_]/.test(alias) || CAD_SLUG_RE.test(alias)) return "cadAlias";
  return "alias";
}

// What search reads, built once per served catalog. Each material is indexed across
// separate fields so unrelated strings never bridge across field boundaries.
const searchIndexes = new WeakMap();
function searchIndex(catalog) {
  if (searchIndexes.has(catalog)) return searchIndexes.get(catalog);
  const direct = catalog.costs?.direct || {};
  const asinFromHref = (href) => href?.match(/\/dp\/([A-Z0-9]{10})/i)?.[1] || "";

  // Reverse BOM bindings attach each item's own placements and direct bodies to its material.
  const placementsById = new Map();
  const bodiesById = new Map();
  for (const parent of catalog.materials || []) {
    for (const item of parent.bom?.items || []) {
      const target = item.material;
      if (!target) continue;
      if (item.placements?.length) {
        let pSet = placementsById.get(target);
        if (!pSet) { pSet = new Set(); placementsById.set(target, pSet); }
        let bSet = bodiesById.get(target);
        if (!bSet) { bSet = new Set(); bodiesById.set(target, bSet); }
        for (const p of item.placements) {
          if (p.label) pSet.add(p.label);
          for (const b of p.bodies || []) bSet.add(b);
        }
      }
      if (item.bodies?.length) {
        let bSet = bodiesById.get(target);
        if (!bSet) { bSet = new Set(); bodiesById.set(target, bSet); }
        for (const b of item.bodies) bSet.add(b);
      }
    }
  }

  const materials = (catalog.materials || []).map((material) => {
    const primary = objectName(material.description);
    const descriptionWords = searchWords(material.description);
    const shortNameWords = material.shortName ? searchWords(material.shortName) : [];
    const manufacturerWords = searchWords(material.manufacturer_number);
    const fields = [];
    const pushField = (field, label, weight, text, extra = null) => {
      const words = searchWords(text);
      if (words.length) fields.push({ field, label, weight, words, text, ...(extra || {}) });
    };

    const descField = { field: "description", label: "Name", weight: 10, words: descriptionWords, text: material.description };
    if (descriptionWords.length) fields.push(descField);
    if (material.shortName) pushField("shortName", "Short name", 9, material.shortName);
    pushField("id", "Part number", 10, material.id, { idField: true });
    const hsmNum = String(material.id || "").match(/^HSM-(\d+)$/i);
    if (hsmNum) {
      fields.push({
        field: "idNumber", label: "Part number", weight: 7,
        words: [String(Number(hsmNum[1]))], text: material.id, idField: true,
      });
    }
    if (material.manufacturer_number) pushField("manufacturer", "Manufacturer number", 10, material.manufacturer_number);

    const humanAliases = [];
    const proseAliases = [];
    const asins = [];
    const seenAsin = new Set();

    for (const alias of material.aliases || []) {
      const kind = classifyAlias(alias);
      const words = searchWords(alias);
      if (!words.length) continue;
      if (kind === "asin") {
        const upper = alias.toUpperCase();
        if (!seenAsin.has(upper)) {
          seenAsin.add(upper);
          asins.push(words);
          fields.push({ field: "asin", label: "ASIN", weight: 6, words, text: upper });
        }
      } else if (kind === "alias") {
        humanAliases.push(words);
        fields.push({ field: "alias", label: "Also called", weight: 7, words, text: alias });
        if ((/\s/.test(alias) || /^[a-z]+$/i.test(alias)) && !/\b(for|from|to|with)\b/i.test(alias)) {
          proseAliases.push(alias);
        }
      } else {
        fields.push({ field: "cadAlias", label: "Also called", weight: 3.5, words, text: alias });
      }
    }

    const placementLabels = new Set();
    for (const label of placementsById.get(material.id) || []) {
      placementLabels.add(label.toLowerCase());
      pushField("placement", "Installed as", 7, label);
    }

    const seenBodyLabel = new Set();
    const seenBodyLeaf = new Set();
    for (const rawBody of bodiesById.get(material.id) || []) {
      const leaf = instanceBody(rawBody).split("/").at(-1);
      if (!leaf || GENERIC_BODY_RE.test(leaf)) continue;
      const cleanLabel = instanceLabel(leaf);
      const cleanKey = cleanLabel.toLowerCase();
      if (!placementLabels.has(cleanKey) && !seenBodyLabel.has(cleanKey)) {
        seenBodyLabel.add(cleanKey);
        pushField("location", "Location", 4.5, cleanLabel);
      }
      const leafKey = leaf.toLowerCase();
      if (!seenBodyLeaf.has(leafKey)) {
        seenBodyLeaf.add(leafKey);
        const leafWords = searchWords(leaf);
        const cleanWords = searchWords(cleanLabel);
        if (leafWords.length && !sameWords(leafWords, cleanWords)) {
          fields.push({ field: "location", label: "Location", weight: 4.5, words: leafWords, text: leaf });
        }
      }
    }

    const seenSuppliers = new Set();
    const seenListings = new Set();
    const seenStocks = new Set();
    for (const element of direct[material.id]?.elements || []) {
      if (element.kind === "price") {
        if (element.label && !seenListings.has(element.label)) {
          seenListings.add(element.label);
          pushField("listing", "Supplier listing", 3, element.label);
        }
        const code = asinFromHref(element.href);
        if (code && !seenAsin.has(code.toUpperCase())) {
          seenAsin.add(code.toUpperCase());
          const codeWords = searchWords(code);
          asins.push(codeWords);
          fields.push({ field: "asin", label: "ASIN", weight: 5, words: codeWords, text: code.toUpperCase() });
        }
        const supplier = supplierInfo(element.href);
        if (supplier && supplier.words.length && !seenSuppliers.has(supplier.text)) {
          seenSuppliers.add(supplier.text);
          fields.push({ field: "supplier", label: "Supplier", weight: 4, words: supplier.words, text: supplier.text });
        }
      } else if (element.kind === "stock") {
        if (element.label && !seenStocks.has(element.label)) {
          seenStocks.add(element.label);
          pushField("stock", "Stock", 2.5, element.label);
        }
        const code = asinFromHref(element.href);
        if (code && !seenAsin.has(code.toUpperCase())) {
          seenAsin.add(code.toUpperCase());
          const codeWords = searchWords(code);
          asins.push(codeWords);
          fields.push({ field: "asin", label: "ASIN", weight: 5, words: codeWords, text: code.toUpperCase() });
        }
        const supplier = supplierInfo(element.href);
        if (supplier && supplier.words.length && !seenSuppliers.has(supplier.text)) {
          seenSuppliers.add(supplier.text);
          fields.push({ field: "supplier", label: "Supplier", weight: 4, words: supplier.words, text: supplier.text });
        }
      }
    }

    const seenStems = new Set();
    for (const model of material.models || []) {
      const stem = modelStem(model.file);
      if (stem && !seenStems.has(stem)) {
        seenStems.add(stem);
        pushField("model", "Model", 1.5, stem);
      }
    }

    return {
      material,
      descField,
      descriptionWords,
      shortNameWords,
      subjects: objectSubjects(primary),
      shortSubjects: material.shortName ? objectSubjects(objectName(material.shortName)) : [],
      aliasSubjects: [...new Set(proseAliases.flatMap((name) => objectSubjects(objectName(name))))],
      humanAliases,
      manufacturer: manufacturerWords,
      asins,
      fields,
    };
  });

  const lines = new Map();
  for (const [id, cost] of Object.entries(direct)) {
    for (const element of cost.elements || []) {
      if (!["price", "stock", "supplies"].includes(element.kind)) continue;
      const line = lines.get(element.label) || { label: element.label, href: element.href || null, kinds: new Set(), holders: [] };
      line.kinds.add(element.kind);
      line.holders.push({ id, usd: element.usd || 0 });
      lines.set(element.label, line);
    }
  }
  const index = {
    materials,
    lines: [...lines.values()].filter((line) => !line.kinds.has("price")).map((line) => {
      const lineFields = [];
      const labelWords = searchWords(line.label);
      if (labelWords.length) lineFields.push({ field: "line", label: "Stock and supplies", weight: 2, words: labelWords, text: line.label });
      const code = asinFromHref(line.href);
      if (code) lineFields.push({ field: "asin", label: "ASIN", weight: 5, words: searchWords(code), text: code.toUpperCase() });
      const supplier = supplierInfo(line.href);
      if (supplier && supplier.words.length) lineFields.push({ field: "supplier", label: "Supplier", weight: 4, words: supplier.words, text: supplier.text });
      return { ...line, holders: line.holders.sort((a, b) => b.usd - a.usd), words: labelWords, fields: lineFields };
    }),
  };
  searchIndexes.set(catalog, index);
  return index;
}

// Search favors the named object, complete names and identifiers over incidental
// mentions in connected parts, aliases, supplier listings and model paths.
export function searchCatalog(catalog, query) {
  const rawQuery = String(query ?? "").trim();
  const parsed = parseQuery(rawQuery);
  if (!catalog || !parsed.terms.length) return [];
  const index = searchIndex(catalog), hits = [];

  const hsmMatch = rawQuery.match(/^hsm[-\s]*(\d+)$/i);
  if (hsmMatch) {
    const rawDigits = hsmMatch[1];
    const canonical = "HSM-" + String(Number(rawDigits)).padStart(4, "0");
    if (rawDigits.startsWith("0") && rawDigits.length < 4) {
      const prefixHits = [];
      for (const { material } of index.materials) {
        if (material.id === canonical) {
          prefixHits.push({ material, score: Number.MAX_SAFE_INTEGER });
        } else {
          const idMatch = material.id.match(/^HSM-(\d+)$/i);
          if (idMatch && idMatch[1].startsWith(rawDigits)) {
            prefixHits.push({ material, score: 1000 - Number(idMatch[1]) });
          }
        }
      }
      if (prefixHits.length) {
        return prefixHits.sort((a, b) => b.score - a.score || a.material.id.localeCompare(b.material.id));
      }
    } else {
      const identified = index.materials.find(({ material }) => material.id === canonical);
      if (identified) return [{ material: identified.material, score: Number.MAX_SAFE_INTEGER }];
    }
  }

  const { terms, queryWords, joinedPairs } = parsed;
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

  for (const entry of index.materials) {
    const result = scoreFields(parsed, entry.fields);
    if (!result.score) continue;
    let score = result.score;
    score += Math.max(
      12 * subjectMatch(entry.subjects),
      6 * subjectMatch(entry.aliasSubjects),
      6 * subjectMatch(entry.shortSubjects),
    );
    if (sameWords(queryWords, entry.descriptionWords)
      || (entry.shortNameWords.length && sameWords(queryWords, entry.shortNameWords))) {
      score += 24;
    } else if (entry.humanAliases.some((words) => sameWords(queryWords, words))) {
      score += 20;
    }
    if (entry.manufacturer.length && sameWords(queryWords, entry.manufacturer)) score += 100;
    if (entry.asins.some((words) => sameWords(queryWords, words))) score += 80;

    let matchedOn = null;
    if (!result.matchedFields.every((m) => m.field.field === "description")) {
      let bestOther = null;
      for (const m of result.matchedFields) {
        if (m.field.field === "description" || !m.field.text) continue;
        if (!bestOther || m.pts > bestOther.pts || (m.pts === bestOther.pts && m.weight > bestOther.weight)) {
          bestOther = m;
        }
      }
      if (bestOther) matchedOn = { field: bestOther.field.field, label: bestOther.field.label, text: bestOther.field.text };
    }
    hits.push({ material: entry.material, score, ...(matchedOn ? { matchedOn } : {}) });
  }

  const found = new Set(hits.map((hit) => hit.material.id));
  for (const line of index.lines) {
    if (line.holders.every((holder) => found.has(holder.id))) continue;
    const result = scoreFields(parsed, line.fields);
    if (result.score) hits.push({ line, score: result.score });
  }

  const compare = (a, b) => b.score - a.score || !!a.line - !!b.line
    || (a.material?.description || a.line?.label || "").localeCompare(b.material?.description || b.line?.label || "")
    || (a.material?.id || "").localeCompare(b.material?.id || "");
  if (hits.length) return hits.sort(compare);

  // With no complete match, retain nearby candidates explicitly as suggestions.
  // An unmatched remembered word stays visible; it never becomes a synonym.
  const maxCorrections = terms.length >= 2 ? 2 : 1;
  for (const { material, fields } of index.materials) {
    let score = 0, matched = 0;
    const corrections = [], unmatched = [];
    for (const term of terms) {
      let bestExact = null;
      for (const field of fields) {
        const m = matchTerm(term, field.words);
        if (!m) continue;
        const pts = qualityScore(field.weight, m.kind, m.synonym);
        if (!bestExact || pts > bestExact.pts) bestExact = { pts };
      }
      if (bestExact) { score += bestExact.pts; matched++; continue; }

      const typed = term[0];
      let bestSpell = null;
      if (typed.length === 1 && /^[a-z]{4,}$/.test(typed[0].word)) {
        const needle = typed[0].word;
        for (const field of fields) {
          for (const word of field.words) {
            if (!nearbySpelling(needle, word)) continue;
            const dist = editDistance(needle, word, 2);
            if (!bestSpell || field.weight > bestSpell.weight
              || (field.weight === bestSpell.weight && (dist < bestSpell.dist || (dist === bestSpell.dist && word < bestSpell.word)))) {
              bestSpell = { word, weight: field.weight, dist };
            }
          }
        }
      }
      if (bestSpell) {
        corrections.push({ from: typed[0].word, to: bestSpell.word });
        score += Math.max(0.1, bestSpell.weight - 1.0);
        matched++;
      } else {
        unmatched.push(typed.map(({ word }) => word).join(" "));
      }
    }
    if (!matched || corrections.length > maxCorrections || unmatched.length > 1) continue;
    if (unmatched.length && (terms.length < 2 || corrections.length)) continue;
    hits.push({ material, score, match: "suggestion", corrections, unmatched });
  }
  return hits.sort((a, b) => a.unmatched.length - b.unmatched.length
    || a.corrections.length - b.corrections.length || compare(a, b));
}

export function searchMaterials(catalog, query) {
  return searchCatalog(catalog, query).filter((hit) => hit.material).map((hit) => hit.material);
}

// Each occurrence keeps its full path, so a reused part can appear at multiple
// locations and its quantity is multiplied through those assembly levels.
export function explodeBom(catalog, id, options = {}) {
  const index = materialIndex(catalog), rows = [];
  function visit(parent, path, quantity, seen) {
    if (seen.has(parent)) return;
    const nextSeen = new Set([...seen, parent]);
    for (const [occurrence, item] of bomItems(index.get(parent), options).entries()) {
      const material = index.get(item.material);
      if (!material) continue;
      const rowPath = [...path, { ...item, occurrence }];
      const total = typeof quantity === "number" && typeof item.quantity === "number" ? quantity * item.quantity : null;
      rows.push({ material, item, path: rowPath, depth: path.length, quantity: total });
      visit(material.id, rowPath, total, nextSeen);
    }
  }
  visit(id, [], 1, new Set());
  return rows;
}

// Count tree entries. A row's physical quantity is listed separately in the BOM.
export function bomCounts(catalog, id, options = {}) {
  const rows = explodeBom(catalog, id, options);
  return { direct: rows.filter((row) => row.depth === 0).length, total: rows.length };
}

export function bomCountText({ direct, total }) {
  return `${direct} direct · ${total} total BOM item${total === 1 ? "" : "s"}`;
}

// A reader's documents are the PDFs of the material and its containing assemblies, one entry per path.
export function materialDocuments(catalog, id, options = {}) {
  const index = materialIndex(catalog), docs = new Map();
  function collect(material, inherited = false) {
    for (const doc of material?.documents || [])
      if (doc.path.endsWith(".pdf") && !docs.has(doc.path)) docs.set(doc.path, { ...doc, inherited, owner: material.description });
  }
  collect(index.get(id));
  for (const row of whereUsed(catalog, id, options)) collect(row.material, true);
  return [...docs.values()];
}

export function whereUsed(catalog, id, options = {}) {
  const index = materialIndex(catalog), parents = new Map(), result = [];
  for (const parent of index.values()) for (const item of bomItems(parent, options)) {
    if (!parents.has(item.material)) parents.set(item.material, []);
    parents.get(item.material).push({ parent, item });
  }
  function climb(child, path, quantity, seen) {
    for (const { parent, item } of parents.get(child) || []) {
      if (seen.has(parent.id)) continue;
      const ids = [parent.id, ...path];
      const total = typeof quantity === "number" && typeof item.quantity === "number" ? quantity * item.quantity : null;
      result.push({ material: parent, path: ids, quantity: total, unit: item.unit, direct: path.length === 1 });
      climb(parent.id, ids, total, new Set([...seen, parent.id]));
    }
  }
  climb(id, [id], 1, new Set([id]));
  return result;
}

export function materialUses(catalog, id, options = {}) {
  const materials = catalog?.materials || [];
  const incoming = (kind) => materials.filter((material) => material.relations?.some((relation) =>
    relation.material === id && relation.kind === kind));
  return { assemblies: whereUsed(catalog, id, options), tools: incoming("tool-for"), equipment: incoming("used-with") };
}

const normalizedBody = (name) => name.replace(/\/\d+$/, "");
export function matchesBody(name, binding) {
  const body = normalizedBody(name);
  return body === binding || body.startsWith(binding + "/");
}

// Bindings are relative to their assembly. Prefixes carry a subassembly's frame
// into its parent; compounds and text solids may all represent one material. Each
// leading "../" climbs one frame: a tube the cold core pots names its free end in
// the machine's model, a binding that names nothing in the cold core's own model.
export function occurrenceBindings(catalog, path, options = {}) {
  const index = materialIndex(catalog), bindings = new Set();
  function collect(item, frames, seen) {
    for (const name of [...(item.bodies || []), ...(item.placements || []).flatMap(placement => placement.bodies || [])]) {
      const up = name.match(/^(\.\.\/)*/)[0].length / 3;
      if (up <= frames.length) bindings.add(frames.slice(0, frames.length - up).join("") + name.slice(up * 3));
    }
    if (seen.has(item.material)) return;
    for (const child of bomItems(index.get(item.material), options))
      collect(child, [...frames, item.prefix || ""], new Set([...seen, item.material]));
  }
  if (path.length) collect(path.at(-1), path.slice(0, -1).map((item) => item.prefix || ""), new Set());
  return bindings;
}

function eachBodyAncestor(name, visit) {
  let body = normalizedBody(name);
  for (;;) {
    if (visit(body)) return true;
    const slash = body.lastIndexOf("/");
    if (slash < 0) return false;
    body = body.slice(0, slash);
  }
}

export function occurrenceBodies(catalog, path, availableNames, options = {}) {
  const bindings = occurrenceBindings(catalog, path, options);
  if (!bindings.size) return [];
  return [...availableNames].filter(name => eachBodyAncestor(name, key => bindings.has(key)));
}

// A model pick and the Materials panel resolve the same most-specific BOM occurrence.
function modelBindings(catalog, root, options) {
  const cache = catalogIndex(catalog)?.bodyBindings;
  if (!cache) return null;
  const key = JSON.stringify([root, options]);
  if (cache.has(key)) return cache.get(key);
  const rows = explodeBom(catalog, root, options);
  const hits = new Map(), branches = new Map();
  for (const [order, row] of rows.entries()) {
    for (const binding of occurrenceBindings(catalog, row.path, options)) {
      const prior = hits.get(binding);
      if (!prior || row.depth > prior.row.depth) hits.set(binding, { row, order });
    }
    if (row.item.prefix) {
      const branch = row.path.map(item => item.prefix || "").join("").replace(/\/$/, "");
      if (!branches.has(branch)) branches.set(branch, row.material);
    }
  }
  const bindings = { hits, branches, hasChildren: rows.length > 0 };
  cache.set(key, bindings);
  return bindings;
}

export function occurrenceForBody(catalog, root, name, options = {}) {
  const bindings = modelBindings(catalog, root, options);
  if (!bindings || !name) return null;
  let best;
  eachBodyAncestor(name, key => {
    const hit = bindings.hits.get(key);
    if (hit && (!best || hit.row.depth > best.row.depth ||
        (hit.row.depth === best.row.depth && hit.order < best.order))) best = hit;
  });
  return best?.row || null;
}

// A CAD body is an occurrence of a material. Its key still identifies the
// geometry; its description comes from the same record as search and the BOM.
export function materialForComponent(catalog, file, name, options = {}) {
  const parent = materialForFile(catalog, file);
  if (!parent || !name) return null;
  const occurrence = occurrenceForBody(catalog, parent.id, name, options);
  if (occurrence) return occurrence.material;
  const bindings = modelBindings(catalog, parent.id, options);
  const branch = bindings.branches.get(name);
  if (branch) return branch;
  const relation = parent.relations?.find((item) =>
    item.bodies?.some((body) => matchesBody(name, body)));
  if (relation) return materialIndex(catalog).get(relation.material) || null;
  return bindings.hasChildren ? null : parent;
}

export function materialForView(catalog, file, options = {}) {
  const location = stepLocation(file);
  return location.component ? materialForComponent(catalog, location.file, location.component, options)
    : materialForFile(catalog, location.file);
}
