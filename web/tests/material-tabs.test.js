// Tab routing preserves direct access to subsections of the combined material views.
import { test } from "node:test";
import assert from "node:assert/strict";
import { materialHash, materialTab } from "../contracts/material-tabs.js";
import { locationMaterialHash } from "../contracts/material-instances.js";

test("relationship links enter the shared tree at their named section", () => {
  assert.deepEqual(materialTab("bom"), { tab: "structure", section: "bom" });
  assert.deepEqual(materialTab("used"), { tab: "structure", section: "used" });
});

test("stock and cost links retain their subsection within the shared scroll", () => {
  assert.deepEqual(materialTab("stock"), { tab: "stock-cost", section: "stock" });
  assert.deepEqual(materialTab("cost"), { tab: "stock-cost", section: "cost" });
});

test("locations and combined views have separate routes", () => {
  for (const tab of ["structure", "stock-cost", "location", "docs"])
    assert.deepEqual(materialTab(tab), { tab, section: null });
  for (const tab of [null, "", "unknown", "toString", "__proto__"])
    assert.deepEqual(materialTab(tab), { tab: null, section: null });
});

test("fitted clearances have a Fit material view route with host and legacy aliases", () => {
  assert.equal(materialHash("HSM-0050", { view: "fit" }), "material:HSM-0050?view=fit");
  assert.equal(
    materialHash("HSM-0050", { view: "fit", fitHost: "cold-core-lid" }),
    "material:HSM-0050?view=fit&host=cold-core-lid",
  );
  assert.equal(materialHash("HSM-0050", { fitHost: "cold-core-lid" }), "material:HSM-0050");
  assert.equal(materialHash("HSM-0050", { view: "clearances" }), "material:HSM-0050?view=fit");
  assert.equal(materialHash("HSM-0050", { tab: "clearances" }), "material:HSM-0050?view=fit");
});

test("physics simulations carry Sim view routes with optional event and scenario", () => {
  assert.equal(materialHash("HSM-0042", { view: "sim" }), "material:HSM-0042?view=sim");
  assert.equal(
    materialHash("HSM-0020", { view: "sim", simId: "condensation", simCase: "post_pour" }),
    "material:HSM-0020?view=sim&sim=condensation&case=post_pour",
  );
  assert.equal(materialHash("HSM-0020", { simId: "condensation" }), "material:HSM-0020");
});

test("location routes carry canonical tab, instance, panel and optional multi-assembly params", () => {
  assert.equal(
    locationMaterialHash("HSM-0042", { assembly: "HSM-0001", instance: "vk-solenoid", multiAssembly: false }),
    "material:HSM-0042?tab=location&instance=vk-solenoid&panel=materials",
  );
  assert.equal(
    locationMaterialHash("HSM-0107", { assembly: "HSM-0002", instance: "tube-1", multiAssembly: true }),
    "material:HSM-0107?tab=location&assembly=HSM-0002&instance=tube-1&panel=materials",
  );
  assert.equal(
    materialHash("HSM-0042", { tab: "location", assembly: "HSM-0001", instance: "vk-solenoid", panel: "materials" }),
    "material:HSM-0042?tab=location&assembly=HSM-0001&instance=vk-solenoid&panel=materials",
  );
});
