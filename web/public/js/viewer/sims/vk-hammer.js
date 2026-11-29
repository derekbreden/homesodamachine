// V-K carbonator refill water-hammer simulation (1D two-reach MOC + 3-DOF structural response).
import * as THREE from "three";
import { clamp, lerp, makeForceArrow, makeTubeMesh, pressureColor } from "./common.js";

const PA_PER_PSI = 6894.757;
const RHO = 998.0;
const D_ID = 0.00432;
const AREA = Math.PI * D_ID * D_ID / 4;
const WAVE_A = 385.0; // 1/4" LLDPE cold water wave speed (m/s)
const F_DARCY = 0.032;

const SCENARIOS = [
  { id: "refill_stop", label: "Refill Stop", qLpm: 2.15, pOffsetPsi: 0, tCloseScale: 1.0, opening: false },
  { id: "pour_interrupt", label: "Pour Interrupt", qLpm: 2.55, pOffsetPsi: 7, tCloseScale: 0.78, opening: false },
  { id: "refill_start", label: "Refill Start", qLpm: 2.15, pOffsetPsi: 0, tCloseScale: 1.25, opening: true },
];

const CAMERAS = [
  { id: "valve", label: "V-K Cutaway", pos: [88, -142, 82], target: [26, 0, 12] },
  { id: "asse", label: "ASSE 1022", pos: [-96, -134, 78], target: [-56, 0, 10] },
  { id: "split", label: "Water-Split", pos: [14, -135, 92], target: [-8, 0, 14] },
  { id: "overview", label: "Rear Deck", pos: [18, -245, 138], target: [-6, 0, 10] },
];

const PARAMS = [
  { id: "housePsi", label: "House tap pressure", min: 40, max: 80, step: 1, value: 58, format: (v) => `${v} psi` },
  { id: "closeMs", label: "Solenoid actuation time", min: 6, max: 32, step: 1, value: 14, format: (v) => `${v} ms` },
];

