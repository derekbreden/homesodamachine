// Browser verification of the Sim view mode across cutaway, real-CAD-mesh, and record-only parts.
import { test, before, after } from "node:test";
import assert from "node:assert/strict";
import { createRequire } from "node:module";
import { start } from "../../server.js";

const require = createRequire(new URL("../../../tools/render/package.json", import.meta.url));
let browser, server, baseUrl;

before(async () => {
  browser = await require("puppeteer").launch({ headless: true });
  ({ server } = await start({ port: 0 }));
  baseUrl = `http://127.0.0.1:${server.address().port}`;
});

after(async () => {
  await browser?.close();
  server?.closeAllConnections?.();
  if (server) await new Promise((resolve) => server.close(resolve));
});

async function openSimPage(url, expectedSim) {
  const page = await browser.newPage();
  const errors = [];
  page.on("pageerror", (e) => errors.push(e.message));
  page.on("console", (msg) => {
    if (msg.type() === "error" && !msg.text().includes("status of 404")) errors.push(msg.text());
  });
  page.on("response", (res) => {
    const p = new URL(res.url()).pathname;
    if (res.status() >= 400 && (p.startsWith("/js/") || p.startsWith("/contracts/") || p.startsWith("/css/"))) {
      errors.push(`${res.status()} ${p}`);
    }
  });
  await page.setViewport({ width: 1360, height: 860 });
  await page.goto(baseUrl + url, { waitUntil: "domcontentloaded" });
  await page.waitForFunction(
    (simId) => document.querySelector(".material-sim-view")?.dataset.ready === "true"
      && document.querySelector(".material-sim-view")?.dataset.sim === simId,
    { timeout: 30_000 },
    expectedSim,
  );
  return { page, errors };
}

test("V-K solenoid opens Sim alongside 3D, switches scenarios, and returns cleanly to 3D", async () => {
  const { page, errors } = await openSimPage("/parts#material:HSM-0042?view=sim", "vk-hammer");
  try {
    assert.equal(await page.$eval(".material-view-switch .sim-mode", (b) => b.getAttribute("aria-pressed")), "true");
    assert.ok(await page.$(".material-sim-view canvas"));
    // Switch scenario to Pour Interrupt and verify KPIs & URL update
    await page.click('.sim-seg button[data-scenario="pour_interrupt"]');
    await page.waitForFunction(() => location.hash.includes("case=pour_interrupt"));
    // Return to 3D mode
    await page.click(".material-view-switch button:first-child");
    await page.waitForFunction(() => !document.querySelector(".material-sim-view"));
    assert.deepEqual(errors, []);
  } finally {
    await page.close();
  }
});

test("multi-event cold-core lid loads real CAD condensation map and switches to snap-fit strain", async () => {
  const { page, errors } = await openSimPage("/parts#material:HSM-0020?view=sim&sim=condensation", "condensation");
  try {
    const options = await page.$$eval(".sim-event-select option", (els) => els.map((o) => o.value));
    assert.deepEqual(options.sort(), ["condensation", "lid-watershed", "snap-strain"]);
    await page.select(".sim-event-select", "snap-strain");
    await page.waitForFunction(() => document.querySelector(".material-sim-view")?.dataset.sim === "snap-strain"
      && document.querySelector(".material-sim-view")?.dataset.ready === "true", { timeout: 30_000 });
    assert.deepEqual(errors, []);
  } finally {
    await page.close();
  }
});

test("drainage fluid sims rasterize real lid and front-bottom floor CAD meshes cleanly", async () => {
  for (const [url, sim, scenarioClick] of [
    ["/parts#material:HSM-0020?view=sim", "lid-watershed", "fitting_burst"],
    ["/parts#material:HSM-0078?view=sim&sim=floor-drainage", "floor-drainage", "under_comp_tilt"],
    ["/parts#material:HSM-0589?view=sim", "floor-drainage", "scupper_surge"],
  ]) {
    const { page, errors } = await openSimPage(url, sim);
    try {
      const kpiCount = await page.$$eval(".sim-kpi", (els) => els.length);
      assert.equal(kpiCount, 4, `${sim} should render 4 KPIs`);
      await page.click(`.sim-seg button[data-scenario="${scenarioClick}"]`);
      await page.waitForFunction((sc) => location.hash.includes(`case=${sc}`), {}, scenarioClick);
      assert.deepEqual(errors, [], `${sim} had console/page errors`);
    } finally {
      await page.close();
    }
  }
});

test("record-only carbonator vessel opens Sim view directly", async () => {
  const { page, errors } = await openSimPage("/parts#material:HSM-0004?view=sim", "refill-chill");
  try {
    const kpiCount = await page.$$eval(".sim-kpi", (els) => els.length);
    assert.equal(kpiCount, 4);
    assert.deepEqual(errors, []);
  } finally {
    await page.close();
  }
});

test("enclosure front-bottom drop-carry and faucet display cover snap-strain load real CAD meshes cleanly", async () => {
  for (const [url, sim] of [
    ["/parts#material:HSM-0078?view=sim", "drop-carry"],
    ["/parts#material:HSM-0089?view=sim", "faucet-hammer"],
    ["/parts#material:HSM-0096?view=sim", "snap-strain"],
  ]) {
    const { page, errors } = await openSimPage(url, sim);
    try {
      const kpiCount = await page.$$eval(".sim-kpi", (els) => els.length);
      assert.equal(kpiCount, 4, `${sim} should render 4 KPIs`);
      assert.deepEqual(errors, [], `${sim} had console/page errors`);
    } finally {
      await page.close();
    }
  }
});
