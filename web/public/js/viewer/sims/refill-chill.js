// High-fidelity 4-glass pour, 1/16" water-inlet jet refill & chill simulation on real cold-core-assembly CAD meshes.
import * as THREE from "three";
import { clamp, lerp, loadAssemblyParts, pressureColor, tempColor } from "./common.js";

const ASSEMBLY = "cold-core-layout/cold-core-assembly.step";
const VOL_GLASS_ML = 355.0;
const VOL_REFILL_ML = 338.0; // CLO (67.1 mm) -> CHI (95.25 mm)
const VOL_TANK_TOTAL_ML = 1526.0;
const V_LIQ_LOW = 654.0;
const V_LIQ_HIGH = V_LIQ_LOW + VOL_REFILL_ML;
const P_CO2_FEED_PSI = 43.5; // WR1105 3 bar preset
const PUMP_CUTOUT_PSI = 100.0;

const SCENARIOS = [
  { id: "morning_four", label: "Morning 4-Glass", airBias: 0, cadenceSec: 55 },
  { id: "air_aged", label: "Aged Headspace (Air)", airBias: 20, cadenceSec: 55 },
  { id: "back_to_back", label: "Rapid Party Pours", airBias: 6, cadenceSec: 28 },
];

// Cameras in cold-core-assembly coordinates (carbonator centered at X=0, Y=0, Z≈32..195)
const CAMERAS = [
  { id: "vessel", label: "Carbonator Cutaway", pos: [215, -245, 138], target: [8, 0, 108] },
  { id: "jet", label: "1/16″ Inlet Jet", pos: [118, -148, 198], target: [0, -12, 162] },
  { id: "system", label: "Core + Glass", pos: [285, -315, 162], target: [42, 0, 102] },
];

const PARAMS = [
  { id: "airPct", label: "Headspace air buildup", min: 0, max: 30, step: 1, value: 5, format: (v) => `${v}%` },
  { id: "tapTempC", label: "Incoming tap water temp", min: 10, max: 26, step: 0.5, value: 20, format: (v) => `${v.toFixed(1)} °C` },
  { id: "umbilicalM", label: "Umbilical length (Glass 1 warm slug)", min: 0.6, max: 1.6, step: 0.05, value: 1.54, format: (v) => `${v.toFixed(2)} m` },
  { id: "cutaway", type: "toggle", quick: true, label: "Cutaway", value: true },
];

function eqVolumes(pCo2Psig, tempC) {
  const pAbsAtm = (Math.max(0, pCo2Psig) + 14.3) / 14.696;
  const kHenry = 1.72 * Math.exp(-0.0325 * tempC);
  return kHenry * pAbsAtm;
}

