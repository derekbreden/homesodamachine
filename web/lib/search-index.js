// Builds and caches the unified site-wide search index across parts, locations, features, plates, guides, sims, wiring, changes and pages.
import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { SEARCH_INDEX_VERSION, categoryForType } from "../contracts/search.js";
import { normalizeText, searchWords, sameWords } from "../contracts/search-text.js";
import { explodeBom, locationAssemblies, materialIndex } from "../contracts/materials.js";
import { allInstancesInScene, locationMaterialHash } from "../contracts/material-instances.js";
import { instanceBody, instanceLabel } from "../contracts/features.js";
import { SIMULATIONS, simsForMaterial } from "../contracts/material-sims.js";
import { materialHash } from "../contracts/material-tabs.js";
import { featureUrl, stepLocation } from "../contracts/step-locations.js";
import { readMaterialCatalog } from "./material-catalog.js";
import { readBomLines } from "./bom-lines.js";
import { readPartCosts } from "./part-costs.js";
import { readMaterialStock } from "./material-stock.js";
import { readSupplierOffers } from "./batch-forecast.js";
import { partThumbnailDirectory, selectCatalogParts } from "./parts-catalog.js";
import { readPrintPlaybacks } from "./print-playback.js";
import { readFittedClearances } from "./fitted-clearances.js";
import { readMaterialFits } from "./material-fits.js";
import { featureCatalog, readMeshHeader } from "./feature-catalog.js";
import { walkDocuments, walkPcbBoards } from "./walk.js";
import { readJ2Harness, readJ13Harness } from "./harness-guide.js";
import { conductorRecords } from "../public/js/harness/conductors.js";
import { fmtRange, readUpdates } from "./updates.js";
import { makeReader } from "./changes.js";

const ASIN_RE = /^B0[A-Z0-9]{8}$/i;
const CAD_SLUG_RE = /^[a-z0-9]+(?:-[a-z0-9]+){2,}$/i;
const GENERIC_BODY_RE = /(?:^|[-_])(?:screw|insert|washer|fastener)s?(?:[-_]\d+)?$|^cap-clamp-(?:top|bottom)-\d+$/i;
const GENERIC_COPY_LEAF_RE = /(?:^|[-_])(?:screw|insert|bolt|nut|washer|standoff|shim|fastener|foot|toe)s?[-_]\d+$|^cap-clamp-(?:top|bottom)-\d+$/i;
const FASTENER_MATERIAL_RE = /\b(?:screw|insert|bolt|nut|washer|standoff|shim|fastener)\b/i;
const DESIGNATOR_RE = /^([A-Z]-[A-Z0-9])\b/;

// Supplier host mappings mirror web/contracts/materials.js; Fresh Water Systems uses
// a compound token so "fws" and "fresh water systems" match without polluting bare "water".
const SUPPLIER_HOSTS = new Map([
  ["amazon.com", "Amazon"],
  ["belmetric.com", "BelMetric"],
  ["freshwatersystems.com", "FWS · FreshWaterSystems"],
  ["midwestbev.com", "Midwest Beverage"],
  ["draftwarehouse.com", "Draft Warehouse"],
  ["pisco.com", "PISCO"],
  ["lcsc.com", "LCSC"],
  ["riteav.com", "RiteAV"],
  ["kjmagnetics.com", "K&J Magnetics"],
  ["mouser.com", "Mouser"],
  ["boltsandnuts.com", "BoltsandNuts"],
  ["digikey.com", "Digi-Key"],
  ["mcmaster.com", "McMaster-Carr"],
  ["sendcutsend.com", "SendCutSend"],
  ["onlinemetals.com", "OnlineMetals"],
  ["jlcpcb.com", "JLCPCB"],
  ["bambulab.com", "Bambu Lab"],
  ["waveshare.com", "Waveshare"],
]);

const SUPPLIER_ID_TEXT = new Map([
  ["amazon", "Amazon"],
  ["fws", "FWS · FreshWaterSystems"],
  ["bambu", "Bambu Lab"],
  ["jlc", "JLCPCB"],
  ["metals", "OnlineMetals"],
  ["scs", "SendCutSend"],
  ["midwest", "Midwest Beverage"],
  ["kj", "K&J Magnetics"],
  ["riteav", "RiteAV"],
  ["lcsc", "LCSC"],
  ["waveshare", "Waveshare"],
  ["mouser", "Mouser"],
  ["draftwarehouse", "Draft Warehouse"],
]);

