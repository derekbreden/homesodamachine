// Snap-fit assembly strain simulation on real published PET-GF CAD meshes (pump snap cap & faucet display cover).
import * as THREE from "three";
import { clamp, lerp, loadCadMeshes, stressColor } from "./common.js";

const E_PETGF_IN = 5200; // MPa Fiberon PET-GF15 in-layer flexural modulus
const E_PETGF_Z = 2700; // MPa cross-layer modulus

const SCENARIOS = [
  { id: "pump_cap", label: "Pump Snap Cap (In-Layer)" },
  { id: "display_cover", label: "Faucet Cover (Cross-Layer)" },
];

const CAMERAS = [
  { id: "pump_cap", label: "Pump Snap Cap", pos: [88, -112, 74], target: [0, 2, 26] },
  { id: "display_cover", label: "Display Cover", pos: [68, -68, 42], target: [0, 0, 2] },
  { id: "section", label: "Wing Section", pos: [0, -118, 28], target: [0, 0, 24] },
];

const PARAMS = [
  { id: "partFan", label: "Part cooling fan (interlayer fusion)", min: 0, max: 100, step: 5, value: 0, format: (v) => `${v}%` },
  { id: "interferenceScale", label: "Interference / wall tolerance", min: 0.75, max: 1.30, step: 0.05, value: 1.0, format: (v) => `${Math.round(v * 100)}%` },
];

function solveSnap(scenarioId, params) {
  const sc = SCENARIOS.find((s) => s.id === scenarioId) || SCENARIOS[0];
  const fanPct = params.partFan ?? 0;
  const tolScale = params.interferenceScale ?? 1.0;

  // Fan cooling hurts oblique cross-layer strain-at-break sharply (explaining the 2 fractured white display covers)
  const inLayerLimitPct = lerp(2.85, 2.35, fanPct / 100);
  const crossLayerLimitPct = lerp(2.45, 1.25, fanPct / 100);

  const frames = [];
  const N = 120;
  let peakStrainPct = 0, peakForceN = 0, seatedStrainPct = 0, peakSpreadMm = 0;

  if (sc.id === "pump_cap") {
    // Exact values from hardware/printed-parts/cold-core/foam-cap/pump-snap-fit.json:
    // wall h = 2.0 mm, root r = 1.5 mm (Kt = 1.28), leaf length L = 27.5 mm, span b = 54.5 mm
    // peak tip spread = 3.73 mm/side during entry, seated spread = 1.58 mm/side (printed) / 1.19 mm (CAD)
    const h = 2.0, L = 27.5, b = 54.5, Kt = 1.28;
    const I = (b * h ** 3) / 12;
    const limitPct = inLayerLimitPct;

    for (let i = 0; i <= N; i++) {
      const u = i / N;
      const travelMm = u * 38.0; // 38 mm straight vertical press to seated stop
      // Profile: free approach -> bevel ramp contact at u=0.22 -> peak spread over 45° nose at u=0.72 -> snap drop into shoulder at u=0.88 -> seated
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
      // Press force = 2 sides * F_normal * (sin(alpha) + mu*cos(alpha)) / (cos(alpha) - mu*sin(alpha))
      const fNormal = (3 * E_PETGF_IN * I * spreadMm) / (L ** 3) * 0.18; // curved-leaf compliance factor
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
        util: strainPct / limitPct,
        limitPct,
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
        { source: "repo", label: "Spring wall / root fillet / span", value: "2.0 mm / R1.5 / 54.5 mm" },
        { source: "repo", label: "Print bend orientation", value: "In-layer (barrel Z up)" },
        { source: "repo", label: "Peak / seated spread (measured)", value: "3.73 / 1.58 mm/side" },
        { source: "model", label: "PET-GF15 in-layer strain limit", value: `${limitPct.toFixed(2)}%` },
      ],
    };
  }

  // Scenario 2: Faucet display cover (HSM-0096) spreading bowed side walls over 27 mm neck at -50° print angle
  const h = 1.35, L = 15.2, Kt = 1.32;
  const limitPct = crossLayerLimitPct;
  for (let i = 0; i <= N; i++) {
    const u = i / N;
    const travelMm = u * 18.0; // 18 mm lowering onto neck grooves
    let spreadMm;
    if (u < 0.14) spreadMm = 0;
    else if (u < 0.68) {
      const s = (u - 0.14) / 0.54;
      spreadMm = 1.62 * Math.sin(s * Math.PI * 0.5) * tolScale;
    } else if (u < 0.86) {
      const s = (u - 0.68) / 0.18;
      spreadMm = lerp(1.62, 0.83, (1 - Math.cos(Math.PI * s)) * 0.5) * tolScale; // WING_REACH = 0.83 mm preload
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
      util: strainPct / limitPct,
      limitPct,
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
      { source: "repo", label: "Print orientation / lip reach", value: "−50° pose · 0.83 mm" },
      { source: "repo", label: "Accepted cooling recipe", value: "0% part fan (Mark2)" },
      { source: "repo", label: "Historical failure mode", value: "2 white covers fractured (fan on)" },
      { source: "model", label: "Oblique cross-layer limit", value: `${limitPct.toFixed(2)}% at ${fanPct}% fan` },
    ],
  };
}