function solveRefillChill(scenarioId, params) {
  const sc = SCENARIOS.find((s) => s.id === scenarioId) || SCENARIOS[0];
  const airPct = clamp((params.airPct ?? 5) + sc.airBias, 0, 35);
  const tapTempC = params.tapTempC ?? 20.0;
  const umbM = params.umbilicalM ?? 1.54;
  const roomC = 22.5;

  const pourDur = 8.0;
  const refillDur = 9.0;
  const totalSec = sc.cadenceSec * 4;
  const dt = 0.5;
  const steps = Math.floor(totalSec / dt);

  let liqMl = V_LIQ_HIGH;
  let tankTempC = 2.0;
  let topLayerTempC = 2.0; // thermal stratification: warm refill enters at top before mixing downward
  let headPsi = P_CO2_FEED_PSI;
  const effCo2Psi0 = Math.max(5, P_CO2_FEED_PSI * (1 - airPct / 100));
  let tankVols = eqVolumes(effCo2Psi0, tankTempC) * 0.92;
  let glassFillFrac = 0;
  let lastGlassTempC = 2.0;
  let lastGlassVols = tankVols * 0.78;
  let peakHeadPsi = headPsi;
  let maxGlassTempC = 0;
  let minGlassVols = 99;
  const glassSummaries = [];
  let g1WarmLeftMl = umbM * 14.7 + 26.0;

  const frames = [];
  for (let s = 0; s <= steps; s++) {
    const t = s * dt;
    const cycleIdx = Math.min(3, Math.floor(t / sc.cadenceSec));
    const localT = t - cycleIdx * sc.cadenceSec;
    const pouring = localT >= 2 && localT < 2 + pourDur;
    const refilling = localT >= 2 + pourDur + 1 && localT < 2 + pourDur + 1 + refillDur;
    const glassNum = cycleIdx + 1;

    if (pouring) {
      const dVol = (VOL_GLASS_ML / pourDur) * dt;
      liqMl = Math.max(V_LIQ_LOW - 25, liqMl - dVol);
      headPsi += (P_CO2_FEED_PSI - headPsi) * 0.35;
      glassFillFrac = clamp((localT - 2) / pourDur, 0, 1);

      const warmFrac = cycleIdx === 0 ? clamp(g1WarmLeftMl / VOL_GLASS_ML, 0, 0.35) : 0.03;
      if (cycleIdx === 0) g1WarmLeftMl = Math.max(0, g1WarmLeftMl - dVol);
      const brassDelta = cycleIdx === 0 ? 1.55 : 0.35;
      // Bottom outlet draws the colder bottom bath first
      const drawTemp = lerp(tankTempC, Math.min(tankTempC, 2.5), 0.3);
      const inGlassTemp = drawTemp * (1 - warmFrac) + roomC * warmFrac + brassDelta + 1.2;
      const retain = clamp(0.81 - 0.009 * Math.max(0, inGlassTemp - 3), 0.62, 0.82);
      lastGlassTempC = inGlassTemp;
      lastGlassVols = tankVols * retain;
      if (lastGlassTempC > maxGlassTempC) maxGlassTempC = lastGlassTempC;
      if (lastGlassVols < minGlassVols) minGlassVols = lastGlassVols;
      if (localT + dt >= 2 + pourDur) glassSummaries[cycleIdx] = { tempC: lastGlassTempC, vols: lastGlassVols };
      topLayerTempC += (tankTempC - topLayerTempC) * 0.15;
    } else if (refilling) {
      const dVol = (VOL_REFILL_ML / refillDur) * dt;
      const prevGasMl = VOL_TANK_TOTAL_ML - liqMl;
      liqMl = Math.min(V_LIQ_HIGH, liqMl + dVol);
      const nextGasMl = VOL_TANK_TOTAL_ML - liqMl;
      const compRatio = prevGasMl / Math.max(200, nextGasMl);
      const pAbs = headPsi + 14.3;
      const effComp = 1 + (compRatio - 1) * (0.52 + 0.45 * (airPct / 100));
      headPsi = clamp(pAbs * effComp - 14.3, P_CO2_FEED_PSI, 112);

      tankTempC = (tankTempC * (liqMl - dVol) + tapTempC * dVol) / liqMl;
      topLayerTempC = lerp(topLayerTempC, Math.min(tapTempC, tankTempC + 5.5), 0.35);
      const pCo2Part = Math.max(5, headPsi * (1 - airPct / 100));
      const jetVols = eqVolumes(pCo2Part, tankTempC) * 0.50;
      tankVols = (tankVols * (liqMl - dVol) + jetVols * dVol) / liqMl;
    } else {
      tankTempC = Math.max(2.0, tankTempC - (tankTempC - 2.0) * 0.011 * dt);
      topLayerTempC += (tankTempC - topLayerTempC) * 0.06 * dt;
      headPsi += (P_CO2_FEED_PSI - headPsi) * (0.045 * dt);
      const pCo2Part = Math.max(5, headPsi * (1 - airPct / 100));
      const eqV = eqVolumes(pCo2Part, tankTempC);
      tankVols += (eqV - tankVols) * (0.008 * dt);
      if (localT < 2) glassFillFrac = 0;
    }

    if (headPsi > peakHeadPsi) peakHeadPsi = headPsi;
    const levelFrac = clamp((liqMl - V_LIQ_LOW) / VOL_REFILL_ML, 0, 1);
    const floatMm = lerp(67.1, 95.25, levelFrac);

    frames.push({
      tSec: t, glassNum, pouring, refilling, liqMl, floatMm, levelFrac,
      headPsi, tankTempC, topLayerTempC, tankVols, glassFillFrac, lastGlassTempC, lastGlassVols,
    });
  }

  return {
    sc, frames, totalSec, airPct, tapTempC, umbM,
    peakHeadPsi, maxGlassTempC, minGlassVols, glassSummaries,
    cutaway: !!params.cutaway,
    cycleSec: 9.0,
    markers: [
      { label: "Glass 1", progress: 0.05 },
      { label: "Jet Refill 1", progress: (2 + pourDur + 5) / totalSec },
      { label: "Glass 3", progress: (sc.cadenceSec * 2 + 5) / totalSec },
      { label: "Glass 4", progress: (sc.cadenceSec * 3 + 5) / totalSec },
    ],
    chart: {
      title: "Headspace pressure (psi) & drink temp (°C × 10)",
      xMin: 0, xMax: totalSec, yMin: 0, yMax: 112,
      xStartLabel: "0 s", xEndLabel: `${Math.round(totalSec)} s`,
      guides: [{ y: PUMP_CUTOUT_PSI, label: "100 psi pump cutout", color: "#f87171" }],
      series: [
        { label: "Headspace (psi)", color: "#ff9152", points: frames.map((f) => [f.tSec, f.headPsi]) },
        { label: "Tank temp (°C×10)", color: "#6ce5ff", points: frames.map((f) => [f.tSec, f.tankTempC * 10]) },
        { label: "Fizz (vol×15)", color: "#34d399", dash: "3 2", width: 1.4, points: frames.map((f) => [f.tSec, f.lastGlassVols * 15]) },
      ],
    },
    legend: [
      { color: "#38bdf8", label: "2 °C cold core" },
      { color: "#f59e0b", label: "Warm refill mix" },
      { color: "#ff9152", label: "Compressed headspace" },
      { color: "#34d399", label: "CLO / CHI reeds" },
    ],
    facts: [
      { source: "repo", label: "Geometry source", value: "cold-core-assembly.step" },
      { source: "repo", label: "Vessel & refill band", value: "5″ OD 316L · 67.1–95.25 mm (338 mL)" },
      { source: "repo", label: "Headspace / CO₂ preset", value: "872→534 mL · 43.5 psig" },
      { source: "repo", label: "Water-inlet jet / cutout", value: "1/16″ drilled cap · ~100 psi" },
      { source: "model", label: "Headspace air / tap temp", value: `${airPct.toFixed(0)}% air · ${tapTempC.toFixed(1)} °C` },
    ],
  };
}

