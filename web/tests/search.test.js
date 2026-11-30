// Full-catalog golden query, resilience, cache and HTTP API tests for unified site search.
import { test, before, after } from "node:test";
import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import zlib from "node:zlib";
import { fileURLToPath } from "node:url";

import { SEARCH_INDEX_VERSION, searchSite } from "../contracts/search.js";
import { hasDrawnLocation, modelForMaterial, ownStepModel } from "../contracts/materials.js";
import { stepLocation } from "../contracts/step-locations.js";
import { readMaterialCatalog } from "../lib/material-catalog.js";
import { materialInstances } from "../lib/material-instances.js";
import { readPartsCatalog } from "../lib/parts-catalog.js";
import { buildSearchIndex, createSearchIndexCache } from "../lib/search-index.js";
import { start } from "../server.js";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const REPO_ROOT = path.resolve(__dirname, "..", "..");
const HARDWARE_DIR = path.join(REPO_ROOT, "hardware");

let index;
let buildMs;
let server;
let baseUrl;

before(async () => {
  const t0 = performance.now();
  index = await buildSearchIndex({ hardwareDir: HARDWARE_DIR, repoRoot: REPO_ROOT });
  buildMs = performance.now() - t0;

  const started = await start({ port: 0 });
  server = started.server;
  baseUrl = `http://127.0.0.1:${server.address().port}`;
});

after(async () => {
  if (!server) return;
  server.closeAllConnections?.();
  await new Promise((resolve) => server.close(resolve));
});

test("buildSearchIndex covers every site entity type within size and time budgets", () => {
  assert.equal(index.version, SEARCH_INDEX_VERSION);
  assert.match(index.etag, /^"[a-f0-9]{16}"$/);
  assert.ok(Date.parse(index.builtAt) > 0);
  assert.ok(buildMs < 15_000, `index build took ${buildMs.toFixed(0)} ms`);

  const counts = {};
  const uids = new Set();
  for (const item of index.items) {
    assert.ok(item.uid && !uids.has(item.uid), `duplicate or missing uid: ${item.uid}`);
    uids.add(item.uid);
    assert.ok(item.type && item.category && item.badge && item.title && item.href);
    counts[item.type] = (counts[item.type] || 0) + 1;
  }

  assert.ok(counts.material >= 300, `expected >=300 materials, got ${counts.material}`);
  assert.ok(counts.stock >= 20, `expected >=20 stock lines, got ${counts.stock}`);
  assert.ok(counts.location >= 100, `expected >=100 locations, got ${counts.location}`);
  assert.ok(counts.feature >= 50, `expected >=50 features, got ${counts.feature}`);
  assert.ok(counts.plate >= 20, `expected >=20 plates, got ${counts.plate}`);
  assert.ok(counts.guide >= 10, `expected >=10 guides, got ${counts.guide}`);
  assert.ok(counts.drawing >= 8, `expected >=8 drawings, got ${counts.drawing}`);
  assert.ok(counts.sim >= 6, `expected >=6 sims, got ${counts.sim}`);
  assert.equal(counts.wiring, 2);
  assert.equal(counts.pcb, 3);
  assert.ok(counts.fit >= 25, `expected >=25 fit records, got ${counts.fit}`);
  assert.ok(counts.bench >= 4, `expected >=4 bench cases, got ${counts.bench}`);
  assert.ok(counts.update >= 10, `expected >=10 updates, got ${counts.update}`);
  assert.ok(counts.change >= 100, `expected >=100 changes, got ${counts.change}`);
  assert.equal(counts.page, 14);

  const jsonBytes = Buffer.byteLength(JSON.stringify({ version: index.version, builtAt: index.builtAt, items: index.items }));
  const gzipBytes = zlib.gzipSync(JSON.stringify({ version: index.version, builtAt: index.builtAt, items: index.items })).length;
  assert.ok(jsonBytes < 2_000_000, `index JSON unexpectedly large: ${jsonBytes} bytes`);
  assert.ok(gzipBytes < 250_000, `index gzip unexpectedly large: ${gzipBytes} bytes`);
});

