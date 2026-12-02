// Stock tests exercise physical completion and the shared build and purchase projections on disposable ledgers.
import { test, afterEach } from "node:test";
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { randomUUID } from "node:crypto";
import { readMaterialCatalog } from "../lib/material-catalog.js";
import { readMaterialStock } from "../lib/material-stock.js";
import { readStockLedger } from "../lib/stock-ledger.js";
import { readBatchForecast } from "../lib/batch-forecast.js";
import { readPartCosts } from "../lib/part-costs.js";
import {
  completionProposal,
  recordStockEvent,
  stockTarget,
} from "../lib/stock-operations.js";
import { planMaterial } from "../contracts/material-stock.js";

import { stockFixture, cleanupStockFixtures } from "./helpers/stock-fixture.js";
afterEach(cleanupStockFixtures);

const catalog = (folder) => {
  const value = readMaterialCatalog(folder);
  value.stock = readMaterialStock(folder, value);
  return value;
};
const record = (folder, event) =>
  recordStockEvent(folder, {
    id: randomUUID(),
    occurredAt: "2026-11-08T18:00:00Z",
    ...event,
  });
const count = (folder, material, quantity, extra = {}) =>
  record(folder, { kind: "count", material, quantity, ...extra });
const row = (forecast, id) =>
  forecast.batches[0].rows.find((item) => item.stock === id);

test("a completion consumes components, adds its output and records work once", () => {
  const folder = stockFixture();
  count(folder, "HSM-1002", 2);
  const before = readBatchForecast(folder, null),
    value = catalog(folder),
    proposal = completionProposal(value, "HSM-1001");
  const result = record(folder, {
    ...proposal,
    attendedMinutes: 7,
    note: "Assembled from ready components",
  });
  const after = readStockLedger(folder);
  assert.equal(after.resources.screws.onHand, 8);
  assert.equal(after.materials["HSM-1002"].onHand, 1);
  assert.equal(after.materials["HSM-1001"].onHand, 1);
  assert.equal(after.resources["petgf-black"].onHand, 10);
  assert.equal(after.builds[0].attendedMinutes, 7);
  assert.equal(after.builds[0].quantity, 1);
  const forecast = readBatchForecast(folder, null);
  assert.equal(
    forecast.batches[0].cashCents,
    before.batches[0].cashCents,
    "embodied inputs are not bought again",
  );
  assert.equal(row(forecast, "screws").required, 8);
  const retry = recordStockEvent(folder, {
    ...proposal,
    occurredAt: result.event.occurredAt,
    attendedMinutes: 7,
    note: "Assembled from ready components",
  });
  assert.equal(retry.duplicate, true);
  assert.equal(readStockLedger(folder).resources.screws.onHand, 8);
});

test("completed stock satisfies build and purchase demand without remaking its contents", () => {
  const folder = stockFixture();
  count(folder, "HSM-1002", 1);
  record(folder, {
    ...completionProposal(catalog(folder), "HSM-1001"),
    attendedMinutes: 4,
  });
  const value = catalog(folder),
    plan = planMaterial(value, "HSM-1001");
  assert.equal(plan.materials[0].fromStock, 1);
  assert.equal(plan.resources.length, 0);
  const forecast = readBatchForecast(folder, null);
  assert.equal(row(forecast, "screws").required, 8);
  assert.equal(row(forecast, "petgf-black").required, 2);
});

test("manufacturing inputs remain available when prices change", () => {
  const folder = stockFixture(),
    before = catalog(folder).stock.inputs;
  const file = path.join(folder, "ledger/bom.md");
  fs.writeFileSync(
    file,
    fs
      .readFileSync(file, "utf8")
      .replaceAll("$10", "$99")
      .replaceAll("$5", "$50")
      .replaceAll("$1", "$20")
      .replaceAll("$2", "$40"),
  );
  assert.deepEqual(catalog(folder).stock.inputs, before);
});

