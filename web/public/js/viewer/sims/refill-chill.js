// 4-glass morning pour, 338 mL water-inlet jet refill, CO2 headspace compression & temperature simulation.
import * as THREE from "three";
import { clamp, lerp, makeTubeMesh, pressureColor, tempColor } from "./common.js";

const VOL_GLASS_ML = 355.0; // 12 US fl oz
const VOL_REFILL_ML = 338.0; // CLO (67.1 mm) -> CHI (95.25 mm) in 123.7 mm ID 5" OD vessel
const VOL_TANK_TOTAL_ML = 1526.0; // ~654 mL low + 872 mL headspace (carbonation-plan-b.md)
const V_LIQ_LOW = 654.0;
const V_LIQ_HIGH = V_LIQ_LOW + VOL_REFILL_ML; // 992 mL
const P_CO2_FEED_PSI = 43.5; // WR1105 3-bar preset
const PUMP_CUTOUT_PSI = 100.0; // G Ganen nominal switch cutout

const SCENARIOS = [
  { id: "morning_four", label: "Morning 4-Glass", airBias: 0, cadenceSec: 55 },
  { id: "air_aged", label: "Aged Headspace (Air)", airBias: 20, cadenceSec: 55 },
  { id: "back_to_back", label: "Rapid Party Pours", airBias: 6, cadenceSec: 28 },
];

const CAMERAS = [
  { id: "vessel", label: "Carbonator", pos: [205, -285, 132], target: [26, 0, 96] },
  { id: "jet", label: "1/16″ Inlet Jet", pos: [115, -165, 175], target: [6, 0, 142] },
  { id: "system", label: "Full Pour + Glass", pos: [265, -345, 155], target: [48, 0, 88] },
];

const PARAMS = [
  { id: "airPct", label: "Headspace air buildup", min: 0, max: 30, step: 1, value: 5, format: (v) => `${v}%` },
  { id: "tapTempC", label: "Incoming tap water temp", min: 10, max: 26, step: 0.5, value: 20, format: (v) => `${v.toFixed(1)} °C` },
  { id: "umbilicalM", label: "Umbilical length (Glass 1 warm slug)", min: 0.6, max: 1.6, step: 0.05, value: 1.54, format: (v) => `${v.toFixed(2)} m` },
];

// Approximate Weiss/Henry CO2 solubility in volumes of CO2 at pressure P_co2_abs (atm) and temp T (°C)
function eqVolumes(pCo2Psig, tempC) {
  const pAbsAtm = (Math.max(0, pCo2Psig) + 14.3) / 14.696;
  // ~1.71 vol/atm at 0°C, decaying exponentially with T (exact match to ~4.3 vol at 43.5 psig, 2°C)
  const kHenry = 1.72 * Math.exp(-0.0325 * tempC);
  return kHenry * pAbsAtm;
}

