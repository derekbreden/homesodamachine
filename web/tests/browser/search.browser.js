// End-to-end browser checks cover site-wide search, 3D viewer Find, mobile layout and page-local filters.
import { test, before, after } from "node:test";
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { start } from "../../server.js";
import { launchBrowser, closeBrowser, closeServer } from "../../../tools/render/browser.js";

const reviewDir = fileURLToPath(new URL("../../.cache/search-review", import.meta.url));
const locationReviewDir = fileURLToPath(new URL("../../.cache/location-review", import.meta.url));
const machineFile = "manifold-layout/enclosure-assembly.step";
const solenoidFile = "reference/beduan-solenoid/beduan-solenoid.step";

let browser;
let server;
let baseUrl;

before(async () => {
  fs.mkdirSync(reviewDir, { recursive: true });
  fs.mkdirSync(locationReviewDir, { recursive: true });
  browser = await launchBrowser({ headless: true, protocolTimeout: 120_000 });
  ({ server } = await start({ port: 0 }));
  baseUrl = `http://127.0.0.1:${server.address().port}`;
});

after(async () => {
  await closeBrowser(browser);
  await closeServer(server);
});

async function newTrackedPage(viewport = { width: 1440, height: 900 }) {
  const page = await browser.newPage();
  const errors = [];
  page.setDefaultNavigationTimeout(120_000);
  page.on("pageerror", (error) => errors.push(error.message));
  await page.setViewport(viewport);
  return { page, errors };
}

async function settle(page, ms = 650) {
  await page.evaluate((delay) => new Promise((resolve) => setTimeout(resolve, delay)), ms);
}

async function waitImagesSettled(page, selector) {
  await page.evaluate(async (sel) => {
    const imgs = [...document.querySelectorAll(sel)];
    await Promise.all(imgs.map((img) => {
      if (img.complete) return null;
      return new Promise((resolve) => {
        img.addEventListener("load", resolve, { once: true });
        img.addEventListener("error", resolve, { once: true });
        setTimeout(resolve, 2000);
      });
    }));
  }, selector);
}

async function clearInput(page, selector) {
  await page.$eval(selector, (input) => {
    input.focus();
    if (!input.value) return;
    input.value = "";
    input.dispatchEvent(new Event("input", { bubbles: true }));
  });
}

async function querySiteSearch(page, query, { expectEmpty = false } = {}) {
  await clearInput(page, "#site-search-input");
  await page.waitForFunction(() => document.getElementById("site-search-results")?.hidden === true, { timeout: 10_000 });
  await page.type("#site-search-input", query);
  if (expectEmpty) {
    await page.waitForSelector("#site-search-results:not([hidden]) .nav-search-empty", { visible: true, timeout: 15_000 });
  } else {
    await page.waitForSelector("#site-search-results:not([hidden]) [data-search-result]", { visible: true, timeout: 15_000 });
  }
}

async function readSiteHits(page) {
  return page.$$eval("#site-search-results [data-search-result]", (links) => links.map((link) => ({
    id: link.id,
    title: link.querySelector(".nav-search-title")?.textContent?.trim() || "",
    badge: link.querySelector(".nav-search-badge")?.textContent?.trim() || "",
    meta: link.querySelector(".nav-search-meta")?.textContent?.trim() || "",
    clue: link.querySelector(".nav-search-clue")?.textContent?.trim() || "",
    href: link.getAttribute("href") || "",
    active: link.classList.contains("is-active"),
  })));
}

async function readViewerFindHits(page) {
  return page.$$eval(".material-panel .material-search-results a[data-primary-result]", (links) => links.map((link) => ({
    id: link.id,
    title: link.querySelector(".material-search-head strong")?.textContent?.trim() || "",
    badge: link.querySelector(".material-search-badge")?.textContent?.trim() || "",
    meta: link.querySelector(".material-search-meta")?.textContent?.trim() || "",
    clue: link.querySelector(".material-search-clue")?.textContent?.trim() || "",
    href: link.getAttribute("href") || "",
    active: link.classList.contains("is-active"),
  })));
}

async function waitMountedFile(page, predicateOrFile, timeout = 45_000) {
  if (typeof predicateOrFile === "string") {
    await page.waitForFunction(
      (wanted) => window.__hsm?.mountedStepFile === wanted && window.__hsm.currentGroup && !window.__hsm.currentGroup.userData.sceneLoading,
      { timeout },
      predicateOrFile,
    );
  } else {
    await page.waitForFunction(predicateOrFile, { timeout });
  }
}