test("receipts make ordered stock available in both projections", () => {
  const folder = stockFixture();
  record(folder, { kind: "receipt", material: "HSM-1004", quantity: 1 });
  const value = catalog(folder),
    stock = readStockLedger(folder);
  assert.equal(stock.resources.regulators.onHand, 1);
  assert.equal(stock.resources.regulators.incoming, 1);
  assert.equal(planMaterial(value, "HSM-1004").status, "covered");
  const forecast = readBatchForecast(folder, null);
  assert.equal(row(forecast, "regulators").onHand, 1);
  assert.equal(row(forecast, "regulators").incoming, 1);
});

test("counting a purchased material updates its supplier stock identity", () => {
  const folder = stockFixture();
  count(folder, "HSM-1003", 6);
  const stock = readStockLedger(folder);
  assert.equal(stock.resources.screws.onHand, 6);
  assert.equal(stock.materials["HSM-1003"], undefined);
  assert.deepEqual(stockTarget(catalog(folder), "HSM-1003"), {
    resource: "screws",
  });
});

test("reservations reduce availability consistently", () => {
  const folder = stockFixture();
  record(folder, {
    kind: "count",
    resource: "screws",
    quantity: 10,
    reserved: 4,
  });
  assert.equal(catalog(folder).stock.resources.screws.available, 6);
  const forecast = readBatchForecast(folder, null);
  assert.equal(row(forecast, "screws").available, 6);
});

test("reusable equipment covers a batch and remains after completion", () => {
  const folder = stockFixture(),
    file = path.join(folder, "ledger/stock.json"),
    stock = JSON.parse(fs.readFileSync(file, "utf8"));
  stock.resources.push({
    id: "bath",
    name: "Bath",
    unit: "ea",
    onHand: 1,
    planning: { root: "HSM-1000", perUnit: 1, reusable: true },
  });
  fs.writeFileSync(file, JSON.stringify(stock));
  fs.appendFileSync(
    path.join(folder, "ledger/bom.md"),
    "\n## 12. Shop\n| Bath | | 1 | $1 | $1 <!--@consumables--><!--parts HSM-1002--> |\n",
  );
  const value = catalog(folder);
  const plan = planMaterial(value, "HSM-1000", 20, { finish: "white" });
  const bath = plan.resources.find((input) => input.resource === "bath");
  assert.equal(bath.needed, 1);
  assert.equal(bath.status, "covered");
  const proposal = completionProposal(value, "HSM-1002");
  assert.ok(!proposal.inputs.some((input) => input.resource === "bath"));
  record(folder, proposal);
  assert.equal(readStockLedger(folder).resources.bath.onHand, 1);
  assert.throws(
    () =>
      record(folder, {
        ...proposal,
        id: randomUUID(),
        inputs: [{ resource: "bath", quantity: 1, unit: "ea" }],
      }),
    /Reusable/,
  );
});

test("provisional purchasing reserves shrink with completed-stock credits", () => {
  const folder = stockFixture(),
    file = path.join(folder, "ledger/stock.json"),
    stock = JSON.parse(fs.readFileSync(file, "utf8"));
  const material = stock.resources.find((item) => item.id === "petgf-black");
  material.onHand = 0;
  material.planning.purchaseReserve = { 5: 10, 10: 20, 20: 40 };
  fs.writeFileSync(file, JSON.stringify(stock));
  const before = row(readBatchForecast(folder, null), "petgf-black");
  assert.equal(before.required, 2.5);
  assert.equal(before.quantity, 10);
  count(folder, "HSM-1002", 4);
  const after = row(readBatchForecast(folder, null), "petgf-black");
  assert.equal(after.required, 0.5);
  assert.equal(after.quantity, 2);
  count(folder, "HSM-1000", 5, { finish: "white" });
  assert.equal(row(readBatchForecast(folder, null), "petgf-black"), undefined);
});

test("finish applies to colored parts and stays off common assemblies", () => {
  const folder = stockFixture();
  const proposal = completionProposal(catalog(folder), "HSM-1001", 1, "black");
  assert.equal(proposal.output.finish, undefined);
  assert.equal(
    proposal.inputs.find((input) => input.material === "HSM-1002").finish,
    undefined,
  );
  count(folder, "HSM-1005", 1, { finish: "white" });
  assert.equal(
    planMaterial(catalog(folder), "HSM-1005", 1, { finish: "white" })
      .materials[0].fromStock,
    1,
  );
  assert.equal(
    planMaterial(catalog(folder), "HSM-1005", 1, { finish: "black" })
      .materials[0].fromStock,
    0,
  );
  assert.throws(() => count(folder, "HSM-1005", 1), /finish/);
});

