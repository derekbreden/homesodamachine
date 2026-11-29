// Shared 3D CAD assembly loading, Hermite-coupled tube deformation, colormaps, and charts for Sim views.
import * as THREE from "three";
import { inspectionMeshes } from "../step.js";

export const clamp = (v, lo, hi) => Math.max(lo, Math.min(hi, v));
export const lerp = (a, b, t) => a + (b - a) * t;
export const smoothstep = (t) => {
  const c = clamp(t, 0, 1);
  return c * c * (3 - 2 * c);
};

// Linear interpolation through an RGB stop table: [[t, r, g, b], ...].
function ramp(t, stops, out = new THREE.Color()) {
  const u = clamp(t, 0, 1);
  for (let i = 0; i < stops.length - 1; i++) {
    const a = stops[i], b = stops[i + 1];
    if (u <= b[0] || i === stops.length - 2) {
      const f = (u - a[0]) / Math.max(1e-6, b[0] - a[0]);
      out.setRGB(lerp(a[1], b[1], f), lerp(a[2], b[2], f), lerp(a[3], b[3], f));
      return out;
    }
  }
  return out;
}

const PRESSURE_STOPS = [
  [0.00, 0.22, 0.76, 0.98], // cool cyan (vacuum / low)
  [0.32, 0.22, 0.56, 0.96], // steady blue
  [0.58, 0.96, 0.70, 0.20], // elevated amber
  [0.82, 0.96, 0.36, 0.20], // high orange-red
  [1.00, 0.95, 0.14, 0.30], // peak crimson
];

const STRESS_STOPS = [
  [0.00, 0.28, 0.36, 0.52], // unloaded PET-GF slate
  [0.25, 0.18, 0.64, 0.78], // low load teal
  [0.55, 0.30, 0.80, 0.48], // safe green
  [0.80, 0.98, 0.74, 0.18], // approaching limit amber
  [1.00, 0.96, 0.22, 0.24], // at/over allowable crimson
];

const TEMP_STOPS = [
  [0.00, 0.18, 0.76, 0.98], // 2 °C cold soda cyan
  [0.35, 0.28, 0.54, 0.96], // cool blue
  [0.65, 0.92, 0.74, 0.32], // mild warm amber
  [1.00, 0.94, 0.34, 0.24], // warm room/tap coral
];

export function pressureColor(psi, minPsi = 0, maxPsi = 180, out = new THREE.Color()) {
  return ramp((psi - minPsi) / Math.max(1e-6, maxPsi - minPsi), PRESSURE_STOPS, out);
}

export function stressColor(utilization, out = new THREE.Color()) {
  return ramp(utilization, STRESS_STOPS, out);
}

export function tempColor(tempC, minC = 1, maxC = 26, out = new THREE.Color()) {
  return ramp((tempC - minC) / Math.max(1e-6, maxC - minC), TEMP_STOPS, out);
}

export function dewMarginColor(marginC, out = new THREE.Color()) {
  if (marginC < 0) {
    const f = clamp(-marginC / 8, 0, 1);
    return out.setRGB(lerp(0.22, 0.04, f), lerp(0.86, 0.96, f), lerp(0.98, 1.00, f));
  }
  if (marginC < 2.5) {
    const f = marginC / 2.5;
    return out.setRGB(lerp(0.98, 0.42, f), lerp(0.76, 0.49, f), lerp(0.22, 0.62, f));
  }
  const f = clamp((marginC - 2.5) / 8, 0, 1);
  return out.setRGB(lerp(0.42, 0.31, f), lerp(0.49, 0.39, f), lerp(0.62, 0.54, f));
}

