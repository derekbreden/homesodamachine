/**
 * Home Soda Machine Companion — Interactive Showcase Runtime (Zero-Bundler ESM)
 *
 * 1. Three.js 0.181.1 AgX Softbox 3D CAD Studio loading real exported .glb scenes
 *    with crisp static Cycles hero fallback if WebGL is unavailable.
 * 2. Open-Book $15/mo Unit Economics & Household Savings Calculator reconciled
 *    to $0.01 (ROUND_HALF_UP) against companion/business/verify_economics.py.
 * 3. Full-resolution image lightbox for hero renders, contact sheets, and diagrams.
 */

const STUDIO_MODELS = {
  sinkside: {
    title: "Sink-Side w/ Touch-Flo",
    glb: "/assets/cad/companion-sinkside-touchflo.glb",
    fallback: "/assets/hero/hero-sinkside-kitchen.png",
    desc: "\u221268.8\u00b0 turret yaw, 190.9 mm reach, +15.6 mm min clearance; twin 0.90 m/s laminar flavor jets converge 14.7 mm from Touch-Flo\u2019s 40\u00b0 carbonated stream at pint rim.",
    cameraDir: [0.42, 0.30, 0.86],
    distScale: 1.32,
  },
  standalone: {
    title: "Standalone Scale Tray",
    glb: "/assets/cad/companion-standalone.glb",
    fallback: "/assets/hero/hero-standalone-counter.png",
    desc: "Magnetic 35 mm scale stack (TAL220B + potted NAU7802 80 SPS) with 181.0 mm clear vertical cup height (+7.0 mm over Derek\u2019s 174 mm 20 oz Yeti) and dishwasher-safe 40A silicone basin.",
    cameraDir: [0.56, 0.34, 0.76],
    distScale: 1.28,
  },
  swap: {
    title: "25\u00b0 Upright Bottle Swap",
    glb: "/assets/cad/companion-bottle-swap.glb",
    fallback: "/assets/hero/hero-bottle-swap.png",
    desc: "Bay A tilted 25\u00b0 forward (+13.6 mm above tray), captive dock head unlocked 90\u00b0 and raised +190 mm on its 2-stage rail (+53.1 mm clear under 17\u2033 light rails, 0.0000 mm\u00b3 sweep overlap).",
    cameraDir: [0.62, 0.30, 0.72],
    distScale: 1.36,
  },
  cutaway: {
    title: "Internal Cutaway",
    glb: "/assets/cad/companion-cutaway.glb",
    fallback: "/assets/hero/hero-cutaway-studio.png",
    desc: "4.76 mm A36 steel ballast (4.17 kg empty), upright Gen-1/Gen-2 bottle bays, Kamoer KPHM600 peristaltic pumps, dual baffled IMX708 cameras, and 0 dBA passive rear CM4 chimney.",
    cameraDir: [0.76, 0.30, 0.58],
    distScale: 1.32,
  },
};

/* ============================================================================
   1. OPEN-BOOK UNIT ECONOMICS CALCULATOR (Exact verify_economics.py Math)
   ============================================================================ */

const PROVIDERS = {
  gemini: {
    name: "Measured Gemini",
    costPerPour: 0.00312,
    note: "Measured across 60 live Gemini runs (Dec 12, 2026) with 0.0% FPR (0/21) \u2014 5.9\u00d7 below our 2027 planning budget.",
  },
  openai: {
    name: "Measured OpenAI",
    costPerPour: 0.01402,
    note: "Measured across 20 live OpenAI runs (20/20 pass, 0.12% clear MAPE, 0.0% FPR) at 2027 projected rates ($0.00991 @ 2026 pub).",
  },
  budget2027: {
    name: "Conservative 2027",
    costPerPour: 0.01850,
    note: "Locked ARCHITECTURE.md \u00a76.3 conservative planning budget (dual-cam HDR streaming mix) \u2014 53.3% margin at 180 pours/mo.",
  },
};

// Exact half-up cent rounding matching Python Decimal ROUND_HALF_UP
function roundHalfUp2(val) {
  const scaled = Math.floor(Math.abs(val) * 100 + 0.5 + 1e-9) / 100;
  return val < 0 ? -scaled : scaled;
}

function roundHalfUp1(val) {
  const scaled = Math.floor(Math.abs(val) * 10 + 0.5 + 1e-9) / 10;
  return val < 0 ? -scaled : scaled;
}