function solveRefillChill(scenarioId, params) {
  const sc = SCENARIOS.find((s) => s.id === scenarioId) || SCENARIOS[0];
  const airPct = clamp((params.airPct ?? 5) + sc.airBias, 0, 35);
  const tapTempC = params.tapTempC ?? 20.0;
  const umbM = params.umbilicalM ?? 1.54;
  const roomC = 22.5;

  // 4-glass sequence: each glass = 8 s pour (draws 355 mL), then 9 s refill (338 mL through 1/16" jet), then recovery gap
  const pourDur = 8.0;
  const refillDur = 9.0;
  const totalSec = sc.cadenceSec * 4;
  const dt = 0.5;
  const steps = Math.floor(totalSec / dt);

  let liqMl = V_LIQ_HIGH;
  let tankTempC = 2.0;
  let headPsi = P_CO2_FEED_PSI;
  // Starting morning carbonation after overnight soak (92% of partial-pressure equilibrium)
  const effCo2Psi0 = Math.max(5, P_CO2_FEED_PSI * (1 - airPct / 100));
  let tankVols = eqVolumes(effCo2Psi0, tankTempC) * 0.92;
  let glassNum = 0;
  let glassFillFrac = 0;
  let lastGlassTempC = 2.0;
  let lastGlassVols = tankVols * 0.78;
  let peakHeadPsi = headPsi;
  let maxGlassTempC = 0;
  let minGlassVols = 99;
  const glassSummaries = [];
  let g1WarmLeftMl = (umbM * 14.7 + 26.0); // 1/4" LLDPE 14.7 mL/m + meter + gooseneck standing volume

  const frames = [];
  for (let s = 0; s <= steps; s++) {
    const t = s * dt;
    const cycleIdx = Math.min(3, Math.floor(t / sc.cadenceSec));
    const localT = t - cycleIdx * sc.cadenceSec;
    const pouring = localT >= 2 && localT < 2 + pourDur;
    const refilling = localT >= 2 + pourDur + 1 && localT < 2 + pourDur + 1 + refillDur;
    glassNum = cycleIdx + 1;

    if (pouring) {
      const dVol = (VOL_GLASS_ML / pourDur) * dt;
      liqMl = Math.max(V_LIQ_LOW - 25, liqMl - dVol);
      // WR1105 feeds CO2 to hold tank near 43.5 psig during dispense
      headPsi += (P_CO2_FEED_PSI - headPsi) * 0.35;
      glassFillFrac = clamp((localT - 2) / pourDur, 0, 1);

      // Compute poured drink temperature (Glass 1 includes warm umbilical slug + Westbrass brass heat)
      const warmFrac = cycleIdx === 0 ? clamp(g1WarmLeftMl / VOL_GLASS_ML, 0, 0.35) : 0.03;
      if (cycleIdx === 0) g1WarmLeftMl = Math.max(0, g1WarmLeftMl - dVol);
      const brassDelta = cycleIdx === 0 ? 1.55 : 0.35;
      const inGlassTemp = tankTempC * (1 - warmFrac) + roomC * warmFrac + brassDelta + 1.2; // +1.2°C glass heat
      // Dispense CO2 loss (~20% across poppet + glass fall, slightly more when warmer)
      const retain = clamp(0.81 - 0.009 * Math.max(0, inGlassTemp - 3), 0.62, 0.82);
      lastGlassTempC = inGlassTemp;
      lastGlassVols = tankVols * retain;
      if (lastGlassTempC > maxGlassTempC) maxGlassTempC = lastGlassTempC;
      if (lastGlassVols < minGlassVols) minGlassVols = lastGlassVols;
      if (localT + dt >= 2 + pourDur) {
        glassSummaries[cycleIdx] = { tempC: lastGlassTempC, vols: lastGlassVols };
      }
    } else if (refilling) {
      const dVol = (VOL_REFILL_ML / refillDur) * dt;
      const prevGasMl = VOL_TANK_TOTAL_ML - liqMl;
      liqMl = Math.min(V_LIQ_HIGH, liqMl + dVol);
      const nextGasMl = VOL_TANK_TOTAL_ML - liqMl;
      // Headspace compression: non-condensable air compresses strictly (PV=const), CO2 partially absorbs (~48% jet uptake)
      const compRatio = prevGasMl / Math.max(200, nextGasMl);
      const pAbs = headPsi + 14.3;
      const effComp = 1 + (compRatio - 1) * (0.52 + 0.45 * (airPct / 100));
      headPsi = clamp(pAbs * effComp - 14.3, P_CO2_FEED_PSI, 112);

      // Energy balance: warm tap mixes into chilled tank water (carbonation-plan-b.md: 338 mL @ 20°C into 654 mL @ 2°C -> 8.1°C)
      tankTempC = (tankTempC * (liqMl - dVol) + tapTempC * dVol) / liqMl;
      // Jet CO2 transfer: incoming tap absorbs ~50% of equilibrium at current CO2 partial pressure
      const pCo2Part = Math.max(5, headPsi * (1 - airPct / 100));
      const jetVols = eqVolumes(pCo2Part, tankTempC) * 0.50;
      tankVols = (tankVols * (liqMl - dVol) + jetVols * dVol) / liqMl;
    } else {
      // Coil refrigeration pull-down (~42 W net into 1 L water -> ~0.010 °C/s -> ~0.6 °C/min) + slow surface absorption
      tankTempC = Math.max(2.0, tankTempC - (tankTempC - 2.0) * 0.011 * dt);
      headPsi += (P_CO2_FEED_PSI - headPsi) * (0.045 * dt);
      const pCo2Part = Math.max(5, headPsi * (1 - airPct / 100));
      const eqV = eqVolumes(pCo2Part, tankTempC);
      tankVols += (eqV - tankVols) * (0.008 * dt);
      if (localT < 2) glassFillFrac = 0;
    }

    if (headPsi > peakHeadPsi) peakHeadPsi = headPsi;
    // Float height between CLO (67.1 mm) and CHI (95.25 mm)
    const levelFrac = clamp((liqMl - V_LIQ_LOW) / VOL_REFILL_ML, 0, 1);
    const floatMm = lerp(67.1, 95.25, levelFrac);

    frames.push({
      tSec: t,
      glassNum,
      pouring,
      refilling,
      liqMl,
      floatMm,
      levelFrac,
      headPsi,
      tankTempC,
      tankVols,
      glassFillFrac,
      lastGlassTempC,
      lastGlassVols,
    });
  }

  return {
    sc,
    frames,
    totalSec,
    airPct,
    tapTempC,
    umbM,
    peakHeadPsi,
    maxGlassTempC,
    minGlassVols,
    glassSummaries,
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
      { color: "#38bdf8", label: "2 °C cold soda" },
      { color: "#f59e0b", label: "8–12 °C refill mix" },
      { color: "#ff9152", label: "Compressed headspace" },
      { color: "#34d399", label: "CLO / CHI reeds" },
    ],
    facts: [
      { source: "repo", label: "Vessel & refill band (CLO→CHI)", value: "5″ OD · 67.1–95.25 mm (338 mL)" },
      { source: "repo", label: "Headspace / CO₂ preset", value: "872→534 mL · 43.5 psig" },
      { source: "repo", label: "Water-inlet jet / pump cutout", value: "1/16″ cap · ~100 psi" },
      { source: "model", label: "Headspace air / tap temp", value: `${airPct.toFixed(0)}% air · ${tapTempC.toFixed(1)} °C` },
    ],
  };
}

