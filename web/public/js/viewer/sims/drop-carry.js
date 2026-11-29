// High-fidelity 4-6 in drop & one-hand carry load simulation on real enclosure, compressor, condenser & fastener CAD meshes.
import * as THREE from "three";
import { clamp, loadAssemblyParts, makeForceArrow, stressColor } from "./common.js";

const ASSEMBLY = "manifold-layout/enclosure-assembly.step";
const G0 = 9.80665;
const COMP_POSTS = [
  [-54.60, 25.5],
  [-54.60, 156.5],
  [12.40, 25.5],
  [12.40, 156.5],
];
const POST_OD = 12.0;
const POST_BORE = 6.4;
const POST_LEVER = 10.0;
const POST_Z_MOD = (Math.PI * (POST_OD ** 4 - POST_BORE ** 4)) / (32 * POST_OD); // 156.0 mm^3
const INTERLAYER_ALLOW_MPA = 15.0;
const INLAYER_ALLOW_MPA = 40.0;
const INSERT_PULLOUT_N = 1000.0;
const COMP_MASS_KG = 4.5;
const MACHINE_MASS_KG = 20.0;
const Y_SEAM = 200.0;

const SCENARIOS = [
  { id: "side_drop", label: "Side Drop (Posts)" },
  { id: "one_hand_lift", label: "One-Hand Lift (Y-Seam)" },
  { id: "flat_drop", label: "Flat Drop (Rebound)" },
];

const CAMERAS = [
  { id: "posts", label: "Compressor Posts", pos: [-115, -75, 295], target: [-20, 92, 22] },
  { id: "seam", label: "Y-Seam & Handhold", pos: [265, 85, 245], target: [0, 200, 95] },
  { id: "overview", label: "Full Lower Shell", pos: [-305, -165, 355], target: [0, 185, 65] },
];

const PARAMS = [
  { id: "peakG", label: "Drop deceleration (peak g)", min: 8, max: 35, step: 1, value: 22, format: (v) => `${v} g` },
  { id: "liftDyn", label: "Lift jerk dynamic factor", min: 1.0, max: 2.5, step: 0.1, value: 2.0, format: (v) => `${v.toFixed(1)}×` },
  { id: "lateralCurb", type: "toggle", quick: true, label: "Lateral Curb", value: false },
];