function fmtMoney(val, signed = false) {
  const q = roundHalfUp2(val);
  const absStr = Math.abs(q).toLocaleString("en-US", { minimumFractionDigits: 2, maximumFractionDigits: 2 });
  if (signed) return `${q >= 0 ? "+" : "\u2212"}$${absStr}`;
  return q < 0 ? `\u2212$${absStr}` : `$${absStr}`;
}

function initCalculator() {
  const slider = document.getElementById("calc-daily");
  const readout = document.getElementById("calc-daily-readout");
  const presetBtns = [...document.querySelectorAll(".preset-chip")];
  const providerBtns = [...document.querySelectorAll("[data-provider]")];
  const billingBtns = [...document.querySelectorAll("[data-billing]")];

  const state = {
    daily: 6,
    provider: "gemini",
    billing: "monthly",
  };

  function update() {
    const poursMo = state.daily * 30;
    const isAnnual = state.billing === "annual";
    const prov = PROVIDERS[state.provider];

    // --- Customer Savings vs. $0.70 Target 12-pack cans ---
    const cansMo = roundHalfUp2(0.70 * poursMo);
    const concMo = roundHalfUp2((7.99 / 24) * poursMo);
    const co2Mo = roundHalfUp2((5.20 * poursMo) / 180);
    const magicMo = isAnnual ? 12.50 : 15.00;
    const compTotalMo = roundHalfUp2(concMo + co2Mo + magicMo);
    const saveMo = roundHalfUp2(cansMo - compTotalMo);
    const saveYr = roundHalfUp2(saveMo * 12);
    const saveOfflineMo = roundHalfUp2(cansMo - roundHalfUp2(concMo + co2Mo));

    // --- Home Soda Machine Open-Book Monthly Magic Gross Margin ---
    const revMo = magicMo;
    const stripeMo = isAnnual
      ? roundHalfUp2((150.00 * 0.036 + 0.30) / 12) // $0.48
      : roundHalfUp2(15.00 * 0.036 + 0.30);         // $0.84
    const infraMo = roundHalfUp2(0.35 + 0.0005 * poursMo);
    const supportMo = 1.00;
    const coverageMo = 1.40;
    const aiMo = roundHalfUp2(prov.costPerPour * poursMo);
    const totalCogsMo = roundHalfUp2(stripeMo + infraMo + supportMo + coverageMo + aiMo);
    const netMo = roundHalfUp2(revMo - totalCogsMo);
    const gmPct = roundHalfUp1((netMo / revMo) * 100);

    // Update controls text
    readout.textContent = `${state.daily} ${state.daily === 1 ? "soda" : "sodas"}/day \u00b7 ${poursMo} pours/mo`;
    for (const btn of presetBtns) {
      btn.classList.toggle("is-active", Number(btn.dataset.daily) === state.daily);
    }

    // Customer panel outputs
    const saveMoEl = document.getElementById("out-save-mo");
    saveMoEl.textContent = `${fmtMoney(saveMo, true)}/mo`;
    saveMoEl.style.color = saveMo >= 0 ? "var(--ok)" : "var(--warn)";
    document.getElementById("out-save-yr").textContent =
      saveMo >= 0
        ? `${fmtMoney(saveYr, true)} / year net savings after Magic`
        : `${fmtMoney(saveYr, true)} / year net difference (offline saves ${fmtMoney(saveOfflineMo * 12, true)}/yr)`;

    document.getElementById("out-cans-count").textContent = String(poursMo);
    document.getElementById("out-cans-mo").textContent = `${fmtMoney(cansMo)}/mo`;
    document.getElementById("out-conc-mo").textContent = `\u2212${fmtMoney(concMo)}/mo`;
    document.getElementById("out-co2-mo").textContent = `\u2212${fmtMoney(co2Mo)}/mo`;
    document.getElementById("out-magic-label").textContent = isAnnual
      ? "Magic AI subscription ($150/yr amortized)"
      : "Magic AI subscription (Stripe monthly)";
    document.getElementById("out-magic-mo").textContent = `\u2212${fmtMoney(magicMo)}/mo`;
    document.getElementById("out-comp-mo").textContent = `${fmtMoney(compTotalMo)}/mo`;

    document.getElementById("out-payback-scale").textContent =
      saveMo > 0 ? `${roundHalfUp1(699 / saveMo).toFixed(1)} mo` : "Offline $0/mo";
    document.getElementById("out-payback-founder").textContent =
      saveMo > 0 ? `${roundHalfUp1(949 / saveMo).toFixed(1)} mo` : "Offline $0/mo";
    document.getElementById("out-save-offline").textContent = `${fmtMoney(saveOfflineMo, true)}/mo`;

    // Margin panel outputs
    const gmEl = document.getElementById("out-gm-pct");
    gmEl.textContent = `${gmPct.toFixed(1)}%`;
    gmEl.style.color = netMo >= 0 ? "var(--brand-navy)" : "var(--warn)";
    document.getElementById("out-net-mo").textContent =
      `${fmtMoney(netMo, true)} / mo net profit on ${fmtMoney(revMo)} revenue`;

    document.getElementById("out-stripe-label").textContent = isAnnual
      ? "Stripe annual billing (($150 \u00d7 3.6% + $0.30) \u00f7 12)"
      : "Stripe web billing (3.6% + $0.30)";
    document.getElementById("out-stripe-mo").textContent = fmtMoney(stripeMo);
    document.getElementById("out-infra-mo").textContent = fmtMoney(infraMo);
    document.getElementById("out-ai-label").textContent =
      `Dual-cam AI inference (${prov.name} \u00d7 ${poursMo})`;
    document.getElementById("out-ai-mo").textContent = fmtMoney(aiMo);
    document.getElementById("out-cogs-mo").textContent = `${fmtMoney(totalCogsMo)} / mo`;

    const noteEl = document.getElementById("out-provider-note");
    noteEl.innerHTML = `${prov.note} <a href="/docs/economics">Full unit-economics ledger &rarr;</a>`;

    // Update stacked visual bar widths
    const pctOf = (v) => `${Math.max(0, Math.min(100, (v / revMo) * 100)).toFixed(2)}%`;
    document.getElementById("bar-stripe").style.width = pctOf(stripeMo);
    document.getElementById("bar-fixed").style.width = pctOf(infraMo + supportMo + coverageMo);
    document.getElementById("bar-ai").style.width = pctOf(aiMo);
    document.getElementById("bar-profit").style.width = pctOf(Math.max(0, netMo));
  }

  slider.addEventListener("input", () => {
    state.daily = Number.parseInt(slider.value, 10) || 6;
    update();
  });

  for (const btn of presetBtns) {
    btn.addEventListener("click", () => {
      state.daily = Number(btn.dataset.daily);
      slider.value = String(state.daily);
      update();
    });
  }

  for (const btn of providerBtns) {
    btn.addEventListener("click", () => {
      state.provider = btn.dataset.provider;
      for (const b of providerBtns) b.classList.toggle("is-active", b === btn);
      update();
    });
  }

  for (const btn of billingBtns) {
    btn.addEventListener("click", () => {
      state.billing = btn.dataset.billing;
      for (const b of billingBtns) b.classList.toggle("is-active", b === btn);
      update();
    });
  }

  update();
}