function solveVk(scenarioId, params) {
  const sc = SCENARIOS.find((s) => s.id === scenarioId) || SCENARIOS[0];
  const pHousePsi = (params.housePsi ?? 58) + sc.pOffsetPsi;
  const pHouse = pHousePsi * PA_PER_PSI;
  const tEvent = 0.015; // 15 ms steady lead-in
  const tAct = Math.max(0.005, ((params.closeMs ?? 14) * sc.tCloseScale) / 1000);
  const tTotal = 0.14; // 140 ms window

  // Two-reach MOC decoupled at the Multiplex ASSE 1022 check valve:
  // Reach 1: house supply -> ASSE inlet (L1 = 2.00 m, N1 = 20)
  // Reach 2: ASSE outlet -> PP0208E water-split -> V-K inlet (L2 = 0.30 m, N2 = 3)
  const N1 = 20, N2 = 3;
  const dx = 0.10; // 10 cm spatial step -> dt = 0.2597 ms
  const dt = dx / WAVE_A;
  const B = WAVE_A / (9.81 * AREA);
  const R = (F_DARCY * dx) / (2 * 9.81 * D_ID * AREA * AREA);
  const hRes = pHouse / (RHO * 9.81);
  const qTarget = sc.qLpm / 60000;
  const qInit = sc.opening ? 0 : qTarget;

  // Valve steady orifice loss coefficient at full open (~11 psi drop at 2.8 L/min)
  const dhValveOpen = (11.0 * PA_PER_PSI) / (RHO * 9.81);
  const cvBase = qTarget / Math.sqrt(Math.max(1e-6, dhValveOpen));
  const hDownBase = Math.max(1.5, hRes - dhValveOpen - (N1 + N2) * R * qTarget * qTarget);

  const H1 = new Float64Array(N1 + 1);
  const Q1 = new Float64Array(N1 + 1);
  const H2 = new Float64Array(N2 + 1);
  const Q2 = new Float64Array(N2 + 1);
  for (let i = 0; i <= N1; i++) {
    Q1[i] = qInit;
    H1[i] = hRes - i * R * qInit * Math.abs(qInit);
  }
  const hAsseInit = H1[N1];
  for (let i = 0; i <= N2; i++) {
    Q2[i] = qInit;
    H2[i] = hAsseInit - i * R * qInit * Math.abs(qInit);
  }

  // 3-DOF structural modal states: [x, v] in mm, mm/s
  let xSplit = 0, vSplit = 0;
  let xVk = 0, vVk = 0;
  let xAsse = 0, vAsse = 0;
  const wSplit = 2 * Math.PI * 68, zSplit = 0.085, kSplit = 18.0; // N/mm effective tee/LLDPE stiffness
  const wVk = 2 * Math.PI * 115, zVk = 0.095, kVk = 62.0; // N/mm rear tray post stiffness
  const wAsse = 2 * Math.PI * 140, zAsse = 0.10, kAsse = 85.0;

  const steps = Math.floor(tTotal / dt);
  const frames = [];
  let peakVkPsi = 0, peakSplitPsi = 0, peakSplitMm = 0, peakVkMm = 0, trappedPsi = pHousePsi;
  let peakTMs = 0;

  const H1n = new Float64Array(N1 + 1), Q1n = new Float64Array(N1 + 1);
  const H2n = new Float64Array(N2 + 1), Q2n = new Float64Array(N2 + 1);

  for (let step = 0; step <= steps; step++) {
    const t = step * dt;
    let tau;
    if (sc.opening) {
      tau = t < tEvent ? 0 : t > tEvent + tAct ? 1 : (1 - Math.cos(Math.PI * (t - tEvent) / tAct)) * 0.5;
    } else {
      const u = clamp((t - tEvent) / tAct, 0, 1);
      // Fast solenoid spring snap (steeper final third)
      tau = Math.pow(1 - u, 1.45);
    }

    const pVkPsi = (H2[N2] * RHO * 9.81) / PA_PER_PSI;
    const pSplitPsi = (H2[1] * RHO * 9.81) / PA_PER_PSI;
    const pUpPsi = (H1[N1] * RHO * 9.81) / PA_PER_PSI;
    const checkClosed = Q2[0] <= 1e-9 && H2[0] > H1[N1] + 0.05;
    const pDownPsi = sc.opening
      ? lerp(14.0, (hDownBase * RHO * 9.81) / PA_PER_PSI, tau)
      : lerp((hDownBase * RHO * 9.81) / PA_PER_PSI, 4.5, 1 - tau);

    if (pVkPsi > peakVkPsi) { peakVkPsi = pVkPsi; peakTMs = t * 1000; }
    if (pSplitPsi > peakSplitPsi) peakSplitPsi = pSplitPsi;
    if (Math.abs(xSplit) > peakSplitMm) peakSplitMm = Math.abs(xSplit);
    if (Math.abs(xVk) > peakVkMm) peakVkMm = Math.abs(xVk);
    if (t > tTotal * 0.72) trappedPsi = pSplitPsi;

    if (step % 2 === 0 || step === steps) {
      const pipePsi = [
        pHousePsi,
        (H1[Math.floor(N1 * 0.35)] * RHO * 9.81) / PA_PER_PSI,
        (H1[Math.floor(N1 * 0.7)] * RHO * 9.81) / PA_PER_PSI,
        pUpPsi,
        (H2[0] * RHO * 9.81) / PA_PER_PSI,
        pSplitPsi,
        (H2[2] * RHO * 9.81) / PA_PER_PSI,
        pVkPsi,
      ];
      frames.push({
        tMs: t * 1000,
        tau,
        pVkPsi,
        pSplitPsi,
        pUpPsi,
        pDownPsi,
        qLpm: Q2[N2] * 60000,
        checkClosed,
        xSplit,
        xVk,
        xAsse,
        pipePsi,
      });
    }

    // Advance Reach 1 interior
    for (let i = 1; i < N1; i++) {
      const Cp = H1[i - 1] + B * Q1[i - 1] - R * Q1[i - 1] * Math.abs(Q1[i - 1]);
      const Cm = H1[i + 1] - B * Q1[i + 1] + R * Q1[i + 1] * Math.abs(Q1[i + 1]);
      H1n[i] = 0.5 * (Cp + Cm);
      Q1n[i] = (Cp - Cm) / (2 * B);
    }
    // Reach 1 left boundary: house tap constant head
    H1n[0] = hRes;
    const Cm10 = H1[1] - B * Q1[1] + R * Q1[1] * Math.abs(Q1[1]);
    Q1n[0] = (H1n[0] - Cm10) / B;

    // Advance Reach 2 interior
    for (let i = 1; i < N2; i++) {
      const Cp = H2[i - 1] + B * Q2[i - 1] - R * Q2[i - 1] * Math.abs(Q2[i - 1]);
      const Cm = H2[i + 1] - B * Q2[i + 1] + R * Q2[i + 1] * Math.abs(Q2[i + 1]);
      H2n[i] = 0.5 * (Cp + Cm);
      Q2n[i] = (Cp - Cm) / (2 * B);
    }

    // ASSE 1022 check valve junction between Reach 1 right (N1) and Reach 2 left (0)
    const CpCheck = H1[N1 - 1] + B * Q1[N1 - 1] - R * Q1[N1 - 1] * Math.abs(Q1[N1 - 1]);
    const CmCheck = H2[1] - B * Q2[1] + R * Q2[1] * Math.abs(Q2[1]);
    const qTry = (CpCheck - CmCheck) / (2 * B);
    if (qTry > 0) {
      Q1n[N1] = qTry;
      Q2n[0] = qTry;
      const hJ = 0.5 * (CpCheck + CmCheck);
      H1n[N1] = hJ;
      H2n[0] = hJ;
    } else {
      // Check closed: zero flow across ASSE 1022, two reaches decouple!
      Q1n[N1] = 0;
      Q2n[0] = 0;
      H1n[N1] = CpCheck;
      // Tiny realistic O-ring/LLDPE viscoelastic bleed so trapped pressure settles cleanly
      H2n[0] = Math.max(-9.2, CmCheck - 0.0018 * (H2[0] - hRes));
    }

    // V-K valve right boundary (Reach 2 node N2)
    const CpV = H2[N2 - 1] + B * Q2[N2 - 1] - R * Q2[N2 - 1] * Math.abs(Q2[N2 - 1]);
    if (tau < 1e-4) {
      Q2n[N2] = 0;
      H2n[N2] = Math.max(-9.2, CpV);
    } else {
      const cv = cvBase * tau;
      const hDown = sc.opening ? hDownBase : hDownBase * (0.35 + 0.65 * tau);
      const aQ = 1 / (cv * cv);
      const bQ = B;
      const cQ = hDown - CpV;
      const disc = bQ * bQ - 4 * aQ * cQ;
      const qV = disc > 0 ? Math.max(0, (-bQ + Math.sqrt(disc)) / (2 * aQ)) : 0;
      Q2n[N2] = qV;
      H2n[N2] = CpV - B * qV;
    }

    H1.set(H1n); Q1.set(Q1n); H2.set(H2n); Q2.set(Q2n);

    // Structural forces (N) from transient pressure differential over 1/4" branch & seat bore
    const dpSplitPa = Math.max(-pHouse, (H2[1] - hRes) * RHO * 9.81);
    const dpVkPa = Math.max(-pHouse, (H2[N2] - hRes) * RHO * 9.81);
    const dpAssePa = (H2[0] - H1[N1]) * RHO * 9.81;
    // Effective bend thrust (2*P*A at 90° tee/elbow + solenoid plunger seat impact)
    const fSplit = dpSplitPa * (2.2 * AREA);
    const fVk = dpVkPa * (2.0 * AREA) + (!sc.opening && Math.abs(t - (tEvent + tAct)) < 0.002 ? 6.5 : 0);
    const fAsse = dpAssePa * (2.2 * AREA);

    // Semi-implicit Euler step for 3-DOF oscillators (displacement in mm)
    const aSplit = (fSplit / kSplit - xSplit) * wSplit * wSplit - 2 * zSplit * wSplit * vSplit;
    vSplit += aSplit * dt; xSplit += vSplit * dt;
    const aVk = (fVk / kVk - xVk) * wVk * wVk - 2 * zVk * wVk * vVk;
    vVk += aVk * dt; xVk += vVk * dt;
    const aAsse = (fAsse / kAsse - xAsse) * wAsse * wAsse - 2 * zAsse * wAsse * vAsse;
    vAsse += aAsse * dt; xAsse += vAsse * dt;
  }

  const yMax = Math.max(185, Math.ceil((peakVkPsi + 15) / 20) * 20);
  return {
    sc,
    frames,
    tTotalMs: tTotal * 1000,
    cycleSec: 5.2,
    peakVkPsi,
    peakSplitPsi,
    trappedPsi,
    peakSplitMm,
    peakVkMm,
    pHousePsi,
    tActMs: tAct * 1000,
    markers: [
      { label: "Steady", progress: 0.06 },
      { label: sc.opening ? "Valve opens" : "Hammer peak", progress: clamp(peakTMs / (tTotal * 1000), 0.14, 0.55) },
      { label: sc.opening ? "Flow settles" : "Trapped pocket", progress: 0.85 },
    ],
    chart: {
      title: "Line pressure vs. time (psi)",
      xMin: 0, xMax: tTotal * 1000,
      yMin: 0, yMax,
      xStartLabel: "0 ms", xEndLabel: `${Math.round(tTotal * 1000)} ms`,
      guides: [{ y: 150, label: "150 psi LLDPE", color: "#f87171" }],
      series: [
        { label: "V-K inlet", color: "#ff9152", points: frames.map((f) => [f.tMs, f.pVkPsi]) },
        { label: "Water-split", color: "#6ce5ff", points: frames.map((f) => [f.tMs, f.pSplitPsi]) },
        { label: "Upstream ASSE", color: "#94a3b8", dash: "3 2", width: 1.3, points: frames.map((f) => [f.tMs, f.pUpPsi]) },
      ],
    },
    legend: [
      { color: "#38bdf8", label: "Low / vacuum" },
      { color: "#3b82f6", label: "House (~60 psi)" },
      { color: "#fbbf24", label: "100–140 psi" },
      { color: "#f43f5e", label: ">150 psi surge" },
    ],
    facts: [
      { source: "repo", label: "Refill cycle volume (CLO→CHI)", value: "~330 mL (~1/glass)" },
      { source: "repo", label: "Internal deck run (ASSE→V-K)", value: "0.30 m · 1/4″ LLDPE" },
      { source: "repo", label: "Upstream check valve", value: "Multiplex ASSE 1022" },
      { source: "model", label: "Wave speed (1/4″ LLDPE)", value: `${WAVE_A} m/s` },
      { source: "model", label: "House tap / close time", value: `${pHousePsi.toFixed(0)} psi · ${(tAct * 1000).toFixed(0)} ms` },
    ],
  };
}