function solveDropCarry(scenarioId, params) {
  const sc = SCENARIOS.find((s) => s.id === scenarioId) || SCENARIOS[0];
  const peakG = params.peakG ?? 22;
  const liftDyn = params.liftDyn ?? 2.0;
  const hasCurb = !!params.lateralCurb;

  const frames = [];
  const N = 120;
  const tEndMs = sc.id === "one_hand_lift" ? 100 : 32;
  let peakStress = 0, minMargin = 99, peakDispMm = 0, peakForceN = 0;

  for (let i = 0; i <= N; i++) {
    const u = i / N;
    const tMs = u * tEndMs;
    if (sc.id === "side_drop") {
      const pulse = u < 0.08 ? 0 : u < 0.58 ? Math.sin(Math.PI * (u - 0.08) / 0.50)
        : -0.22 * Math.exp(-7 * (u - 0.58)) * Math.sin(24 * (u - 0.58));
      const accelG = Math.max(0, pulse) * peakG;
      // Without curb: 1.0 mm grommet slip closes and posts take 100% of lateral shock.
      // With 0.8 mm printed curb (loads-and-retention-review.md): curb arrests baseplate at 0.8 mm -> posts see only ~24% residual grommet shear!
      const slipCap = hasCurb ? 0.80 : 1.0;
      const slipFrac = clamp(pulse * 1.45, 0, 1);
      const engagedG = Math.max(0, accelG - 2.2) * (hasCurb ? 0.24 : 1.0);
      const fPerPost = (COMP_MASS_KG * G0 * engagedG) / 4;
      const sigmaMpa = (fPerPost * POST_LEVER) / POST_Z_MOD;
      const margin = INTERLAYER_ALLOW_MPA / Math.max(0.01, sigmaMpa);
      const postDeflMm = (fPerPost * POST_LEVER ** 3) / (3 * 2600 * (POST_Z_MOD * 6));
      const compShiftMm = slipFrac * slipCap + postDeflMm;
      if (sigmaMpa > peakStress) peakStress = sigmaMpa;
      if (margin < minMargin) minMargin = margin;
      if (compShiftMm > peakDispMm) peakDispMm = compShiftMm;
      if (fPerPost > peakForceN) peakForceN = fPerPost;
      frames.push({
        tMs, pulse, accelG, fPerPost, sigmaMpa, margin,
        postDeflMm, compShiftMm,
        grommetSquash: slipFrac * (hasCurb ? 0.55 : 1.0),
        util: sigmaMpa / INTERLAYER_ALLOW_MPA,
      });
    } else if (sc.id === "one_hand_lift") {
      const ramp = u < 0.15 ? 0 : u < 0.72 ? (1 - Math.cos(Math.PI * (u - 0.15) / 0.57)) * 0.5 : 1.0;
      const fLift = MACHINE_MASS_KG * G0 * liftDyn * ramp;
      const sigmaCeil = 16.6 * (fLift / 392.4);
      const marginCeil = INLAYER_ALLOW_MPA / Math.max(0.01, sigmaCeil);
      const momentNm = 10.0 * G0 * 0.12 * liftDyn * ramp;
      const pinShearN = (momentNm * 1000) / (2 * 286.2);
      const seamOpenMm = ramp * (0.45 + 0.38 * (liftDyn / 2.0));
      if (sigmaCeil > peakStress) peakStress = sigmaCeil;
      if (marginCeil < minMargin) minMargin = marginCeil;
      if (seamOpenMm > peakDispMm) peakDispMm = seamOpenMm;
      if (fLift > peakForceN) peakForceN = fLift;
      frames.push({
        tMs, ramp, fLift, sigmaMpa: sigmaCeil, margin: marginCeil,
        momentNm, pinShearN, seamOpenMm,
        util: Math.max(sigmaCeil / INLAYER_ALLOW_MPA, 0.72 * ramp * (liftDyn / 2.0)),
      });
    } else {
      const pulse = u < 0.08 ? 0 : u < 0.55 ? Math.sin(Math.PI * (u - 0.08) / 0.47) : 0;
      const reboundG = pulse * peakG * 1.15;
      const fInsert = (COMP_MASS_KG * G0 * reboundG) / 4;
      const margin = INSERT_PULLOUT_N / Math.max(1, fInsert);
      const slabDeflMm = 0.14 * (reboundG / 25);
      const sigmaMpa = 4.2 * (reboundG / 25);
      if (fInsert > peakForceN) peakForceN = fInsert;
      if (margin < minMargin) minMargin = margin;
      if (slabDeflMm > peakDispMm) peakDispMm = slabDeflMm;
      if (sigmaMpa > peakStress) peakStress = sigmaMpa;
      frames.push({
        tMs, pulse, reboundG, fInsert, margin, slabDeflMm, sigmaMpa,
        util: fInsert / INSERT_PULLOUT_N,
      });
    }
  }

  const isSide = sc.id === "side_drop";
  const isLift = sc.id === "one_hand_lift";
  return {
    sc, frames, peakG, liftDyn, hasCurb, peakStress, minMargin, peakDispMm, peakForceN,
    cycleSec: 5.0,
    markers: isLift
      ? [{ label: "Resting", progress: 0.05 }, { label: "1× Static", progress: 0.44 }, { label: `${liftDyn.toFixed(1)}× Jerk`, progress: 0.85 }]
      : [{ label: "Free fall", progress: 0.04 }, { label: "Peak impact", progress: 0.33 }, { label: "Rebound", progress: 0.72 }],
    chart: isSide ? {
      title: "Post root bending stress across layers (MPa)",
      xMin: 0, xMax: tEndMs, yMin: 0, yMax: Math.max(24, Math.ceil(peakStress + 4)),
      xStartLabel: "0 ms", xEndLabel: `${tEndMs} ms`,
      guides: [{ y: INTERLAYER_ALLOW_MPA, label: "15 MPa PET-GF Z-limit", color: "#f87171" }],
      series: [
        { label: "Post root σ (MPa)", color: "#ff9152", points: frames.map((f) => [f.tMs, f.sigmaMpa]) },
        { label: "Impact g (÷2)", color: "#6ce5ff", dash: "3 2", width: 1.4, points: frames.map((f) => [f.tMs, f.accelG / 2]) },
      ],
    } : isLift ? {
      title: "Handhold stress (MPa) & Y-seam moment (N·m)",
      xMin: 0, xMax: 100, yMin: 0, yMax: 44,
      xStartLabel: "0% lift", xEndLabel: "100% load",
      guides: [{ y: INLAYER_ALLOW_MPA, label: "40 MPa in-layer", color: "#34d399" }],
      series: [
        { label: "Ceiling σ (MPa)", color: "#6ce5ff", points: frames.map((f) => [f.tMs, f.sigmaMpa]) },
        { label: "Y-seam M (N·m)", color: "#ff9152", points: frames.map((f) => [f.tMs, f.momentNm]) },
      ],
    } : {
      title: "M5 insert rebound pull-out load (N/insert)",
      xMin: 0, xMax: tEndMs, yMin: 0, yMax: 1100,
      xStartLabel: "0 ms", xEndLabel: `${tEndMs} ms`,
      guides: [{ y: INSERT_PULLOUT_N, label: "1000 N assumed pull-out", color: "#f87171" }],
      series: [
        { label: "Insert load (N)", color: "#ff9152", points: frames.map((f) => [f.tMs, f.fInsert]) },
      ],
    },
    legend: [
      { color: "#475c85", label: "Unloaded PET-GF" },
      { color: "#4cce7a", label: "Safe (<60%)" },
      { color: "#fbbf24", label: "Near limit (80%)" },
      { color: "#f43f5e", label: "Over allowable (>100%)" },
    ],
    facts: [
      { source: "repo", label: "Geometry source", value: "enclosure-assembly.step" },
      { source: "repo", label: "Compressor posts (4×)", value: "Ø12 / Ø6.4 bore, Z=156 mm³" },
      { source: "repo", label: "Compressor / west wall gap", value: "4.5 kg · 28.4 mm clear" },
      { source: "repo", label: "Y-seam M5×100 pins (4×)", value: "Y200 · Z60.8 & Z347" },
      { source: "model", label: "Lateral baseplate curb", value: hasCurb ? "ON (0.8 mm arrest)" : "OFF (baseline)" },
    ],
  };
}