test("a new completion makes additional output even when some is already held", () => {
  const folder = stockFixture();
  count(folder, "HSM-1001", 2);
  const proposal = completionProposal(catalog(folder), "HSM-1001");
  assert.equal(proposal.inputs.length, 2);
  record(folder, proposal);
  assert.equal(readStockLedger(folder).materials["HSM-1001"].onHand, 3);
});

test("bad data and a conflicting retry leave the whole ledger unchanged", () => {
  const folder = stockFixture(),
    file = path.join(folder, "ledger/stock.json");
  const before = fs.readFileSync(file, "utf8");
  const proposal = completionProposal(catalog(folder), "HSM-1001");
  assert.throws(() =>
    record(folder, {
      ...proposal,
      inputs: [{ resource: "screws", quantity: -1 }],
    }),
  );
  assert.equal(fs.readFileSync(file, "utf8"), before);
  assert.equal(fs.existsSync(file + ".lock"), false);
  const result = record(folder, proposal);
  const stable = fs.readFileSync(file, "utf8");
  assert.throws(
    () =>
      recordStockEvent(folder, {
        ...result.event,
        output: { material: "HSM-1001", quantity: 2 },
      }),
    /different work/,
  );
  assert.equal(fs.readFileSync(file, "utf8"), stable);
});

test("recorded use beyond an estimated balance remains visible and asks for a count", () => {
  const folder = stockFixture();
  const proposal = completionProposal(catalog(folder), "HSM-1001");
  proposal.inputs = [{ resource: "screws", quantity: 12, unit: "pieces" }];
  record(folder, proposal);
  const stock = readStockLedger(folder);
  assert.equal(stock.resources.screws.onHand, -2);
  assert.equal(stock.resources.screws.available, 0);
  assert.equal(stock.resources.screws.needsCount, true);
  assert.doesNotThrow(() => readBatchForecast(folder, null));
});

test("missing opening counts do not invent a remaining balance", () => {
  const folder = stockFixture();
  record(folder, completionProposal(catalog(folder), "HSM-1001"));
  const stock = readStockLedger(folder);
  assert.equal(stock.materials["HSM-1002"].onHand, null);
  assert.equal(stock.materials["HSM-1001"].onHand, 1);
});

test("a stock writer holds the ledger while another writer is active", () => {
  const folder = stockFixture(),
    lock = path.join(folder, "ledger/stock.json.lock");
  fs.writeFileSync(lock, JSON.stringify({ pid: process.pid }));
  assert.throws(() => count(folder, "HSM-1002", 1), /retry/);
  fs.rmSync(lock);
  count(folder, "HSM-1002", 1);
  assert.equal(readStockLedger(folder).materials["HSM-1002"].onHand, 1);
});

test("physical definitions price through the same material configurations", () => {
  const folder = stockFixture(),
    value = catalog(folder);
  value.costs = readPartCosts(folder, value);
  assert.equal(value.costs.ledger.usd, 18);
  assert.equal(value.costs.direct["HSM-1002"].elements[0].measure.value, 0.5);
});

