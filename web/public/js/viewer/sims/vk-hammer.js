// High-fidelity V-K refill water-hammer simulation using real enclosure-assembly CAD geometry,
// GPU cutaway planes, 1D two-reach MOC acoustics, and Hermite-coupled elastic tube kinematics.
import * as THREE from "three";
import {
  bindCoupledTube,
  clamp,
  lerp,
  loadAssemblyParts,
  makeForceArrow,
  makeHelixSpring,
  pressureColor,
} from "./common.js";

const ASSEMBLY = "manifold-layout/enclosure-assembly.step";
const PA_PER_PSI = 6894.757;
const RHO = 998.0;
const D_ID = 0.00432;
const AREA = (Math.PI * D_ID * D_ID) / 4;
const WAVE_A = 385.0; // 1/4" LLDPE cold water wave speed (m/s)
const F_DARCY = 0.032;

const SCENARIOS = [
  { id: "refill_stop", label: "Refill Stop", qLpm: 2.15, pOffsetPsi: 0, tCloseScale: 1.0, opening: false },
  { id: "pour_interrupt", label: "Pour Interrupt", qLpm: 2.55, pOffsetPsi: 7, tCloseScale: 0.78, opening: false },
  { id: "refill_start", label: "Refill Start", qLpm: 2.15, pOffsetPsi: 0, tCloseScale: 1.25, opening: true },
];

// Cameras in real machine coordinates (mm): ASSE at (29, 412, 325), Water-Split at (28, 314, 333), V-K at (78, 325, 299)
const CAMERAS = [
  { id: "valve", label: "V-K & Water-Split", pos: [148, 172, 386], target: [48, 322, 314] },
  { id: "split", label: "Water-Split Tee", pos: [30, 212, 382], target: [28, 314, 332] },
  { id: "asse", label: "ASSE 1022 Check", pos: [118, 376, 376], target: [29, 405, 326] },
  { id: "overview", label: "Full Rear Deck", pos: [122, 128, 462], target: [16, 355, 302] },
];

const PARAMS = [
  { id: "housePsi", label: "House tap pressure", min: 40, max: 80, step: 1, value: 58, format: (v) => `${v} psi` },
  { id: "closeMs", label: "Solenoid actuation time", min: 6, max: 32, step: 1, value: 14, format: (v) => `${v} ms` },
  { id: "inletLimiter", type: "toggle", quick: true, label: "45 psi Limiter", value: false },
  { id: "cutaway", type: "toggle", quick: true, label: "Cutaway", value: true },
];

