// The stock ledger derives opening on-hand and incoming balances from the purchase ledger and layers recorded physical work on top.
import fs from "node:fs";
import path from "node:path";

export const materialKey = (material, finish) =>
  material + (finish ? ":" + finish : "");
export const availableStock = (balance) =>
  Number.isFinite(balance?.onHand)
    ? Math.max(0, balance.onHand - (balance.reserved || 0))
    : null;

const ACQUIRED_FULFILLMENTS = new Set(["ACQUIRED", "REPLACEMENT"]);
const roundQty = (value) => Math.round(value * 1e9) / 1e9;
const purchasesCache = new Map();

function precisionDate(value) {
  if (!value) return null;
  if (typeof value === "string") return value.slice(0, 10);
  if (value.precision === "day" && typeof value.value === "string")
    return value.value;
  return null;
}

function purchaseDate(purchase) {
  return (
    precisionDate(purchase.delivery_date) ||
    precisionDate(purchase.receipt_date) ||
    precisionDate(purchase.order_date) ||
    precisionDate(purchase.row_date)
  );
}

function statKey(file) {
  try {
    const stat = fs.statSync(file);
    return `${stat.mtimeMs}:${stat.size}`;
  } catch {
    return "missing";
  }
}

export function readPurchasesIndex(hardwareDir) {
  const exportFile = path.join(hardwareDir, "ledger/purchases.export.json");
  const markdownFile = path.join(hardwareDir, "ledger/purchases.md");
  const exportKey = statKey(exportFile);
  if (exportKey === "missing") return null;
  const mdKey = statKey(markdownFile);
  const cacheKey = `${exportFile}|${exportKey}|${mdKey}`;
  const cached = purchasesCache.get(cacheKey);
  if (cached) return cached;

  const exported = JSON.parse(fs.readFileSync(exportFile, "utf8"));
  const byId = new Map();
  for (const purchase of exported.purchases || []) {
    if (purchase.purchase_id) byId.set(purchase.purchase_id, purchase);
  }

  const lineById = new Map();
  const byAsin = new Map();
  if (mdKey !== "missing") {
    const lines = fs.readFileSync(markdownFile, "utf8").split(/\r?\n/);
    for (let index = 0; index < lines.length; index++) {
      const line = lines[index];
      const match = line.match(/<!--purchase:(pur-[A-Za-z0-9_-]+)-->/);
      if (!match) continue;
      const id = match[1];
      lineById.set(id, index + 1);
      const cells = line.trim().replace(/^\|/, "").replace(/\|$/, "").split("|");
      if (cells.length === 8) {
        const asins = new Set(cells[1].match(/\bB0[A-Z0-9]{8}\b/g) || []);
        for (const asin of asins) {
          let list = byAsin.get(asin);
          if (!list) {
            list = [];
            byAsin.set(asin, list);
          }
          list.push(id);
        }
      }
    }
  }

  const result = { byId, lineById, byAsin };
  if (purchasesCache.size > 16) purchasesCache.clear();
  purchasesCache.set(cacheKey, result);
  return result;
}

function deriveResource(resource, record, purchases) {
  const item = structuredClone(resource);
  if (!purchases || (!resource.match && !resource.purchases && !resource.reported))
    return item;

  const matched = new Map();
  if (resource.match) {
    const asins = Array.isArray(resource.match.asins)
      ? resource.match.asins
      : resource.match.asin
        ? [resource.match.asin]
        : [];
    const exclude = new Set(resource.match.exclude || []);
    const overrides = resource.match.overrides || {};
    const packSize = resource.match.packSize ?? 1;
    for (const asin of asins) {
      for (const id of purchases.byAsin.get(asin) || []) {
        if (exclude.has(id)) continue;
        const purchase = purchases.byId.get(id);
        if (!purchase || purchase.record_role === "group_summary") continue;
        const quantity =
          overrides[id] != null
            ? overrides[id]
            : (purchase.quantity ?? 1) * packSize;
        matched.set(id, { purchase, quantity });
      }
    }
  }
  for (const entry of resource.purchases || []) {
    const id = typeof entry === "string" ? entry : entry.id;
    const purchase = purchases.byId.get(id);
    if (!purchase)
      throw new Error(
        `Unknown purchase ${id} referenced by stock resource ${resource.id}`,
      );
    const quantity =
      typeof entry === "object" && entry.quantity != null
        ? entry.quantity
        : (purchase.quantity ?? 1) *
          ((typeof entry === "object" && entry.packSize) || 1);
    matched.set(id, { purchase, quantity });
  }

  const dates = [];
  const derivedSources = [];
  for (const [id, { purchase }] of matched) {
    const date = purchaseDate(purchase);
    if (date) dates.push(date);
    const line = purchases.lineById.get(id);
    derivedSources.push({
      path: "hardware/ledger/purchases.md",
      purchase: id,
      ...(line ? { line } : {}),
    });
  }
  if (resource.reported?.asOf) dates.push(resource.reported.asOf);
  dates.sort();
  const latestDate = dates.at(-1) || resource.asOf || record.opening?.asOf || null;

  if (resource.reported) {
    const through = resource.reported.through || resource.reported.asOf || "";
    let extraAcquired = 0;
    let incoming = 0;
    for (const { purchase, quantity } of matched.values()) {
      if (purchase.fulfillment === "ON-ORDER") incoming += quantity;
      else if (ACQUIRED_FULFILLMENTS.has(purchase.fulfillment)) {
        const date = purchaseDate(purchase) || "";
        if (date > through) extraAcquired += quantity;
      }
    }
    item.onHand = roundQty(resource.reported.onHand + extraAcquired);
    item.incoming = roundQty(incoming);
    item.estimated = resource.estimated ?? true;
    item.basis = resource.basis || "reported";
    item.asOf = latestDate;
  } else if (resource.balanceUnknown) {
    item.onHand = null;
    item.incoming = 0;
    item.estimated = resource.estimated ?? false;
    item.basis =
      resource.basis ||
      (resource.purchaseReference ? "related_purchase" : "unknown");
    item.asOf = latestDate;
  } else {
    let acquired = 0;
    let incoming = 0;
    for (const { purchase, quantity } of matched.values()) {
      if (ACQUIRED_FULFILLMENTS.has(purchase.fulfillment)) acquired += quantity;
      else if (purchase.fulfillment === "ON-ORDER") incoming += quantity;
    }
    const deducted = resource.deducted || 0;
    item.onHand = roundQty(Math.max(0, acquired - deducted));
    item.incoming = roundQty(incoming);
    item.estimated = resource.estimated ?? item.onHand > 0;
    item.basis =
      resource.basis ||
      (item.onHand === 0 && item.incoming > 0 ? "order" : "purchase_ledger");
    item.asOf = latestDate;
    if (!item.note) {
      if (item.onHand === 0 && item.incoming > 0)
        item.note =
          "On order in the purchase ledger; arrival is required before assembly.";
      else if (deducted > 0)
        item.note = `Derived from the purchase ledger minus a provisional reserve of ${deducted} ${item.unit}; usable remainder is uncounted.`;
      else if (item.estimated)
        item.note =
          "Derived from the purchase ledger; usable remainder after development is not separately counted.";
      else item.note = "Derived from the purchase ledger.";
    }
  }

  item.reserved = resource.reserved || 0;
  const extraSources = (resource.sources || []).filter(
    (source) => source.path !== "hardware/ledger/purchases.md",
  );
  item.sources = [...derivedSources, ...extraSources];
  return item;
}

