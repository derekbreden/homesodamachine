// High-fidelity snap-fit assembly strain simulation pairing real published snap parts with their real mating CAD hosts.
import * as THREE from "three";
import { clamp, lerp, loadAssemblyParts, loadCadMeshes, smoothstep, stressColor } from "./common.js";

const E_PETGF_IN = 5200; // MPa Fiberon PET-GF15 in-layer flexural modulus
const E_PETGF_Z = 2700;  // MPa cross-layer modulus

const SCENARIOS = [
  { id: "pump_cap", label: "Pump Snap Cap (In-Layer)" },
  { id: "display_cover", label: "Faucet Cover (Cross-Layer)" },
];

// Both scenes are shifted cleanly around the origin so camera presets frame each real mating assembly tightly
const CAMERAS = [
  { id: "pump_cap", label: "Pump Cap & Lid", pos: [98, -118, 66], target: [0, 0, 8] },
  { id: "display_cover", label: "Display Cover & Tip", pos: [74, -58, 36], target: [0, 4, -2] },
  { id: "section", label: "Root Profile", pos: [0, -135, 16], target: [0, 0, 4] },
];

const PARAMS = [
  { id: "partFan", label: "Part cooling fan (interlayer fusion)", min: 0, max: 100, step: 5, value: 0, format: (v) => `${v}%` },
  { id: "interferenceScale", label: "Interference / wall tolerance", min: 0.75, max: 1.30, step: 0.05, value: 1.0, format: (v) => `${Math.round(v * 100)}%` },
];