test("global search on desktop (/parts) handles /, vk, category chips, v-k and opens V-K valve in 3D", async () => {
  const { page, errors } = await newTrackedPage({ width: 1440, height: 900 });
  try {
    await page.goto(`${baseUrl}/parts`, { waitUntil: "domcontentloaded" });
    await page.waitForSelector("#site-search-input", { visible: true });

    await page.evaluate(() => document.activeElement?.blur?.());
    await page.keyboard.press("/");
    assert.equal(await page.evaluate(() => document.activeElement?.id), "site-search-input");

    await page.keyboard.type("vk");
    await page.waitForSelector("#site-search-results:not([hidden]) [data-search-result]", { visible: true, timeout: 15_000 });

    const vkHits = await readSiteHits(page);
    assert.ok(vkHits.length >= 4, `expected multiple vk hits, got ${vkHits.length}`);
    assert.equal(vkHits[0].title, "V-K valve");
    assert.equal(
      vkHits[0].href,
      "/parts#material:HSM-0042?tab=location&instance=vk-solenoid&panel=materials",
      `unexpected #1 href: ${vkHits[0].href}`,
    );
    assert.ok(
      vkHits.some((h) => h.title === "Beduan 12 V solenoid valve" && h.href.includes("HSM-0042")),
      `missing HSM-0042 in vk hits: ${JSON.stringify(vkHits)}`,
    );
    assert.ok(
      vkHits.some((h) => h.title === "Refill water hammer (V-K)" && h.href.includes("view=sim")),
      `missing Refill water hammer (V-K) in vk hits: ${JSON.stringify(vkHits)}`,
    );
    assert.ok(
      vkHits.some((h) => h.title === "Rear valve mounting seats" && decodeURIComponent(h.href).includes("find=feature:")),
      `missing Rear valve mounting seats in vk hits: ${JSON.stringify(vkHits)}`,
    );

    const chips = await page.$$eval("#site-search-results .nav-search-chip", (nodes) => nodes.map((n) => ({
      category: n.dataset.category,
      label: n.firstElementChild?.textContent?.trim() || n.textContent.trim(),
      pressed: n.getAttribute("aria-pressed"),
    })));
    const chipLabels = chips.map((c) => c.label);
    for (const expected of ["All", "Locations", "Parts", "Features", "Sims & Fits"]) {
      assert.ok(chipLabels.includes(expected), `missing chip ${expected} in ${JSON.stringify(chipLabels)}`);
    }

    await page.click('#site-search-results .nav-search-chip[data-category="features"]');
    await page.waitForFunction(() => document.querySelector('#site-search-results .nav-search-chip[data-category="features"]')?.getAttribute("aria-pressed") === "true");
    const featureHits = await readSiteHits(page);
    assert.ok(featureHits.length >= 1);
    assert.ok(featureHits.every((h) => h.badge === "Feature" && decodeURIComponent(h.href).includes("find=feature:")));
    assert.ok(featureHits.some((h) => h.title === "Rear valve mounting seats"));

    await page.click('#site-search-results .nav-search-chip[data-category="all"]');
    await page.waitForFunction(() => document.querySelector('#site-search-results .nav-search-chip[data-category="all"]')?.getAttribute("aria-pressed") === "true");
    const restoredHits = await readSiteHits(page);
    assert.equal(restoredHits.length, vkHits.length);
    assert.equal(restoredHits[0].title, "V-K valve");

    await waitImagesSettled(page, "#site-search-results img");
    await page.screenshot({ path: path.join(reviewDir, "desktop-global-vk.png") });

    await querySiteSearch(page, "v-k");
    const hyphenHits = await readSiteHits(page);
    assert.equal(hyphenHits[0].title, "V-K valve");
    assert.ok(hyphenHits[0].href.includes("instance=vk-solenoid"));
    const bogusTitles = new Set([
      "Pressure relief vent chase",
      "wago-h connector well",
      "West final connections",
    ]);
    for (const hit of hyphenHits) {
      assert.ok(!bogusTitles.has(hit.title), `bogus feature appeared for v-k: ${hit.title}`);
    }

    await waitImagesSettled(page, "#site-search-results img");
    await page.screenshot({ path: path.join(reviewDir, "desktop-global-v-k.png") });

    await page.click("#site-search-results [data-search-result]");
    await waitMountedFile(page, machineFile, 60_000);
    await page.waitForFunction(
      () => document.querySelector(".cad-workspace.materials-open .material-locations")?.dataset.instance === "vk-solenoid"
        && document.querySelector(".location-position")?.textContent === "2 / 11"
        && !document.querySelector(".component-hidden")?.hidden,
      { timeout: 30_000 },
    );

    assert.match(await page.$eval(".material-panel h2", (el) => el.textContent.trim()), /Beduan 12 V solenoid valve/);
    assert.equal(await page.$eval('.material-tabs [aria-selected="true"]', (el) => el.dataset.tab), "location");
    assert.equal(await page.$eval(".location-position", (el) => el.textContent.trim()), "2 / 11");
    assert.equal(await page.$eval(".location-label", (el) => el.textContent.trim()), "V-K valve");
    assert.equal(await page.$eval(".material-locations", (el) => el.dataset.instance), "vk-solenoid");
    const headerTitle = await page.$eval(".cad-location-title", (el) => ({
      text: el.textContent.trim(),
      visible: getComputedStyle(el).display !== "none" && el.getBoundingClientRect().width > 0,
    }));
    assert.equal(headerTitle.visible, true, `expected visible .cad-location-title: ${JSON.stringify(headerTitle)}`);
    assert.equal(headerTitle.text, "V-K valve · Soda machine");
    const viewButtons = await page.$$eval(".material-view-switch button", (nodes) => nodes.map((n) => n.textContent.trim()));
    assert.deepEqual(viewButtons, ["3D", "Sim"]);
    assert.match(await page.$eval(".component-hidden", (el) => el.innerText.trim()), /Hidden\s+1/);

    const listItems = await page.$$eval(".location-list .location-item", (nodes) => nodes.map((btn) => ({
      index: btn.querySelector(".location-item-index")?.textContent?.trim(),
      name: btn.querySelector(".location-item-name")?.textContent?.trim(),
      instance: btn.dataset.instance,
      current: btn.getAttribute("aria-current"),
    })));
    assert.equal(listItems.length, 11, `expected 11 solenoid locations, got ${listItems.length}`);
    const currentItem = listItems.find((item) => item.current === "true");
    assert.equal(currentItem?.name, "V-K valve");
    assert.equal(currentItem?.instance, "vk-solenoid");

    await page.waitForFunction(() => document.getElementById("site-search-input")?.value === ""
      && document.getElementById("site-search-results")?.hidden === true, { timeout: 5_000 });

    await settle(page, 800);
    await page.screenshot({ path: path.join(locationReviewDir, "desktop-vk-location.png") });
    await page.screenshot({ path: path.join(reviewDir, "desktop-vk-3d-landed.png") });

    // Clicking another valve in the location list updates label, position, header title and URL hash.
    const firstValve = listItems[0];
    await page.click(`.location-list .location-item[data-instance="${firstValve.instance}"]`);
    await page.waitForFunction(
      (inst) => document.querySelector(".material-locations")?.dataset.instance === inst
        && document.querySelector(".location-position")?.textContent === "1 / 11",
      { timeout: 15_000 },
      firstValve.instance,
    );
    assert.equal(await page.$eval(".location-label", (el) => el.textContent.trim()), firstValve.name);
    assert.equal(await page.$eval(".cad-location-title", (el) => el.textContent.trim()), `${firstValve.name} · Soda machine`);
    assert.ok(
      (await page.evaluate(() => location.hash)).includes(`instance=${encodeURIComponent(firstValve.instance)}`),
      `expected hash to update to ${firstValve.instance}: ${await page.evaluate(() => location.hash)}`,
    );

    // Return to V-K valve via the list, switch to Stock & Cost without unloading the machine, then return to Location.
    await page.click('.location-list .location-item[data-instance="vk-solenoid"]');
    await page.waitForFunction(
      () => document.querySelector(".material-locations")?.dataset.instance === "vk-solenoid"
        && document.querySelector(".location-position")?.textContent === "2 / 11",
      { timeout: 15_000 },
    );

    await page.click('.material-tabs [data-tab="stock-cost"]');
    await settle(page, 300);
    assert.equal(await page.evaluate(() => window.__hsm?.mountedStepFile), machineFile, "Stock & Cost must keep the assembly mounted");
    assert.match(await page.evaluate(() => location.hash), /material:HSM-0042\?tab=stock-cost/);

    await page.click('.material-tabs [data-tab="location"]');
    await page.waitForFunction(
      () => document.querySelector(".material-locations")?.dataset.instance === "vk-solenoid"
        && document.querySelector(".location-position")?.textContent === "2 / 11",
      { timeout: 15_000 },
    );

    // Inspect in Soda machine closes Materials and enters Component mode on V-K valve.
    assert.equal(await page.$eval(".location-go", (el) => el.textContent.trim()), "Inspect in Soda machine");
    await page.click(".location-go");
    await page.waitForFunction(
      () => !document.querySelector(".cad-workspace").classList.contains("materials-open")
        && document.querySelector(".component-panel.show .edge-panel-file")?.title === "vk-solenoid",
      { timeout: 15_000 },
    );
    const panelText = await page.$eval(".component-panel.show", (el) => el.innerText);
    assert.ok(panelText.includes("V-K valve"), `expected "V-K valve" in component panel, got: ${panelText}`);
    assert.ok(!panelText.includes("Vk solenoid"), `unexpected "Vk solenoid" in component panel: ${panelText}`);
    await settle(page, 600);
    await page.screenshot({ path: path.join(locationReviewDir, "desktop-vk-inspect.png") });

    // Reopening Materials and switching to Location preserves V-K valve (2 / 11) and reports accurate subassembly quantity.
    await page.click(".materials-toggle");
    await page.waitForSelector(".cad-workspace.materials-open .material-tabs [data-tab=\"location\"]", { visible: true });
    const headMeta = await page.$eval(".material-panel-head", (el) => el.innerText);
    assert.match(headMeta, /2 ea in Enclosure back top assembly/, `unexpected quantity context: ${headMeta}`);
    assert.doesNotMatch(headMeta, /2 ea in Soda machine/, `stale assembly quantity bug: ${headMeta}`);

    await page.click('.material-tabs [data-tab="location"]');
    await page.waitForFunction(
      () => document.querySelector(".material-locations")?.dataset.instance === "vk-solenoid"
        && document.querySelector(".location-position")?.textContent === "2 / 11",
      { timeout: 15_000 },
    );

    // Open part alone loads the standalone Beduan solenoid STEP.
    assert.equal(await page.$eval(".location-solo", (el) => el.textContent.trim()), "Open part alone");
    await page.click(".location-solo");
    await waitMountedFile(page, solenoidFile, 45_000);
    await settle(page, 600);
    await page.screenshot({ path: path.join(locationReviewDir, "desktop-vk-solo.png") });

    assert.deepEqual(errors, []);
  } finally {
    await page.close();
  }
});

