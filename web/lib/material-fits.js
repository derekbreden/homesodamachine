// Reads fitted WAGO pocket dimensions, installed enclosure-assembly poses, sliced openings,
// and default PET-GF clearance guidance directly from their owning hardware and catalog files.
import fs from "node:fs";
import path from "node:path";

const round = (n) => Math.round(n * 10000) / 10000;

function readJson(file) {
  return JSON.parse(fs.readFileSync(file, "utf8"));
}

function optionalJson(file) {
  try { return readJson(file); }
  catch (error) { if (error.code !== "ENOENT") throw error; return null; }
}

function readText(file) {
  return fs.readFileSync(file, "utf8");
}

// Parse a Wago struct constant from hardware/printed-parts/enclosure/enclosure/numbers/junctions.rs.
function parseWagoConst(source, constName) {
  const block = source.match(new RegExp(`pub const ${constName}:\\s*Wago\\s*=\\s*Wago\\s*\\{([\\s\\S]*?)\\};`));
  if (!block) throw new Error(`Missing ${constName} in junctions.rs`);
  const body = block[1];
  const scalar = (name) => {
    const match = body.match(new RegExp(`\\b${name}:\\s*([0-9]+(?:\\.[0-9]+)?)`));
    if (!match) throw new Error(`Missing ${name} on ${constName}`);
    return Number(match[1]);
  };
  const opening = body.match(/\bwell_opening:\s*\[\s*([0-9]+(?:\.[0-9]+)?)\s*,\s*([0-9]+(?:\.[0-9]+)?)\s*\]/);
  if (!opening) throw new Error(`Missing well_opening on ${constName}`);
  return {
    width: scalar("width"),
    depth: scalar("depth"),
    height: scalar("height"),
    opening: [Number(opening[1]), Number(opening[2])],
  };
}

function parseRustScalar(source, constName) {
  const match = source.match(new RegExp(`pub const ${constName}:\\s*f64\\s*=\\s*([0-9]+(?:\\.[0-9]+)?)`));
  if (!match) throw new Error(`Missing ${constName}`);
  return Number(match[1]);
}

// Pick the installed placement whose orange levers face front (-Y) when available so the
// front-right-above enclosure-assembly view shows both the open mouth and the levers.
function preferredRotation(placements) {
  const frontLevers = placements.find((p) => (p.rotation?.[1]?.[2] ?? 0) < -0.5);
  return (frontLevers || placements[0])?.rotation || [[1, 0, 0], [0, 1, 0], [0, 0, 1]];
}

// Mirrors Wago::well_cut in hardware/printed-parts/enclosure/enclosure/numbers/junctions.rs.
// Connector local frame:
//   X across poles (long; for horizontal pockets +X = print up / supported roof)
//   Y wire/insertion depth (-Y = rear butt into blind stop, Y = mouthY is pocket mouth)
//   Z height (short; 0 = base cheek, height = lever cheek)
function buildWagoHost({
  id,
  material,
  label,
  materialName,
  count,
  wago,
  stacked = false,
  stopClearance,
  mouthY,
  roofRelief,
  hasSupportedRoof,
  printUpAxis,
  assemblyRotation,
  sliced,
  guidance,
}) {
  const [shortOpen, longOpen] = wago.opening;
  const partBounds = {
    x0: round(-wago.width / 2),
    x1: round(wago.width / 2),
    y0: round(-wago.depth / 2),
    y1: round(wago.depth / 2),
    z0: 0,
    z1: round(wago.height),
  };

  const pickedBounds = {
    x0: round((roofRelief - longOpen) / 2),
    x1: round((roofRelief + longOpen) / 2),
    y0: round(-wago.depth / 2 - stopClearance),
    y1: round(mouthY),
    z0: round((wago.height - shortOpen) / 2),
    z1: round((wago.height + shortOpen) / 2),
  };

  // Default PET-GF static-seat guidance from tools/hsm/shared-data/catalog/scalars.json:
  // slip on every mating face, plus supported_surface only on a printed overhanging roof.
  const seat = guidance.slip;
  const roofDefault = hasSupportedRoof ? round(seat + guidance.supportedSurface) : seat;
  const defaultBounds = {
    x0: round(partBounds.x0 - seat),
    x1: round(partBounds.x1 + roofDefault),
    y0: round(partBounds.y0 - seat),
    y1: round(mouthY),
    z0: round(partBounds.z0 - seat),
    z1: round(partBounds.z1 + seat),
  };

  // Positive clearance = gap outside the connector; negative = press/interference inside nominal envelope.
  const clearance = (axis, side, coord) => {
    const partCoord = side < 0 ? partBounds[`${axis}0`] : partBounds[`${axis}1`];
    return round(side * (coord - partCoord));
  };

  const surface = (sid, name, axis, side, rule) => {
    const key = side < 0 ? `${axis}0` : `${axis}1`;
    const partCoord = partBounds[key];
    const pickedCoord = pickedBounds[key];
    const defaultCoord = defaultBounds[key];
    return {
      id: sid,
      label: name,
      axis,
      side,
      partCoord,
      pickedCoord,
      defaultCoord,
      picked: clearance(axis, side, pickedCoord),
      default: clearance(axis, side, defaultCoord),
      rule,
    };
  };

  const surfaces = [
    surface("base-cheek", stacked ? "Lower levers" : "Base cheek", "z", -1, "seat"),
    surface("lever-cheek", stacked ? "Upper levers" : "Lever cheek", "z", 1, "seat"),
    surface("floor", hasSupportedRoof ? "Printed floor" : "Pole wall (−)", "x", -1, "seat"),
    surface(
      "roof",
      hasSupportedRoof ? "Supported roof" : "Pole wall (+)",
      "x",
      1,
      hasSupportedRoof ? "seat + roof" : "seat",
    ),
    surface("blind-stop", hasSupportedRoof ? "Blind stop" : "Well floor", "y", -1, "seat"),
  ];

  return {
    id,
    material,
    label,
    materialName,
    count,
    mouthY: round(mouthY),
    hasSupportedRoof,
    printUpAxis,
    assemblyRotation,
    picked: {
      bounds: pickedBounds,
      opening: {
        short: round(pickedBounds.z1 - pickedBounds.z0),
        long: round(pickedBounds.x1 - pickedBounds.x0),
        depth: round(pickedBounds.y1 - pickedBounds.y0),
      },
      sliced: sliced ? { short: round(sliced[0]), long: round(sliced[1]) } : null,
    },
    default: {
      bounds: defaultBounds,
      opening: {
        short: round(defaultBounds.z1 - defaultBounds.z0),
        long: round(defaultBounds.x1 - defaultBounds.x0),
        depth: round(defaultBounds.y1 - defaultBounds.y0),
      },
    },
    surfaces,
  };
}

