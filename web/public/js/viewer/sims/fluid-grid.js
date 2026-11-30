// Real CAD-heightfield rasterizer, monotonic 2D shallow-water solver, and crisp 3D fluid surface.
// Samples exact published .step.mesh triangles on load so geometry changes update flow automatically.
import * as THREE from "three";
import { clamp, lerp } from "./common.js";

const G_MM_S2 = 9810; // gravitational acceleration in mm/s²

/**
 * Rasterize upward-facing triangles of loaded CAD mesh entries into a 2D elevation heightfield.
 * Optional `troughBelowZ` uses 2x2 sub-cell sampling inside recessed channels (z < troughBelowZ)
 * so narrow 1.1-1.5 mm V-trough apexes never alias into false grid dams while raised berms and
 * dry-island dams stay strictly intact.
 */
export function rasterizeTopSurface(entries, {
  x0, x1, y0, y1,
  nx, ny,
  zMin = -100,
  zMax = 500,
  minNz = 0.18,
  troughBelowZ = null,
  ridgeAboveZ = null,
}) {
  const n = nx * ny;
  const zBed = new Float32Array(n).fill(-Infinity);
  const zTrough = troughBelowZ !== null ? new Float32Array(n).fill(Infinity) : null;
  const solid = new Uint8Array(n);
  const dx = (x1 - x0) / (nx - 1);
  const dy = (y1 - y0) / (ny - 1);
  const invDx = 1 / dx;
  const invDy = 1 / dy;
  const cellArea = dx * dy;

  // 9-point sub-sample offsets for narrow trough floors OR narrow circular raised collars
  const subOffs = (troughBelowZ !== null || ridgeAboveZ !== null)
    ? [
        [0, 0],
        [-0.34 * dx, 0], [0.34 * dx, 0], [0, -0.34 * dy], [0, 0.34 * dy],
        [-0.34 * dx, -0.34 * dy], [0.34 * dx, -0.34 * dy], [-0.34 * dx, 0.34 * dy], [0.34 * dx, 0.34 * dy],
      ]
    : [[0, 0]];

  for (const entry of entries) {
    const geo = entry.geo;
    const pos = geo.attributes.position;
    if (!pos) continue;
    const idxAttr = geo.index;
    const triCount = idxAttr ? (idxAttr.count / 3) | 0 : (pos.count / 3) | 0;

    for (let t = 0; t < triCount; t++) {
      const i0 = idxAttr ? idxAttr.getX(t * 3) : t * 3;
      const i1 = idxAttr ? idxAttr.getX(t * 3 + 1) : t * 3 + 1;
      const i2 = idxAttr ? idxAttr.getX(t * 3 + 2) : t * 3 + 2;

      const ax = pos.getX(i0), ay = pos.getY(i0), az = pos.getZ(i0);
      const bx = pos.getX(i1), by = pos.getY(i1), bz = pos.getZ(i1);
      const cx = pos.getX(i2), cy = pos.getY(i2), cz = pos.getZ(i2);

      const triMinZ = az < bz ? (az < cz ? az : cz) : (bz < cz ? bz : cz);
      const triMaxZ = az > bz ? (az > cz ? az : cz) : (bz > cz ? bz : cz);
      if (triMaxZ < zMin || triMinZ > zMax) continue;

      const minX = ax < bx ? (ax < cx ? ax : cx) : (bx < cx ? bx : cx);
      const maxX = ax > bx ? (ax > cx ? ax : cx) : (bx > cx ? bx : cx);
      if (maxX < x0 - 0.5 * dx || minX > x1 + 0.5 * dx) continue;

      const minY = ay < by ? (ay < cy ? ay : cy) : (by < cy ? by : cy);
      const maxY = ay > by ? (ay > cy ? ay : cy) : (by > cy ? by : cy);
      if (maxY < y0 - 0.5 * dy || minY > y1 + 0.5 * dy) continue;

      const e1x = bx - ax, e1y = by - ay, e1z = bz - az;
      const e2x = cx - ax, e2y = cy - ay, e2z = cz - az;
      const nxT = e1y * e2z - e1z * e2y;
      const nyT = e1z * e2x - e1x * e2z;
      const nzT = e1x * e2y - e1y * e2x;
      const len = Math.hypot(nxT, nyT, nzT);
      if (len < 1e-9 || nzT / len < minNz) continue;

      const det = e1x * e2y - e1y * e2x;
      if (Math.abs(det) < 1e-8) continue;
      const invDet = 1 / det;

      const gx0 = Math.max(0, Math.floor((minX - x0) * invDx - 0.35));
      const gx1 = Math.min(nx - 1, Math.ceil((maxX - x0) * invDx + 0.35));
      const gy0 = Math.max(0, Math.floor((minY - y0) * invDy - 0.35));
      const gy1 = Math.min(ny - 1, Math.ceil((maxY - y0) * invDy + 0.35));

      for (let gy = gy0; gy <= gy1; gy++) {
        const baseY = y0 + gy * dy;
        const rowOff = gy * nx;
        for (let gx = gx0; gx <= gx1; gx++) {
          const baseX = x0 + gx * dx;
          const k = rowOff + gx;

          // Center sample establishes primary solid/deck/berm elevation
          const dx0 = baseX - ax;
          const dy0 = baseY - ay;
          const u0 = (dx0 * e2y - dy0 * e2x) * invDet;
          if (u0 >= -1e-4 && u0 <= 1.0001) {
            const v0 = (e1x * dy0 - e1y * dx0) * invDet;
            if (v0 >= -1e-4 && u0 + v0 <= 1.0001) {
              const z = az + u0 * e1z + v0 * e2z;
              if (z >= zMin && z <= zMax && z > zBed[k]) {
                zBed[k] = z;
                solid[k] = 1;
              }
            }
          }

          // Sub-samples capture narrow V-trough floors below troughBelowZ without breaching dams,
          // or narrow raised rims/collars above ridgeAboveZ without 1-cell rasterization gaps
          if (zTrough !== null && triMinZ < troughBelowZ) {
            for (let s = 0; s < subOffs.length; s++) {
              const dxS = baseX + subOffs[s][0] - ax;
              const dyS = baseY + subOffs[s][1] - ay;
              const u = (dxS * e2y - dyS * e2x) * invDet;
              if (u < -1e-4 || u > 1.0001) continue;
              const v = (e1x * dyS - e1y * dxS) * invDet;
              if (v < -1e-4 || u + v > 1.0001) continue;
              const z = az + u * e1z + v * e2z;
              if (z >= zMin && z < troughBelowZ && z < zTrough[k]) {
                zTrough[k] = z;
              }
            }
          }
          if (ridgeAboveZ !== null && triMaxZ >= ridgeAboveZ) {
            for (let s = 1; s < subOffs.length; s++) {
              const dxS = baseX + subOffs[s][0] - ax;
              const dyS = baseY + subOffs[s][1] - ay;
              const u = (dxS * e2y - dyS * e2x) * invDet;
              if (u < -1e-4 || u > 1.0001) continue;
              const v = (e1x * dyS - e1y * dxS) * invDet;
              if (v < -1e-4 || u + v > 1.0001) continue;
              const z = az + u * e1z + v * e2z;
              if (z >= ridgeAboveZ && z <= zMax && z > zBed[k]) {
                zBed[k] = z;
                solid[k] = 1;
              }
            }
          }
        }
      }
    }
  }

  // Apply narrow-trough preservation only where the cell center itself is already inside a recessed
  // cut (zBed < troughBelowZ + 0.05), never lowering proud deck dams or raised PCB berm crests.
  if (zTrough !== null) {
    for (let k = 0; k < n; k++) {
      if (solid[k] && zBed[k] < troughBelowZ + 0.05 && zTrough[k] < zBed[k]) {
        zBed[k] = zTrough[k];
      }
    }
  }

  // Seal isolated 1-cell triangle-edge seam pinholes without closing real bores (bores span >= 3 cells)
  const fillZ = new Float32Array(zBed);
  const fillS = new Uint8Array(solid);
  for (let gy = 1; gy < ny - 1; gy++) {
    for (let gx = 1; gx < nx - 1; gx++) {
      const k = gy * nx + gx;
      if (solid[k]) continue;
      const kl = k - 1, kr = k + 1, kd = k - nx, ku = k + nx;
      if (solid[kl] && solid[kr] && solid[kd] && solid[ku]) {
        const zl = zBed[kl], zr = zBed[kr], zd = zBed[kd], zu = zBed[ku];
        if (Math.max(zl, zr, zd, zu) - Math.min(zl, zr, zd, zu) < 2.2) {
          fillZ[k] = 0.25 * (zl + zr + zd + zu);
          fillS[k] = 1;
        }
      }
    }
  }
  zBed.set(fillZ);
  solid.set(fillS);

  return {
    nx, ny, n, x0, x1, y0, y1, dx, dy, cellArea,
    zBed, solid,
    xAt: (gx) => x0 + gx * dx,
    yAt: (gy) => y0 + gy * dy,
    idx: (gx, gy) => gy * nx + gx,
    toGridX: (x) => clamp(Math.round((x - x0) * invDx), 0, nx - 1),
    toGridY: (y) => clamp(Math.round((y - y0) * invDy), 0, ny - 1),
    sampleZ(x, y) {
      const gx = clamp(Math.round((x - x0) * invDx), 0, nx - 1);
      const gy = clamp(Math.round((y - y0) * invDy), 0, ny - 1);
      const k = gy * nx + gx;
      return solid[k] ? zBed[k] : -Infinity;
    },
  };
}