const BOM_PROVIDERS = [
  ["SendCutSend", /\bSendCutSend\b/i],
  ["JLCPCB", /\bJLCPCB\b/i],
  ["Lulu", /\bLulu\b/i],
  ["OnlineMetals", /\bOnlineMetals #12498\b/i],
];

const SITE_PAGES = Object.freeze([
  {
    href: "/why",
    title: "Why an under-counter soda machine",
    subtitle: "The problem, design pillars, and alternatives considered (countertop, Peltier, bar gun)",
    keywords: "why rationale alternatives countertop peltier battery micro compressor bar gun sodastream fountain ninja thirsti bib syrup cans under counter",
  },
  {
    href: "/parts",
    title: "Parts catalog · Machine",
    subtitle: "3D models, print plates, made-to-order and off-the-shelf machine parts",
    keywords: "parts catalog 3d models print plates made to order off the shelf machine",
  },
  {
    href: "/parts?scope=tools",
    title: "Tools & fixtures catalog",
    subtitle: "Build jigs, molds, print plates and bench tooling",
    keywords: "tools fixtures jigs molds manufacturing equipment",
  },
  {
    href: "/guides",
    title: "Guides & manuals",
    subtitle: "Printable shop guides, install guide and bench sheets",
    keywords: "guides manuals pdf documentation bench sheets",
  },
  {
    href: "/cost",
    title: "Cost, BOM & production planner",
    subtitle: "Per-unit cost breakdown, labor, harnesses and batch forecast",
    keywords: "cost bom bill of materials labor production planner batch forecast pricing",
  },
  {
    href: "/build",
    title: "Build from stock planner",
    subtitle: "Plan a build against current shop inventory on hand",
    keywords: "build from stock inventory planner warehouse parts on hand",
  },
  {
    href: "/latest",
    title: "Latest progress & CAD changes",
    subtitle: "Combined stream of recent workshop updates and CAD changes",
    keywords: "latest progress feed recent changes updates",
  },
  {
    href: "/updates",
    title: "Progress updates",
    subtitle: "Written development reports, week by week and four weeks at a time",
    keywords: "updates workshop progress weekly log",
  },
  {
    href: "/changes",
    title: "CAD change log",
    subtitle: "Before-and-after CAD diffs across the machine",
    keywords: "changes cad changelog before after diffs",
  },
  {
    href: "/foam",
    title: "Foam pours visualization",
    subtitle: "Interactive cold-core polyurethane foam pour explorer",
    keywords: "foam pours cold core insulation polyurethane visualization",
  },
  {
    href: "/spin",
    title: "Cap-weld rotation simulator",
    subtitle: "Carbonator end-cap TIG weld rotation timing and geometry simulator",
    keywords: "spin weld rotation simulator tig carbonator end cap",
  },
  {
    href: "/weld-position",
    title: "Weld gun positioner",
    subtitle: "Interactive TIG torch angle and reach visualizer",
    keywords: "weld gun positioner torch angle kinematics simulator",
  },
  {
    href: "/positioner",
    title: "PGFUN two-axis weld positioner",
    subtitle: "Two-axis rotary weld positioner kinematics and clearances",
    keywords: "pgfun positioner two axis weld kinematics",
  },
  {
    href: "/0001",
    title: "Owner portal · Unit 0001",
    subtitle: "Customer portal for Unit 0001",
    keywords: "owner portal unit 0001 customer dashboard",
  },
  {
    href: "/0001/get-started",
    title: "Get started · Owner install steps",
    subtitle: "Step-by-step owner setup and commissioning checklist",
    keywords: "get started setup onboarding owner steps",
  },
]);

function tryOr(fn, fallback) {
  try {
    return fn();
  } catch (error) {
    if (error?.code === "ENOENT") return fallback;
    return fallback;
  }
}

function readOptionalJson(file, fallback = null) {
  try {
    return JSON.parse(fs.readFileSync(file, "utf8"));
  } catch {
    return fallback;
  }
}

function truncate(text, max = 120) {
  const clean = String(text ?? "").replace(/\s+/g, " ").trim();
  if (clean.length <= max) return clean;
  return clean.slice(0, max - 1).trimEnd() + "…";
}

function stripInlineMarkdown(text) {
  return String(text ?? "")
    .replace(/\[([^\]]+)\]\([^)]+\)/g, "$1")
    .replace(/\*\*([^*]+)\*\*/g, "$1")
    .replace(/`([^`]+)`/g, "$1")
    .replace(/\s+/g, " ")
    .trim();
}

function asinFromHref(href) {
  return typeof href === "string" ? (href.match(/\/dp\/([A-Z0-9]{10})/i)?.[1]?.toUpperCase() || "") : "";
}

function supplierFromHref(href) {
  if (!href) return null;
  try {
    const host = new URL(href).hostname.toLowerCase().replace(/^(?:www|shop)\./, "");
    if (SUPPLIER_HOSTS.has(host)) return SUPPLIER_HOSTS.get(host);
    const parts = host.split(".");
    const domain = parts.length >= 2 ? parts.slice(-2).join(".") : host;
    if (SUPPLIER_HOSTS.has(domain)) return SUPPLIER_HOSTS.get(domain);
    return parts.length >= 2 ? parts[parts.length - 2] : host;
  } catch {
    return null;
  }
}

function supplierTextForOffer(supplierId, supplierNames) {
  if (!supplierId || supplierId === "allowances") return null;
  if (SUPPLIER_ID_TEXT.has(supplierId)) return SUPPLIER_ID_TEXT.get(supplierId);
  return supplierNames.get(supplierId) || supplierId;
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

function isGenericCopy(inst, material) {
  if (inst.authored) return false;
  const leaf = instanceBody(inst.name).split("/").at(-1) || "";
  if (GENERIC_COPY_LEAF_RE.test(leaf)) return true;
  if (FASTENER_MATERIAL_RE.test(material?.description || "") && /[-_]\d+$/.test(leaf)) return true;
  return false;
}

function pushField(fields, field) {
  if (!field || !field.t) return;
  const t = String(field.t).trim();
  if (!t) return;
  fields.push({ ...field, t });
}

function readBenchCases(hardwareDir) {
  const dir = path.join(hardwareDir, "printing-the-machine", "cases");
  if (!fs.existsSync(dir)) return [];
  let names;
  try {
    names = fs.readdirSync(dir).filter((name) => name.endsWith(".json")).sort();
  } catch {
    return [];
  }
  const records = [];
  for (const name of names) {
    const parsed = readOptionalJson(path.join(dir, name));
    if (parsed && parsed.material && Array.isArray(parsed.cases)) records.push(parsed);
  }
  return records;
}

function buildScopeAndSuppliers(catalog, bomLines, costs, stock, offers, plates) {
  const index = materialIndex(catalog);
  const scopeByMaterial = new Map();
  const providerByMaterial = new Map();
  const suppliersByMaterial = new Map();

  const addSupplier = (id, name) => {
    if (!id || !name) return;
    let set = suppliersByMaterial.get(id);
    if (!set) {
      set = new Set();
      suppliersByMaterial.set(id, set);
    }
    set.add(name);
  };

  // Scope from catalog BOM + selectCatalogParts.
  if (catalog.cost_root && index.has(catalog.cost_root)) {
    scopeByMaterial.set(catalog.cost_root, "machine");
    for (const row of explodeBom(catalog, catalog.cost_root, { finish: "black" })) {
      scopeByMaterial.set(row.material.id, "machine");
    }
  }
  const groups = tryOr(() => selectCatalogParts(catalog, bomLines), null);
  if (groups) {
    for (const entry of [...(groups.machine?.madeToOrder || []), ...(groups.machine?.offTheShelf || [])]) {
      scopeByMaterial.set(entry.material.id, "machine");
      if (entry.provider) {
        providerByMaterial.set(entry.material.id, entry.provider);
        addSupplier(entry.material.id, entry.provider);
      }
    }
    for (const asm of groups.machine?.assemblies || []) {
      if (asm.material?.id) scopeByMaterial.set(asm.material.id, "machine");
    }
    for (const entry of [...(groups.tools?.madeToOrder || []), ...(groups.tools?.offTheShelf || [])]) {
      if (!scopeByMaterial.has(entry.material.id)) scopeByMaterial.set(entry.material.id, "tools");
      if (entry.provider) {
        providerByMaterial.set(entry.material.id, entry.provider);
        addSupplier(entry.material.id, entry.provider);
      }
    }
  }
  for (const rootId of catalog.roots || []) {
    const mat = index.get(rootId);
    if (!mat) continue;
    if (mat.kind === "tooling" && !scopeByMaterial.has(rootId)) scopeByMaterial.set(rootId, "tools");
    else if (mat.kind === "assembly" && !scopeByMaterial.has(rootId)) scopeByMaterial.set(rootId, "machine");
  }
  for (const plate of plates) {
    const scope = plate.scope === "tools" ? "tools" : "machine";
    if (plate.material && !scopeByMaterial.has(plate.material)) scopeByMaterial.set(plate.material, scope);
    for (const part of plate.parts || []) {
      if (part.material && !scopeByMaterial.has(part.material)) scopeByMaterial.set(part.material, scope);
    }
  }

  // Providers straight from bom.md lines cover materials outside the default finish too.
  for (const line of bomLines || []) {
    const provider = BOM_PROVIDERS.find(([, re]) => re.test(line.name))?.[0];
    const hostSupplier = supplierFromHref(line.href);
    for (const target of line.targets || []) {
      if (provider) {
        if (!providerByMaterial.has(target.id)) providerByMaterial.set(target.id, provider);
        addSupplier(target.id, provider);
      }
      if (hostSupplier) addSupplier(target.id, hostSupplier);
    }
  }

  // Suppliers from direct cost elements.
  for (const [id, cost] of Object.entries(costs?.direct || {})) {
    for (const el of cost.elements || []) {
      if (el.kind !== "price" && el.kind !== "stock") continue;
      const supplier = supplierFromHref(el.href);
      if (supplier) addSupplier(id, supplier);
    }
  }

  // Suppliers from batch-forecast.json joined via stock.inputs and ASINs.
  if (offers) {
    const supplierNames = new Map((offers.suppliers || []).map((s) => [s.id, s.name]));
    const resourceToMaterials = new Map();
    for (const [matId, entries] of Object.entries(stock?.inputs || {})) {
      for (const entry of entries || []) {
        let set = resourceToMaterials.get(entry.resource);
        if (!set) {
          set = new Set();
          resourceToMaterials.set(entry.resource, set);
        }
        set.add(matId);
      }
    }
    const asinToMaterials = new Map();
    for (const mat of catalog.materials || []) {
      for (const alias of mat.aliases || []) {
        if (!ASIN_RE.test(alias)) continue;
        const code = alias.toUpperCase();
        let set = asinToMaterials.get(code);
        if (!set) {
          set = new Set();
          asinToMaterials.set(code, set);
        }
        set.add(mat.id);
      }
    }
    for (const offer of offers.items || []) {
      const name = supplierTextForOffer(offer.supplier, supplierNames);
      if (!name) continue;
      for (const matId of resourceToMaterials.get(offer.stock) || []) addSupplier(matId, name);
      if (ASIN_RE.test(offer.id || "")) {
        for (const matId of asinToMaterials.get(offer.id.toUpperCase()) || []) addSupplier(matId, name);
      }
      const offerAsin = asinFromHref(offer.sourceUrl);
      if (offerAsin) {
        for (const matId of asinToMaterials.get(offerAsin) || []) addSupplier(matId, name);
      }
    }
  }

  return { scopeByMaterial, providerByMaterial, suppliersByMaterial };
}

async function collectScenesAndFeatures({ hardwareDir, catalog, store, thumbFor }) {
  const byId = materialIndex(catalog);
  const locationsByMaterial = new Map();
  const locationItems = [];
  const featureItems = [];
  const seenLocationUids = new Set();
  const seenFeatureFiles = new Set();
  const scenes = [];
  const assembliesByMaterial = new Map();

  const { roots, fallbacks } = locationAssemblies(catalog);
  const addScene = ({ id: assemblyId, material: assemblyMat, model }, onlyMissing = false) => {
    const { file } = stepLocation(model.file);
    const meshFile = path.join(hardwareDir, file + ".mesh");
    let header;
    try {
      header = readMeshHeader(meshFile);
    } catch {
      return;
    }

    const meshNames = (header.meshes || []).map((node) => node.name).filter(Boolean);
    const rawInstances = allInstancesInScene(catalog, assemblyId, meshNames, { finish: "black" });
    const instances = onlyMissing
      ? rawInstances.filter((inst) => !assembliesByMaterial.has(inst.material))
      : rawInstances;
    if (!instances.length) return;
    const assemblyDesc = assemblyMat?.shortName || assemblyMat?.description || assemblyId;
    scenes.push({ assemblyId, assemblyDesc, file, instances });

    for (const inst of instances) {
      let set = assembliesByMaterial.get(inst.material);
      if (!set) {
        set = new Set();
        assembliesByMaterial.set(inst.material, set);
      }
      set.add(assemblyId);
    }
  };
  for (const entry of roots) addScene(entry, false);
  for (const entry of fallbacks) addScene(entry, true);

  for (const { assemblyId, assemblyDesc, file, instances } of scenes) {
    const bodyToPlacement = new Map();

    for (const inst of instances) {
      const mat = byId.get(inst.material);
      if (!mat) continue;
      const multiAssembly = (assembliesByMaterial.get(inst.material)?.size || 0) > 1;
      const href = "/parts#" + locationMaterialHash(inst.material, {
        assembly: assemblyId,
        instance: inst.name,
        multiAssembly,
      });

      // Map every body in this instance (and its leaf) to its display label for feature enrichment.
      for (const body of inst.bodies || [inst.name]) {
        const clean = instanceBody(body);
        const leaf = clean.split("/").at(-1);
        if (!bodyToPlacement.has(clean) || inst.authored) bodyToPlacement.set(clean, inst.label);
        if (leaf && (!bodyToPlacement.has(leaf) || inst.authored)) bodyToPlacement.set(leaf, inst.label);
      }

      // Attach concise location reference onto the owning material.
      let matLocs = locationsByMaterial.get(mat.id);
      if (!matLocs) {
        matLocs = [];
        locationsByMaterial.set(mat.id, matLocs);
      }
      const locKey = `${assemblyId}\0${inst.name}`;
      if (!matLocs.some((entry) => entry._k === locKey)) {
        matLocs.push({
          _k: locKey,
          label: inst.label,
          name: inst.name,
          instance: inst.name,
          materialId: mat.id,
          assembly: assemblyId,
          assemblyId,
          assemblyLabel: assemblyDesc,
          multiAssembly,
          authored: inst.authored,
          href,
        });
      }

      const uid = `location:${assemblyId}:${inst.name}`;
      if (seenLocationUids.has(uid)) continue;
      seenLocationUids.add(uid);

      const genericCopy = isGenericCopy(inst, mat);
      const priority = inst.authored ? 4 : genericCopy ? -8 : 1;
      const lastParent = inst.path?.length ? inst.path[inst.path.length - 1] : null;
      const trail = lastParent && lastParent !== assemblyDesc ? `${assemblyDesc} › ${lastParent}` : assemblyDesc;
      const subtitle = `${mat.shortName || mat.description} · ${mat.id} · ${trail}`;
      const fields = [];

      pushField(fields, { k: "title", w: 10, t: inst.label, exactBoost: inst.authored ? 45 : 30 });
      const designator = inst.label.match(DESIGNATOR_RE)?.[1];
      if (designator) {
        pushField(fields, { k: "code", w: 10, t: designator, exactBoost: 55, label: "Designator" });
      }
      const cleanName = instanceBody(inst.name);
      const leaf = cleanName.split("/").at(-1);
      const labelWords = searchWords(inst.label);
      if (leaf && !sameWords(searchWords(leaf), labelWords)) {
        pushField(fields, { k: "body", w: 8, t: leaf, exactBoost: 35, label: "CAD body" });
      }
      if (cleanName && cleanName !== leaf) {
        pushField(fields, { k: "body", w: 8, t: cleanName, exactBoost: 35, label: "CAD body" });
      }
      if (genericCopy) {
        pushField(fields, { k: "part", w: 4.5, t: mat.shortName || mat.description, label: "Part" });
      } else {
        pushField(fields, { k: "part", w: 4.5, t: mat.description, label: "Part" });
        if (mat.shortName && mat.shortName !== mat.description) {
          const descWords = new Set(searchWords(mat.description));
          if (searchWords(mat.shortName).some((w) => !descWords.has(w))) {
            pushField(fields, { k: "partShort", w: 4.5, t: mat.shortName, label: "Part" });
          }
        }
        if (lastParent) {
          pushField(fields, { k: "assembly", w: 2.5, t: lastParent, label: "Assembly" });
        }
      }

      const thumb = thumbFor(mat.id);
      locationItems.push({
        uid,
        type: "location",
        category: categoryForType("location"),
        badge: "Location",
        title: inst.label,
        subtitle,
        href,
        ...(thumb ? { thumb } : {}),
        materialId: mat.id,
        assemblyId,
        file,
        instance: inst.name,
        multiAssembly,
        ...(inst.authored ? { authored: true } : {}),
        ...(genericCopy ? { genericCopy: true } : {}),
        priority,
        fields,
      });
    }

    if (seenFeatureFiles.has(file)) continue;
    seenFeatureFiles.add(file);
    let catalogFeatures = [];
    try {
      const fc = await featureCatalog(hardwareDir, file, store);
      catalogFeatures = fc.features || [];
    } catch {
      continue;
    }

    for (const f of catalogFeatures) {
      const fFile = f.file || file;
      const uid = `feature:${fFile}:${f.key}`;
      const relatedRaw = Array.isArray(f.related) ? f.related.filter(Boolean) : [];
      const resolvedRelated = [];
      const seenRel = new Set();
      for (const r of relatedRaw) {
        const clean = instanceBody(r);
        const leaf = clean.split("/").at(-1);
        const label = bodyToPlacement.get(clean) || bodyToPlacement.get(leaf) || instanceLabel(r);
        const key = label.toLowerCase();
        if (!seenRel.has(key)) {
          seenRel.add(key);
          resolvedRelated.push(label);
        }
      }
      const hostLabel = instanceLabel(f.body);
      const subtitle = `Feature of ${hostLabel}${resolvedRelated.length ? " · " + resolvedRelated.slice(0, 3).join(", ") : ""}`;
      const fields = [];
      pushField(fields, { k: "title", w: 10, t: f.label, exactBoost: 35 });
      pushField(fields, { k: "id", w: 8, t: f.id, exactBoost: 35, label: "Feature ID" });
      pushField(fields, { k: "key", w: 8, t: f.key, exactBoost: 100 });
      for (const label of resolvedRelated) {
        pushField(fields, { k: "relatedLabel", w: 6, t: label, label: "Mounts" });
      }
      const resolvedWordSets = resolvedRelated.map(searchWords);
      for (const raw of relatedRaw) {
        const rawWords = searchWords(raw);
        if (rawWords.length && !resolvedWordSets.some((ws) => sameWords(ws, rawWords))) {
          pushField(fields, { k: "related", w: 5, t: raw, label: "Related" });
        }
      }
      pushField(fields, { k: "bodyLabel", w: 2.5, t: hostLabel, label: "On" });
      if (f.body && !sameWords(searchWords(f.body), searchWords(hostLabel))) {
        pushField(fields, { k: "body", w: 2, t: f.body });
      }

      featureItems.push({
        uid,
        type: "feature",
        category: categoryForType("feature"),
        badge: "Feature",
        title: f.label,
        subtitle,
        href: featureUrl(f.key, fFile),
        assemblyId,
        file: fFile,
        featureKey: f.key,
        fields,
      });
    }
  }

  return { locationItems, featureItems, locationsByMaterial };
}

function buildMaterialAndStockItems({
  catalog,
  costs,
  scopeByMaterial,
  providerByMaterial,
  suppliersByMaterial,
  locationsByMaterial,
  playbacks,
  clearances,
  wagoFits,
  benchByMaterial,
  drawingByMaterial,
  thumbFor,
}) {
  const byId = materialIndex(catalog);
  const direct = costs?.direct || {};

  // Reverse BOM placements & bodies serve both stripped checkouts without .mesh files and scene-less parts.
  const bomPlacementsById = new Map();
  const bomBodiesById = new Map();
  for (const parent of catalog.materials || []) {
    for (const item of parent.bom?.items || []) {
      const target = item.material;
      if (!target) continue;
      if (item.placements?.length) {
        let pSet = bomPlacementsById.get(target);
        if (!pSet) {
          pSet = new Set();
          bomPlacementsById.set(target, pSet);
        }
        let bSet = bomBodiesById.get(target);
        if (!bSet) {
          bSet = new Set();
          bomBodiesById.set(target, bSet);
        }
        for (const p of item.placements) {
          if (p.label) pSet.add(p.label);
          for (const b of p.bodies || []) bSet.add(b);
        }
      }
      if (item.bodies?.length) {
        let bSet = bomBodiesById.get(target);
        if (!bSet) {
          bSet = new Set();
          bomBodiesById.set(target, bSet);
        }
        for (const b of item.bodies) bSet.add(b);
      }
    }
  }

  const clearanceMaterials = new Set();
  for (const rec of clearances?.records || []) {
    if (rec.host) clearanceMaterials.add(rec.host);
    if (rec.mate) clearanceMaterials.add(rec.mate);
  }

  const materialItems = [];
  for (const m of catalog.materials || []) {
    const scope = scopeByMaterial.get(m.id) || null;
    const provider = providerByMaterial.get(m.id) || null;
    const rawLocs = locationsByMaterial.get(m.id) || [];
    const sortedLocs = [...rawLocs].sort((a, b) => Number(b.authored) - Number(a.authored));
    const locations = sortedLocs.slice(0, 12).map(({ _k, authored, ...rest }) => rest);

    const views = [];
    if (drawingByMaterial.has(m.id)) views.push("Drawing");
    if (playbacks && playbacks[m.id]) views.push("Print");
    if (m.pcb) views.push("PCB");
    if (simsForMaterial(m.id).length > 0) views.push("Sim");
    if ((wagoFits && wagoFits[m.id]?.hosts?.length) || clearanceMaterials.has(m.id)) views.push("Fit");
    if (m.print_cases || benchByMaterial.has(m.id)) views.push("Bench");

    const badge = m.kind === "assembly" ? "Assembly"
      : m.kind === "tooling" ? "Tool"
      : m.kind === "equipment" ? "Equipment"
      : "Part";
    const locSummary = rawLocs.length ? `${rawLocs.length} location${rawLocs.length === 1 ? "" : "s"}` : "";
    const bomSummary = m.manufacturer_number || locSummary || provider || "";
    const subtitleParts = [m.id, m.kind];
    if (m.manufacturer_number) subtitleParts.push(m.manufacturer_number);
    if (provider) subtitleParts.push(provider);
    if (locSummary) subtitleParts.push(locSummary);

    // prepareSearchIndex synthesizes the default w:10 title field from item.title.
    const fields = [];
    if (m.shortName) {
      pushField(fields, { k: "shortName", w: 9, t: m.shortName, exactBoost: 24, subject: true, label: "Short name" });
    }
    pushField(fields, { k: "id", w: 10, t: m.id, exactBoost: 120, label: "Part number" });
    const hsmNum = String(m.id || "").match(/^HSM-(\d+)$/i);
    if (hsmNum) {
      pushField(fields, {
        k: "idNum", w: 7, t: String(Number(hsmNum[1])), exactBoost: 12, label: "Part number",
      });
    }
    if (m.manufacturer_number) {
      pushField(fields, { k: "mfr", w: 10, t: m.manufacturer_number, exactBoost: 100, label: "Part number" });
    }

    const seenAsin = new Set();
    for (const alias of m.aliases || []) {
      const kind = classifyAlias(alias);
      if (kind === "asin") {
        const upper = alias.toUpperCase();
        if (!seenAsin.has(upper)) {
          seenAsin.add(upper);
          pushField(fields, { k: "asin", w: 6, t: upper, exactBoost: 80, label: "ASIN" });
        }
      } else if (kind === "alias") {
        const isSubject = (/\s/.test(alias) || /^[a-z]+$/i.test(alias)) && !/\b(for|from|to|with)\b/i.test(alias);
        pushField(fields, { k: "alias", w: 7, t: alias, exactBoost: 20, subject: isSubject, label: "Also called" });
      } else {
        pushField(fields, { k: "cadAlias", w: 3.5, t: alias, label: "Via" });
      }
    }

    // Placement labels & valve/tee designators from scene instances and reverse BOM placements.
    const seenPlacements = new Set();
    const seenCodes = new Set();
    const addPlacement = (label) => {
      if (!label) return;
      const key = label.toLowerCase();
      if (!seenPlacements.has(key)) {
        seenPlacements.add(key);
        pushField(fields, { k: "placement", w: 7, t: label, exactBoost: 15, label: "Installed as" });
      }
      const code = label.match(DESIGNATOR_RE)?.[1];
      if (code && !seenCodes.has(code)) {
        seenCodes.add(code);
        pushField(fields, { k: "placementCode", w: 6.5, t: code, exactBoost: 15, label: "Installed as" });
      }
    };
    for (const label of bomPlacementsById.get(m.id) || []) addPlacement(label);
    for (const loc of rawLocs) {
      if (loc.authored || DESIGNATOR_RE.test(loc.label) || /^(?:Mains\s+\w+\s+Wago|Relay\s+\d+)$/i.test(loc.label)) {
        addPlacement(loc.label);
      }
    }

    // Non-generic installed body names.
    const seenBodies = new Set();
    const addBodyName = (rawBody) => {
      const leaf = instanceBody(rawBody).split("/").at(-1);
      if (!leaf || GENERIC_BODY_RE.test(leaf) || GENERIC_COPY_LEAF_RE.test(leaf)) return;
      const cleanLabel = instanceLabel(leaf);
      const cleanKey = cleanLabel.toLowerCase();
      if (!seenPlacements.has(cleanKey) && !seenBodies.has(cleanKey)) {
        seenBodies.add(cleanKey);
        pushField(fields, { k: "location", w: 4.5, t: cleanLabel, label: "Location" });
      }
      const leafKey = leaf.toLowerCase();
      if (!seenBodies.has(leafKey)) {
        seenBodies.add(leafKey);
        const leafWords = searchWords(leaf);
        if (leafWords.length && !sameWords(leafWords, searchWords(cleanLabel))) {
          pushField(fields, { k: "location", w: 4.5, t: leaf, label: "Location" });
        }
      }
    };
    for (const b of bomBodiesById.get(m.id) || []) addBodyName(b);
    for (const loc of rawLocs) addBodyName(loc.name);

    // Suppliers & providers.
    for (const supplier of suppliersByMaterial.get(m.id) || []) {
      pushField(fields, { k: "supplier", w: 6, t: supplier, label: "Supplier" });
    }

    // Direct cost price listings and stock materials.
    const seenListings = new Set();
    const seenStocks = new Set();
    for (const el of direct[m.id]?.elements || []) {
      if (el.kind === "price") {
        if (el.label && !seenListings.has(el.label)) {
          seenListings.add(el.label);
          pushField(fields, { k: "listing", w: 3, t: el.label, label: "Listing" });
        }
        const code = asinFromHref(el.href);
        if (code && !seenAsin.has(code)) {
          seenAsin.add(code);
          pushField(fields, { k: "asin", w: 5, t: code, exactBoost: 80, label: "ASIN" });
        }
      } else if (el.kind === "stock") {
        if (el.label && !seenStocks.has(el.label)) {
          seenStocks.add(el.label);
          pushField(fields, { k: "stock", w: 2.5, t: el.label, label: "Stock" });
        }
        const code = asinFromHref(el.href);
        if (code && !seenAsin.has(code)) {
          seenAsin.add(code);
          pushField(fields, { k: "asin", w: 5, t: code, exactBoost: 80, label: "ASIN" });
        }
      }
    }

    const seenStems = new Set();
    for (const model of m.models || []) {
      const stem = modelStem(model.file);
      if (stem && !seenStems.has(stem)) {
        seenStems.add(stem);
        pushField(fields, { k: "model", w: 1.5, t: stem, label: "Model" });
      }
    }

    const thumb = thumbFor(m.id);
    const priority = scope === "machine" ? 2 : scope === "tools" ? 1 : 0;
    materialItems.push({
      uid: `material:${m.id}`,
      type: "material",
      category: categoryForType("material"),
      badge,
      title: m.description,
      subtitle: subtitleParts.join(" · "),
      href: "/parts#" + materialHash(m.id, { panel: "materials" }),
      ...(thumb ? { thumb } : {}),
      materialId: m.id,
      ...(scope ? { scope } : {}),
      ...(views.length ? { views } : {}),
      ...(locations.length ? { locations } : {}),
      ...(rawLocs.length > locations.length ? { locationCount: rawLocs.length } : {}),
      ...(bomSummary ? { bomSummary } : {}),
      ...(priority ? { priority } : {}),
      fields,
    });
  }

  // Non-price, non-labor stock and supplies ledger lines.
  const stockLines = new Map();
  for (const [id, cost] of Object.entries(direct)) {
    for (const el of cost.elements || []) {
      if (!["price", "stock", "supplies"].includes(el.kind) || !el.label) continue;
      let line = stockLines.get(el.label);
      if (!line) {
        line = { label: el.label, href: el.href || null, kinds: new Set(), holders: [] };
        stockLines.set(el.label, line);
      }
      line.kinds.add(el.kind);
      line.holders.push({ id, usd: el.usd || 0 });
    }
  }

  const stockItems = [];
  const seenStockUids = new Set();
  for (const line of stockLines.values()) {
    if (line.kinds.has("price") || !line.holders.length) continue;
    line.holders.sort((a, b) => b.usd - a.usd || a.id.localeCompare(b.id));
    const topHolder = line.holders[0];
    const holderMat = byId.get(topHolder.id);
    const baseSlug = normalizeText(line.label).replace(/\s+/g, "-") || "line";
    let uid = `stock:${baseSlug}`;
    for (let n = 2; seenStockUids.has(uid); n++) uid = `stock:${baseSlug}-${n}`;
    seenStockUids.add(uid);

    const kindsText = [...line.kinds].sort().map((k) => k[0].toUpperCase() + k.slice(1)).join(" & ");
    const fields = [];
    pushField(fields, { k: "title", w: 8, t: line.label });
    const code = asinFromHref(line.href);
    if (code) pushField(fields, { k: "asin", w: 5, t: code, exactBoost: 80, label: "ASIN" });
    const supplier = supplierFromHref(line.href);
    if (supplier) pushField(fields, { k: "supplier", w: 4, t: supplier, label: "Supplier" });

    stockItems.push({
      uid,
      type: "stock",
      category: categoryForType("stock"),
      badge: "Stock",
      title: line.label,
      subtitle: `${kindsText} · used by ${holderMat?.shortName || holderMat?.description || topHolder.id}`,
      href: "/parts#" + materialHash(topHolder.id, { panel: "materials", tab: "cost" }),
      priority: -1,
      fields,
    });
  }

  return { materialItems, stockItems };
}

function buildPlateItems(plates) {
  const items = [];
  for (const plate of plates || []) {
    const scope = plate.scope === "tools" ? "tools" : "machine";
    const subtitleParts = [scope === "tools" ? "Tool plate" : "Machine plate"];
    if (plate.filament) subtitleParts.push(plate.filament);
    if (plate.detail) subtitleParts.push(truncate(plate.detail, 95));
    const fields = [];
    pushField(fields, { k: "title", w: 10, t: plate.label, exactBoost: 35 });
    pushField(fields, { k: "kind", w: 3, t: "print plate", label: "Type" });
    if (plate.filament) pushField(fields, { k: "filament", w: 6, t: plate.filament, label: "Filament" });
    if (plate.detail) pushField(fields, { k: "detail", w: 5.5, t: plate.detail, label: "Details" });
    const seenParts = new Set([String(plate.label || "").toLowerCase()]);
    for (const part of plate.parts || []) {
      const key = String(part.label || "").toLowerCase();
      if (part.label && !seenParts.has(key)) {
        seenParts.add(key);
        pushField(fields, { k: "platePart", w: 6, t: part.label, label: "On plate" });
      }
    }
    for (const rp of plate.relatedPrints || []) {
      if (rp.label) pushField(fields, { k: "relatedPrint", w: 5, t: rp.label, label: "Related print" });
    }
    items.push({
      uid: `plate:${plate.id}`,
      type: "plate",
      category: categoryForType("plate"),
      badge: "Print plate",
      title: plate.label,
      subtitle: subtitleParts.join(" · "),
      href: plate.href || (plate.material ? "/parts#" + materialHash(plate.material, { view: "print" }) : "/parts?group=print"),
      ...(plate.thumbnail ? { thumb: plate.thumbnail } : {}),
      ...(plate.material ? { materialId: plate.material } : {}),
      view: "print",
      scope,
      ...(scope === "machine" ? { priority: 2 } : {}),
      fields,
    });
  }
  return items;
}

function buildDocumentItems({ hardwareDir, catalog, thumbFor }) {
  const docs = tryOr(() => walkDocuments(hardwareDir), []);
  const ownerByPath = new Map();
  for (const m of catalog.materials || []) {
    for (const doc of m.documents || []) {
      if (!doc?.path) continue;
      const existing = ownerByPath.get(doc.path);
      if (!existing || (doc.kind === "engineering-drawing" && existing.doc.kind !== "engineering-drawing")) {
        ownerByPath.set(doc.path, { material: m, doc });
      }
    }
  }

  const drawingByMaterial = new Set();
  const items = [];
  const seenPaths = new Set();

  for (const doc of docs) {
    if (seenPaths.has(doc.path)) continue;
    seenPaths.add(doc.path);
    const owned = ownerByPath.get(doc.path);
    const owner = owned?.material || null;
    const isDrawing = !doc.cover || owned?.doc?.kind === "engineering-drawing" || /-drawing\.pdf$/i.test(doc.path);
    const href = "/read/" + doc.path.split("/").map(encodeURIComponent).join("/");

    if (isDrawing) {
      if (owner) drawingByMaterial.add(owner.id);
      const subtitleParts = [];
      if (owner) subtitleParts.push(owner.id);
      if (doc.pages) subtitleParts.push(`${doc.pages} sheet${doc.pages === 1 ? "" : "s"}`);
      subtitleParts.push("Engineering drawing");
      const fields = [];
      pushField(fields, { k: "title", w: 10, t: doc.title, exactBoost: 35 });
      if (doc.subtitle) pushField(fields, { k: "subtitle", w: 5, t: doc.subtitle, label: "Sheet" });
      pushField(fields, { k: "kind", w: 6, t: "engineering drawing blueprint", label: "Type" });
      if (owner) {
        pushField(fields, { k: "part", w: 4.5, t: owner.description, label: "Part" });
        if (owner.shortName && owner.shortName !== owner.description) {
          pushField(fields, { k: "partShort", w: 4.5, t: owner.shortName, label: "Part" });
        }
      }
      const thumb = owner ? thumbFor(owner.id) : null;
      items.push({
        uid: `drawing:${doc.path}`,
        type: "drawing",
        category: categoryForType("drawing"),
        badge: "Drawing",
        title: doc.title,
        subtitle: subtitleParts.join(" · "),
        href,
        ...(thumb ? { thumb } : {}),
        ...(owner ? { materialId: owner.id } : {}),
        view: "drawing",
        priority: 2,
        fields,
      });
    } else {
      const subtitle = `${doc.pages ? `${doc.pages} pp` : "PDF"}${doc.subtitle ? " · " + truncate(doc.subtitle, 100) : ""}`;
      const fields = [];
      pushField(fields, { k: "title", w: 10, t: doc.title, exactBoost: 35 });
      const stem = path.basename(doc.path, ".pdf").replace(/[-_]+/g, " ");
      if (stem && !sameWords(searchWords(stem), searchWords(doc.title))) {
        pushField(fields, { k: "slug", w: 10, t: stem, exactBoost: 40 });
      }
      const topic = doc.title.replace(/\s+(?:bench|build)\s+guide$|\s+guide$|\s+bench\s+sheets$/i, "").trim();
      if (topic && topic !== doc.title) {
        pushField(fields, { k: "topic", w: 9, t: topic, exactBoost: 24, subject: true });
      }
      if (doc.subtitle) pushField(fields, { k: "subtitle", w: 6, t: doc.subtitle, label: "About" });
      pushField(fields, { k: "kind", w: 2.5, t: "guide manual pdf", label: "Type" });
      const thumb = doc.cover ? "/thumbs/" + doc.cover : null;
      items.push({
        uid: `guide:${doc.path}`,
        type: "guide",
        category: categoryForType("guide"),
        badge: "Guide",
        title: doc.title,
        subtitle,
        href,
        ...(thumb ? { thumb } : {}),
        priority: 2,
        fields,
      });
    }
  }

  return { documentItems: items, drawingByMaterial };
}

function buildSimItems(catalog, thumbFor) {
  const byId = materialIndex(catalog);
  return SIMULATIONS.map((sim) => {
    const primary = sim.parts[0];
    const primaryMat = byId.get(primary.id);
    const prefix = primaryMat ? `${primaryMat.shortName || primaryMat.description} · ` : "";
    const fields = [];
    pushField(fields, { k: "title", w: 10, t: sim.title, exactBoost: 40 });
    if (sim.shortTitle && sim.shortTitle !== sim.title) {
      pushField(fields, { k: "shortTitle", w: 9, t: sim.shortTitle, exactBoost: 30 });
    }
    pushField(fields, { k: "id", w: 7, t: sim.id, exactBoost: 30 });
    pushField(fields, { k: "summary", w: 6, t: sim.summary, label: "Simulation" });
    pushField(fields, { k: "kind", w: 4, t: "simulation physics", label: "Type" });
    for (const part of sim.parts) {
      pushField(fields, { k: "partRole", w: 5.5, t: part.role, label: "Simulated part" });
    }
    const thumb = thumbFor(primary.id);
    return {
      uid: `sim:${sim.id}`,
      type: "sim",
      category: categoryForType("sim"),
      badge: "Sim",
      title: sim.title,
      subtitle: truncate(prefix + sim.summary, 115),
      href: "/parts#" + materialHash(primary.id, { view: "sim", simId: sim.id }),
      ...(thumb ? { thumb } : {}),
      materialId: primary.id,
      view: "sim",
      viewParam: sim.id,
      priority: 3,
      fields,
    };
  });
}

function buildWiringAndPcbItems({ hardwareDir, catalog, thumbFor }) {
  const items = [];

  for (const data of [tryOr(() => readJ2Harness(hardwareDir), null), tryOr(() => readJ13Harness(hardwareDir), null)]) {
    if (!data) continue;
    const rows = conductorRecords(data);
    const minutes = (data.steps || []).reduce((sum, step) => sum + (step.minutes || 0), 0);
    const idLower = data.id.toLowerCase();
    const title = `${data.id} ${data.name} harness`;
    const fields = [];
    pushField(fields, { k: "title", w: 10, t: title, exactBoost: 35 });
    pushField(fields, { k: "id", w: 9, t: data.id, exactBoost: 45, label: "Harness" });
    if (data.housing) pushField(fields, { k: "connector", w: 7, t: data.housing, exactBoost: 30, label: "Connector" });
    if (data.contact) pushField(fields, { k: "contact", w: 7, t: data.contact, exactBoost: 30, label: "Connector" });
    pushField(fields, { k: "kind", w: 4, t: "wiring harness guide", label: "Type" });
    const seenConductors = new Set();
    for (const c of rows) {
      const display = c.title.includes(c.id)
        ? `${c.title} (${c.from} → ${c.to})`
        : `${c.id} · ${c.title} (${c.from} → ${c.to})`;
      if (!seenConductors.has(display)) {
        seenConductors.add(display);
        pushField(fields, { k: "conductor", w: 6, t: display, label: "Conductor" });
      }
      if (c.net && c.net !== "COM" && !seenConductors.has(`net:${c.net}`)) {
        seenConductors.add(`net:${c.net}`);
        pushField(fields, { k: "net", w: 7, t: c.net, exactBoost: 30, label: "Conductor" });
      }
    }
    items.push({
      uid: `wiring:${idLower}`,
      type: "wiring",
      category: categoryForType("wiring"),
      badge: "Wiring",
      title,
      subtitle: `Interactive 3D harness · ${rows.length} conductors · ${minutes} min`,
      href: `/cost#${idLower}-harness`,
      priority: 2,
      fields,
    });
  }

  const materialByPcb = new Map();
  for (const m of catalog.materials || []) {
    if (m.pcb) materialByPcb.set(m.pcb, m);
  }
  for (const board of tryOr(() => walkPcbBoards(hardwareDir), [])) {
    const owner = materialByPcb.get(board.source) || null;
    const picks = board.picks ? readOptionalJson(path.join(hardwareDir, board.picks)) : null;
    const refs = [...new Set((picks?.pads || []).map((pad) => pad.ref).filter(Boolean))];
    const nets = [...new Set((picks?.pads || []).map((pad) => pad.net).filter(Boolean))];
    const title = owner?.description || board.name;
    const subtitleParts = [];
    if (owner) subtitleParts.push(owner.id);
    subtitleParts.push("PCB layout");
    if (refs.length) subtitleParts.push(`${refs.length} parts`);
    if (nets.length) subtitleParts.push(`${nets.length} nets`);
    const fields = [];
    pushField(fields, { k: "title", w: 10, t: title, exactBoost: 25 });
    if (owner?.shortName && owner.shortName !== title) {
      pushField(fields, { k: "shortName", w: 8, t: owner.shortName, label: "Short name" });
    }
    pushField(fields, { k: "kind", w: 5, t: "pcb layout schematic board copper", label: "Type" });
    for (const ref of refs) pushField(fields, { k: "ref", w: 6.5, t: ref, exactBoost: 20, label: "PCB ref" });
    for (const net of nets) pushField(fields, { k: "net", w: 6, t: net, exactBoost: 20, label: "PCB net" });
    const thumb = owner ? thumbFor(owner.id) : null;
    items.push({
      uid: `pcb:${owner?.id || board.name}`,
      type: "pcb",
      category: categoryForType("pcb"),
      badge: "PCB",
      title,
      subtitle: subtitleParts.join(" · "),
      href: owner ? "/parts#" + materialHash(owner.id, { view: "pcb" }) : "/parts",
      ...(thumb ? { thumb } : {}),
      ...(owner ? { materialId: owner.id } : {}),
      view: "pcb",
      priority: 1,
      fields,
    });
  }

  return items;
}

