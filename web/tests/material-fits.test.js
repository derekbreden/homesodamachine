// Verifies WAGO pocket fit specs read from the owning CAD sources, assembly poses, and default guidance.
import { test } from "node:test";
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { readMaterialFits } from "../lib/material-fits.js";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const HARDWARE_DIR = path.resolve(__dirname, "../../hardware");
const SCALARS_PATH = path.resolve(__dirname, "../../tools/hsm/shared-data/catalog/scalars.json");
const FITTED_LEDGER_PATH = path.join(HARDWARE_DIR, "ledger/fitted-clearances.json");

test("WAGO 3-way fit data matches the owning CAD sources, assembly poses, and default guidance", () => {
  const fits = readMaterialFits(HARDWARE_DIR);
  const wago = fits["HSM-0050"];
  assert.ok(wago, "HSM-0050 fit record exists");
  assert.equal(wago.model, "reference/wago-221/wago-221-413.step");
  assert.deepEqual(wago.part.size, { short: 8.4, long: 18.8, depth: 18.6, inserted: 9.3 });

  const scalars = JSON.parse(fs.readFileSync(SCALARS_PATH, "utf8")).fits;
  assert.equal(wago.guidance.slip, scalars.slip);
  assert.equal(wago.guidance.supportedSurface, scalars.supported_surface);

  const backTop = wago.hosts.find((h) => h.id === "back-top");
  const lid = wago.hosts.find((h) => h.id === "cold-core-lid");
  assert.ok(backTop && lid);
  assert.equal(backTop.count, 6);
  assert.equal(lid.count, 4);

  // Picked openings match the accepted ledger CAD sizes.
  const accepted = JSON.parse(fs.readFileSync(FITTED_LEDGER_PATH, "utf8")).wago_trials.accepted;
  assert.deepEqual(
    [backTop.picked.opening.short, backTop.picked.opening.long, backTop.picked.opening.depth],
    accepted["413"].cad_mm,
  );
  assert.deepEqual(
    [lid.picked.opening.short, lid.picked.opening.long, lid.picked.opening.depth],
    accepted["413"].cad_mm,
  );

  // Back top has a horizontal supported roof (+0.40); upright lid well prints open at the top (+0.15 all walls).
  assert.equal(backTop.hasSupportedRoof, true);
  assert.equal(lid.hasSupportedRoof, false);
  assert.deepEqual(backTop.default.opening, { short: 8.7, long: 19.35, depth: 9.45 });
  assert.deepEqual(lid.default.opening, { short: 8.7, long: 19.1, depth: 9.45 });

  // Enclosure-assembly orientations: Back top pulls out along +X (levers -Y); lid pulls straight up +Z (levers -Y).
  assert.deepEqual(backTop.assemblyRotation, [[0, 1, 0], [0, 0, -1], [-1, 0, 0]]);
  assert.deepEqual(lid.assemblyRotation, [[1, 0, 0], [0, 0, -1], [0, 1, 0]]);

  // Per-surface values.
  const byId = (host) => Object.fromEntries(host.surfaces.map((s) => [s.id, s]));
  const bt = byId(backTop);
  assert.equal(bt["base-cheek"].picked, -0.1);
  assert.equal(bt["lever-cheek"].picked, -0.1);
  assert.equal(bt.floor.picked, -0.175);
  assert.equal(bt.roof.picked, 0.075);
  assert.equal(bt["blind-stop"].picked, 0.15);
  assert.equal(bt.roof.default, 0.4);

  const cl = byId(lid);
  assert.equal(cl.floor.picked, -0.05);
  assert.equal(cl.roof.picked, -0.05);
  assert.equal(cl.roof.default, 0.15);

  assert.deepEqual(backTop.picked.sliced, { short: 8.2, long: 18.66 });
  assert.deepEqual(lid.picked.sliced, { short: 8.2, long: 18.7 });
});

test("WAGO 5-way and 10-way front-top fit data matches their owning CAD sources", () => {
  const fits = readMaterialFits(HARDWARE_DIR);
  const w415 = fits["HSM-0053"];
  const w420 = fits["HSM-0052"];
  assert.ok(w415 && w420);
  assert.deepEqual(w415.hosts[0].picked.opening, { short: 8.1, long: 30.2, depth: 8.7 });
  assert.deepEqual(w415.hosts[0].default.opening, { short: 8.7, long: 30.55, depth: 8.7 });
  assert.deepEqual(w420.hosts[0].picked.opening, { short: 15.7, long: 30.1, depth: 8.7 });
  assert.deepEqual(w420.hosts[0].default.opening, { short: 16.1, long: 30.35, depth: 8.7 });
  assert.equal(w420.part.stacked, true);
});

test("readMaterialFits returns an empty map when a fixture lacks CAD sources", () => {
  assert.deepEqual(readMaterialFits("/nonexistent-fixture-dir"), {});
});