test("cross-entity discovery, suggestions, keyboard navigation and empty state work from /", async () => {
  const { page, errors } = await newTrackedPage({ width: 1440, height: 900 });
  try {
    await page.goto(`${baseUrl}/`, { waitUntil: "domcontentloaded" });
    await page.waitForSelector("#site-search-input", { visible: true });

    await querySiteSearch(page, "water hammer");
    let hits = await readSiteHits(page);
    assert.equal(hits[0].title, "Refill water hammer (V-K)");
    assert.ok(hits[0].href.includes("view=sim"), `unexpected water hammer href: ${hits[0].href}`);

    await querySiteSearch(page, "cold-core equipment lid");
    hits = await readSiteHits(page);
    assert.ok(
      hits.some((h) => h.title === "Cold-core equipment lid" && h.href.includes("view=print")),
      `missing Cold-core equipment lid plate from /: ${JSON.stringify(hits)}`,
    );

    await querySiteSearch(page, "install guide");
    hits = await readSiteHits(page);
    assert.equal(hits[0].title, "Home Soda Machine install guide");
    assert.ok(hits[0].href.startsWith("/read/"), `unexpected install guide href: ${hits[0].href}`);

    await querySiteSearch(page, "battery");
    hits = await readSiteHits(page);
    assert.ok(hits[0].title.includes("Duracell CR2032"), `unexpected battery #1 title: ${hits[0].title}`);
    assert.ok(hits[0].href.includes("HSM-0354"), `unexpected battery #1 href: ${hits[0].href}`);
    assert.ok(hits[0].clue.includes("RTC battery"), `expected RTC battery match clue, got: ${hits[0].clue}`);

    await querySiteSearch(page, "watershed");
    hits = await readSiteHits(page);
    assert.ok(
      hits.some((h) => h.title === "Cold-core equipment lid" && h.href.includes("view=print")),
      `missing Cold-core equipment lid plate for watershed: ${JSON.stringify(hits)}`,
    );
    assert.ok(
      hits.some((h) => h.href.startsWith("/changes/") && /watershed/i.test(h.title)),
      `missing watershed Change for watershed: ${JSON.stringify(hits)}`,
    );

    await querySiteSearch(page, "pisko");
    const bannerText = await page.$eval("#site-search-results .nav-search-banner", (el) => el.textContent.trim());
    assert.match(bannerText, /No exact matches/i);
    hits = await readSiteHits(page);
    assert.ok(hits[0].href.includes("HSM-0331"), `expected HSM-0331 for pisko, got: ${JSON.stringify(hits[0])}`);
    assert.ok(hits[0].clue.includes("Spelling: pisko → pisco"), `expected spelling clue, got: ${hits[0].clue}`);
    await waitImagesSettled(page, "#site-search-results img");
    await page.screenshot({ path: path.join(reviewDir, "desktop-global-pisko.png") });

    await querySiteSearch(page, "water");
    const waterChipCount = await page.$$eval("#site-search-results .nav-search-chip", (nodes) => nodes.length);
    assert.ok(waterChipCount >= 4, `expected filter chips for water, got ${waterChipCount}`);
    const showAllText = await page.$eval("#site-search-results .nav-search-more", (el) => el.textContent.trim());
    assert.match(showAllText, /Show all \d+ results/);
    assert.ok(await page.$("#site-search-results .nav-search-footer-more"));
    await waitImagesSettled(page, "#site-search-results img");
    await page.screenshot({ path: path.join(reviewDir, "desktop-global-water.png") });

    assert.equal(await page.$eval("#site-search-input", (el) => el.getAttribute("aria-activedescendant")), "site-search-opt-0");
    assert.equal(await page.$eval("#site-search-opt-0", (el) => el.classList.contains("is-active")), true);
    await page.keyboard.press("ArrowDown");
    assert.equal(await page.$eval("#site-search-input", (el) => el.getAttribute("aria-activedescendant")), "site-search-opt-1");
    assert.equal(await page.$eval("#site-search-opt-1", (el) => el.classList.contains("is-active")), true);
    assert.equal(await page.$eval("#site-search-opt-0", (el) => el.classList.contains("is-active")), false);

    await page.keyboard.press("Escape");
    assert.equal(await page.$eval("#site-search-input", (el) => el.value), "");
    assert.equal(await page.$eval("#site-search-results", (el) => el.hidden), true);
    assert.equal(await page.$eval("#site-search-input", (el) => el.getAttribute("aria-expanded")), "false");

    await querySiteSearch(page, "zzzznotapart999", { expectEmpty: true });
    const emptyInfo = await page.$eval("#site-search-results .nav-search-empty", (el) => ({
      text: el.textContent.trim(),
      height: el.getBoundingClientRect().height,
    }));
    assert.ok(emptyInfo.height > 10 && /No matches/i.test(emptyInfo.text), JSON.stringify(emptyInfo));

    assert.deepEqual(errors, []);
  } finally {
    await page.close();
  }
});