function buildFitAndBenchItems({ catalog, clearances, wagoFits, benchRecords, thumbFor }) {
  const byId = materialIndex(catalog);
  const items = [];
  const seenWagoPairs = new Set();

  (clearances?.records || []).forEach((rec, idx) => {
    if (!rec?.title) return;
    const hostMat = byId.get(rec.host);
    const mateMat = byId.get(rec.mate);
    const wagoSpec = wagoFits?.[rec.mate];
    const wagoHost = wagoSpec?.hosts?.find((h) => h.material === rec.host) || null;
    if (wagoHost) seenWagoPairs.add(`${rec.mate}:${wagoHost.id}`);

    // Six rear port identification plates share HSM-0081 as mate; link each to its plate host.
    const linkMaterial = wagoSpec ? rec.mate
      : (rec.mate === "HSM-0081" && rec.host ? rec.host : (rec.mate || rec.host));
    const fitHost = wagoHost?.id || null;
    const href = "/parts#" + materialHash(linkMaterial, { view: "fit", ...(fitHost ? { fitHost } : {}) });
    const subtitle = `${mateMat?.shortName || mateMat?.description || rec.mate} in ${hostMat?.shortName || hostMat?.description || rec.host}`;
    const fields = [];
    pushField(fields, { k: "title", w: 9, t: rec.title, exactBoost: 30 });
    if (rec.note) pushField(fields, { k: "note", w: 4.5, t: truncate(rec.note, 220), label: "Clearance" });
    pushField(fields, { k: "kind", w: 3, t: `clearance fit tolerance ${rec.motion || ""}`.trim(), label: "Type" });

    const thumb = thumbFor(linkMaterial);
    items.push({
      uid: `fit:${rec.host}:${rec.mate}:${idx}`,
      type: "fit",
      category: categoryForType("fit"),
      badge: "Fit",
      title: rec.title,
      subtitle,
      href,
      ...(thumb ? { thumb } : {}),
      materialId: linkMaterial,
      view: "fit",
      ...(fitHost ? { viewParam: fitHost } : {}),
      fields,
    });
  });

  // Include any WAGO fit hosts not emitted by fitted-clearances.js (e.g. cold-core lid upright wells).
  for (const [matId, spec] of Object.entries(wagoFits || {})) {
    const mateMat = byId.get(matId);
    for (const host of spec?.hosts || []) {
      const pairKey = `${matId}:${host.id}`;
      if (seenWagoPairs.has(pairKey)) continue;
      seenWagoPairs.add(pairKey);
      const hostMat = byId.get(host.material);
      const title = `${spec.part?.label || `WAGO 221-${spec.sku}`} pocket · ${host.label}`;
      const fields = [];
      pushField(fields, { k: "title", w: 9, t: title, exactBoost: 30 });
      pushField(fields, { k: "kind", w: 3, t: "clearance fit tolerance static", label: "Type" });
      const thumb = thumbFor(matId);
      items.push({
        uid: `fit:${host.material}:${matId}:${host.id}`,
        type: "fit",
        category: categoryForType("fit"),
        badge: "Fit",
        title,
        subtitle: `${mateMat?.shortName || spec.part?.label || matId} in ${hostMat?.shortName || host.label}`,
        href: "/parts#" + materialHash(matId, { view: "fit", fitHost: host.id }),
        ...(thumb ? { thumb } : {}),
        materialId: matId,
        view: "fit",
        viewParam: host.id,
        fields,
      });
    }
  }

  for (const record of benchRecords || []) {
    const mat = byId.get(record.material);
    const matLabel = mat?.shortName || mat?.description || record.material;
    const thumb = thumbFor(record.material);
    for (const c of record.cases || []) {
      if (!c?.id || !c?.title) continue;
      const fields = [];
      pushField(fields, { k: "title", w: 9, t: c.title, exactBoost: 30 });
      if (c.guideTitle) pushField(fields, { k: "guide", w: 5, t: c.guideTitle, label: "Guide" });
      if (c.setup) pushField(fields, { k: "setup", w: 4, t: c.setup, label: "Setup" });
      const seenLandmarks = new Set();
      for (const landmark of c.landmarks || []) {
        if (landmark?.label && !seenLandmarks.has(landmark.label)) {
          seenLandmarks.add(landmark.label);
          pushField(fields, { k: "landmark", w: 5, t: landmark.label, label: "Landmark" });
        }
      }
      pushField(fields, { k: "kind", w: 3, t: "bench print photo trial", label: "Type" });

      items.push({
        uid: `bench:${c.id}`,
        type: "bench",
        category: categoryForType("bench"),
        badge: "Bench",
        title: c.title,
        subtitle: `Bench print case · ${matLabel}${c.date ? " · " + c.date : ""}`,
        href: "/parts#" + materialHash(record.material, { view: "bench", benchCase: c.id }),
        ...(thumb ? { thumb } : {}),
        materialId: record.material,
        view: "bench",
        viewParam: c.id,
        ...(c.date ? { date: c.date } : {}),
        fields,
      });
    }
  }

  return items;
}

