// High-fidelity Westbrass Touch-Flo faucet water-hammer & umbilical whip simulation on real faucet CAD meshes.
import * as THREE from "three";
import {
  clamp,
  lerp,
  loadCadMeshes,
  makeHelixSpring,
  makeTubeMesh,
  pressureColor,
} from "./common.js";

const PA_PER_PSI = 6894.757;
const RHO = 1001.0;
const D_ID = 0.00432;
const AREA = (Math.PI * D_ID * D_ID) / 4;
const WAVE_A = 364.0; // Cold carbonated soda in 1/4" blue LLDPE (m/s)
const F_DARCY = 0.031;

const SCENARIOS = [
  { id: "normal_release", label: "Normal Release", closeScale: 1.0, opening: false },
  { id: "snap_release", label: "Snap Release", closeScale: 0.42, opening: false },
  { id: "gentle_ease", label: "Gentle Ease", closeScale: 2.35, opening: false },
  { id: "lever_press", label: "Lever Press", closeScale: 0.67, opening: true },
];

// Cameras in exact faucet-assembly coordinates (+Z up, Z=0 above-counter plate top, -Y front spout)
const CAMERAS = [
  { id: "hero", label: "Full Faucet", pos: [295, -345, 92], target: [0, -25, 18] },
  { id: "valve", label: "Valve Cutaway", pos: [108, -72, 34], target: [0, 4, 22] },
  { id: "loop", label: "Service Loop", pos: [165, -210, -108], target: [0, 32, -125] },
  { id: "tip", label: "Gooseneck Tip", pos: [122, -172, 224], target: [0, -112, 204] },
];

const PARAMS = [
  { id: "co2Psi", label: "Carbonator CO₂ pressure", min: 35, max: 60, step: 0.5, value: 43.5, format: (v) => `${v.toFixed(1)} psi` },
  { id: "releaseMs", label: "Normal lever release time", min: 15, max: 90, step: 1, value: 36, format: (v) => `${v} ms` },
  { id: "cutaway", type: "toggle", quick: true, label: "Cutaway", value: true },
];

function solveFaucet(scenarioId, params) {
  const sc = SCENARIOS.find((s) => s.id === scenarioId) || SCENARIOS[0];
  const pCo2Psi = params.co2Psi ?? 43.5;
  const pCo2 = pCo2Psi * PA_PER_PSI;
  const tEvent = 0.015;
  const tAct = Math.max(0.010, ((params.releaseMs ?? 36) * sc.closeScale) / 1000);
  const tTotal = 0.24;

  const N = 20;
  const L = 1.89; // 1.54 m umbilical + 0.35 m internal run
  const dx = L / N;
  const dt = dx / WAVE_A;
  const B = WAVE_A / (9.81 * AREA);
  const R = (F_DARCY * dx) / (2 * 9.81 * D_ID * AREA * AREA);
  const hTank = pCo2 / (RHO * 9.81);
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

  let qGoose = qInit;
  let pThimblePsi = sc.opening ? 0 : 3.55;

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
      const pipePsi = Array.from(H, (h) => (h * RHO * 9.81) / PA_PER_PSI);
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

    for (let i = 1; i < N; i++) {
      const Cp = H[i - 1] + B * Q[i - 1] - R * Q[i - 1] * Math.abs(Q[i - 1]);
      const Cm = H[i + 1] - B * Q[i + 1] + R * Q[i + 1] * Math.abs(Q[i + 1]);
      Hn[i] = 0.5 * (Cp + Cm);
      Qn[i] = (Cp - Cm) / (2 * B);
    }
    // Carbonator CO2 headspace accumulator (constant pressure reservoir — no check valve!)
    Hn[0] = hTank;
    const Cm0 = H[1] - B * Q[1] + R * Q[1] * Math.abs(Q[1]);
    Qn[0] = (Hn[0] - Cm0) / B;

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

    const qPrev = Q[N];
    H.set(Hn); Q.set(Qn);
    const dqDt = (Q[N] - qPrev) / dt;
    const rawThimblePsi = (3.55 * (Q[N] / Math.max(1e-9, qFull)) ** 2) + (RHO * 1.04e4 * dqDt) / PA_PER_PSI;
    const clampedThimble = clamp(rawThimblePsi, -2.25, 4.5);
    pThimblePsi += (clampedThimble - pThimblePsi) * Math.min(1, dt / 0.0045);
    qGoose += (Q[N] - qGoose) * Math.min(1, dt / 0.012);

    const dpLoopPsi = ((H[10] + H[15]) * 0.5 * RHO * 9.81) / PA_PER_PSI - pCo2Psi;
    const dpValvePsi = (H[N] * RHO * 9.81) / PA_PER_PSI - pCo2Psi;
    const fLoopTarget = dpLoopPsi * 0.095 - (Q[N] - qPrev) / dt * 44.0;
    const fPuckTarget = fLoopTarget * 0.58 + dpValvePsi * 0.018;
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
    cutaway: !!params.cutaway,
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
      { source: "repo", label: "Geometry source", value: "Sculpted faucet + Westbrass CAD" },
      { source: "repo", label: "Carbonated soda run", value: "1.89 m (1.54 + 0.35 m blue 1/4″)" },
      { source: "repo", label: "CO₂ headspace accumulator", value: "~400 mL · no check valve" },
      { source: "repo", label: "Gooseneck 3/8″ column", value: "330 mm (~10.2 g soda)" },
      { source: "model", label: "Carbonated wave speed", value: `${WAVE_A} m/s (2L/a = 10.4 ms)` },
    ],
  };
}