// Convert decoded mesh entries from inspectionMeshes() into Three.js meshes with authentic or custom materials.
function buildEntries(raw, {
  vertexColors = false,
  preserveColor = false,
  opacity = 1,
  color = 0x8ea4c8,
  roughness = 0.55,
  metalness = 0.14,
  wireframe = false,
  keepBase = false,
  transform = null,
  clippingPlanes = null,
  emissive = 0x000000,
  emissiveIntensity = 0,
} = {}) {
  const group = new THREE.Group();
  const entries = [];
  const box = new THREE.Box3();
  for (const part of raw) {
    const posSrc = part.attributes?.position?.array;
    const nrmSrc = part.attributes?.normal?.array;
    if (!posSrc || !posSrc.length) continue;
    const pos = new Float32Array(posSrc.length);
    if (transform) {
      const { rot, pos: tr } = transform;
      for (let i = 0; i < posSrc.length; i += 3) {
        const x = posSrc[i], y = posSrc[i + 1], z = posSrc[i + 2];
        pos[i] = rot[0][0] * x + rot[0][1] * y + rot[0][2] * z + tr[0];
        pos[i + 1] = rot[1][0] * x + rot[1][1] * y + rot[1][2] * z + tr[1];
        pos[i + 2] = rot[2][0] * x + rot[2][1] * y + rot[2][2] * z + tr[2];
      }
    } else {
      pos.set(posSrc);
    }
    const geo = new THREE.BufferGeometry();
    geo.setAttribute("position", new THREE.BufferAttribute(pos, 3));
    if (nrmSrc && nrmSrc.length === posSrc.length) {
      const nrm = new Float32Array(nrmSrc.length);
      if (transform) {
        const { rot } = transform;
        for (let i = 0; i < nrmSrc.length; i += 3) {
          const x = nrmSrc[i], y = nrmSrc[i + 1], z = nrmSrc[i + 2];
          nrm[i] = rot[0][0] * x + rot[0][1] * y + rot[0][2] * z;
          nrm[i + 1] = rot[1][0] * x + rot[1][1] * y + rot[1][2] * z;
          nrm[i + 2] = rot[2][0] * x + rot[2][1] * y + rot[2][2] * z;
        }
      } else {
        nrm.set(nrmSrc);
      }
      geo.setAttribute("normal", new THREE.BufferAttribute(nrm, 3));
    } else {
      geo.computeVertexNormals();
    }
    if (part.index?.array) geo.setIndex(new THREE.BufferAttribute(new Uint32Array(part.index.array), 1));
    geo.computeBoundingBox();
    if (geo.boundingBox) box.union(geo.boundingBox);

    const meshColor = preserveColor && Array.isArray(part.color) && part.color.length >= 3
      ? new THREE.Color().setRGB(part.color[0], part.color[1], part.color[2], THREE.LinearSRGBColorSpace)
      : new THREE.Color(color);

    // Lift near-black PET-GF slightly so surface detail reads clearly under blueprint lighting
    if (preserveColor && meshColor.r < 0.08 && meshColor.g < 0.08 && meshColor.b < 0.09) {
      meshColor.setRGB(0.20, 0.24, 0.30);
    }

    let colors = null;
    if (vertexColors) {
      colors = new Float32Array(pos.length);
      for (let i = 0; i < pos.length; i += 3) {
        colors[i] = meshColor.r; colors[i + 1] = meshColor.g; colors[i + 2] = meshColor.b;
      }
      geo.setAttribute("color", new THREE.BufferAttribute(colors, 3));
    }

    const mat = new THREE.MeshStandardMaterial({
      color: vertexColors ? 0xffffff : meshColor,
      vertexColors,
      roughness,
      metalness,
      wireframe,
      emissive,
      emissiveIntensity,
      transparent: opacity < 1,
      opacity,
      side: THREE.DoubleSide,
      depthWrite: opacity >= 0.99,
      clippingPlanes: clippingPlanes || [],
      clipShadows: true,
    });
    const mesh = new THREE.Mesh(geo, mat);
    mesh.name = part.name || "";
    group.add(mesh);
    entries.push({
      name: part.name || "",
      mesh,
      geo,
      mat,
      pos,
      base: keepBase ? new Float32Array(pos) : null,
      colors,
    });
  }
  const center = box.isEmpty() ? new THREE.Vector3() : box.getCenter(new THREE.Vector3());
  return { group, entries, box, center };
}

export async function loadCadMeshes(file, signal, opts = {}) {
  const raw = await inspectionMeshes(file, signal);
  signal?.throwIfAborted();
  return buildEntries(raw, opts);
}

// Selectively load named components from a v4 assembly manifest (enclosure-assembly / cold-core-assembly) in parallel.
export async function loadAssemblyParts(assemblyFile, partSpecs, signal) {
  const loaded = await Promise.all(partSpecs.map(async (spec) => {
    const query = `${assemblyFile}?component=${encodeURIComponent(spec.name)}`;
    const raw = await inspectionMeshes(query, signal);
    signal?.throwIfAborted();
    return [spec.key || spec.name, buildEntries(raw, { preserveColor: true, ...spec })];
  }));
  return Object.fromEntries(loaded);
}