function buildChangeAndUpdateItems({ repoRoot, changes }) {
  const items = [];

  const posts = tryOr(() => readUpdates(path.join(repoRoot, "updates")), []);
  for (const post of posts) {
    const range = post.start && post.end ? fmtRange(post.start, post.end) : (post.end || post.start || "");
    const subtitle = truncate(`${range}${post.lede ? " · " + post.lede : ""}`, 130);
    const fields = [];
    pushField(fields, { k: "title", w: 9, t: post.title });
    if (post.lede) pushField(fields, { k: "lede", w: 5.5, t: truncate(post.lede, 240), label: "Summary" });
    const seenHeadings = new Set();
    for (const rawLine of String(post.body || "").split(/\r?\n/)) {
      if (!rawLine.startsWith("## ")) continue;
      const heading = stripInlineMarkdown(rawLine.slice(3));
      if (heading && !seenHeadings.has(heading)) {
        seenHeadings.add(heading);
        pushField(fields, { k: "section", w: 4.5, t: heading, label: "Section" });
      }
    }
    items.push({
      uid: `update:${post.slug}`,
      type: "update",
      category: categoryForType("update"),
      badge: "Update",
      title: post.title,
      subtitle,
      href: `/updates/${post.slug}`,
      date: post.end || post.start || "",
      priority: -4,
      fields,
    });
  }

  const changeEntries = tryOr(
    () => (typeof changes?.read === "function" ? changes.read() : makeReader(path.join(repoRoot, "changes"))()),
    [],
  );
  for (const entry of changeEntries) {
    const isoDate = (entry.date || entry.id.slice(0, 10)).slice(0, 10);
    const shown = entry.shown || isoDate;
    const subtitle = truncate(`${shown}${entry.lede ? " · " + entry.lede : ""}`, 105);
    const fields = [];
    pushField(fields, { k: "title", w: 9, t: entry.title });
    if (entry.lede) pushField(fields, { k: "lede", w: 5.5, t: truncate(entry.lede, 160), label: "Change" });
    const seenCaptions = new Set();
    const seenMarks = new Set();
    for (const view of entry.views || []) {
      if (view.caption && seenCaptions.size < 2 && !seenCaptions.has(view.caption)) {
        seenCaptions.add(view.caption);
        pushField(fields, { k: "view", w: 4, t: truncate(view.caption, 120), label: "View" });
      }
      for (const mark of view.marks || []) {
        if (mark.label && seenMarks.size < 4 && !seenMarks.has(mark.label)) {
          seenMarks.add(mark.label);
          pushField(fields, { k: "mark", w: 4.5, t: mark.label, label: "Marked" });
        }
      }
    }
    items.push({
      uid: `change:${entry.id}`,
      type: "change",
      category: categoryForType("change"),
      badge: "Change",
      title: entry.title,
      subtitle,
      href: `/changes/${entry.id}`,
      date: isoDate,
      priority: -5,
      fields,
    });
  }

  return items;
}