function buildConnectorSpec({ id, sku, label, poles, stacked = false, wago, wallThickness, guidance, hosts }) {
  return {
    material: id,
    sku,
    model: `reference/wago-221/wago-221-${sku}.step`,
    units: "mm",
    wallThickness,
    part: {
      label,
      poles,
      stacked,
      bounds: {
        x0: round(-wago.width / 2),
        x1: round(wago.width / 2),
        y0: round(-wago.depth / 2),
        y1: round(wago.depth / 2),
        z0: 0,
        z1: round(wago.height),
      },
      size: {
        short: round(wago.height),
        long: round(wago.width),
        depth: round(wago.depth),
        inserted: round(wago.depth / 2 + (hosts[0]?.mouthY ?? 0)),
      },
    },
    guidance,
    hosts,
  };
}

export function readMaterialFits(hardwareDir) {
  const repoRoot = path.resolve(hardwareDir, "..");
  const scalarsPath = path.join(repoRoot, "tools/hsm/shared-data/catalog/scalars.json");
  const junctionsRsPath = path.join(hardwareDir, "printed-parts/enclosure/enclosure/numbers/junctions.rs");
  const shellRsPath = path.join(hardwareDir, "printed-parts/enclosure/enclosure/numbers/shell.rs");
  const junctionsJsonPath = path.join(hardwareDir, "manifold-layout/junctions.json");
  const lidNumbersPath = path.join(hardwareDir, "printed-parts/cold-core/foam-cap/foam-cap.numbers.json");
  const evidencePath = path.join(hardwareDir, "reference/wago-221/replica-evidence.json");
  const ledgerFitsPath = path.join(hardwareDir, "ledger/fitted-clearances.json");
  const lidToolpathsPath = path.join(
    hardwareDir,
    "printed-parts/cold-core/foam-cap/prints/2026-11-28-top-loading-wagos-mark1/valve-and-wago-toolpaths.json",
  );

  for (const required of [scalarsPath, junctionsRsPath, shellRsPath, junctionsJsonPath]) {
    if (!fs.existsSync(required)) return {};
  }

  const fits = readJson(scalarsPath).fits;
  const guidance = {
    slip: fits.slip,
    slidingExtra: fits.sliding_extra,
    running: round(fits.slip + fits.sliding_extra),
    supportedSurface: fits.supported_surface,
    layerTransition: fits.layer_transition,
  };

  const junctionsSource = readText(junctionsRsPath);
  const wagoBySku = {
    "413": parseWagoConst(junctionsSource, "WAGO_413"),
    "415": parseWagoConst(junctionsSource, "WAGO_415"),
    "420": parseWagoConst(junctionsSource, "WAGO_420"),
  };
  const evidence = optionalJson(evidencePath);
  for (const sku of Object.keys(wagoBySku)) {
    const env = evidence?.preserved_envelopes?.[sku];
    if (Array.isArray(env) && env.length === 3) {
      wagoBySku[sku].width = env[0];
      wagoBySku[sku].depth = env[1];
      wagoBySku[sku].height = env[2];
    }
  }

  const wallThickness = parseRustScalar(readText(shellRsPath), "WAGO_WELL_WALL");
  const junctionsDoc = readJson(junctionsJsonPath);
  const stopClearance = junctionsDoc.well_fit_mm ?? guidance.slip;
  const frontTopFeatures = optionalJson(path.join(hardwareDir, "printed-parts/enclosure/enclosure/enclosure-front-top.print-features.json"));
  const frontPocketMouthY = (j) => {
    const region = (frontTopFeatures?.removable_support_stock || []).find(
      (r) => r.shape === "pocket_floor_tree" && r.name.startsWith(j.name + " "),
    );
    if (!region?.bounds_source_mm) return j.mouth_mm ?? 0;
    const [x0, x1] = region.bounds_source_mm;
    const mouthX = region.mouth_direction_source?.[0] < 0 ? x0 : x1;
    // Mouth plane coordinate in connector local Y (positive along mouth direction).
    return round((mouthX - j.translation_mm[0]) * (region.mouth_direction_source?.[0] || 1));
  };
  const accepted = optionalJson(ledgerFitsPath)?.wago_trials?.accepted || {};
  const slicedFor = (sku) => {
    const measured = accepted[sku]?.sliced_mm;
    return Array.isArray(measured) && measured.length === 2 ? measured : null;
  };

  const lidDoc = optionalJson(lidNumbersPath);
  const lidWells = (lidDoc?.wells || []).filter((w) => w.pose?.size === "413");
  const lidMeasured = optionalJson(lidToolpathsPath)?.cold_core_lid_Mark1?.upright_WAGO_wells?.[0]?.emitted_aperture_xy_mm;
  const lidSliced = Array.isArray(lidMeasured) && lidMeasured.length === 2
    ? [Math.min(lidMeasured[0][0], lidMeasured[1][0]), Math.max(lidMeasured[0][0], lidMeasured[1][0])]
    : null;

  const result = {};

  // HSM-0050: WAGO 221-413 (3-way) in Back top (6 horizontal ceiling-down wells) and Cold-core lid (4 upright wells).
  const backTop413 = junctionsDoc.junctions.filter((j) => j.size === "413" && j.host === "back-top");
  const hosts413 = [];
  if (backTop413.length > 0) {
    hosts413.push(buildWagoHost({
      id: "back-top",
      material: "HSM-0081",
      label: "Back top",
      materialName: "PET-GF",
      count: backTop413.length,
      wago: wagoBySku["413"],
      stopClearance,
      mouthY: backTop413[0].mouth_mm ?? 0,
      // Back-top prints ceiling down and retains the one-sided supported-roof center shift (+0.25 on +X roof).
      roofRelief: guidance.supportedSurface,
      hasSupportedRoof: true,
      printUpAxis: "+x",
      assemblyRotation: preferredRotation(backTop413),
      sliced: slicedFor("413"),
      guidance,
    }));
  }
  if (lidWells.length > 0) {
    hosts413.push(buildWagoHost({
      id: "cold-core-lid",
      material: "HSM-0020",
      label: "Cold-core lid",
      materialName: "PET-GF",
      count: lidWells.length,
      wago: wagoBySku["413"],
      stopClearance: guidance.slip,
      mouthY: 0,
      // Lid wells print upright, open at the top (+Y = world +Z), with no supported overhang.
      roofRelief: 0,
      hasSupportedRoof: false,
      printUpAxis: "+y",
      assemblyRotation: preferredRotation(lidWells.map((w) => w.pose)),
      sliced: lidSliced,
      guidance,
    }));
  }
  if (hosts413.length > 0) {
    result["HSM-0050"] = buildConnectorSpec({
      id: "HSM-0050",
      sku: "413",
      label: "WAGO 221-413",
      poles: 3,
      wago: wagoBySku["413"],
      wallThickness,
      guidance,
      hosts: hosts413,
    });
  }

  // HSM-0053 (221-415 5-way) and HSM-0052 (221-420 10-way) in Front top.
  for (const [id, sku, label, poles, stacked] of [
    ["HSM-0053", "415", "WAGO 221-415", 5, false],
    ["HSM-0052", "420", "WAGO 221-420", 5, true],
  ]) {
    const frontWells = junctionsDoc.junctions.filter((j) => j.size === sku && j.host === "front-top");
    if (!frontWells.length) continue;
    result[id] = buildConnectorSpec({
      id,
      sku,
      label,
      poles,
      stacked,
      wago: wagoBySku[sku],
      wallThickness,
      guidance,
      hosts: [buildWagoHost({
        id: "front-top",
        material: "HSM-0079",
        label: "Front top",
        materialName: "PET-GF",
        count: frontWells.length,
        wago: wagoBySku[sku],
        stacked,
        stopClearance,
        mouthY: frontPocketMouthY(frontWells[0]),
        roofRelief: 0,
        hasSupportedRoof: true,
        printUpAxis: "+x",
        assemblyRotation: preferredRotation(frontWells),
        sliced: slicedFor(sku),
        guidance,
      })],
    });
  }

  return result;
}