// Clamped Hermite-beam coupling for a REAL published CAD tube mesh between two moving ports.
// Guarantees 0.000 mm end-gap and tangent continuity at both fittings while smoothly flexing the middle
// and painting a continuous field (e.g., MOC pressure wave or thermal gradient) along arc-length s in [0, 1].
export function bindCoupledTube(entries, waypoints) {
  const pts = waypoints.map((p) => new THREE.Vector3(p[0], p[1], p[2]));
  const cumLen = [0];
  for (let i = 1; i < pts.length; i++) cumLen.push(cumLen[i - 1] + pts[i - 1].distanceTo(pts[i]));
  const totalLen = Math.max(1e-6, cumLen[cumLen.length - 1]);
  const segVecs = [];
  for (let i = 1; i < pts.length; i++) segVecs.push(pts[i].clone().sub(pts[i - 1]));

  const bound = entries.map((e) => {
    const base = e.base;
    const n = base.length / 3;
    const sArr = new Float32Array(n);
    const v = new THREE.Vector3();
    const proj = new THREE.Vector3();
    for (let i = 0; i < n; i++) {
      v.set(base[i * 3], base[i * 3 + 1], base[i * 3 + 2]);
      let bestDist2 = Infinity, bestS = 0;
      for (let k = 0; k < segVecs.length; k++) {
        const sv = segVecs[k];
        const l2 = sv.lengthSq();
        const t = l2 > 1e-8 ? clamp(v.clone().sub(pts[k]).dot(sv) / l2, 0, 1) : 0;
        proj.copy(pts[k]).addScaledVector(sv, t);
        const d2 = v.distanceToSquared(proj);
        if (d2 < bestDist2) {
          bestDist2 = d2;
          bestS = (cumLen[k] + t * Math.sqrt(l2)) / totalLen;
        }
      }
      sArr[i] = bestS;
    }
    return { e, sArr };
  });

  const tmpColor = new THREE.Color();
  return {
    update(dStart, dEnd, colorAtS, bowVec = null) {
      const sx = dStart.x, sy = dStart.y, sz = dStart.z;
      const ex = dEnd.x, ey = dEnd.y, ez = dEnd.z;
      const bx = bowVec ? bowVec.x : 0, by = bowVec ? bowVec.y : 0, bz = bowVec ? bowVec.z : 0;
      for (const { e, sArr } of bound) {
        const base = e.base, pos = e.pos, col = e.colors;
        for (let i = 0; i < sArr.length; i++) {
          const s = sArr[i];
          const s2 = s * s, s3 = s2 * s;
          // Hermite clamped basis: zero slope at both ends so the tube stays flush in both collets
          const h01 = 3 * s2 - 2 * s3;
          const h00 = 1 - h01;
          const bow = 16 * s2 * (1 - s) * (1 - s);
          const idx = i * 3;
          pos[idx] = base[idx] + h00 * sx + h01 * ex + bow * bx;
          pos[idx + 1] = base[idx + 1] + h00 * sy + h01 * ey + bow * by;
          pos[idx + 2] = base[idx + 2] + h00 * sz + h01 * ez + bow * bz;
          if (col && colorAtS) {
            colorAtS(s, tmpColor);
            col[idx] = tmpColor.r; col[idx + 1] = tmpColor.g; col[idx + 2] = tmpColor.b;
          }
        }
        e.geo.attributes.position.needsUpdate = true;
        if (col && colorAtS) e.geo.attributes.color.needsUpdate = true;
      }
    },
  };
}

export function makeTubeMesh(points, radius, material, tubularSegments = 48, radialSegments = 12) {
  const curve = new THREE.CatmullRomCurve3(points.map((p) => new THREE.Vector3(p[0], p[1], p[2])));
  const geo = new THREE.TubeGeometry(curve, tubularSegments, radius, radialSegments, false);
  return new THREE.Mesh(geo, material);
}

// Realistic helical compression spring along +Z from z=0..height
export function makeHelixSpring(radius, height, turns, wireRadius, color = 0xdbeafe) {
  const pts = [];
  const samples = Math.max(48, Math.round(turns * 18));
  for (let i = 0; i <= samples; i++) {
    const u = i / samples;
    const ang = u * turns * Math.PI * 2;
    pts.push(new THREE.Vector3(Math.cos(ang) * radius, Math.sin(ang) * radius, u * height));
  }
  const geo = new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts), samples, wireRadius, 8, false);
  const mat = new THREE.MeshStandardMaterial({ color, metalness: 0.85, roughness: 0.25 });
  return new THREE.Mesh(geo, mat);
}

export function makeForceArrow(color = 0xff9152) {
  const group = new THREE.Group();
  const mat = new THREE.MeshStandardMaterial({ color, emissive: color, emissiveIntensity: 0.35, roughness: 0.35 });
  const shaft = new THREE.Mesh(new THREE.CylinderGeometry(1.1, 1.1, 1, 12), mat);
  shaft.position.y = 0.5;
  const head = new THREE.Mesh(new THREE.ConeGeometry(3.0, 7.5, 14), mat);
  head.position.y = 1;
  group.add(shaft, head);
  return {
    group,
    set(origin, dirVec, length) {
      const len = Math.max(0.01, length);
      group.visible = length > 1.5;
      group.position.copy(origin);
      const dir = dirVec.clone().normalize();
      group.quaternion.setFromUnitVectors(new THREE.Vector3(0, 1, 0), dir);
      const shaftLen = Math.max(0.5, len - 7.5);
      shaft.scale.set(1, shaftLen, 1);
      shaft.position.y = shaftLen / 2;
      head.position.y = shaftLen + 3.75;
    },
  };
}

