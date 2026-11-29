// High-fidelity under-sink condensation & dew-point map on real enclosure-assembly cold-core, watershed lid, PCBA & soda-line CAD meshes.
import * as THREE from "three";
import { clamp, dewMarginColor, lerp, loadAssemblyParts } from "./common.js";

const ASSEMBLY = "manifold-layout/enclosure-assembly.step";

const SCENARIOS = [
  { id: "summer_humid", label: "Humid Summer", ambOffset: 2, rhOffset: 10 },
  { id: "post_pour", label: "4-Glass Cold Soak", ambOffset: 0, rhOffset: 0 },
  { id: "dry_winter", label: "Dry Winter", ambOffset: -4, rhOffset: -25 },
];

const CAMERAS = [
  { id: "deck", label: "Watershed Deck", pos: [265, 118, 392], target: [16, 326, 258] },
  { id: "meter", label: "DIGITEN & Gutter", pos: [195, 325, 345], target: [76, 412, 278] },
  { id: "core", label: "Full Cold Core", pos: [338, 62, 245], target: [0, 324, 152] },
];

const PARAMS = [
  { id: "ambC", label: "Under-sink cabinet temp", min: 18, max: 32, step: 0.5, value: 24.0, format: (v) => `${v.toFixed(1)} °C` },
  { id: "rhPct", label: "Cabinet relative humidity", min: 30, max: 85, step: 1, value: 62, format: (v) => `${v}%` },
  { id: "insulateRiser", type: "toggle", quick: true, label: "Foam Sleeve", value: false },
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
  const insulated = !!params.insulateRiser;
  const tDew = dewPointC(ambC, rhPct);
  const tCore = 2.0;

  const tEndMin = 120;
  const N = 120;
  const frames = [];
  let minMeterC = 99, minFoilC = 99, peakDripMlHr = 0, totalCondMl = 0;

  const tFoilWall = ambC - 0.10 * (ambC - tCore);
  const tCopperHalo = ambC - 0.34 * (ambC - tCore);
  const tPcbDeck = ambC - 0.08 * (ambC - tCore) + 1.8;

  // Insulating the riser & meter body with 6 mm closed-cell foam raises outer surface temperature dramatically
  const meterChillFrac = insulated ? 0.30 : 0.85;
  const riserChillFrac = insulated ? 0.14 : 0.89;

  let tMeter = ambC - 0.22 * meterChillFrac * (ambC - tCore);
  let tRiser = ambC - 0.28 * riserChillFrac * (ambC - tCore);

  for (let i = 0; i <= N; i++) {
    const tMin = (i / N) * tEndMin;
    const pouring = tMin >= 22 && tMin <= 34;
    const targetMeter = pouring ? ambC - meterChillFrac * (ambC - 2.6) : ambC - 0.18 * meterChillFrac * (ambC - tCore);
    const targetRiser = pouring ? ambC - riserChillFrac * (ambC - 2.3) : ambC - 0.24 * riserChillFrac * (ambC - tCore);
    tMeter += (targetMeter - tMeter) * (1 / (pouring ? 3.5 : 22.0));
    tRiser += (targetRiser - tRiser) * (1 / (pouring ? 2.5 : 16.0));

    const marginMeter = tMeter - tDew;
    const marginRiser = tRiser - tDew;
    const marginFoil = tFoilWall - tDew;
    const marginPcb = tPcbDeck - tDew;

    const subcoolMeter = Math.max(0, tDew - tMeter);
    const subcoolRiser = Math.max(0, tDew - tRiser);
    const subcoolCopper = Math.max(0, tDew - tCopperHalo);
    const subcoolFoil = Math.max(0, tDew - tFoilWall);
    const dripMlHr = subcoolMeter * (insulated ? 0.14 : 0.26) + subcoolRiser * 0.14 + subcoolCopper * 0.10 + subcoolFoil * 1.1;
    totalCondMl += dripMlHr / 60;

    if (tMeter < minMeterC) minMeterC = tMeter;
    if (tFoilWall < minFoilC) minFoilC = tFoilWall;
    if (dripMlHr > peakDripMlHr) peakDripMlHr = dripMlHr;

    frames.push({
      tMin, pouring, tMeter, tRiser, tFoilWall, tCopperHalo, tPcbDeck,
      marginMeter, marginRiser, marginFoil, marginPcb, dripMlHr, totalCondMl,
    });
  }

  return {
    sc, frames, ambC, rhPct, tDew, insulated, minMeterC, minFoilC, peakDripMlHr, totalCondMl,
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
      { color: "#34d399", label: "Dry PCBA zone" },
    ],
    facts: [
      { source: "repo", label: "Geometry source", value: "enclosure-assembly.step" },
      { source: "repo", label: "Shell insulation & foil", value: "24–38 mm PU + 3M 3340 foil" },
      { source: "repo", label: "Watershed gutters & scupper", value: "|X|90.2–97.8 · scupper X53,Y183" },
      { source: "repo", label: "Riser foam sleeve", value: insulated ? "ON (6 mm closed-cell)" : "OFF (bare soda line)" },
      { source: "model", label: "Cabinet air / dew point", value: `${ambC.toFixed(1)} °C @ ${rhPct}% → ${tDew.toFixed(1)} °C` },
    ],
  };
}