test("vk, v-k and V-K valve rank V-K location #1, HSM-0042 top 3, feature and sim present, zero bogus features", () => {
  const bogus = new Set(["vent-chase", "wago-h-well", "west-final-join-bank"]);
  for (const query of ["vk", "v-k", "V-K valve"]) {
    const res = searchSite(index, query, { limit: 100 });
    assert.equal(res.match, "exact", query);
    assert.equal(res.hits[0].item.type, "location", query);
    assert.equal(res.hits[0].item.title, "V-K valve", query);
    assert.equal(
      res.hits[0].item.href,
      "/parts#material:HSM-0042?tab=location&instance=vk-solenoid&panel=materials",
      query,
    );
    assert.equal(res.hits[0].item.materialId, "HSM-0042", query);
    assert.equal(res.hits[0].item.assemblyId, "HSM-0001", query);
    assert.equal(res.hits[0].item.instance, "vk-solenoid", query);
    assert.equal(res.hits[0].item.multiAssembly, false, query);
    assert.ok(
      res.hits.slice(0, 3).some((h) => h.item.uid === "material:HSM-0042"),
      `${query}: expected HSM-0042 in top 3, got ${res.hits.slice(0, 3).map((h) => h.item.uid)}`,
    );
    const mat42 = res.hits.find((h) => h.item.uid === "material:HSM-0042")?.item;
    const vkSub = mat42?.locations?.find((loc) => loc.instance === "vk-solenoid");
    assert.ok(vkSub, `${query}: expected vk-solenoid sub-location on HSM-0042`);
    assert.equal(vkSub.href, "/parts#material:HSM-0042?tab=location&instance=vk-solenoid&panel=materials", query);
    assert.equal(vkSub.materialId, "HSM-0042", query);
    assert.equal(vkSub.assemblyId, "HSM-0001", query);
    assert.equal(vkSub.multiAssembly, false, query);
    assert.ok(
      res.hits.some((h) => h.item.type === "feature" && h.item.title === "Rear valve mounting seats"),
      `${query}: expected Rear valve mounting seats feature`,
    );
    assert.ok(
      res.hits.some((h) => h.item.type === "sim" && h.item.title === "Refill water hammer (V-K)"),
      `${query}: expected Refill water hammer (V-K) sim`,
    );
    for (const hit of res.hits) {
      if (hit.item.type !== "feature") continue;
      const featId = String(hit.item.featureKey || "").split("::").at(-1);
      assert.ok(!bogus.has(featId), `${query}: unexpected bogus feature ${hit.item.featureKey}`);
    }
  }
});

test("v-b and vb rank V-B valve #1 with zero thermal fuse hits", () => {
  for (const query of ["v-b", "vb"]) {
    const res = searchSite(index, query, { limit: 100 });
    assert.equal(res.match, "exact", query);
    assert.equal(res.hits[0].item.type, "location", query);
    assert.equal(res.hits[0].item.title, "V-B valve", query);
    assert.equal(
      res.hits.filter((h) => /thermal\s+fuse|250\s*V/i.test(h.item.title)).length,
      0,
      `${query}: thermal fuse must not match`,
    );
  }
});

test("wago-h and mains live find Mains live Wago and wago-h well with zero wago-g hits", () => {
  for (const query of ["wago-h", "mains live"]) {
    const res = searchSite(index, query, { limit: 100 });
    assert.equal(res.match, "exact", query);
    assert.ok(res.hits.some((h) => h.item.type === "location" && h.item.title === "Mains live Wago"), query);
    assert.ok(res.hits.some((h) => h.item.type === "feature" && h.item.title === "wago-h connector well"), query);
    assert.equal(
      res.hits.filter((h) => /wago-g|Mains earth Wago/i.test(`${h.item.uid} ${h.item.title}`)).length,
      0,
      `${query}: wago-g must not match`,
    );
  }
});

test("221413 and 221-413 rank WAGO 221-413 (HSM-0050) #1", () => {
  for (const query of ["221413", "221-413"]) {
    const res = searchSite(index, query, { limit: 10 });
    assert.equal(res.match, "exact", query);
    assert.equal(res.hits[0].item.uid, "material:HSM-0050", query);
  }
});

