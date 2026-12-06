// Browser verification of the 3D print playback viewer, Trackball camera physics, and controls.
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

async function openPlayback(url, viewport = { width: 1280, height: 800 }) {
  const page = await browser.newPage();
  const errors = [];
  page.on("pageerror", (e) => errors.push(e.message));
  page.on("console", (msg) => {
    if (msg.type() === "error") errors.push(msg.text());
  });
  await page.setViewport(viewport);
  await page.goto(baseUrl + url, { waitUntil: "domcontentloaded" });
  await page.waitForFunction(() => window.__vizReady === true, { timeout: 30_000 });
  return { page, errors };
}

test("dense surface-path and full-bead plates render with GPU-instanced beads and zero errors", async () => {
  for (const [id, minRoads] of [
    ["HSM-0073", 100_000],
    ["HSM-0081", 500_000],
    ["HSM-0586", 300_000],
    ["HSM-0077", 1_000],
  ]) {
    const { page, errors } = await openPlayback(`/print-playback/${id}`);
    try {
      const info = await page.evaluate(() => ({
        roadCount: window.__hsmPlayback.roadCount,
        layer: window.__hsmPlayback.layer,
        hasCanvas: !!document.querySelector("#hsm-motion-playback canvas"),
      }));
      assert.equal(info.hasCanvas, true, `${id} should mount WebGL canvas`);
      assert.ok(info.roadCount >= minRoads, `${id} expected >= ${minRoads} roads, got ${info.roadCount}`);
      assert.deepEqual(errors, [], `${id} had errors: ${errors.join("; ")}`);
    } finally {
      await page.close();
    }
  }
});

test("Trackball camera rotates freely past zenith, zooms past surfaces, pans while zoomed in, and anchors bed on layer scrub", async () => {
  const { page, errors } = await openPlayback("/print-playback/HSM-0073");
  try {
    // 1. Continuous vertical drag rotates cleanly past overhead zenith (no OrbitControls polar wall).
    for (let stroke = 0; stroke < 2; stroke++) {
      await page.mouse.move(640, 140);
      await page.mouse.down();
      await page.mouse.move(640, 600, { steps: 16 });
      await page.mouse.up();
      await new Promise((r) => setTimeout(r, 80));
    }
    const flippedUp = await page.evaluate(() => window.__hsmPlayback.cameraPose.up);
    assert.ok(flippedUp[2] < -0.2, `Trackball should cross zenith smoothly (up.z=${flippedUp[2].toFixed(3)})`);

    // 2. Surface-aware zoom advances past near surfaces with no global minDistance stop.
    await page.evaluate(() => { window.__hsmPlayback.setView("print"); window.__hsmPlayback.setLayer(6); });
    await page.mouse.move(500, 460);
    for (let i = 0; i < 15; i++) {
      await page.mouse.wheel({ deltaY: -120 });
      await new Promise((r) => setTimeout(r, 14));
    }
    await new Promise((r) => setTimeout(r, 120));
    const zoomedPose = await page.evaluate(() => window.__hsmPlayback.cameraPose);
    for (let i = 0; i < 20; i++) {
      await page.mouse.wheel({ deltaY: -120 });
      await new Promise((r) => setTimeout(r, 14));
    }
    await new Promise((r) => setTimeout(r, 120));
    const passedPose = await page.evaluate(() => window.__hsmPlayback.cameraPose);
    const travel = Math.hypot(
      passedPose.pos[0] - zoomedPose.pos[0],
      passedPose.pos[1] - zoomedPose.pos[1],
      passedPose.pos[2] - zoomedPose.pos[2],
    );
    assert.ok(travel > 12, `Zoom should advance past surfaces (moved ${travel.toFixed(1)} mm)`);

    // 3. Panning (Shift+Left drag) still moves smoothly even when zoomed in super close.
    await page.keyboard.down("Shift");
    await page.mouse.move(640, 400);
    await page.mouse.down();
    await page.mouse.move(460, 320, { steps: 10 });
    await page.mouse.up();
    await page.keyboard.up("Shift");
    await new Promise((r) => setTimeout(r, 100));
    const pannedPose = await page.evaluate(() => window.__hsmPlayback.cameraPose);
    const panDist = Math.hypot(
      pannedPose.target[0] - passedPose.target[0],
      pannedPose.target[1] - passedPose.target[1],
      pannedPose.target[2] - passedPose.target[2],
    );
    assert.ok(panDist > 3, `Pan should remain responsive when zoomed in (moved ${panDist.toFixed(2)} mm)`);

    // 4. Bed-anchored Print mode keeps part steady on screen when scrubbing across 140 layers.
    await page.evaluate(() => { window.__hsmPlayback.setView("print"); window.__hsmPlayback.setLayer(10); });
    const beforeStep = await page.evaluate(() => ({ camZ: window.__hsmPlayback.cameraPose.pos[2], bedZ: window.__hsmPlayback.bedZ }));
    await page.evaluate(() => window.__hsmPlayback.setLayer(150));
    const afterStep = await page.evaluate(() => ({ camZ: window.__hsmPlayback.cameraPose.pos[2], bedZ: window.__hsmPlayback.bedZ }));
    assert.ok(Math.abs((afterStep.camZ - afterStep.bedZ) - (beforeStep.camZ - beforeStep.bedZ)) < 0.01);

    assert.deepEqual(errors, []);
  } finally {
    await page.close();
  }
});

