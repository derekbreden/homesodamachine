// Browser check for the WAGO Fit view mode: top-right "Fit" toggle, default Apart pose showing
// the empty cavity, Seated toggle, enclosure-assembly orientation, Reset view, host switching, and mobile layout.
import { test } from "node:test";
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { start } from "../../server.js";
import { launchBrowser, closeBrowser, closeServer } from "../../../tools/render/browser.js";

const waitReady = (page) => page.waitForFunction(
  () => window.__hsm?.currentGroup && !window.__hsm.currentGroup.userData.sceneLoading,
  { timeout: 45000 },
);
const settle = (page, ms = 480) => page.evaluate((t) => new Promise((r) => setTimeout(r, t)), ms);

test("WAGO 3-way Fit view defaults to Apart in enclosure-assembly orientation and resets cleanly", async () => {
  const { server } = await start({ port: 0 });
  const origin = `http://127.0.0.1:${server.address().port}`;
  const outDir = process.env.HSM_FIT_SCREENSHOTS;
  const browser = await launchBrowser({ headless: true, protocolTimeout: 120000 });
  try {
    const page = await browser.newPage();
    const errors = [];
    page.on("pageerror", (e) => errors.push(e.message));
    await page.setRequestInterception(true);
    page.on("request", (req) => req.url().endsWith("/api/objects")
      ? req.respond({ status: 200, contentType: "application/json", body: '{"objects":{}}' })
      : req.continue());

    const capture = async (name) => {
      if (!outDir) return;
      fs.mkdirSync(outDir, { recursive: true });
      await page.screenshot({ path: path.join(outDir, `${name}.png`) });
    };

    await page.setViewport({ width: 1280, height: 840 });
    await page.goto(`${origin}/parts#material:HSM-0050`, { waitUntil: "domcontentloaded" });
    await waitReady(page);
    await settle(page, 400);

    // 1. Top-right view switcher names the action "Fit" (not "Clearances").
    const switchLabels = await page.$$eval(".material-view-switch button", (btns) => btns.map((b) => b.textContent.trim()));
    assert.ok(switchLabels.includes("Fit"), `expected Fit button in ${JSON.stringify(switchLabels)}`);
    assert.ok(!switchLabels.includes("Clearances"), `Clearances button should be renamed to Fit`);

    // 2. Click "Fit" and verify default Apart state, removed 3/4/Mouth/Side controls, and enclosure-assembly orientation.
    await page.evaluate(() => {
      [...document.querySelectorAll(".material-view-switch button")].find((b) => b.textContent.trim() === "Fit")?.click();
    });
    await page.waitForSelector(".material-wago-fit", { visible: true, timeout: 15000 });
    await settle(page, 500);

    assert.match(await page.evaluate(() => location.hash), /#material:HSM-0050\?view=fit$/);
    const poseButtons = await page.$$eval(".wago-fit-pose button", (btns) => btns.map((b) => ({
      text: b.textContent.trim(),
      pressed: b.getAttribute("aria-pressed"),
    })));
    assert.deepEqual(poseButtons, [
      { text: "Apart", pressed: "true" },
      { text: "Seated", pressed: "false" },
    ]);
    assert.equal(await page.$(".clearance-view-bar"), null);

    // Verify group is oriented to Back top's enclosure-assembly pose and pulled out along +X.
    const apartState = await page.evaluate(() => {
      const g = window.__hsm.currentGroup;
      const c = window.__hsm.camera;
      const t = window.__hsm.controls.target;
      return {
        pos: g.position.toArray(),
        quat: g.quaternion.toArray(),
        camPos: c.position.toArray(),
        camUp: c.up.toArray(),
        target: t.toArray(),
        overlayCount: window.__hsm.scene.getObjectByName("material-wago-fit-overlay")?.children.length || 0,
      };
    });
    assert.ok(apartState.pos[0] > 20, `expected WAGO pulled along +X when Apart, got ${JSON.stringify(apartState.pos)}`);
    assert.ok(Math.abs(apartState.pos[1]) < 0.01 && Math.abs(apartState.pos[2]) < 0.01);
    assert.ok(apartState.camUp[2] > 0.99, `expected +Z up matching enclosure-assembly, got ${JSON.stringify(apartState.camUp)}`);
    assert.ok(apartState.camPos[0] > apartState.target[0] && apartState.camPos[1] < apartState.target[1] && apartState.camPos[2] > apartState.target[2],
      `expected front-right-above (+X, -Y, +Z) enclosure-assembly camera, got cam=${JSON.stringify(apartState.camPos)} target=${JSON.stringify(apartState.target)}`);
    assert.ok(apartState.overlayCount >= 10);

    await capture("01-wago-413-back-top-apart");

    // 3. Toggle Seated -> WAGO slides back into the pocket at origin.
    await page.click('.wago-fit-pose button[data-pose="seated"]');
    await settle(page, 450);
    const seatedPos = await page.evaluate(() => window.__hsm.currentGroup.position.toArray());
    assert.ok(Math.hypot(...seatedPos) < 0.01, `expected seated position at origin, got ${JSON.stringify(seatedPos)}`);
    await capture("02-wago-413-back-top-seated");

    // Toggle back to Apart.
    await page.click('.wago-fit-pose button[data-pose="apart"]');
    await settle(page, 450);

    // 4. Orbit away manually, then click "Reset view" and verify it returns to enclosure-assembly default orientation.
    await page.evaluate(() => {
      const c = window.__hsm.camera;
      const ctrl = window.__hsm.controls;
      c.position.set(-40, 50, -30);
      c.up.set(0, 1, 0);
      c.lookAt(ctrl.target);
      ctrl.update();
    });
    await settle(page, 100);
    await page.click(".reset-view");
    await settle(page, 480);
    const afterReset = await page.evaluate(() => ({
      camPos: window.__hsm.camera.position.toArray(),
      camUp: window.__hsm.camera.up.toArray(),
      target: window.__hsm.controls.target.toArray(),
    }));
    assert.ok(afterReset.camUp[2] > 0.99, `Reset view must restore +Z up, got ${JSON.stringify(afterReset.camUp)}`);
    for (let i = 0; i < 3; i++) {
      assert.ok(Math.abs(afterReset.camPos[i] - apartState.camPos[i]) < 0.5,
        `Reset view camera[${i}] mismatch: ${afterReset.camPos[i]} vs ${apartState.camPos[i]}`);
    }

    // 5. Switch host to Cold-core lid (4) -> upright open-top orientation (+Z pull, 19.10 default).
    await page.click('.wf-host-switch button[data-host="cold-core-lid"]');
    await settle(page, 500);
    assert.match(await page.evaluate(() => location.hash), /#material:HSM-0050\?view=fit&host=cold-core-lid$/);
    const lidState = await page.evaluate(() => ({
      pos: window.__hsm.currentGroup.position.toArray(),
      text: document.querySelector(".material-wago-fit").innerText,
    }));
    assert.ok(lidState.pos[2] > 20, `expected upright lid WAGO lifted along +Z when Apart, got ${JSON.stringify(lidState.pos)}`);
    assert.match(lidState.text, /19\.10/);
    assert.match(lidState.text, /18\.70/);
    await capture("03-wago-413-lid-apart");

    await page.click('.wago-fit-pose button[data-pose="seated"]');
    await settle(page, 450);
    await capture("04-wago-413-lid-seated");

    // 6. Switch back to 3D and verify WAGO orientation & overlay cleanup.
    await page.evaluate(() => {
      [...document.querySelectorAll(".material-view-switch button")].find((b) => b.textContent.trim() === "3D")?.click();
    });
    await settle(page, 300);
    const after3d = await page.evaluate(() => ({
      pane: !!document.querySelector(".material-wago-fit"),
      overlay: !!window.__hsm.scene.getObjectByName("material-wago-fit-overlay"),
      pos: window.__hsm.currentGroup.position.toArray(),
      quat: window.__hsm.currentGroup.quaternion.toArray(),
    }));
    assert.equal(after3d.pane, false);
    assert.equal(after3d.overlay, false);
    assert.ok(Math.hypot(...after3d.pos) < 0.001);
    assert.ok(Math.abs(after3d.quat[3] - 1) < 0.001);

    // 7. Mobile layout check (direct #material:HSM-0050?view=fit link).
    await page.setViewport({ width: 390, height: 844, isMobile: true, hasTouch: true });
    await page.goto(`${origin}/parts#material:HSM-0050?view=fit`, { waitUntil: "domcontentloaded" });
    await waitReady(page);
    await page.waitForSelector(".material-wago-fit", { visible: true, timeout: 15000 });
    await settle(page, 500);
    assert.ok(await page.evaluate(() => document.documentElement.scrollWidth <= window.innerWidth));
    assert.equal(await page.$eval(".wago-fit-print-tag", (n) => n.hidden), false, "Print pin must stay visible on mobile direct load");
    await capture("05-wago-413-mobile-apart");

    // 8. Check WAGO 5-way (HSM-0053) as well.
    await page.setViewport({ width: 1280, height: 840 });
    await page.goto(`${origin}/parts#material:HSM-0053?view=fit`, { waitUntil: "domcontentloaded" });
    await waitReady(page);
    await page.waitForSelector(".material-wago-fit", { visible: true, timeout: 15000 });
    await settle(page, 500);
    await capture("06-wago-415-front-top-apart");

    // 9. Verify enabled 3D overlays (Edge pick wireframe, Blueprint, Rulers) stay hidden in Fit
    //    so unrotated geometry never ghosts behind the oriented connector, and restore cleanly in 3D.
    await page.evaluate(() => {
      localStorage.setItem("step-edge-pick", "1");
      localStorage.setItem("step-blueprint", "1");
      localStorage.setItem("step-rulers", "1");
    });
    await page.goto(`${origin}/parts#material:HSM-0052`, { waitUntil: "domcontentloaded" });
    await page.reload({ waitUntil: "domcontentloaded" });
    await waitReady(page);
    await settle(page, 400);
    const beforeFitTools = await page.evaluate(async () => {
      const { isEdgePickEnabled } = await import("/js/viewer/edge-picker.js");
      const { isXrayEnabled } = await import("/js/viewer/xray.js");
      const { areRulersEnabled } = await import("/js/viewer/rulers.js");
      return { edge: isEdgePickEnabled(), xray: isXrayEnabled(), rulers: areRulersEnabled() };
    });
    assert.deepEqual(beforeFitTools, { edge: true, xray: true, rulers: true });
    await page.evaluate(() => {
      [...document.querySelectorAll(".material-view-switch button")].find((b) => b.textContent.trim() === "Fit")?.click();
    });
    await page.waitForSelector(".material-wago-fit", { visible: true, timeout: 15000 });
    await settle(page, 450);
    await page.click('.wago-fit-pose button[data-pose="seated"]');
    await settle(page, 450);
    const fitOverlayState = await page.evaluate(async () => {
      const { isEdgePickEnabled } = await import("/js/viewer/edge-picker.js");
      const { isXrayEnabled } = await import("/js/viewer/xray.js");
      const { areRulersEnabled } = await import("/js/viewer/rulers.js");
      const edgeGroup = window.__hsm.scene.getObjectByName("edge-picker-all-edges");
      return {
        edgeEnabled: isEdgePickEnabled(),
        edgeVisible: !!edgeGroup?.visible,
        xrayEnabled: isXrayEnabled(),
        rulersEnabled: areRulersEnabled(),
        storedEdge: localStorage.getItem("step-edge-pick"),
      };
    });
    assert.deepEqual(fitOverlayState, {
      edgeEnabled: false,
      edgeVisible: false,
      xrayEnabled: false,
      rulersEnabled: false,
      storedEdge: "1",
    });
    await capture("07-wago-420-front-top-seated-clean");

    await page.evaluate(() => {
      [...document.querySelectorAll(".material-view-switch button")].find((b) => b.textContent.trim() === "3D")?.click();
    });
    await settle(page, 300);
    const restoredTools = await page.evaluate(async () => {
      const { isEdgePickEnabled } = await import("/js/viewer/edge-picker.js");
      const { isXrayEnabled } = await import("/js/viewer/xray.js");
      const { areRulersEnabled } = await import("/js/viewer/rulers.js");
      return { edge: isEdgePickEnabled(), xray: isXrayEnabled(), rulers: areRulersEnabled() };
    });
    assert.deepEqual(restoredTools, { edge: true, xray: true, rulers: true });

    assert.deepEqual(errors, [], `Browser errors: ${errors.join("; ")}`);
    await page.close();
  } finally {
    await closeBrowser(browser);
    await closeServer(server);
  }
});