test("HSM material IDs, prefixes and bare numeric IDs rank exact parts cleanly", () => {
  const m42 = searchSite(index, "HSM-0042");
  assert.equal(m42.hits[0].item.uid, "material:HSM-0042");
  assert.equal(m42.hits[0].item.href, "/parts#material:HSM-0042?panel=materials");

  const m09 = searchSite(index, "HSM-0009");
  assert.equal(m09.hits[0].item.uid, "material:HSM-0009");
  assert.equal(m09.hits[0].item.href, "/parts#material:HSM-0009?panel=materials");

  const p004 = searchSite(index, "HSM-004", { limit: 30 });
  const ids = p004.hits.map((h) => h.item.materialId);
  assert.equal(ids[0], "HSM-0004");
  assert.ok(ids.includes("HSM-0042"));
  assert.ok(ids.filter((id) => /^HSM-004\d$/.test(id)).length >= 5);

  const bare42 = searchSite(index, "42", { limit: 10 });
  assert.ok(bare42.hits.slice(0, 3).some((h) => h.item.uid === "material:HSM-0042"));
});

test("battery and rtc battery rank HSM-0354 #1", () => {
  for (const query of ["battery", "rtc battery"]) {
    const res = searchSite(index, query, { limit: 10 });
    assert.equal(res.match, "exact", query);
    assert.equal(res.hits[0].item.uid, "material:HSM-0354", query);
  }
});

test("end cap and endcap rank HSM-0009 and Carbonator end cap drawing at top", () => {
  for (const query of ["end cap", "endcap"]) {
    const res = searchSite(index, query, { limit: 10 });
    assert.equal(res.match, "exact", query);
    assert.equal(res.hits[0].item.uid, "material:HSM-0009", query);
    assert.ok(
      res.hits.slice(0, 5).some((h) => h.item.type === "drawing" && /end cap/i.test(h.item.title)),
      `${query}: expected Carbonator end cap drawing in top 5`,
    );
  }
});

test("petgf and pet-gf match exact PET-GF parts and plates without falling back to suggestions", () => {
  for (const query of ["petgf", "pet-gf"]) {
    const res = searchSite(index, query, { limit: 100 });
    assert.equal(res.match, "exact", query);
    assert.ok(res.counts.parts >= 10, `${query}: expected PET-GF parts`);
    assert.ok(res.counts.plates >= 5, `${query}: expected PET-GF plates`);
  }
});

test("asse ranks ASSE 1022 parts, locations and features above generic assembly records", () => {
  const res = searchSite(index, "asse", { limit: 10 });
  assert.equal(res.match, "exact");
  for (const hit of res.hits.slice(0, 5)) {
    assert.match(hit.item.title, /\basse/i, `expected ASSE item in top 5, got ${hit.item.title}`);
  }
  assert.ok(res.hits.slice(0, 10).some((h) => h.item.type === "feature" && /asse/i.test(h.item.title)));
});

test("o-ring finds HSM-0090 with zero wiring features", () => {
  const res = searchSite(index, "o-ring", { limit: 50 });
  assert.equal(res.match, "exact");
  assert.ok(res.hits.some((h) => h.item.uid === "material:HSM-0090"));
  assert.equal(res.hits.filter((h) => h.item.type === "feature").length, 0);
});

test("CO₂ and co2 produce identical results with zero unrelated co* features", () => {
  const sub = searchSite(index, "CO₂", { limit: 100 });
  const ascii = searchSite(index, "co2", { limit: 100 });
  assert.equal(sub.match, "exact");
  assert.deepEqual(
    sub.hits.map((h) => h.item.uid),
    ascii.hits.map((h) => h.item.uid),
  );
  assert.equal(sub.hits.filter((h) => h.item.type === "feature").length, 0);
});

test("physics simulation queries rank the exact simulation #1", () => {
  const expected = [
    ["water hammer", "sim:vk-hammer"],
    ["condensation", "sim:condensation"],
    ["snap-fit", "sim:snap-strain"],
  ];
  for (const [query, uid] of expected) {
    const res = searchSite(index, query, { limit: 10 });
    assert.equal(res.match, "exact", query);
    assert.equal(res.hits[0].item.uid, uid, query);
  }
});

test("guide queries rank the exact PDF guides #1 and drawing finds engineering drawings", () => {
  const guides = [
    ["install guide", "guide:install-guide/install-guide.pdf"],
    ["refrigeration", "guide:refrigeration-guide/refrigeration-guide.pdf"],
    ["printing the machine", "guide:printing-the-machine/printing-the-machine.pdf"],
  ];
  for (const [query, uid] of guides) {
    const res = searchSite(index, query, { limit: 10 });
    assert.equal(res.match, "exact", query);
    assert.equal(res.hits[0].item.uid, uid, query);
  }

  const drawings = searchSite(index, "drawing", { limit: 20 });
  assert.equal(drawings.match, "exact");
  assert.ok(drawings.hits.slice(0, 9).every((h) => h.item.type === "drawing"));
});

