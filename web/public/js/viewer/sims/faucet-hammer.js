// Westbrass Touch-Flo faucet dispense water-hammer, gooseneck suction & umbilical whip simulation.
import * as THREE from "three";
import { clamp, lerp, makeTubeMesh, pressureColor } from "./common.js";

const PA_PER_PSI = 6894.757;
const RHO = 1001.0;
const D_ID = 0.00432;
const AREA = Math.PI * D_ID * D_ID / 4;
const WAVE_A = 364.0; // Cold carbonated water in 1/4" blue LLDPE (m/s)
const F_DARCY = 0.031;

const SCENARIOS = [
  { id: "normal_release", label: "Normal Release", closeScale: 1.0, opening: false },
  { id: "snap_release", label: "Snap Release", closeScale: 0.42, opening: false },
  { id: "gentle_ease", label: "Gentle Ease", closeScale: 2.35, opening: false },
  { id: "lever_press", label: "Lever Press", closeScale: 0.67, opening: true },
];

const CAMERAS = [
  { id: "hero", label: "Full Faucet", pos: [240, -340, 125], target: [0, -18, 12] },
  { id: "valve", label: "Valve Cutaway", pos: [88, -108, 42], target: [0, 0, 26] },
  { id: "loop", label: "Service Loop", pos: [148, -225, -92], target: [0, -10, -108] },
  { id: "tip", label: "Gooseneck Tip", pos: [115, -155, 222], target: [0, -68, 198] },
];

const PARAMS = [
  { id: "co2Psi", label: "Carbonator CO₂ pressure", min: 35, max: 60, step: 0.5, value: 43.5, format: (v) => `${v.toFixed(1)} psi` },
  { id: "releaseMs", label: "Normal lever release time", min: 15, max: 90, step: 1, value: 36, format: (v) => `${v} ms` },
];