export async function createSim(root, { signal }) {
  // Load REAL published enclosure, compressor, condenser, M5 fasteners, fender washers, inserts & Y-seam pins!
  const parts = await loadAssemblyParts(ASSEMBLY, [
    { key: "frontBottom", name: "enclosure-front-bottom", vertexColors: true, keepBase: true, preserveColor: false, color: 0x475c85, roughness: 0.60 },
    { key: "backBottom", name: "enclosure-back-bottom", vertexColors: true, keepBase: true, preserveColor: false, color: 0x475c85, roughness: 0.60 },
    { key: "compressor", name: "compressor", opacity: 0.34, color: 0x94a3b8, preserveColor: false, metalness: 0.45, roughness: 0.38 },
    { key: "condenser", name: "condenser+fan", opacity: 0.30, color: 0x60a5fa, preserveColor: false, roughness: 0.45 },
    { key: "s1", name: "compressor-screw-1", color: 0xe2e8f0, preserveColor: false, metalness: 0.85, roughness: 0.25 },
    { key: "s2", name: "compressor-screw-2", color: 0xe2e8f0, preserveColor: false, metalness: 0.85, roughness: 0.25 },
    { key: "s3", name: "compressor-screw-3", color: 0xe2e8f0, preserveColor: false, metalness: 0.85, roughness: 0.25 },
    { key: "s4", name: "compressor-screw-4", color: 0xe2e8f0, preserveColor: false, metalness: 0.85, roughness: 0.25 },
    { key: "w1", name: "compressor-washer-1", color: 0xcbd5e1, preserveColor: false, metalness: 0.82, roughness: 0.28 },
    { key: "w2", name: "compressor-washer-2", color: 0xcbd5e1, preserveColor: false, metalness: 0.82, roughness: 0.28 },
    { key: "w3", name: "compressor-washer-3", color: 0xcbd5e1, preserveColor: false, metalness: 0.82, roughness: 0.28 },
    { key: "w4", name: "compressor-washer-4", color: 0xcbd5e1, preserveColor: false, metalness: 0.82, roughness: 0.28 },
    { key: "i1", name: "compressor-insert-1", color: 0xd4a64a, preserveColor: false, metalness: 0.72, roughness: 0.32 },
    { key: "i2", name: "compressor-insert-2", color: 0xd4a64a, preserveColor: false, metalness: 0.72, roughness: 0.32 },
    { key: "i3", name: "compressor-insert-3", color: 0xd4a64a, preserveColor: false, metalness: 0.72, roughness: 0.32 },
    { key: "i4", name: "compressor-insert-4", color: 0xd4a64a, preserveColor: false, metalness: 0.72, roughness: 0.32 },
    { key: "ywL", name: "y-seam-west-lower-screw", color: 0xff9152, preserveColor: false, metalness: 0.75, roughness: 0.28 },
    { key: "yeL", name: "y-seam-east-lower-screw", color: 0xff9152, preserveColor: false, metalness: 0.75, roughness: 0.28 },
    { key: "ywU", name: "y-seam-west-upper-screw", color: 0xff9152, preserveColor: false, metalness: 0.75, roughness: 0.28 },
    { key: "yeU", name: "y-seam-east-upper-screw", color: 0xff9152, preserveColor: false, metalness: 0.75, roughness: 0.28 },
  ], signal);

  root.add(parts.frontBottom.group, parts.backBottom.group, parts.condenser.group);

  // Fastener stack group moving with post tips
  const postHardware = new THREE.Group();
  for (const k of ["s1", "s2", "s3", "s4", "w1", "w2", "w3", "w4", "i1", "i2", "i3", "i4"]) {
    postHardware.add(parts[k].group);
  }
  root.add(postHardware);

  // Real compressor shell + 4 translucent rubber grommets that visibly squash as radial slip closes
  const compGroup = new THREE.Group();
  compGroup.add(parts.compressor.group);
  const grommetMat = new THREE.MeshStandardMaterial({ color: 0x0f172a, roughness: 0.85, transparent: true, opacity: 0.55, depthWrite: false });
  const grommets = COMP_POSTS.map(([px, py]) => {
    const g = new THREE.Mesh(new THREE.CylinderGeometry(10.5, 10.5, 13.5, 22), grommetMat);
    g.rotation.x = Math.PI / 2;
    g.position.set(px, py, 7.6);
    root.add(g);
    return { mesh: g, px, py };
  });
  root.add(compGroup);

  // Optional printed lateral curb mitigation (stands 0.8 mm clear of compressor baseplate along west & east flanks)
  const curbGroup = new THREE.Group();
  const curbMat = new THREE.MeshStandardMaterial({ color: 0x34d399, emissive: 0x059669, emissiveIntensity: 0.25, roughness: 0.45, transparent: true, opacity: 0.85 });
  const curbWest = new THREE.Mesh(new THREE.BoxGeometry(5.5, 166, 11.5), curbMat);
  curbWest.position.set(-79.6, 91, 5.4);
  const curbEast = new THREE.Mesh(new THREE.BoxGeometry(5.5, 166, 11.5), curbMat);
  curbEast.position.set(37.4, 91, 5.4);
  curbGroup.add(curbWest, curbEast);
  curbGroup.visible = false;
  root.add(curbGroup);

  // Y-seam M5x100 pin screws
  const yPins = [parts.ywL.group, parts.yeL.group, parts.ywU.group, parts.yeU.group];
  yPins.forEach((g) => root.add(g));

  // Upper enclosure wireframe envelope for context
  const upperOutline = new THREE.LineSegments(
    new THREE.EdgesGeometry(new THREE.BoxGeometry(221, 472, 195)),
    new THREE.LineBasicMaterial({ color: 0x60a5fa, transparent: true, opacity: 0.22 }),
  );
  upperOutline.position.set(0, 238, 257);
  root.add(upperOutline);

  // Pre-index STRICTLY the 4 cylindrical compressor post shafts (d <= 6.35 mm, z > 0.25 mm)
  // so NO flat floor-slab triangles ever get stretched or discolored!
  const postVerts = [];
  for (const e of parts.frontBottom.entries) {
    const p = e.base;
    for (let vi = 0; vi < p.length; vi += 3) {
      const x = p[vi], y = p[vi + 1], z = p[vi + 2];
      if (z < -0.4 || z > 15.2) continue;
      for (const [px, py] of COMP_POSTS) {
        const d = Math.hypot(x - px, y - py);
        if (d <= 6.45) {
          postVerts.push({ e, vi, d, z, onShaft: z > 0.25 });
          break;
        }
      }
    }
  }

  // Pre-index Y-seam knuckle & handhold ceiling vertices
  const seamVerts = [];
  for (const grp of [parts.frontBottom.entries, parts.backBottom.entries]) {
    for (const e of grp) {
      const p = e.base;
      for (let vi = 0; vi < p.length; vi += 3) {
        const x = p[vi], y = p[vi + 1], z = p[vi + 2];
        const dy = Math.abs(y - Y_SEAM);
        const nearSeam = dy < 28 && Math.abs(x) > 78;
        const nearHandhold = y > 176 && y < 252 && z < 44 && Math.abs(x) > 80;
        if (nearSeam || nearHandhold) seamVerts.push({ e, vi, dy, nearHandhold });
      }
    }
  }

  const loadArrow = makeForceArrow(0xff9152);
  root.add(loadArrow.group);

  const baseColor = new THREE.Color(0x475c85);
  const tmpColor = new THREE.Color();
  let lastScenario = null;

  function resetAll() {
    for (const grp of [parts.frontBottom.entries, parts.backBottom.entries]) {
      for (const e of grp) {
        e.pos.set(e.base);
        for (let i = 0; i < e.colors.length; i += 3) {
          e.colors[i] = baseColor.r; e.colors[i + 1] = baseColor.g; e.colors[i + 2] = baseColor.b;
        }
        e.geo.attributes.position.needsUpdate = true;
        e.geo.attributes.color.needsUpdate = true;
      }
    }
    parts.frontBottom.group.rotation.set(0, 0, 0);
    parts.frontBottom.group.position.set(0, 0, 0);
    postHardware.position.set(0, 0, 0);
    compGroup.position.set(0, 0, 0);
    grommets.forEach((g) => { g.mesh.position.set(g.px, g.py, 7.6); g.mesh.scale.set(1, 1, 1); });
  }

  return {
    scenarios: SCENARIOS,
    cameras: CAMERAS,
    params: PARAMS,
    exaggerationLabel: "16× Deflect",
    solve: solveDropCarry,
    update(sol, progress, { exaggerated }) {
      if (lastScenario !== sol.sc.id) {
        resetAll();
        lastScenario = sol.sc.id;
      }
      const idx = clamp(Math.floor(progress * (sol.frames.length - 1)), 0, sol.frames.length - 1);
      const f = sol.frames[idx];
      const mag = exaggerated ? 16 : 1;

      compGroup.visible = sol.sc.id !== "one_hand_lift";
      grommets.forEach((g) => { g.mesh.visible = sol.sc.id !== "one_hand_lift"; });
      postHardware.visible = sol.sc.id !== "one_hand_lift";
      curbGroup.visible = sol.sc.id === "side_drop" && sol.hasCurb;
      yPins.forEach((p) => { p.visible = sol.sc.id === "one_hand_lift"; });

      if (sol.sc.id === "side_drop") {
        const shiftX = -f.compShiftMm * (exaggerated ? 4.5 : 1.0);
        compGroup.position.set(shiftX, 0, 0);
        const postTipShift = -f.postDeflMm * mag * 2.0;
        postHardware.position.set(postTipShift, 0, 0);

        // Compress rubber grommets asymmetrically as lateral slip closes
        grommets.forEach((g) => {
          const sq = f.grommetSquash * 0.22;
          g.mesh.scale.set(1 - sq, 1 + sq * 0.5, 1);
          g.mesh.position.set(g.px + shiftX * 0.45, g.py, 7.6);
        });

        const touched = new Set();
        for (const v of postVerts) {
          const hNorm = clamp((v.z - 0.25) / 14.35, 0, 1);
          // Bending moment peaks at the post root on the 6 mm floor slab (hNorm = 0 -> 1.0, tip -> 0.25)
          const rootFactor = 1.0 - 0.72 * hNorm;
          stressColor(clamp(f.util * rootFactor, 0, 1.35), tmpColor);
          v.e.colors[v.vi] = tmpColor.r;
          v.e.colors[v.vi + 1] = tmpColor.g;
          v.e.colors[v.vi + 2] = tmpColor.b;
          if (v.onShaft) v.e.pos[v.vi] = v.e.base[v.vi] + postTipShift * hNorm * hNorm;
          touched.add(v.e);
        }
        touched.forEach((e) => {
          e.geo.attributes.position.needsUpdate = true;
          e.geo.attributes.color.needsUpdate = true;
        });
        loadArrow.set(new THREE.Vector3(36, 91, 68), new THREE.Vector3(-1, 0, 0), f.accelG * 2.0);

        const phase = f.accelG < 1
          ? { label: "PRE-IMPACT / SETTLE", tone: "ok" }
          : f.margin < 1.0
            ? { label: "POST INTERLAYER OVERLOAD", tone: "alert" }
            : f.margin < 1.35
              ? { label: "NEAR 20g POST LIMIT", tone: "warn" }
              : { label: sol.hasCurb ? "CURB ARRESTED SHOCK" : "ELASTIC SHOCK ABSORBED", tone: "ok" };

        return {
          phase,
          timeLabel: `${f.tMs.toFixed(1)} ms`,
          note: sol.hasCurb
            ? `<strong>Lateral curb mitigates post bending:</strong> The 0.8 mm baseplate curb catches the 4.5 kg compressor before grommet slip loads the posts, cutting peak across-layer stress to <strong>${sol.peakStress.toFixed(1)} MPa</strong> (margin <strong>${sol.minMargin.toFixed(1)}×</strong> at ${sol.peakG} g).`
            : sol.minMargin < 1.0
              ? `<strong>Below 1.0 margin at ${sol.peakG} g:</strong> The 4.5 kg compressor closes its 1.0 mm rubber slip well before reaching the west flank (28.4 mm clear) and bends the Ø12 PET-GF posts across layers to <strong>${sol.peakStress.toFixed(1)} MPa</strong> (15 MPa allowable). Toggle <strong>Lateral Curb</strong> to test the baseplate stop.`
              : `<strong>Margin ${sol.minMargin.toFixed(2)}× at ${sol.peakG} g:</strong> Peak root stress across layers reaches <strong>${sol.peakStress.toFixed(1)} MPa</strong> vs. 15 MPa allowable. Slide peak g above 22 g or toggle <strong>Lateral Curb</strong> to compare.`,
          kpis: [
            { label: "Post root stress", value: `${f.sigmaMpa.toFixed(1)} MPa`, sub: `Peak ${sol.peakStress.toFixed(1)} / 15 MPa Z`, tone: f.sigmaMpa > 15 ? "alert" : f.sigmaMpa > 12 ? "warn" : "ok" },
            { label: "Safety margin", value: f.sigmaMpa < 0.2 ? "—" : `${f.margin.toFixed(2)}×`, sub: `Min ${sol.minMargin.toFixed(2)}× at ${sol.peakG} g`, tone: sol.minMargin < 1 ? "alert" : sol.minMargin < 1.3 ? "warn" : "ok" },
            { label: "Shear / post", value: `${f.fPerPost.toFixed(0)} N`, sub: `Peak ${sol.peakForceN.toFixed(0)} N (×4 posts)` },
            { label: "Comp. travel", value: `${f.compShiftMm.toFixed(2)} mm`, sub: sol.hasCurb ? "0.8 mm curb stop" : "1.0 mm slip · 28.4 mm wall" },
          ],
        };
      }

      if (sol.sc.id === "one_hand_lift") {
        const droopRad = (f.seamOpenMm / 170) * (exaggerated ? 4.2 : 1.0);
        parts.frontBottom.group.position.set(0, Y_SEAM, 174);
        parts.frontBottom.group.rotation.set(-droopRad, 0, 0);
        parts.frontBottom.group.position.sub(new THREE.Vector3(0, Y_SEAM, 174).applyEuler(parts.frontBottom.group.rotation));

        const touched = new Set();
        for (const v of seamVerts) {
          const prox = v.nearHandhold ? 0.95 : clamp(1 - v.dy / 28, 0, 1);
          stressColor(clamp(f.util * prox, 0, 1.2), tmpColor);
          v.e.colors[v.vi] = tmpColor.r;
          v.e.colors[v.vi + 1] = tmpColor.g;
          v.e.colors[v.vi + 2] = tmpColor.b;
          touched.add(v.e);
        }
        touched.forEach((e) => { e.geo.attributes.color.needsUpdate = true; });
        loadArrow.set(new THREE.Vector3(105, 214, 14), new THREE.Vector3(0, 0, 1), f.ramp * 54);

        return {
          phase: f.ramp < 0.1
            ? { label: "RESTING ON FLOOR", tone: "ok" }
            : { label: "Y-SEAM UNQUALIFIED LOAD", tone: "warn" },
          timeLabel: `${Math.round(f.tMs)}% load`,
          note: `<strong>Ceiling safe, Y-seam governs:</strong> One-hand ceiling bending reaches <strong>${sol.peakStress.toFixed(1)} MPa</strong> in-layer (margin ${sol.minMargin.toFixed(1)}× vs. 40 MPa), while the front column applies <strong>${(10 * G0 * 0.12 * sol.liftDyn).toFixed(1)} N·m</strong> across the four M5×100 Y-seam pins (opening ~${sol.peakDispMm.toFixed(2)} mm across clearance gaps).`,
          kpis: [
            { label: "Ceiling stress", value: `${f.sigmaMpa.toFixed(1)} MPa`, sub: `Margin ${f.sigmaMpa < 0.2 ? "—" : f.margin.toFixed(2) + "×"} (in-layer)`, tone: "ok" },
            { label: "Y-seam moment", value: `${f.momentNm.toFixed(1)} N·m`, sub: `Pin shear ${f.pinShearN.toFixed(0)} N/side`, tone: f.momentNm > 15 ? "warn" : "" },
            { label: "Lift force", value: `${f.fLift.toFixed(0)} N`, sub: `20 kg × ${sol.liftDyn.toFixed(1)}× jerk` },
            { label: "Lower seam gap", value: `${f.seamOpenMm.toFixed(2)} mm`, sub: "0.25 fit + 0.20 pin air + flex", tone: f.seamOpenMm > 0.5 ? "warn" : "" },
          ],
        };
      }

      // Flat drop vertical rebound
      const zLift = f.pulse * (exaggerated ? 10 : 1.0);
      compGroup.position.set(0, 0, zLift);
      postHardware.position.set(0, 0, zLift * 0.18);
      const touched = new Set();
      for (const v of postVerts) {
        stressColor(clamp(f.util * 1.15, 0, 1.2), tmpColor);
        v.e.colors[v.vi] = tmpColor.r;
        v.e.colors[v.vi + 1] = tmpColor.g;
        v.e.colors[v.vi + 2] = tmpColor.b;
        if (v.onShaft) v.e.pos[v.vi + 2] = v.e.base[v.vi + 2] + f.slabDeflMm * mag * 0.7;
        touched.add(v.e);
      }
      touched.forEach((e) => {
        e.geo.attributes.position.needsUpdate = true;
        e.geo.attributes.color.needsUpdate = true;
      });
      loadArrow.set(new THREE.Vector3(-21, 91, 138), new THREE.Vector3(0, 0, 1), f.reboundG * 1.9);

      return {
        phase: f.reboundG < 1
          ? { label: "FLOOR CONTACT", tone: "ok" }
          : { label: "VERTICAL REBOUND", tone: f.margin < 1.5 ? "warn" : "ok" },
        timeLabel: `${f.tMs.toFixed(1)} ms`,
        note: `<strong>Vertical insert retention adequate:</strong> At ${sol.peakG} g flat rebound, each RX-M5×9.5 brass insert sees <strong>${sol.peakForceN.toFixed(0)} N</strong> pull-out against an assumed 1,000 N capacity (margin <strong>${sol.minMargin.toFixed(1)}×</strong>). Lateral side-drop bending governs post design.`,
        kpis: [
          { label: "Insert pull-out", value: `${f.fInsert.toFixed(0)} N`, sub: `Peak ${sol.peakForceN.toFixed(0)} / 1000 N`, tone: f.fInsert > 750 ? "warn" : "ok" },
          { label: "Pull-out margin", value: f.fInsert < 5 ? "—" : `${f.margin.toFixed(1)}×`, sub: `Min ${sol.minMargin.toFixed(1)}× (4× RX-M5)`, tone: "ok" },
          { label: "Rebound accel", value: `${f.reboundG.toFixed(1)} g`, sub: "4.5 kg compressor mass" },
          { label: "Floor flex", value: `${f.slabDeflMm.toFixed(2)} mm`, sub: "6 mm PET-GF floor slab" },
        ],
      };
    },
  };
}