// Build a continuous vertex-colored procedural TubeGeometry along a spline so pressure waves travel smoothly!
function buildWaveTubeGeo(curve, segs, radius, radialSegs, pressureFn) {
  const geo = new THREE.TubeGeometry(curve, segs, radius, radialSegs, false);
  const pos = geo.attributes.position;
  const ringVerts = radialSegs + 1;
  const cols = new Float32Array(pos.count * 3);
  const c = new THREE.Color();
  for (let i = 0; i <= segs; i++) {
    const u = i / segs;
    pressureFn(u, c);
    for (let j = 0; j < ringVerts; j++) {
      const idx = (i * ringVerts + j) * 3;
      if (idx + 2 < cols.length) {
        cols[idx] = c.r; cols[idx + 1] = c.g; cols[idx + 2] = c.b;
      }
    }
  }
  geo.setAttribute("color", new THREE.BufferAttribute(cols, 3));
  return geo;
}

export async function createSim(root, { signal }) {
  // GPU cutaway clipping plane slicing open the east (+X) side of the faucet shell base & Westbrass body
  const valveClip = new THREE.Plane(new THREE.Vector3(-1, 0, 0), 0.2);

  // Load REAL published faucet CAD meshes in parallel!
  const [
    westbrass,
    tpuRing,
    lever,
    plate,
    gasket,
    shellBase,
    shellTip,
    displayCover,
    organizer,
  ] = await Promise.all([
    loadCadMeshes("reference/touch-flo-faucet/westbrass-reference/westbrass-reference.step", signal, {
      color: 0xc99c42, metalness: 0.72, roughness: 0.30, clippingPlanes: [valveClip],
    }),
    loadCadMeshes("printed-parts/faucet/tpu-o-ring/tpu-o-ring.step", signal, {
      color: 0x34d399, roughness: 0.55, emissive: 0x059669, emissiveIntensity: 0.28,
    }),
    loadCadMeshes("printed-parts/faucet/lever-replica/lever-replica.step", signal, {
      color: 0xe2e8f0, roughness: 0.36, metalness: 0.1,
    }),
    loadCadMeshes("printed-parts/faucet/above-counter-plate/above-counter-plate.step", signal, {
      color: 0x94a3b8, roughness: 0.45, metalness: 0.2,
    }),
    loadCadMeshes("printed-parts/faucet/above-counter-gasket/above-counter-gasket.step", signal, {
      color: 0x1f2937, roughness: 0.85,
    }),
    loadCadMeshes("printed-parts/faucet/faucet-shell/faucet-shell-base.step", signal, {
      color: 0xdbeafe, roughness: 0.35, opacity: 0.28, clippingPlanes: [valveClip],
    }),
    loadCadMeshes("printed-parts/faucet/faucet-shell/faucet-shell-tip.step", signal, {
      color: 0xdbeafe, roughness: 0.35, opacity: 0.55,
    }),
    loadCadMeshes("printed-parts/faucet/faucet-display-cover/faucet-display-cover.step", signal, {
      color: 0x334155, roughness: 0.45,
    }),
    loadCadMeshes("printed-parts/faucet/umbilical-organizer/umbilical-organizer.step", signal, {
      color: 0xff9152, roughness: 0.42, metalness: 0.12,
    }),
  ]);

  // Countertop slab (Z = -38..-8) + 316 SS under-counter plate (Z = -39.5..-38) matching faucet-assembly.step bounds
  const counterMat = new THREE.MeshStandardMaterial({ color: 0x1c3163, roughness: 0.72, transparent: true, opacity: 0.48, depthWrite: false });
  const counter = new THREE.Mesh(new THREE.BoxGeometry(150, 130, 30), counterMat);
  counter.position.set(0, -4, -23);
  const counterWire = new THREE.LineSegments(
    new THREE.EdgesGeometry(counter.geometry),
    new THREE.LineBasicMaterial({ color: 0x7da2e8, transparent: true, opacity: 0.48 }),
  );
  counterWire.position.copy(counter.position);
  const underPlate = new THREE.Mesh(
    new THREE.BoxGeometry(54.2, 54.5, 1.6),
    new THREE.MeshStandardMaterial({ color: 0xcbd5e1, roughness: 0.26, metalness: 0.84 }),
  );
  underPlate.position.set(0, 3.2, -38.8);
  root.add(counter, counterWire, underPlate);

  // Above-counter tower group (exact faucet-assembly coordinates!)
  const tower = new THREE.Group();
  root.add(tower);

  // Position tpu-o-ring at its exact installed faucet-assembly coordinates [0, 8.9, 21.9]
  tpuRing.group.position.set(0, 8.9, 21.9);

  // Position lever-replica at its exact faucet-assembly pivot (handle extends toward -Y front, top at Z=52)
  const leverPivot = new THREE.Group();
  leverPivot.position.set(0, 8.8, 46.5);
  lever.group.rotation.z = Math.PI;
  lever.group.position.set(0, 0, -2.5);
  leverPivot.add(lever.group);

  // Glowing faucet display screen inside displayCover (bounds X[-8.9,8.9], Y[-142,-120.6], Z[197.7,223.2])
  const screen = new THREE.Mesh(
    new THREE.PlaneGeometry(17.5, 29),
    new THREE.MeshBasicMaterial({ color: 0x38bdf8, side: THREE.DoubleSide }),
  );
  screen.position.set(0, -131.5, 210.5);
  screen.rotation.x = 0.68;

  tower.add(
    plate.group,
    gasket.group,
    westbrass.group,
    tpuRing.group,
    leverPivot,
    shellBase.group,
    shellTip.group,
    displayCover.group,
    screen,
  );

  // Machined internal Westbrass Touch-Flo cutaway anatomy (visible inside real GPU-clipped westbrass.step!)
  const wbInternal = new THREE.Group();
  const lowerChamberMat = new THREE.MeshStandardMaterial({ color: 0x3b82f6, emissive: 0x1d4ed8, emissiveIntensity: 0.35, roughness: 0.25 });
  const lowerChamber = new THREE.Mesh(new THREE.CylinderGeometry(5.8, 5.8, 28, 20), lowerChamberMat);
  lowerChamber.rotation.x = Math.PI / 2;
  lowerChamber.position.set(0, 0, -14);
  const upperChamberMat = new THREE.MeshStandardMaterial({ color: 0x38bdf8, emissive: 0x0ea5e9, emissiveIntensity: 0.3, roughness: 0.25 });
  const upperChamber = new THREE.Mesh(new THREE.CylinderGeometry(4.4, 4.4, 14, 20), upperChamberMat);
  upperChamber.rotation.x = Math.PI / 2;
  upperChamber.position.set(0, 8.9, 15.5);

  const poppet = new THREE.Group();
  const stem = new THREE.Mesh(
    new THREE.CylinderGeometry(1.8, 1.8, 42, 14),
    new THREE.MeshStandardMaterial({ color: 0xf1f5f9, metalness: 0.88, roughness: 0.18 }),
  );
  stem.rotation.x = Math.PI / 2;
  stem.position.set(0, 0, 22);
  const siliconeSeat = new THREE.Mesh(
    new THREE.CylinderGeometry(6.4, 6.4, 3.2, 22),
    new THREE.MeshStandardMaterial({ color: 0xff6b35, roughness: 0.6 }),
  );
  siliconeSeat.rotation.x = Math.PI / 2;
  siliconeSeat.position.set(0, 0, 4.5);
  poppet.add(stem, siliconeSeat);

  const returnSpring = makeHelixSpring(4.4, 18, 6.5, 0.55, 0xe2e8f0);
  returnSpring.position.set(0, 0, -18);
  wbInternal.add(lowerChamber, upperChamber, poppet, returnSpring);
  tower.add(wbInternal);

  // Real 3/8" soda gooseneck tube rising from tpu_o_ring [0, 8.9, 26] up inside shell_base + shell_tip to nozzle [0, -135, 195]
  const goosePts = [
    [0, 8.9, 26], [0, 8.9, 145], [0, 2, 194], [0, -28, 226], [0, -78, 226], [0, -118, 212], [0, -136, 192],
  ];
  const gooseMat = new THREE.MeshStandardMaterial({ color: 0x38bdf8, emissive: 0x0284c7, emissiveIntensity: 0.3, roughness: 0.3 });
  const gooseneckTube = makeTubeMesh(goosePts, 4.6, gooseMat, 48, 14);
  tower.add(gooseneckTube);

  // Micro-bubbles / fizz droplets inside & below gooseneck tip
  const dropGeo = new THREE.SphereGeometry(2.0, 10, 10);
  const dropMat = new THREE.MeshStandardMaterial({ color: 0x7dd3fc, emissive: 0x38bdf8, emissiveIntensity: 0.65 });
  const drops = Array.from({ length: 10 }, () => {
    const m = new THREE.Mesh(dropGeo, dropMat);
    tower.add(m);
    return m;
  });

  // REAL umbilical-organizer puck (Z = -98..-88, centered at Y = +10.4 so its S bore is at X=0, Y=0!)
  const puckGroup = new THREE.Group();
  organizer.group.position.set(0, 10.4, -5.0); // centered vertically around Z=0 of puckGroup
  puckGroup.add(organizer.group);
  root.add(puckGroup);

  // Dynamically coupled 4-tube under-counter umbilical bundle (ALL tubes pass strictly through the moving puck's exact bores!)
  // Bore local offsets relative to soda bore (0, 0) in faucet frame:
  // S: (0, 0) [blue 1/4" pressurized soda], F1: (+8.4, 15.8) [black 4mm], F2: (-8.4, 15.8) [black 4mm], D: (0, 16.5) [white 4mm]
  const sodaLoopMat = new THREE.MeshStandardMaterial({ vertexColors: true, roughness: 0.32, metalness: 0.08 });
  const flavorMat = new THREE.MeshStandardMaterial({ color: 0x1e293b, roughness: 0.55 });
  const drainMat = new THREE.MeshStandardMaterial({ color: 0xe2e8f0, roughness: 0.45 });

  let sodaLoopMesh = new THREE.Mesh(new THREE.BufferGeometry(), sodaLoopMat);
  let flav1Mesh = new THREE.Mesh(new THREE.BufferGeometry(), flavorMat);
  let flav2Mesh = new THREE.Mesh(new THREE.BufferGeometry(), flavorMat);
  let drainMesh = new THREE.Mesh(new THREE.BufferGeometry(), drainMat);
  root.add(sodaLoopMesh, flav1Mesh, flav2Mesh, drainMesh);

  // Carbonator CO2 accumulator reference vessel at far end of the 1.89 m blue umbilical
  const tank = new THREE.Mesh(
    new THREE.CylinderGeometry(32, 32, 82, 26),
    new THREE.MeshStandardMaterial({ color: 0x94a3b8, roughness: 0.32, metalness: 0.72, transparent: true, opacity: 0.48 }),
  );
  tank.rotation.x = Math.PI / 2;
  tank.position.set(0, 152, -72);
  root.add(tank);

  const tmpColor = new THREE.Color();
  const upVec = new THREE.Vector3(0, 0, -1);

  function samplePipePsi(pipePsi, u) {
    // u = 0 at Westbrass inlet (node N), u = 1 at carbonator tank (node 0)
    const idxF = (1 - clamp(u, 0, 1)) * (pipePsi.length - 1);
    const i0 = Math.floor(idxF);
    const i1 = Math.min(pipePsi.length - 1, i0 + 1);
    return lerp(pipePsi[i0], pipePsi[i1], idxF - i0);
  }

  return {
    scenarios: SCENARIOS,
    cameras: CAMERAS,
    params: PARAMS,
    exaggerationLabel: "6× Whip",
    solve: solveFaucet,
    update(sol, progress, { exaggerated }) {
      const idx = clamp(Math.floor(progress * (sol.frames.length - 1)), 0, sol.frames.length - 1);
      const f = sol.frames[idx];
      const whip = exaggerated ? 6.0 : 1.0;

      // Toggle GPU cutaway planes cleanly
      const cutOn = sol.cutaway;
      for (const e of westbrass.entries) e.mat.clippingPlanes = cutOn ? [valveClip] : [];
      for (const e of shellBase.entries) e.mat.clippingPlanes = cutOn ? [valveClip] : [];
      wbInternal.visible = cutOn;

      // Real lever pivots mechanically -> depresses stainless poppet stem & compresses helical return spring
      leverPivot.rotation.x = -f.tau * 0.42;
      poppet.position.z = -f.tau * 4.8;
      returnSpring.scale.z = 1.0 - f.tau * 0.28;

      // Chamber colors (pressurized below silicone seat vs. isolated TPU thimble above!)
      pressureColor(f.pValvePsi, -15, 130, tmpColor);
      lowerChamberMat.color.copy(tmpColor);
      lowerChamberMat.emissive.copy(tmpColor);
      pressureColor(f.pThimblePsi, -4, 10, tmpColor);
      upperChamberMat.color.copy(tmpColor);
      upperChamberMat.emissive.copy(tmpColor);
      gooseMat.color.copy(tmpColor);
      gooseMat.emissive.copy(tmpColor);

      // Tiny countertop tower flex
      tower.rotation.x = f.xTip * (exaggerated ? 0.05 : 0.005);

      // Build the SINGLE coupled centerline curve from Westbrass bottom (0, 0, -48) through the moving puck to carbonator (0, 148, -72)
      const dxPuck = f.xPuck * whip * 0.85;
      const dyPuck = f.xPuck * whip * 0.45;
      const dxLoop = f.xLoop * whip * 1.1;
      const dyLoop = f.xLoop * whip * 0.55;
      const dzLoop = -f.xLoop * whip * 0.7;

      const sodaPts = [
        new THREE.Vector3(0, 0, -48),                    // Locked into Westbrass inlet port!
        new THREE.Vector3(0, 0, -68),                    // Straight rigid entry below under-counter plate
        new THREE.Vector3(dxPuck, dyPuck, -93),          // Dead-center of moving umbilical-organizer S bore!
        new THREE.Vector3(dxLoop * 0.75, 22 + dyLoop * 0.6, -156 + dzLoop * 0.7),
        new THREE.Vector3(-18 + dxLoop, 68 + dyLoop, -182 + dzLoop),
        new THREE.Vector3(-12 + dxLoop * 0.5, 118 + dyLoop * 0.3, -148 + dzLoop * 0.4),
        new THREE.Vector3(0, 148, -72),                  // Locked into carbonator outlet!
      ];
      const sodaCurve = new THREE.CatmullRomCurve3(sodaPts);

      // Lock the real umbilical-organizer puck onto the EXACT point & tangent of the moving bundle at Z = -93!
      // Point 2 of sodaPts is the puck center; compute local tangent so the puck tilts smoothly with the tubes (ZERO clipping!)
      const pPos = sodaCurve.getPointAt(0.16);
      const pTan = sodaCurve.getTangentAt(0.16);
      puckGroup.position.copy(pPos);
      puckGroup.quaternion.setFromUnitVectors(upVec, pTan);

      // Offset helper building parallel coupled tubes that pass strictly through F1, F2, and D bores of the moving puck
      const buildOffsetCurve = (ox, oy, zTop) => new THREE.CatmullRomCurve3([
        new THREE.Vector3(ox * 0.85, oy * 0.9, zTop),
        new THREE.Vector3(ox, oy, -68),
        new THREE.Vector3(pPos.x + ox, pPos.y + oy, pPos.z),
        new THREE.Vector3(dxLoop * 0.75 + ox * 0.9, 22 + dyLoop * 0.6 + oy * 0.9, -156 + dzLoop * 0.7),
        new THREE.Vector3(-18 + dxLoop + ox * 0.85, 68 + dyLoop + oy * 0.85, -182 + dzLoop),
        new THREE.Vector3(-12 + dxLoop * 0.5 + ox * 0.7, 118 + dyLoop * 0.3 + oy * 0.7, -148 + dzLoop * 0.4),
        new THREE.Vector3(ox * 0.6, 148, -72),
      ]);

      // Rebuild smooth vertex-colored soda loop + 3 companion bundle tubes cleanly
      sodaLoopMesh.geometry.dispose();
      sodaLoopMesh.geometry = buildWaveTubeGeo(sodaCurve, 44, 3.2, 10, (u, out) => {
        pressureColor(samplePipePsi(f.pipePsi, u), -15, 130, out);
      });
      flav1Mesh.geometry.dispose();
      flav1Mesh.geometry = new THREE.TubeGeometry(buildOffsetCurve(8.4, 15.8, -39), 34, 2.0, 8, false);
      flav2Mesh.geometry.dispose();
      flav2Mesh.geometry = new THREE.TubeGeometry(buildOffsetCurve(-8.4, 15.8, -39), 34, 2.0, 8, false);
      drainMesh.geometry.dispose();
      drainMesh.geometry = new THREE.TubeGeometry(buildOffsetCurve(0, 16.5, -39), 34, 2.0, 8, false);

      // Nozzle pour stream / post-closure fizz droplets
      const pouring = f.qGooseLpm > 0.12;
      const fizzing = !pouring && f.pThimblePsi < -0.35;
      drops.forEach((m, i) => {
        const u = (progress * (pouring ? 10 : 3) + i / drops.length) % 1;
        m.visible = pouring || (fizzing && i % 2 === 0);
        m.position.set(
          Math.sin(i * 2.3) * (fizzing ? 1.8 : 0.7),
          -136 + Math.cos(i * 1.9) * (fizzing ? 1.8 : 0.7),
          188 - u * (pouring ? 130 : 62),
        );
        m.scale.setScalar(fizzing ? 0.62 : 1.0);
      });

      let phase;
      if (f.tMs < 15) phase = { label: sol.sc.opening ? "STATIC CLOSED" : "FULL-BLAST POUR", tone: "ok" };
      else if (f.pValvePsi > 100) phase = { label: "SNAP SURGE (UNTRAPPED)", tone: "warn" };
      else if (f.pThimblePsi < -0.8) phase = { label: "GOOSENECK SUCTION FIZZ", tone: "warn" };
      else phase = { label: "CO₂ ACCUMULATOR DAMP", tone: "ok" };

      const note = `<strong>TPU thimble isolated:</strong> Westbrass silicone seat shields the unbolted thimble (${f.pThimblePsi.toFixed(2)} psig) from the ${sol.peakValvePsi.toFixed(0)} psi inlet wave. The ~400 mL CO₂ headspace reflects the surge cleanly back to ${sol.pCo2Psi.toFixed(1)} psi; all four umbilical tubes move together through the floating organizer puck (<strong>${sol.peakLoopMm.toFixed(1)} mm</strong> loop whip, tip ${sol.peakTipMm.toFixed(2)} mm).`;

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