function solveVk(scenarioId, params) {
  const sc = SCENARIOS.find((s) => s.id === scenarioId) || SCENARIOS[0];
  const rawHousePsi = (params.housePsi ?? 58) + sc.pOffsetPsi;
  const limited = !!params.inletLimiter;
  const pHousePsi = limited ? Math.min(rawHousePsi, 45.0) : rawHousePsi;
  const pHouse = pHousePsi * PA_PER_PSI;
  const tEvent = 0.015;
  const tAct = Math.max(0.005, ((params.closeMs ?? 14) * sc.tCloseScale) / 1000);
  const tTotal = 0.14;

  // Reach 1: house supply -> TAP bulkhead -> ASSE 1022 inlet (L1 = 2.00 m, N1 = 20)
  // Reach 2: ASSE outlet -> PP0208E water-split -> V-K inlet (L2 = 0.30 m, N2 = 6)
  const N1 = 20, N2 = 6;
  const dx1 = 2.0 / N1;
  const dx2 = 0.30 / N2;
  const dt = dx2 / WAVE_A; // 0.130 ms fine step
  const sub1 = Math.max(1, Math.round(dx1 / dx2)); // 2:1 spatial ratio
  const B = WAVE_A / (9.81 * AREA);
  const R1 = (F_DARCY * dx1) / (2 * 9.81 * D_ID * AREA * AREA);
  const R2 = (F_DARCY * dx2) / (2 * 9.81 * D_ID * AREA * AREA);
  const hRes = pHouse / (RHO * 9.81);
  // Inlet limiter trims refill peak flow slightly via lower inlet assist
  const flowScale = limited ? Math.sqrt(pHousePsi / Math.max(45, rawHousePsi)) : 1.0;
  const qTarget = (sc.qLpm * flowScale) / 60000;
  const qInit = sc.opening ? 0 : qTarget;

  const dhValveOpen = (11.0 * PA_PER_PSI) / (RHO * 9.81);
  const cvBase = qTarget / Math.sqrt(Math.max(1e-6, dhValveOpen));
  const hDownBase = Math.max(1.5, hRes - dhValveOpen - (N1 * R1 + N2 * R2) * qTarget * qTarget);

  const H1 = new Float64Array(N1 + 1);
  const Q1 = new Float64Array(N1 + 1);
  const H2 = new Float64Array(N2 + 1);
  const Q2 = new Float64Array(N2 + 1);
  for (let i = 0; i <= N1; i++) {
    Q1[i] = qInit;
    H1[i] = hRes - i * R1 * qInit * Math.abs(qInit);
  }
  for (let i = 0; i <= N2; i++) {
    Q2[i] = qInit;
    H2[i] = H1[N1] - i * R2 * qInit * Math.abs(qInit);
  }
  const H1n = new Float64Array(N1 + 1), Q1n = new Float64Array(N1 + 1);
  const H2n = new Float64Array(N2 + 1), Q2n = new Float64Array(N2 + 1);

  // Coupled 3-DOF damped structural states (mm): water-split tee (free on 3 LLDPE tubes), V-K on rear posts, ASSE in snap-cap
  let xSplit = 0, vSplit = 0;
  let ySplit = 0, vySplit = 0;
  let xVk = 0, vVk = 0;
  let yAsse = 0, vyAsse = 0;
  const wSplit = 2 * Math.PI * 64, zSplit = 0.09, kSplit = 18.0; // N/mm effective 3-tube clamp stiffness
  const wVk = 2 * Math.PI * 115, zVk = 0.095, kVk = 64.0;
  const wAsse = 2 * Math.PI * 145, zAsse = 0.11, kAsse = 92.0;

  const steps = Math.floor(tTotal / dt);
  const frames = [];
  let peakVkPsi = 0, peakSplitPsi = 0, peakSplitMm = 0, peakVkMm = 0, trappedPsi = pHousePsi;
  let peakTMs = 22, peakColletN = 0;

  for (let step = 0; step <= steps; step++) {
    const t = step * dt;
    let tau;
    if (sc.opening) {
      tau = t < tEvent ? 0 : t > tEvent + tAct ? 1 : (1 - Math.cos(Math.PI * (t - tEvent) / tAct)) * 0.5;
    } else {
      const u = clamp((t - tEvent) / tAct, 0, 1);
      tau = Math.pow(1 - u, 1.45);
    }

    const pVkPsi = (H2[N2] * RHO * 9.81) / PA_PER_PSI;
    const pSplitPsi = (H2[3] * RHO * 9.81) / PA_PER_PSI;
    const pAsseOutPsi = (H2[0] * RHO * 9.81) / PA_PER_PSI;
    const pUpPsi = (H1[N1] * RHO * 9.81) / PA_PER_PSI;
    const checkClosed = Q2[0] <= 1e-9 && H2[0] > H1[N1] + 0.05;
    const pDownPsi = sc.opening
      ? lerp(14.0, (hDownBase * RHO * 9.81) / PA_PER_PSI, tau)
      : lerp((hDownBase * RHO * 9.81) / PA_PER_PSI, 3.8, 1 - tau);

    // Axial blow-out load on a 1/4" OD (6.35 mm, 31.7 mm^2) collet inside PP0208E
    const colletLoadN = Math.max(0, pSplitPsi * PA_PER_PSI) * 3.167e-5;
    const splitDisp = Math.hypot(xSplit, ySplit);
    if (pVkPsi > peakVkPsi) { peakVkPsi = pVkPsi; peakTMs = t * 1000; }
    if (pSplitPsi > peakSplitPsi) peakSplitPsi = pSplitPsi;
    if (splitDisp > peakSplitMm) peakSplitMm = splitDisp;
    if (Math.abs(xVk) > peakVkMm) peakVkMm = Math.abs(xVk);
    if (colletLoadN > peakColletN) peakColletN = colletLoadN;
    if (t > tTotal * 0.72) trappedPsi = pSplitPsi;

    if (step % 4 === 0 || step === steps) {
      const r2Psi = Array.from(H2, (h) => (h * RHO * 9.81) / PA_PER_PSI);
      frames.push({
        tMs: t * 1000,
        tau,
        pVkPsi,
        pSplitPsi,
        pAsseOutPsi,
        pUpPsi,
        pDownPsi,
        qLpm: Q2[N2] * 60000,
        checkClosed,
        colletLoadN,
        xSplit,
        ySplit,
        xVk,
        yAsse,
        r2Psi,
      });
    }

    // Advance Reach 1 on its coarser CFL cadence (every sub1 steps)
    if (step % sub1 === 0) {
      for (let i = 1; i < N1; i++) {
        const Cp = H1[i - 1] + B * Q1[i - 1] - R1 * Q1[i - 1] * Math.abs(Q1[i - 1]);
        const Cm = H1[i + 1] - B * Q1[i + 1] + R1 * Q1[i + 1] * Math.abs(Q1[i + 1]);
        H1n[i] = 0.5 * (Cp + Cm);
        Q1n[i] = (Cp - Cm) / (2 * B);
      }
      H1n[0] = hRes;
      const Cm10 = H1[1] - B * Q1[1] + R1 * Q1[1] * Math.abs(Q1[1]);
      Q1n[0] = (H1n[0] - Cm10) / B;
      H1n[N1] = H1[N1]; Q1n[N1] = Q1[N1];
      H1.set(H1n); Q1.set(Q1n);
    }

    // Advance Reach 2 interior
    for (let i = 1; i < N2; i++) {
      const Cp = H2[i - 1] + B * Q2[i - 1] - R2 * Q2[i - 1] * Math.abs(Q2[i - 1]);
      const Cm = H2[i + 1] - B * Q2[i + 1] + R2 * Q2[i + 1] * Math.abs(Q2[i + 1]);
      H2n[i] = 0.5 * (Cp + Cm);
      Q2n[i] = (Cp - Cm) / (2 * B);
    }

    // ASSE 1022 check valve junction between Reach 1 right (N1) and Reach 2 left (0)
    const CpCheck = H1[N1 - 1] + B * Q1[N1 - 1] - R1 * Q1[N1 - 1] * Math.abs(Q1[N1 - 1]);
    const CmCheck = H2[1] - B * Q2[1] + R2 * Q2[1] * Math.abs(Q2[1]);
    const qTry = (CpCheck - CmCheck) / (2 * B);
    if (qTry > 0) {
      Q1[N1] = qTry; Q2n[0] = qTry;
      const hJ = 0.5 * (CpCheck + CmCheck);
      H1[N1] = hJ; H2n[0] = hJ;
    } else {
      Q1[N1] = 0; Q2n[0] = 0;
      H1[N1] = CpCheck;
      H2n[0] = Math.max(-9.2, CmCheck - 0.0009 * (H2[0] - hRes));
    }

    // V-K valve right boundary
    const CpV = H2[N2 - 1] + B * Q2[N2 - 1] - R2 * Q2[N2 - 1] * Math.abs(Q2[N2 - 1]);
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

    H2.set(H2n); Q2.set(Q2n);

    // Physical hydraulic thrust vectors (N):
    // Water-split turns flow 90° from -Y (ASSE stub) into +X (to V-K), so surge kicks the tee toward (-Y, -X)!
    const dpSplitPa = (H2[3] - hRes) * RHO * 9.81;
    const dpVkPa = (H2[N2] - hRes) * RHO * 9.81;
    const dpAssePa = (H2[0] - H1[N1]) * RHO * 9.81;

    const fxSplit = -dpSplitPa * (1.25 * AREA);
    const fySplit = -dpSplitPa * (1.45 * AREA);
    // V-K turns flow 90° from +X (`tee-fold`) down into -Z (`vk-solenoid` top port) + plunger seat shock
    const fxVk = dpVkPa * (1.35 * AREA) + (!sc.opening && Math.abs(t - (tEvent + tAct)) < 0.002 ? 5.5 : 0);
    // ASSE check slam kicks along +Y toward rear wall bulkhead
    const fyAsse = dpAssePa * (1.6 * AREA);

    const axS = (fxSplit / kSplit - xSplit) * wSplit * wSplit - 2 * zSplit * wSplit * vSplit;
    vSplit += axS * dt; xSplit += vSplit * dt;
    const ayS = (fySplit / kSplit - ySplit) * wSplit * wSplit - 2 * zSplit * wSplit * vySplit;
    vySplit += ayS * dt; ySplit += vySplit * dt;
    const axV = (fxVk / kVk - xVk) * wVk * wVk - 2 * zVk * wVk * vVk;
    vVk += axV * dt; xVk += vVk * dt;
    const ayA = (fyAsse / kAsse - yAsse) * wAsse * wAsse - 2 * zAsse * wAsse * vyAsse;
    vyAsse += ayA * dt; yAsse += vyAsse * dt;
  }

  const yMax = Math.max(180, Math.ceil((peakVkPsi + 18) / 20) * 20);
  return {
    sc,
    frames,
    tTotalMs: tTotal * 1000,
    cycleSec: 5.4,
    peakVkPsi,
    peakSplitPsi,
    trappedPsi,
    peakSplitMm,
    peakVkMm,
    peakColletN,
    pHousePsi,
    limited,
    cutaway: !!params.cutaway,
    markers: [
      { label: "Steady", progress: 0.05 },
      { label: sc.opening ? "Valve opens" : "Hammer peak", progress: clamp(peakTMs / (tTotal * 1000), 0.14, 0.50) },
      { label: sc.opening ? "Flow settles" : "Trapped pocket", progress: 0.86 },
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
      { color: "#38bdf8", label: "Low / suction" },
      { color: "#3b82f6", label: "House (~58 psi)" },
      { color: "#fbbf24", label: "100–145 psi" },
      { color: "#f43f5e", label: ">150 psi surge" },
    ],
    facts: [
      { source: "repo", label: "Geometry source", value: "enclosure-assembly.step" },
      { source: "repo", label: "Refill cycle (CLO→CHI)", value: "~338 mL (~1/glass)" },
      { source: "repo", label: "Upstream check / split", value: "Multiplex 1022 → PP0208E" },
      { source: "repo", label: "1/4″ collet pressure area", value: "31.7 mm² (OD 6.35 mm)" },
      { source: "model", label: "Effective house supply", value: `${pHousePsi.toFixed(0)} psi${limited ? " (45 psi limiter)" : ""}` },
    ],
  };
}

