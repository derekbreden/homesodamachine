// Above-core cold-core lid watershed & flood routing fluid simulation on real published CAD.
// Rasterizes cold-core/foam-cap-lid-top directly from enclosure-assembly.step on load so any
// chamfer, trough, miter, or dam edit updates the 2D shallow-water heightfield automatically.
import * as THREE from "three";
import { clamp, loadAssemblyParts } from "./common.js";
import { createStreamDrops, createWaterSurface, rasterizeTopSurface, solveShallowWater } from "./fluid-grid.js";

const ASSEMBLY = "manifold-layout/enclosure-assembly.step";

const LEAK_SOURCES = {
  va_west:    { label: "V-A manifold (west)",   x: -80.0, y: 342.0, zDrop: 298.0, radiusMm: 4.0 },
  vk_asse:    { label: "V-K / ASSE 1022 (east)", x: 76.0,  y: 335.0, zDrop: 298.0, radiusMm: 4.5 },
  pump_head:  { label: "G Ganen pump head",      x: -15.0, y: 326.0, zDrop: 282.0, radiusMm: 4.0 },
  meter_rear: { label: "DIGITEN / rear bulkheads", x: 78.0, y: 424.0, zDrop: 286.0, radiusMm: 4.5 },
  vb_front:   { label: "V-B valve (front-east)", x: 74.0,  y: 248.0, zDrop: 278.0, radiusMm: 4.0 },
};

const SCENARIOS = [
  {
    id: "slow_weep",
    label: "East Weep",
    defaults: { source: "vb_front", rateMlMin: 22, rollDeg: 0, pitchDeg: 0, pinningMm: 0.10, syrup: false, showHardware: true },
  },
  {
    id: "va_west_weep",
    label: "V-A West Weep",
    defaults: { source: "va_west", rateMlMin: 24, rollDeg: 0, pitchDeg: 0, pinningMm: 0.10, syrup: false, showHardware: true },
  },
  {
    id: "fitting_burst",
    label: "Fitting Burst",
    defaults: { source: "vk_asse", rateMlMin: 400, rollDeg: 0, pitchDeg: 0, pinningMm: 0.10, syrup: false, showHardware: true },
  },
  {
    id: "tilted_west",
    label: "Tilted 1° West",
    defaults: { source: "pump_head", rateMlMin: 35, rollDeg: -1.0, pitchDeg: 0, pinningMm: 0.10, syrup: false, showHardware: true },
  },
];

const CAMERAS = [
  { id: "deck",      label: "Watershed Deck",     pos: [175, 45, 425],  target: [6, 310, 252] },
  { id: "scupper",   label: "Front Scupper",      pos: [118, 92, 316],  target: [56, 206, 250] },
  { id: "berm",      label: "PCB Berm",           pos: [-98, 178, 342], target: [-18, 286, 252] },
  { id: "west_eave", label: "West Eave & Dams",   pos: [-185, 252, 336], target: [-84, 342, 251] },
];

const PARAMS = [
  {
    id: "source",
    type: "select",
    label: "Leak origin",
    default: "va_west",
    options: Object.entries(LEAK_SOURCES).map(([value, s]) => ({ value, label: s.label })),
  },
  { id: "rateMlMin", label: "Leak flow rate", min: 5, max: 600, step: 5, default: 24, format: (v) => `${v} mL/min` },
  {
    id: "rollDeg",
    label: "Cabinet roll (E/W tilt)",
    min: -2.0, max: 2.0, step: 0.1, default: 0,
    format: (v) => (Math.abs(v) < 0.05 ? "0.0° Level" : v < 0 ? `${Math.abs(v).toFixed(1)}° West low` : `${v.toFixed(1)}° East low`),
  },
  {
    id: "pitchDeg",
    label: "Cabinet pitch (F/R tilt)",
    min: -2.0, max: 2.0, step: 0.1, default: 0,
    format: (v) => (Math.abs(v) < 0.05 ? "0.0° Level" : v < 0 ? `${Math.abs(v).toFixed(1)}° Front low` : `${v.toFixed(1)}° Rear low`),
  },
  { id: "pinningMm", label: "Capillary pinning", min: 0.04, max: 0.32, step: 0.02, default: 0.12, format: (v) => `${v.toFixed(2)} mm` },
  { id: "syrup", type: "toggle", quick: true, label: "1:20 Syrup", default: false },
  { id: "showHardware", type: "toggle", quick: true, label: "Show Hardware", default: true },
];