test("watershed, cofferdam and scupper find cold-core lid plate and watershed change", () => {
  for (const query of ["watershed", "cofferdam", "scupper"]) {
    const res = searchSite(index, query, { limit: 20 });
    assert.equal(res.match, "exact", query);
    assert.ok(res.hits.some((h) => h.item.uid === "plate:foam-cap-lid-top"), `${query}: missing cold-core lid plate`);
    assert.ok(
      res.hits.some((h) => h.item.type === "change" && /watershed/i.test(h.item.title)),
      `${query}: missing watershed change`,
    );
  }
});

test("supplier queries find matching parts without polluting bare water", () => {
  const scs = searchSite(index, "sendcutsend", { limit: 10 });
  assert.ok(scs.hits.some((h) => h.item.uid === "material:HSM-0009"));
  assert.ok(scs.hits.some((h) => h.item.uid === "material:HSM-0269"));

  const metals = searchSite(index, "onlinemetals", { limit: 10 });
  assert.equal(metals.hits[0].item.uid, "material:HSM-0008");

  const jlc = searchSite(index, "jlcpcb", { limit: 10 });
  assert.ok(jlc.hits.some((h) => h.item.uid === "material:HSM-0048"));

  const fws = searchSite(index, "fws", { limit: 100 });
  assert.ok(fws.counts.parts >= 20, `expected >=20 FWS parts, got ${fws.counts.parts}`);
  const fwsFull = searchSite(index, "fresh water systems", { limit: 100 });
  assert.ok(fwsFull.counts.parts >= 20, "fresh water systems synonym should match FWS parts");

  // Bare "water" must not match non-water neoFit parts solely through the FWS supplier tag.
  const water = searchSite(index, "water", { limit: 200 });
  assert.ok(!water.hits.some((h) => h.item.uid === "material:HSM-0061"), "4 mm drain bulkhead must not match bare water");
});