export async function createSim(root) {
  // Build Z-up 3D cutaway of the rear deck plumbing: TAP bulkhead -> ASSE 1022 -> PP0208E water-split -> Beduan V-K -> G Ganen suction
  const deck = new THREE.Mesh(
    new THREE.BoxGeometry(210, 96, 5),
    new THREE.MeshStandardMaterial({ color: 0x1a2848, roughness: 0.75, metalness: 0.1 }),
  );
  deck.position.set(-4, 6, -24);
  root.add(deck);

  // Subtle grid lines on rear deck
  const deckEdge = new THREE.LineSegments(
    new THREE.EdgesGeometry(deck.geometry),
    new THREE.LineBasicMaterial({ color: 0x4768b0, transparent: true, opacity: 0.55 }),
  );
  deckEdge.position.copy(deck.position);
  root.add(deckEdge);

  // 1. Upstream supply tube (left -> ASSE 1022) in 3 pressure-colored segments
  const pipeMats = Array.from({ length: 7 }, () => new THREE.MeshStandardMaterial({
    color: 0x3b82f6, roughness: 0.35, metalness: 0.08, emissive: 0x000000, emissiveIntensity: 0.28,
  }));
  const segSpecs = [
    [[-108, 12, 8], [-92, 10, 8], [-76, 4, 8]],
    [[-76, 4, 8], [-64, 0, 8]],
    [[-46, 0, 8], [-28, 0, 8]],
    [[-28, 0, 8], [-12, 0, 8]],
    [[-4, 0, 8], [14, 0, 8]],
    [[14, 0, 8], [30, 0, 8]],
    [[54, 0, 8], [76, 0, 8], [94, -8, 4]],
  ];
  const pipeMeshes = segSpecs.map((pts, i) => {
    const m = makeTubeMesh(pts, 3.2, pipeMats[i], 20, 12);
    root.add(m);
    return m;
  });

  // 2. Multiplex ASSE 1022 cutaway group (X = -56)
  const asseGroup = new THREE.Group();
  asseGroup.position.set(-56, 0, 8);
  const brassMat = new THREE.MeshStandardMaterial({ color: 0xd4a64a, roughness: 0.32, metalness: 0.72 });
  const brassCutMat = new THREE.MeshStandardMaterial({ color: 0x8f6b28, roughness: 0.45, metalness: 0.55, side: THREE.DoubleSide });
  // Half-cylinder cutaway body so check poppet inside is visible from front (-Y)
  const asseShell = new THREE.Mesh(
    new THREE.CylinderGeometry(11.5, 11.5, 24, 24, 1, false, -Math.PI * 0.15, Math.PI * 1.3),
    brassMat,
  );
  asseShell.rotation.z = Math.PI / 2;
  const asseCavity = new THREE.Mesh(
    new THREE.CylinderGeometry(7.2, 7.2, 20, 20, 1, false, -Math.PI * 0.15, Math.PI * 1.3),
    brassCutMat,
  );
  asseCavity.rotation.z = Math.PI / 2;
  const checkPoppetMat = new THREE.MeshStandardMaterial({ color: 0x34d399, roughness: 0.35, emissive: 0x10b981, emissiveIntensity: 0.3 });
  const checkPoppet = new THREE.Mesh(new THREE.CylinderGeometry(5.6, 4.2, 5.5, 18), checkPoppetMat);
  checkPoppet.rotation.z = Math.PI / 2;
  const ventPort = new THREE.Mesh(new THREE.CylinderGeometry(3.2, 3.2, 12, 14), brassMat);
  ventPort.position.set(0, 0, -14);
  asseGroup.add(asseShell, asseCavity, checkPoppet, ventPort);
  root.add(asseGroup);

  // 3. John Guest PP0208E water-split tee group (X = -8)
  const splitGroup = new THREE.Group();
  splitGroup.position.set(-8, 0, 8);
  const acetalMat = new THREE.MeshStandardMaterial({ color: 0xe2e8f0, roughness: 0.42, metalness: 0.05 });
  const colletMat = new THREE.MeshStandardMaterial({ color: 0xff9152, roughness: 0.38 });
  const teeRun = new THREE.Mesh(new THREE.CylinderGeometry(6.8, 6.8, 26, 20), acetalMat);
  teeRun.rotation.z = Math.PI / 2;
  const teeBranch = new THREE.Mesh(new THREE.CylinderGeometry(6.2, 6.2, 16, 20), acetalMat);
  teeBranch.position.set(0, 10, 0);
  teeBranch.rotation.x = Math.PI / 2;
  const vaStub = makeTubeMesh([[0, 16, 0], [0, 32, 0], [-8, 38, 0]], 3.0, pipeMats[4], 14, 10);
  for (const sx of [-13.5, 13.5]) {
    const col = new THREE.Mesh(new THREE.CylinderGeometry(5.2, 5.2, 3.2, 16), colletMat);
    col.rotation.z = Math.PI / 2;
    col.position.x = sx;
    splitGroup.add(col);
  }
  splitGroup.add(teeRun, teeBranch, vaStub);
  root.add(splitGroup);

  // 4. Beduan V-K 12V solenoid cutaway group (X = +42)
  const vkGroup = new THREE.Group();
  vkGroup.position.set(42, 0, 8);
  const bodyMat = new THREE.MeshStandardMaterial({ color: 0xcbd5e1, roughness: 0.45, metalness: 0.15 });
  const coilMat = new THREE.MeshStandardMaterial({ color: 0x1e3a8a, roughness: 0.4, metalness: 0.25 });
  const copperMat = new THREE.MeshStandardMaterial({ color: 0xd97706, roughness: 0.35, metalness: 0.65 });
  const vkBody = new THREE.Mesh(
    new THREE.BoxGeometry(26, 18, 18),
    bodyMat,
  );
  vkBody.position.set(0, 4, 0);
  // Chamber fluid slug visible in front cutaway
  const chamberMat = new THREE.MeshStandardMaterial({ color: 0x3b82f6, roughness: 0.25, emissive: 0x1d4ed8, emissiveIntensity: 0.35 });
  const vkChamber = new THREE.Mesh(new THREE.CylinderGeometry(6.2, 6.2, 14, 20), chamberMat);
  vkChamber.position.set(0, -1, 0);
  // Cutaway solenoid coil housing above body (opening faces -Y toward viewer)
  const coilShell = new THREE.Mesh(
    new THREE.CylinderGeometry(14.5, 14.5, 24, 24, 1, false, Math.PI * 0.45, Math.PI * 1.15),
    coilMat,
  );
  coilShell.rotation.x = Math.PI / 2;
  coilShell.position.set(0, 0, 22);
  const winding = new THREE.Mesh(
    new THREE.CylinderGeometry(11.5, 11.5, 20, 22, 1, false, Math.PI * 0.45, Math.PI * 1.15),
    copperMat,
  );
  winding.rotation.x = Math.PI / 2;
  winding.position.set(0, 0, 22);
  // Moving steel plunger + elastomer diaphragm seat
  const plunger = new THREE.Group();
  const plungerCore = new THREE.Mesh(
    new THREE.CylinderGeometry(4.2, 4.2, 19, 18),
    new THREE.MeshStandardMaterial({ color: 0x94a3b8, roughness: 0.25, metalness: 0.85 }),
  );
  plungerCore.rotation.x = Math.PI / 2;
  plungerCore.position.set(0, 0, 16);
  const seatDisk = new THREE.Mesh(
    new THREE.CylinderGeometry(5.6, 5.6, 3.0, 20),
    new THREE.MeshStandardMaterial({ color: 0x111827, roughness: 0.7 }),
  );
  seatDisk.rotation.x = Math.PI / 2;
  seatDisk.position.set(0, 0, 6);
  plunger.add(plungerCore, seatDisk);

  // Rear tray mounting posts holding V-K
  const postMat = new THREE.MeshStandardMaterial({ color: 0x334155, roughness: 0.65 });
  for (const px of [-9, 9]) {
    const post = new THREE.Mesh(new THREE.CylinderGeometry(3.2, 3.6, 22, 12), postMat);
    post.rotation.x = Math.PI / 2;
    post.position.set(px, 2, -20);
    vkGroup.add(post);
  }
  vkGroup.add(vkBody, vkChamber, coilShell, winding, plunger);
  root.add(vkGroup);

  // Force impulse arrow at water-split tee
  const splitArrow = makeForceArrow(0xff9152);
  root.add(splitArrow.group);

  // Flow tracer spheres moving through the line
  const tracerGeo = new THREE.SphereGeometry(1.7, 10, 10);
  const tracerMat = new THREE.MeshStandardMaterial({ color: 0xe0f2fe, emissive: 0x38bdf8, emissiveIntensity: 0.65 });
  const tracers = Array.from({ length: 10 }, () => {
    const m = new THREE.Mesh(tracerGeo, tracerMat);
    root.add(m);
    return m;
  });

  const tmpColor = new THREE.Color();
  return {
    scenarios: SCENARIOS,
    cameras: CAMERAS,
    params: PARAMS,
    exaggerationLabel: "5× Motion",
    solve: solveVk,
    update(sol, progress, { exaggerated }) {
      const idx = clamp(Math.floor(progress * (sol.frames.length - 1)), 0, sol.frames.length - 1);
      const f = sol.frames[idx];
      const scale = exaggerated ? 5 : 1;

      // Update pipe segment colors from real MOC nodal pressures
      for (let i = 0; i < 6; i++) {
        pressureColor(f.pipePsi[Math.min(i + 1, f.pipePsi.length - 1)], 0, 185, tmpColor);
        pipeMats[i].color.copy(tmpColor);
        pipeMats[i].emissive.copy(tmpColor);
        pipeMats[i].emissiveIntensity = f.pipePsi[Math.min(i + 1, f.pipePsi.length - 1)] > 110 ? 0.45 : 0.18;
      }
      pressureColor(f.pDownPsi, 0, 185, tmpColor);
      pipeMats[6].color.copy(tmpColor);
      pipeMats[6].emissive.copy(tmpColor);
      pressureColor(f.pVkPsi, 0, 185, tmpColor);
      chamberMat.color.copy(tmpColor);
      chamberMat.emissive.copy(tmpColor);

      // Animate ASSE check poppet & V-K solenoid plunger
      checkPoppet.position.x = f.checkClosed ? -3.4 : 2.8;
      checkPoppetMat.color.setHex(f.checkClosed ? 0xf87171 : 0x34d399);
      checkPoppetMat.emissive.setHex(f.checkClosed ? 0xdc2626 : 0x059669);
      plunger.position.z = f.tau * 7.2;

      // Apply structural modal displacement
      splitGroup.position.set(-8 + f.xSplit * scale * 0.7, f.xSplit * scale * 0.45, 8 + Math.abs(f.xSplit) * scale * 0.25);
      vkGroup.position.set(42 + f.xVk * scale, 0, 8 + f.xVk * scale * 0.25);
      asseGroup.position.set(-56 + f.xAsse * scale, 0, 8);

      // Impulse arrow on water-split tee
      const arrowLen = Math.min(36, Math.abs(f.pSplitPsi - sol.pHousePsi) * 0.28);
      splitArrow.set(
        new THREE.Vector3(splitGroup.position.x, splitGroup.position.y - 8, splitGroup.position.z + 10),
        new THREE.Vector3(f.pSplitPsi >= sol.pHousePsi ? 1 : -1, 0, 0.3),
        arrowLen,
      );

      // Flow tracers advecting proportional to flow velocity
      const flowShift = (progress * 12 * (f.qLpm / 3.0)) % 1;
      tracers.forEach((m, i) => {
        const u = (i / tracers.length + flowShift) % 1;
        m.position.set(lerp(-102, 86, u), 0, 8);
        m.visible = f.qLpm > 0.15;
      });

      let phase;
      if (f.tMs < 15) phase = { label: sol.sc.opening ? "STATIC CLOSED" : "STEADY REFILL", tone: "ok" };
      else if (f.pVkPsi > 150) phase = { label: "OVER 150 PSI SURGE", tone: "alert" };
      else if (f.checkClosed && f.pSplitPsi > sol.pHousePsi + 18) phase = { label: "ASSE TRAPPED POCKET", tone: "warn" };
      else if (sol.sc.opening && f.pVkPsi < sol.pHousePsi - 15) phase = { label: "INLET RAREFACTION", tone: "warn" };
      else phase = { label: f.checkClosed ? "LOCKED SETTLE" : "FLOW RING-DOWN", tone: "ok" };

      const ratingNote = sol.peakVkPsi > 150
        ? `<strong>Above 150 psi LLDPE rating:</strong> Multiplex ASSE 1022 slams shut on reversal and traps <strong>${sol.trappedPsi.toFixed(0)} psi</strong> inside the PP0208E water-split pocket (peak ${sol.peakVkPsi.toFixed(0)} psi). Lowering house pressure via an inlet limiter pulls the entire surge inside spec.`
        : `<strong>Inside 150 psi rating:</strong> Peak hits <strong>${sol.peakVkPsi.toFixed(0)} psi</strong> at V-K with <strong>${sol.trappedPsi.toFixed(0)} psi</strong> held downstream of ASSE 1022. Water-split tee kicks ${sol.peakSplitMm.toFixed(2)} mm.`;

      return {
        phase,
        timeLabel: `${f.tMs.toFixed(1)} ms`,
        note: ratingNote,
        kpis: [
          {
            label: "V-K inlet",
            value: `${f.pVkPsi.toFixed(0)} psi`,
            sub: `Peak ${sol.peakVkPsi.toFixed(0)} psi`,
            tone: f.pVkPsi > 150 ? "alert" : f.pVkPsi > 115 ? "warn" : "",
          },
          {
            label: "Water-split pocket",
            value: `${f.pSplitPsi.toFixed(0)} psi`,
            sub: f.checkClosed ? "ASSE check LOCKED" : "ASSE check open",
            tone: f.pSplitPsi > 150 ? "alert" : f.checkClosed && f.pSplitPsi > sol.pHousePsi + 15 ? "warn" : "ok",
          },
          {
            label: "Tee / V-K kick",
            value: `${Math.abs(f.xSplit).toFixed(2)} mm`,
            sub: `Peak ${sol.peakSplitMm.toFixed(2)} / ${sol.peakVkMm.toFixed(2)} mm`,
          },
          {
            label: "Fill flow",
            value: `${f.qLpm.toFixed(2)} L/m`,
            sub: `Plunger ${(f.tau * 100).toFixed(0)}% open`,
          },
        ],
      };
    },
  };
}