test("layer stepping, color modes, toolpath filter chips, settings popover, and mobile layout work cleanly", async () => {
  const { page, errors } = await openPlayback("/print-playback/HSM-0073");
  try {
    await page.click("#layer-down");
    const layerAfterDown = await page.evaluate(() => window.__hsmPlayback.layer);
    assert.equal(layerAfterDown, 268);
    assert.equal(await page.$eval("#motion-play", (el) => el.textContent), "Play");

    await page.click('[data-color-mode="1"]');
    assert.equal(await page.$eval('[data-color-mode="1"]', (el) => el.getAttribute("aria-pressed")), "true");
    await page.click('[data-color-mode="2"]');
    assert.equal(await page.$eval('[data-color-mode="2"]', (el) => el.getAttribute("aria-pressed")), "true");
    await page.click("#toggle-slice");
    assert.equal(await page.$eval("#toggle-slice", (el) => el.getAttribute("aria-pressed")), "true");
    await page.click("#toggle-hardware");
    assert.equal(await page.$eval("#toggle-hardware", (el) => el.getAttribute("aria-pressed")), "true");

    await page.click('[data-road-kind="1"]');
    assert.equal(await page.$eval('[data-road-kind="1"]', (el) => el.getAttribute("aria-pressed")), "false");

    await page.click(".print-settings summary");
    assert.equal(await page.$eval(".print-settings", (el) => el.open), true);
    await page.keyboard.press("Escape");
    assert.equal(await page.$eval(".print-settings", (el) => el.open), false);

    // Opposite-face 180-degree ViewCube snaps must slerp cleanly with finite camera pose.
    await page.evaluate(() => { window.__hsmPlayback.snapFace("Front"); });
    await new Promise((r) => setTimeout(r, 340));
    await page.evaluate(() => { window.__hsmPlayback.snapFace("Back"); });
    await new Promise((r) => setTimeout(r, 340));
    const backPose = await page.evaluate(() => window.__hsmPlayback.cameraPose);
    assert.ok(backPose.pos.every(Number.isFinite) && backPose.up.every(Number.isFinite));
    assert.ok(backPose.pos[1] > backPose.target[1], "Back snap should stand on +Y side");

    assert.deepEqual(errors, []);
  } finally {
    await page.close();
  }

  // Missing-sample thin layer stepping on HSM-0081 (Layer 291 has no track sample: 292 -> down -> 290).
  const dense = await openPlayback("/print-playback/HSM-0081");
  try {
    await dense.page.evaluate(() => window.__hsmPlayback.setLayer(292));
    assert.equal(await dense.page.evaluate(() => window.__hsmPlayback.layer), 292);
    await dense.page.click("#layer-down");
    const afterDown = await dense.page.evaluate(() => window.__hsmPlayback.layer);
    assert.ok(afterDown < 292, `Down step across missing layer 291 must advance past 292 (got ${afterDown})`);
    for (let i = 0; i < 4; i++) await dense.page.click("#layer-up");
    const afterUps = await dense.page.evaluate(() => window.__hsmPlayback.layer);
    assert.ok(afterUps > afterDown, `Up steps must advance monotonically (${afterDown} -> ${afterUps})`);
    assert.deepEqual(dense.errors, []);
  } finally {
    await dense.page.close();
  }

  // Sandboxed iframe Escape: closes Print settings popover first, then returns modal to 3D.
  const modal = await browser.newPage();
  const modalErrors = [];
  modal.on("pageerror", (e) => modalErrors.push(e.message));
  try {
    await modal.setViewport({ width: 1360, height: 860 });
    await modal.goto(baseUrl + "/parts#material:HSM-0082?view=print", { waitUntil: "domcontentloaded" });
    const iframe = await modal.waitForSelector(".material-print-view", { timeout: 30_000 });
    const frame = await iframe.contentFrame();
    await frame.waitForFunction(() => window.__vizReady === true, { timeout: 30_000 });
    await frame.click(".print-settings summary");
    assert.equal(await frame.$eval(".print-settings", (el) => el.open), true);
    await frame.evaluate(() => document.dispatchEvent(new KeyboardEvent("keydown", { key: "Escape", bubbles: true })));
    assert.equal(await frame.$eval(".print-settings", (el) => el.open), false);
    assert.ok(await modal.$(".material-print-view"), "First Escape should only close Print settings popover");
    await frame.evaluate(() => window.dispatchEvent(new KeyboardEvent("keydown", { key: "Escape", bubbles: true })));
    await modal.waitForFunction(() => !document.querySelector(".material-print-view"), { timeout: 5_000 });
    assert.deepEqual(modalErrors, []);
  } finally {
    await modal.close();
  }

  // Mobile portrait (390x844, 320x740) and landscape (844x390): no overflow, unclipped Print settings popover.
  for (const vp of [
    { width: 390, height: 844, isMobile: true, hasTouch: true },
    { width: 320, height: 740, isMobile: true, hasTouch: true },
    { width: 844, height: 390, isMobile: true, hasTouch: true },
  ]) {
    const mobile = await openPlayback("/print-playback/HSM-0073", vp);
    try {
      await mobile.page.click(".print-settings summary");
      const layout = await mobile.page.evaluate(() => {
        const dl = document.querySelector(".print-settings dl").getBoundingClientRect();
        const stage = document.querySelector("#motion-stage").getBoundingClientRect();
        const rail = getComputedStyle(document.querySelector("#layer-rail")).display;
        return {
          overflow: document.documentElement.scrollWidth > innerWidth,
          stageRatio: stage.height / innerHeight,
          popoverVisible: dl.width > 180 && dl.height > 80 && dl.top >= 0 && dl.bottom <= innerHeight,
          railHidden: rail === "none",
        };
      });
      assert.equal(layout.overflow, false, `${vp.width}x${vp.height} should not overflow horizontally`);
      assert.equal(layout.popoverVisible, true, `${vp.width}x${vp.height} Print settings popover must be visible and unclipped`);
      assert.equal(layout.railHidden, true, `${vp.width}x${vp.height} should hide desktop vertical layer rail`);
      assert.ok(layout.stageRatio > 0.68, `${vp.width}x${vp.height} stage ratio too small: ${layout.stageRatio.toFixed(2)}`);
      assert.deepEqual(mobile.errors, []);
    } finally {
      await mobile.page.close();
    }
  }
});
