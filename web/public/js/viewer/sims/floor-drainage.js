// Scupper fall, monolithic PET-GF15 floor basin (HSM-0078), and capacitive leak-stick (HSM-0589)
// fluid simulation on real published CAD meshes.
// Rasterizes enclosure-front-bottom's floor directly from enclosure-assembly.step on load so any
// basin slope, sump, or C-rail change updates the shallow-water and alarm-trip model automatically.
import * as THREE from "three";
import { clamp, lerp, loadAssemblyParts } from "./common.js";
import { createStreamDrops, createWaterSurface, rasterizeTopSurface, solveShallowWater } from "./fluid-grid.js";

const ASSEMBLY = "manifold-layout/enclosure-assembly.step";

// Exact leak-stick & sump constants from hardware/printed-parts/enclosure/enclosure/quadrants/basin.rs
// and hardware/pcb/leak-stick/README.md
const SUMP_FLOOR_Z = -3.18;
const SUMP_RIM_Z = -2.38;
const BAY_CROWN_Z = 2.00; // west ramp crown; east ramp & aft skirt meet core_floor.top at Z = +2.05
const CSENSE_Z0 = -1.68;
const CSENSE_Z1 = 8.12;
const CREF_Z0 = 13.32;
const CREF_Z1 = 23.12;
const STICK_FRONT_X = 38.45;
const STICK_BACK_X = 39.25;
const STICK_ORIGIN_Y = 88.40;
const DRY_RATIO = 2 / 3; // R2 / R1 = 200k / 300k = 0.667
const TRIP_RATIO = 0.55; // firmware LEAK DETECTED threshold

const INLET_MODES = {
  lid_scupper:  { label: "Lid front scupper (246 mm fall)", x: 49.75, y: 181.2, zDrop: 248.4 },
  under_comp:   { label: "Under compressor (1.60% cone)",   x: -24.0, y: 86.0,  zDrop: 12.0 },
  suction_line: { label: "Suction line (west 8.55% ramp)",  x: -82.0, y: 132.0, zDrop: 42.0 },
  condenser:    { label: "Condenser / east 7.91% ramp",     x: 68.0,  y: 94.0,  zDrop: 22.0 },
};

const SCENARIOS = [
  {
    id: "scupper_drip",
    label: "Scupper Weep",
    defaults: { source: "lid_scupper", rateMlMin: 24, rollDeg: 0, pitchDeg: 0, pinningMm: 0.14, showHardware: true },
  },
  {
    id: "scupper_surge",
    label: "Scupper Stream",
    defaults: { source: "lid_scupper", rateMlMin: 150, rollDeg: 0, pitchDeg: 0, pinningMm: 0.12, showHardware: true },
  },
  {
    id: "under_comp_tilt",
    label: "Under-Comp · Tilt",
    defaults: { source: "under_comp", rateMlMin: 30, rollDeg: -1.2, pitchDeg: -0.8, pinningMm: 0.14, showHardware: true },
  },
  {
    id: "suction_drip",
    label: "Suction Drip",
    defaults: { source: "suction_line", rateMlMin: 22, rollDeg: 0, pitchDeg: 0, pinningMm: 0.16, showHardware: true },
  },
];

const CAMERAS = [
  { id: "basin",     label: "PET-GF Floor Basin",  pos: [155, -88, 138], target: [8, 96, 8] },
  { id: "sump",      label: "Sump & Leak-Stick",   pos: [84, 16, 40],    target: [36, 88, 8] },
  { id: "aft_skirt", label: "21.8% Aft Skirt",     pos: [122, 118, 48],  target: [48, 178, 8] },
  { id: "full_drop", label: "246 mm Scupper Fall", pos: [275, -95, 195], target: [26, 138, 118] },
];

const PARAMS = [
  {
    id: "source",
    type: "select",
    label: "Leak entry point",
    default: "lid_scupper",
    options: Object.entries(INLET_MODES).map(([value, s]) => ({ value, label: s.label })),
  },
  { id: "rateMlMin", label: "Leak flow rate", min: 5, max: 240, step: 5, default: 24, format: (v) => `${v} mL/min` },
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
  { id: "pinningMm", label: "PET-GF layer pinning", min: 0.04, max: 0.32, step: 0.02, default: 0.14, format: (v) => `${v.toFixed(2)} mm` },
  { id: "showHardware", type: "toggle", quick: true, label: "Show Hardware", default: true },
];