test("3D viewer Find searches across the machine from a single part, preserves modal on Escape and jumps on Enter", async () => {
  const { page, errors } = await newTrackedPage({ width: 1440, height: 900 });
  try {
    await page.goto(`${baseUrl}/parts#material:HSM-0042?panel=materials`, { waitUntil: "domcontentloaded" });
    await waitMountedFile(
      page,
      () => window.__hsm?.mountedStepFile?.endsWith("beduan-solenoid.step")
        && window.__hsm.currentGroup
        && !window.__hsm.currentGroup.userData.sceneLoading,
      45_000,
    );
    await page.waitForSelector(".cad-workspace.materials-open .material-panel .material-search input", { visible: true });

    const findSel = ".material-panel .material-search input";
    await page.focus(findSel);
    await page.type(findSel, "v-k");
    await page.waitForFunction(
      () => {
        const first = document.querySelector(".material-panel .material-search-results a[data-primary-result]");
        return Boolean(first && first.getAttribute("href")?.includes("instance=vk-solenoid"));
      },
      { timeout: 15_000 },
    );

    const mountedBefore = await page.evaluate(() => window.__hsm?.mountedStepFile);
    assert.ok(mountedBefore?.endsWith("beduan-solenoid.step"), `expected single part beduan-solenoid.step, got ${mountedBefore}`);

    const findHits = await readViewerFindHits(page);
    assert.equal(findHits[0].title, "V-K valve");
    assert.ok(findHits[0].href.includes("instance=vk-solenoid"));
    assert.ok(
      findHits.some((h) => h.title === "Rear valve mounting seats" && decodeURIComponent(h.href).includes("find=feature:")),
      `missing Rear valve mounting seats in Viewer Find: ${JSON.stringify(findHits)}`,
    );

    await page.screenshot({ path: path.join(reviewDir, "desktop-viewer-find-v-k.png") });

    await clearInput(page, findSel);
    await page.type(findSel, "zzzznotapart999");
    await page.waitForSelector(".material-panel .material-search-results:not([hidden]) .material-search-empty", { visible: true, timeout: 10_000 });
    const emptyState = await page.$eval(".material-panel .material-search-results .material-search-empty", (el) => ({
      text: el.textContent.trim(),
      height: el.getBoundingClientRect().height,
    }));
    assert.ok(emptyState.height > 10 && /No matches/i.test(emptyState.text), JSON.stringify(emptyState));

    await page.focus(findSel);
    await page.keyboard.press("Escape");
    assert.equal(await page.$eval(".material-panel .material-search-results", (el) => el.hidden), true);
    assert.equal(await page.$eval(findSel, (el) => el.value), "");
    assert.ok(await page.$("dialog[open]"), "3D viewer modal must remain open when Escape closes Find");

    await page.type(findSel, "v-k");
    await page.waitForFunction(
      () => document.querySelector(".material-panel .material-search-results a[data-primary-result]")?.getAttribute("href")?.includes("instance=vk-solenoid"),
      { timeout: 15_000 },
    );
    await page.keyboard.press("Enter");

    await waitMountedFile(page, machineFile, 60_000);
    await page.waitForFunction(
      () => document.querySelector(".cad-workspace.materials-open .material-locations")?.dataset.instance === "vk-solenoid"
        && document.querySelector(".location-position")?.textContent === "2 / 11",
      { timeout: 30_000 },
    );
    assert.equal(await page.$eval(".location-label", (el) => el.textContent.trim()), "V-K valve");
    assert.equal(await page.$eval(".cad-location-title", (el) => el.textContent.trim()), "V-K valve · Soda machine");

    await page.click(".location-go");
    await page.waitForFunction(
      () => document.querySelector(".component-panel.show .edge-panel-file")?.title === "vk-solenoid",
      { timeout: 15_000 },
    );
    const panelText = await page.$eval(".component-panel.show", (el) => el.innerText);
    assert.ok(panelText.includes("V-K valve"), `expected "V-K valve" after Inspect jump, got: ${panelText}`);
    assert.ok(!panelText.includes("Vk solenoid"), `unexpected "Vk solenoid" after Inspect jump: ${panelText}`);
    const contextText = await page.$eval(".cad-workspace-header .cad-context", (el) => el.textContent.trim());
    assert.ok(contextText.includes("Soda machine"), `expected Soda machine header context, got: ${contextText}`);

    assert.deepEqual(errors, []);
  } finally {
    await page.close();
  }
});

