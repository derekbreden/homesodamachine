// 4-6 in drop & one-hand carry structural load simulation on real published enclosure CAD meshes.
import * as THREE from "three";
import { clamp, lerp, loadCadMeshes, makeForceArrow, stressColor } from "./common.js";

const G0 = 9.80665;
// Exact repo datums from hardware/manifold-layout/enclosure-assembly.facts.json & loads-and-retention-review.md:
const COMP_POSTS = [
  [-54.60, 25.5],
  [-54.60, 156.5],
  [12.40, 25.5],
  [12.40, 156.5],
];
const POST_OD = 12.0;
const POST_BORE = 6.4;
const POST_LEVER = 10.0; // mm above floor slab
const POST_Z_MOD = (Math.PI * (POST_OD ** 4 - POST_BORE ** 4)) / (32 * POST_OD); // 156.0 mm^3
const INTERLAYER_ALLOW_MPA = 15.0; // PET-GF15 across-layer tension allowable
const INLAYER_ALLOW_MPA = 40.0; // PET-GF15 in-layer tension allowable
const INSERT_PULLOUT_N = 1000.0; // Assumed RX-M5x9.5 pull-out
const COMP_MASS_KG = 4.5;
const MACHINE_MASS_KG = 20.0;
const Y_SEAM = 200.0;

const SCENARIOS = [
  { id: "side_drop", label: "Side Drop (Posts)" },
  { id: "one_hand_lift", label: "One-Hand Lift (Y-Seam)" },
  { id: "flat_drop", label: "Flat Drop (Rebound)" },
];

const CAMERAS = [
  { id: "posts", label: "Compressor Posts", pos: [-95, -55, 325], target: [-20, 92, 16] },
  { id: "seam", label: "Y-Seam & Handhold", pos: [265, 95, 255], target: [0, 200, 75] },
  { id: "overview", label: "Full Lower Shell", pos: [-295, -155, 370], target: [0, 175, 55] },
];

const PARAMS = [
  { id: "peakG", label: "Drop deceleration (peak g)", min: 8, max: 35, step: 1, value: 22, format: (v) => `${v} g` },
  { id: "liftDyn", label: "Lift jerk dynamic factor", min: 1.0, max: 2.5, step: 0.1, value: 2.0, format: (v) => `${v.toFixed(1)}×` },
];

