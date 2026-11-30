// Scupper fall, TPU floor basin liner (HSM-0590), 45° aft wiper lip, and capacitive leak-stick
// (HSM-0589) fluid simulation on real published CAD meshes.
// Rasterizes enclosure-floor-liner directly from enclosure-assembly.step on load so any slope,
// wiper, post-collar, or C-rail change updates the shallow-water and alarm-trip model automatically.
import * as THREE from "three";
import { clamp, lerp, loadAssemblyParts } from "./common.js";
import { createStreamDrops, createWaterSurface, rasterizeTopSurface, solveShallowWater } from "./fluid-grid.js";

const ASSEMBLY = "manifold-layout/enclosure-assembly.step";

// Exact compressor post axes from enclosure-assembly.facts.json (compressor-insert-1..4)
const POST_AXES = [
  [-54.65, 25.5],
  [-54.65, 156.5],
  [12.35, 25.5],
  [12.35, 156.5],
];

// Exact leak-stick & sump constants from hardware/printed-parts/enclosure/enclosure/quadrants/liner.rs
// and hardware/pcb/leak-stick/README.md
const SUMP_FLOOR_Z = -3.18;
const SUMP_RIM_Z = -2.38;
const CSENSE_Z0 = -1.68;
const CSENSE_Z1 = 8.12;
const CREF_Z0 = 13.32;
const CREF_Z1 = 23.12;
const COLLAR_TOP_Z = -0.35;
const DRY_RATIO = 2 / 3; // R2 / R1 = 200k / 300k = 0.667
const TRIP_RATIO = 0.55; // firmware LEAK DETECTED threshold

const INLET_MODES = {
  lid_scupper:  { label: "Lid front scupper (246 mm fall)", x: 49.75, y: 181.2, zDrop: 248.4 },
  under_comp:   { label: "Under compressor (1.62% cone)",   x: -24.0, y: 86.0,  zDrop: 12.0 },
  suction_line: { label: "Suction line (west 8.2% ramp)",   x: -82.0, y: 132.0, zDrop: 42.0 },
  condenser:    { label: "Condenser / east coil drip",      x: 68.0,  y: 94.0,  zDrop: 22.0 },
};

const SCENARIOS = [
  {
    id: "scupper_drip",
    label: "Scupper Weep",
    defaults: { source: "lid_scupper", rateMlMin: 24, rollDeg: 0, pitchDeg: 0, pinningMm: 0.14, wiperOn: true, showHardware: true },
  },
  {
    id: "scupper_surge",
    label: "Scupper Stream",
    defaults: { source: "lid_scupper", rateMlMin: 150, rollDeg: 0, pitchDeg: 0, pinningMm: 0.12, wiperOn: true, showHardware: true },
  },
  {
    id: "under_comp_tilt",
    label: "Under-Comp · Tilt",
    defaults: { source: "under_comp", rateMlMin: 30, rollDeg: -1.2, pitchDeg: -0.8, pinningMm: 0.14, wiperOn: true, showHardware: true },
  },
  {
    id: "suction_drip",
    label: "Suction Drip",
    defaults: { source: "suction_line", rateMlMin: 22, rollDeg: 0, pitchDeg: 0, pinningMm: 0.16, wiperOn: true, showHardware: true },
  },
];

const CAMERAS = [
  { id: "basin",     label: "TPU Floor Basin",   pos: [155, -88, 138], target: [8, 96, 8] },
  { id: "sump",      label: "Sump & Leak-Stick", pos: [84, 16, 40],    target: [36, 88, 8] },
  { id: "wiper",     label: "45° Aft Wiper",     pos: [122, 118, 48],  target: [48, 178, 8] },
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
  { id: "pinningMm", label: "TPU layer pinning", min: 0.04, max: 0.32, step: 0.02, default: 0.14, format: (v) => `${v.toFixed(2)} mm` },
  { id: "wiperOn", type: "toggle", quick: true, label: "45° Wiper Lip", default: true },
  { id: "showHardware", type: "toggle", quick: true, label: "Show Hardware", default: true },
];