// 8-neighbor isotropic finite-volume offsets (cardinal weight 1/3, diagonal weight 1/6)
const NBR_DX = [1, -1, 0, 0, 1, -1, 1, -1];
const NBR_DY = [0, 0, 1, -1, 1, 1, -1, -1];
const NBR_W = [1 / 3, 1 / 3, 1 / 3, 1 / 3, 1 / 6, 1 / 6, 1 / 6, 1 / 6];

/**
 * Staggered MAC-grid local-inertial 2D shallow-water solver (Bates et al. 2010) on a rasterized
 * CAD heightfield. Solves true Saint-Venant momentum + continuity with implicit Nusselt laminar
 * drag (3*nu/h^2) + Manning turbulent drag (g*n^2*|q|/h^(7/3)), thin-film capillary retention,
 * critical weir outflow, exact mass conservation, and arbitrary cabinet roll/pitch tilt.
 */
export function solveShallowWater(grid, {
  durationSec = 24,
  nFrames = 64,
  sources = [],
  rollDeg = 0,
  pitchDeg = 0,
  nuMm2s = 1.0,
  pinningMm = 0.12,
  manningN = 0.013,
  maxEncodeMm = 8.0,
  boundaryWallMask = null,
  classifyOutflow = null,
  measureFrame = null,
}) {
  const { nx, ny, n, x0, y0, dx, dy, cellArea, zBed, solid } = grid;
  const invDx = 1 / dx;
  const invDy = 1 / dy;
  const invArea = 1 / cellArea;

  // Sign convention: rollDeg > 0 => East (+X) lower; pitchDeg < 0 => Front (-Y) lower
  const sx = Math.sin((rollDeg * Math.PI) / 180);
  const sy = Math.sin((pitchDeg * Math.PI) / 180);
  const xMid = 0.5 * (grid.x0 + grid.x1);
  const yMid = 0.5 * (grid.y0 + grid.y1);

  const zEff = new Float32Array(n);
  for (let gy = 0; gy < ny; gy++) {
    const y = y0 + gy * dy - yMid;
    const row = gy * nx;
    for (let gx = 0; gx < nx; gx++) {
      const k = row + gx;
      zEff[k] = solid[k] ? zBed[k] - (x0 + gx * dx - xMid) * sx - y * sy : -Infinity;
    }
  }

  // Outflow bin classification for non-solid cells
  const binNames = [];
  const binIndexMap = new Map();
  const getBinIdx = (name) => {
    if (!binIndexMap.has(name)) {
      binIndexMap.set(name, binNames.length);
      binNames.push(name);
    }
    return binIndexMap.get(name);
  };
  const outBin = new Int16Array(n).fill(-1);
  for (let gy = 0; gy < ny; gy++) {
    const y = y0 + gy * dy;
    const row = gy * nx;
    for (let gx = 0; gx < nx; gx++) {
      const k = row + gx;
      if (!solid[k] && !(boundaryWallMask && boundaryWallMask[k])) {
        const name = classifyOutflow ? classifyOutflow(gx, gy, x0 + gx * dx, y) : "outflow";
        outBin[k] = getBinIdx(name);
      }
    }
  }
  const edgeOutBin = (gx, gy) => {
    const cx = clamp(gx, 0, nx - 1), cy = clamp(gy, 0, ny - 1);
    const name = classifyOutflow ? classifyOutflow(gx, gy, x0 + cx * dx, y0 + cy * dy) : "outflow";
    return getBinIdx(name);
  };

  // Precompute border exit bin indices once
  const leftBorderBin = new Int16Array(ny);
  const rightBorderBin = new Int16Array(ny);
  for (let gy = 0; gy < ny; gy++) {
    leftBorderBin[gy] = edgeOutBin(-1, gy);
    rightBorderBin[gy] = edgeOutBin(nx, gy);
  }
  const botBorderBin = new Int16Array(nx);
  const topBorderBin = new Int16Array(nx);
  for (let gx = 0; gx < nx; gx++) {
    botBorderBin[gx] = edgeOutBin(gx, -1);
    topBorderBin[gx] = edgeOutBin(gx, ny);
  }

  // Compile source disks on solid cells and initialize active wet bounding box
  let wx0 = nx - 1, wx1 = 0, wy0 = ny - 1, wy1 = 0;
  const compiledSources = sources.map((src) => {
    const r = Math.max(src.radiusMm || 3.0, 1.1 * Math.max(dx, dy));
    const r2 = r * r;
    const cells = [];
    for (let gy = 0; gy < ny; gy++) {
      const yy = y0 + gy * dy - src.y;
      if (yy * yy > r2) continue;
      for (let gx = 0; gx < nx; gx++) {
        const xx = x0 + gx * dx - src.x;
        const k = gy * nx + gx;
        if (solid[k] && xx * xx + yy * yy <= r2) {
          cells.push(k);
          if (gx < wx0) wx0 = gx;
          if (gx > wx1) wx1 = gx;
          if (gy < wy0) wy0 = gy;
          if (gy > wy1) wy1 = gy;
        }
      }
    }
    if (!cells.length) {
      let bestK = -1, bestGx = 0, bestGy = 0, bestD2 = Infinity;
      for (let gy = 0; gy < ny; gy++) {
        const yy = y0 + gy * dy - src.y;
        for (let gx = 0; gx < nx; gx++) {
          const k = gy * nx + gx;
          if (!solid[k]) continue;
          const xx = x0 + gx * dx - src.x;
          const d2 = xx * xx + yy * yy;
          if (d2 < bestD2) { bestD2 = d2; bestK = k; bestGx = gx; bestGy = gy; }
        }
      }
      if (bestK >= 0) {
        cells.push(bestK);
        wx0 = Math.min(wx0, bestGx); wx1 = Math.max(wx1, bestGx);
        wy0 = Math.min(wy0, bestGy); wy1 = Math.max(wy1, bestGy);
      }
    }
    return {
      cells,
      mm3PerSec: (src.rateMlMin || 0) * 1000 / 60,
      startSec: src.startSec ?? 0,
      endSec: src.endSec ?? Infinity,
    };
  });
  wx0 = Math.max(0, wx0 - 3); wx1 = Math.min(nx - 1, wx1 + 3);
  wy0 = Math.max(0, wy0 - 3); wy1 = Math.min(ny - 1, wy1 + 3);

  const h = new Float32Array(n);
  const eta = new Float32Array(n);
  const qx = new Float32Array(n); // unit discharge (mm²/s) across east face (k -> k+1)
  const qy = new Float32Array(n); // unit discharge (mm²/s) across north face (k -> k+nx)
  const vx = new Float32Array(n);
  const vy = new Float32Array(n);
  const outflowMm3 = new Float64Array(Math.max(16, binNames.length + 8));
  let prevOutflowMm3 = new Float64Array(outflowMm3.length);
  let injectedMm3 = 0;

  const frames = [];
  const invEncode = 255 / maxEncodeMm;
  const gN2 = 9.81 * manningN * manningN; // SI g * n^2
  const threeNu = 3 * Math.max(0.25, nuMm2s); // mm²/s
  const minDs = Math.min(dx, dy);
  const frameDt = durationSec / nFrames;

  function snapshot(tSec, dtFrame) {
    const hQuant = new Uint8Array(n);
    for (let k = 0; k < n; k++) {
      if (h[k] > 0.008) {
        const q = Math.round(h[k] * invEncode);
        hQuant[k] = q > 255 ? 255 : q;
      }
    }
    const outMl = {};
    const outRateMlMin = {};
    for (let b = 0; b < binNames.length; b++) {
      const name = binNames[b];
      outMl[name] = outflowMm3[b] * 1e-3;
      outRateMlMin[name] = dtFrame > 0 ? ((outflowMm3[b] - prevOutflowMm3[b]) * 1e-3) / (dtFrame / 60) : 0;
    }
    prevOutflowMm3 = Float64Array.from(outflowMm3);

    const injectedMl = injectedMm3 * 1e-3;
    const metrics = measureFrame
      ? measureFrame(tSec, h, vx, vy, outMl, outRateMlMin, injectedMl)
      : {};
    frames.push({
      tSec,
      hQuant,
      outMl,
      outRateMlMin,
      injectedMl,
      ...metrics,
    });
  }

  snapshot(0, 0);

  // Adaptive CFL inertial time-stepping within each output frame
  let maxH = 0.5;
  for (let frameIdx = 1; frameIdx <= nFrames; frameIdx++) {
    const tFrameEnd = frameIdx * frameDt;
    let tNow = (frameIdx - 1) * frameDt;

    while (tNow < tFrameEnd - 1e-7) {
      // Gravity wave speed c = sqrt(g * h_max); CFL = 0.62 guarantees crisp, stable propagation
      const cWave = Math.sqrt(G_MM_S2 * Math.max(0.6, maxH));
      let dt = clamp((0.62 * minDs) / cWave, 0.0018, 0.012);
      if (tNow + dt > tFrameEnd) dt = tFrameEnd - tNow;

      // 1. Source injection
      for (const src of compiledSources) {
        if (tNow < src.startSec || tNow > src.endSec || !src.cells.length || src.mm3PerSec <= 0) continue;
        const dVolTotal = src.mm3PerSec * dt;
        const dHCell = dVolTotal / (src.cells.length * cellArea);
        for (let i = 0; i < src.cells.length; i++) h[src.cells[i]] += dHCell;
        injectedMm3 += dVolTotal;
      }

      // 2. Compute eta inside active wet window
      for (let gy = wy0; gy <= wy1; gy++) {
        const row = gy * nx;
        for (let gx = wx0; gx <= wx1; gx++) {
          const k = row + gx;
          if (solid[k]) eta[k] = zEff[k] + h[k];
        }
      }

      // 3. Staggered face momentum update (Bates 2010 inertial + Nusselt laminar + Manning turbulent)
      for (let gy = wy0; gy <= wy1; gy++) {
        const row = gy * nx;
        for (let gx = wx0; gx <= wx1; gx++) {
          const k = row + gx;
          if (!solid[k]) continue;
          const hk = h[k];
          const etaK = eta[k];
          const zK = zEff[k];

          // East face (k <-> k+1)
          if (gx + 1 < nx) {
            const kr = k + 1;
            if (solid[kr]) {
              const hr = h[kr];
              if (hk <= pinningMm && hr <= pinningMm) {
                qx[k] = 0;
              } else {
                const etaR = eta[kr];
                const sill = zK > zEff[kr] ? zK : zEff[kr];
                const hFlow = (etaK > etaR ? etaK : etaR) - sill;
                const hMob = hFlow - pinningMm;
                if (hMob <= 1e-3 || (etaK > etaR && hk <= pinningMm) || (etaR > etaK && hr <= pinningMm)) {
                  qx[k] = 0;
                } else {
                  const qOld = qx[k];
                  const hM = hMob * 1e-3;
                  const gLam = threeNu / (hMob * hMob);
                  const gTurb = (gN2 * Math.abs(qOld) * 1e-6) / Math.pow(hM, 7 / 3);
                  let qNew = (qOld + G_MM_S2 * hMob * dt * (etaK - etaR) * invDx) / (1 + dt * (gLam + gTurb));
                  const qMax = 0.85 * hMob * Math.sqrt(G_MM_S2 * hMob);
                  if (qNew > qMax) qNew = qMax;
                  else if (qNew < -qMax) qNew = -qMax;
                  qx[k] = qNew;
                }
              }
            } else {
              qx[k] = 0;
            }
          }

          // North face (k <-> k+nx)
          if (gy + 1 < ny) {
            const ku = k + nx;
            if (solid[ku]) {
              const hu = h[ku];
              if (hk <= pinningMm && hu <= pinningMm) {
                qy[k] = 0;
              } else {
                const etaU = eta[ku];
                const sill = zK > zEff[ku] ? zK : zEff[ku];
                const hFlow = (etaK > etaU ? etaK : etaU) - sill;
                const hMob = hFlow - pinningMm;
                if (hMob <= 1e-3 || (etaK > etaU && hk <= pinningMm) || (etaU > etaK && hu <= pinningMm)) {
                  qy[k] = 0;
                } else {
                  const qOld = qy[k];
                  const hM = hMob * 1e-3;
                  const gLam = threeNu / (hMob * hMob);
                  const gTurb = (gN2 * Math.abs(qOld) * 1e-6) / Math.pow(hM, 7 / 3);
                  let qNew = (qOld + G_MM_S2 * hMob * dt * (etaK - etaU) * invDy) / (1 + dt * (gLam + gTurb));
                  const qMax = 0.85 * hMob * Math.sqrt(G_MM_S2 * hMob);
                  if (qNew > qMax) qNew = qMax;
                  else if (qNew < -qMax) qNew = -qMax;
                  qy[k] = qNew;
                }
              }
            } else {
              qy[k] = 0;
            }
          }
        }
      }

      // 4. Positivity-preserving flux limiter + open-edge critical weir outflow
      for (let gy = wy0; gy <= wy1; gy++) {
        const row = gy * nx;
        for (let gx = wx0; gx <= wx1; gx++) {
          const k = row + gx;
          if (!solid[k]) continue;
          const hk = h[k];
          if (hk <= 1e-5) continue;

          let outVol = 0;
          const fE = (gx + 1 < nx && solid[k + 1] && qx[k] > 0) ? qx[k] * dy * dt : 0;
          const fW = (gx > 0 && solid[k - 1] && qx[k - 1] < 0) ? -qx[k - 1] * dy * dt : 0;
          const fN = (gy + 1 < ny && solid[k + nx] && qy[k] > 0) ? qy[k] * dx * dt : 0;
          const fS = (gy > 0 && solid[k - nx] && qy[k - nx] < 0) ? -qy[k - nx] * dx * dt : 0;
          outVol = fE + fW + fN + fS;

          const maxOut = 0.88 * hk * cellArea;
          if (outVol > maxOut && outVol > 1e-9) {
            const sc = maxOut / outVol;
            if (fE > 0) qx[k] *= sc;
            if (fW > 0) qx[k - 1] *= sc;
            if (fN > 0) qy[k] *= sc;
            if (fS > 0) qy[k - nx] *= sc;
          }
        }
      }

      // 5. Continuity update + critical weir exits + expand active bounding box
      let nextMaxH = 0.3;
      let nwx0 = wx0, nwx1 = wx1, nwy0 = wy0, nwy1 = wy1;
      const weirPin = clamp(pinningMm * 0.9, 0.04, 0.32);

      for (let gy = wy0; gy <= wy1; gy++) {
        const row = gy * nx;
        for (let gx = wx0; gx <= wx1; gx++) {
          const k = row + gx;
          if (!solid[k]) continue;

          const qInX = (gx > 0 && solid[k - 1]) ? qx[k - 1] : 0;
          const qOutX = (gx + 1 < nx && solid[k + 1]) ? qx[k] : 0;
          const qInY = (gy > 0 && solid[k - nx]) ? qy[k - nx] : 0;
          const qOutY = (gy + 1 < ny && solid[k + nx]) ? qy[k] : 0;

          let nh = h[k] + dt * ((qInX - qOutX) * invDx + (qInY - qOutY) * invDy);
          if (nh < 0) nh = 0;

          // Open-edge weir discharges (non-solid neighbors that are not reflective walls)
          if (nh > weirPin) {
            let weirOut = 0;
            const hEdge = nh - weirPin;
            const qWeir = 0.58 * hEdge * Math.sqrt(G_MM_S2 * hEdge);

            const tryWeir = (binIdx, faceW) => {
              if (binIdx < 0) return;
              const v = Math.min(faceW * qWeir * dt, 0.45 * (nh - weirPin) * cellArea);
              if (v > 0) {
                nh -= v * invArea;
                weirOut += v;
                if (binIdx < outflowMm3.length) outflowMm3[binIdx] += v;
              }
            };

            if (gx + 1 >= nx) {
              if (!(boundaryWallMask && boundaryWallMask[k])) tryWeir(rightBorderBin[gy], dy);
            } else if (!solid[k + 1] && outBin[k + 1] >= 0) {
              tryWeir(outBin[k + 1], dy);
            }
            if (gx === 0) {
              if (!(boundaryWallMask && boundaryWallMask[k])) tryWeir(leftBorderBin[gy], dy);
            } else if (!solid[k - 1] && outBin[k - 1] >= 0) {
              tryWeir(outBin[k - 1], dy);
            }
            if (gy + 1 >= ny) {
              if (!(boundaryWallMask && boundaryWallMask[k])) tryWeir(topBorderBin[gx], dx);
            } else if (!solid[k + nx] && outBin[k + nx] >= 0) {
              tryWeir(outBin[k + nx], dx);
            }
            if (gy === 0) {
              if (!(boundaryWallMask && boundaryWallMask[k])) tryWeir(botBorderBin[gx], dx);
            } else if (!solid[k - nx] && outBin[k - nx] >= 0) {
              tryWeir(outBin[k - nx], dx);
            }
            if (weirOut > 0 && nh < 0) nh = 0;
          }

          h[k] = nh;
          if (nh > nextMaxH) nextMaxH = nh;
          if (nh > 0.02) {
            if (gx <= nwx0 && gx > 0) nwx0 = gx - 1;
            if (gx >= nwx1 && gx < nx - 1) nwx1 = gx + 1;
            if (gy <= nwy0 && gy > 0) nwy0 = gy - 1;
            if (gy >= nwy1 && gy < ny - 1) nwy1 = gy + 1;
          }
        }
      }

      wx0 = nwx0; wx1 = nwx1; wy0 = nwy0; wy1 = nwy1;
      maxH = nextMaxH;
      tNow += dt;
    }

    snapshot(tFrameEnd, frameDt);
  }

  return {
    frames,
    binNames,
    maxEncodeMm,
    durationSec,
    zBed,
    solid,
  };
}