test("purchase-derived balances track ON-ORDER to ACQUIRED, ASIN reorders, deductions, and reported baselines without editing stock.json", () => {
  const folder = stockFixture();
  const ledgerDir = path.join(folder, "ledger");
  const write = (name, value) =>
    fs.writeFileSync(
      path.join(ledgerDir, name),
      typeof value === "string" ? value : JSON.stringify(value, null, 2),
    );
  const stock = JSON.parse(fs.readFileSync(path.join(ledgerDir, "stock.json"), "utf8"));
  stock.schema = 3;
  stock.bindings = {};
  stock.resources = [
    {
      id: "petgf-black",
      name: "PET-GF Black",
      unit: "kg",
      match: { asin: "B0TESTFIL1", packSize: 3 },
      reported: { onHand: 5, asOf: "2026-10-13" },
      planning: { root: "HSM-1000", perUnit: 0.5, materialAllowance: 0 },
    },
    {
      id: "petgf-white",
      name: "PET-GF White",
      unit: "kg",
      reported: { onHand: 2, asOf: "2026-10-13" },
      planning: { root: "HSM-1000", perUnit: 0.1, materialAllowance: 0 },
    },
    {
      id: "screws",
      name: "Screws",
      materials: ["HSM-1003"],
      unit: "pieces",
      match: { asin: "B0TESTSCR1", packSize: 20, exclude: ["pur-bad-batch"] },
      deducted: 5,
      planning: { root: "HSM-1000", perUnit: 2, materialAllowance: 0 },
    },
    {
      id: "regulators",
      name: "Custom board",
      materials: ["HSM-1004"],
      unit: "pieces",
      purchases: [{ id: "pur-board-1" }],
      planning: { root: "HSM-1000", perUnit: 1, materialAllowance: 0 },
    },
  ];
  write("stock.json", stock);

  const mdRows = [
    "| Item | Source | Qty | Cost | Order | Ordered | Delivered | Status |",
    "|---|---|---|---|---|---|---|---|",
    "| <!--purchase:pur-fil-old--> Old spool | [B0TESTFIL1](https://www.amazon.com/dp/B0TESTFIL1) | 1 | $75 | 1 | 2026-10-01 | 2026-10-03 | ACQUIRED |",
    "| <!--purchase:pur-fil-new--> New spool | [B0TESTFIL1](https://www.amazon.com/dp/B0TESTFIL1) | 1 | $75 | 2 | 2026-11-29 | — | ON-ORDER |",
    "| <!--purchase:pur-scr-1--> Screws pack | [B0TESTSCR1](https://www.amazon.com/dp/B0TESTSCR1) | 1 pk (20) | $8 | 3 | 2026-11-01 | 2026-11-03 | ACQUIRED |",
    "| <!--purchase:pur-bad-batch--> Bad batch | [B0TESTSCR1](https://www.amazon.com/dp/B0TESTSCR1) | 1 pk (20) | $8 | 4 | 2026-10-01 | 2026-10-02 | ACQUIRED |",
    "| <!--purchase:pur-desc-ref--> Sealant for B0TESTSCR1 | [B0OTHER001](https://www.amazon.com/dp/B0OTHER001) | 1 | $5 | 5 | 2026-11-05 | 2026-11-06 | ACQUIRED |",
    "| <!--purchase:pur-board-1--> Custom board | [jlcpcb.com](https://jlcpcb.com/) | 5 | $95 | W1 | 2026-11-29 | — | ON-ORDER |",
  ];
  write("purchases.md", mdRows.join("\n") + "\n");

  const purchasesExport = {
    purchases: [
      { purchase_id: "pur-fil-old", fulfillment: "ACQUIRED", quantity: 1, delivery_date: { precision: "day", value: "2026-10-03" } },
      { purchase_id: "pur-fil-new", fulfillment: "ON-ORDER", quantity: 1, order_date: { precision: "day", value: "2026-11-29" } },
      { purchase_id: "pur-scr-1", fulfillment: "ACQUIRED", quantity: 1, delivery_date: { precision: "day", value: "2026-11-03" } },
      { purchase_id: "pur-bad-batch", fulfillment: "ACQUIRED", quantity: 1, delivery_date: { precision: "day", value: "2026-10-02" } },
      { purchase_id: "pur-desc-ref", fulfillment: "ACQUIRED", quantity: 1, delivery_date: { precision: "day", value: "2026-11-06" } },
      { purchase_id: "pur-board-1", fulfillment: "ON-ORDER", quantity: 5, order_date: { precision: "day", value: "2026-11-29" } },
    ],
  };
  write("purchases.export.json", purchasesExport);

  const before = readStockLedger(folder);
  assert.equal(before.resources["petgf-black"].onHand, 5, "historical purchase <= reported.asOf is folded into baseline");
  assert.equal(before.resources["petgf-black"].incoming, 3, "ON-ORDER purchase adds to incoming");
  assert.equal(before.resources.screws.onHand, 15, "20 acquired - 5 deducted; excluded batch and description cross-ref ignored");
  assert.equal(before.resources.screws.incoming, 0);
  assert.equal(before.resources.regulators.onHand, 0);
  assert.equal(before.resources.regulators.incoming, 5);
  assert.equal(before.resources.regulators.estimated, false);
  assert.equal(before.resources.regulators.sources[0].line, 8, "live line number resolved from purchases.md");
  assert.equal(catalog(folder).stock.inputs["HSM-1004"][0].resource, "regulators", "resource.materials binds HSM-xxxx directly");

  // Flip ON-ORDER -> ACQUIRED and add a new Amazon reorder without touching stock.json
  mdRows.push("| <!--purchase:pur-scr-2--> Screws reorder | [B0TESTSCR1](https://www.amazon.com/dp/B0TESTSCR1) | 2 pk (40) | $16 | 6 | 2026-12-01 | — | ON-ORDER |");
  write("purchases.md", mdRows.join("\n") + "\n");
  purchasesExport.purchases[1] = { purchase_id: "pur-fil-new", fulfillment: "ACQUIRED", quantity: 1, delivery_date: { precision: "day", value: "2026-12-02" } };
  purchasesExport.purchases[5] = { purchase_id: "pur-board-1", fulfillment: "ACQUIRED", quantity: 5, delivery_date: { precision: "day", value: "2026-12-03" } };
  purchasesExport.purchases.push({ purchase_id: "pur-scr-2", fulfillment: "ON-ORDER", quantity: 2, order_date: { precision: "day", value: "2026-12-01" } });
  write("purchases.export.json", purchasesExport);

  const after = readStockLedger(folder);
  assert.equal(after.resources["petgf-black"].onHand, 8, "post-baseline delivery adds +3 kg");
  assert.equal(after.resources["petgf-black"].incoming, 0);
  assert.equal(after.resources.regulators.onHand, 5, "delivery flips ON-ORDER to onHand without editing stock.json");
  assert.equal(after.resources.regulators.incoming, 0);
  assert.equal(after.resources.regulators.asOf, "2026-12-03");
  assert.equal(after.resources.screws.onHand, 15);
  assert.equal(after.resources.screws.incoming, 40, "new ASIN reorder picked up automatically");

  // Broken purchase reference fails fast
  stock.resources[3].purchases.push({ id: "pur-does-not-exist" });
  write("stock.json", stock);
  assert.throws(() => readStockLedger(folder), /Unknown purchase pur-does-not-exist/);
});