export function disposeObject3D(root) {
  if (!root) return;
  root.traverse((obj) => {
    if (obj.geometry) obj.geometry.dispose();
    if (obj.material) {
      if (Array.isArray(obj.material)) obj.material.forEach((m) => m.dispose());
      else obj.material.dispose();
    }
  });
}

// Crisp multi-series sparkline chart with threshold guides and active playhead.
const SVG_NS = "http://www.w3.org/2000/svg";
function svgNode(tag, attrs = {}, text) {
  const n = document.createElementNS(SVG_NS, tag);
  for (const [k, v] of Object.entries(attrs)) n.setAttribute(k, String(v));
  if (text !== undefined) n.textContent = text;
  return n;
}

export function renderChartSvg(svg, chart, progress) {
  svg.replaceChildren();
  if (!chart || !chart.series?.length) return;
  const W = 320, H = 112;
  const padL = 36, padR = 8, padT = 8, padB = 18;
  const pw = W - padL - padR, ph = H - padT - padB;
  const xMin = chart.xMin ?? 0, xMax = chart.xMax ?? 1;
  const yMin = chart.yMin ?? 0, yMax = chart.yMax ?? 100;
  const sx = (x) => padL + ((x - xMin) / Math.max(1e-9, xMax - xMin)) * pw;
  const sy = (y) => padT + (1 - (y - yMin) / Math.max(1e-9, yMax - yMin)) * ph;

  for (let i = 0; i <= 2; i++) {
    const f = i / 2;
    const yv = lerp(yMin, yMax, f);
    const yp = sy(yv);
    svg.append(svgNode("line", { x1: padL, y1: yp, x2: W - padR, y2: yp, stroke: "#3b5288", "stroke-width": 0.7, opacity: 0.55 }));
    const label = Math.abs(yv) >= 100 ? Math.round(yv) : Number(yv.toFixed(1));
    svg.append(svgNode("text", { x: padL - 5, y: yp + 3, fill: "#9eb7ee", "font-size": 8.5, "font-family": "ui-monospace, monospace", "text-anchor": "end" }, `${label}`));
  }

  for (const guide of chart.guides || []) {
    if (guide.y < yMin || guide.y > yMax) continue;
    const yp = sy(guide.y);
    svg.append(svgNode("line", {
      x1: padL, y1: yp, x2: W - padR, y2: yp,
      stroke: guide.color || "#f87171", "stroke-width": 1, "stroke-dasharray": "3 3", opacity: 0.85,
    }));
    svg.append(svgNode("text", {
      x: W - padR - 2, y: yp - 3, fill: guide.color || "#fca5a5",
      "font-size": 8, "font-family": "ui-monospace, monospace", "text-anchor": "end",
    }, guide.label));
  }

  for (const s of chart.series) {
    const pts = s.points;
    if (!pts || pts.length < 2) continue;
    const d = pts.map(([x, y], idx) => `${idx === 0 ? "M" : "L"}${sx(x).toFixed(1)},${sy(clamp(y, yMin, yMax)).toFixed(1)}`).join(" ");
    svg.append(svgNode("path", {
      d, fill: "none", stroke: s.color, "stroke-width": s.width || 1.8,
      "stroke-dasharray": s.dash || "", "stroke-linejoin": "round", "stroke-linecap": "round",
    }));
  }

  svg.append(svgNode("text", { x: padL, y: H - 4, fill: "#9eb7ee", "font-size": 8, "font-family": "ui-monospace, monospace" }, chart.xStartLabel ?? `${xMin}`));
  svg.append(svgNode("text", { x: W - padR, y: H - 4, fill: "#9eb7ee", "font-size": 8, "font-family": "ui-monospace, monospace", "text-anchor": "end" }, chart.xEndLabel ?? `${xMax}`));

  const cx = padL + clamp(progress, 0, 1) * pw;
  svg.append(svgNode("line", { x1: cx, y1: padT, x2: cx, y2: padT + ph, stroke: "#ff9152", "stroke-width": 1.4 }));
  svg.append(svgNode("circle", { cx, cy: padT, r: 2.8, fill: "#ff9152" }));
}
