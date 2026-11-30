// Interactive physics simulation workspace mounted inside the material viewer's Sim mode.
import * as THREE from "three";
import { OrbitControls } from "three/addons/controls/OrbitControls.js";
import { state } from "./state.js";
import { materialHash, openMaterial } from "./material-nav.js";
import { materialIndex } from "/contracts/materials.js";
import { clamp, disposeObject3D, renderChartSvg } from "./sims/common.js";

const el = (tag, cls, text) => {
  const n = document.createElement(tag);
  if (cls) n.className = cls;
  if (text !== undefined) n.textContent = text;
  return n;
};

const MODULE_MAP = {
  "vk-hammer": "./sims/vk-hammer.js",
  "faucet-hammer": "./sims/faucet-hammer.js",
  "drop-carry": "./sims/drop-carry.js",
  "refill-chill": "./sims/refill-chill.js",
  "condensation": "./sims/condensation.js",
  "snap-strain": "./sims/snap-strain.js",
  "lid-watershed": "./sims/lid-watershed.js",
  "floor-drainage": "./sims/floor-drainage.js",
};

export function mountMaterialSim(wrapper, material, entries, catalog, initialOptions = {}) {
  const index = materialIndex(catalog);
  const host = el("section", "material-sim-view");
  host.setAttribute("aria-label", "Physics simulation");

  // Header
  const head = el("header", "sim-head");
  const titleGroup = el("div", "sim-title-group");
  const heading = el("h2", "", "");
  const subtitle = el("p", "sim-subtitle", "");
  titleGroup.append(heading, subtitle);
  const controlsRow = el("div", "sim-controls-row");
  const eventSelect = el("select", "sim-event-select");
  eventSelect.setAttribute("aria-label", "Simulation event");
  for (const entry of entries) eventSelect.add(new Option(entry.sim.title, entry.sim.id));
  eventSelect.hidden = entries.length <= 1;
  const scenarioSeg = el("div", "sim-seg");
  scenarioSeg.setAttribute("role", "group");
  scenarioSeg.setAttribute("aria-label", "Scenario");
  controlsRow.append(eventSelect, scenarioSeg);
  head.append(titleGroup, controlsRow);

  // Body: 3D stage + telemetry rail
  const body = el("div", "sim-body");
  const stage = el("div", "sim-stage");
  const hudTop = el("div", "sim-hud-top");
  const phaseBadge = el("div", "sim-badge");
  const badgeDot = el("span", "sim-badge-dot");
  const badgeText = el("span", "", "Ready");
  phaseBadge.append(badgeDot, badgeText);
  const camRow = el("div", "sim-cameras");
  camRow.setAttribute("role", "group");
  camRow.setAttribute("aria-label", "Camera view");
  hudTop.append(phaseBadge, camRow);
  const stageStatus = el("div", "sim-stage-status", "");
  stageStatus.setAttribute("role", "status");
  const legendBar = el("div", "sim-legend-bar");
  stage.append(hudTop, stageStatus, legendBar);

  // Right rail
  const rail = el("aside", "sim-rail");
  const kpiGrid = el("div", "sim-kpis");
  const chartBox = el("div", "sim-chart-box");
  const chartHead = el("div", "sim-chart-head");
  const chartTitle = el("strong", "", "");
  const chartLegend = el("div", "sim-chart-legend");
  chartHead.append(chartTitle, chartLegend);
  const chartSvg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
  chartSvg.setAttribute("viewBox", "0 0 320 112");
  chartSvg.setAttribute("preserveAspectRatio", "none");
  chartSvg.classList.add("sim-chart-svg");
  chartBox.append(chartHead, chartSvg);

  const noteBox = el("p", "sim-notes", "");

  const drawer = el("details", "sim-drawer");
  const drawerSum = el("summary", "", "Assumptions, inputs & linked parts");
  const drawerBody = el("div", "sim-drawer-body");
  const paramList = el("div", "sim-params");
  const factList = el("ul", "sim-facts");
  const partLinks = el("div", "sim-part-links");
  drawerBody.append(paramList, factList, partLinks);
  drawer.append(drawerSum, drawerBody);

  rail.append(kpiGrid, chartBox, noteBox, drawer);
  body.append(stage, rail);

  // Bottom playback / scrub bar
  const transport = el("div", "sim-transport");
  const playBtn = el("button", "sim-play-btn", "Pause");
  playBtn.type = "button";
  const scrubWrap = el("div", "sim-scrub-wrap");
  const scrub = el("input");
  scrub.type = "range"; scrub.min = "0"; scrub.max = "1000"; scrub.step = "1"; scrub.value = "0";
  scrub.setAttribute("aria-label", "Simulation time");
  const markerRow = el("div", "sim-markers");
  scrubWrap.append(scrub, markerRow);
  const timeReadout = el("span", "sim-time-readout", "0.0 ms");
  const speedBtn = el("button", "sim-aux-btn", "1×");
  speedBtn.type = "button"; speedBtn.title = "Cycle playback speed";
  const quickToggleHost = el("div", "sim-controls-row");
  const exagBtn = el("button", "sim-aux-btn", "Exaggerate");
  exagBtn.type = "button"; exagBtn.hidden = true;
  const resetCamBtn = el("button", "sim-aux-btn", "Reset view");
  resetCamBtn.type = "button";
  transport.append(playBtn, scrubWrap, timeReadout, speedBtn, quickToggleHost, exagBtn, resetCamBtn);

  host.append(head, body, transport);
  wrapper.append(host);

  // Shared WebGL renderer & OrbitControls for the Sim view
  const renderer = new THREE.WebGLRenderer({ antialias: true, alpha: true });
  renderer.setPixelRatio(Math.min(window.devicePixelRatio || 1, 2));
  renderer.localClippingEnabled = true;
  renderer.toneMapping = THREE.ACESFilmicToneMapping;
  renderer.toneMappingExposure = 1.05;
  const canvas = renderer.domElement;
  canvas.setAttribute("aria-label", "Interactive 3D physics simulation");
  stage.prepend(canvas);

  const scene = new THREE.Scene();
  const camera = new THREE.PerspectiveCamera(36, 1, 0.5, 4000);
  camera.up.set(0, 0, 1);
  const controls = new OrbitControls(camera, canvas);
  controls.enableDamping = true;
  controls.dampingFactor = 0.08;
  controls.minDistance = 20;
  controls.maxDistance = 2200;

  const hemi = new THREE.HemisphereLight(0xf4f8ff, 0x1a2c5a, 1.35);
  const keyLight = new THREE.DirectionalLight(0xffffff, 1.45);
  keyLight.position.set(220, -240, 320);
  const rimLight = new THREE.DirectionalLight(0x8bb8ff, 0.75);
  rimLight.position.set(-240, 220, 140);
  scene.add(hemi, keyLight, rimLight);

  let activeEntry = entries[0];
  let simRoot = null;
  let activeModule = null;
  let activeInstance = null;
  let activeScenario = null;
  let activeCameraKey = null;
  let paramValues = {};
  let solution = null;
  let progress = 0;
  let playing = true;
  let speedIdx = 1; // 0: 0.25x, 1: 1x, 2: 0.5x
  const SPEEDS = [
    { label: "0.25×", mult: 0.25 },
    { label: "1×", mult: 1.0 },
    { label: "0.5×", mult: 0.5 },
  ];
  let exaggerated = true;
  let loadController = null;
  let disposed = false;
  let rafId = 0;
  let lastTs = 0;
  let camAnim = null;

  function resize() {
    if (disposed) return;
    const rect = stage.getBoundingClientRect();
    if (!rect.width || !rect.height) return;
    renderer.setSize(rect.width, rect.height, false);
    camera.aspect = rect.width / rect.height;
    camera.updateProjectionMatrix();
  }
  const resizeObserver = new ResizeObserver(resize);
  resizeObserver.observe(stage);
  resize();

  function setCamera(preset, instant = false) {
    if (!preset) return;
    const up = preset.up || [0, 0, 1];
    camera.up.set(up[0], up[1], up[2]);
    const dstPos = new THREE.Vector3(...preset.pos);
    const dstTarget = new THREE.Vector3(...preset.target);
    if (instant) {
      camAnim = null;
      camera.position.copy(dstPos);
      controls.target.copy(dstTarget);
      controls.update();
      return;
    }
    camAnim = {
      t: 0,
      startPos: camera.position.clone(),
      startTarget: controls.target.clone(),
      dstPos,
      dstTarget,
    };
  }
  controls.addEventListener("start", () => { camAnim = null; });

  function updateHash() {
    if (!activeEntry) return;
    history.replaceState(history.state, "", "#" + materialHash(material.id, {
      view: "sim",
      simId: entries.length > 1 ? activeEntry.sim.id : null,
      simCase: activeScenario || null,
    }));
  }

  function renderPartLinks(sim) {
    partLinks.replaceChildren();
    for (const part of sim.parts) {
      const m = index.get(part.id);
      const chip = el("button", "sim-part-chip", m ? `${part.id} · ${m.description.split("·")[0].trim()}` : part.id);
      chip.type = "button";
      chip.title = part.role;
      if (part.id === material.id) chip.setAttribute("aria-current", "true");
      chip.addEventListener("click", () => {
        if (part.id === material.id) {
          const cam = activeInstance?.cameras?.find((c) => c.id === part.camera);
          if (cam) selectCamera(cam.id);
          return;
        }
        openMaterial(part.id, true, { view: "sim", simId: sim.id, simCase: activeScenario });
      });
      partLinks.append(chip);
    }
  }

  function renderLegend(items = []) {
    legendBar.replaceChildren();
    legendBar.hidden = !items.length;
    for (const item of items) {
      const span = el("span", "sim-legend-item");
      const sw = el("span", "sim-legend-swatch");
      sw.style.background = item.color;
      span.append(sw, document.createTextNode(item.label));
      legendBar.append(span);
    }
  }

  function renderFacts(facts = []) {
    factList.replaceChildren();
    for (const f of facts) {
      const li = el("li");
      const left = el("span");
      const tag = el("span", f.source === "repo" ? "sim-tag sim-tag-repo" : "sim-tag sim-tag-model", f.source === "repo" ? "Repo" : "Model");
      left.append(tag, document.createTextNode(f.label));
      const right = el("span", "", f.value);
      li.append(left, right);
      factList.append(li);
    }
  }

  function renderParams(defs = []) {
    paramList.replaceChildren();
    quickToggleHost.replaceChildren();
    for (const def of defs) {
      if (def.type === "toggle") {
        const makeBtn = (cls) => {
          const btn = el("button", cls, def.label);
          btn.type = "button";
          btn.setAttribute("aria-pressed", String(!!paramValues[def.id]));
          return btn;
        };
        const sync = () => {
          const on = !!paramValues[def.id];
          for (const b of buttons) b.setAttribute("aria-pressed", String(on));
          recompute();
        };
        const buttons = [];
        const drawerBtn = makeBtn("sim-aux-btn");
        buttons.push(drawerBtn);
        drawerBtn.addEventListener("click", () => { paramValues[def.id] = !paramValues[def.id]; sync(); });
        paramList.append(drawerBtn);
        if (def.quick) {
          const qBtn = makeBtn("sim-aux-btn");
          buttons.push(qBtn);
          qBtn.addEventListener("click", () => { paramValues[def.id] = !paramValues[def.id]; sync(); });
          quickToggleHost.append(qBtn);
        }
        continue;
      }
      if (def.type === "select") {
        const row = el("label", "sim-param");
        const top = el("span", "sim-param-top");
        top.append(document.createTextNode(def.label));
        const select = el("select", "sim-param-select");
        for (const opt of def.options || []) select.add(new Option(opt.label, opt.value));
        select.value = String(paramValues[def.id] ?? "");
        select.addEventListener("change", () => {
          paramValues[def.id] = select.value;
          recompute();
        });
        row.append(top, select);
        paramList.append(row);
        continue;
      }
      const row = el("label", "sim-param");
      const top = el("span", "sim-param-top");
      const valText = el("strong", "", def.format ? def.format(paramValues[def.id]) : String(paramValues[def.id]));
      top.append(document.createTextNode(def.label), valText);
      const input = el("input");
      input.type = "range";
      input.min = String(def.min); input.max = String(def.max); input.step = String(def.step);
      input.value = String(paramValues[def.id]);
      input.addEventListener("input", () => {
        const num = Number(input.value);
        paramValues[def.id] = num;
        valText.textContent = def.format ? def.format(num) : String(num);
        recompute();
      });
      row.append(top, input);
      paramList.append(row);
    }
  }

  function renderMarkers(markers = []) {
    markerRow.replaceChildren();
    for (const mk of markers) {
      const btn = el("button", "sim-marker-btn", mk.label);
      btn.type = "button";
      btn.addEventListener("click", () => {
        playing = false;
        playBtn.textContent = "Play";
        progress = clamp(mk.progress, 0, 1);
        scrub.value = String(Math.round(progress * 1000));
        applyFrame();
      });
      markerRow.append(btn);
    }
  }

  function selectCamera(camId, instant = false) {
    if (!activeInstance) return;
    const cam = activeInstance.cameras.find((c) => c.id === camId) || activeInstance.cameras[0];
    if (!cam) return;
    activeCameraKey = cam.id;
    for (const btn of camRow.children) {
      btn.setAttribute("aria-pressed", String(btn.dataset.cam === cam.id));
    }
    setCamera(cam, instant);
  }

  function recompute() {
    if (!activeInstance) return;
    solution = activeInstance.solve(activeScenario, paramValues);
    renderLegend(solution.legend || activeInstance.legend || []);
    renderFacts(solution.facts || activeInstance.facts || []);
    renderMarkers(solution.markers || []);
    chartTitle.textContent = solution.chart?.title || "Response";
    chartLegend.replaceChildren();
    for (const s of solution.chart?.series || []) {
      const k = el("span", "sim-chart-key");
      const sw = el("i"); sw.style.background = s.color;
      k.append(sw, document.createTextNode(s.label));
      chartLegend.append(k);
    }
    if (solution.defaultProgress !== undefined && !playing && progress === 0) {
      progress = solution.defaultProgress;
      scrub.value = String(Math.round(progress * 1000));
    }
    applyFrame();
  }

  function applyFrame() {
    if (!activeInstance || !solution) return;
    const frame = activeInstance.update(solution, progress, { exaggerated });
    if (frame?.phase) {
      badgeText.textContent = frame.phase.label;
      phaseBadge.dataset.tone = frame.phase.tone || "";
    }
    if (frame?.timeLabel !== undefined) timeReadout.textContent = frame.timeLabel;
    if (frame?.note !== undefined) noteBox.innerHTML = frame.note;
    if (frame?.kpis) {
      if (kpiGrid.children.length !== frame.kpis.length) {
        kpiGrid.replaceChildren();
        for (const k of frame.kpis) {
          const box = el("div", "sim-kpi");
          box.append(el("span", "sim-kpi-label", k.label), el("span", "sim-kpi-val", k.value), el("span", "sim-kpi-sub", k.sub || ""));
          kpiGrid.append(box);
        }
      }
      frame.kpis.forEach((k, i) => {
        const box = kpiGrid.children[i];
        box.dataset.tone = k.tone || "";
        box.children[0].textContent = k.label;
        box.children[1].textContent = k.value;
        box.children[2].textContent = k.sub || "";
      });
    }
    renderChartSvg(chartSvg, solution.chart, progress);
  }

  async function loadEntry(entry, { scenario = null, camera: camOverride = null } = {}) {
    loadController?.abort();
    const ctrl = new AbortController();
    loadController = ctrl;

    activeEntry = entry;
    eventSelect.value = entry.sim.id;
    heading.textContent = entry.sim.title;
    subtitle.textContent = `${material.id} (${entry.binding.role}) — ${entry.sim.summary}`;
    stageStatus.textContent = entry.sim.kind === "mesh" ? "Loading published CAD geometry…" : "Building 3D simulation…";
    host.dataset.ready = "false";

    if (simRoot) {
      scene.remove(simRoot);
      disposeObject3D(simRoot);
      simRoot = null;
    }
    activeInstance?.dispose?.();
    activeInstance = null;
    solution = null;

    try {
      const version = state.codeVersion ? `?v=${encodeURIComponent(state.codeVersion)}` : "";
      const mod = await import(`${MODULE_MAP[entry.sim.id]}${version}`);
      if (ctrl.signal.aborted || disposed) return;
      activeModule = mod;
      const root = new THREE.Group();
      const instance = await mod.createSim(root, { signal: ctrl.signal, materialId: material.id });
      if (ctrl.signal.aborted || disposed) {
        disposeObject3D(root);
        instance?.dispose?.();
        return;
      }
      simRoot = root;
      scene.add(simRoot);
      activeInstance = instance;

      // Initialize parameters & apply scenario-specific defaults when declared
      paramValues = {};
      for (const p of instance.params || []) paramValues[p.id] = p.value !== undefined ? p.value : p.default;

      // Scenarios
      scenarioSeg.replaceChildren();
      const wantedScen = scenario || entry.binding.scenario || instance.scenarios[0].id;
      activeScenario = instance.scenarios.some((s) => s.id === wantedScen) ? wantedScen : instance.scenarios[0].id;
      const applyScenarioDefaults = (scId) => {
        const scObj = instance.scenarios.find((s) => s.id === scId);
        if (scObj?.defaults) Object.assign(paramValues, scObj.defaults);
        renderParams(instance.params || []);
      };
      applyScenarioDefaults(activeScenario);
      for (const sc of instance.scenarios) {
        const btn = el("button", "", sc.label);
        btn.type = "button";
        btn.dataset.scenario = sc.id;
        btn.setAttribute("aria-pressed", String(sc.id === activeScenario));
        btn.addEventListener("click", () => {
          activeScenario = sc.id;
          for (const b of scenarioSeg.children) b.setAttribute("aria-pressed", String(b.dataset.scenario === sc.id));
          applyScenarioDefaults(sc.id);
          progress = 0;
          scrub.value = "0";
          recompute();
          updateHash();
        });
        scenarioSeg.append(btn);
      }

      // Cameras
      camRow.replaceChildren();
      for (const cam of instance.cameras || []) {
        const btn = el("button", "sim-cam-btn", cam.label);
        btn.type = "button";
        btn.dataset.cam = cam.id;
        btn.addEventListener("click", () => selectCamera(cam.id, false));
        camRow.append(btn);
      }
      selectCamera(camOverride || entry.binding.camera || instance.cameras?.[0]?.id, true);

      // Exaggeration toggle
      if (instance.exaggerationLabel) {
        exagBtn.hidden = false;
        exaggerated = true;
        exagBtn.textContent = instance.exaggerationLabel;
        exagBtn.setAttribute("aria-pressed", "true");
      } else {
        exagBtn.hidden = true;
      }

      renderPartLinks(entry.sim);
      progress = 0;
      scrub.value = "0";
      playing = true;
      playBtn.textContent = "Pause";
      stageStatus.textContent = "";
      recompute();
      updateHash();
      host.dataset.ready = "true";
      host.dataset.sim = entry.sim.id;
    } catch (error) {
      if (ctrl.signal.aborted || disposed) return;
      stageStatus.textContent = "Simulation could not load. Check network or switch back to 3D.";
      console.warn("Sim load:", error);
    }
  }

  // Click-to-scrub on the chart SVG
  let chartDragging = false;
  function scrubFromChart(ev) {
    const rect = chartSvg.getBoundingClientRect();
    const frac = clamp((ev.clientX - rect.left - rect.width * (36 / 320)) / (rect.width * ((320 - 44) / 320)), 0, 1);
    playing = false;
    playBtn.textContent = "Play";
    progress = frac;
    scrub.value = String(Math.round(progress * 1000));
    applyFrame();
  }
  chartSvg.addEventListener("pointerdown", (ev) => { chartDragging = true; chartSvg.setPointerCapture(ev.pointerId); scrubFromChart(ev); });
  chartSvg.addEventListener("pointermove", (ev) => { if (chartDragging) scrubFromChart(ev); });
  chartSvg.addEventListener("pointerup", () => { chartDragging = false; });

  eventSelect.addEventListener("change", () => {
    const next = entries.find((e) => e.sim.id === eventSelect.value);
    if (next) loadEntry(next);
  });
  playBtn.addEventListener("click", () => {
    playing = !playing;
    playBtn.textContent = playing ? "Pause" : "Play";
  });
  scrub.addEventListener("input", () => {
    playing = false;
    playBtn.textContent = "Play";
    progress = Number(scrub.value) / 1000;
    applyFrame();
  });
  speedBtn.addEventListener("click", () => {
    speedIdx = (speedIdx + 1) % SPEEDS.length;
    speedBtn.textContent = SPEEDS[speedIdx].label;
  });
  exagBtn.addEventListener("click", () => {
    exaggerated = !exaggerated;
    exagBtn.setAttribute("aria-pressed", String(exaggerated));
    applyFrame();
  });
  resetCamBtn.addEventListener("click", () => selectCamera(activeCameraKey, false));

  function tick(ts) {
    if (disposed) return;
    rafId = requestAnimationFrame(tick);
    const dt = lastTs ? Math.min(0.05, (ts - lastTs) / 1000) : 0;
    lastTs = ts;
    if (playing && activeInstance && solution) {
      const cycleSec = solution.cycleSec || activeInstance.cycleSec || 5.5;
      progress = (progress + (dt * SPEEDS[speedIdx].mult) / cycleSec) % 1;
      scrub.value = String(Math.round(progress * 1000));
      applyFrame();
    }
    if (camAnim) {
      camAnim.t = Math.min(1, camAnim.t + dt * 3.2);
      const e = 1 - Math.pow(1 - camAnim.t, 3);
      camera.position.lerpVectors(camAnim.startPos, camAnim.dstPos, e);
      controls.target.lerpVectors(camAnim.startTarget, camAnim.dstTarget, e);
      if (camAnim.t >= 1) camAnim = null;
    }
    controls.update();
    renderer.render(scene, camera);
  }
  rafId = requestAnimationFrame(tick);

  function go(options = {}) {
    const wantedSim = options.simId ? entries.find((e) => e.sim.id === options.simId) : activeEntry;
    if (!wantedSim) return;
    if (wantedSim.sim.id !== activeEntry?.sim.id || !activeInstance) {
      loadEntry(wantedSim, { scenario: options.simCase || null });
    } else if (options.simCase && activeInstance.scenarios.some((s) => s.id === options.simCase)) {
      activeScenario = options.simCase;
      for (const b of scenarioSeg.children) b.setAttribute("aria-pressed", String(b.dataset.scenario === activeScenario));
      progress = 0; scrub.value = "0";
      recompute();
      updateHash();
    }
  }

  const startEntry = (initialOptions.simId && entries.find((e) => e.sim.id === initialOptions.simId)) || entries[0];
  loadEntry(startEntry, { scenario: initialOptions.simCase || null });

  return {
    go,
    dispose() {
      disposed = true;
      cancelAnimationFrame(rafId);
      loadController?.abort();
      resizeObserver.disconnect();
      controls.dispose();
      if (simRoot) {
        scene.remove(simRoot);
        disposeObject3D(simRoot);
      }
      activeInstance?.dispose?.();
      renderer.dispose();
      host.remove();
    },
  };
}