// Build an opaque terrain mesh of the rasterized monolithic basin floor so the tall outer
// enclosure walls stay translucent for visibility while the sculpted floor reads crisply.
function createBasinTerrainMesh(grid) {
  const { nx, ny, zBed, solid } = grid;
  const positions = new Float32Array(nx * ny * 3);
  for (let gy = 0; gy < ny; gy++) {
    const y = grid.yAt(gy);
    for (let gx = 0; gx < nx; gx++) {
      const k = gy * nx + gx;
      positions[k * 3] = grid.xAt(gx);
      positions[k * 3 + 1] = y;
      positions[k * 3 + 2] = solid[k] ? zBed[k] - 0.04 : SUMP_FLOOR_Z - 0.2;
    }
  }
  const indices = [];
  for (let gy = 0; gy < ny - 1; gy++) {
    for (let gx = 0; gx < nx - 1; gx++) {
      const k00 = gy * nx + gx;
      const k10 = k00 + 1;
      const k01 = k00 + nx;
      const k11 = k01 + 1;
      if (solid[k00] && solid[k10] && solid[k01]) indices.push(k00, k10, k01);
      if (solid[k10] && solid[k11] && solid[k01]) indices.push(k10, k11, k01);
    }
  }
  const geo = new THREE.BufferGeometry();
  geo.setAttribute("position", new THREE.BufferAttribute(positions, 3));
  geo.setIndex(indices);
  geo.computeVertexNormals();
  const mat = new THREE.MeshStandardMaterial({
    color: 0x353e4e,
    roughness: 0.56,
    metalness: 0.10,
    side: THREE.DoubleSide,
  });
  return new THREE.Mesh(geo, mat);
}