test("published stock.json derives balances from purchases without duplicate order status or line numbers", () => {
  const hardware = fileURLToPath(new URL("../../hardware", import.meta.url));
  const raw = JSON.parse(fs.readFileSync(path.join(hardware, "ledger/stock.json"), "utf8"));
  assert.equal(raw.schema, 3);
  assert.equal(raw.observations, undefined, "observations patch layer retired");
  for (const resource of raw.resources) {
    assert.equal(resource.onHand, undefined, `${resource.id} must derive onHand from purchases or reported`);
    assert.equal(resource.incoming, undefined, `${resource.id} must derive incoming from purchases`);
    for (const source of resource.sources || []) {
      assert.notEqual(source.path, "hardware/ledger/purchases.md", `${resource.id} must not hardcode purchases.md lines`);
    }
  }
  const ledger = readStockLedger(hardware);
  for (const [mat, id] of [
    ["HSM-0048", "Main board — JLCPCB-assembled, delivered (order.md)"],
    ["HSM-0588", "Flavor reservoir reed stick — JLCPCB-assembled (order.md)"],
    ["HSM-0589", "Front-bay sump leak stick — JLCPCB-assembled (order.md)"],
  ]) {
    assert.ok(ledger.resources[id].materials.includes(mat), `${id} carries explicit ${mat}`);
  }
  assert.equal(ledger.resources["B0F8NKJD6X"].incoming, 0);
  assert.equal(ledger.resources["B0F8NKJD6X"].onHand, 1);
  assert.equal(ledger.resources["B09MVPJXFJ"].incoming, 0);
  assert.equal(ledger.resources["B09MVPJXFJ"].onHand, 7);
  assert.equal(ledger.resources["B08BCRZZS3"].incoming, 0);
  assert.equal(ledger.resources["B08BCRZZS3"].onHand, 200);
});
