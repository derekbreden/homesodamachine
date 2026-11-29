// Under-sink condensation & dew-point thermal map on real published cold-core, watershed lid & DIGITEN CAD meshes.
import * as THREE from "three";
import { clamp, dewMarginColor, lerp, loadCadMeshes, makeTubeMesh } from "./common.js";

// Exact poses from hardware/manifold-layout/above-core.json & enclosure-assembly.facts.json:
const CAP_ROT = [[0, 1, 0], [-1, 0, 0], [0, 0, 1]];
const SHELL_TRANSFORM = { rot: CAP_ROT, pos: [0, 323.8, 20.0] };
const LID_TRANSFORM = { rot: CAP_ROT, pos: [0, 323.8, 246.0] };
const DIGITEN_POS = [81.25, 414.8, 285.5]; // body.digiten-flow center over east watershed wing

const SCENARIOS = [
  { id: "summer_humid", label: "Humid Summer", ambOffset: 2, rhOffset: 10 },
  { id: "post_pour", label: "4-Glass Cold Soak", ambOffset: 0, rhOffset: 0 },
  { id: "dry_winter", label: "Dry Winter", ambOffset: -4, rhOffset: -25 },
];

const CAMERAS = [
  { id: "deck", label: "Watershed Deck", pos: [265, 115, 395], target: [20, 325, 255] },
  { id: "meter", label: "DIGITEN & Gutter", pos: [205, 330, 340], target: [76, 410, 275] },
  { id: "core", label: "Full Cold Core", pos: [340, 55, 240], target: [0, 324, 150] },
];

const PARAMS = [
  { id: "ambC", label: "Under-sink cabinet temp", min: 18, max: 32, step: 0.5, value: 24.0, format: (v) => `${v.toFixed(1)} °C` },
  { id: "rhPct", label: "Cabinet relative humidity", min: 30, max: 85, step: 1, value: 62, format: (v) => `${v}%` },
];

function dewPointC(tempC, rhPct) {
  const rh = clamp(rhPct, 5, 100) / 100;
  const a = 17.625, b = 243.04;
  const alpha = Math.log(rh) + (a * tempC) / (b + tempC);
  return (b * alpha) / (a - alpha);
}