export async function createSim(root) {
  // Vertical 5" OD (R = 63.5 mm) × 195 mm 316L stainless carbonator cutaway (opening faces -Y/+X viewer!)
  const ssMat = new THREE.MeshStandardMaterial({ color: 0x94a3b8, roughness: 0.3, metalness: 0.78, side: THREE.DoubleSide });
  const vesselWall = new THREE.Mesh(
    new THREE.CylinderGeometry(63.5, 63.5, 195, 32, 1, true, Math.PI * 0.55, Math.PI * 1.12),
    ssMat,
  );
  vesselWall.rotation.x = Math.PI / 2;
  vesselWall.position.set(0, 0, 97.5);
  const topCap = new THREE.Mesh(new THREE.CylinderGeometry(63.5, 63.5, 6.4, 32), ssMat);
  topCap.rotation.x = Math.PI / 2;
  topCap.position.set(0, 0, 196);
  const botCap = new THREE.Mesh(new THREE.CylinderGeometry(63.5, 63.5, 6.4, 32), ssMat);
  botCap.rotation.x = Math.PI / 2;
  botCap.position.set(0, 0, 0);
  root.add(vesselWall, topCap, botCap);

  // Wrapped copper evaporator coil around vessel exterior (kept on back/flanks so cutaway stays clear)
  const copperMat = new THREE.MeshStandardMaterial({ color: 0xd97706, roughness: 0.34, metalness: 0.72 });
  for (let t = 0; t < 5; t++) {
    const turnPts = [];
    for (let k = 0; k <= 28; k++) {
      const ang = 0.05 + (k / 28) * Math.PI * 1.15;
      turnPts.push([Math.cos(ang) * 67.5, Math.sin(ang) * 67.5, 24 + t * 32 + (k / 28) * 10]);
    }
    root.add(makeTubeMesh(turnPts, 3.1, copperMat, 28, 10));
  }

  // Water body inside carbonator (height scales smoothly with liquid volume)
  const waterMat = new THREE.MeshStandardMaterial({
    color: 0x38bdf8, emissive: 0x0284c7, emissiveIntensity: 0.25, roughness: 0.18, transparent: true, opacity: 0.82,
  });
  const waterMesh = new THREE.Mesh(new THREE.CylinderGeometry(60.5, 60.5, 1, 32), waterMat);
  waterMesh.rotation.x = Math.PI / 2;
  root.add(waterMesh);

  // Pressurized CO2 headspace glow volume above water
  const gasMat = new THREE.MeshStandardMaterial({
    color: 0x60a5fa, emissive: 0x3b82f6, emissiveIntensity: 0.3, transparent: true, opacity: 0.24, depthWrite: false,
  });
  const gasMesh = new THREE.Mesh(new THREE.CylinderGeometry(59.8, 59.8, 1, 28), gasMat);
  gasMesh.rotation.x = Math.PI / 2;
  root.add(gasMesh);

  // Internal 316 float guide rod + ASA Aero magnetic float (36 x 28 mm) + CLO/CHI external reed markers
  const rod = new THREE.Mesh(
    new THREE.CylinderGeometry(2.0, 2.0, 175, 12),
    new THREE.MeshStandardMaterial({ color: 0xe2e8f0, metalness: 0.85, roughness: 0.2 }),
  );
  rod.rotation.x = Math.PI / 2;
  rod.position.set(-28, -10, 92);
  const floatMesh = new THREE.Mesh(
    new THREE.CylinderGeometry(18, 18, 28, 22),
    new THREE.MeshStandardMaterial({ color: 0xf8fafc, roughness: 0.55 }),
  );
  floatMesh.rotation.x = Math.PI / 2;
  floatMesh.position.set(-28, -10, 95);
  const cloLed = new THREE.Mesh(new THREE.BoxGeometry(6, 10, 8), new THREE.MeshStandardMaterial({ color: 0x334155, emissive: 0x000000 }));
  cloLed.position.set(-68, -10, 67.1);
  const chiLed = new THREE.Mesh(new THREE.BoxGeometry(6, 10, 8), new THREE.MeshStandardMaterial({ color: 0x334155, emissive: 0x000000 }));
  chiLed.position.set(-68, -10, 95.25);
  root.add(rod, floatMesh, cloLed, chiLed);

  // 1/16" water-inlet jet elbow & spray cone in top cap
  const jetNozzle = new THREE.Mesh(new THREE.CylinderGeometry(5, 3, 16, 16), ssMat);
  jetNozzle.rotation.x = Math.PI / 2;
  jetNozzle.position.set(16, 0, 188);
  const sprayMat = new THREE.MeshStandardMaterial({
    color: 0xf97316, emissive: 0xfb923c, emissiveIntensity: 0.45, transparent: true, opacity: 0.72, depthWrite: false,
  });
  const jetSpray = new THREE.Mesh(new THREE.ConeGeometry(18, 1, 18, 1, true), sprayMat);
  jetSpray.rotation.x = Math.PI / 2;
  root.add(jetNozzle, jetSpray);

  // Drinking glass standing beside vessel (X = +128) showing real-time pour & temperature color
  const glassWall = new THREE.Mesh(
    new THREE.CylinderGeometry(33, 27, 118, 26, 1, true),
    new THREE.MeshStandardMaterial({ color: 0xdbeafe, transparent: true, opacity: 0.24, side: THREE.DoubleSide, depthWrite: false }),
  );
  glassWall.rotation.x = Math.PI / 2;
  glassWall.position.set(126, 0, 59);
  const drinkMat = new THREE.MeshStandardMaterial({ color: 0x38bdf8, emissive: 0x0284c7, emissiveIntensity: 0.3, transparent: true, opacity: 0.82 });
  const drinkFill = new THREE.Mesh(new THREE.CylinderGeometry(30, 25, 1, 24), drinkMat);
  drinkFill.rotation.x = Math.PI / 2;
  drinkFill.position.set(126, 0, 1);
  const dispenseLine = makeTubeMesh([[22, 0, 10], [64, 0, 14], [92, 0, 128], [126, 0, 148], [126, 0, 130]], 3.2, drinkMat, 32, 10);
  root.add(glassWall, drinkFill, dispenseLine);

  const tmpColor = new THREE.Color();
  return {
    scenarios: SCENARIOS,
    cameras: CAMERAS,
    params: PARAMS,
    solve: solveRefillChill,
    update(sol, progress) {
      const idx = clamp(Math.floor(progress * (sol.frames.length - 1)), 0, sol.frames.length - 1);
      const f = sol.frames[idx];

      // Scale water column & gas headspace
      const waterH = clamp((f.liqMl / VOL_TANK_TOTAL_ML) * 186, 30, 160);
      waterMesh.scale.set(1, waterH, 1);
      waterMesh.position.set(0, 0, 4 + waterH / 2);
      tempColor(f.tankTempC, 2, 14, tmpColor);
      waterMat.color.copy(tmpColor);
      waterMat.emissive.copy(tmpColor);

      const gasH = Math.max(12, 188 - waterH);
      gasMesh.scale.set(1, gasH, 1);
      gasMesh.position.set(0, 0, 4 + waterH + gasH / 2);
      pressureColor(f.headPsi, 30, 105, tmpColor);
      gasMat.color.copy(tmpColor);
      gasMat.emissive.copy(tmpColor);
      gasMat.opacity = lerp(0.18, 0.45, clamp((f.headPsi - 40) / 60, 0, 1));

      // Float & CLO/CHI reeds
      floatMesh.position.z = f.floatMm;
      const atClo = f.floatMm < 71;
      const atChi = f.floatMm > 92;
      cloLed.material.emissive.setHex(atClo ? 0x22c55e : 0x000000);
      cloLed.material.color.setHex(atClo ? 0x4ade80 : 0x334155);
      chiLed.material.emissive.setHex(atChi ? 0x22c55e : 0x000000);
      chiLed.material.color.setHex(atChi ? 0x4ade80 : 0x334155);

      // 1/16" water-inlet jet spray during refill
      jetSpray.visible = f.refilling;
      if (f.refilling) {
        const dropH = Math.max(18, 182 - waterH);
        jetSpray.scale.set(1, dropH, 1);
        jetSpray.position.set(16, 0, waterH + 4 + dropH / 2);
        tempColor(sol.tapTempC, 8, 26, tmpColor);
        sprayMat.color.copy(tmpColor);
        sprayMat.emissive.copy(tmpColor);
      }

      // Drinking glass fill & color
      const fillH = Math.max(2, f.glassFillFrac * 102);
      drinkFill.visible = f.glassFillFrac > 0.01;
      drinkFill.scale.set(1, fillH, 1);
      drinkFill.position.z = 3 + fillH / 2;
      tempColor(f.lastGlassTempC, 2, 14, tmpColor);
      drinkMat.color.copy(tmpColor);
      drinkMat.emissive.copy(tmpColor);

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