export async function createSim(root, { signal }) {
  // Load real published CAD parts from enclosure-assembly.step in appliance world coordinates.
  const parts = await loadAssemblyParts(ASSEMBLY, [
    // Monolithic PET-GF15 front-bottom shell (translucent shell walls; opaque basin terrain rendered below)
    { key: "frontBottom", name: "enclosure-front-bottom", color: 0x3b5288, preserveColor: false, opacity: 0.20 },
    // Capacitive leak-stick PCBA (HSM-0589) seated inside the integral PET-GF15 C-rails
    { key: "stick", name: "leak-stick", color: 0x1e7e4f, preserveColor: false, roughness: 0.36, metalness: 0.18 },
    // Cold-core front foil face (Y = 182.6) + top lid scupper context
    { key: "foamShell", name: "cold-core/foam-shell", color: 0xcbd5e1, preserveColor: false, opacity: 0.24, metalness: 0.55, roughness: 0.28 },
    { key: "lid", name: "cold-core/foam-cap-lid-top", color: 0x475569, preserveColor: false, opacity: 0.28 },
    // Front-bay refrigeration hardware (translucent toggleable context)
    { key: "compressor", name: "compressor", color: 0x64748b, preserveColor: false, opacity: 0.18, metalness: 0.35 },
    { key: "condenser", name: "condenser+fan", color: 0x64748b, preserveColor: false, opacity: 0.14 },
    { key: "mq6", name: "mq6-sensor", opacity: 0.35 },
    { key: "suctionIns", name: "suction-line-insulation", opacity: 0.48 },
  ], signal);

  root.add(parts.stick.group, parts.frontBottom.group, parts.foamShell.group, parts.lid.group);

  const hardwareGroup = new THREE.Group();
  hardwareGroup.add(parts.compressor.group, parts.condenser.group, parts.mq6.group, parts.suctionIns.group);
  root.add(hardwareGroup);

  // Rasterize the monolithic PET-GF15 floor surface from enclosure-front-bottom.step.mesh (~1.5 mm grid).
  // Clamping zMax to +3.0 mm keeps tall enclosure flanks, handhold roofs, C-rails, and solid compressor
  // posts above the floor from overwriting the drainage terrain.
  const grid = rasterizeTopSurface(parts.frontBottom.entries, {
    x0: -98.5, x1: 98.5,
    y0: 11.0, y1: 183.0,
    nx: 132, ny: 116,
    zMin: -3.6,
    zMax: 3.0,
    minNz: 0.18,
  });

  const { nx, ny, n, zBed, solid } = grid;
  root.add(createBasinTerrainMesh(grid));

  // Monolithic PET-GF15 has no through-floor post bores or aft drop-in gap: outer walls, C-rails,
  // and solid compressor mounting posts all act as reflective containment boundaries.
  const boundaryWallMask = new Uint8Array(n);
  const combCells = [];
  const sumpCells = [];

  for (let gy = 0; gy < ny; gy++) {
    const y = grid.yAt(gy);
    for (let gx = 0; gx < nx; gx++) {
      const k = gy * nx + gx;
      const x = grid.xAt(gx);

      if (!solid[k]) {
        boundaryWallMask[k] = 1;
      } else {
        // Sump well pocket (14 x 22 mm around X=35.5, Y=91.0)
        if (x >= 28.0 && x <= 43.0 && y >= 79.5 && y <= 102.5) {
          sumpCells.push(k);
        }
        // Open comb window right along HSM-0589's C_sense face (X 35.5..40.0, Y 83.2..93.2)
        if (x >= 34.5 && x <= 40.2 && y >= 82.8 && y <= 93.6) {
          combCells.push(k);
        }
      }
    }
  }

  // Smooth 3D water surface mesh floating right on the published PET-GF15 floor surface
  const waterSurf = createWaterSurface(grid, { zLift: 0.14, tuckMm: 0.72, opacity: 0.86 });
  root.add(waterSurf.mesh);

  // Glowing dual-face capacitive comb overlays on F_Cu (X=38.45) & B_Cu (X=39.25) of HSM-0589
  const combCenterY = STICK_ORIGIN_Y - 0.20; // bx in [-4.8, +5.2] -> world Y 83.2..93.2 (center 88.2)
  const senseMat = new THREE.MeshStandardMaterial({
    color: 0x38bdf8, emissive: 0x0284c7, emissiveIntensity: 0.45, roughness: 0.25, side: THREE.DoubleSide, transparent: true, opacity: 0.88,
  });
  const senseGeo = new THREE.PlaneGeometry(10.0, CSENSE_Z1 - CSENSE_Z0);
  const senseCombW = new THREE.Mesh(senseGeo, senseMat);
  senseCombW.rotation.set(Math.PI / 2, Math.PI / 2, 0);
  senseCombW.position.set(STICK_FRONT_X - 0.10, combCenterY, 0.5 * (CSENSE_Z0 + CSENSE_Z1));
  const senseCombE = new THREE.Mesh(senseGeo, senseMat);
  senseCombE.rotation.set(Math.PI / 2, Math.PI / 2, 0);
  senseCombE.position.set(STICK_BACK_X + 0.10, combCenterY, 0.5 * (CSENSE_Z0 + CSENSE_Z1));

  const refMat = new THREE.MeshStandardMaterial({
    color: 0x94a3b8, emissive: 0x475569, emissiveIntensity: 0.25, roughness: 0.3, side: THREE.DoubleSide, transparent: true, opacity: 0.72,
  });
  const refGeo = new THREE.PlaneGeometry(10.0, CREF_Z1 - CREF_Z0);
  const refCombW = new THREE.Mesh(refGeo, refMat);
  refCombW.rotation.set(Math.PI / 2, Math.PI / 2, 0);
  refCombW.position.set(STICK_FRONT_X - 0.10, combCenterY, 0.5 * (CREF_Z0 + CREF_Z1));
  const refCombE = new THREE.Mesh(refGeo, refMat);
  refCombE.rotation.set(Math.PI / 2, Math.PI / 2, 0);
  refCombE.position.set(STICK_BACK_X + 0.10, combCenterY, 0.5 * (CREF_Z0 + CREF_Z1));
  root.add(senseCombW, senseCombE, refCombW, refCombE);

  // Animated falling stream drops (scupper 246 mm fall or internal bay drip)
  const streamDrops = createStreamDrops(34, 1.35, 0x38bdf8);
  root.add(streamDrops.group);

  // Compute physical 246 mm scupper trajectory: low flow clings down the 3M 3340 foil face onto
  // the monolithic 21.8% aft skirt (flush to core_floor.top at Y = 182.6); high flow arcs forward.
  function scupperLanding(rateMlMin) {
    const qMm3s = (rateMlMin * 1000) / 60;
    const vExit = qMm3s / 15.0;
    const tFall = Math.sqrt((2 * 244.0) / 9810); // 0.223 s
    const freeVel = Math.max(0, vExit - 45.0);
    const throwMm = clamp(freeVel * tFall * 1.15, 0, 58.0);
    const clingsToFoil = throwMm < 3.0;
    const yLand = clamp(181.2 - throwMm, 122.0, 181.2);
    return { xLand: 49.75, yLand, throwMm, clingsToFoil };
  }

  function solve(scenarioId, params) {
    const srcKey = INLET_MODES[params.source] ? params.source : "lid_scupper";
    const src = INLET_MODES[srcKey];
    const rateMlMin = clamp(Number(params.rateMlMin ?? 24), 5, 240);
    const rollDeg = clamp(Number(params.rollDeg ?? 0), -2.5, 2.5);
    const pitchDeg = clamp(Number(params.pitchDeg ?? 0), -2.5, 2.5);
    const pinningMm = clamp(Number(params.pinningMm ?? 0.14), 0.02, 0.40);
    const showHardware = params.showHardware !== false;

    const landing = srcKey === "lid_scupper"
      ? scupperLanding(rateMlMin)
      : { xLand: src.x, yLand: src.y, throwMm: 0, clingsToFoil: false };

    const durationSec = rateMlMin >= 120 ? 14 : 34;
    const nFrames = 60;

    let tripSec = null;
    let tripMl = null;

    const sw = solveShallowWater(grid, {
      durationSec,
      nFrames,
      sources: [{ x: landing.xLand, y: landing.yLand, radiusMm: 4.5, rateMlMin }],
      rollDeg,
      pitchDeg,
      nuMm2s: 1.0,
      pinningMm,
      manningN: 0.014,
      maxEncodeMm: 10.0,
      boundaryWallMask,
      measureFrame(tSec, h) {
        const totalLeakMl = (rateMlMin / 60) * tSec;

        let zCombSurf = SUMP_FLOOR_Z;
        let sumpVolMm3 = 0;
        let basinVolMm3 = 0;
        let maxDepthMm = 0;

        for (let k = 0; k < n; k++) {
          const hk = h[k];
          if (hk <= 0.01) continue;
          basinVolMm3 += hk * grid.cellArea;
          if (hk > maxDepthMm) maxDepthMm = hk;
        }
        for (let i = 0; i < sumpCells.length; i++) {
          const k = sumpCells[i];
          sumpVolMm3 += h[k] * grid.cellArea;
        }
        for (let i = 0; i < combCells.length; i++) {
          const k = combCells[i];
          if (h[k] > 0.04) {
            const zs = zBed[k] + h[k];
            if (zs > zCombSurf) zCombSurf = zs;
          }
        }

        // Differential sealed-capacitive comb physics (HSM-0589):
        // Bottom of C_sense sits at Z = -1.68 mm; meniscus climbs ~0.35 mm upon contact.
        const wetSenseMm = zCombSurf > CSENSE_Z0 - 0.35 ? clamp(zCombSurf - (CSENSE_Z0 - 0.35), 0, CSENSE_Z1 - CSENSE_Z0) : 0;
        const wetRefMm = zCombSurf > CREF_Z0 - 0.35 ? clamp(zCombSurf - (CREF_Z0 - 0.35), 0, CREF_Z1 - CREF_Z0) : 0;
        const cDry = 14.0;
        const cSense = cDry + 38.0 * (wetSenseMm / (CSENSE_Z1 - CSENSE_Z0));
        const cRef = cDry + 38.0 * (wetRefMm / (CREF_Z1 - CREF_Z0));
        const ratio = DRY_RATIO * (cRef / cSense);
        const fRefKhz = 320 * (cDry / cRef);
        const fSenseKhz = fRefKhz * ratio;

        const alarm = ratio < TRIP_RATIO || fRefKhz < 210;
        const deepFlood = wetRefMm > 0.5;
        if (tripSec === null && alarm) {
          tripSec = tSec;
          tripMl = totalLeakMl;
        }

        return {
          totalLeakMl,
          basinMl: basinVolMm3 * 1e-3,
          sumpMl: sumpVolMm3 * 1e-3,
          maxDepthMm,
          crownMarginMm: BAY_CROWN_Z - zCombSurf,
          zCombSurf,
          wetSenseMm,
          ratio,
          fRefKhz,
          fSenseKhz,
          alarm,
          deepFlood,
        };
      },
    });

    const markers = [{ label: "Leak start", progress: 0.03 }];
    if (tripSec !== null) {
      markers.push({ label: `Trip (${tripMl.toFixed(1)} mL)`, progress: clamp(tripSec / durationSec, 0.14, 0.78) });
    }
    markers.push({ label: "Steady pool", progress: 0.88 });

    return {
      scenarioId,
      srcKey,
      src,
      landing,
      rateMlMin,
      rollDeg,
      pitchDeg,
      pinningMm,
      showHardware,
      durationSec,
      cycleSec: 9.5,
      defaultProgress: tripSec !== null ? clamp((tripSec / durationSec) + 0.14, 0.45, 0.85) : 0.75,
      frames: sw.frames,
      maxEncodeMm: sw.maxEncodeMm,
      tripSec,
      tripMl,
      markers,
      chart: {
        title: "HSM-0589 ratio (×100) & sump level (mm + 4)",
        xMin: 0, xMax: durationSec,
        yMin: 0, yMax: 80,
        xStartLabel: "0 s", xEndLabel: `${durationSec} s`,
        guides: [{ y: 55, label: "Trip ratio 0.55", color: "#f87171" }],
        series: [
          { label: "f_sense/f_ref ×100", color: "#34d399", points: sw.frames.map((f) => [f.tSec, f.ratio * 100]) },
          { label: "Comb level (Z+4)×5", color: "#38bdf8", points: sw.frames.map((f) => [f.tSec, clamp((f.zCombSurf + 4) * 5, 0, 78)]) },
          { label: "Sump vol (mL×8)", color: "#fbbf24", dash: "3 2", width: 1.3, points: sw.frames.map((f) => [f.tSec, clamp(f.sumpMl * 8, 0, 78)]) },
        ],
      },
      legend: [
        { color: "#38bdf8", label: "Shallow sheet" },
        { color: "#0ea5e9", label: "Sump / aisle pool" },
        { color: "#fbbf24", label: "Deep pool (>3 mm)" },
      ],
      facts: [
        { source: "repo", label: "Surface source", value: "enclosure-front-bottom.step.mesh (~1.5 mm)" },
        { source: "repo", label: "Sump / C_sense", value: "Floor Z−3.18 · Rim −2.38 · Comb −1.68" },
        { source: "repo", label: "Basin slopes", value: "1.60% comp · 7.91% east · 8.55% W · 21.8% aft" },
        { source: "repo", label: "Alarm threshold", value: "f_sense/f_ref < 0.55 (dry nominal 0.667)" },
        { source: "model", label: "Scupper landing / pin", value: `Y=${landing.yLand.toFixed(1)} mm · ${pinningMm.toFixed(2)} mm pin` },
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

      waterSurf.update(f.hQuant, sol.maxEncodeMm, {
        syrup: false,
        deepWarnMm: 3.2,
      });

      // Light up C_sense comb on HSM-0589 as water climbs above Z = -1.68 mm
      if (f.alarm) {
        senseMat.color.setHex(0xf43f5e);
        senseMat.emissive.setHex(0xe11d48);
        senseMat.emissiveIntensity = 0.85;
      } else if (f.wetSenseMm > 0.05) {
        senseMat.color.setHex(0x38bdf8);
        senseMat.emissive.setHex(0x0ea5e9);
        senseMat.emissiveIntensity = 0.65;
      } else {
        senseMat.color.setHex(0x64748b);
        senseMat.emissive.setHex(0x334155);
        senseMat.emissiveIntensity = 0.2;
      }
      refMat.color.setHex(f.deepFlood ? 0xf43f5e : 0x94a3b8);

      // Animate falling leak / scupper stream
      const isScupper = sol.srcKey === "lid_scupper";
      const zStart = isScupper ? 248.4 : sol.src.zDrop;
      const zEnd = Math.max(-2.5, grid.sampleZ(sol.landing.xLand, sol.landing.yLand) + 0.5);
      const dropScale = clamp(Math.pow(sol.rateMlMin / 45, 0.26), 0.72, 1.55);

      for (const m of streamDrops.drops) {
        const u = (progress * 11 + m.userData.phase) % 1;
        m.visible = progress > 0.005;
        if (!m.visible) continue;
        if (isScupper) {
          const yPos = lerp(182.35, sol.landing.yLand, sol.landing.clingsToFoil ? u * u : u);
          const zPos = zStart - u * u * (zStart - zEnd);
          m.position.set(sol.landing.xLand + m.userData.jitter * 2.2, yPos, zPos);
        } else {
          m.position.set(
            sol.landing.xLand + m.userData.jitter * 2.4,
            sol.landing.yLand + m.userData.jitter * 2.4,
            zStart - u * u * Math.max(8, zStart - zEnd),
          );
        }
        m.scale.setScalar(dropScale);
      }

      let phase = { label: "DRY / MONITORING", tone: "ok" };
      if (f.deepFlood) phase = { label: "DEEP FLOOD (C_REF WET)", tone: "danger" };
      else if (f.alarm) phase = { label: "LEAK DETECTED (VALVE LOCK)", tone: "danger" };
      else if (f.basinMl > 0.1) phase = { label: "ROUTING TO SUMP", tone: "warn" };

      const tiltReverse = (Math.abs(sol.rollDeg) >= 0.9 || Math.abs(sol.pitchDeg) >= 0.9) && sol.srcKey === "under_comp";
      let note;
      if (f.alarm) {
        note = `<strong>HSM-0589 tripped at ${sol.tripSec.toFixed(1)} s (${sol.tripMl.toFixed(1)} mL):</strong> Sump rose to Z <strong>${f.zCombSurf.toFixed(2)} mm</strong> (${f.wetSenseMm.toFixed(1)} mm on C_sense), dropping f_sense/f_ref to <strong>${f.ratio.toFixed(2)}</strong> (&lt; 0.55) inside the sealed monolithic PET-GF15 floor. `
          + (isScupper ? (sol.landing.clingsToFoil ? "Runoff clung down the 3M 3340 foil face onto the 21.8% aft skirt flush to core_floor.top." : `Fast stream projected ${sol.landing.throwMm.toFixed(0)} mm forward onto the 7.91% east ramp.`) : "");
      } else if (tiltReverse && sol.tripSec === null) {
        note = `<strong>Cabinet tilt opposes the 1.60% (0.92°) under-compressor cone:</strong> At ${Math.abs(sol.rollDeg).toFixed(1)}° roll / ${Math.abs(sol.pitchDeg).toFixed(1)}° pitch, water stays sealed inside the monolithic PET-GF15 front bay (${f.basinMl.toFixed(1)} mL pooled) and needs more volume before reaching HSM-0589.`;
      } else {
        note = `<strong>Tracking into central sump:</strong> ${f.basinMl.toFixed(1)} mL on the monolithic PET-GF15 basin (comb level Z ${f.zCombSurf.toFixed(2)} mm vs C_sense bottom Z −1.68 mm). `
          + (sol.tripSec !== null ? `Alarm trips at <strong>${sol.tripSec.toFixed(1)} s (${sol.tripMl.toFixed(1)} mL)</strong>.` : "Scrub forward or increase rate to reach the Z −1.68 mm C_sense threshold.");
      }

      return {
        phase,
        timeLabel: `${f.tSec.toFixed(1)} s`,
        chartX: f.tSec,
        note,
        kpis: [
          {
            label: "HSM-0589 Ratio",
            value: f.ratio.toFixed(3),
            sub: f.alarm ? `TRIPPED (< 0.55) at ${sol.tripMl.toFixed(1)} mL` : "Dry 0.667 · trip < 0.55",
            tone: f.alarm ? "danger" : f.ratio < 0.62 ? "warn" : "ok",
          },
          {
            label: "Sump / Comb Z",
            value: `${f.zCombSurf.toFixed(2)} mm`,
            sub: `C_sense −1.68 · wet ${f.wetSenseMm.toFixed(1)} mm`,
            tone: f.wetSenseMm > 0.4 ? "warn" : "",
          },
          {
            label: "Basin Pool",
            value: `${f.sumpMl.toFixed(1)} / ${f.basinMl.toFixed(1)} mL`,
            sub: `Sump / total · max depth ${f.maxDepthMm.toFixed(1)} mm`,
            tone: f.maxDepthMm > 3.2 ? "warn" : "ok",
          },
          {
            label: "Leak / Containment",
            value: `${f.totalLeakMl.toFixed(1)} mL`,
            sub: isScupper && !sol.landing.clingsToFoil
              ? `Throw ${sol.landing.throwMm.toFixed(0)} mm fwd · sealed bay`
              : `Sealed PET-GF bay · ${Math.max(0, f.crownMarginMm).toFixed(1)} mm below crown`,
            tone: f.crownMarginMm < 1.5 ? "warn" : "ok",
          },
        ],
      };
    },
  };
}