export async function createSim(root, { signal }) {
  // Load REAL published CAD parts straight from enclosure-assembly.step in exact appliance world coords!
  const parts = await loadAssemblyParts(ASSEMBLY, [
    // Primary solid terrain: Humidity's live 100%-solid TPU 90A floor basin liner (HSM-0590)!
    { key: "liner", name: "enclosure-floor-liner", color: 0x353e4e, preserveColor: false, roughness: 0.52, metalness: 0.10 },
    // Drainage's live capacitive leak-stick PCBA (HSM-0589) seated inside the TPU C-rails!
    { key: "stick", name: "leak-stick", color: 0x1e7e4f, preserveColor: false, roughness: 0.36, metalness: 0.18 },
    // Surrounding front-bottom shell & cold-core front foil face (Y = 182.6) + top lid scupper context
    { key: "frontBottom", name: "enclosure-front-bottom", color: 0x3b5288, preserveColor: false, opacity: 0.16 },
    { key: "foamShell", name: "cold-core/foam-shell", color: 0xcbd5e1, preserveColor: false, opacity: 0.24, metalness: 0.55, roughness: 0.28 },
    { key: "lid", name: "cold-core/foam-cap-lid-top", color: 0x475569, preserveColor: false, opacity: 0.28 },
    // Front-bay refrigeration hardware (translucent toggleable context)
    { key: "compressor", name: "compressor", color: 0x64748b, preserveColor: false, opacity: 0.18, metalness: 0.35 },
    { key: "condenser", name: "condenser+fan", color: 0x64748b, preserveColor: false, opacity: 0.14 },
    { key: "mq6", name: "mq6-sensor", opacity: 0.35 },
    { key: "suctionIns", name: "suction-line-insulation", opacity: 0.48 },
  ], signal);

  root.add(parts.liner.group, parts.stick.group, parts.frontBottom.group, parts.foamShell.group, parts.lid.group);

  const hardwareGroup = new THREE.Group();
  hardwareGroup.add(parts.compressor.group, parts.condenser.group, parts.mq6.group, parts.suctionIns.group);
  root.add(hardwareGroup);

  // Rasterize the REAL published enclosure-floor-liner.step.mesh top surface (~1.5 mm grid)!
  // ridgeAboveZ: -0.45 preserves the full 360° continuity of all four 2.00 mm post-sealing collars (Z=-0.35)!
  const grid = rasterizeTopSurface(parts.liner.entries, {
    x0: -98.6, x1: 98.6,
    y0: 11.0, y1: 183.0,
    nx: 132, ny: 116,
    zMin: -3.8,
    zMax: 32.0,
    minNz: 0.18,
    ridgeAboveZ: -0.45,
  });

  const { nx, ny, n, zBed, solid } = grid;

  // Build boundary wall mask:
  // Outer PET-GF front-bottom walls reflect water (contain the basin), while the 4 Ø12.3 mm
  // compressor post bores are OPEN outflow sinks ("post_bore") so cresting Z=-0.35 triggers a breach!
  const boundaryWallMask = new Uint8Array(n);
  const collarDangerMask = new Uint8Array(n);
  const combCells = [];
  const sumpCells = [];

  for (let gy = 0; gy < ny; gy++) {
    const y = grid.yAt(gy);
    for (let gx = 0; gx < nx; gx++) {
      const k = gy * nx + gx;
      const x = grid.xAt(gx);

      // Check proximity to the 4 compressor post bores (R = 6.15 mm bore, R = 8.15 mm collar OD)
      let inPostBore = false;
      let onPostCollar = false;
      for (const [px, py] of POST_AXES) {
        const d = Math.hypot(x - px, y - py);
        if (d <= 6.10) inPostBore = true;
        else if (d <= 10.2) onPostCollar = true;
      }

      if (!solid[k]) {
        // Post bores stay open (0) so water cresting Z=-0.35 enters them; perimeter walls are solid (1)
        boundaryWallMask[k] = inPostBore ? 0 : 1;
      } else {
        if (onPostCollar) collarDangerMask[k] = 1;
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

  // Smooth 3D water surface mesh floating right on the real TPU floor liner surface!
  const waterSurf = createWaterSurface(grid, { zLift: 0.14, tuckMm: 0.72, opacity: 0.86 });
  root.add(waterSurf.mesh);

  // Live glowing dual-face capacitive comb overlays on BOTH F_Cu (X=38.30) & B_Cu (X=39.38) of HSM-0589!
  const senseMat = new THREE.MeshStandardMaterial({
    color: 0x38bdf8, emissive: 0x0284c7, emissiveIntensity: 0.45, roughness: 0.25, side: THREE.DoubleSide, transparent: true, opacity: 0.88,
  });
  const senseGeo = new THREE.PlaneGeometry(10.0, CSENSE_Z1 - CSENSE_Z0);
  const senseCombW = new THREE.Mesh(senseGeo, senseMat);
  senseCombW.rotation.set(Math.PI / 2, Math.PI / 2, 0);
  senseCombW.position.set(38.30, 88.2, 0.5 * (CSENSE_Z0 + CSENSE_Z1));
  const senseCombE = new THREE.Mesh(senseGeo, senseMat);
  senseCombE.rotation.set(Math.PI / 2, Math.PI / 2, 0);
  senseCombE.position.set(39.38, 88.2, 0.5 * (CSENSE_Z0 + CSENSE_Z1));

  const refMat = new THREE.MeshStandardMaterial({
    color: 0x94a3b8, emissive: 0x475569, emissiveIntensity: 0.25, roughness: 0.3, side: THREE.DoubleSide, transparent: true, opacity: 0.72,
  });
  const refGeo = new THREE.PlaneGeometry(10.0, CREF_Z1 - CREF_Z0);
  const refCombW = new THREE.Mesh(refGeo, refMat);
  refCombW.rotation.set(Math.PI / 2, Math.PI / 2, 0);
  refCombW.position.set(38.30, 88.2, 0.5 * (CREF_Z0 + CREF_Z1));
  const refCombE = new THREE.Mesh(refGeo, refMat);
  refCombE.rotation.set(Math.PI / 2, Math.PI / 2, 0);
  refCombE.position.set(39.38, 88.2, 0.5 * (CREF_Z0 + CREF_Z1));
  root.add(senseCombW, senseCombE, refCombW, refCombE);

  // Four post-collar crest indicator rings right at Z = -0.25 mm (glow red if breached!)
  const collarRings = POST_AXES.map(([px, py]) => {
    const mat = new THREE.MeshBasicMaterial({ color: 0x34d399, transparent: true, opacity: 0.45, side: THREE.DoubleSide });
    const ring = new THREE.Mesh(new THREE.RingGeometry(6.3, 8.2, 24), mat);
    ring.position.set(px, py, COLLAR_TOP_Z + 0.16);
    root.add(ring);
    return { ring, mat, px, py };
  });

  // Animated falling stream drops (scupper 246 mm fall or internal bay drip) + aft-gap bypass drops
  const streamDrops = createStreamDrops(34, 1.35, 0x38bdf8);
  const bypassDrops = createStreamDrops(20, 1.25, 0xf43f5e);
  root.add(streamDrops.group, bypassDrops.group);

  function classifyOutflow(_gx, _gy, x, y) {
    for (const [px, py] of POST_AXES) {
      if (Math.hypot(x - px, y - py) <= 8.5) return "post_bore";
    }
    return "perimeter";
  }

  // Compute physical 246 mm scupper trajectory: low flow clings to foil face onto 45° wiper;
  // high flow projects forward by v_exit * sqrt(2 * h / g).
  function scupperLanding(rateMlMin, wiperOn) {
    // Scupper exit cross-section ~15 mm² at gravity-driven depth -> exit velocity in mm/s
    const qMm3s = (rateMlMin * 1000) / 60;
    const vExit = qMm3s / 15.0; // e.g., 24 mL/min -> 27 mm/s; 150 mL/min -> 167 mm/s
    const tFall = Math.sqrt((2 * 244.0) / 9810); // 0.223 s
    // Surface-tension / Coanda clinging suppresses horizontal throw below ~55 mm/s
    const freeVel = Math.max(0, vExit - 45.0);
    const throwMm = clamp(freeVel * tFall * 1.15, 0, 58.0);
    const clingsToFoil = throwMm < 3.0;
    // Without the 45° TPU wiper lip, clinging foil-face runoff drops straight into the 0.30 mm aft gap!
    const bypassFrac = clingsToFoil && !wiperOn ? 0.90 : 0.0;
    const yLand = clamp(181.2 - throwMm, 122.0, 181.2);
    return { xLand: 49.75, yLand, throwMm, clingsToFoil, bypassFrac };
  }

  function solve(scenarioId, params) {
    const srcKey = INLET_MODES[params.source] ? params.source : "lid_scupper";
    const src = INLET_MODES[srcKey];
    const rateMlMin = clamp(Number(params.rateMlMin ?? 24), 5, 240);
    const rollDeg = clamp(Number(params.rollDeg ?? 0), -2.5, 2.5);
    const pitchDeg = clamp(Number(params.pitchDeg ?? 0), -2.5, 2.5);
    const pinningMm = clamp(Number(params.pinningMm ?? 0.14), 0.02, 0.40);
    const wiperOn = params.wiperOn !== false;
    const showHardware = params.showHardware !== false;

    const landing = srcKey === "lid_scupper"
      ? scupperLanding(rateMlMin, wiperOn)
      : { xLand: src.x, yLand: src.y, throwMm: 0, clingsToFoil: false, bypassFrac: 0 };

    const effectiveRate = rateMlMin * (1 - landing.bypassFrac);
    const durationSec = rateMlMin >= 120 ? 14 : 34;
    const nFrames = 60;

    let tripSec = null;
    let tripMl = null;
    let collarBreachSec = null;

    const sw = solveShallowWater(grid, {
      durationSec,
      nFrames,
      sources: [{ x: landing.xLand, y: landing.yLand, radiusMm: 4.5, rateMlMin: effectiveRate }],
      rollDeg,
      pitchDeg,
      nuMm2s: 1.0,
      pinningMm,
      manningN: 0.014,
      maxEncodeMm: 10.0,
      boundaryWallMask,
      classifyOutflow,
      measureFrame(tSec, h, _vx, _vy, outMl, _outRateMlMin, _injectedBasinMl) {
        const totalLeakMl = (rateMlMin / 60) * tSec;
        const aftBypassMl = totalLeakMl * landing.bypassFrac;
        const postBoreMl = outMl.post_bore || 0;

        let zCombSurf = SUMP_FLOOR_Z;
        let sumpVolMm3 = 0;
        let basinVolMm3 = 0;
        let maxCollarSurf = -4.0;

        for (let k = 0; k < n; k++) {
          const hk = h[k];
          if (hk <= 0.01) continue;
          basinVolMm3 += hk * grid.cellArea;
          if (collarDangerMask[k] && hk > 0.08) {
            const zs = zBed[k] + hk;
            if (zs > maxCollarSurf) maxCollarSurf = zs;
          }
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
        if (collarBreachSec === null && postBoreMl > 0.05) {
          collarBreachSec = tSec;
        }

        return {
          totalLeakMl,
          aftBypassMl,
          basinMl: basinVolMm3 * 1e-3,
          sumpMl: sumpVolMm3 * 1e-3,
          postBoreMl,
          zCombSurf,
          wetSenseMm,
          ratio,
          fRefKhz,
          fSenseKhz,
          alarm,
          deepFlood,
          collarMarginMm: COLLAR_TOP_Z - maxCollarSurf,
        };
      },
    });

    const last = sw.frames[sw.frames.length - 1];
    const markers = [{ label: "Leak start", progress: 0.03 }];
    if (tripSec !== null) {
      markers.push({ label: `Trip (${tripMl.toFixed(1)} mL)`, progress: clamp(tripSec / durationSec, 0.14, 0.78) });
    }
    if (collarBreachSec !== null) {
      markers.push({ label: "Collar breach", progress: clamp(collarBreachSec / durationSec, 0.20, 0.88) });
    } else {
      markers.push({ label: "Steady pool", progress: 0.88 });
    }

    return {
      scenarioId,
      srcKey,
      src,
      landing,
      rateMlMin,
      rollDeg,
      pitchDeg,
      pinningMm,
      wiperOn,
      showHardware,
      durationSec,
      cycleSec: 9.5,
      defaultProgress: tripSec !== null ? clamp((tripSec / durationSec) + 0.14, 0.45, 0.85) : 0.75,
      frames: sw.frames,
      maxEncodeMm: sw.maxEncodeMm,
      tripSec,
      tripMl,
      collarBreachSec,
      endPostBoreMl: last.postBoreMl,
      endBypassMl: last.aftBypassMl,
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
          { label: "Collar breach (mL×8)", color: "#f43f5e", dash: "3 2", width: 1.3, points: sw.frames.map((f) => [f.tSec, clamp(f.postBoreMl * 8, 0, 78)]) },
        ],
      },
      legend: [
        { color: "#38bdf8", label: "Shallow sheet" },
        { color: "#0ea5e9", label: "Sump / aisle pool" },
        { color: "#fbbf24", label: "Deep pool (>3 mm)" },
        { color: "#f43f5e", label: "Post-collar breach / gap bypass" },
      ],
      facts: [
        { source: "repo", label: "Surface source", value: "enclosure-floor-liner.step.mesh (~1.5 mm)" },
        { source: "repo", label: "Sump / C_sense / Collars", value: "Floor Z−3.18 · Comb −1.68 · Collar −0.35" },
        { source: "repo", label: "Basin slopes", value: "1.62% comp · 5.40% east · 8.2% W · 19.1% aft" },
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

      // Update live 3D water surface right on the real published TPU floor-liner CAD mesh!
      waterSurf.update(f.hQuant, sol.maxEncodeMm, {
        syrup: false,
        dangerMask: f.postBoreMl > 0.05 ? collarDangerMask : null,
        deepWarnMm: 3.2,
      });

      // Light up C_sense comb on HSM-0589 as water climbs above Z = -1.68 mm!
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

      // Update post-collar ring colors (green safe -> amber close -> red breach)
      const collarHex = f.postBoreMl > 0.05 ? 0xf43f5e : f.collarMarginMm < 0.4 ? 0xfbbf24 : 0x34d399;
      for (const cr of collarRings) {
        cr.mat.color.setHex(collarHex);
        cr.mat.opacity = f.postBoreMl > 0.05 ? 0.85 : 0.42;
      }

      // Animate falling leak / scupper stream!
      const isScupper = sol.srcKey === "lid_scupper";
      const zStart = isScupper ? 248.4 : sol.src.zDrop;
      const zEnd = Math.max(-2.5, grid.sampleZ(sol.landing.xLand, sol.landing.yLand) + 0.5);
      const dropScale = clamp(Math.pow(sol.rateMlMin / 45, 0.26), 0.72, 1.55);

      for (const m of streamDrops.drops) {
        const u = (progress * 11 + m.userData.phase) % 1;
        m.visible = progress > 0.005 && (1 - sol.landing.bypassFrac) > 0.05;
        if (!m.visible) continue;
        if (isScupper) {
          // Cling closely to foil face Y=182.6 at low flow, or parabolic arc forward at high flow!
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

      // If 45° Wiper Lip is toggled OFF during a clinging scupper weep, show red bypass drops slipping into the 0.30 mm aft gap!
      const showBypass = isScupper && sol.landing.bypassFrac > 0.1 && progress > 0.01;
      for (const m of bypassDrops.drops) {
        m.visible = showBypass;
        if (!showBypass) continue;
        const u = (progress * 10 + m.userData.phase) % 1;
        m.position.set(49.75 + m.userData.jitter * 3.0, 182.45, 248.0 - u * u * 252.0);
      }

      let phase = { label: "DRY / MONITORING", tone: "ok" };
      if (f.aftBypassMl > 0.5 && !f.alarm) phase = { label: "AFT GAP BYPASS (NO WIPER)", tone: "danger" };
      else if (f.postBoreMl > 0.05 && !f.alarm) phase = { label: "POST COLLAR BREACH FIRST", tone: "danger" };
      else if (f.deepFlood) phase = { label: "DEEP FLOOD (C_REF WET)", tone: "danger" };
      else if (f.alarm) phase = { label: "LEAK DETECTED (VALVE LOCK)", tone: "danger" };
      else if (f.basinMl > 0.1) phase = { label: "ROUTING TO SUMP", tone: "warn" };

      let note;
      if (sol.landing.bypassFrac > 0.5) {
        note = `<strong>45° aft wiper lip OFF — ${f.aftBypassMl.toFixed(1)} mL bypassed liner:</strong> Clinging foil-face runoff slips straight down the 0.30 mm drop-in gap behind the liner onto the PET-GF pocket floor, delaying or missing HSM-0589. Toggle <strong>45° Wiper Lip</strong> on to catch 100% of foil runoff.`;
      } else if (sol.collarBreachSec !== null && (sol.tripSec === null || sol.collarBreachSec < sol.tripSec)) {
        note = `<strong>Tilt reverses the 1.62% (0.93°) under-compressor cone:</strong> At ${Math.abs(sol.rollDeg).toFixed(1)}° roll / ${Math.abs(sol.pitchDeg).toFixed(1)}° pitch, water pools toward the front-west post collar (Z −0.35 mm) and breaches at <strong>${sol.collarBreachSec.toFixed(1)} s</strong> before reaching HSM-0589`
          + (sol.tripSec !== null ? ` (alarm at ${sol.tripSec.toFixed(1)} s / ${sol.tripMl.toFixed(1)} mL).` : " (no alarm within window).");
      } else if (f.alarm) {
        const marginText = f.postBoreMl > 0.05
          ? `after which continued flow crested a post collar (${f.postBoreMl.toFixed(1)} mL)`
          : `while keeping ${Math.max(0, f.collarMarginMm).toFixed(2)} mm below the Z −0.35 post collars`;
        note = `<strong>HSM-0589 tripped at ${sol.tripSec.toFixed(1)} s (${sol.tripMl.toFixed(1)} mL):</strong> Sump rose to Z <strong>${f.zCombSurf.toFixed(2)} mm</strong> (${f.wetSenseMm.toFixed(1)} mm on C_sense), dropping f_sense/f_ref to <strong>${f.ratio.toFixed(2)}</strong> (&lt; 0.55) ${marginText}. `
          + (isScupper ? (sol.landing.clingsToFoil ? "Runoff clung cleanly down the 3M 3340 foil face onto the 45° TPU wiper." : `Fast stream projected ${sol.landing.throwMm.toFixed(0)} mm forward onto the 5.40% east cone.`) : "");
      } else {
        note = `<strong>Tracking into central sump:</strong> ${f.basinMl.toFixed(1)} mL on the TPU basin (comb level Z ${f.zCombSurf.toFixed(2)} mm vs C_sense bottom Z −1.68 mm). `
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
            label: "Post-Collar Margin",
            value: f.postBoreMl > 0.05 ? "BREACH" : `${Math.max(0, f.collarMarginMm).toFixed(2)} mm`,
            sub: f.postBoreMl > 0.05 ? `${f.postBoreMl.toFixed(1)} mL at Z −0.35 bore` : "Crest Z −0.35 mm safe",
            tone: f.postBoreMl > 0.05 ? "danger" : f.collarMarginMm < 0.4 ? "warn" : "ok",
          },
          {
            label: "Leak / Wiper Catch",
            value: `${f.totalLeakMl.toFixed(1)} mL`,
            sub: sol.landing.bypassFrac > 0.1
              ? `${f.aftBypassMl.toFixed(1)} mL aft-gap bypass!`
              : (isScupper && !sol.landing.clingsToFoil ? `Throw ${sol.landing.throwMm.toFixed(0)} mm fwd` : "100% caught in TPU basin"),
            tone: sol.landing.bypassFrac > 0.1 ? "danger" : "ok",
          },
        ],
      };
    },
  };
}