function solveDropCarry(scenarioId, params) {
  const sc = SCENARIOS.find((s) => s.id === scenarioId) || SCENARIOS[0];
  const peakG = params.peakG ?? 22;
  const liftDyn = params.liftDyn ?? 2.0;

  const frames = [];
  const N = 120;
  const tEndMs = sc.id === "one_hand_lift" ? 100 : 32; // % ramp (0..100%) or 0..32 ms shock pulse

  let peakStress = 0, minMargin = 99, peakDispMm = 0, peakForceN = 0;

  for (let i = 0; i <= N; i++) {
    const u = i / N;
    const tMs = u * tEndMs;
    if (sc.id === "side_drop") {
      // Half-sine lateral impact pulse centered at t = 12 ms (duration 16 ms), followed by damped ring
      const pulse = u < 0.08 ? 0 : u < 0.58 ? Math.sin(Math.PI * (u - 0.08) / 0.50)
        : -0.22 * Math.exp(-7 * (u - 0.58)) * Math.sin(24 * (u - 0.58));
      const accelG = Math.max(0, pulse) * peakG;
      // Compressor slides 1.0 mm through rubber grommet radial slip before engaging post wall
      const slipFrac = clamp(pulse * 1.45, 0, 1);
      const engagedG = Math.max(0, accelG - 2.2); // rubber absorbs initial ~2g slip
      const fPerPost = (COMP_MASS_KG * G0 * engagedG) / 4;
      const sigmaMpa = (fPerPost * POST_LEVER) / POST_Z_MOD;
      const margin = INTERLAYER_ALLOW_MPA / Math.max(0.01, sigmaMpa);
      // Cantilever tip deflection of 10 mm PET-GF post (E_z ≈ 2600 MPa across layers) + grommet slip
      const postDeflMm = (fPerPost * POST_LEVER ** 3) / (3 * 2600 * (POST_Z_MOD * 6));
      const compShiftMm = slipFrac * 1.0 + postDeflMm;
      if (sigmaMpa > peakStress) peakStress = sigmaMpa;
      if (margin < minMargin) minMargin = margin;
      if (compShiftMm > peakDispMm) peakDispMm = compShiftMm;
      if (fPerPost > peakForceN) peakForceN = fPerPost;
      frames.push({
        tMs, pulse, accelG, fPerPost, sigmaMpa, margin,
        postDeflMm, compShiftMm,
        util: sigmaMpa / INTERLAYER_ALLOW_MPA,
      });
    } else if (sc.id === "one_hand_lift") {
      // Smooth ramp up to full jerked one-hand carry (20 kg * liftDyn = 392 N at 2.0x)
      const ramp = u < 0.15 ? 0 : u < 0.72 ? (1 - Math.cos(Math.PI * (u - 0.15) / 0.57)) * 0.5 : 1.0;
      const fLift = MACHINE_MASS_KG * G0 * liftDyn * ramp;
      // Handhold ceiling bending over 25.6 mm span (skin-only Z = 151 mm^3 -> 16.6 MPa at 392 N)
      const sigmaCeil = 16.6 * (fLift / 392.4);
      const marginCeil = INLAYER_ALLOW_MPA / Math.max(0.01, sigmaCeil);
      // Y-seam front-column bending moment: 10 kg * 0.12 m * liftDyn = 23.54 N*m at 2.0x
      const momentNm = 10.0 * G0 * 0.12 * liftDyn * ramp;
      // Pin couple across lower (Z60.8) and upper (Z347) M5x100 pins (286 mm arm)
      const pinShearN = (momentNm * 1000) / (2 * 286.2);
      // Bottom seam opening = 0.25 mm running fit + 0.20 mm pin clearance + elastic knuckle deflection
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
      // Flat drop vertical rebound pulling on the 4 RX-M5x9.5 inserts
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
    sc,
    frames,
    peakG,
    liftDyn,
    peakStress,
    minMargin,
    peakDispMm,
    peakForceN,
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
      { source: "repo", label: "Compressor posts (4×)", value: "Ø12 OD / Ø6.4 bore, Z=156 mm³" },
      { source: "repo", label: "Compressor mass / west wall gap", value: "4.5 kg · 28.4 mm clear" },
      { source: "repo", label: "Handhold ceiling span / Z", value: "25.6 mm · 151 mm³ skin" },
      { source: "repo", label: "Y-seam M5×100 pin stations", value: "Y200 · Z60.8 & Z347" },
      { source: "model", label: "PET-GF15 allowables (XY / Z)", value: "40 MPa / 15 MPa" },
    ],
  };
}