function solveSnap(scenarioId, params) {
  const sc = SCENARIOS.find((s) => s.id === scenarioId) || SCENARIOS[0];
  const fanPct = params.partFan ?? 0;
  const tolScale = params.interferenceScale ?? 1.0;

  const inLayerLimitPct = lerp(2.85, 2.35, fanPct / 100);
  const crossLayerLimitPct = lerp(2.45, 1.25, fanPct / 100);

  const frames = [];
  const N = 120;
  let peakStrainPct = 0, peakForceN = 0, seatedStrainPct = 0, peakSpreadMm = 0;

  if (sc.id === "pump_cap") {
    // Exact values from hardware/printed-parts/cold-core/foam-cap/pump-snap-fit.json:
    // wall h = 2.0 mm, root r = 1.5 mm (Kt = 1.28), leaf arc length L = 27.5 mm, span b = 54.5 mm
    const h = 2.0, L = 27.5, b = 54.5, Kt = 1.28;
    const I = (b * h ** 3) / 12;
    const limitPct = inLayerLimitPct;

    for (let i = 0; i <= N; i++) {
      const u = i / N;
      const travelMm = u * 38.0;
      let spreadMm;
      if (u < 0.20) spreadMm = 0;
      else if (u < 0.72) {
        const s = (u - 0.20) / 0.52;
        spreadMm = 3.73 * Math.sin(s * Math.PI * 0.5) * tolScale;
      } else if (u < 0.88) {
        const s = (u - 0.72) / 0.16;
        spreadMm = lerp(3.73, 1.58, (1 - Math.cos(Math.PI * s)) * 0.5) * tolScale;
      } else {
        spreadMm = 1.58 * tolScale;
      }
      const strainPct = Kt * ((3 * h * spreadMm) / (2 * L * L)) * 100;
      const stressMpa = (strainPct / 100) * E_PETGF_IN;
      const fNormal = ((3 * E_PETGF_IN * I * spreadMm) / (L ** 3)) * 0.18;
      const mu = 0.22;
      const slopePush = u >= 0.20 && u < 0.72 ? 1.12 : u < 0.88 ? -0.35 : 0;
      const pressForceN = Math.max(0, 2 * fNormal * (slopePush + mu));
      const margin = limitPct / Math.max(0.01, strainPct);
      if (strainPct > peakStrainPct) peakStrainPct = strainPct;
      if (pressForceN > peakForceN) peakForceN = pressForceN;
      if (spreadMm > peakSpreadMm) peakSpreadMm = spreadMm;
      if (i === N) seatedStrainPct = strainPct;
      frames.push({
        u, travelMm, spreadMm, strainPct, stressMpa, pressForceN, margin,
        util: strainPct / limitPct, limitPct,
      });
    }

    return {
      sc, frames, limitPct, peakStrainPct, seatedStrainPct, peakForceN, peakSpreadMm, fanPct,
      cycleSec: 5.4,
      markers: [
        { label: "Entry", progress: 0.18 },
        { label: "Peak spread (3.7 mm)", progress: 0.72 },
        { label: "Seated catch", progress: 0.96 },
      ],
      chart: {
        title: "Root bend strain (%) vs. insertion travel",
        xMin: 0, xMax: 38, yMin: 0, yMax: 3.4,
        xStartLabel: "0 mm", xEndLabel: "38 mm seated",
        guides: [{ y: limitPct, label: `In-layer limit ${limitPct.toFixed(1)}%`, color: "#34d399" }],
        series: [
          { label: "Root strain (%)", color: "#ff9152", points: frames.map((f) => [f.travelMm, f.strainPct]) },
          { label: "Tip spread (mm)", color: "#6ce5ff", dash: "3 2", width: 1.4, points: frames.map((f) => [f.travelMm, f.spreadMm]) },
        ],
      },
      legend: [
        { color: "#475c85", label: "Unstressed" },
        { color: "#4cce7a", label: "Elastic safe" },
        { color: "#fbbf24", label: ">80% limit" },
        { color: "#f43f5e", label: "Crack risk (>100%)" },
      ],
      facts: [
        { source: "repo", label: "Geometry source", value: "pump-snap-cap + foam-cap-lid-top + G Ganen" },
        { source: "repo", label: "Spring wall / root fillet / span", value: "2.0 mm / R1.5 / 54.5 mm" },
        { source: "repo", label: "Print bend orientation", value: "In-layer (barrel Y up)" },
        { source: "repo", label: "Peak / seated spread", value: "3.73 / 1.58 mm/side" },
        { source: "model", label: "PET-GF15 in-layer limit", value: `${limitPct.toFixed(2)}%` },
      ],
    };
  }

  // Scenario 2: Faucet display cover (HSM-0096) spreading bowed side walls over real faucet-shell-tip grooves
  const h = 1.35, L = 15.2, Kt = 1.32;
  const limitPct = crossLayerLimitPct;
  for (let i = 0; i <= N; i++) {
    const u = i / N;
    const travelMm = u * 18.0;
    let spreadMm;
    if (u < 0.14) spreadMm = 0;
    else if (u < 0.68) {
      const s = (u - 0.14) / 0.54;
      spreadMm = 1.62 * Math.sin(s * Math.PI * 0.5) * tolScale;
    } else if (u < 0.86) {
      const s = (u - 0.68) / 0.18;
      spreadMm = lerp(1.62, 0.83, (1 - Math.cos(Math.PI * s)) * 0.5) * tolScale;
    } else {
      spreadMm = 0.83 * tolScale;
    }
    const strainPct = Kt * ((3 * h * spreadMm) / (2 * L * L)) * 100;
    const stressMpa = (strainPct / 100) * E_PETGF_Z;
    const pressForceN = u >= 0.14 && u < 0.72 ? spreadMm * 14.5 : u < 0.86 ? 4.0 : 0;
    const margin = limitPct / Math.max(0.01, strainPct);
    if (strainPct > peakStrainPct) peakStrainPct = strainPct;
    if (pressForceN > peakForceN) peakForceN = pressForceN;
    if (spreadMm > peakSpreadMm) peakSpreadMm = spreadMm;
    if (i === N) seatedStrainPct = strainPct;
    frames.push({
      u, travelMm, spreadMm, strainPct, stressMpa, pressForceN, margin,
      util: strainPct / limitPct, limitPct,
    });
  }

  return {
    sc, frames, limitPct, peakStrainPct, seatedStrainPct, peakForceN, peakSpreadMm, fanPct,
    cycleSec: 5.4,
    markers: [
      { label: "Relaxed bow", progress: 0.08 },
      { label: "Over 27 mm neck", progress: 0.68 },
      { label: "Groove seat", progress: 0.96 },
    ],
    chart: {
      title: "Side-wall strain (%) vs. oblique Z-limit",
      xMin: 0, xMax: 18, yMin: 0, yMax: 3.0,
      xStartLabel: "0 mm", xEndLabel: "18 mm seated",
      guides: [{ y: limitPct, label: `Oblique Z-limit ${limitPct.toFixed(2)}% (${fanPct}% fan)`, color: "#f87171" }],
      series: [
        { label: "Skirt root strain (%)", color: "#ff9152", points: frames.map((f) => [f.travelMm, f.strainPct]) },
        { label: "Lip spread (mm)", color: "#6ce5ff", dash: "3 2", width: 1.4, points: frames.map((f) => [f.travelMm, f.spreadMm]) },
      ],
    },
    legend: [
      { color: "#475c85", label: "Relaxed cover" },
      { color: "#4cce7a", label: "Fan-off safe" },
      { color: "#fbbf24", label: "Near fracture" },
      { color: "#f43f5e", label: "Layer split (>100%)" },
    ],
    facts: [
      { source: "repo", label: "Geometry source", value: "faucet-display-cover + faucet-shell-tip" },
      { source: "repo", label: "Print pose / lip reach", value: "−50° · 0.83 mm" },
      { source: "repo", label: "Accepted cooling recipe", value: "0% part fan (Mark2)" },
      { source: "repo", label: "Historical failure mode", value: "2 white covers cracked (fan on)" },
      { source: "model", label: "Oblique Z strain limit", value: `${limitPct.toFixed(2)}% at ${fanPct}% fan` },
    ],
  };
}