test("mobile global search on /parts fits 390×844 without overflow or iOS zoom", async () => {
  const { page, errors } = await newTrackedPage({
    width: 390,
    height: 844,
    deviceScaleFactor: 2,
    isMobile: true,
    hasTouch: true,
  });
  try {
    await page.goto(`${baseUrl}/parts`, { waitUntil: "domcontentloaded" });
    await page.waitForSelector("#site-search-input", { visible: true });

    await page.tap("#site-search-input");
    await page.type("#site-search-input", "v-k");
    await page.waitForSelector("#site-search-results:not([hidden]) [data-search-result]", { visible: true, timeout: 15_000 });

    const metrics = await page.evaluate(() => {
      const input = document.getElementById("site-search-input");
      const results = document.getElementById("site-search-results");
      const rect = results.getBoundingClientRect();
      return {
        scrollWidth: document.documentElement.scrollWidth,
        innerWidth: window.innerWidth,
        fontSize: parseFloat(getComputedStyle(input).fontSize),
        resultsRect: { left: rect.left, right: rect.right, width: rect.width, height: rect.height },
      };
    });
    assert.ok(metrics.scrollWidth <= metrics.innerWidth, `horizontal overflow on mobile: ${JSON.stringify(metrics)}`);
    assert.ok(metrics.fontSize >= 16, `mobile search input font-size must be >= 16px, got ${metrics.fontSize}px`);
    assert.ok(
      metrics.resultsRect.width > 200
      && metrics.resultsRect.height > 100
      && metrics.resultsRect.left >= 0
      && metrics.resultsRect.right <= metrics.innerWidth + 1,
      `results dropdown out of mobile bounds: ${JSON.stringify(metrics)}`,
    );

    const hits = await readSiteHits(page);
    assert.equal(hits[0].title, "V-K valve");
    assert.equal(hits[0].href, "/parts#material:HSM-0042?tab=location&instance=vk-solenoid&panel=materials");

    await waitImagesSettled(page, "#site-search-results img");
    await page.screenshot({ path: path.join(reviewDir, "phone-global-v-k.png") });

    await page.tap("#site-search-results [data-search-result]");
    await waitMountedFile(page, machineFile, 60_000);
    await page.waitForFunction(
      () => document.querySelector(".cad-workspace.materials-open .material-locations")?.dataset.instance === "vk-solenoid"
        && document.querySelector(".location-position")?.textContent === "2 / 11"
        && !document.querySelector(".component-hidden")?.hidden,
      { timeout: 30_000 },
    );
    assert.equal(await page.$eval(".cad-location-title", (el) => el.textContent.trim()), "V-K valve · Soda machine");
    assert.ok(await page.$eval(".location-go", (node) => {
      const rect = node.getBoundingClientRect();
      const pane = node.closest(".material-panel").getBoundingClientRect();
      return rect.top >= pane.top && rect.bottom <= pane.bottom;
    }), "Inspect button must stay visible without scrolling on phone");
    assert.ok(await page.$eval(".cad-workspace-header", (el) => el.getBoundingClientRect().height <= 80), "phone 3D header stays on one row");
    assert.ok(await page.evaluate(() => document.documentElement.scrollWidth <= window.innerWidth), "no horizontal overflow on phone Location view");

    await settle(page, 800);
    await page.screenshot({ path: path.join(locationReviewDir, "phone-vk-location.png") });
    assert.deepEqual(errors, []);
  } finally {
    await page.close();
  }
});