export async function createSim(root, { signal }) {
  // Load ALL real installed CAD parts straight from enclosure-assembly.step at their exact appliance coordinates!
  const parts = await loadAssemblyParts(ASSEMBLY, [
    { key: "shell", name: "cold-core/foam-shell", vertexColors: true, preserveColor: false, color: 0x52668c, roughness: 0.42, metalness: 0.35 },
    { key: "lid", name: "cold-core/foam-cap-lid-top", vertexColors: true, preserveColor: false, color: 0x52668c, roughness: 0.56, metalness: 0.1 },
    { key: "meter", name: "digiten-flow", vertexColors: true, preserveColor: false, color: 0x38bdf8, roughness: 0.45, metalness: 0.15 },
    { key: "meterCap", name: "meter-snap-cap", opacity: 0.28, color: 0x94a3b8, preserveColor: false },
    { key: "sodaRise", name: "tube-soda-core-rise", vertexColors: true, preserveColor: false, color: 0x38bdf8, roughness: 0.34 },
    { key: "sodaOut", name: "tube-soda-meter-bulkhead", vertexColors: true, preserveColor: false, color: 0x38bdf8, roughness: 0.34 },
    { key: "sodaBend", name: "soda-bend-holder", opacity: 0.82 },
    { key: "bulkCarb", name: "bulkhead-carb", vertexColors: true, preserveColor: false, color: 0x64748b, roughness: 0.38 },
    { key: "insul", name: "soda-continuous-insulation", color: 0x1e293b, preserveColor: false, roughness: 0.85, opacity: 0.88 },
    { key: "pcba", name: "cold-core/pcba", color: 0x15803d, preserveColor: false, emissive: 0x166534, emissiveIntensity: 0.25, roughness: 0.42 },
    { key: "pump", name: "cold-core/g-ganen-pump", opacity: 0.32, color: 0x64748b, preserveColor: false },
    { key: "pumpCap", name: "cold-core/pump-snap-cap", opacity: 0.26, color: 0x475569, preserveColor: false },
  ], signal);

  for (const p of Object.values(parts)) root.add(p.group);

  // Condensate droplets tracking strictly from DIGITEN meter -> east gutter wing -> front-east basin -> front scupper (X52.75, Y182.6, Z247.2)
  const dripCurve = new THREE.CatmullRomCurve3([
    new THREE.Vector3(78, 412, 272),
    new THREE.Vector3(93.5, 412, 251.2),
    new THREE.Vector3(93.5, 325, 250.2),
    new THREE.Vector3(92.5, 224, 248.8),
    new THREE.Vector3(78, 206, 247.8),
    new THREE.Vector3(52.75, 182.6, 247.2),
    new THREE.Vector3(52.75, 178, 205),
  ]);
  const dropGeo = new THREE.SphereGeometry(2.4, 10, 10);
  const dropMat = new THREE.MeshStandardMaterial({ color: 0x22d3ee, emissive: 0x06b6d4, emissiveIntensity: 0.8 });
  const droplets = Array.from({ length: 12 }, () => {
    const m = new THREE.Mesh(dropGeo, dropMat);
    root.add(m);
    return m;
  });

  function buildWeights(entries, fn) {
    return entries.map((e) => {
      const n = e.pos.length / 3;
      const w = new Float32Array(n);
      for (let i = 0; i < n; i++) w[i] = fn(e.pos[i * 3], e.pos[i * 3 + 1], e.pos[i * 3 + 2]);
      return { e, w };
    });
  }

  const shellW = buildWeights(parts.shell.entries, (x, y, z) => {
    const dCu1 = Math.hypot(x - 77.5, y - 183, z - 48);
    const dCu2 = Math.hypot(x + 77.5, y - 183, z - 48);
    return clamp(Math.exp(-Math.min(dCu1, dCu2) / 34) + clamp((Math.abs(x) - 70) / 30, 0, 1) * 0.25, 0, 1);
  });

  const lidW = buildWeights(parts.lid.entries, (x, y, z) => {
    if (x < 19.5 && y < 285 && z > 251) return -1; // inside dry PCB cofferdam
    const dRiser = Math.hypot(x - 76, y - 372);
    const dGutter = x > 86 && y > 218 ? 0.55 : 0;
    return clamp(Math.exp(-dRiser / 44) * 0.95 + dGutter, 0, 1);
  });

  const tmpColor = new THREE.Color();
  let lastPaintedIdx = -1;
  let lastSolRef = null;

  function fillSolidColor(part, marginC) {
    dewMarginColor(marginC, tmpColor);
    for (const e of part.entries) {
      const col = e.colors;
      for (let i = 0; i < col.length; i += 3) {
        col[i] = tmpColor.r; col[i + 1] = tmpColor.g; col[i + 2] = tmpColor.b;
      }
      e.geo.attributes.color.needsUpdate = true;
    }
  }

  return {
    scenarios: SCENARIOS,
    cameras: CAMERAS,
    params: PARAMS,
    solve: solveCondensation,
    update(sol, progress) {
      const idx = clamp(Math.floor(progress * (sol.frames.length - 1)), 0, sol.frames.length - 1);
      const f = sol.frames[idx];

      // Show real soda-continuous-insulation mesh when Foam Sleeve toggle is enabled!
      parts.insul.group.visible = sol.insulated;

      if (idx !== lastPaintedIdx || sol !== lastSolRef) {
        lastPaintedIdx = idx;
        lastSolRef = sol;

        for (const { e, w } of shellW) {
          const col = e.colors;
          for (let i = 0; i < w.length; i++) {
            dewMarginColor(lerp(f.tFoilWall, f.tCopperHalo, w[i]) - sol.tDew, tmpColor);
            col[i * 3] = tmpColor.r; col[i * 3 + 1] = tmpColor.g; col[i * 3 + 2] = tmpColor.b;
          }
          e.geo.attributes.color.needsUpdate = true;
        }
        for (const { e, w } of lidW) {
          const col = e.colors;
          for (let i = 0; i < w.length; i++) {
            const surfT = w[i] < 0 ? f.tPcbDeck : lerp(f.tFoilWall, f.tRiser + 3.0, w[i]);
            dewMarginColor(surfT - sol.tDew, tmpColor);
            col[i * 3] = tmpColor.r; col[i * 3 + 1] = tmpColor.g; col[i * 3 + 2] = tmpColor.b;
          }
          e.geo.attributes.color.needsUpdate = true;
        }
        fillSolidColor(parts.meter, f.marginMeter);
        fillSolidColor(parts.sodaRise, f.marginRiser);
        fillSolidColor(parts.sodaOut, f.marginMeter);
        fillSolidColor(parts.bulkCarb, f.marginMeter + 1.5);
      }

      const sweating = f.marginMeter < 0;
      droplets.forEach((m, i) => {
        m.visible = sweating;
        if (!sweating) return;
        const u = (progress * 4.5 + i / droplets.length) % 1;
        dripCurve.getPointAt(u, m.position);
        m.scale.setScalar(clamp(0.6 + (-f.marginMeter) * 0.08, 0.65, 1.35));
      });

      const foilSweat = f.marginFoil < 0;
      const phase = foilSweat
        ? { label: "FOIL SHELL BELOW DEW POINT", tone: "alert" }
        : sweating
          ? { label: "METER SWEATING → GUTTER", tone: "warn" }
          : { label: "ALL SURFACES DRY", tone: "ok" };

      const note = sol.insulated
        ? `<strong>Foam sleeve cuts condensate sharply:</strong> Adding the closed-cell foam wrap raises the soda-line outer surface to <strong>${f.tRiser.toFixed(1)} °C</strong> and drops peak drip rate to <strong>${sol.peakDripMlHr.toFixed(1)} mL/hr</strong> (PCBA stays dry at ${f.tPcbDeck.toFixed(1)} °C inside the cofferdam).`
        : foilSweat
          ? `<strong>Extreme humidity (${sol.rhPct}% RH, dew pt ${sol.tDew.toFixed(1)} °C):</strong> Both the uninsulated DIGITEN meter (${f.tMeter.toFixed(1)} °C) and outer foil shell (${f.tFoilWall.toFixed(1)} °C) cross dew point. Peak drip hits <strong>${sol.peakDripMlHr.toFixed(1)} mL/hr</strong>; toggle <strong>Foam Sleeve</strong> to inspect mitigation.`
          : sweating
            ? `<strong>Watershed deck captures meter sweat:</strong> Foil-wrapped cold core stays dry at <strong>${f.tFoilWall.toFixed(1)} °C</strong> (+${f.marginFoil.toFixed(1)} °C), while the bare DIGITEN meter & riser drop to <strong>${f.tMeter.toFixed(1)} °C</strong> after pouring — dripping into the east gutter wing and out the front scupper clear of the real PCBA. Toggle <strong>Foam Sleeve</strong> to compare.`
            : `<strong>Completely dry cabinet:</strong> Dew point is <strong>${sol.tDew.toFixed(1)} °C</strong>; even after a 4-glass cold soak, the DIGITEN meter (${sol.minMeterC.toFixed(1)} °C) and foil shell (${sol.minFoilC.toFixed(1)} °C) remain dry.`;

      return {
        phase,
        timeLabel: `${Math.round(f.tMin)} min`,
        note,
        kpis: [
          { label: "Cabinet dew pt", value: `${sol.tDew.toFixed(1)} °C`, sub: `${sol.ambC.toFixed(1)} °C · ${sol.rhPct}% RH` },
          { label: "DIGITEN margin", value: `${f.marginMeter >= 0 ? "+" : ""}${f.marginMeter.toFixed(1)} °C`, sub: `Surface ${f.tMeter.toFixed(1)} °C`, tone: f.marginMeter < 0 ? "alert" : f.marginMeter < 2 ? "warn" : "ok" },
          { label: "Foil shell margin", value: `${f.marginFoil >= 0 ? "+" : ""}${f.marginFoil.toFixed(1)} °C`, sub: `Surface ${f.tFoilWall.toFixed(1)} °C`, tone: f.marginFoil < 0 ? "alert" : f.marginFoil < 2 ? "warn" : "ok" },
          { label: "Condensate rate", value: `${f.dripMlHr.toFixed(1)} mL/h`, sub: `2-hr cum. ${f.totalCondMl.toFixed(1)} mL · PCBA dry`, tone: f.dripMlHr > 2.5 ? "warn" : "ok" },
        ],
      };
    },
  };
}