function solveFaucet(scenarioId, params) {
  const sc = SCENARIOS.find((s) => s.id === scenarioId) || SCENARIOS[0];
  const pCo2Psi = params.co2Psi ?? 43.5;
  const pCo2 = pCo2Psi * PA_PER_PSI;
  const tEvent = 0.015;
  const tAct = Math.max(0.010, ((params.releaseMs ?? 36) * sc.closeScale) / 1000);
  const tTotal = 0.24;

  // 1.89 m 1/4" blue LLDPE run (1.54 m umbilical + 0.35 m internal carbonator -> DIGITEN -> bulkhead)
  // Left boundary = carbonator ~400 mL CO2 headspace accumulator (no check valve!)
  const N = 19;
  const L = 1.89;
  const dx = L / N;
  const dt = dx / WAVE_A;
  const B = WAVE_A / (9.81 * AREA);
  const R = (F_DARCY * dx) / (2 * 9.81 * D_ID * AREA * AREA);
  const hTank = pCo2 / (RHO * 9.81);
  // Full-blast flow scales with sqrt(P_co2) around 1.9 L/min at 43.5 psi
  const qFull = (1.9 * Math.sqrt(pCo2Psi / 43.5)) / 60000;
  const qInit = sc.opening ? 0 : qFull;

  const hPipeLoss = N * R * qFull * qFull;
  const hGooseneckOpen = (3.55 * PA_PER_PSI) / (RHO * 9.81);
  const dhValveOpen = Math.max(2.0, hTank - hPipeLoss - hGooseneckOpen);
  const cvBase = qFull / Math.sqrt(dhValveOpen);

  const H = new Float64Array(N + 1);
  const Q = new Float64Array(N + 1);
  for (let i = 0; i <= N; i++) {
    Q[i] = qInit;
    H[i] = hTank - i * R * qInit * Math.abs(qInit);
  }
  const Hn = new Float64Array(N + 1), Qn = new Float64Array(N + 1);

  // Downstream gooseneck fluid column (330 mm of 3/8" tube, ID 6.35 mm, ~10.2 g)
  let qGoose = qInit;
  let pThimblePsi = sc.opening ? 0 : 3.55;

  // Structural modes: hanging umbilical loop (11 Hz), organizer puck (18 Hz), countertop tower (78 Hz)
  let xLoop = 0, vLoop = 0, xPuck = 0, vPuck = 0, xTip = 0, vTip = 0;
  const wLoop = 2 * Math.PI * 11.0, zLoop = 0.14;
  const wPuck = 2 * Math.PI * 18.5, zPuck = 0.18;
  const wTip = 2 * Math.PI * 78.0, zTip = 0.12;

  const steps = Math.floor(tTotal / dt);
  const frames = [];
  let peakValvePsi = pCo2Psi, minThimblePsi = 0, peakLoopMm = 0, peakPuckMm = 0, peakTipMm = 0, minMeterLpm = 0;
  let peakTMs = 22;

  for (let step = 0; step <= steps; step++) {
    const t = step * dt;
    let tau;
    if (sc.opening) {
      tau = t < tEvent ? 0 : t > tEvent + tAct ? 1 : (1 - Math.cos(Math.PI * (t - tEvent) / tAct)) * 0.5;
    } else {
      const u = clamp((t - tEvent) / tAct, 0, 1);
      tau = Math.pow(1 - u, 1.35);
    }

    const pValvePsi = (H[N] * RHO * 9.81) / PA_PER_PSI;
    const qMeterLpm = Q[3] * 60000;
    if (pValvePsi > peakValvePsi) { peakValvePsi = pValvePsi; peakTMs = t * 1000; }
    if (pThimblePsi < minThimblePsi) minThimblePsi = pThimblePsi;
    if (Math.abs(xLoop) > peakLoopMm) peakLoopMm = Math.abs(xLoop);
    if (Math.abs(xPuck) > peakPuckMm) peakPuckMm = Math.abs(xPuck);
    if (Math.abs(xTip) > peakTipMm) peakTipMm = Math.abs(xTip);
    if (qMeterLpm < minMeterLpm) minMeterLpm = qMeterLpm;

    if (step % 2 === 0 || step === steps) {
      const pipePsi = [0, 3, 6, 9, 12, 15, 17, 19].map((k) => (H[k] * RHO * 9.81) / PA_PER_PSI);
      frames.push({
        tMs: t * 1000,
        tau,
        pValvePsi,
        pThimblePsi,
        qLpm: Q[N] * 60000,
        qMeterLpm,
        qGooseLpm: qGoose * 60000,
        xLoop,
        xPuck,
        xTip,
        pipePsi,
      });
    }

    // MOC interior
    for (let i = 1; i < N; i++) {
      const Cp = H[i - 1] + B * Q[i - 1] - R * Q[i - 1] * Math.abs(Q[i - 1]);
      const Cm = H[i + 1] - B * Q[i + 1] + R * Q[i + 1] * Math.abs(Q[i + 1]);
      Hn[i] = 0.5 * (Cp + Cm);
      Qn[i] = (Cp - Cm) / (2 * B);
    }
    // Left boundary: carbonator CO2 headspace accumulator (constant pressure reservoir)
    Hn[0] = hTank;
    const Cm0 = H[1] - B * Q[1] + R * Q[1] * Math.abs(Q[1]);
    Qn[0] = (Hn[0] - Cm0) / B;

    // Right boundary: Westbrass spring poppet
    const CpN = H[N - 1] + B * Q[N - 1] - R * Q[N - 1] * Math.abs(Q[N - 1]);
    if (tau < 1e-4) {
      Qn[N] = 0;
      Hn[N] = Math.max(-9.3, CpN);
    } else {
      const cv = cvBase * tau;
      const hDown = Math.max(0, (pThimblePsi * PA_PER_PSI) / (RHO * 9.81));
      const aQ = 1 / (cv * cv);
      const bQ = B;
      const cQ = hDown - CpN;
      const disc = bQ * bQ - 4 * aQ * cQ;
      const qV = disc > 0 ? Math.max(0, (-bQ + Math.sqrt(disc)) / (2 * aQ)) : 0;
      Qn[N] = qV;
      Hn[N] = CpN - B * qV;
    }

    // Gooseneck column inertia -> post-closure suction dip in TPU thimble
    const qPrev = Q[N];
    H.set(Hn); Q.set(Qn);
    const dqDt = (Q[N] - qPrev) / dt;
    // Gooseneck inertance L_g / A_g = 0.33 / (3.17e-5) = 1.04e4 m^-1
    const rawThimblePsi = (3.55 * (Q[N] / Math.max(1e-9, qFull)) ** 2) + (RHO * 1.04e4 * dqDt) / PA_PER_PSI;
    // CO2 outgassing clamps vacuum dip near -2.25 psig as bubbles nucleate
    const clampedThimble = clamp(rawThimblePsi, -2.25, 4.5);
    pThimblePsi += (clampedThimble - pThimblePsi) * Math.min(1, dt / 0.0045);
    qGoose += (Q[N] - qGoose) * Math.min(1, dt / 0.012);

    // Structural dynamics: Bourdon-tube bend uncurling on the hanging 180° under-counter loop
    const dpLoopPsi = ((H[10] + H[14]) * 0.5 * RHO * 9.81) / PA_PER_PSI - pCo2Psi;
    const dpValvePsi = (H[N] * RHO * 9.81) / PA_PER_PSI - pCo2Psi;
    // Loop target static flex ~0.078 mm per psi differential + velocity-change momentum kick
    const fLoopTarget = dpLoopPsi * 0.088 - (Q[N] - qPrev) / dt * 42.0;
    const fPuckTarget = fLoopTarget * 0.62 + dpValvePsi * 0.022;
    const fTipTarget = dpValvePsi * 0.00055;

    const aLoop = (fLoopTarget - xLoop) * wLoop * wLoop - 2 * zLoop * wLoop * vLoop;
    vLoop += aLoop * dt; xLoop += vLoop * dt;
    const aPuck = (fPuckTarget - xPuck) * wPuck * wPuck - 2 * zPuck * wPuck * vPuck;
    vPuck += aPuck * dt; xPuck += vPuck * dt;
    const aTip = (fTipTarget - xTip) * wTip * wTip - 2 * zTip * wTip * vTip;
    vTip += aTip * dt; xTip += vTip * dt;
  }

  const yMax = Math.max(90, Math.ceil((peakValvePsi + 12) / 20) * 20);
  return {
    sc,
    frames,
    tTotalMs: tTotal * 1000,
    cycleSec: 5.8,
    pCo2Psi,
    peakValvePsi,
    minThimblePsi,
    peakLoopMm,
    peakPuckMm,
    peakTipMm,
    minMeterLpm,
    markers: [
      { label: "Steady", progress: 0.04 },
      { label: sc.opening ? "Inlet dip" : "Poppet peak", progress: clamp(peakTMs / (tTotal * 1000), 0.10, 0.50) },
      { label: "CO₂ settles", progress: 0.84 },
    ],
    chart: {
      title: "Valve inlet vs. TPU thimble pressure (psi)",
      xMin: 0, xMax: tTotal * 1000,
      yMin: -15, yMax,
      xStartLabel: "0 ms", xEndLabel: `${Math.round(tTotal * 1000)} ms`,
      guides: [{ y: pCo2Psi, label: `CO₂ ${pCo2Psi.toFixed(0)} psi`, color: "#6ce5ff" }],
      series: [
        { label: "Westbrass inlet", color: "#ff9152", points: frames.map((f) => [f.tMs, f.pValvePsi]) },
        { label: "TPU thimble", color: "#6ce5ff", points: frames.map((f) => [f.tMs, f.pThimblePsi]) },
        { label: "Loop whip (×10 mm)", color: "#34d399", dash: "3 2", width: 1.4, points: frames.map((f) => [f.tMs, f.xLoop * 10]) },
      ],
    },
    legend: [
      { color: "#38bdf8", label: "Suction / fizz (−2 psi)" },
      { color: "#3b82f6", label: "CO₂ static (~44 psi)" },
      { color: "#fbbf24", label: "70–100 psi" },
      { color: "#f43f5e", label: ">110 psi snap" },
    ],
    facts: [
      { source: "repo", label: "Carbonated soda run (blue 1/4″)", value: "1.89 m (1.54 + 0.35 m)" },
      { source: "repo", label: "CO₂ headspace accumulator", value: "~400 mL · no check" },
      { source: "repo", label: "Gooseneck column (3/8″ tube)", value: "330 mm (~10.2 g)" },
      { source: "repo", label: "Countertop clamp stack", value: "2 mm TPU + 316 SS plate" },
      { source: "model", label: "Carbonated wave speed", value: `${WAVE_A} m/s (2L/a = 10.4 ms)` },
    ],
  };
}