test("page-local search filters work on /guides and /cost", async () => {
  const { page, errors } = await newTrackedPage({ width: 1440, height: 900 });
  try {
    await page.goto(`${baseUrl}/guides`, { waitUntil: "domcontentloaded" });
    await page.waitForSelector("#document-search-slot input", { visible: true, timeout: 15_000 });
    await page.waitForSelector(".card-doc", { visible: true, timeout: 15_000 });

    const totalGuides = await page.$$eval(".card-doc", (cards) => cards.length);
    assert.ok(totalGuides >= 5, `expected guide cards on /guides, got ${totalGuides}`);

    await page.type("#document-search-slot input", "end cap");
    await page.waitForFunction(
      (total) => {
        const visible = document.querySelectorAll(".card-doc:not([hidden])").length;
        return visible > 0 && visible < total;
      },
      { timeout: 10_000 },
      totalGuides,
    );
    const matchedGuides = await page.$$eval(".card-doc:not([hidden]) .name", (nodes) => nodes.map((n) => n.textContent.trim()));
    assert.ok(matchedGuides.some((title) => /Drill/i.test(title)), `unexpected /guides end cap matches: ${JSON.stringify(matchedGuides)}`);
    assert.equal(await page.$eval(".document-empty", (el) => el.hidden), true);

    await page.goto(`${baseUrl}/cost`, { waitUntil: "domcontentloaded" });
    await page.waitForSelector('.production-planner[data-enhanced="true"]', { timeout: 15_000 });
    await page.waitForSelector("#planner-search", { visible: true });

    await page.type("#planner-search", "m5 screw");
    await page.waitForFunction(
      () => document.querySelectorAll(".planner-material-row").length > 0
        && !document.querySelector(".planner-table .planner-empty"),
      { timeout: 10_000 },
    );
    const plannerRows = await page.$$eval(".planner-material-row th strong", (nodes) => nodes.map((n) => n.textContent.trim()));
    assert.ok(plannerRows.length >= 1, "expected at least one M5 screw row on /cost");
    assert.ok(
      plannerRows.some((name) => /\bm5\b/i.test(name) && /screw/i.test(name)),
      `expected an M5 screw row, got: ${JSON.stringify(plannerRows)}`,
    );

    assert.deepEqual(errors, []);
  } finally {
    await page.close();
  }
});