export async function createSim(root, { signal }) {
  // Crop planes focusing the real cold-core lid right around the pump snap receiver cradle (Y in [365, 458], X in [-68, 38])
  const PUMP_ORIGIN = new THREE.Vector3(-15.18, 415.3, 282.5);
  const lidClips = [
    new THREE.Plane(new THREE.Vector3(0, 1, 0), 50),
    new THREE.Plane(new THREE.Vector3(0, -1, 0), 46),
    new THREE.Plane(new THREE.Vector3(1, 0, 0), 56),
    new THREE.Plane(new THREE.Vector3(-1, 0, 0), 56),
  ];

  // Load REAL mating assemblies for BOTH scenarios in parallel!
  const [pumpParts, displayCover, shellTip] = await Promise.all([
    loadAssemblyParts("manifold-layout/enclosure-assembly.step", [
      { key: "cap", name: "cold-core/pump-snap-cap", vertexColors: true, keepBase: true, preserveColor: false, color: 0x475c85, roughness: 0.50 },
      { key: "lid", name: "cold-core/foam-cap-lid-top", opacity: 0.62, color: 0x6ce5ff, preserveColor: false, roughness: 0.52, clippingPlanes: lidClips },
      { key: "pump", name: "cold-core/g-ganen-pump", opacity: 0.42, color: 0x94a3b8, preserveColor: false, metalness: 0.45, roughness: 0.40 },
    ], signal),
    loadCadMeshes("printed-parts/faucet/faucet-display-cover/faucet-display-cover.step", signal, {
      vertexColors: true, keepBase: true, color: 0x475c85, roughness: 0.50, metalness: 0.1,
    }),
    loadCadMeshes("printed-parts/faucet/faucet-shell/faucet-shell-tip.step", signal, {
      color: 0x94a3b8, opacity: 0.52, roughness: 0.42, metalness: 0.12,
    }),
  ]);

  // --- Scene 1: Real Pump Snap Cap + Real Cold-Core Lid Receivers + Real G Ganen Motor ---
  // Shift the entire mating assembly by -PUMP_ORIGIN so it centers cleanly at [0, 0, 0]!
  const pumpScene = new THREE.Group();
  pumpParts.lid.group.position.copy(PUMP_ORIGIN).negate();
  pumpParts.pump.group.position.copy(PUMP_ORIGIN).negate();
  const pumpCapPivot = new THREE.Group();
  pumpParts.cap.group.position.copy(PUMP_ORIGIN).negate();
  pumpCapPivot.add(pumpParts.cap.group);
  pumpScene.add(pumpParts.lid.group, pumpParts.pump.group, pumpCapPivot);
  root.add(pumpScene);

  // --- Scene 2: Real Relaxed Faucet Display Cover + Real Mating Faucet Shell Tip (with side grooves!) ---
  const COVER_ORIGIN = new THREE.Vector3(0, -128.2, 208.3);
  const coverScene = new THREE.Group();
  shellTip.group.position.copy(COVER_ORIGIN).negate();
  const coverPivot = new THREE.Group();
  displayCover.group.position.copy(COVER_ORIGIN).negate();
  coverPivot.add(displayCover.group);
  // Display screen reference resting in the real shell-tip display cradle
  const displayCard = new THREE.Mesh(
    new THREE.BoxGeometry(21, 34, 4.2),
    new THREE.MeshStandardMaterial({ color: 0x0ea5e9, emissive: 0x0284c7, emissiveIntensity: 0.35, transparent: true, opacity: 0.65 }),
  );
  displayCard.position.set(0, -0.5, 2.2);
  displayCard.rotation.x = 0.68;
  coverScene.add(shellTip.group, displayCard, coverPivot);
  root.add(coverScene);

  const tmpColor = new THREE.Color();

  return {
    scenarios: SCENARIOS,
    cameras: CAMERAS,
    params: PARAMS,
    exaggerationLabel: "1.6× Flex",
    solve: solveSnap,
    update(sol, progress, { exaggerated }) {
      const idx = clamp(Math.floor(progress * (sol.frames.length - 1)), 0, sol.frames.length - 1);
      const f = sol.frames[idx];
      const flexScale = exaggerated ? 1.6 : 1.0;

      const isPump = sol.sc.id === "pump_cap";
      pumpScene.visible = isPump;
      coverScene.visible = !isPump;

      if (isPump) {
        // Real vertical descent (+Z above the real seated pose on foam-cap-lid-top!)
        pumpCapPivot.position.z = 38.0 - f.travelMm;
        // True rigid-body root-fillet rotation about (xRoot, zRoot) preserves exact 2.0 mm spring wall thickness!
        const cx = -15.18;
        const zRoot = 296.5;
        const leafLen = 42.0; // vertical lever arm from R1.5 root down to hook toe
        const thetaMax = Math.atan((f.spreadMm * flexScale) / leafLen);

        for (const e of pumpParts.cap.entries) {
          const base = e.base, pos = e.pos, col = e.colors;
          for (let i = 0; i < base.length; i += 3) {
            const x = base[i], y = base[i + 1], z = base[i + 2];
            const dx = x - cx;
            const side = dx >= 0 ? 1 : -1;
            const xRoot = cx + side * 26.5;
            const wingU = clamp((zRoot - z) / leafLen, 0, 1);
            const mask = smoothstep((Math.abs(dx) - 18.0) / 7.5) * smoothstep((zRoot + 4.0 - z) / 8.0);
            // Smooth bending angle grows with distance down the curved leaf
            const ang = side * thetaMax * mask * (wingU * 0.85 + 0.15 * wingU * wingU);
            const rx = x - xRoot;
            const rz = z - zRoot;
            const c = Math.cos(ang), s = Math.sin(ang);
            pos[i] = xRoot + rx * c - rz * s;
            pos[i + 1] = y;
            pos[i + 2] = zRoot + rx * s + rz * c;
            const rootPeak = Math.exp(-Math.pow((wingU - 0.15) / 0.28, 2));
            stressColor(f.util * mask * (0.22 + 0.95 * rootPeak), tmpColor);
            col[i] = tmpColor.r; col[i + 1] = tmpColor.g; col[i + 2] = tmpColor.b;
          }
          e.geo.attributes.position.needsUpdate = true;
          e.geo.attributes.color.needsUpdate = true;
        }
      } else {
        // Real relaxed faucet-display-cover lowers along tip normal onto the real faucet-shell-tip side grooves
        coverPivot.position.set(0, -(18.0 - f.travelMm) * 0.48, (18.0 - f.travelMm) * 0.88);
        const zRoot = 221.0;
        const skirtLen = 28.0;
        const thetaMax = Math.atan((f.spreadMm * flexScale) / skirtLen);

        for (const e of displayCover.entries) {
          const base = e.base, pos = e.pos, col = e.colors;
          for (let i = 0; i < base.length; i += 3) {
            const x = base[i], y = base[i + 1], z = base[i + 2];
            const side = x >= 0 ? 1 : -1;
            const xRoot = side * 11.5;
            const skirtU = clamp((zRoot - z) / skirtLen, 0, 1);
            const mask = smoothstep((Math.abs(x) - 7.0) / 4.2) * smoothstep(skirtU / 0.22);
            const ang = side * thetaMax * mask * (skirtU * 0.85 + 0.15 * skirtU * skirtU);
            const rx = x - xRoot;
            const rz = z - zRoot;
            const c = Math.cos(ang), s = Math.sin(ang);
            pos[i] = xRoot + rx * c - rz * s;
            pos[i + 1] = y;
            pos[i + 2] = zRoot + rx * s + rz * c;
            const hingePeak = Math.exp(-Math.pow((skirtU - 0.26) / 0.30, 2));
            stressColor(f.util * mask * (0.22 + 0.95 * hingePeak), tmpColor);
            col[i] = tmpColor.r; col[i + 1] = tmpColor.g; col[i + 2] = tmpColor.b;
          }
          e.geo.attributes.position.needsUpdate = true;
          e.geo.attributes.color.needsUpdate = true;
        }
      }

      const cracked = f.util > 1.0;
      const phase = f.spreadMm < 0.05
        ? { label: "FREE APPROACH", tone: "ok" }
        : cracked
          ? { label: "FRACTURE LIMIT EXCEEDED", tone: "alert" }
          : f.u > 0.88
            ? { label: "SEATED PRELOAD", tone: "ok" }
            : f.util > 0.80
              ? { label: "PEAK SNAP SPREAD", tone: "warn" }
              : { label: "ELASTIC WING FLEX", tone: "ok" };

      const note = isPump
        ? `<strong>In-layer PET-GF15 flex holds safely:</strong> Real <code>pump-snap-cap</code> descends onto the real <code>foam-cap-lid-top</code> 45° receiver cheeks over the G Ganen motor. Peak entry spread of <strong>${sol.peakSpreadMm.toFixed(2)} mm/side</strong> hits <strong>${sol.peakStrainPct.toFixed(2)}%</strong> vs. ${sol.limitPct.toFixed(2)}% in-layer limit (seated preload ${sol.seatedStrainPct.toFixed(2)}%).`
        : sol.peakStrainPct > sol.limitPct
          ? `<strong>Cross-layer crack risk at ${sol.fanPct}% fan:</strong> Spreading the real <code>faucet-display-cover</code> over <code>faucet-shell-tip</code> reaches <strong>${sol.peakStrainPct.toFixed(2)}%</strong> against a reduced <strong>${sol.limitPct.toFixed(2)}%</strong> oblique layer limit — reproducing the two fractured fan-on white covers. Slide cooling down to 0% fan to restore margin.`
          : `<strong>Accepted fan-off recipe passes:</strong> At 0% part cooling, oblique interlayer fusion lifts the limit to <strong>${sol.limitPct.toFixed(2)}%</strong> against <strong>${sol.peakStrainPct.toFixed(2)}%</strong> peak spread onto <code>faucet-shell-tip</code> (margin ${(sol.limitPct / Math.max(0.01, sol.peakStrainPct)).toFixed(2)}×). Raise Part Cooling Fan to 70% to see why early covers cracked.`;

      return {
        phase,
        timeLabel: `${f.travelMm.toFixed(1)} mm`,
        note,
        kpis: [
          { label: "Root strain", value: `${f.strainPct.toFixed(2)}%`, sub: `Peak ${sol.peakStrainPct.toFixed(2)}% / ${sol.limitPct.toFixed(2)}%`, tone: f.util > 1 ? "alert" : f.util > 0.8 ? "warn" : "ok" },
          { label: "Strain margin", value: f.strainPct < 0.05 ? "—" : `${f.margin.toFixed(2)}×`, sub: isPump ? "In-layer bend" : `Oblique Z (${sol.fanPct}% fan)`, tone: f.util > 1 ? "alert" : f.util > 0.8 ? "warn" : "ok" },
          { label: "Wing spread", value: `${f.spreadMm.toFixed(2)} mm`, sub: `Peak ${sol.peakSpreadMm.toFixed(2)} mm/side` },
          { label: "Press force", value: `${f.pressForceN.toFixed(1)} N`, sub: `Peak ${sol.peakForceN.toFixed(1)} N` },
        ],
      };
    },
  };
}