export async function createSim(root) {
  // Countertop slab (Z = -28..0)
  const counterMat = new THREE.MeshStandardMaterial({ color: 0x1c3163, roughness: 0.72, transparent: true, opacity: 0.62 });
  const counter = new THREE.Mesh(new THREE.BoxGeometry(220, 150, 28), counterMat);
  counter.position.set(0, -10, -14);
  const counterWire = new THREE.LineSegments(
    new THREE.EdgesGeometry(counter.geometry),
    new THREE.LineBasicMaterial({ color: 0x6b8fd6, transparent: true, opacity: 0.5 }),
  );
  counterWire.position.copy(counter.position);
  root.add(counter, counterWire);

  // Under-counter 316 SS plate & above-counter TPU gasket
  const ssPlate = new THREE.Mesh(
    new THREE.BoxGeometry(62, 50, 2.2),
    new THREE.MeshStandardMaterial({ color: 0xcbd5e1, roughness: 0.28, metalness: 0.82 }),
  );
  ssPlate.position.set(0, 0, -29.2);
  const tpuGasket = new THREE.Mesh(
    new THREE.CylinderGeometry(24, 24, 2.0, 28),
    new THREE.MeshStandardMaterial({ color: 0x1f2937, roughness: 0.85 }),
  );
  tpuGasket.rotation.x = Math.PI / 2;
  tpuGasket.position.set(0, 0, 1.0);
  root.add(ssPlate, tpuGasket);

  // Above-counter faucet tower group (tiny deflection)
  const tower = new THREE.Group();
  root.add(tower);

  // Translucent outer faucet base cutaway (opening faces -Y/+X camera!)
  const shellMat = new THREE.MeshStandardMaterial({
    color: 0xe2e8f0, roughness: 0.35, metalness: 0.08, transparent: true, opacity: 0.24, side: THREE.DoubleSide, depthWrite: false,
  });
  const baseShell = new THREE.Mesh(new THREE.CylinderGeometry(21, 23, 86, 28, 1, true, Math.PI * 0.45, Math.PI * 1.25), shellMat);
  baseShell.rotation.x = Math.PI / 2;
  baseShell.position.set(0, 0, 45);
  tower.add(baseShell);

  // Westbrass R2031-NL brass body cutaway (Z = 2..52; opening faces -Y/+X camera so poppet & chambers shine!)
  const brassMat = new THREE.MeshStandardMaterial({ color: 0xd4a64a, roughness: 0.3, metalness: 0.72, side: THREE.DoubleSide });
  const wbBody = new THREE.Mesh(
    new THREE.CylinderGeometry(11.5, 11.5, 48, 24, 1, false, Math.PI * 0.50, Math.PI * 1.18),
    brassMat,
  );
  wbBody.rotation.x = Math.PI / 2;
  wbBody.position.set(0, 0, 26);
  tower.add(wbBody);

  // Lower pressurized chamber vs. upper thimble chamber (isolated by silicone seat!)
  const lowerChamberMat = new THREE.MeshStandardMaterial({ color: 0x3b82f6, emissive: 0x1d4ed8, emissiveIntensity: 0.35, roughness: 0.25 });
  const lowerChamber = new THREE.Mesh(new THREE.CylinderGeometry(7.2, 7.2, 22, 20), lowerChamberMat);
  lowerChamber.rotation.x = Math.PI / 2;
  lowerChamber.position.set(0, 0, 14);
  const upperChamberMat = new THREE.MeshStandardMaterial({ color: 0x38bdf8, emissive: 0x0ea5e9, emissiveIntensity: 0.3, roughness: 0.25 });
  const upperChamber = new THREE.Mesh(new THREE.CylinderGeometry(6.8, 6.8, 14, 20), upperChamberMat);
  upperChamber.rotation.x = Math.PI / 2;
  upperChamber.position.set(0, 0, 38);
  tower.add(lowerChamber, upperChamber);

  // Silicone poppet seat + spring stem (animated with tau)
  const poppet = new THREE.Group();
  const stem = new THREE.Mesh(
    new THREE.CylinderGeometry(2.2, 2.2, 28, 14),
    new THREE.MeshStandardMaterial({ color: 0xe2e8f0, metalness: 0.85, roughness: 0.2 }),
  );
  stem.rotation.x = Math.PI / 2;
  stem.position.set(0, 0, 26);
  const siliconeDisk = new THREE.Mesh(
    new THREE.CylinderGeometry(7.6, 7.6, 3.6, 22),
    new THREE.MeshStandardMaterial({ color: 0xff6b35, roughness: 0.65 }),
  );
  siliconeDisk.rotation.x = Math.PI / 2;
  siliconeDisk.position.set(0, 0, 28);
  poppet.add(stem, siliconeDisk);
  tower.add(poppet);

  // Unbolted TPU 85A sealing thimble sitting ABOVE the Westbrass seat (Z = 47..58)
  const thimbleMat = new THREE.MeshStandardMaterial({ color: 0x34d399, roughness: 0.55, emissive: 0x059669, emissiveIntensity: 0.22 });
  const thimble = new THREE.Mesh(new THREE.CylinderGeometry(8.2, 9.2, 11, 24), thimbleMat);
  thimble.rotation.x = Math.PI / 2;
  thimble.position.set(0, 0, 52.5);
  tower.add(thimble);

  // Side-down lever pivoting at Z = 42
  const leverPivot = new THREE.Group();
  leverPivot.position.set(16, 0, 42);
  const leverArm = new THREE.Mesh(
    new THREE.BoxGeometry(36, 7, 10),
    new THREE.MeshStandardMaterial({ color: 0xf1f5f9, roughness: 0.35 }),
  );
  leverArm.position.set(18, 0, 0);
  leverPivot.add(leverArm);
  tower.add(leverPivot);

  // 330 mm gooseneck 3/8" soda tube + faucet display head at tip
  const goosePts = [
    [0, 0, 58], [0, 0, 148], [0, -8, 194], [0, -34, 224], [0, -68, 226], [0, -86, 206], [0, -88, 184],
  ];
  const gooseMat = new THREE.MeshStandardMaterial({ color: 0x38bdf8, roughness: 0.3, emissive: 0x0284c7, emissiveIntensity: 0.25 });
  const gooseneck = makeTubeMesh(goosePts, 4.8, gooseMat, 48, 14);
  const gooseShell = makeTubeMesh(goosePts.slice(0, -1), 11.0, shellMat, 36, 16);
  tower.add(gooseneck, gooseShell);

  // Glowing faucet display bezel at tip
  const display = new THREE.Mesh(
    new THREE.BoxGeometry(26, 10, 42),
    new THREE.MeshStandardMaterial({ color: 0x0f172a, roughness: 0.3 }),
  );
  display.position.set(0, -66, 214);
  display.rotation.x = 0.52;
  const screen = new THREE.Mesh(
    new THREE.PlaneGeometry(20, 34),
    new THREE.MeshBasicMaterial({ color: 0x38bdf8 }),
  );
  screen.position.set(0, -5.2, 0);
  screen.rotation.x = Math.PI / 2;
  display.add(screen);
  tower.add(display);

  // Fizz / pour droplets below nozzle tip
  const dropGeo = new THREE.SphereGeometry(2.2, 10, 10);
  const dropMat = new THREE.MeshStandardMaterial({ color: 0x7dd3fc, emissive: 0x38bdf8, emissiveIntensity: 0.55 });
  const drops = Array.from({ length: 8 }, () => {
    const m = new THREE.Mesh(dropGeo, dropMat);
    tower.add(m);
    return m;
  });

  // Under-counter hanging blue umbilical service loop (deformed dynamically via vertex update!)
  const loopSegs = 36;
  const loopBasePts = [];
  for (let i = 0; i <= loopSegs; i++) {
    const u = i / loopSegs;
    // Starts at Westbrass bottom (0, 0, -28), drops to service loop bend (Z = -152), turns back toward rear machine
    const ang = u * Math.PI;
    const x = -22 * Math.sin(ang);
    const y = lerp(0, 118, Math.pow(u, 1.25));
    const z = -28 - 122 * Math.sin(Math.min(Math.PI, u * Math.PI * 0.94));
    loopBasePts.push(new THREE.Vector3(x, y, z));
  }
  const loopMat = new THREE.MeshStandardMaterial({ color: 0x3b82f6, roughness: 0.35, emissive: 0x1d4ed8, emissiveIntensity: 0.25 });
  let loopMesh = new THREE.Mesh(
    new THREE.TubeGeometry(new THREE.CatmullRomCurve3(loopBasePts), 40, 3.6, 10, false),
    loopMat,
  );
  root.add(loopMesh);

  // Floating PET-GF umbilical organizer puck (Ø32 × 10 mm) riding on the loop at Z = -82
  const puck = new THREE.Mesh(
    new THREE.CylinderGeometry(16, 16, 10, 28),
    new THREE.MeshStandardMaterial({ color: 0xff9152, roughness: 0.45, metalness: 0.1 }),
  );
  puck.rotation.x = Math.PI / 2;
  puck.position.set(-14, 24, -84);
  root.add(puck);

  // Carbonator CO2 accumulator reference icon at far end of umbilical
  const tank = new THREE.Mesh(
    new THREE.CylinderGeometry(28, 28, 66, 24),
    new THREE.MeshStandardMaterial({ color: 0x94a3b8, roughness: 0.32, metalness: 0.72, transparent: true, opacity: 0.55 }),
  );
  tank.rotation.x = Math.PI / 2;
  tank.position.set(0, 126, -54);
  root.add(tank);

  const tmpColor = new THREE.Color();
  const deformedPts = loopBasePts.map((p) => p.clone());

  return {
    scenarios: SCENARIOS,
    cameras: CAMERAS,
    params: PARAMS,
    exaggerationLabel: "6× Whip",
    solve: solveFaucet,
    update(sol, progress, { exaggerated }) {
      const idx = clamp(Math.floor(progress * (sol.frames.length - 1)), 0, sol.frames.length - 1);
      const f = sol.frames[idx];
      const whipScale = exaggerated ? 6.0 : 1.0;

      // Valve cutaway & pressure colors
      pressureColor(f.pValvePsi, -15, 130, tmpColor);
      lowerChamberMat.color.copy(tmpColor);
      lowerChamberMat.emissive.copy(tmpColor);
      lowerChamberMat.emissiveIntensity = f.pValvePsi > 80 ? 0.55 : 0.25;
      loopMat.color.copy(tmpColor);
      loopMat.emissive.copy(tmpColor);

      // Upper thimble & gooseneck stay isolated (low +3.5 to -2.2 psig)
      pressureColor(f.pThimblePsi, -4, 10, tmpColor);
      upperChamberMat.color.copy(tmpColor);
      upperChamberMat.emissive.copy(tmpColor);
      gooseMat.color.copy(tmpColor);
      gooseMat.emissive.copy(tmpColor);

      // Lever & spring poppet animation
      leverPivot.rotation.y = -f.tau * 0.48;
      poppet.position.z = -f.tau * 5.2;

      // Tower tiny flex + organizer puck & hanging loop whip
      tower.rotation.x = f.xTip * (exaggerated ? 0.08 : 0.005);
      puck.position.set(-14 + f.xPuck * whipScale * 0.9, 24 + f.xPuck * whipScale * 0.5, -84 - f.xPuck * whipScale * 0.35);

      for (let i = 0; i <= loopSegs; i++) {
        const u = i / loopSegs;
        const env = Math.sin(u * Math.PI);
        deformedPts[i].set(
          loopBasePts[i].x + f.xLoop * whipScale * env * 0.85,
          loopBasePts[i].y + f.xLoop * whipScale * env * 0.45,
          loopBasePts[i].z - f.xLoop * whipScale * env * 0.55,
        );
      }
      const nextGeo = new THREE.TubeGeometry(new THREE.CatmullRomCurve3(deformedPts), 40, 3.6, 10, false);
      loopMesh.geometry.dispose();
      loopMesh.geometry = nextGeo;

      // Nozzle stream / fizz droplets
      const pouring = f.qGooseLpm > 0.12;
      const fizzing = !pouring && f.pThimblePsi < -0.35;
      drops.forEach((m, i) => {
        const u = ((progress * (pouring ? 10 : 3) + i / drops.length) % 1);
        m.visible = pouring || (fizzing && i % 2 === 0);
        m.position.set(
          Math.sin(i * 2.1) * (fizzing ? 1.8 : 0.8),
          -88 + Math.cos(i * 1.7) * (fizzing ? 1.8 : 0.8),
          180 - u * (pouring ? 110 : 52),
        );
        m.scale.setScalar(fizzing ? 0.65 : 1.0);
      });

      let phase;
      if (f.tMs < 15) phase = { label: sol.sc.opening ? "STATIC CLOSED" : "FULL-BLAST POUR", tone: "ok" };
      else if (f.pValvePsi > 100) phase = { label: "SNAP SURGE (UNTRAPPED)", tone: "warn" };
      else if (f.pThimblePsi < -0.8) phase = { label: "GOOSENECK SUCTION FIZZ", tone: "warn" };
      else phase = { label: "CO₂ ACCUMULATOR DAMP", tone: "ok" };

      const note = `<strong>TPU thimble isolated:</strong> Westbrass seat shields the unbolted thimble (${f.pThimblePsi.toFixed(2)} psig) from the ${sol.peakValvePsi.toFixed(0)} psi inlet wave. The ~400 mL CO₂ headspace reflects the surge cleanly back to ${sol.pCo2Psi.toFixed(1)} psi; under-counter loop kicks <strong>${sol.peakLoopMm.toFixed(1)} mm</strong> while the faucet tip stays at ${sol.peakTipMm.toFixed(2)} mm.`;

      return {
        phase,
        timeLabel: `${f.tMs.toFixed(1)} ms`,
        note,
        kpis: [
          {
            label: "Westbrass inlet",
            value: `${f.pValvePsi.toFixed(1)} psi`,
            sub: `Peak ${sol.peakValvePsi.toFixed(0)} psi (untrapped)`,
            tone: f.pValvePsi > 105 ? "warn" : "ok",
          },
          {
            label: "TPU thimble",
            value: `${f.pThimblePsi >= 0 ? "+" : ""}${f.pThimblePsi.toFixed(2)} psig`,
            sub: `Min ${sol.minThimblePsi.toFixed(2)} psig fizz dip`,
            tone: f.pThimblePsi < -1.0 ? "warn" : "ok",
          },
          {
            label: "Loop / puck whip",
            value: `${Math.abs(f.xLoop).toFixed(2)} mm`,
            sub: `Peak ${sol.peakLoopMm.toFixed(1)} / ${sol.peakPuckMm.toFixed(1)} mm`,
          },
          {
            label: "DIGITEN meter",
            value: `${f.qMeterLpm.toFixed(2)} L/m`,
            sub: `Min ${sol.minMeterLpm.toFixed(2)} L/m · tip ${sol.peakTipMm.toFixed(2)} mm`,
          },
        ],
      };
    },
  };
}