/* ============================================================================
   2. FULL-RESOLUTION IMAGE LIGHTBOX
   ============================================================================ */

function initLightbox() {
  const dialog = document.getElementById("lightbox");
  const img = document.getElementById("lightbox-img");
  const caption = document.getElementById("lightbox-caption");
  const closeBtn = document.getElementById("lightbox-close");
  if (!dialog) return;

  for (const trigger of document.querySelectorAll(".zoom-trigger")) {
    trigger.addEventListener("click", () => {
      const src = trigger.dataset.zoomSrc;
      if (!src) return;
      img.src = src;
      img.alt = trigger.querySelector("img")?.alt || "";
      caption.textContent = trigger.dataset.zoomCaption || "";
      dialog.showModal();
    });
  }

  closeBtn.addEventListener("click", () => dialog.close());
  dialog.addEventListener("click", (e) => {
    if (e.target === dialog) dialog.close();
  });
}

/* ============================================================================
   3. INTERACTIVE THREE.JS 0.181.1 CAD STUDIO (Softbox AgX + Static Fallback)
   ============================================================================ */

function updateStudioMetadata(key) {
  const spec = STUDIO_MODELS[key];
  if (!spec) return;
  document.getElementById("studio-mode-title").textContent = spec.title;
  document.getElementById("studio-mode-desc").textContent = spec.desc;
  const dl = document.getElementById("studio-glb-download");
  dl.href = spec.glb;
  dl.download = spec.glb.split("/").pop();
  const fallback = document.getElementById("studio-fallback");
  if (fallback) fallback.src = spec.fallback;
}