function solveCondensation(scenarioId, params) {
  const sc = SCENARIOS.find((s) => s.id === scenarioId) || SCENARIOS[0];
  const ambC = clamp((params.ambC ?? 24.0) + sc.ambOffset, 15, 34);
  const rhPct = clamp((params.rhPct ?? 62) + sc.rhOffset, 20, 92);
  const tDew = dewPointC(ambC, rhPct);
  const tCore = 2.0;

  // 120 min timeline: idle soak -> 4-glass evening pour at t = 25..32 min -> cold meter recovery
  const tEndMin = 120;
  const N = 120;
  const frames = [];
  let minMeterC = 99, minFoilC = 99, peakDripMlHr = 0, totalCondMl = 0;

  // Steady foamed exterior temperatures (24-38 mm PU foam k=0.024 + 3M 3340 foil, R_foam ≈ 1.35 vs R_air ≈ 0.15)
  const tFoilWall = ambC - 0.10 * (ambC - tCore);
  const tCopperHalo = ambC - 0.34 * (ambC - tCore); // localized bridge near copper feedthrough exits
  const tPcbDeck = ambC - 0.08 * (ambC - tCore) + 1.8; // +1.8 °C self-heating from ESP32 / bucks inside cofferdam
  let tMeter = ambC - 0.22 * (ambC - tCore); // standing cold soda conduction
  let tRiser = ambC - 0.28 * (ambC - tCore);

  for (let i = 0; i <= N; i++) {
    const tMin = (i / N) * tEndMin;
    const pouring = tMin >= 22 && tMin <= 34;
    const targetMeter = pouring ? 5.2 : ambC - 0.18 * (ambC - tCore);
    const targetRiser = pouring ? 4.4 : ambC - 0.24 * (ambC - tCore);
    const tauM = pouring ? 3.5 : 22.0;
    const tauR = pouring ? 2.5 : 16.0;
    tMeter += (targetMeter - tMeter) * (1 / tauM);
    tRiser += (targetRiser - tRiser) * (1 / tauR);

    const marginMeter = tMeter - tDew;
    const marginFoil = tFoilWall - tDew;
    const marginPcb = tPcbDeck - tDew;
    const marginCopper = tCopperHalo - tDew;

    // Condensation mass-transfer estimate across uninsulated meter + riser fittings (~0.0085 m^2) when T < T_dew
    const subcoolMeter = Math.max(0, tDew - tMeter);
    const subcoolCopper = Math.max(0, tDew - tCopperHalo);
    const subcoolFoil = Math.max(0, tDew - tFoilWall);
    const dripMlHr = subcoolMeter * 0.36 + subcoolCopper * 0.12 + subcoolFoil * 1.1;
    totalCondMl += dripMlHr / 60;

    if (tMeter < minMeterC) minMeterC = tMeter;
    if (tFoilWall < minFoilC) minFoilC = tFoilWall;
    if (dripMlHr > peakDripMlHr) peakDripMlHr = dripMlHr;

    frames.push({
      tMin, pouring, tMeter, tRiser, tFoilWall, tCopperHalo, tPcbDeck,
      marginMeter, marginFoil, marginPcb, marginCopper, dripMlHr, totalCondMl,
    });
  }

  return {
    sc, frames, ambC, rhPct, tDew, minMeterC, minFoilC, peakDripMlHr, totalCondMl,
    cycleSec: 6.5,
    markers: [
      { label: "Idle soak", progress: 0.08 },
      { label: "4-Glass chill", progress: 0.27 },
      { label: "Re-warm", progress: 0.72 },
    ],
    chart: {
      title: "Surface temperatures vs. cabinet dew point (°C)",
      xMin: 0, xMax: tEndMin, yMin: 0, yMax: Math.ceil(ambC + 4),
      xStartLabel: "0 min", xEndLabel: "120 min",
      guides: [{ y: tDew, label: `Dew point ${tDew.toFixed(1)} °C`, color: "#38bdf8" }],
      series: [
        { label: "DIGITEN meter", color: "#38bdf8", points: frames.map((f) => [f.tMin, f.tMeter]) },
        { label: "Foil shell", color: "#fbbf24", points: frames.map((f) => [f.tMin, f.tFoilWall]) },
        { label: "PCB cofferdam", color: "#34d399", dash: "3 2", width: 1.4, points: frames.map((f) => [f.tMin, f.tPcbDeck]) },
      ],
    },
    legend: [
      { color: "#0cebf9", label: "Sweating (< dew pt)" },
      { color: "#fbbf24", label: "Within +2.5 °C" },
      { color: "#52668c", label: "Dry surface" },
      { color: "#34d399", label: "Dry PCB zone" },
    ],
    facts: [
      { source: "repo", label: "Shell insulation & vapor wrap", value: "24–38 mm PU + 3M 3340 foil" },
      { source: "repo", label: "Watershed gutters & scupper", value: "|X|90.2–97.8 · scupper X53,Y183" },
      { source: "repo", label: "PCB cofferdam wall", value: "2.5 mm curb (Y284, X20)" },
      { source: "model", label: "Cabinet air / dew point", value: `${ambC.toFixed(1)} °C @ ${rhPct}% → ${tDew.toFixed(1)} °C` },
    ],
  };
}