function buildPageItems() {
  return SITE_PAGES.map((page) => ({
    uid: `page:${page.href}`,
    type: "page",
    category: categoryForType("page"),
    badge: "Page",
    title: page.title,
    subtitle: page.subtitle,
    href: page.href,
    priority: 1,
    fields: [
      { k: "title", w: 10, t: page.title, exactBoost: 30 },
      { k: "keywords", w: 6, t: page.keywords, label: "Page" },
    ],
  }));
}

// Builds the full site-wide search index from existing repository files without triggering any build.
export async function buildSearchIndex({ hardwareDir, repoRoot, store = null, pointersPath = null, changes = null } = {}) {
  const resolvedHardware = path.resolve(hardwareDir);
  const resolvedRoot = repoRoot ? path.resolve(repoRoot) : path.resolve(resolvedHardware, "..");
  void pointersPath;

  const catalog = tryOr(() => readMaterialCatalog(resolvedHardware), { materials: [], roots: [] });
  const bomLines = tryOr(() => readBomLines(resolvedHardware), []);
  const costs = tryOr(() => readPartCosts(resolvedHardware, catalog, bomLines), null);
  const stock = tryOr(() => readMaterialStock(resolvedHardware, catalog), null);
  const offers = tryOr(() => readSupplierOffers(resolvedHardware), null);
  const plates = readOptionalJson(path.join(resolvedHardware, "printed-parts", "plates.json"), []);
  const playbacks = tryOr(() => readPrintPlaybacks(), {});
  const clearances = tryOr(() => readFittedClearances(resolvedHardware, catalog.materials || []), { records: [] });
  const wagoFits = tryOr(() => readMaterialFits(resolvedHardware), {});
  const benchRecords = readBenchCases(resolvedHardware);
  const benchByMaterial = new Set(benchRecords.map((r) => r.material));

  const thumbFiles = new Set(tryOr(() => fs.readdirSync(partThumbnailDirectory), []));
  const thumbFor = (id) => (id && thumbFiles.has(`${id}.webp`) ? `/parts-thumbnails/${id}.webp` : null);

  const { scopeByMaterial, providerByMaterial, suppliersByMaterial } = buildScopeAndSuppliers(
    catalog, bomLines, costs, stock, offers, plates,
  );
  const { documentItems, drawingByMaterial } = buildDocumentItems({ hardwareDir: resolvedHardware, catalog, thumbFor });
  const { locationItems, featureItems, locationsByMaterial } = await collectScenesAndFeatures({
    hardwareDir: resolvedHardware, catalog, store, thumbFor,
  });
  const { materialItems, stockItems } = buildMaterialAndStockItems({
    catalog,
    costs,
    scopeByMaterial,
    providerByMaterial,
    suppliersByMaterial,
    locationsByMaterial,
    playbacks,
    clearances,
    wagoFits,
    benchByMaterial,
    drawingByMaterial,
    thumbFor,
  });

  const plateItems = buildPlateItems(plates);
  const simItems = buildSimItems(catalog, thumbFor);
  const wiringAndPcbItems = buildWiringAndPcbItems({ hardwareDir: resolvedHardware, catalog, thumbFor });
  const fitAndBenchItems = buildFitAndBenchItems({ catalog, clearances, wagoFits, benchRecords, thumbFor });
  const changeAndUpdateItems = buildChangeAndUpdateItems({ repoRoot: resolvedRoot, changes });
  const pageItems = buildPageItems();

  const items = [
    ...materialItems,
    ...stockItems,
    ...locationItems,
    ...featureItems,
    ...plateItems,
    ...documentItems,
    ...simItems,
    ...wiringAndPcbItems,
    ...fitAndBenchItems,
    ...changeAndUpdateItems,
    ...pageItems,
  ];

  const digest = createHash("sha256")
    .update(JSON.stringify({ version: SEARCH_INDEX_VERSION, items }))
    .digest("hex")
    .slice(0, 16);

  return {
    version: SEARCH_INDEX_VERSION,
    builtAt: new Date().toISOString(),
    etag: `"${digest}"`,
    items,
  };
}