async function initStudio3D() {
  const root = document.querySelector("[data-studio-root]");
  const stage = document.getElementById("studio-stage");
  const statusEl = document.getElementById("studio-status");
  const resetBtn = document.getElementById("studio-reset");
  const spinBtn = document.getElementById("studio-spin");
  const tabs = [...document.querySelectorAll(".studio-tab")];

  let activeKey = "sinkside";
  const setStatus = (msg) => {
    if (statusEl) statusEl.textContent = msg;
  };

  // Wire tab fallback behavior immediately so tabs always work even without WebGL
  let onSelectModel = (key) => {
    activeKey = key;
    for (const t of tabs) {
      const active = t.dataset.modelKey === key;
      t.classList.toggle("is-active", active);
      t.setAttribute("aria-selected", active ? "true" : "false");
    }
    updateStudioMetadata(key);
  };

  for (const tab of tabs) {
    tab.addEventListener("click", () => onSelectModel(tab.dataset.modelKey));
  }

  // Test WebGL availability gracefully before loading Three.js
  let glAvailable = false;
  try {
    const probe = document.createElement("canvas");
    const ctx = probe.getContext("webgl2") || probe.getContext("webgl");
    glAvailable = Boolean(ctx);
  } catch {
    glAvailable = false;
  }

  if (!glAvailable) {
    root.dataset.state = "fallback";
    setStatus("Static Cycles Hero Fallback (WebGL unavailable)");
    resetBtn.disabled = true;
    spinBtn.disabled = true;
    window.__companion3dReady = true;
    return;
  }

  let THREE, OrbitControls, GLTFLoader, RoomEnvironment, RectAreaLightUniformsLib;
  try {
    [
      THREE,
      { OrbitControls },
      { GLTFLoader },
      { RoomEnvironment },
      { RectAreaLightUniformsLib },
    ] = await Promise.all([
      import("three"),
      import("three/addons/controls/OrbitControls.js"),
      import("three/addons/loaders/GLTFLoader.js"),
      import("three/addons/environments/RoomEnvironment.js"),
      import("three/addons/lights/RectAreaLightUniformsLib.js"),
    ]);
  } catch {
    root.dataset.state = "fallback";
    setStatus("Static Cycles Hero Fallback (3D CDN offline)");
    resetBtn.disabled = true;
    spinBtn.disabled = true;
    window.__companion3dReady = true;
    return;
  }

  let renderer;
  try {
    renderer = new THREE.WebGLRenderer({
      antialias: true,
      alpha: true,
      preserveDrawingBuffer: true,
      powerPreference: "high-performance",
    });
  } catch {
    root.dataset.state = "fallback";
    setStatus("Static Cycles Hero Fallback (WebGL context unavailable)");
    resetBtn.disabled = true;
    spinBtn.disabled = true;
    window.__companion3dReady = true;
    return;
  }

  renderer.outputColorSpace = THREE.SRGBColorSpace;
  renderer.toneMapping = THREE.AgXToneMapping;
  renderer.toneMappingExposure = 1.02;
  renderer.shadowMap.enabled = true;
  renderer.shadowMap.type = THREE.PCFSoftShadowMap;
  renderer.setClearColor(0x000000, 0);
  stage.appendChild(renderer.domElement);

  RectAreaLightUniformsLib.init();

  const scene = new THREE.Scene();

  // Subtle PMREM studio reflections so 316L stainless, PET-GF15 flutes, and glass read crisply
  const pmrem = new THREE.PMREMGenerator(renderer);
  const envRT = pmrem.fromScene(new RoomEnvironment(), 0.04);
  scene.environment = envRT.texture;
  scene.environmentIntensity = 0.52;
  pmrem.dispose();

  // Infinite seamless shadow catcher over the architectural studio cyclorama backdrop
  const floorGeo = new THREE.PlaneGeometry(8, 8);
  const floorMat = new THREE.ShadowMaterial({
    opacity: 0.22,
    color: 0x0d2266,
  });
  const floor = new THREE.Mesh(floorGeo, floorMat);
  floor.rotation.x = -Math.PI / 2;
  floor.position.y = -0.0005;
  floor.receiveShadow = true;
  scene.add(floor);

  // Softbox RectAreaLight studio rig (modeled after web/public/pretty/studio.js)
  const keySoft = new THREE.RectAreaLight(0xfffcf7, 3.8, 1.4, 1.1);
  keySoft.position.set(0.62, 1.05, 0.92);
  keySoft.lookAt(0, 0.14, 0);
  scene.add(keySoft);

  const fillSoft = new THREE.RectAreaLight(0xdce6ff, 1.8, 1.4, 1.0);
  fillSoft.position.set(-0.92, 0.68, 0.52);
  fillSoft.lookAt(0, 0.14, 0);
  scene.add(fillSoft);

  const rimSoft = new THREE.RectAreaLight(0xffffff, 2.8, 1.2, 0.85);
  rimSoft.position.set(-0.22, 0.85, -0.95);
  rimSoft.lookAt(0, 0.16, 0);
  scene.add(rimSoft);

  // Key shadow caster + gentle sky/counter bounce
  const keyDir = new THREE.DirectionalLight(0xffffff, 1.45);
  keyDir.position.set(0.75, 1.45, 0.95);
  keyDir.castShadow = true;
  keyDir.shadow.mapSize.set(2048, 2048);
  keyDir.shadow.camera.near = 0.1;
  keyDir.shadow.camera.far = 4.5;
  Object.assign(keyDir.shadow.camera, { left: -0.55, right: 0.55, top: 0.55, bottom: -0.55 });
  keyDir.shadow.bias = -0.0003;
  keyDir.shadow.normalBias = 0.005;
  keyDir.shadow.radius = 4;
  scene.add(keyDir);

  const hemi = new THREE.HemisphereLight(0xf3f7ff, 0x9aa9c4, 0.42);
  scene.add(hemi);

  const camera = new THREE.PerspectiveCamera(34, 16 / 9, 0.01, 20);
  const controls = new OrbitControls(camera, renderer.domElement);
  controls.enableDamping = true;
  controls.dampingFactor = 0.1;
  controls.rotateSpeed = 0.72;
  controls.zoomSpeed = 0.9;
  controls.minDistance = 0.18;
  controls.maxDistance = 2.4;
  controls.maxPolarAngle = Math.PI / 2 - 0.02;

  const modelRoot = new THREE.Group();
  scene.add(modelRoot);

  const loader = new GLTFLoader();
  const cache = new Map();
  let loadSeq = 0;
  let homePos = new THREE.Vector3(0.45, 0.34, 0.82);
  let homeTarget = new THREE.Vector3(0, 0.14, 0);
  let autoSpin = false;

  function tuneCadMaterial(mesh) {
    const name = (mesh.name || "").toLowerCase();
    const mat = mesh.material;
    if (!mat || !mat.isMeshStandardMaterial) return;

    // Exported glTF leaves roughness unspecified (defaults to 1.0); calibrate per physical material
    if (name.includes("grate") || name.includes("ballast") || name.includes("motor") || name.includes("pogo") || name.includes("load-cell") || name.includes("tal220")) {
      mat.metalness = Math.max(mat.metalness, 0.78);
      mat.roughness = 0.30;
    } else if (name.includes("bottle") || name.includes("glass") || name.includes("display") || name.includes("lens") || name.includes("stream")) {
      mat.roughness = 0.22;
      mat.metalness = 0.04;
    } else if (name.includes("shutter") || name.includes("orange")) {
      mat.roughness = 0.42;
      mat.metalness = 0.0;
    } else if (name.includes("pcb") || name.includes("cm4") || name.includes("board")) {
      mat.roughness = 0.48;
      mat.metalness = 0.12;
    } else {
      // Polymaker Fiberon PET-GF15 Matte Black — deep graphite matte with satin flute catchlights
      mat.roughness = 0.56;
      mat.metalness = 0.05;
      if (mat.color && mat.color.r < 0.05 && mat.color.g < 0.05 && mat.color.b < 0.06) {
        mat.color.setRGB(0.024, 0.025, 0.029);
      }
    }
    mat.needsUpdate = true;
  }

  function frameObject(obj, spec) {
    const box = new THREE.Box3().setFromObject(obj);
    const size = box.getSize(new THREE.Vector3());
    const center = box.getCenter(new THREE.Vector3());
    const radius = Math.max(size.length() * 0.5, 0.12);

    const dir = new THREE.Vector3(...spec.cameraDir).normalize();
    const fovRad = THREE.MathUtils.degToRad(camera.fov);
    const dist = (radius / Math.sin(fovRad / 2)) * (spec.distScale || 1.55) * 0.72;

    homeTarget.copy(center);
    homePos.copy(center).addScaledVector(dir, dist);
    camera.position.copy(homePos);
    controls.target.copy(homeTarget);
    controls.update();
  }

  function resize() {
    const rect = stage.getBoundingClientRect();
    if (rect.width < 1 || rect.height < 1) return;
    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    renderer.setPixelRatio(dpr);
    renderer.setSize(rect.width, rect.height, false);
    camera.aspect = rect.width / rect.height;
    camera.updateProjectionMatrix();
    renderer.render(scene, camera);
  }

  const ro = new ResizeObserver(resize);
  ro.observe(stage);

  async function showModel(key) {
    activeKey = key;
    const spec = STUDIO_MODELS[key];
    if (!spec) return;

    for (const t of tabs) {
      const active = t.dataset.modelKey === key;
      t.classList.toggle("is-active", active);
      t.setAttribute("aria-selected", active ? "true" : "false");
    }
    updateStudioMetadata(key);

    const seq = ++loadSeq;
    setStatus(`Loading ${spec.title}\u2026`);

    let wrapper = cache.get(key);
    if (!wrapper) {
      try {
        const gltf = await loader.loadAsync(spec.glb);
        wrapper = new THREE.Group();
        const inner = gltf.scene;
        // Companion CAD GLBs are Z-up in millimeters -> convert to Y-up in meters
        inner.rotation.x = -Math.PI / 2;
        inner.scale.setScalar(0.001);
        inner.traverse((child) => {
          if (child.isMesh) {
            child.castShadow = true;
            child.receiveShadow = true;
            tuneCadMaterial(child);
          }
        });
        inner.updateMatrixWorld(true);
        const box = new THREE.Box3().setFromObject(inner);
        const c = box.getCenter(new THREE.Vector3());
        inner.position.set(-c.x, -box.min.y, -c.z);
        wrapper.add(inner);
        cache.set(key, wrapper);
      } catch {
        if (seq !== loadSeq) return;
        root.dataset.state = "fallback";
        setStatus("Static Cycles Hero Fallback (GLB load failed)");
        window.__companion3dReady = true;
        return;
      }
    }

    if (seq !== loadSeq) return;
    modelRoot.clear();
    modelRoot.rotation.set(0, 0, 0);
    modelRoot.add(wrapper);
    frameObject(wrapper, spec);
    resize();
    renderer.render(scene, camera);
    root.dataset.state = "ready";
    setStatus(`Live 3D CAD \u00b7 ${spec.title} (Three.js 0.181.1 AgX)`);
    window.__companion3dReady = true;
    window.__companionActiveModel = key;
  }

  onSelectModel = (key) => {
    void showModel(key);
  };

  resetBtn.addEventListener("click", () => {
    modelRoot.rotation.set(0, 0, 0);
    camera.position.copy(homePos);
    controls.target.copy(homeTarget);
    controls.update();
    renderer.render(scene, camera);
  });

  spinBtn.addEventListener("click", () => {
    autoSpin = !autoSpin;
    spinBtn.setAttribute("aria-pressed", autoSpin ? "true" : "false");
    spinBtn.textContent = autoSpin ? "Turntable: On" : "Turntable: Off";
  });

  // Render loop
  let lastTime = performance.now();
  function animate(now) {
    requestAnimationFrame(animate);
    const dt = Math.min((now - lastTime) / 1000, 0.05);
    lastTime = now;
    if (autoSpin) {
      modelRoot.rotation.y += dt * 0.32;
    }
    controls.update();
    renderer.render(scene, camera);
  }

  resize();
  requestAnimationFrame(animate);
  await showModel(activeKey);
}

/* ============================================================================
   BOOT
   ============================================================================ */

initCalculator();
initLightbox();
void initStudio3D();