test("named installed locations rank #1 for flavor a pump, drain bulkhead and relay 2", () => {
  const cases = [
    ["flavor a pump", "Flavor A pump"],
    ["drain bulkhead", "Drain bulkhead"],
    ["relay 2", "Relay 2"],
  ];
  for (const [query, title] of cases) {
    const res = searchSite(index, query, { limit: 10 });
    assert.equal(res.match, "exact", query);
    assert.equal(res.hits[0].item.type, "location", query);
    assert.equal(res.hits[0].item.title, title, query);
    assert.match(res.hits[0].item.href, /^\/parts#material:HSM-\d+\?tab=location&(?:assembly=HSM-\d+&)?instance=[^&]+&panel=materials$/, query);
  }
  const relay2 = searchSite(index, "relay 2", { limit: 5 }).hits[0].item;
  assert.equal(relay2.href, "/parts#material:HSM-0047?tab=location&instance=relay-2&panel=materials");

  const multiLoc = index.items.find((item) => item.type === "location" && item.multiAssembly);
  if (multiLoc) {
    assert.ok(multiLoc.href.includes(`assembly=${encodeURIComponent(multiLoc.assemblyId)}`), multiLoc.href);
  }
});

test("wiring harness and PCB ref/net queries rank the exact harness or board #1", () => {
  assert.equal(searchSite(index, "J2").hits[0].item.uid, "wiring:j2");
  assert.equal(searchSite(index, "OUT3").hits[0].item.uid, "wiring:j2");
  assert.equal(searchSite(index, "AM1").hits[0].item.uid, "wiring:j13");
  assert.equal(searchSite(index, "BT1").hits[0].item.uid, "pcb:HSM-0048");
  assert.equal(searchSite(index, "V12RAW").hits[0].item.uid, "pcb:HSM-0048");
});

test("interactive tool and page queries surface dedicated pages", () => {
  assert.ok(searchSite(index, "foam", { limit: 10 }).hits.some((h) => h.item.uid === "page:/foam"));
  assert.ok(searchSite(index, "weld", { limit: 10 }).hits.some((h) => h.item.uid === "page:/spin"));
  assert.ok(searchSite(index, "positioner", { limit: 10 }).hits.some((h) => h.item.uid === "page:/positioner"));
  assert.ok(searchSite(index, "positioner", { limit: 10 }).hits.some((h) => h.item.uid === "page:/weld-position"));
  assert.equal(searchSite(index, "build from stock", { limit: 10 }).hits[0].item.uid, "page:/build");
});

test("misspelled queries return labeled suggestions with accurate corrections", () => {
  const pisko = searchSite(index, "pisko", { limit: 10 });
  assert.equal(pisko.match, "suggestion");
  assert.deepEqual(pisko.hits[0].corrections, [{ from: "pisko", to: "pisco" }]);

  const solonoid = searchSite(index, "solonoid", { limit: 10 });
  assert.equal(solonoid.match, "suggestion");
  assert.deepEqual(solonoid.hits[0].corrections, [{ from: "solonoid", to: "solenoid" }]);
  assert.equal(solonoid.hits[0].item.uid, "material:HSM-0042");

  const watter = searchSite(index, "watter regulater", { limit: 10 });
  assert.equal(watter.match, "suggestion");
  assert.deepEqual(watter.hits[0].corrections, [
    { from: "watter", to: "water" },
    { from: "regulater", to: "regulator" },
  ]);
});

test("buildSearchIndex degrades cleanly on an empty checkout and cache supports invalidate()", async () => {
  const tmpDir = fs.mkdtempSync(path.join(os.tmpdir(), "hsm-search-empty-"));
  const emptyHw = path.join(tmpDir, "hardware");
  fs.mkdirSync(emptyHw, { recursive: true });
  try {
    const emptyIndex = await buildSearchIndex({ hardwareDir: emptyHw, repoRoot: tmpDir });
    assert.equal(emptyIndex.version, SEARCH_INDEX_VERSION);
    assert.ok(emptyIndex.items.some((item) => item.type === "page"));
    assert.ok(emptyIndex.items.some((item) => item.type === "sim"));

    const cache = createSearchIndexCache({ hardwareDir: emptyHw, repoRoot: tmpDir, ttlMs: 60_000 });
    const first = await cache();
    const second = await cache.get();
    assert.equal(first, second, "cached getter returns the same instance within TTL");
    cache.invalidate();
    const third = await cache();
    assert.notEqual(third, first, "invalidate forces a fresh build");
    assert.equal(third.etag, first.etag, "identical sources yield identical ETag");
  } finally {
    fs.rmSync(tmpDir, { recursive: true, force: true });
  }
});

test("HTTP /api/search-index serves ETag with 304 and /api/search filters & strips fields", async () => {
  const res1 = await fetch(`${baseUrl}/api/search-index`);
  assert.equal(res1.status, 200);
  assert.equal(res1.headers.get("cache-control"), "no-cache");
  const etag = res1.headers.get("etag");
  assert.match(etag || "", /^"[a-f0-9]{16}"$/);
  const body = await res1.json();
  assert.equal(body.version, SEARCH_INDEX_VERSION);
  assert.ok(body.items.length > 500);

  const res304 = await fetch(`${baseUrl}/api/search-index`, {
    headers: { "If-None-Match": etag },
  });
  assert.equal(res304.status, 304);

  const vkRes = await fetch(`${baseUrl}/api/search?q=vk`);
  assert.equal(vkRes.status, 200);
  const vk = await vkRes.json();
  assert.equal(vk.match, "exact");
  assert.equal(vk.hits[0].item.title, "V-K valve");
  assert.equal(vk.hits[0].item.fields, undefined, "/api/search must strip raw fields");
  assert.ok(vk.counts.locations >= 1);
  assert.ok(vk.counts.parts >= 1);
  assert.ok(vk.counts.features >= 1);

  const featOnly = await fetch(`${baseUrl}/api/search?q=vk&category=features`).then((r) => r.json());
  assert.ok(featOnly.hits.length >= 1);
  assert.ok(featOnly.hits.every((h) => h.item.type === "feature"));
  assert.equal(featOnly.counts.all, vk.counts.all, "counts remain unfiltered across categories");

  const typed = await fetch(`${baseUrl}/api/search?q=vk&type=material,sim`).then((r) => r.json());
  assert.ok(typed.hits.length >= 2);
  assert.ok(typed.hits.every((h) => h.item.type === "material" || h.item.type === "sim"));

  const empty = await fetch(`${baseUrl}/api/search?q=`).then((r) => r.json());
  assert.equal(empty.match, "none");
  assert.equal(empty.total, 0);
  assert.deepEqual(empty.hits, []);
});

test("every drawn catalog material resolves a published 3D model, accurate Location availability, and direct All-locations grid links", () => {
  const catalog = readMaterialCatalog(HARDWARE_DIR);
  const options = { finish: "black" };

  for (const material of catalog.materials) {
    const model = modelForMaterial(catalog, material.id);
    const { groups } = materialInstances(HARDWARE_DIR, catalog, material.id, options);
    const locCount = groups.reduce((sum, group) => sum + group.instances.length, 0);
    if (locCount > 0) {
      assert.ok(model, `${material.id} (${material.description}) has ${locCount} installed locations but no 3D model`);
    }
    assert.equal(
      hasDrawnLocation(catalog, material.id, options),
      locCount > 0,
      `${material.id} Location tab availability disagrees with materialInstances (${locCount})`,
    );
    if (model) {
      const meshPath = path.join(HARDWARE_DIR, stepLocation(model.file).file + ".mesh");
      assert.ok(fs.existsSync(meshPath), `${material.id} points at unpublished/missing mesh ${model.file}`);
    }
  }

  // Context-only drawn parts (both newly derived and explicit context) resolve context models.
  for (const id of ["HSM-0383", "HSM-0453", "HSM-0357", "HSM-0325", "HSM-0583", "HSM-0010"]) {
    assert.equal(ownStepModel(catalog, id), null, `${id} has no standalone STEP`);
    const model = modelForMaterial(catalog, id);
    assert.equal(model?.context, true, `${id} should resolve a context model`);
  }

  // Non-root modeled assemblies surface locations for subassembly-only parts.
  assert.deepEqual(materialInstances(HARDWARE_DIR, catalog, "HSM-0034", options).groups.map((g) => g.assembly), ["HSM-0032"]);
  assert.deepEqual(materialInstances(HARDWARE_DIR, catalog, "HSM-0111", options).groups.map((g) => g.assembly), ["HSM-0007"]);

  // Undrawn parts stay model-less and do not advertise a Location tab.
  for (const id of ["HSM-0354", "HSM-0368", "HSM-0369", "HSM-0371", "HSM-0373", "HSM-0157"]) {
    assert.equal(hasDrawnLocation(catalog, id, options), false, `${id} has no drawn assembly location`);
  }
  assert.equal(hasDrawnLocation(catalog, "HSM-0001", options), false, "Soda machine root has no parent location");

  // /parts grid cards route every off-the-shelf part with drawn locations directly to the Location tab,
  // while made-to-order parts with standalone STEPs keep part view.
  const parts = readPartsCatalog(HARDWARE_DIR);
  const byId = new Map([
    ...parts.machine.madeToOrder,
    ...parts.machine.offTheShelf,
    ...parts.tools.madeToOrder,
    ...parts.tools.offTheShelf,
  ].map((card) => [card.id, card]));

  for (const scope of ["machine", "tools"]) {
    for (const card of parts[scope].offTheShelf) {
      const drawn = hasDrawnLocation(catalog, card.id, options);
      if (drawn) {
        assert.equal(
          card.href,
          `/parts#material:${card.id}?tab=location&panel=materials`,
          `${card.id} (${scope} off-the-shelf) has drawn locations and should open to the Location tab`,
        );
      } else {
        assert.ok(
          !card.href.includes("tab=location"),
          `${card.id} (${scope} off-the-shelf) has no drawn locations and should not open to the Location tab`,
        );
      }
    }
  }
  for (const id of ["HSM-0042", "HSM-0331", "HSM-0383", "HSM-0453", "HSM-0010", "HSM-0583", "HSM-0132", "HSM-0465"]) {
    assert.equal(
      byId.get(id)?.href,
      `/parts#material:${id}?tab=location&panel=materials`,
      `${id} off-the-shelf card on /parts should open the Location tab`,
    );
  }
  assert.equal(byId.get("HSM-0009")?.href, "/parts#material:HSM-0009?panel=materials");
  assert.ok(byId.get("HSM-0583")?.image, "HSM-0583 should have a rendered thumbnail on /parts");
});