/**
 * Create a smooth 3D water-surface mesh directly over a rasterized CAD heightfield.
 * Emits ONLY triangles touching at least one wet cell (zero dry-area hole artifacts) while
 * smoothly clipping shoreline edges into the real CAD surface.
 */
export function createWaterSurface(grid, {
  zLift = 0.12,
  tuckMm = 0.55,
  opacity = 0.86,
} = {}) {
  const { nx, ny, n, x0, y0, dx, dy, zBed, solid } = grid;

  let minValidZ = Infinity;
  for (let k = 0; k < n; k++) {
    if (solid[k] && zBed[k] < minValidZ) minValidZ = zBed[k];
  }
  if (!Number.isFinite(minValidZ)) minValidZ = 0;

  const positions = new Float32Array(n * 3);
  const colors = new Float32Array(n * 3);
  for (let gy = 0; gy < ny; gy++) {
    const y = y0 + gy * dy;
    const row = gy * nx;
    for (let gx = 0; gx < nx; gx++) {
      const k = row + gx;
      const p3 = k * 3;
      positions[p3] = x0 + gx * dx;
      positions[p3 + 1] = y;
      positions[p3 + 2] = (solid[k] ? zBed[k] : minValidZ - 2) - tuckMm;
      colors[p3] = 0.18; colors[p3 + 1] = 0.76; colors[p3 + 2] = 0.98;
    }
  }

  // Precompute valid candidate quads (4 solid corners without vertical cliff jumps > 5.5 mm)
  const candA = [];
  const candB = [];
  const candC = [];
  const candD = [];
  for (let gy = 0; gy < ny - 1; gy++) {
    const row = gy * nx;
    for (let gx = 0; gx < nx - 1; gx++) {
      const a = row + gx, b = a + 1, c = a + nx, d = c + 1;
      if (!solid[a] || !solid[b] || !solid[c] || !solid[d]) continue;
      const zLo = Math.min(zBed[a], zBed[b], zBed[c], zBed[d]);
      const zHi = Math.max(zBed[a], zBed[b], zBed[c], zBed[d]);
      if (zHi - zLo > 6.0) continue;
      candA.push(a); candB.push(b); candC.push(c); candD.push(d);
    }
  }
  const numQuads = candA.length;
  const qA = new Int32Array(candA);
  const qB = new Int32Array(candB);
  const qC = new Int32Array(candC);
  const qD = new Int32Array(candD);
  const idxBuf = new Uint32Array(numQuads * 6);

  const geo = new THREE.BufferGeometry();
  geo.setAttribute("position", new THREE.BufferAttribute(positions, 3));
  geo.setAttribute("color", new THREE.BufferAttribute(colors, 3));
  const idxAttr = new THREE.BufferAttribute(idxBuf, 1);
  geo.setIndex(idxAttr);
  geo.setDrawRange(0, 0);

  const mat = new THREE.MeshStandardMaterial({
    vertexColors: true,
    roughness: 0.14,
    metalness: 0.08,
    transparent: true,
    opacity,
    side: THREE.DoubleSide,
    depthWrite: false,
    polygonOffset: true,
    polygonOffsetFactor: -1,
    polygonOffsetUnits: -1,
  });

  const mesh = new THREE.Mesh(geo, mat);
  mesh.renderOrder = 3;

  function update(hQuant, maxEncodeMm, {
    syrup = false,
    dangerMask = null,
    deepWarnMm = 3.2,
  } = {}) {
    const posArr = geo.attributes.position.array;
    const colArr = geo.attributes.color.array;
    const scale = maxEncodeMm / 255;

    for (let k = 0; k < n; k++) {
      if (!solid[k]) continue;
      const p3 = k * 3;
      const hMm = hQuant[k] * scale;
      if (hMm > 0.04) {
        posArr[p3 + 2] = zBed[k] + hMm + zLift;
        const isDanger = dangerMask && dangerMask[k] && hMm > 0.16;
        if (isDanger) {
          colArr[p3] = 0.98; colArr[p3 + 1] = 0.24; colArr[p3 + 2] = 0.34;
        } else if (syrup) {
          const f = clamp(hMm / deepWarnMm, 0, 1);
          colArr[p3] = lerp(0.96, 0.84, f);
          colArr[p3 + 1] = lerp(0.70, 0.36, f);
          colArr[p3 + 2] = lerp(0.18, 0.08, f);
        } else {
          const f = clamp(hMm / deepWarnMm, 0, 1);
          if (f < 0.72) {
            const u = f / 0.72;
            colArr[p3] = lerp(0.28, 0.06, u);
            colArr[p3 + 1] = lerp(0.86, 0.56, u);
            colArr[p3 + 2] = lerp(0.99, 0.96, u);
          } else {
            const u = (f - 0.72) / 0.28;
            colArr[p3] = lerp(0.06, 0.96, u);
            colArr[p3 + 1] = lerp(0.56, 0.62, u);
            colArr[p3 + 2] = lerp(0.96, 0.18, u);
          }
        }
      } else {
        posArr[p3 + 2] = zBed[k] - tuckMm;
        // Neutral shoreline fade color matching water sheet
        colArr[p3] = syrup ? 0.92 : 0.24;
        colArr[p3 + 1] = syrup ? 0.64 : 0.82;
        colArr[p3 + 2] = syrup ? 0.18 : 0.98;
      }
    }

    // Emit ONLY quads where at least one corner is wet (zero artifacts over dry deck or holes!)
    let ptr = 0;
    for (let q = 0; q < numQuads; q++) {
      const a = qA[q], b = qB[q], c = qC[q], d = qD[q];
      if (hQuant[a] > 1 || hQuant[b] > 1 || hQuant[c] > 1 || hQuant[d] > 1) {
        idxBuf[ptr++] = a; idxBuf[ptr++] = b; idxBuf[ptr++] = d;
        idxBuf[ptr++] = a; idxBuf[ptr++] = d; idxBuf[ptr++] = c;
      }
    }
    idxAttr.needsUpdate = true;
    geo.setDrawRange(0, ptr);
    geo.attributes.position.needsUpdate = true;
    geo.attributes.color.needsUpdate = true;
    geo.computeVertexNormals();
  }

  return { mesh, geo, mat, update };
}

/**
 * Create a lightweight animated particle pool for falling drips, scupper streams, or splashes.
 */
export function createStreamDrops(count = 28, radius = 1.15, color = 0x38bdf8) {
  const geo = new THREE.SphereGeometry(radius, 8, 8);
  const mat = new THREE.MeshStandardMaterial({
    color,
    emissive: color,
    emissiveIntensity: 0.45,
    roughness: 0.2,
    transparent: true,
    opacity: 0.92,
  });
  const group = new THREE.Group();
  const drops = [];
  for (let i = 0; i < count; i++) {
    const m = new THREE.Mesh(geo, mat);
    m.visible = false;
    m.userData = { phase: i / count, jitter: ((i * 37) % 19) / 19 - 0.5 };
    group.add(m);
    drops.push(m);
  }
  return { group, drops, mat };
}