export async function createSim(root, { signal }) {
  // Load BOTH real published snap-fit CAD meshes in parallel (both are compact v3 meshes!)
  const [pumpCap, displayCover] = await Promise.all([
    loadCadMeshes("printed-parts/cold-core/foam-cap/pump-snap-cap.step", signal, {
      vertexColors: true, keepBase: true, color: 0x475c85, roughness: 0.55, metalness: 0.1,
    }),
    loadCadMeshes("printed-parts/faucet/faucet-display-cover/faucet-display-cover.step", signal, {
      vertexColors: true, keepBase: true, color: 0x475c85, roughness: 0.52, metalness: 0.1,
    }),
  ]);

  // Group 1: Pump Snap Cap oriented upright (cap Z=0..54.5 is barrel axis along Y, cap -Y is crown up -> rotate +90° around X so crown is +Z!)
  const pumpScene = new THREE.Group();
  const pumpCapPivot = new THREE.Group();
  // In pump-snap-cap.step: X ∈ [-36.6, 36.6] across wings, Y ∈ [-30.7, 30.7] (crown at -Y, toes at +Y), Z ∈ [0, 54.5] axial span.
  // Rotate so crown is +Z, toes point -Z, axial span runs along Y [-27.25, +27.25].
  pumpCap.group.rotation.x = -Math.PI / 2;
  pumpCap.group.position.set(0, 27.25, 0);
  pumpCapPivot.add(pumpCap.group);
  pumpScene.add(pumpCapPivot);

  // Translucent mating receiver shoulders & motor can reference below the pump snap cap
  const refMat = new THREE.MeshStandardMaterial({ color: 0x64748b, roughness: 0.55, transparent: true, opacity: 0.34, depthWrite: false });
  const motorCan = new THREE.Mesh(new THREE.CylinderGeometry(23.2, 23.2, 68, 28), refMat);
  motorCan.position.set(0, 0, -2);
  const lidBase = new THREE.Mesh(new THREE.BoxGeometry(92, 68, 12), refMat);
  lidBase.position.set(0, 0, -34);
  const shoulderMat = new THREE.MeshStandardMaterial({ color: 0x6ce5ff, roughness: 0.4, transparent: true, opacity: 0.42 });
  for (const sx of [-31.5, 31.5]) {
    const cheek = new THREE.Mesh(new THREE.BoxGeometry(6, 58, 18), shoulderMat);
    cheek.position.set(sx, 0, -19);
    pumpScene.add(cheek);
  }
  pumpScene.add(motorCan, lidBase);
  root.add(pumpScene);

  // Group 2: Faucet Display Cover centered at origin (raw bounds X[-14.8, 14.8], Y[-149.1, -107.4], Z[185.6, 231.1])
  const coverScene = new THREE.Group();
  const coverPivot = new THREE.Group();
  displayCover.group.position.set(0, 128.2, -208.3);
  coverPivot.add(displayCover.group);
  coverScene.add(coverPivot);

  // Translucent Ø27 mm faucet gooseneck neck & display cradle inside the cover
  const neck = new THREE.Mesh(
    new THREE.CylinderGeometry(13.5, 13.5, 62, 28),
    new THREE.MeshStandardMaterial({ color: 0x94a3b8, roughness: 0.45, transparent: true, opacity: 0.36, depthWrite: false }),
  );
  neck.rotation.x = 0.52;
  neck.position.set(0, 2, -6);
  const grooveMat = new THREE.MeshStandardMaterial({ color: 0x6ce5ff, emissive: 0x0284c7, emissiveIntensity: 0.25, transparent: true, opacity: 0.55 });
  for (const sx of [-13.4, 13.4]) {
    const lip = new THREE.Mesh(new THREE.BoxGeometry(1.8, 26, 3.2), grooveMat);
    lip.position.set(sx, 0, -8);
    coverScene.add(lip);
  }
  coverScene.add(neck);
  root.add(coverScene);

  const tmpColor = new THREE.Color();
  const baseColor = new THREE.Color(0x475c85);

  return {
    scenarios: SCENARIOS,
    cameras: CAMERAS,
    params: PARAMS,
    exaggerationLabel: "2.5× Flex",
    solve: solveSnap,
    update(sol, progress, { exaggerated }) {
      const idx = clamp(Math.floor(progress * (sol.frames.length - 1)), 0, sol.frames.length - 1);
      const f = sol.frames[idx];
      const flexScale = exaggerated ? 2.5 : 1.0;

      const isPump = sol.sc.id === "pump_cap";
      pumpScene.visible = isPump;
      coverScene.visible = !isPump;

      const smooth = (t) => { const c = clamp(t, 0, 1); return c * c * (3 - 2 * c); };
      if (isPump) {
        // Vertical descent: starts 38 mm above seated stop
        pumpCapPivot.position.z = 38.0 - f.travelMm;
        for (const e of pumpCap.entries) {
          const base = e.base, pos = e.pos, col = e.colors;
          for (let i = 0; i < base.length; i += 3) {
            const x = base[i], y = base[i + 1], z = base[i + 2];
            const side = x >= 0 ? 1 : -1;
            const wingU = clamp((y + 12) / 42.7, 0, 1);
            const mask = smooth((Math.abs(x) - 14) / 6) * smooth((y + 16) / 6);
            pos[i] = x + side * f.spreadMm * flexScale * wingU * wingU * mask;
            pos[i + 1] = y;
            pos[i + 2] = z;
            const rootPeak = Math.exp(-Math.pow((wingU - 0.16) / 0.28, 2));
            stressColor(f.util * mask * (0.2 + 0.95 * rootPeak), tmpColor);
            col[i] = tmpColor.r; col[i + 1] = tmpColor.g; col[i + 2] = tmpColor.b;
          }
          e.geo.attributes.position.needsUpdate = true;
          e.geo.attributes.color.needsUpdate = true;
        }
      } else {
        // Faucet display cover lowers onto neck; side walls spread smoothly outward over Ø27 mm neck
        coverPivot.position.set(0, -(18.0 - f.travelMm) * 0.45, (18.0 - f.travelMm) * 0.88);
        for (const e of displayCover.entries) {
          const base = e.base, pos = e.pos, col = e.colors;
          for (let i = 0; i < base.length; i += 3) {
            const x = base[i], y = base[i + 1], z = base[i + 2];
            const zRel = z - 208.3;
            const skirtU = clamp((10 - zRel) / 28, 0, 1);
            const side = x >= 0 ? 1 : -1;
            const mask = smooth((Math.abs(x) - 7.0) / 4.0) * smooth(skirtU / 0.22);
            pos[i] = x + side * f.spreadMm * flexScale * skirtU * skirtU * mask;
            pos[i + 1] = y;
            pos[i + 2] = z;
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
        ? `<strong>In-layer PET-GF15 flex holds safely:</strong> Printing the pump cap along the motor axis aligns continuous perimeters along the 2.0 mm curved springs. Peak entry spread of <strong>${sol.peakSpreadMm.toFixed(2)} mm/side</strong> hits <strong>${sol.peakStrainPct.toFixed(2)}%</strong> strain vs. ${sol.limitPct.toFixed(2)}% in-layer limit (seated preload ${sol.seatedStrainPct.toFixed(2)}%).`
        : sol.peakStrainPct > sol.limitPct
          ? `<strong>Cross-layer crack risk at ${sol.fanPct}% fan:</strong> At −50° print pose, spreading the display cover over the 27 mm neck reaches <strong>${sol.peakStrainPct.toFixed(2)}%</strong> against a reduced <strong>${sol.limitPct.toFixed(2)}%</strong> oblique layer limit — reproducing the two fractured fan-on covers. Slide cooling down to 0% fan to restore margin.`
          : `<strong>Accepted fan-off recipe passes:</strong> With 0% part cooling, oblique interlayer fusion lifts the limit to <strong>${sol.limitPct.toFixed(2)}%</strong> against <strong>${sol.peakStrainPct.toFixed(2)}%</strong> peak spread strain (margin ${(sol.limitPct / Math.max(0.01, sol.peakStrainPct)).toFixed(2)}×). Try raising Part Cooling Fan to 70% to see why the early white covers broke.`;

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