export async function createSim(root, { signal }) {
  // Load REAL published CAD meshes for enclosure-front-bottom and enclosure-back-bottom
  const [frontBottom, backBottom] = await Promise.all([
    loadCadMeshes("printed-parts/enclosure/enclosure/enclosure-front-bottom.step", signal, {
      vertexColors: true, keepBase: true, color: 0x475c85, roughness: 0.62, metalness: 0.08,
    }),
    loadCadMeshes("printed-parts/enclosure/enclosure/enclosure-back-bottom.step", signal, {
      vertexColors: true, keepBase: true, color: 0x475c85, roughness: 0.62, metalness: 0.08,
    }),
  ]);
  root.add(frontBottom.group, backBottom.group);

  // Pre-index active hotspot vertices once so 60 FPS deformation + stress painting touches only local vertices
  const postVerts = [];
  for (const e of frontBottom.entries) {
    const p = e.base;
    for (let vi = 0; vi < p.length; vi += 3) {
      const x = p[vi], y = p[vi + 1], z = p[vi + 2];
      if (z > 24 || z < -7) continue;
      for (const [px, py] of COMP_POSTS) {
        const d = Math.hypot(x - px, y - py);
        if (d < 13.5) {
          postVerts.push({ e, vi, px, py, d, z });
          break;
        }
      }
    }
  }

  const seamVerts = [];
  for (const groupEntries of [frontBottom.entries, backBottom.entries]) {
    for (const e of groupEntries) {
      const p = e.base;
      for (let vi = 0; vi < p.length; vi += 3) {
        const x = p[vi], y = p[vi + 1], z = p[vi + 2];
        const dy = Math.abs(y - Y_SEAM);
        const nearSeam = dy < 32 && Math.abs(x) > 76;
        const nearHandhold = y > 175 && y < 252 && z < 46 && Math.abs(x) > 78;
        if (nearSeam || nearHandhold) {
          seamVerts.push({ e, vi, dy, nearHandhold, x, y, z });
        }
      }
    }
  }

  // Translucent 4.5 kg compressor shell envelope at exact enclosure-assembly.facts.json bounds: X[-76.1, 33.9], Y[11, 171], Z[0, 135]
  const compGroup = new THREE.Group();
  const compShell = new THREE.Mesh(
    new THREE.CylinderGeometry(52, 52, 128, 28),
    new THREE.MeshStandardMaterial({ color: 0x94a3b8, roughness: 0.35, metalness: 0.55, transparent: true, opacity: 0.24, depthWrite: false }),
  );
  compShell.rotation.x = Math.PI / 2;
  compShell.position.set(-21.1, 91, 70);
  const compWire = new THREE.LineSegments(
    new THREE.EdgesGeometry(new THREE.BoxGeometry(110, 160, 135)),
    new THREE.LineBasicMaterial({ color: 0x93c5fd, transparent: true, opacity: 0.35 }),
  );
  compWire.position.set(-21.1, 91, 67.5);
  // Compressor baseplate + 4 rubber grommets landing directly on the 4 printed posts
  const basePlate = new THREE.Mesh(
    new THREE.BoxGeometry(86, 152, 3.0),
    new THREE.MeshStandardMaterial({ color: 0x64748b, roughness: 0.45, metalness: 0.65, transparent: true, opacity: 0.55 }),
  );
  basePlate.position.set(-21.1, 91, 7.5);
  compGroup.add(compShell, compWire, basePlate);
  const grommetMat = new THREE.MeshStandardMaterial({ color: 0x111827, roughness: 0.85, transparent: true, opacity: 0.42, depthWrite: false });
  for (const [px, py] of COMP_POSTS) {
    const g = new THREE.Mesh(new THREE.CylinderGeometry(9.5, 9.5, 11, 18), grommetMat);
    g.rotation.x = Math.PI / 2;
    g.position.set(px, py, 8.5);
    compGroup.add(g);
  }
  root.add(compGroup);

  // Highlighted M5x100 Y-seam pin rods at |X|=98.25, Y=200
  const pinMat = new THREE.MeshStandardMaterial({ color: 0xff9152, emissive: 0xff6b35, emissiveIntensity: 0.35, metalness: 0.7, roughness: 0.3 });
  const pins = [];
  for (const sx of [-98.25, 98.25]) {
    const pin = new THREE.Mesh(new THREE.CylinderGeometry(2.6, 2.6, 100, 14), pinMat);
    pin.rotation.x = Math.PI / 2;
    pin.position.set(sx, Y_SEAM, 105);
    root.add(pin);
    pins.push(pin);
  }

  // Upper enclosure wireframe outline for context
  const upperOutline = new THREE.LineSegments(
    new THREE.EdgesGeometry(new THREE.BoxGeometry(221, 472, 195)),
    new THREE.LineBasicMaterial({ color: 0x60a5fa, transparent: true, opacity: 0.22 }),
  );
  upperOutline.position.set(0, 238, 257);
  root.add(upperOutline);

  const loadArrow = makeForceArrow(0xff9152);
  root.add(loadArrow.group);

  const baseColor = new THREE.Color(0x475c85);
  const tmpColor = new THREE.Color();
  let lastScenario = null;

  function resetAllColorsAndVerts() {
    for (const grp of [frontBottom.entries, backBottom.entries]) {
      for (const e of grp) {
        e.pos.set(e.base);
        for (let i = 0; i < e.colors.length; i += 3) {
          e.colors[i] = baseColor.r; e.colors[i + 1] = baseColor.g; e.colors[i + 2] = baseColor.b;
        }
        e.geo.attributes.position.needsUpdate = true;
        e.geo.attributes.color.needsUpdate = true;
      }
    }
    frontBottom.group.rotation.set(0, 0, 0);
    frontBottom.group.position.set(0, 0, 0);
    compGroup.position.set(0, 0, 0);
  }

  return {
    scenarios: SCENARIOS,
    cameras: CAMERAS,
    params: PARAMS,
    exaggerationLabel: "18× Deflect",
    solve: solveDropCarry,
    update(sol, progress, { exaggerated }) {
      if (lastScenario !== sol.sc.id) {
        resetAllColorsAndVerts();
        lastScenario = sol.sc.id;
      }
      const idx = clamp(Math.floor(progress * (sol.frames.length - 1)), 0, sol.frames.length - 1);
      const f = sol.frames[idx];
      const mag = exaggerated ? 18 : 1;

      compGroup.visible = sol.sc.id !== "one_hand_lift";
      pins.forEach((p) => { p.visible = sol.sc.id === "one_hand_lift"; });

      if (sol.sc.id === "side_drop") {
        // Slide compressor laterally (-X toward the 28.4 mm west gap) and bend real CAD compressor posts
        const shiftX = -f.compShiftMm * (exaggerated ? 5.5 : 1.0);
        compGroup.position.set(shiftX, 0, 0);
        const touched = new Set();
        for (const v of postVerts) {
          const hNorm = clamp((v.z + 0.35) / 15.0, 0, 1);
          const rootFactor = 0.55 + 0.55 * (1 - hNorm);
          const radialFade = v.d <= 7.5 ? 1.0 : clamp(1 - (v.d - 7.5) / 6.0, 0, 1);
          const localUtil = clamp(f.util * rootFactor * radialFade, 0, 1.35);
          stressColor(localUtil, tmpColor);
          v.e.colors[v.vi] = tmpColor.r;
          v.e.colors[v.vi + 1] = tmpColor.g;
          v.e.colors[v.vi + 2] = tmpColor.b;
          // Cantilever bend along -X proportional to h^2
          v.e.pos[v.vi] = v.e.base[v.vi] - f.postDeflMm * mag * 2.2 * hNorm * hNorm;
          touched.add(v.e);
        }
        touched.forEach((e) => {
          e.geo.attributes.position.needsUpdate = true;
          e.geo.attributes.color.needsUpdate = true;
        });
        loadArrow.set(new THREE.Vector3(34, 91, 62), new THREE.Vector3(-1, 0, 0), f.accelG * 2.1);

        const safe = f.margin >= 1.0;
        const phase = f.accelG < 1
          ? { label: "PRE-IMPACT / SETTLE", tone: "ok" }
          : !safe
            ? { label: "POST INTERLAYER OVERLOAD", tone: "alert" }
            : f.margin < 1.35
              ? { label: "NEAR 20g POST LIMIT", tone: "warn" }
              : { label: "ELASTIC SHOCK ABSORBED", tone: "ok" };

        return {
          phase,
          timeLabel: `${f.tMs.toFixed(1)} ms`,
          note: sol.minMargin < 1.0
            ? `<strong>Below 1.0 margin at ${sol.peakG} g:</strong> The 4.5 kg compressor closes its 1.0 mm rubber slip well before reaching the west flank (28.4 mm clear) and bends the Ø12 PET-GF posts across layers to <strong>${sol.peakStress.toFixed(1)} MPa</strong> (15 MPa allowable). Supports adding a baseplate lateral curb per <em>loads-and-retention-review.md</em>.`
            : `<strong>Margin ${sol.minMargin.toFixed(2)}× at ${sol.peakG} g:</strong> Peak root stress across layers reaches <strong>${sol.peakStress.toFixed(1)} MPa</strong> vs. 15 MPa PET-GF15 allowable. Slide peak g above 21 g to see where the post roots cross 1.0.`,
          kpis: [
            { label: "Post root stress", value: `${f.sigmaMpa.toFixed(1)} MPa`, sub: `Peak ${sol.peakStress.toFixed(1)} / 15 MPa Z`, tone: f.sigmaMpa > 15 ? "alert" : f.sigmaMpa > 12 ? "warn" : "ok" },
            { label: "Safety margin", value: f.sigmaMpa < 0.2 ? "—" : `${f.margin.toFixed(2)}×`, sub: `Min ${sol.minMargin.toFixed(2)}× at ${sol.peakG} g`, tone: sol.minMargin < 1 ? "alert" : sol.minMargin < 1.3 ? "warn" : "ok" },
            { label: "Shear / post", value: `${f.fPerPost.toFixed(0)} N`, sub: `Peak ${sol.peakForceN.toFixed(0)} N (×4 posts)` },
            { label: "Comp. travel", value: `${f.compShiftMm.toFixed(2)} mm`, sub: "1.0 mm slip · 28.4 mm to wall" },
          ],
        };
      }

      if (sol.sc.id === "one_hand_lift") {
        // Front half droops slightly around upper Y-seam pivot (Y=200, Z=174) opening the lower seam gap
        const droopRad = (f.seamOpenMm / 170) * (exaggerated ? 4.5 : 1.0);
        frontBottom.group.position.set(0, Y_SEAM, 174);
        frontBottom.group.rotation.set(-droopRad, 0, 0);
        frontBottom.group.position.sub(new THREE.Vector3(0, Y_SEAM, 174).applyEuler(frontBottom.group.rotation));

        const touched = new Set();
        for (const v of seamVerts) {
          const prox = v.nearHandhold ? 0.95 : clamp(1 - v.dy / 32, 0, 1);
          const localUtil = clamp(f.util * prox, 0, 1.2);
          stressColor(localUtil, tmpColor);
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
          note: `<strong>Ceiling safe, Y-seam governs:</strong> One-hand ceiling bending reaches <strong>${sol.peakStress.toFixed(1)} MPa</strong> in-layer (margin ${sol.minMargin.toFixed(1)}× vs. 40 MPa), while the front column applies <strong>${(10 * G0 * 0.12 * sol.liftDyn).toFixed(1)} N·m</strong> across the un-clamped Y-seam knuckles (opening ~${sol.peakDispMm.toFixed(2)} mm across pin/block clearances).`,
          kpis: [
            { label: "Ceiling stress", value: `${f.sigmaMpa.toFixed(1)} MPa`, sub: `Margin ${f.sigmaMpa < 0.2 ? "—" : f.margin.toFixed(2) + "×"} (in-layer)`, tone: "ok" },
            { label: "Y-seam moment", value: `${f.momentNm.toFixed(1)} N·m`, sub: `Pin shear ${f.pinShearN.toFixed(0)} N/side`, tone: f.momentNm > 15 ? "warn" : "" },
            { label: "Lift force", value: `${f.fLift.toFixed(0)} N`, sub: `20 kg × ${sol.liftDyn.toFixed(1)}× jerk` },
            { label: "Lower seam gap", value: `${f.seamOpenMm.toFixed(2)} mm`, sub: "0.25 fit + 0.20 pin air + flex", tone: f.seamOpenMm > 0.5 ? "warn" : "" },
          ],
        };
      }

      // Flat drop vertical rebound
      compGroup.position.set(0, 0, f.pulse * (exaggerated ? 12 : 1.2));
      const touched = new Set();
      for (const v of postVerts) {
        const localUtil = clamp(f.util * (1 - v.d / 16) * 1.15, 0, 1.2);
        stressColor(localUtil, tmpColor);
        v.e.colors[v.vi] = tmpColor.r;
        v.e.colors[v.vi + 1] = tmpColor.g;
        v.e.colors[v.vi + 2] = tmpColor.b;
        v.e.pos[v.vi + 2] = v.e.base[v.vi + 2] + f.slabDeflMm * mag * 0.8;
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
        note: `<strong>Vertical insert retention adequate:</strong> At ${sol.peakG} g flat rebound, each RX-M5×9.5 insert sees <strong>${sol.peakForceN.toFixed(0)} N</strong> pull-out against an assumed 1,000 N capacity (margin <strong>${sol.minMargin.toFixed(1)}×</strong>). Lateral side-drop bending governs post design.`,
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