export function projectStock(record, purchases = null) {
  const resources = Object.fromEntries(
    (record.resources || []).map((resource) => [
      resource.id,
      deriveResource(resource, record, purchases),
    ]),
  );
  const materials = {},
    builds = [];
  const balance = (entry, create = true) => {
    if (entry.resource) return resources[entry.resource];
    const key = materialKey(entry.material, entry.finish);
    if (!materials[key] && create)
      materials[key] = {
        material: entry.material,
        ...(entry.finish && { finish: entry.finish }),
        onHand: null,
        reserved: 0,
      };
    return materials[key];
  };
  const evidence = (target, event) => {
    target.sources = [
      { path: "hardware/ledger/stock.json", event: event.id },
      ...(event.sources || []),
    ];
    target.lastEvent = event.id;
  };
  for (const observation of record.observations || []) {
    const target = balance(observation);
    if (target) Object.assign(target, observation);
  }
  for (const event of record.events || []) {
    if (event.kind === "count") {
      const target = balance(event);
      if (target) {
        Object.assign(
          target,
          {
            onHand: event.quantity,
            estimated: Boolean(event.estimated),
            asOf: event.occurredAt,
            note: event.note || "Physical stock count recorded.",
            basis: "count",
          },
          ...(event.incoming == null ? [] : [{ incoming: event.incoming }]),
          ...(event.reserved == null ? [] : [{ reserved: event.reserved }]),
        );
        evidence(target, event);
      }
    }
    if (event.kind === "receipt") {
      const target = balance(event);
      if (target) {
        target.onHand = (target.onHand ?? 0) + event.quantity;
        target.incoming = Math.max(0, (target.incoming || 0) - event.quantity);
        target.asOf = event.occurredAt;
        target.note =
          event.note || "Receipt recorded; usable stock follows this ledger.";
        target.basis = "receipt";
        evidence(target, event);
      }
    }
    if (event.kind === "completion") {
      for (const input of event.inputs) {
        const target = balance(input);
        if (target && Number.isFinite(target.onHand))
          target.onHand -= input.quantity;
        if (target && input.estimated) target.estimated = true;
        if (target) {
          target.asOf = event.occurredAt;
          target.note =
            "Recorded use is deducted from the last balance; a physical count establishes the remaining usable stock.";
          evidence(target, event);
        }
      }
      const output = balance(event.output);
      if (output) {
        output.onHand = (output.onHand ?? 0) + event.output.quantity;
        output.asOf = event.occurredAt;
        output.note = event.note || "Completed stock from recorded work.";
        evidence(output, event);
      }
      builds.push({ ...event, ...event.output, completedAt: event.occurredAt });
    }
  }
  for (const item of [
    ...Object.values(resources),
    ...Object.values(materials),
  ]) {
    item.available = availableStock(item);
    if (item.onHand < 0) {
      item.needsCount = true;
      item.estimated = true;
      item.note =
        "Recorded consumption exceeds the last balance; a stock count is needed.";
    }
  }
  const dates = [...Object.values(resources), ...Object.values(materials)]
    .map((item) => item.asOf)
    .filter(Boolean)
    .sort();
  return {
    opening: record.opening,
    resources,
    materials,
    builds,
    events: record.events || [],
    asOf: dates.at(-1) || record.opening?.asOf,
  };
}

export function readStockLedger(hardwareDir) {
  const record = JSON.parse(
    fs.readFileSync(path.join(hardwareDir, "ledger/stock.json"), "utf8"),
  );
  const purchases = readPurchasesIndex(hardwareDir);
  return { record, ...projectStock(record, purchases) };
}