test("context-only parts clicked from /parts grid open directly in All locations with cyan highlights and working solo isolation", async () => {
  const { page, errors } = await newTrackedPage({ width: 1440, height: 900 });
  try {
    await page.goto(`${baseUrl}/parts`, { waitUntil: "domcontentloaded" });
    await page.waitForSelector('a[href*="material:HSM-0383"]', { visible: true, timeout: 15_000 });

    // 1. Click HSM-0383 (neoFit ACVUS-44, 2 locations) directly from the /parts grid.
    await page.click('a[href*="material:HSM-0383"]');
    await waitMountedFile(page, machineFile, 60_000);
    await page.waitForFunction(
      () => document.querySelector(".cad-workspace.materials-open .material-tabs [aria-selected=\"true\"]")?.dataset.tab === "location"
        && document.querySelector(".location-all")?.getAttribute("aria-pressed") === "true"
        && document.querySelector(".location-position")?.textContent === "All 2"
        && document.querySelectorAll(".location-item").length === 2,
      { timeout: 30_000 },
    );
    await settle(page, 800);
    assert.equal(await page.$eval(".cad-location-title", (el) => el.textContent.trim()), "All 2 locations · Soda machine");
    assert.equal(await page.$eval(".location-solo", (el) => el.hidden), false);
    assert.equal(await page.$eval(".location-go", (el) => el.hidden), true);

    const highlightState = await page.evaluate(() => {
      const overlay = window.__hsm?.scene?.getObjectByName("part-highlight");
      const viewNames = [...(window.__hsm?.currentGroup?.userData?.instanceView?.names || [])];
      let fillMeshes = 0;
      let lines = 0;
      overlay?.traverse((child) => {
        if (child.isMesh) fillMeshes++;
        if (child.isLineSegments) lines++;
      });
      return { viewNames, fillMeshes, lines };
    });
    assert.ok(
      ["gas-check", "cold-core/discharge-chain"].every((n) =>
        highlightState.viewNames.some((k) => k === n || k.startsWith(n + "/"))),
      `HSM-0383 All locations must target both check valves, got ${JSON.stringify(highlightState)}`,
    );
    assert.ok(
      highlightState.fillMeshes >= 2 && highlightState.lines >= 2,
      `HSM-0383 All locations must draw cyan fill + edges for both check valves, got ${JSON.stringify(highlightState)}`,
    );
    await page.screenshot({ path: path.join(locationReviewDir, "desktop-hsm0383-all-locations.png") });

    // Click Open part alone from All locations -> isolates gas-check in 3D, keeps Materials pane open on HSM-0383.
    await page.click(".location-solo");
    await waitMountedFile(page, `${machineFile}?component=gas-check`, 30_000);
    await page.waitForFunction(
      () => document.querySelector(".cad-workspace.materials-open .material-panel h2")?.textContent?.includes("neoFit ACVUS-44")
        && document.querySelector(".cad-crumb-here")?.textContent?.includes("neoFit ACVUS-44"),
      { timeout: 15_000 },
    );
    await settle(page, 600);
    const soloMeshes = await page.evaluate(() => ({
      solids: window.__hsm.currentGroup.children.filter((m) => m.isMesh && m.userData?.side === "front").map((m) => m.name),
      highlighted: (window.__hsm.scene.getObjectByName("part-highlight")?.children || []).length,
    }));
    assert.ok(soloMeshes.solids.length >= 1 && soloMeshes.solids.every((n) => n === "gas-check" || n.startsWith("gas-check/")),
      `expected only gas-check solids, got ${JSON.stringify(soloMeshes)}`);
    assert.equal(soloMeshes.highlighted, 0, "solo part view should show natural part colors without cyan highlight");
    await page.screenshot({ path: path.join(locationReviewDir, "desktop-hsm0383-solo.png") });

    // Browser Back returns to HSM-0383 All locations cleanly.
    await page.goBack();
    await waitMountedFile(page, machineFile, 30_000);
    await page.waitForFunction(
      () => document.querySelector(".location-all")?.getAttribute("aria-pressed") === "true"
        && document.querySelector(".location-position")?.textContent === "All 2",
      { timeout: 30_000 },
    );

    // Close modal, then click HSM-0453 (John Guest PI4512F6S, 1 location) directly from /parts grid.
    await page.click(".cv-close");
    await page.waitForFunction(() => !document.querySelector("dialog[open]") && !location.hash, { timeout: 10_000 });
    await page.click('a[href*="material:HSM-0453"]');
    await waitMountedFile(page, machineFile, 60_000);
    await page.waitForFunction(
      () => document.querySelector(".cad-workspace.materials-open .material-locations")?.dataset.instance === "jg-pi4512f6s"
        && document.querySelector(".location-position")?.textContent === "1 / 1",
      { timeout: 30_000 },
    );
    await settle(page, 800);
    assert.equal(await page.$eval(".cad-location-title", (el) => el.textContent.trim()), "Jg pi4512f6s · Soda machine");
    assert.equal(await page.$eval(".location-go", (el) => el.hidden), false);
    assert.equal(await page.$eval(".location-solo", (el) => el.hidden), false);
    await page.screenshot({ path: path.join(locationReviewDir, "desktop-hsm0453-location.png") });

    // Click Open part alone on HSM-0453 -> isolates jg-pi4512f6s in 3D.
    await page.click(".location-solo");
    await waitMountedFile(page, `${machineFile}?component=jg-pi4512f6s`, 30_000);
    await page.waitForFunction(
      () => document.querySelector(".cad-workspace.materials-open .material-panel h2")?.textContent?.includes("PI4512F6S"),
      { timeout: 15_000 },
    );

    // Close modal, then click HSM-0010 (TAISHER street elbow, explicit cold-core context) -> opens Soda machine All 2 locations, and Open part alone isolates the elbow (not Cold core).
    await page.click(".cv-close");
    await page.waitForFunction(() => !document.querySelector("dialog[open]") && !location.hash, { timeout: 10_000 });
    await page.click('a[href*="material:HSM-0010"]');
    await waitMountedFile(page, machineFile, 60_000);
    await page.waitForFunction(
      () => document.querySelector(".location-all")?.getAttribute("aria-pressed") === "true"
        && document.querySelector(".location-position")?.textContent === "All 2"
        && document.querySelector(".cad-location-title")?.textContent?.trim() === "All 2 locations · Soda machine",
      { timeout: 30_000 },
    );
    await page.click(".location-solo");
    await page.waitForFunction(
      () => decodeURIComponent(window.__hsm?.mountedStepFile || "").includes("?component=cold-core/carbonator-elbow")
        && document.querySelector(".cad-workspace.materials-open .material-panel h2")?.textContent?.includes("TAISHER"),
      { timeout: 30_000 },
    );

    // Close modal, then click HSM-0042 (Beduan solenoid valve, off-the-shelf WITH standalone STEP) ->
    // opens directly into All 11 locations; Open part alone loads beduan-solenoid.step; clicking Location tab defaults back to All 11.
    await page.click(".cv-close");
    await page.waitForFunction(() => !document.querySelector("dialog[open]") && !location.hash, { timeout: 10_000 });
    await page.click('a[href*="material:HSM-0042"]');
    await waitMountedFile(page, machineFile, 60_000);
    await page.waitForFunction(
      () => document.querySelector(".location-all")?.getAttribute("aria-pressed") === "true"
        && document.querySelector(".location-position")?.textContent === "All 11"
        && document.querySelector(".cad-location-title")?.textContent?.trim() === "All 11 locations · Soda machine",
      { timeout: 30_000 },
    );
    await settle(page, 700);
    await page.screenshot({ path: path.join(locationReviewDir, "desktop-hsm0042-all-locations.png") });
    await page.click(".location-solo");
    await waitMountedFile(page, "reference/beduan-solenoid/beduan-solenoid.step", 30_000);
    await page.click('.material-tabs [data-tab="location"]');
    await waitMountedFile(page, machineFile, 30_000);
    await page.waitForFunction(
      () => document.querySelector(".location-all")?.getAttribute("aria-pressed") === "true"
        && document.querySelector(".location-position")?.textContent === "All 11",
      { timeout: 30_000 },
    );

    // Root Soda machine (HSM-0001) should NOT show a dead Location tab.
    await page.evaluate(async () => (await import("/js/viewer/material-nav.js")).openMaterial("HSM-0001", true, { panel: "materials" }));
    await waitMountedFile(page, machineFile, 30_000);
    await page.waitForFunction(
      () => document.querySelector(".material-panel h2")?.textContent?.trim() === "Soda machine",
      { timeout: 15_000 },
    );
    const machineTabs = await page.$$eval(".material-tabs button", (nodes) => nodes.map((n) => n.dataset.tab));
    assert.ok(!machineTabs.includes("location"), `Soda machine root should not show Location tab, got ${JSON.stringify(machineTabs)}`);

    assert.deepEqual(errors, []);
  } finally {
    await page.close();
  }
});