export async function createSim(root, { signal }) {
  // GPU cutaway clipping plane slicing open the front (-Y) face of the real 316L vessel, copper coil & foam shell!
  const cutPlane = new THREE.Plane(new THREE.Vector3(0, 1, 0), 4.0);

  // Load ALL real carbonator & cold-core parts straight from cold-core-assembly.step!
  const parts = await loadAssemblyParts(ASSEMBLY, [
    { key: "shell", name: "foam-shell", opacity: 0.16, color: 0x3b5288, preserveColor: false, clippingPlanes: [cutPlane] },
    { key: "tube", name: "carbonator-tube", color: 0x94a3b8, preserveColor: false, metalness: 0.78, roughness: 0.28, clippingPlanes: [cutPlane] },
    { key: "capBot", name: "endcap-bottom", color: 0x94a3b8, preserveColor: false, metalness: 0.78, roughness: 0.30 },
    { key: "capTop", name: "endcap-top", color: 0x94a3b8, preserveColor: false, metalness: 0.78, roughness: 0.30, clippingPlanes: [cutPlane] },
    { key: "coil", name: "evap-coil", color: 0xd97706, preserveColor: false, metalness: 0.72, roughness: 0.32, clippingPlanes: [cutPlane] },
    { key: "jetCap", name: "water-inlet-jet-cap-nominal", color: 0xff9152, preserveColor: false, metalness: 0.65, roughness: 0.28 },
    { key: "elbIn", name: "carbonator-elbow-water-in", metalness: 0.72, roughness: 0.32 },
    { key: "elbOut", name: "carbonator-elbow-carb-water-out" },
    { key: "elbCo2", name: "carbonator-elbow-co2-in" },
    { key: "elbPrv", name: "carbonator-elbow-prv", metalness: 0.72, roughness: 0.32 },
    { key: "prv", name: "prv-sv125", color: 0xd4a64a, preserveColor: false, metalness: 0.72, roughness: 0.32 },
    { key: "prvShroud", name: "prv-shroud", opacity: 0.45 },
    { key: "rod", name: "float-rod-carb", color: 0xe2e8f0, preserveColor: false, metalness: 0.85, roughness: 0.22 },
    { key: "stopTop", name: "float-stop-carb-top", color: 0xe2e8f0, preserveColor: false, metalness: 0.85, roughness: 0.22 },
    { key: "float", name: "float-carb", color: 0xf8fafc, preserveColor: false, roughness: 0.52 },
    { key: "bridge", name: "reed-bridge", opacity: 0.68 },
    { key: "reedLo", name: "reed-carb-1", color: 0x475569, preserveColor: false },
    { key: "reedHi", name: "reed-carb-2", color: 0x475569, preserveColor: false },
    { key: "probe", name: "probe-carbonator-ds18b20", color: 0x38bdf8, preserveColor: false },
    { key: "lineIn", name: "line-water-in", opacity: 0.72, clippingPlanes: [cutPlane] },
    { key: "lineOut", name: "line-carb-water-out", color: 0x38bdf8, preserveColor: false, opacity: 0.82 },
    { key: "lineCo2", name: "line-co2-in", opacity: 0.72, clippingPlanes: [cutPlane] },
  ], signal);

  for (const p of Object.values(parts)) root.add(p.group);

  // Extract exact CAD Z coordinates straight from the loaded real vessel geometry!
  const zInnerBot = parts.capBot.box.max.z;
  const zInnerTop = parts.capTop.box.min.z;
  const vesselH = Math.max(110, zInnerTop - zInnerBot);
  const floatBaseZ = parts.float.center.z;
  const cloZ = parts.reedLo.center.z;
  const chiZ = parts.reedHi.center.z;
  const jetPos = parts.jetCap.center.clone();

  // Thermally stratified water volume inside the real 5" OD 316L tube (vertex-colored bottom->top!)
  const waterGeo = new THREE.CylinderGeometry(60.2, 60.2, 1, 32, 12, false);
  const wPos = waterGeo.attributes.position;
  const wCols = new Float32Array(wPos.count * 3);
  waterGeo.setAttribute("color", new THREE.BufferAttribute(wCols, 3));
  const waterMat = new THREE.MeshStandardMaterial({
    vertexColors: true, roughness: 0.16, metalness: 0.05, transparent: true, opacity: 0.78,
  });
  const waterMesh = new THREE.Mesh(waterGeo, waterMat);
  waterMesh.rotation.x = Math.PI / 2;
  root.add(waterMesh);

  // Pressurized CO2 headspace glow volume above the water surface
  const gasMat = new THREE.MeshStandardMaterial({
    color: 0x60a5fa, emissive: 0x3b82f6, emissiveIntensity: 0.35, transparent: true, opacity: 0.22, depthWrite: false,
  });
  const gasMesh = new THREE.Mesh(new THREE.CylinderGeometry(59.6, 59.6, 1, 28), gasMat);
  gasMesh.rotation.x = Math.PI / 2;
  root.add(gasMesh);

  // 36 ballistic spray droplets + expanding impact ripple ring firing straight out of water-inlet-jet-cap-nominal!
  const dropGeo = new THREE.SphereGeometry(1.75, 8, 8);
  const dropMat = new THREE.MeshStandardMaterial({ color: 0xfb923c, emissive: 0xf97316, emissiveIntensity: 0.55 });
  const sprayDrops = Array.from({ length: 36 }, (_, i) => {
    const m = new THREE.Mesh(dropGeo, dropMat);
    const ang = (i * 2.399963) % (Math.PI * 2); // golden angle spread
    const rFactor = 0.25 + 0.75 * ((i * 7 % 13) / 13);
    m.userData = { ang, rFactor, phase: i / 36 };
    root.add(m);
    return m;
  });
  const rippleMat = new THREE.MeshBasicMaterial({ color: 0xe0f2fe, transparent: true, opacity: 0.55, side: THREE.DoubleSide });
  const rippleRing = new THREE.Mesh(new THREE.RingGeometry(4, 18, 28), rippleMat);
  root.add(rippleRing);

  // Drinking glass standing beside the cold core (X = +168) showing real-time pour & temperature
  const glassX = 162, glassY = -12, glassBotZ = zInnerBot;
  const glassWall = new THREE.Mesh(
    new THREE.CylinderGeometry(31, 25, 112, 28, 1, true),
    new THREE.MeshStandardMaterial({ color: 0xdbeafe, transparent: true, opacity: 0.24, side: THREE.DoubleSide, depthWrite: false }),
  );
  glassWall.rotation.x = Math.PI / 2;
  glassWall.position.set(glassX, glassY, glassBotZ + 56);
  const drinkMat = new THREE.MeshStandardMaterial({ color: 0x38bdf8, emissive: 0x0284c7, emissiveIntensity: 0.3, transparent: true, opacity: 0.84 });
  const drinkFill = new THREE.Mesh(new THREE.CylinderGeometry(28.5, 23.5, 1, 24), drinkMat);
  drinkFill.rotation.x = Math.PI / 2;
  drinkFill.position.set(glassX, glassY, glassBotZ + 2);
  root.add(glassWall, drinkFill);

  const tmpBot = new THREE.Color(), tmpTop = new THREE.Color(), tmpCol = new THREE.Color();

  return {
    scenarios: SCENARIOS,
    cameras: CAMERAS,
    params: PARAMS,
    solve: solveRefillChill,
    update(sol, progress) {
      const idx = clamp(Math.floor(progress * (sol.frames.length - 1)), 0, sol.frames.length - 1);
      const f = sol.frames[idx];

      // Toggle GPU cutaway planes cleanly across vessel, coil, top cap, foam shell & front lines
      const cutPlanes = sol.cutaway ? [cutPlane] : [];
      for (const k of ["shell", "tube", "capTop", "coil", "lineIn", "lineCo2"]) {
        for (const e of parts[k].entries) e.mat.clippingPlanes = cutPlanes;
      }

      // Exact water surface height between CLO and CHI on the real vessel
      const zSurf = lerp(cloZ, chiZ, f.levelFrac);
      const waterH = Math.max(24, zSurf - zInnerBot);
      waterMesh.scale.set(1, waterH, 1);
      waterMesh.position.set(0, 0, zInnerBot + waterH / 2);

      // Paint vertical thermal stratification (cooler bottom bath vs warmer top refill layer!)
      tempColor(f.tankTempC, 2, 14, tmpBot);
      tempColor(f.topLayerTempC, 2, 16, tmpTop);
      const colAttr = waterGeo.attributes.color;
      for (let i = 0; i < wPos.count; i++) {
        const yLocal = wPos.getY(i); // CylinderGeometry local Y in [-0.5, +0.5] maps to Z after rotation.x=+90°!
        const frac = clamp(yLocal + 0.5, 0, 1);
        tmpCol.copy(tmpBot).lerp(tmpTop, frac * frac);
        colAttr.setXYZ(i, tmpCol.r, tmpCol.g, tmpCol.b);
      }
      colAttr.needsUpdate = true;

      // Pressurized CO2 headspace above zSurf
      const gasH = Math.max(8, zInnerTop - zSurf);
      gasMesh.scale.set(1, gasH, 1);
      gasMesh.position.set(0, 0, zSurf + gasH / 2);
      pressureColor(f.headPsi, 30, 105, tmpCol);
      gasMat.color.copy(tmpCol);
      gasMat.emissive.copy(tmpCol);
      gasMat.opacity = lerp(0.16, 0.44, clamp((f.headPsi - 40) / 60, 0, 1));

      // Move REAL float-carb along REAL float-rod-carb & light up REAL CLO/CHI reeds!
      parts.float.group.position.z = zSurf - floatBaseZ;
      const atClo = f.levelFrac < 0.14;
      const atChi = f.levelFrac > 0.88;
      for (const e of parts.reedLo.entries) {
        e.mat.color.setHex(atClo ? 0x4ade80 : 0x475569);
        e.mat.emissive.setHex(atClo ? 0x22c55e : 0x000000);
        e.mat.emissiveIntensity = atClo ? 0.85 : 0;
      }
      for (const e of parts.reedHi.entries) {
        e.mat.color.setHex(atChi ? 0x4ade80 : 0x475569);
        e.mat.emissive.setHex(atChi ? 0x22c55e : 0x000000);
        e.mat.emissiveIntensity = atChi ? 0.85 : 0;
      }

      // Ballistic spray droplets + surface impact ripple from REAL water-inlet-jet-cap-nominal!
      const jetDropH = Math.max(12, jetPos.z - zSurf);
      tempColor(sol.tapTempC, 8, 26, tmpCol);
      dropMat.color.copy(tmpCol);
      dropMat.emissive.copy(tmpCol);
      sprayDrops.forEach((m) => {
        m.visible = f.refilling;
        if (!f.refilling) return;
        const u = (progress * 26 + m.userData.phase) % 1;
        const spreadR = 1.2 + u * 16.0 * m.userData.rFactor;
        m.position.set(
          jetPos.x + Math.cos(m.userData.ang) * spreadR,
          jetPos.y + Math.sin(m.userData.ang) * spreadR,
          jetPos.z - u * u * jetDropH,
        );
      });
      rippleRing.visible = f.refilling;
      if (f.refilling) {
        const ru = (progress * 18) % 1;
        rippleRing.position.set(jetPos.x, jetPos.y, zSurf + 0.6);
        rippleRing.scale.setScalar(0.35 + ru * 1.45);
        rippleMat.opacity = 0.65 * (1 - ru);
      }

      // Drinking glass beside vessel
      const fillH = Math.max(2, f.glassFillFrac * 96);
      drinkFill.visible = f.glassFillFrac > 0.01;
      drinkFill.scale.set(1, fillH, 1);
      drinkFill.position.z = glassBotZ + 3 + fillH / 2;
      tempColor(f.lastGlassTempC, 2, 14, tmpCol);
      drinkMat.color.copy(tmpCol);
      drinkMat.emissive.copy(tmpCol);

      const phase = f.pouring
        ? { label: `POURING GLASS ${f.glassNum}`, tone: "ok" }
        : f.refilling
          ? { label: f.headPsi > 92 ? "NEAR PUMP CUTOUT" : `JET REFILL ${f.glassNum}`, tone: f.headPsi > 92 ? "alert" : "warn" }
          : { label: "COIL CHILL RECOVERY", tone: "ok" };

      const g1 = sol.glassSummaries[0], g4 = sol.glassSummaries[3];
      const cutWarn = sol.peakHeadPsi > 95
        ? `<strong>Approaching 100 psi pump cutout:</strong> Peak compression hits <strong>${sol.peakHeadPsi.toFixed(0)} psi</strong> with ${sol.airPct}% trapped air.`
        : `<strong>Pump margin holds:</strong> Jet refills peak at <strong>${sol.peakHeadPsi.toFixed(0)} psi</strong> (under ~100 psi G Ganen cutout).`;
      const gNote = g1 && g4
        ? ` Glass 1 pours at <strong>${g1.tempC.toFixed(1)} °C / ${g1.vols.toFixed(2)} vol</strong> (warm ${sol.umbM.toFixed(2)} m umbilical + brass), while Glass 4 ends at <strong>${g4.tempC.toFixed(1)} °C / ${g4.vols.toFixed(2)} vol</strong>.`
        : "";

      return {
        phase,
        timeLabel: `${Math.floor(f.tSec / 60)}:${String(Math.floor(f.tSec % 60)).padStart(2, "0")}`,
        note: `${cutWarn}${gNote}`,
        kpis: [
          { label: "Headspace", value: `${f.headPsi.toFixed(1)} psi`, sub: `Peak ${sol.peakHeadPsi.toFixed(0)} / 100 psi`, tone: f.headPsi > 92 ? "alert" : f.headPsi > 72 ? "warn" : "ok" },
          { label: "Tank water", value: `${f.tankTempC.toFixed(1)} °C`, sub: `Float ${f.floatMm.toFixed(1)} mm (${Math.round(f.liqMl)} mL)`, tone: f.tankTempC > 7.5 ? "warn" : "ok" },
          { label: `Glass ${f.glassNum} temp`, value: `${f.lastGlassTempC.toFixed(1)} °C`, sub: `Peak ${sol.maxGlassTempC.toFixed(1)} °C (target ≤6 °C)`, tone: f.lastGlassTempC > 7 ? "warn" : "ok" },
          { label: `Glass ${f.glassNum} fizz`, value: `${f.lastGlassVols.toFixed(2)} vol`, sub: `Min ${sol.minGlassVols.toFixed(2)} vol (${sol.airPct}% air)`, tone: f.lastGlassVols < 3.0 ? "alert" : f.lastGlassVols < 3.4 ? "warn" : "ok" },
        ],
      };
    },
  };
}
