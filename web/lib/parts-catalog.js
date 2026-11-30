// The Parts page draws its cards from the shipped BOM, assembly models and registered tooling.
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { materialHash } from "../contracts/material-tabs.js";
import { locationMaterialHash } from "../contracts/material-instances.js";
import { explodeBom, hasDrawnLocation, materialForFile, materialIndex, modelForMaterial, ownStepModel } from "../contracts/materials.js";
import { FAUCET_FINISHES } from "../contracts/faucet-options.js";
import { rollupCost } from "../contracts/part-costs.js";
import { ASSEMBLIES } from "../contracts/parts-tree.js";
import { readBomLines } from "./bom-lines.js";
import { readMaterialCatalog } from "./material-catalog.js";
import { readPartCosts } from "./part-costs.js";

export const partThumbnailDirectory = fileURLToPath(new URL("../public/parts-thumbnails/", import.meta.url));

// The per-unit sourcing record names the providers that deliver work made to the project's order.
const providers = [
  ["SendCutSend", /\bSendCutSend\b/i],
  ["JLCPCB", /\bJLCPCB\b/i],
  ["Lulu", /\bLulu\b/i],
  ["OnlineMetals", /\bOnlineMetals #12498\b/i],
];

// Show the evaporator coil in its installed form under the copper tubing it is wound from.
const formedFromStock = new Set(["HSM-0015"]);

export function selectCatalogParts(catalog, ledger) {
  const index = materialIndex(catalog);
  const options = { finish: FAUCET_FINISHES[0].id };
  const toolRoots = catalog.roots.filter(id => index.get(id)?.kind === "tooling");
  const subjects = (root) => explodeBom(catalog, root, options).map(({ material }) => material);
  const machine = subjects(catalog.cost_root);
  const toolParts = toolRoots.flatMap(subjects);
  const equipment = [...toolRoots.map(id => index.get(id)), ...toolParts]
    .flatMap(tool => tool.relations || [])
    .filter(relation => relation.kind === "used-with")
    .map(relation => index.get(relation.material))
    .filter(material => material?.kind === "equipment");
  const sourcing = new Map();
  for (const line of ledger) {
    const provider = providers.find(([, pattern]) => pattern.test(line.name))?.[0];
    for (const { id } of line.targets || []) {
      if (!sourcing.has(id) || provider) sourcing.set(id, { provider, section: line.sectionName });
    }
  }

  function group(materials) {
    const parts = [...new Map(materials.map(material => [material.id, material])).values()]
      .map(material => ({ material, ...sourcing.get(material.id) }));
    const byName = (a, b) => a.material.description.localeCompare(b.material.description, "en", { numeric: true });
    return {
      madeToOrder: parts.filter(part => part.provider).sort((a, b) =>
        a.provider.localeCompare(b.provider) || byName(a, b)),
      offTheShelf: parts.filter(({ material, provider }) => !provider && (
        ["purchased", "equipment"].includes(material.kind) || formedFromStock.has(material.id)
      )).sort(byName),
    };
  }
  const assemblies = ASSEMBLIES.map(({ model }) => ({ model, material: materialForFile(catalog, model) }));
  return { machine: { ...group(machine), assemblies }, tools: group([...toolParts, ...equipment]) };
}

export function readPartsCatalog(hardwareDir) {
  const catalog = readMaterialCatalog(hardwareDir);
  const ledger = readBomLines(hardwareDir);
  const groups = selectCatalogParts(catalog, ledger);
  try { catalog.costs = readPartCosts(hardwareDir, catalog, ledger); }
  catch { catalog.costs = null; }
  const costMemo = new Map();
  const rankedCost = (id) => {
    const { usd, costed } = rollupCost(catalog, id, catalog.costs?.options, costMemo);
    return costed ? usd : -Infinity;
  };
  const byCost = (a, b) => {
    const left = rankedCost(a.id), right = rankedCost(b.id);
    return left === right ? 0 : right - left;
  };
  const images = new Set(fs.existsSync(partThumbnailDirectory) ? fs.readdirSync(partThumbnailDirectory) : []);
  const thumbnail = (id) => {
    const name = `${id}.webp`;
    return id && images.has(name) ? `/parts-thumbnails/${name}` : null;
  };
  const catalogOptions = { finish: FAUCET_FINISHES[0].id };
  const cards = (parts, { preferLocations = false } = {}) => parts.map(({ material, provider, section }) => {
    const useLocations = !material.pcb
      && (preferLocations || !ownStepModel(catalog, material.id))
      && hasDrawnLocation(catalog, material.id, catalogOptions);
    const hash = useLocations
      ? locationMaterialHash(material.id)
      : materialHash(material.id, material.pcb ? { view: "pcb" } : { panel: "materials" });
    return {
      id: material.id,
      name: material.description,
      href: provider === "Lulu" ? "/read/install-guide/install-guide.pdf" : `/parts#${hash}`,
      image: thumbnail(material.id),
      ...(provider && { provider }),
      ...(section && { section }),
    };
  });
  const result = Object.fromEntries(Object.entries(groups).map(([scope, entries]) => [scope, {
    madeToOrder: cards(entries.madeToOrder),
    offTheShelf: cards(entries.offTheShelf, { preferLocations: true }).sort(byCost),
  }]));
  result.machine.assemblyImages = Object.fromEntries(groups.machine.assemblies
    .map(({ model, material }) => [model, thumbnail(material?.id)]));
  const index = materialIndex(catalog);
  result.tools.assemblies = catalog.roots.map(id => index.get(id))
    .filter(material => material?.kind === "tooling" && modelForMaterial(catalog, material.id))
    .map(({ id, description }) => ({ id, name: description, href: `/parts#${materialHash(id)}` }));
  return result;
}
