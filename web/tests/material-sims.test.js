// Verify every Sim binding targets a real catalog material and resolves cleanly across multi-part events.
import { test } from "node:test";
import assert from "node:assert/strict";
import path from "node:path";
import { readMaterialCatalog } from "../lib/material-catalog.js";
import { SIMULATIONS, hasMaterialSim, simById, simsForMaterial } from "../contracts/material-sims.js";

const hardwareDir = path.resolve(import.meta.dirname, "../../hardware");

test("every simulation binding names a real material in the catalog", () => {
  const catalog = readMaterialCatalog(hardwareDir);
  const ids = new Set(catalog.materials.map((m) => m.id));
  assert.ok(SIMULATIONS.length >= 6);
  for (const sim of SIMULATIONS) {
    assert.equal(simById(sim.id), sim);
    assert.ok(sim.parts.length >= 2, `${sim.id} should bind its participating parts`);
    for (const part of sim.parts) {
      assert.ok(ids.has(part.id), `${sim.id} references unknown material ${part.id}`);
      assert.ok(hasMaterialSim(part.id));
    }
  }
});

test("multi-event parts expose every attached simulation with part-specific defaults", () => {
  const backTop = simsForMaterial("HSM-0081");
  assert.deepEqual(backTop.map((e) => e.sim.id).sort(), ["condensation", "drop-carry", "lid-watershed", "vk-hammer"]);
  const lid = simsForMaterial("HSM-0020");
  assert.deepEqual(lid.map((e) => e.sim.id).sort(), ["condensation", "lid-watershed", "snap-strain"]);
  const frontBottom = simsForMaterial("HSM-0078");
  assert.deepEqual(frontBottom.map((e) => e.sim.id).sort(), ["drop-carry", "floor-drainage"]);
  const stick = simsForMaterial("HSM-0589");
  assert.deepEqual(stick.map((e) => e.sim.id), ["floor-drainage"]);
  assert.equal(stick[0].binding.camera, "sump");
  const vk = simsForMaterial("HSM-0042");
  assert.equal(vk.length, 1);
  assert.equal(vk[0].binding.camera, "valve");
});