export async function createSim(root, { signal }) {
  // Load REAL published CAD parts straight from enclosure-assembly.step in exact appliance world coords!
  const parts = await loadAssemblyParts(ASSEMBLY, [
    // Primary solid terrain: Video's live chamfered foam-cap-lid-top!
    { key: "lid", name: "cold-core/foam-cap-lid-top", color: 0x3b4963, preserveColor: false, roughness: 0.56, metalness: 0.12 },
    // Translucent cold-core shell collar below the lid so the scupper fall off Y=182.6 reads cleanly
    { key: "shell", name: "cold-core/foam-shell", color: 0x64748b, preserveColor: false, opacity: 0.22, roughness: 0.45 },
    // Above-core electronics & dry zone protected by the 1.6 mm PCB cofferdam berm
    { key: "pcba", name: "cold-core/pcba", color: 0x22c55e, preserveColor: false, opacity: 0.52, roughness: 0.40 },
    { key: "wagoSensors", name: "cold-core/wago-sensors", opacity: 0.48 },
    { key: "wagoV12", name: "cold-core/wago-v12", opacity: 0.48 },
    { key: "wagoGnd", name: "cold-core/wago-gnd", opacity: 0.48 },
    { key: "wagoReeds", name: "cold-core/wago-reeds-b", opacity: 0.48 },
    // Above-core wet hardware (sources of condensation or fitting leaks)
    { key: "pump", name: "cold-core/g-ganen-pump", opacity: 0.26, color: 0x94a3b8, preserveColor: false },
    { key: "pumpCap", name: "cold-core/pump-snap-cap", opacity: 0.22, color: 0x64748b, preserveColor: false },
    { key: "va", name: "valve-v-a", opacity: 0.34 },
    { key: "vb", name: "cold-core/valve-v-b", opacity: 0.34 },
    { key: "vk", name: "vk-solenoid", opacity: 0.34 },
    { key: "asse", name: "asse1022-assembly", opacity: 0.38, metalness: 0.65 },
    { key: "split", name: "water-split", opacity: 0.38 },
    { key: "reg", name: "flow-regulator", opacity: 0.28 },
    { key: "meter", name: "digiten-flow", opacity: 0.38 },
  ], signal);

  root.add(parts.lid.group, parts.shell.group);

  const hardwareGroup = new THREE.Group();
  for (const k of ["pcba", "wagoSensors", "wagoV12", "wagoGnd", "wagoReeds", "pump", "pumpCap", "va", "vb", "vk", "asse", "split", "reg", "meter"]) {
    hardwareGroup.add(parts[k].group);
  }
  root.add(hardwareGroup);

  // Rasterize the REAL published foam-cap-lid-top.step.mesh top surface into a ~1.25 mm heightfield!
  // zMax: 305 captures all raised mounts/WAGO/V-B/clip walls as true solid obstacles (not fake holes),
  // while zMin: 246.5 keeps blind pockets closed so only true through-conduit bores remain open.
  const grid = rasterizeTopSurface(parts.lid.entries, {
    x0: -98.2, x1: 98.2,
    y0: 182.2, y1: 465.4,
    nx: 158, ny: 226,
    zMin: 246.5,
    zMax: 305.0,
    minNz: 0.20,
    troughBelowZ: 253.25,
  });

  // Precompute region masks directly on the rasterized CAD grid
  const { nx, ny, n, zBed, solid } = grid;
  const pcbZoneMask = new Uint8Array(n);
  const transverseCells = [];
  const basinCells = [];
  const westTroughCells = [];

  for (let gy = 0; gy < ny; gy++) {
    const y = grid.yAt(gy);
    for (let gx = 0; gx < nx; gx++) {
      const k = gy * nx + gx;
      if (!solid[k]) continue;
      const x = grid.xAt(gx);
      // Protected PCB dry zone strictly fore/west of the chamfered PCB cofferdam berm (Y<=282.6, X<=18.4)
      if (x >= -88.5 && x <= 18.4 && y >= 184.0 && y <= 282.6) {
        pcbZoneMask[k] = 1;
      }
      // Transverse interceptor trough right behind the PCB berm
      if (x >= -91.5 && x <= 91.5 && y >= 286.0 && y <= 294.4) {
        transverseCells.push(k);
      }
      // Front-east collector basin feeding front_cross & front_scupper
      if (x >= 74.0 && x <= 88.0 && y >= 201.4 && y <= 229.0) {
        basinCells.push(k);
      }
      // West wing trough beside Z250.0 outer crest
      if (x >= -96.5 && x <= -88.5 && y >= 289.0 && y <= 452.0) {
        westTroughCells.push(k);
      }
    }
  }

  // Smooth 3D water surface mesh floating right on the real CAD mesh surface
  const waterSurf = createWaterSurface(grid, { zLift: 0.14, tuckMm: 0.72, opacity: 0.86 });
  root.add(waterSurf.mesh);

  // Animated falling leak-source stream + front scupper exit waterfall + side-lane overflow indicator drops
  const leakDrops = createStreamDrops(16, 1.25, 0x38bdf8);
  const scupperDrops = createStreamDrops(26, 1.35, 0x0ea5e9);
  const westSpillDrops = createStreamDrops(18, 1.25, 0xf43f5e);
  const eastSpillDrops = createStreamDrops(18, 1.25, 0xf43f5e);
  root.add(leakDrops.group, scupperDrops.group, westSpillDrops.group, eastSpillDrops.group);

  // Subtle glowing marker ring around the front scupper discharge mouth (X=49.75, Y=182.6, Z=248.4)
  const scupperTag = new THREE.Mesh(
    new THREE.RingGeometry(3.2, 4.4, 24),
    new THREE.MeshBasicMaterial({ color: 0x34d399, side: THREE.DoubleSide, transparent: true, opacity: 0.7 }),
  );
  scupperTag.rotation.x = Math.PI / 2;
  scupperTag.position.set(49.75, 182.0, 250.6);
  root.add(scupperTag);

  function classifyOutflow(_gx, _gy, x, y) {
    if (y <= 183.6 && x >= 44.5 && x <= 55.5) return "scupper";
    if (x <= -96.0) return "west_lane";
    if (x >= 96.0) return "east_lane";
    if (y >= 463.4) return "rear_edge";
    if (y <= 183.6) return "front_edge";
    return "conduit";
  }

  function solve(scenarioId, params) {
    const srcKey = LEAK_SOURCES[params.source] ? params.source : "va_west";
    const src = LEAK_SOURCES[srcKey];
    const rateMlMin = clamp(Number(params.rateMlMin ?? 24), 5, 600);
    const rollDeg = clamp(Number(params.rollDeg ?? 0), -2.5, 2.5);
    const pitchDeg = clamp(Number(params.pitchDeg ?? 0), -2.5, 2.5);
    const pinningMm = clamp(Number(params.pinningMm ?? 0.12), 0.02, 0.40);
    const syrup = !!params.syrup;
    const showHardware = params.showHardware !== false;
    const nuMm2s = syrup ? 16.0 : 1.0;

    // True inertial shallow-water speeds: bursts reach choke/overflow in ~12 s, weeps traverse in ~24 s
    const durationSec = rateMlMin >= 200 ? 12 : rateMlMin >= 80 ? 18 : 28;
    const nFrames = 60;

    let firstScupperSec = null;
    let firstOverflowSec = null;
    let firstPcbSec = null;

    const sw = solveShallowWater(grid, {
      durationSec,
      nFrames,
      sources: [{ x: src.x, y: src.y, radiusMm: src.radiusMm, rateMlMin }],
      rollDeg,
      pitchDeg,
      nuMm2s,
      pinningMm,
      manningN: 0.013,
      maxEncodeMm: 7.5,
      classifyOutflow,
      measureFrame(tSec, h, _vx, _vy, outMl, outRateMlMin, injectedMl) {
        let onDeckMm3 = 0;
        let pcbMm3 = 0;
        let maxDepthMm = 0;
        let maxTransZ = 248.8;
        let maxBasinDepth = 0;
        let maxWestDepth = 0;

        for (let k = 0; k < n; k++) {
          const hk = h[k];
          if (hk <= 0.01) continue;
          onDeckMm3 += hk * grid.cellArea;
          if (hk > maxDepthMm) maxDepthMm = hk;
          if (pcbZoneMask[k] && hk > 0.12) pcbMm3 += hk * grid.cellArea;
        }
        for (let i = 0; i < transverseCells.length; i++) {
          const k = transverseCells[i];
          if (h[k] > 0.05) {
            const zs = zBed[k] + h[k];
            if (zs > maxTransZ) maxTransZ = zs;
          }
        }
        for (let i = 0; i < basinCells.length; i++) {
          const hk = h[basinCells[i]];
          if (hk > maxBasinDepth) maxBasinDepth = hk;
        }
        for (let i = 0; i < westTroughCells.length; i++) {
          const hk = h[westTroughCells[i]];
          if (hk > maxWestDepth) maxWestDepth = hk;
        }

        const scupperMl = outMl.scupper || 0;
        const westMl = outMl.west_lane || 0;
        const eastMl = outMl.east_lane || 0;
        const conduitMl = (outMl.conduit || 0) + (outMl.rear_edge || 0) + (outMl.front_edge || 0);
        const sideBypassMl = westMl + eastMl + conduitMl;
        const scupperRate = outRateMlMin.scupper || 0;
        const westRate = outRateMlMin.west_lane || 0;
        const eastRate = outRateMlMin.east_lane || 0;
        const bypassRate = westRate + eastRate + (outRateMlMin.conduit || 0) + (outRateMlMin.rear_edge || 0) + (outRateMlMin.front_edge || 0);
        const pcbMl = pcbMm3 * 1e-3;
        const bermMarginMm = Math.max(0, 255.0 - maxTransZ);

        if (firstScupperSec === null && scupperMl > 0.05) firstScupperSec = tSec;
        if (firstOverflowSec === null && sideBypassMl > 0.15) firstOverflowSec = tSec;
        if (firstPcbSec === null && pcbMl > 0.08) firstPcbSec = tSec;

        return {
          onDeckMl: onDeckMm3 * 1e-3,
          pcbMl,
          maxDepthMm,
          maxBasinDepth,
          maxWestDepth,
          bermMarginMm,
          scupperMl,
          westMl,
          eastMl,
          conduitMl,
          sideBypassMl,
          scupperRate,
          westRate,
          eastRate,
          bypassRate,
          injectedMl,
        };
      },
    });

    const last = sw.frames[sw.frames.length - 1];
    const peakScupperRate = Math.max(...sw.frames.map((f) => f.scupperRate), 1);
    const peakBypassRate = Math.max(...sw.frames.map((f) => f.bypassRate), 0);
    const yMax = Math.max(25, Math.ceil((Math.max(rateMlMin, peakScupperRate, peakBypassRate) * 1.15) / 10) * 10);

    const markers = [{ label: "Leak start", progress: 0.03 }];
    if (firstScupperSec !== null) {
      markers.push({ label: "Scupper exit", progress: clamp(firstScupperSec / durationSec, 0.12, 0.65) });
    }
    if (firstOverflowSec !== null) {
      markers.push({ label: "Eave spill", progress: clamp(firstOverflowSec / durationSec, 0.22, 0.85) });
    } else {
      markers.push({ label: "Steady drain", progress: 0.86 });
    }

    return {
      scenarioId,
      src,
      srcKey,
      rateMlMin,
      rollDeg,
      pitchDeg,
      pinningMm,
      syrup,
      showHardware,
      durationSec,
      cycleSec: 9.5,
      defaultProgress: 0.72,
      frames: sw.frames,
      maxEncodeMm: sw.maxEncodeMm,
      firstScupperSec,
      firstOverflowSec,
      firstPcbSec,
      peakScupperRate,
      endScupperMl: last.scupperMl,
      endBypassMl: last.sideBypassMl,
      endWestMl: last.westMl,
      endEastMl: last.eastMl,
      endPcbMl: last.pcbMl,
      minBermMarginMm: Math.min(...sw.frames.map((f) => f.bermMarginMm)),
      markers,
      chart: {
        title: "Drainage & bypass flow rate (mL/min)",
        xMin: 0, xMax: durationSec,
        yMin: 0, yMax,
        xStartLabel: "0 s", xEndLabel: `${durationSec} s`,
        guides: [{ y: rateMlMin, label: `In ${rateMlMin}`, color: "#94a3b8" }],
        series: [
          { label: "Front scupper", color: "#38bdf8", points: sw.frames.map((f) => [f.tSec, f.scupperRate]) },
          { label: "Eave / side bypass", color: "#f43f5e", points: sw.frames.map((f) => [f.tSec, f.bypassRate]) },
          { label: "On-deck hold (mL×2)", color: "#fbbf24", dash: "3 2", width: 1.3, points: sw.frames.map((f) => [f.tSec, f.onDeckMl * 2]) },
        ],
      },
      legend: [
        { color: "#38bdf8", label: syrup ? "1:20 syrup sheet" : "Shallow sheet" },
        { color: "#0ea5e9", label: "Channel stream" },
        { color: "#fbbf24", label: "Deep / choked (>3 mm)" },
        { color: "#f43f5e", label: "PCB breach / side spill" },
      ],
      facts: [
        { source: "repo", label: "Surface source", value: "foam-cap-lid-top.step.mesh (~1.5 mm grid)" },
        { source: "repo", label: "Scupper mouth", value: "X 47.25–52.25 · Y 182.6 · Z 248.4 mm" },
        { source: "repo", label: "PCB berm / side crests", value: "Berm Z255.0 · W Z250.0 · E Z252.0 mm" },
        { source: "repo", label: "Transverse / W slopes", value: "0.11% (0.06°) · 0.15% (0.09°)" },
        { source: "model", label: "Fluid & pinning", value: `${syrup ? "1:20 syrup (16 cSt)" : "Water (1 cSt)"} · ${pinningMm.toFixed(2)} mm pin` },
      ],
    };
  }

  return {
    scenarios: SCENARIOS,
    cameras: CAMERAS,
    params: PARAMS,
    solve,
    update(sol, progress) {
      const idx = clamp(Math.floor(progress * (sol.frames.length - 1)), 0, sol.frames.length - 1);
      const f = sol.frames[idx];

      hardwareGroup.visible = sol.showHardware;

      // Update live 3D water surface right on the real published foam-cap-lid-top mesh!
      waterSurf.update(f.hQuant, sol.maxEncodeMm, {
        syrup: sol.syrup,
        dangerMask: pcbZoneMask,
        deepWarnMm: 3.0,
      });

      const dropHex = sol.syrup ? 0xf59e0b : 0x38bdf8;
      leakDrops.mat.color.setHex(dropHex);
      leakDrops.mat.emissive.setHex(dropHex);
      scupperDrops.mat.color.setHex(sol.syrup ? 0xd97706 : 0x0ea5e9);
      scupperDrops.mat.emissive.setHex(sol.syrup ? 0xd97706 : 0x0ea5e9);

      // Animate falling leak drops from source hardware down onto the deck
      const zLand = Math.max(249, grid.sampleZ(sol.src.x, sol.src.y));
      const dropH = Math.max(12, sol.src.zDrop - zLand);
      const leakScale = clamp(Math.pow(sol.rateMlMin / 60, 0.25), 0.7, 1.55);
      for (const m of leakDrops.drops) {
        const u = (progress * 10 + m.userData.phase) % 1;
        m.visible = progress > 0.005;
        m.position.set(
          sol.src.x + m.userData.jitter * 2.2,
          sol.src.y + m.userData.jitter * 1.6,
          sol.src.zDrop - u * u * dropH,
        );
        m.scale.setScalar(leakScale * (0.75 + 0.35 * u));
      }

      // Animate front scupper waterfall down the front face of cold-core/foam-shell (Y=182.6, Z=248.4 -> 185)
      const scupOn = f.scupperRate > 0.4;
      const scupThrow = clamp((f.scupperRate / 180) * 18, 0.6, 22);
      const scupScale = clamp(Math.pow(Math.max(1, f.scupperRate) / 50, 0.28), 0.65, 1.65);
      for (const m of scupperDrops.drops) {
        m.visible = scupOn;
        if (!scupOn) continue;
        const u = (progress * 12 + m.userData.phase) % 1;
        m.position.set(
          49.75 + m.userData.jitter * 2.6,
          182.4 - u * scupThrow,
          248.6 - u * u * 72,
        );
        m.scale.setScalar(scupScale);
      }

      // Animate red warning drops spilling off west or east eave if side bypass occurs!
      const westOn = f.westRate > 0.5;
      for (const m of westSpillDrops.drops) {
        m.visible = westOn;
        if (!westOn) continue;
        const u = (progress * 11 + m.userData.phase) % 1;
        m.position.set(-98.0 - u * 4.0, 294 + (m.userData.phase - 0.5) * 95, 250.0 - u * u * 58);
      }
      const eastOn = f.eastRate > 0.5;
      for (const m of eastSpillDrops.drops) {
        m.visible = eastOn;
        if (!eastOn) continue;
        const u = (progress * 11 + m.userData.phase) % 1;
        m.position.set(98.0 + u * 4.0, 245 + (m.userData.phase - 0.5) * 125, 252.0 - u * u * 58);
      }

      const pcbBreach = f.pcbMl > 0.08;
      const sideSpill = f.sideBypassMl > 0.15;
      const choked = f.maxBasinDepth > 4.2 || f.scupperRate > 95;
      const capturePct = (f.scupperMl + f.sideBypassMl) > 0.05
        ? (f.scupperMl / (f.scupperMl + f.sideBypassMl)) * 100
        : (f.onDeckMl > 0.05 ? 100 : 100);

      let phase = { label: "ROUTING TO SCUPPER", tone: "ok" };
      if (pcbBreach) phase = { label: "PCB COFFERDAM BREACH", tone: "danger" };
      else if (sideSpill) {
        if (f.westMl <= 0.05 && f.eastMl <= 0.05) phase = { label: "CONDUIT / EDGE BYPASS", tone: "danger" };
        else phase = { label: f.westMl >= f.eastMl ? "WEST EAVE OVERFLOW" : "EAST EAVE OVERFLOW", tone: "danger" };
      }
      else if (choked) phase = { label: "SCUPPER NEAR CHOKE", tone: "warn" };
      else if (f.scupperRate > 0.5) phase = { label: "CLEAN SCUPPER DRAIN", tone: "ok" };

      let note;
      if (pcbBreach) {
        note = `<strong>PCB dry zone breached (${f.pcbMl.toFixed(1)} mL):</strong> Flow overtopped the Z 255.0 mm cofferdam berm. Reduce leak rate or pitch level.`;
      } else if (sideSpill) {
        const eaveSpill = sol.endWestMl > 0.05 || sol.endEastMl > 0.05;
        const sideLabel = !eaveSpill
          ? `a conduit / deck bore (${f.conduitMl.toFixed(1)} mL)`
          : sol.endWestMl >= sol.endEastMl
            ? `west Z 250.0 eave (${sol.endWestMl.toFixed(1)} mL)`
            : `east Z 252.0 eave (${sol.endEastMl.toFixed(1)} mL)`;
        const cause = sol.rollDeg < -0.2
          ? `At ${Math.abs(sol.rollDeg).toFixed(1)}° west tilt, gravity reverses the 0.11% transverse trough toward the 0.70–0.95 mm west eave crest.`
          : eaveSpill && sol.endWestMl >= sol.endEastMl && sol.rateMlMin < 100
            ? `The west eave crest (Z 250.0) sits only 0.70–0.95 mm above the 0.15%-sloped west trough floor, so flows above ~3–5 mL/min under V-A spill into the west side lane before crossing the transverse trough.`
            : !eaveSpill
              ? `Water pooled around a Z 253.4 conduit penetration before reaching the front scupper.`
              : `Under a high-rate burst, front_cross & front_scupper choke and the lower Z 250/252 eaves act as side spillways below the Z 255.0 PCB berm.`;
        note = `<strong>Side-lane / bore bypass before PCB breach:</strong> Flow exited via ${sideLabel} while keeping the PCB cofferdam <strong>dry</strong> (min berm margin ${sol.minBermMarginMm.toFixed(1)} mm). ${cause}`;
      } else {
        note = `<strong>100% routed to front scupper:</strong> ${f.scupperMl.toFixed(1)} mL exited cleanly at X 47.25–52.25 onto the cold-core foil face `
          + (sol.firstScupperSec !== null ? `(first arrival ${sol.firstScupperSec.toFixed(1)} s)` : "(filling troughs)")
          + `. PCB cofferdam stays dry with <strong>${f.bermMarginMm.toFixed(1)} mm</strong> freeboard below the Z 255.0 berm crest.`;
      }

      return {
        phase,
        timeLabel: `${f.tSec.toFixed(1)} s`,
        chartX: f.tSec,
        note,
        kpis: [
          {
            label: "Front Scupper Out",
            value: `${f.scupperRate.toFixed(0)} mL/m`,
            sub: `${f.scupperMl.toFixed(1)} mL (${capturePct.toFixed(0)}% capture)`,
            tone: sideSpill ? "warn" : "ok",
          },
          {
            label: "Eave / Side Bypass",
            value: `${f.sideBypassMl.toFixed(1)} mL`,
            sub: `W ${f.westMl.toFixed(1)} · E ${f.eastMl.toFixed(1)} · Bore ${f.conduitMl.toFixed(1)}`,
            tone: sideSpill ? "danger" : "ok",
          },
          {
            label: "PCB Berm Margin",
            value: pcbBreach ? "BREACH" : `${f.bermMarginMm.toFixed(1)} mm`,
            sub: pcbBreach ? `${f.pcbMl.toFixed(1)} mL in PCB zone` : "Dry · crest Z 255.0 mm",
            tone: pcbBreach ? "danger" : f.bermMarginMm < 1.2 ? "warn" : "ok",
          },
          {
            label: "Collector / Deck",
            value: `${f.maxBasinDepth.toFixed(1)} mm`,
            sub: `${f.onDeckMl.toFixed(1)} mL on lid · peak ${f.maxDepthMm.toFixed(1)} mm`,
            tone: choked ? "warn" : "",
          },
        ],
      };
    },
  };
}