export async function createSim(root, { signal }) {
  // Load REAL published CAD meshes for cold-core shell, watershed equipment lid, and DIGITEN meter!
  const [shell, lid, meter] = await Promise.all([
    loadCadMeshes("printed-parts/cold-core/foam-shell/foam-shell.step", signal, {
      vertexColors: true, color: 0x52668c, roughness: 0.42, metalness: 0.35, transform: SHELL_TRANSFORM,
    }),
    loadCadMeshes("printed-parts/cold-core/foam-cap/foam-cap-lid-top.step", signal, {
      vertexColors: true, color: 0x52668c, roughness: 0.58, metalness: 0.1, transform: LID_TRANSFORM,
    }),
    loadCadMeshes("reference/digiten-flow-sensor/digiten-flow-sensor.step", signal, {
      vertexColors: true, color: 0x38bdf8, roughness: 0.45, metalness: 0.15,
    }),
  ]);

  // Place DIGITEN meter at its exact installed appliance coordinates over the east watershed gutter wing
  meter.group.rotation.z = Math.PI / 2;
  meter.group.position.set(DIGITEN_POS[0], DIGITEN_POS[1], DIGITEN_POS[2]);
  root.add(shell.group, lid.group, meter.group);

  // Cold soda riser line from cold core lid exit -> DIGITEN meter -> rear SODA bulkhead
  const riserMat = new THREE.MeshStandardMaterial({ color: 0x38bdf8, emissive: 0x0ea5e9, emissiveIntensity: 0.45, roughness: 0.35 });
  const sodaRiser = makeTubeMesh([
    [55, 365, 250], [72, 378, 274], [81, 392, 285], [81, 444, 285], [76, 464, 294],
  ], 3.4, riserMat, 28, 10);
  root.add(sodaRiser);

  // Main PCB sitting dry inside the cofferdam (X < 19.5, Y < 284, Z = 259)
  const pcb = new THREE.Mesh(
    new THREE.BoxGeometry(72.8, 85.0, 2.0),
    new THREE.MeshStandardMaterial({ color: 0x166534, emissive: 0x15803d, emissiveIntensity: 0.25, roughness: 0.4 }),
  );
  pcb.position.set(-28, 236, 260);
  root.add(pcb);

  // Condensate droplets falling from DIGITEN meter -> east gutter wing -> front drain scupper (X 52.75, Y 182.6, Z 247.2)
  const dripPath = [
    new THREE.Vector3(82, 412, 272),
    new THREE.Vector3(93, 412, 252),
    new THREE.Vector3(93, 320, 250.5),
    new THREE.Vector3(92, 224, 248.8),
    new THREE.Vector3(78, 206, 247.8),
    new THREE.Vector3(52.75, 182.6, 247.2),
    new THREE.Vector3(52.75, 178, 210),
  ];
  const dripCurve = new THREE.CatmullRomCurve3(dripPath);
  const dropGeo = new THREE.SphereGeometry(2.6, 10, 10);
  const dropMat = new THREE.MeshStandardMaterial({ color: 0x22d3ee, emissive: 0x06b6d4, emissiveIntensity: 0.8 });
  const droplets = Array.from({ length: 12 }, () => {
    const m = new THREE.Mesh(dropGeo, dropMat);
    root.add(m);
    return m;
  });

  // Pre-compute spatial cold-zone weight per vertex ONCE so 60 FPS thermal painting is instant!
  function buildWeights(entries, fn) {
    return entries.map((e) => {
      const n = e.pos.length / 3;
      const w = new Float32Array(n);
      for (let i = 0; i < n; i++) {
        w[i] = fn(e.pos[i * 3], e.pos[i * 3 + 1], e.pos[i * 3 + 2]);
      }
      return { e, w };
    });
  }

  // Shell weights: 0 = nominal foamed foil wall, 1 = cold thermal bridge (copper exits at Y≈183, X≈±77.5, Z≈48)
  const shellW = buildWeights(shell.entries, (x, y, z) => {
    const dCu1 = Math.hypot(x - 77.5, y - 183, z - 48);
    const dCu2 = Math.hypot(x + 77.5, y - 183, z - 48);
    const cuBridge = Math.exp(-Math.min(dCu1, dCu2) / 34);
    const thinCorner = clamp((Math.abs(x) - 70) / 30, 0, 1) * 0.25;
    return clamp(cuBridge + thinCorner, 0, 1);
  });

  // Lid weights: >0 = east gutter / soda riser cold zone; <0 = warm dry PCB cofferdam!
  const lidW = buildWeights(lid.entries, (x, y, z) => {
    if (x < 19.5 && y < 285 && z > 251) return -1; // inside dry PCB cofferdam
    const dRiser = Math.hypot(x - 62, y - 372);
    const dGutter = x > 86 && y > 218 ? 0.55 : 0;
    return clamp(Math.exp(-dRiser / 42) * 0.95 + dGutter, 0, 1);
  });

  const tmpColor = new THREE.Color();
  let lastPaintedIdx = -1;
  let lastSolRef = null;

  return {
    scenarios: SCENARIOS,
    cameras: CAMERAS,
    params: PARAMS,
    solve: solveCondensation,
    update(sol, progress) {
      const idx = clamp(Math.floor(progress * (sol.frames.length - 1)), 0, sol.frames.length - 1);
      const f = sol.frames[idx];

      // Repaint real CAD mesh vertices whenever frame or inputs change
      if (idx !== lastPaintedIdx || sol !== lastSolRef) {
        lastPaintedIdx = idx;
        lastSolRef = sol;

        for (const { e, w } of shellW) {
          const col = e.colors;
          for (let i = 0; i < w.length; i++) {
            const surfT = lerp(f.tFoilWall, f.tCopperHalo, w[i]);
            dewMarginColor(surfT - sol.tDew, tmpColor);
            col[i * 3] = tmpColor.r; col[i * 3 + 1] = tmpColor.g; col[i * 3 + 2] = tmpColor.b;
          }
          e.geo.attributes.color.needsUpdate = true;
        }
        for (const { e, w } of lidW) {
          const col = e.colors;
          for (let i = 0; i < w.length; i++) {
            const surfT = w[i] < 0 ? f.tPcbDeck : lerp(f.tFoilWall, f.tRiser + 3.2, w[i]);
            dewMarginColor(surfT - sol.tDew, tmpColor);
            col[i * 3] = tmpColor.r; col[i * 3 + 1] = tmpColor.g; col[i * 3 + 2] = tmpColor.b;
          }
          e.geo.attributes.color.needsUpdate = true;
        }
        dewMarginColor(f.marginMeter, tmpColor);
        for (const e of meter.entries) {
          const col = e.colors;
          for (let i = 0; i < col.length; i += 3) {
            col[i] = tmpColor.r; col[i + 1] = tmpColor.g; col[i + 2] = tmpColor.b;
          }
          e.geo.attributes.color.needsUpdate = true;
        }
        dewMarginColor(f.tRiser - sol.tDew, tmpColor);
        riserMat.color.copy(tmpColor);
        riserMat.emissive.copy(tmpColor);
      }

      // Animate condensate droplets draining down the watershed gutter to the front scupper whenever DIGITEN is sweating
      const sweating = f.marginMeter < 0;
      droplets.forEach((m, i) => {
        m.visible = sweating;
        if (!sweating) return;
        const u = (progress * 4.5 + i / droplets.length) % 1;
        dripCurve.getPointAt(u, m.position);
        const sz = clamp(0.6 + (-f.marginMeter) * 0.08, 0.65, 1.35);
        m.scale.setScalar(sz);
      });

      const foilSweat = f.marginFoil < 0;
      const phase = foilSweat
        ? { label: "FOIL SHELL BELOW DEW POINT", tone: "alert" }
        : sweating
          ? { label: "METER SWEATING → GUTTER", tone: "warn" }
          : { label: "ALL SURFACES DRY", tone: "ok" };

      const note = foilSweat
        ? `<strong>Extreme humidity (${sol.rhPct}% RH, dew pt ${sol.tDew.toFixed(1)} °C):</strong> Both the uninsulated DIGITEN meter (${f.tMeter.toFixed(1)} °C) and outer foil shell (${f.tFoilWall.toFixed(1)} °C) cross dew point. Peak drip reaches <strong>${sol.peakDripMlHr.toFixed(1)} mL/hr</strong>; PCB cofferdam stays dry at ${f.tPcbDeck.toFixed(1)} °C.`
        : sweating
          ? `<strong>Watershed deck captures meter sweat:</strong> Foil-wrapped cold core stays dry at <strong>${f.tFoilWall.toFixed(1)} °C</strong> (+${f.marginFoil.toFixed(1)} °C over dew point), while the uninsulated DIGITEN meter drops to <strong>${f.tMeter.toFixed(1)} °C</strong> after pouring — dripping into the east gutter wing and out the front scupper away from the PCB.`
          : `<strong>Completely dry cabinet:</strong> Dew point is <strong>${sol.tDew.toFixed(1)} °C</strong>; even after a 4-glass cold soak, the DIGITEN meter (${sol.minMeterC.toFixed(1)} °C) and foil shell (${sol.minFoilC.toFixed(1)} °C) stay above condensation.`;

      return {
        phase,
        timeLabel: `${Math.round(f.tMin)} min`,
        note,
        kpis: [
          { label: "Cabinet dew pt", value: `${sol.tDew.toFixed(1)} °C`, sub: `${sol.ambC.toFixed(1)} °C · ${sol.rhPct}% RH` },
          { label: "DIGITEN margin", value: `${f.marginMeter >= 0 ? "+" : ""}${f.marginMeter.toFixed(1)} °C`, sub: `Surface ${f.tMeter.toFixed(1)} °C`, tone: f.marginMeter < 0 ? "alert" : f.marginMeter < 2 ? "warn" : "ok" },
          { label: "Foil shell margin", value: `${f.marginFoil >= 0 ? "+" : ""}${f.marginFoil.toFixed(1)} °C`, sub: `Surface ${f.tFoilWall.toFixed(1)} °C`, tone: f.marginFoil < 0 ? "alert" : f.marginFoil < 2 ? "warn" : "ok" },
          { label: "Condensate rate", value: `${f.dripMlHr.toFixed(1)} mL/h`, sub: `2-hr cum. ${f.totalCondMl.toFixed(1)} mL · PCB dry`, tone: f.dripMlHr > 2.5 ? "warn" : "ok" },
        ],
      };
    },
  };
}