test("mobile /parts tap on HSM-0383 opens All 2 locations cleanly on 390×844", async () => {
  const { page, errors } = await newTrackedPage({
    width: 390,
    height: 844,
    deviceScaleFactor: 2,
    isMobile: true,
    hasTouch: true,
  });
  try {
    await page.goto(`${baseUrl}/parts`, { waitUntil: "domcontentloaded" });
    await page.waitForSelector('a[href*="material:HSM-0383"]', { visible: true, timeout: 15_000 });
    await page.tap('a[href*="material:HSM-0383"]');
    await waitMountedFile(page, machineFile, 60_000);
    await page.waitForFunction(
      () => document.querySelector(".cad-workspace.materials-open .location-all")?.getAttribute("aria-pressed") === "true"
        && document.querySelector(".location-position")?.textContent === "All 2",
      { timeout: 30_000 },
    );
    await settle(page, 800);
    assert.equal(await page.$eval(".cad-location-title", (el) => el.textContent.trim()), "All 2 locations · Soda machine");
    assert.ok(await page.evaluate(() => document.documentElement.scrollWidth <= window.innerWidth), "no horizontal overflow on phone");
    await page.screenshot({ path: path.join(locationReviewDir, "phone-hsm0383-all-locations.png") });
    assert.deepEqual(errors, []);
  } finally {
    await page.close();
  }
});