function statSignature(filePath) {
  try {
    const st = fs.statSync(filePath);
    return `${st.mtimeMs}:${st.size}`;
  } catch {
    return "-";
  }
}

// Memoizes buildSearchIndex with lightweight source-file mtime checks and manual invalidation.
export function createSearchIndexCache(options = {}) {
  const hardwareDir = path.resolve(options.hardwareDir);
  const repoRoot = options.repoRoot ? path.resolve(options.repoRoot) : path.resolve(hardwareDir, "..");
  const ttlMs = options.ttlMs ?? 2000;
  const watchPaths = [
    path.join(hardwareDir, "ledger", "materials.json"),
    path.join(hardwareDir, "ledger", "bom.md"),
    path.join(hardwareDir, "ledger", "labor.md"),
    path.join(hardwareDir, "ledger", "batch-forecast.json"),
    path.join(hardwareDir, "printed-parts", "plates.json"),
    options.pointersPath || path.join(hardwareDir, "cad-artifacts.json"),
    path.join(repoRoot, "changes"),
    path.join(repoRoot, "updates"),
    path.join(repoRoot, "print-playbacks", "catalog.json"),
  ];

  const sourceStamp = () => watchPaths.map(statSignature).join("|");

  let cached = null;
  let cachedStamp = null;
  let checkedAt = 0;
  let inflight = null;

  function invalidate() {
    cached = null;
    cachedStamp = null;
    checkedAt = 0;
  }

  async function get() {
    const now = Date.now();
    if (cached && now - checkedAt < ttlMs) return cached;
    const stamp = sourceStamp();
    if (cached && stamp === cachedStamp) {
      checkedAt = now;
      return cached;
    }
    if (!inflight) {
      inflight = buildSearchIndex({ ...options, hardwareDir, repoRoot })
        .then((index) => {
          cached = index;
          cachedStamp = stamp;
          checkedAt = Date.now();
          return index;
        })
        .finally(() => {
          inflight = null;
        });
    }
    return inflight;
  }

  get.get = get;
  get.invalidate = invalidate;
  return get;
}