export async function createSim(root, { signal }) {
  // GPU cutaway clipping planes slicing open the real ASSE 1022 and Beduan V-K bodies toward the front viewer
  const asseClip = new THREE.Plane(new THREE.Vector3(-1, 0, 0), 28.8); // slices east half of ASSE open
  const vkClip = new THREE.Plane(new THREE.Vector3(0, 1, 0), -309.5); // slices front (-Y) face of V-K open

  // Load REAL published CAD parts straight from enclosure-assembly.step at their exact installed coordinates!
  const parts = await loadAssemblyParts(ASSEMBLY, [
    // Context deck & mounts
    { key: "lid", name: "cold-core/foam-cap-lid-top", opacity: 0.34, color: 0x3b5288, preserveColor: false },
    { key: "pump", name: "cold-core/g-ganen-pump", opacity: 0.45, color: 0x64748b, preserveColor: false },
    { key: "pumpCap", name: "cold-core/pump-snap-cap", opacity: 0.35, color: 0x475569, preserveColor: false },
    { key: "bulkhead", name: "bulkhead-water" },
    { key: "gagira", name: "gagira-coupling", metalness: 0.65, roughness: 0.32 },
    { key: "asseCap", name: "asse-snap-cap", opacity: 0.32, color: 0x475569, preserveColor: false },
    { key: "asseDrain", name: "asse-drain-adapter", opacity: 0.72 },
    { key: "reg", name: "flow-regulator", opacity: 0.78 },
    { key: "regCap", name: "regulator-snap-cap", opacity: 0.30, color: 0x475569, preserveColor: false },
    // Moving pressurized fitting assemblies
    { key: "asse", name: "asse1022-assembly", metalness: 0.68, roughness: 0.30, clippingPlanes: [asseClip] },
    { key: "pi45", name: "jg-pi4512f6s" },
    { key: "pp06", name: "jg-pp061208w" },
    { key: "split", name: "water-split", roughness: 0.38 },
    { key: "teeFold", name: "tee-fold", roughness: 0.40 },
    { key: "vk", name: "vk-solenoid", roughness: 0.45, clippingPlanes: [vkClip] },
    { key: "lowValveElb", name: "lower-valve-elbow" },
    { key: "lowPumpElb", name: "cold-core/lower-pump-elbow" },
    { key: "suctionRed", name: "cold-core/suction-reducer", opacity: 0.85 },
    // REAL published CAD tubes (deformed by clamped Hermite coupling + live MOC vertex pressure colors!)
    { key: "stubTube", name: "tube-above-core-water-split-stub", keepBase: true, vertexColors: true, preserveColor: false, roughness: 0.32 },
    { key: "vkLinkTube", name: "tube-above-core-tee-vk-link", keepBase: true, vertexColors: true, preserveColor: false, roughness: 0.32 },
    { key: "regLinkTube", name: "tube-above-core-tee-regulator", keepBase: true, vertexColors: true, preserveColor: false, roughness: 0.32 },
    { key: "suctionTube", name: "cold-core/suction-tube", keepBase: true, vertexColors: true, preserveColor: false, roughness: 0.35 },
  ], signal);

  // Organize moving subassemblies so rigid assemblies translate cleanly together
  const staticGroup = new THREE.Group();
  for (const k of ["lid", "pump", "pumpCap", "bulkhead", "gagira", "asseCap", "asseDrain", "reg", "regCap", "suctionRed"]) {
    staticGroup.add(parts[k].group);
  }
  root.add(staticGroup);

  const asseGroup = new THREE.Group();
  asseGroup.add(parts.asse.group, parts.pi45.group, parts.pp06.group);
  // Internal machined ASSE 1022 check poppet & spring right on the ASSE axis (X=28.8, Y=398..430, Z=331.2)
  const asseInternal = new THREE.Group();
  const checkPoppetMat = new THREE.MeshStandardMaterial({ color: 0x34d399, emissive: 0x059669, emissiveIntensity: 0.4, roughness: 0.3 });
  const checkPoppet = new THREE.Mesh(new THREE.CylinderGeometry(5.2, 4.0, 5.5, 20), checkPoppetMat);
  checkPoppet.position.set(28.8, 412, 331.2);
  const checkSpring = makeHelixSpring(3.4, 14, 5.5, 0.55, 0xe2e8f0);
  checkSpring.rotation.x = Math.PI / 2;
  checkSpring.position.set(28.8, 397, 331.2);
  asseInternal.add(checkPoppet, checkSpring);
  asseGroup.add(asseInternal);
  root.add(asseGroup);

  const splitGroup = new THREE.Group();
  splitGroup.add(parts.split.group);
  root.add(splitGroup);

  const vkGroup = new THREE.Group();
  vkGroup.add(parts.teeFold.group, parts.vk.group, parts.lowValveElb.group, parts.lowPumpElb.group);
  // Internal V-K solenoid plunger, copper coil winding, return spring & diaphragm right on vk-solenoid's real axis!
  // vk-solenoid axis: X=77.76, Z=298.68, coil extends along +Y (298..352), ports run Z=328 (inlet) -> Z=269 (outlet)
  const vkInternal = new THREE.Group();
  const vkChamberMat = new THREE.MeshStandardMaterial({ color: 0x3b82f6, emissive: 0x1d4ed8, emissiveIntensity: 0.35, roughness: 0.25 });
  const vkChamber = new THREE.Mesh(new THREE.CylinderGeometry(5.6, 5.6, 18, 20), vkChamberMat);
  vkChamber.rotation.x = Math.PI / 2;
  vkChamber.position.set(77.76, 307.5, 306.5);
  const vkPlunger = new THREE.Group();
  const armature = new THREE.Mesh(
    new THREE.CylinderGeometry(4.0, 4.0, 22, 18),
    new THREE.MeshStandardMaterial({ color: 0xe2e8f0, metalness: 0.85, roughness: 0.22 }),
  );
  armature.position.set(77.76, 326, 298.7);
  const diaphragm = new THREE.Mesh(
    new THREE.CylinderGeometry(5.8, 5.8, 2.8, 20),
    new THREE.MeshStandardMaterial({ color: 0xff6b35, roughness: 0.6 }),
  );
  diaphragm.position.set(77.76, 313, 298.7);
  vkPlunger.add(armature, diaphragm);
  const vkSpring = makeHelixSpring(4.8, 16, 6, 0.6, 0xf8fafc);
  vkSpring.rotation.x = -Math.PI / 2;
  vkSpring.position.set(77.76, 342, 298.7);
  vkInternal.add(vkChamber, vkPlunger, vkSpring);
  vkGroup.add(vkInternal);
  root.add(vkGroup);

  // Add the 4 real CAD tubes and bind each with clamped Hermite-beam coupling between its exact port endpoints!
  for (const k of ["stubTube", "vkLinkTube", "regLinkTube", "suctionTube"]) root.add(parts[k].group);

  const stubCoupled = bindCoupledTube(parts.stubTube.entries, [
    [28.6, 352.2, 331.0], // s=0: ASSE outlet reducer (jg-pp061208w)
    [28.4, 311.3, 331.4], // s=1: water-split tee branch collet
  ]);
  const vkLinkCoupled = bindCoupledTube(parts.vkLinkTube.entries, [
    [32.0, 307.8, 333.8], // s=0: water-split east collet
    [73.6, 307.8, 334.0], // s=1: tee-fold / V-K top inlet
  ]);
  const regLinkCoupled = bindCoupledTube(parts.regLinkTube.entries, [
    [24.8, 307.7, 332.5], // s=0: water-split west collet
    [-6.8, 307.7, 332.5], // s=1: stationary flow-regulator inlet
  ]);
  const suctionCoupled = bindCoupledTube(parts.suctionTube.entries, [
    [45.6, 335.0, 274.0], // s=0: V-K downstream suction elbow/reducer side
    [9.6, 334.8, 274.5],  // s=1: stationary G Ganen pump suction barb
  ]);

  // Subtle force impulse arrow on water-split tee
  const splitArrow = makeForceArrow(0xff9152);
  root.add(splitArrow.group);

  // Reusable displacement vectors
  const vZero = new THREE.Vector3(0, 0, 0);
  const dAsse = new THREE.Vector3();
  const dSplit = new THREE.Vector3();
  const dVk = new THREE.Vector3();
  const bowStub = new THREE.Vector3();
  const bowVkLink = new THREE.Vector3();
  const tmpColor = new THREE.Color();

  // Helper to evaluate continuous Reach 2 pressure along s in [0, 1]
  function sampleReach2(r2Psi, s) {
    const pos = clamp(s, 0, 1) * (r2Psi.length - 1);
    const i0 = Math.floor(pos);
    const i1 = Math.min(r2Psi.length - 1, i0 + 1);
    return lerp(r2Psi[i0], r2Psi[i1], pos - i0);
  }

  return {
    scenarios: SCENARIOS,
    cameras: CAMERAS,
    params: PARAMS,
    exaggerationLabel: "4× Motion",
    solve: solveVk,
    update(sol, progress, { exaggerated }) {
      const idx = clamp(Math.floor(progress * (sol.frames.length - 1)), 0, sol.frames.length - 1);
      const f = sol.frames[idx];
      const scale = exaggerated ? 4.0 : 1.0;

      // Toggle GPU cutaway planes cleanly on ASSE 1022 and Beduan V-K
      const cutOn = sol.cutaway;
      for (const e of parts.asse.entries) e.mat.clippingPlanes = cutOn ? [asseClip] : [];
      for (const e of parts.vk.entries) e.mat.clippingPlanes = cutOn ? [vkClip] : [];
      asseInternal.visible = cutOn;
      vkInternal.visible = cutOn;

      // Rigid assembly displacements (exact physical directions in machine space!)
      dAsse.set(0, f.yAsse * scale, 0);
      dSplit.set(f.xSplit * scale, f.ySplit * scale, 0);
      dVk.set(f.xVk * scale, 0, -Math.abs(f.xVk) * scale * 0.25);

      asseGroup.position.copy(dAsse);
      splitGroup.position.copy(dSplit);
      vkGroup.position.copy(dVk);

      // Update EVERY real CAD tube with clamped Hermite coupling (0.000 mm end-gap!) + continuous MOC wave color!
      const dpNorm = clamp((f.pSplitPsi - sol.pHousePsi) / 140, -0.5, 1.4);
      bowStub.set(-dpNorm * (exaggerated ? 0.9 : 0.12), 0, dpNorm * (exaggerated ? 0.6 : 0.08));
      bowVkLink.set(0, -dpNorm * (exaggerated ? 0.8 : 0.1), dpNorm * (exaggerated ? 0.7 : 0.09));

      stubCoupled.update(dAsse, dSplit, (s, out) => {
        pressureColor(sampleReach2(f.r2Psi, s * 0.5), 0, 185, out);
      }, bowStub);

      vkLinkCoupled.update(dSplit, dVk, (s, out) => {
        pressureColor(sampleReach2(f.r2Psi, 0.5 + s * 0.5), 0, 185, out);
      }, bowVkLink);

      regLinkCoupled.update(dSplit, vZero, (s, out) => {
        pressureColor(lerp(f.pSplitPsi, f.pSplitPsi * 0.96, s), 0, 185, out);
      });

      suctionCoupled.update(dVk, vZero, (s, out) => {
        pressureColor(lerp(f.pDownPsi, Math.max(2, f.pDownPsi - 2), s), 0, 185, out);
      });

      // Animate internal ASSE check poppet & V-K solenoid plunger + spring compression
      checkPoppet.position.y = f.checkClosed ? 415.5 : 408.5;
      checkPoppetMat.color.setHex(f.checkClosed ? 0xf87171 : 0x34d399);
      checkPoppetMat.emissive.setHex(f.checkClosed ? 0xdc2626 : 0x059669);
      checkSpring.scale.z = f.checkClosed ? 1.12 : 0.78;

      vkPlunger.position.y = f.tau * 5.2; // retracts into coil (+Y) when energized
      vkSpring.scale.z = 1.0 - f.tau * 0.32;
      pressureColor(f.pVkPsi, 0, 185, tmpColor);
      vkChamberMat.color.copy(tmpColor);
      vkChamberMat.emissive.copy(tmpColor);

      // Thrust vector on the real PP0208E water-split tee
      const arrowLen = Math.min(28, Math.abs(f.pSplitPsi - sol.pHousePsi) * 0.22);
      splitArrow.set(
        new THREE.Vector3(28.4 + dSplit.x, 313 + dSplit.y, 344.5),
        new THREE.Vector3(f.pSplitPsi >= sol.pHousePsi ? -0.7 : 0.7, f.pSplitPsi >= sol.pHousePsi ? -0.7 : 0.7, 0.15),
        arrowLen,
      );

      let phase;
      if (f.tMs < 15) phase = { label: sol.sc.opening ? "STATIC CLOSED" : "STEADY REFILL", tone: "ok" };
      else if (f.pVkPsi > 150) phase = { label: "OVER 150 PSI SURGE", tone: "alert" };
      else if (f.checkClosed && f.pSplitPsi > sol.pHousePsi + 18) phase = { label: "ASSE TRAPPED POCKET", tone: "warn" };
      else if (sol.sc.opening && f.pVkPsi < sol.pHousePsi - 15) phase = { label: "INLET RAREFACTION", tone: "warn" };
      else phase = { label: f.checkClosed ? "LOCKED SETTLE" : "FLOW RING-DOWN", tone: "ok" };

      const note = sol.peakVkPsi > 150
        ? `<strong>Above 150 psi LLDPE rating:</strong> Multiplex ASSE 1022 locks on reversal, trapping <strong>${sol.trappedPsi.toFixed(0)} psi</strong> in the PP0208E water-split pocket (peak ${sol.peakVkPsi.toFixed(0)} psi, ${sol.peakColletN.toFixed(1)} N collet push). Toggle <strong>45 psi Limiter</strong> to test the inlet pressure-limiting valve mitigation.`
        : `<strong>Inside 150 psi rating${sol.limited ? " (45 psi limiter ON)" : ""}:</strong> Peak hits <strong>${sol.peakVkPsi.toFixed(0)} psi</strong> at V-K with <strong>${sol.trappedPsi.toFixed(0)} psi</strong> held downstream of ASSE 1022 (${sol.peakColletN.toFixed(1)} N collet load, ${sol.peakSplitMm.toFixed(2)} mm tee flex).`;

      return {
        phase,
        timeLabel: `${f.tMs.toFixed(1)} ms`,
        note,
        kpis: [
          {
            label: "V-K inlet",
            value: `${f.pVkPsi.toFixed(0)} psi`,
            sub: `Peak ${sol.peakVkPsi.toFixed(0)} psi`,
            tone: f.pVkPsi > 150 ? "alert" : f.pVkPsi > 115 ? "warn" : "ok",
          },
          {
            label: "Water-split pocket",
            value: `${f.pSplitPsi.toFixed(0)} psi`,
            sub: f.checkClosed ? "ASSE check LOCKED" : "ASSE check open",
            tone: f.pSplitPsi > 150 ? "alert" : f.checkClosed && f.pSplitPsi > sol.pHousePsi + 15 ? "warn" : "ok",
          },
          {
            label: "Collet / tee flex",
            value: `${f.colletLoadN.toFixed(1)} N`,
            sub: `Tee ${Math.hypot(f.xSplit, f.ySplit).toFixed(2)} mm · V-K ${Math.abs(f.xVk).toFixed(2)} mm`,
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
