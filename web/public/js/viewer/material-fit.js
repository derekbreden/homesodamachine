// Live 3D WAGO pocket Fit view: orients the connector and pocket in enclosure-assembly space,
// separates them by default so the empty cavity is visible, and links 3D faces to cross-sections and numbers.
import * as THREE from "three";
import { LineSegments2 } from "three/addons/lines/LineSegments2.js";
import { LineSegmentsGeometry } from "three/addons/lines/LineSegmentsGeometry.js";
import { LineMaterial } from "three/addons/lines/LineMaterial.js";
import {
  scene,
  camera,
  controls,
  renderer,
  requestCadRender,
  resetCamera,
  setExtraDepthBounds,
  fitGroundShadow,
  invalidateModelBounds,
  updateDepthRange,
} from "./scene.js";
import { state } from "./state.js";
import { materialHash, openMaterial } from "./material-nav.js";
import { isEdgePickEnabled, setEdgePickEnabled } from "./edge-picker.js";
import { isComponentPickEnabled, setComponentPickEnabled } from "./component-picker.js";
import { isXrayEnabled, setXrayEnabled } from "./xray.js";
import { areRulersEnabled, setRulersEnabled } from "./rulers.js";
import { clearHighlight } from "./part-highlight.js";
import { closePickFind } from "./pick-find.js";
import { HSM_EVENTS } from "/contracts/client-events.js";

const SVG_NS = "http://www.w3.org/2000/svg";
const COLOR_PICKED = 0xff9152;
const COLOR_DEFAULT = 0x6ce5ff;
const COLOR_STOCK = 0x162030;
const COLOR_STOCK_EDGE = 0x9ab5ec;
const COLOR_PRINT = 0xdce6ff;
const APART_AIR_GAP_MM = 15.0;

function el(tag, className, text) {
  const node = document.createElement(tag);
  if (className) node.className = className;
  if (text !== undefined) node.textContent = text;
  return node;
}

function svgEl(tag, attrs = {}, text) {
  const node = document.createElementNS(SVG_NS, tag);
  for (const [k, v] of Object.entries(attrs)) {
    if (v !== null && v !== undefined) node.setAttribute(k, String(v));
  }
  if (text !== undefined) node.textContent = text;
  return node;
}

function fmtNum(n) {
  const r = Math.round(n * 1000) / 1000;
  const decimals = Math.round(Math.abs(r) * 1000) % 10 !== 0 ? 3 : 2;
  return r.toFixed(decimals);
}

function fmtSigned(n) {
  const r = Math.round(n * 1000) / 1000;
  return (r > 0 ? "+" : "") + fmtNum(r);
}

function fmtMouth(n) {
  return Math.abs(n) < 1e-6 ? "0" : fmtNum(n);
}

function quaternionFromRotation(rot) {
  const m = new THREE.Matrix4().set(
    rot[0][0], rot[0][1], rot[0][2], 0,
    rot[1][0], rot[1][1], rot[1][2], 0,
    rot[2][0], rot[2][1], rot[2][2], 0,
    0, 0, 0, 1,
  );
  return new THREE.Quaternion().setFromRotationMatrix(m);
}

// Emits clean dash segments for any list of 3D segment endpoints [x0,y0,z0, x1,y1,z1, ...].
function dashedPositions(segments, dash = 1.0, gap = 0.65) {
  const out = [];
  const stride = dash + gap;
  for (let i = 0; i < segments.length; i += 6) {
    const x0 = segments[i], y0 = segments[i + 1], z0 = segments[i + 2];
    const dx = segments[i + 3] - x0, dy = segments[i + 4] - y0, dz = segments[i + 5] - z0;
    const len = Math.hypot(dx, dy, dz);
    if (len < 1e-6) continue;
    for (let d = 0; d < len; d += stride) {
      const a = d / len;
      const b = Math.min(d + dash, len) / len;
      out.push(
        x0 + dx * a, y0 + dy * a, z0 + dz * a,
        x0 + dx * b, y0 + dy * b, z0 + dz * b,
      );
    }
  }
  return out;
}

function makeLine(positions, material, renderOrder = 5) {
  const geo = new LineSegmentsGeometry();
  geo.setPositions(positions);
  const line = new LineSegments2(geo, material);
  line.renderOrder = renderOrder;
  return line;
}

function boxEdges(x0, x1, y0, y1, z0, z1) {
  return [
    x0, y0, z0, x1, y0, z0,  x1, y0, z0, x1, y1, z0,  x1, y1, z0, x0, y1, z0,  x0, y1, z0, x0, y0, z0,
    x0, y0, z1, x1, y0, z1,  x1, y0, z1, x1, y1, z1,  x1, y1, z1, x0, y1, z1,  x0, y1, z1, x0, y0, z1,
    x0, y0, z0, x0, y0, z1,  x1, y0, z0, x1, y0, z1,  x1, y1, z0, x1, y1, z1,  x0, y1, z0, x0, y1, z1,
  ];
}

// Builds a planar quad + its 4 perimeter edge segments on one axis-aligned box face.
function faceGeometry(bounds, axis, side, coord, inset = 0) {
  const { x0, x1, y0, y1, z0, z1 } = bounds;
  const c = coord + side * inset;
  let corners, normal, center;
  if (axis === "z") {
    corners = [[x0, y0, c], [x1, y0, c], [x1, y1, c], [x0, y1, c]];
    normal = [0, 0, side];
    center = [(x0 + x1) / 2, (y0 + y1) / 2, c];
  } else if (axis === "x") {
    corners = [[c, y0, z0], [c, y1, z0], [c, y1, z1], [c, y0, z1]];
    normal = [side, 0, 0];
    center = [c, (y0 + y1) / 2, (z0 + z1) / 2];
  } else {
    corners = [[x0, c, z0], [x1, c, z0], [x1, c, z1], [x0, c, z1]];
    normal = [0, side, 0];
    center = [(x0 + x1) / 2, c, (z0 + z1) / 2];
  }
  const geo = new THREE.BufferGeometry();
  const [a, b, d, e] = corners;
  geo.setAttribute("position", new THREE.Float32BufferAttribute([
    ...a, ...b, ...d, ...a, ...d, ...e,
  ], 3));
  geo.computeVertexNormals();
  const edges = [
    ...a, ...b,  ...b, ...d,  ...d, ...e,  ...e, ...a,
  ];
  return { geo, edges, corners, normal, center };
}

function makeSlab(x0, x1, y0, y1, z0, z1, material) {
  const geo = new THREE.BoxGeometry(x1 - x0, y1 - y0, z1 - z0);
  const mesh = new THREE.Mesh(geo, material);
  mesh.position.set((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
  mesh.renderOrder = 1;
  return mesh;
}

function expandBoxByLocalBounds(targetBox, bounds, quat, translate = null) {
  const xs = [bounds.x0, bounds.x1];
  const ys = [bounds.y0, bounds.y1];
  const zs = [bounds.z0, bounds.z1];
  const v = new THREE.Vector3();
  for (const x of xs) {
    for (const y of ys) {
      for (const z of zs) {
        v.set(x, y, z).applyQuaternion(quat);
        if (translate) v.add(translate);
        targetBox.expandByPoint(v);
      }
    }
  }
}

export function mountWagoFit(wrapper, material, data, file) {
  const stage = wrapper.closest(".cad-stage");
  stage.classList.add("wago-fit-open");

  // Suspend 3D inspection overlays (edge wireframe, component pick, Blueprint, rulers)
  // while Fit rotates and slides the connector so unrotated overlays never ghost behind it.
  const suspendedTools = {
    edge: isEdgePickEnabled(),
    component: isComponentPickEnabled(),
    xray: isXrayEnabled(),
    rulers: areRulersEnabled(),
  };
  if (suspendedTools.edge) setEdgePickEnabled(false, { persist: false });
  if (suspendedTools.component) setComponentPickEnabled(false, { persist: false });
  if (suspendedTools.xray) setXrayEnabled(false, { persist: false });
  if (suspendedTools.rulers) setRulersEnabled(false, { persist: false });
  clearHighlight();
  closePickFind();

  const hadMountedCamera = state.mountedDetail?.file === file && !!state.currentGroup;
  const savedCamera = {
    position: camera.position.clone(),
    up: camera.up.clone(),
    target: controls.target.clone(),
  };
  let savedGroupPose = null;
  let capturedGroup = null;

  let host = data.hosts[0];
  let hostQuat = quaternionFromRotation(host.assemblyRotation);
  let pullDir = new THREE.Vector3(0, 1, 0).applyQuaternion(hostQuat).normalize();
  let showDefault = true;
  let isApart = true;
  let slideFraction = 1;
  let selectedSurface = null;
  let hoveredSurface = null;
  let cameraToken = 0;
  let slideToken = 0;
  let disposed = false;

  const overlay = new THREE.Group();
  overlay.name = "material-wago-fit-overlay";
  scene.add(overlay);

  const lineMaterials = [];
  const surfaceEntries = new Map();
  const stockMeshes = [];
  const defaultObjects = [];
  let focusBracketGroup = null;
  let focusBracketLineMat = null;
  let printArrowTipLocal = new THREE.Vector3();

  // --- Canvas overlays: legend, Apart/Seated toggle, and projected 3D pins ---
  const legend = el("div", "wago-fit-legend");
  legend.innerHTML = [
    `<span class="wf-key"><i class="wf-swatch wf-swatch-part"></i>${data.part.label}</span>`,
    `<span class="wf-key"><i class="wf-swatch wf-swatch-picked"></i>Picked</span>`,
    `<span class="wf-key wf-key-default"><i class="wf-swatch wf-swatch-default"></i>Default</span>`,
  ].join("");

  const poseBar = el("div", "wago-fit-pose");
  poseBar.setAttribute("role", "group");
  poseBar.setAttribute("aria-label", "Connector position");
  const apartBtn = el("button", "wago-fit-pose-btn", "Apart");
  apartBtn.type = "button";
  apartBtn.dataset.pose = "apart";
  const seatedBtn = el("button", "wago-fit-pose-btn", "Seated");
  seatedBtn.type = "button";
  seatedBtn.dataset.pose = "seated";
  poseBar.append(apartBtn, seatedBtn);

  const pinLayer = el("div", "wago-fit-pin-layer");
  const printPin = el("span", "wago-fit-3d-tag wago-fit-print-tag", "Print up");
  const focusPin = el("div", "wago-fit-3d-callout");
  focusPin.hidden = true;
  pinLayer.append(printPin, focusPin);

  wrapper.append(legend, poseBar, pinLayer);

  // --- Companion pane ---
  const pane = el("aside", "material-wago-fit");
  pane.setAttribute("aria-label", "Fitted clearances");
  stage.append(pane);

  const paneHead = el("header", "wf-head");
  const hostSwitch = el("div", "wf-host-switch");
  hostSwitch.setAttribute("role", "group");
  hostSwitch.setAttribute("aria-label", "Fitted host part");
  const hostButtons = new Map();
  for (const item of data.hosts) {
    const btn = el("button", "", `${item.label} (${item.count})`);
    btn.type = "button";
    btn.dataset.host = item.id;
    btn.addEventListener("click", () => selectHost(item.id));
    hostButtons.set(item.id, btn);
    hostSwitch.append(btn);
  }

  const defaultToggle = el("button", "wf-default-toggle", "Default");
  defaultToggle.type = "button";
  defaultToggle.setAttribute("aria-pressed", "true");
  defaultToggle.title = "Toggle default clearance guidance";
  defaultToggle.addEventListener("click", () => {
    showDefault = !showDefault;
    defaultToggle.setAttribute("aria-pressed", String(showDefault));
    legend.querySelector(".wf-key-default")?.classList.toggle("is-off", !showDefault);
    for (const obj of defaultObjects) obj.visible = showDefault;
    renderPaneContent();
    updateHighlights();
    requestCadRender();
  });

  const hostMeta = el("div", "wf-host-meta");
  paneHead.append(hostSwitch, defaultToggle, hostMeta);

  const diagramHost = el("div", "wf-diagrams");
  const summaryHost = el("div", "wf-summary");
  const tableHost = el("div", "wf-table-wrap");
  pane.append(paneHead, diagramHost, summaryHost, tableHost);

  function apartDistance() {
    const inserted = host.mouthY - data.part.bounds.y0;
    return inserted + APART_AIR_GAP_MM;
  }

  function syncPoseButtons() {
    apartBtn.setAttribute("aria-pressed", String(isApart));
    seatedBtn.setAttribute("aria-pressed", String(!isApart));
  }

  function captureGroupIfNeeded() {
    const group = state.currentGroup;
    if (!group || state.mountedDetail?.file !== file) return null;
    if (capturedGroup !== group) {
      capturedGroup = group;
      savedGroupPose = {
        position: group.position.clone(),
        quaternion: group.quaternion.clone(),
      };
    }
    return group;
  }

  function applyGroupTransform(fraction = slideFraction) {
    overlay.quaternion.copy(hostQuat);
    overlay.position.set(0, 0, 0);
    overlay.updateMatrixWorld(true);
    const group = captureGroupIfNeeded();
    if (group) {
      group.quaternion.copy(hostQuat);
      group.position.copy(pullDir).multiplyScalar(apartDistance() * fraction);
      group.updateMatrixWorld(true);
    }
    requestCadRender();
  }

  function combinedWorldBox(fraction = slideFraction) {
    const pb = host.picked.bounds;
    const db = host.default.bounds;
    const t = data.wallThickness;
    const pocketBounds = {
      x0: Math.min(pb.x0 - t, db.x0),
      x1: Math.max(pb.x1 + t, db.x1),
      y0: Math.min(pb.y0 - t, db.y0),
      y1: Math.max(pb.y1, db.y1),
      z0: Math.min(pb.z0 - t, db.z0),
      z1: Math.max(pb.z1 + t, db.z1),
    };
    const box = new THREE.Box3();
    expandBoxByLocalBounds(box, pocketBounds, hostQuat);
    const shift = pullDir.clone().multiplyScalar(apartDistance() * fraction);
    expandBoxByLocalBounds(box, data.part.bounds, hostQuat, shift);
    return box;
  }

  function syncDepthAndShadow(fraction = isApart ? 1 : 0) {
    const fullBox = combinedWorldBox(0).union(combinedWorldBox(1));
    fullBox.expandByScalar(5);
    setExtraDepthBounds("material-wago-fit", fullBox);
    const shadowBox = combinedWorldBox(fraction);
    fitGroundShadow(shadowBox);
  }

  // Matches enclosure-assembly's default +Z-up front-iso orientation (scene.js resetCamera).
  function defaultViewDirection() {
    const elAngle = Math.atan(1 / Math.SQRT2);
    // Front-top pockets open toward -X; step to the -X front-iso corner so the open cavity faces the viewer.
    const az = pullDir.x < -0.5 ? -3 * Math.PI / 4 : -Math.PI / 4;
    return new THREE.Vector3(
      Math.cos(elAngle) * Math.cos(az),
      Math.cos(elAngle) * Math.sin(az),
      Math.sin(elAngle),
    ).normalize();
  }

  function frameBoxFromDirection(box, dir, upVec = new THREE.Vector3(0, 0, 1)) {
    const center = box.getCenter(new THREE.Vector3());
    const size = box.getSize(new THREE.Vector3());
    const look = dir.clone().normalize();
    const up = upVec.clone().normalize();
    const right = new THREE.Vector3().crossVectors(up, look);
    if (right.lengthSq() < 1e-6) right.set(1, 0, 0);
    right.normalize();
    const camUp = new THREE.Vector3().crossVectors(look, right).normalize();

    const projW = Math.abs(right.x) * size.x + Math.abs(right.y) * size.y + Math.abs(right.z) * size.z;
    const projH = Math.abs(camUp.x) * size.x + Math.abs(camUp.y) * size.y + Math.abs(camUp.z) * size.z;
    const projD = Math.abs(look.x) * size.x + Math.abs(look.y) * size.y + Math.abs(look.z) * size.z;

    const w = wrapper.clientWidth || renderer.domElement.clientWidth || 1;
    const h = wrapper.clientHeight || renderer.domElement.clientHeight || 1;
    const aspect = Math.max(0.4, w / h);
    const tanV = Math.tan(THREE.MathUtils.degToRad(camera.fov) / 2);
    const tanH = tanV * aspect;

    const dist = Math.max(
      (projH / 2) / (tanV * 0.66),
      (projW / 2) / (tanH * 0.70),
    ) + projD / 2;

    return {
      pos: center.clone().addScaledVector(look, dist),
      target: center,
      up,
    };
  }

  function defaultCameraPose(apartState = isApart) {
    return frameBoxFromDirection(combinedWorldBox(apartState ? 1 : 0), defaultViewDirection());
  }

  function surfaceCameraPose(surfaceId) {
    const entry = surfaceEntries.get(surfaceId);
    if (!entry) return defaultCameraPose();
    const worldCenter = entry.centerLocal.clone().applyQuaternion(hostQuat);
    const worldNormal = entry.normalLocal.clone().applyQuaternion(hostQuat).normalize();
    // Look toward the mating wall from outside it, biased toward the open mouth so the cavity face stays clear.
    const viewDir = worldNormal.clone().multiplyScalar(0.85)
      .addScaledVector(pullDir, 0.75)
      .add(new THREE.Vector3(0, 0, 0.35));
    if (viewDir.lengthSq() < 1e-4) viewDir.copy(defaultViewDirection());
    viewDir.normalize();
    const up = Math.abs(viewDir.z) > 0.94 ? new THREE.Vector3(0, 1, 0) : new THREE.Vector3(0, 0, 1);
    const span = Math.max(data.part.size.long, data.part.size.depth);
    const dist = Math.max(38, span * 2.15);
    return {
      pos: worldCenter.clone().addScaledVector(viewDir, dist),
      target: worldCenter,
      up,
    };
  }

  function syncLineResolution() {
    const w = renderer.domElement.width;
    const h = renderer.domElement.height;
    if (!w || !h) return;
    for (const mat of lineMaterials) mat.resolution.set(w, h);
    if (focusBracketLineMat) focusBracketLineMat.resolution.set(w, h);
    requestCadRender();
  }

  const resizeObserver = new ResizeObserver(() => {
    syncLineResolution();
    updatePins();
  });
  resizeObserver.observe(renderer.domElement);

  function disposeGroup(group) {
    for (let i = group.children.length - 1; i >= 0; i--) {
      const child = group.children[i];
      group.remove(child);
      if (child.isGroup) disposeGroup(child);
      child.geometry?.dispose?.();
      if (Array.isArray(child.material)) child.material.forEach(m => m.dispose());
      else child.material?.dispose?.();
    }
  }

  function clearOverlay() {
    disposeGroup(overlay);
    lineMaterials.length = 0;
    surfaceEntries.clear();
    stockMeshes.length = 0;
    defaultObjects.length = 0;
    focusBracketGroup = null;
    focusBracketLineMat = null;
  }

  function trackLineMaterial(opts) {
    const mat = new LineMaterial(opts);
    const w = renderer.domElement.width || 1;
    const h = renderer.domElement.height || 1;
    mat.resolution.set(w, h);
    lineMaterials.push(mat);
    return mat;
  }

  function buildOverlay() {
    clearOverlay();
    const pb = host.picked.bounds;
    const db = host.default.bounds;
    const t = data.wallThickness;

    const ox0 = pb.x0 - t, ox1 = pb.x1 + t;
    const oy0 = pb.y0 - t, oy1 = pb.y1;
    const oz0 = pb.z0 - t, oz1 = pb.z1 + t;

    // 1. Translucent printed PET-GF pocket shell (5 non-overlapping wall slabs).
    const stockMat = new THREE.MeshStandardMaterial({
      color: COLOR_STOCK,
      roughness: 0.85,
      metalness: 0.05,
      transparent: true,
      opacity: 0.28,
      depthWrite: false,
      side: THREE.FrontSide,
    });
    const slabDefs = [
      { id: "base-cheek", box: [ox0, ox1, pb.y0, oy1, oz0, pb.z0] },
      { id: "lever-cheek", box: [ox0, ox1, pb.y0, oy1, pb.z1, oz1] },
      { id: "floor", box: [ox0, pb.x0, pb.y0, oy1, pb.z0, pb.z1] },
      { id: "roof", box: [pb.x1, ox1, pb.y0, oy1, pb.z0, pb.z1] },
      { id: "blind-stop", box: [ox0, ox1, oy0, pb.y0, oz0, oz1] },
    ];
    for (const def of slabDefs) {
      const mat = stockMat.clone();
      const mesh = makeSlab(...def.box, mat);
      mesh.userData.slabSurface = def.id;
      overlay.add(mesh);
      stockMeshes.push(mesh);
    }
    stockMat.dispose();

    const outerEdgeMat = trackLineMaterial({
      color: COLOR_STOCK_EDGE,
      linewidth: 1.4,
      transparent: true,
      opacity: 0.46,
      depthWrite: false,
    });
    overlay.add(makeLine(boxEdges(ox0, ox1, oy0, oy1, oz0, oz1), outerEdgeMat, 2));

    // 2. Picked mating surfaces (amber) + Default guidance surfaces (dashed cyan).
    for (const s of host.surfaces) {
      const pickedFace = faceGeometry(pb, s.axis, s.side, s.pickedCoord, 0.006);
      const pickedFillMat = new THREE.MeshBasicMaterial({
        color: COLOR_PICKED,
        transparent: true,
        opacity: 0.24,
        side: THREE.DoubleSide,
        depthWrite: false,
        polygonOffset: true,
        polygonOffsetFactor: -1,
      });
      const pickedMesh = new THREE.Mesh(pickedFace.geo, pickedFillMat);
      pickedMesh.renderOrder = 6;
      pickedMesh.userData.clearanceSurface = s.id;
      overlay.add(pickedMesh);

      const pickedEdgeMat = trackLineMaterial({
        color: COLOR_PICKED,
        linewidth: 2.4,
        transparent: true,
        opacity: 0.92,
        depthWrite: false,
      });
      const pickedLine = makeLine(pickedFace.edges, pickedEdgeMat, 8);
      overlay.add(pickedLine);

      // Press-fit faces sit slightly inside the opaque WAGO envelope when seated: draw a subtle
      // see-through border in Seated mode so the interference plane stays legible through the body.
      let ghostLine = null;
      if (s.picked < 0) {
        const ghostMat = trackLineMaterial({
          color: COLOR_PICKED,
          linewidth: 1.8,
          transparent: true,
          opacity: 0.42,
          depthTest: false,
          depthWrite: false,
        });
        ghostLine = makeLine(dashedPositions(pickedFace.edges, 0.9, 0.6), ghostMat, 9);
        ghostLine.visible = !isApart;
        overlay.add(ghostLine);
      }

      const defaultFace = faceGeometry(db, s.axis, s.side, s.defaultCoord, 0.014);
      const defaultFillMat = new THREE.MeshBasicMaterial({
        color: COLOR_DEFAULT,
        transparent: true,
        opacity: 0.08,
        side: THREE.DoubleSide,
        depthWrite: false,
      });
      const defaultMesh = new THREE.Mesh(defaultFace.geo, defaultFillMat);
      defaultMesh.renderOrder = 4;
      defaultMesh.visible = showDefault;
      overlay.add(defaultMesh);

      const defaultEdgeMat = trackLineMaterial({
        color: COLOR_DEFAULT,
        linewidth: 2.0,
        transparent: true,
        opacity: 0.85,
        depthWrite: false,
      });
      const defaultLine = makeLine(dashedPositions(defaultFace.edges, 1.0, 0.65), defaultEdgeMat, 7);
      defaultLine.visible = showDefault;
      overlay.add(defaultLine);
      defaultObjects.push(defaultMesh, defaultLine);

      surfaceEntries.set(s.id, {
        surface: s,
        pickedMesh,
        pickedLine,
        ghostLine,
        defaultMesh,
        defaultLine,
        centerLocal: new THREE.Vector3(...pickedFace.center),
        normalLocal: new THREE.Vector3(...pickedFace.normal),
      });
    }

    // 3. Print-up indicator arrow along host.printUpAxis outside the pocket shell.
    const arrowMat = trackLineMaterial({
      color: COLOR_PRINT,
      linewidth: 2.0,
      transparent: true,
      opacity: 0.88,
    });
    if (host.printUpAxis === "+y") {
      const ax = ox1 + 3.2;
      const ay0 = pb.y0 + 1.0, ay1 = pb.y1 + 2.8;
      const az = (pb.z0 + pb.z1) / 2;
      overlay.add(makeLine([
        ax, ay0, az, ax, ay1, az,
        ax, ay1, az, ax, ay1 - 1.0, az + 0.65,
        ax, ay1, az, ax, ay1 - 1.0, az - 0.65,
      ], arrowMat, 10));
      printArrowTipLocal.set(ax, ay1 + 2.4, az);
    } else {
      const ax0 = ox1 + 1.0, ax1 = ox1 + 4.8;
      const ay = (pb.y0 + pb.y1) / 2;
      const az = (pb.z0 + pb.z1) / 2;
      overlay.add(makeLine([
        ax0, ay, az, ax1, ay, az,
        ax1, ay, az, ax1 - 1.0, ay, az + 0.65,
        ax1, ay, az, ax1 - 1.0, ay, az - 0.65,
      ], arrowMat, 10));
      printArrowTipLocal.set(ax1 + 2.2, ay, az);
    }

    const printDirLocal = host.printUpAxis === "+y" ? new THREE.Vector3(0, 1, 0) : new THREE.Vector3(1, 0, 0);
    const printDirWorld = printDirLocal.applyQuaternion(hostQuat);
    printPin.textContent = printDirWorld.z > 0.5 ? "Print ↑"
      : printDirWorld.z < -0.5 ? "Print ↓"
      : "Print up";

    applyGroupTransform();
    syncDepthAndShadow();
    updateHighlights();
    requestCadRender();
  }

  function rebuildFocusBracket(activeId) {
    if (focusBracketGroup) {
      overlay.remove(focusBracketGroup);
      disposeGroup(focusBracketGroup);
      focusBracketGroup = null;
      focusBracketLineMat = null;
    }
    if (!activeId) return;
    const entry = surfaceEntries.get(activeId);
    if (!entry) return;
    const s = entry.surface;
    const pb = host.picked.bounds;
    const group = new THREE.Group();
    const y = s.axis === "y" ? s.pickedCoord : pb.y1 + 0.15;
    const x = s.axis === "x" ? s.pickedCoord : (pb.x0 + pb.x1) / 2;
    const z = s.axis === "z" ? s.pickedCoord : (pb.z0 + pb.z1) / 2;

    const pt = (coord) => s.axis === "x" ? [coord, y, z]
      : s.axis === "y" ? [x, coord, z]
      : [x, y, coord];

    const coords = [s.pickedCoord];
    if (!isApart) coords.push(s.partCoord);
    if (showDefault) coords.push(s.defaultCoord);
    const minC = Math.min(...coords);
    const maxC = Math.max(...coords);
    if (maxC - minC < 1e-4) return;

    const spanMat = new LineMaterial({
      color: 0xffffff,
      linewidth: 3.0,
      depthTest: false,
      transparent: true,
      opacity: 0.95,
    });
    spanMat.resolution.set(renderer.domElement.width || 1, renderer.domElement.height || 1);
    focusBracketLineMat = spanMat;
    group.add(makeLine([...pt(minC), ...pt(maxC)], spanMat, 12));
    overlay.add(group);
    focusBracketGroup = group;
  }

  function updateHighlights() {
    const active = hoveredSurface || selectedSurface;
    for (const mesh of stockMeshes) {
      const match = !active || mesh.userData.slabSurface === active;
      mesh.material.opacity = active ? (match ? 0.36 : 0.10) : (isApart ? 0.28 : 0.24);
    }
    for (const [id, entry] of surfaceEntries) {
      const isFocused = id === active;
      const dimmed = !!active && !isFocused;
      entry.pickedMesh.material.opacity = isFocused ? 0.48 : dimmed ? 0.06 : (isApart ? 0.25 : 0.22);
      entry.pickedLine.material.opacity = isFocused ? 1.0 : dimmed ? 0.22 : 0.92;
      entry.pickedLine.material.linewidth = isFocused ? 3.8 : 2.3;
      if (entry.ghostLine) {
        entry.ghostLine.visible = !isApart;
        entry.ghostLine.material.opacity = isFocused ? 0.85 : dimmed ? 0.12 : 0.4;
      }
      entry.defaultMesh.visible = showDefault;
      entry.defaultLine.visible = showDefault;
      entry.defaultMesh.material.opacity = isFocused ? 0.24 : dimmed ? 0.02 : 0.07;
      entry.defaultLine.material.opacity = isFocused ? 1.0 : dimmed ? 0.2 : 0.82;
      entry.defaultLine.material.linewidth = isFocused ? 3.2 : 2.0;
    }
    rebuildFocusBracket(active);

    for (const node of pane.querySelectorAll("[data-surface]")) {
      const sid = node.dataset.surface;
      node.classList.toggle("is-selected", sid === selectedSurface);
      node.classList.toggle("is-hovered", sid === hoveredSurface);
      node.classList.toggle("is-dimmed", !!active && sid !== active);
    }

    updatePins();
    requestCadRender();
  }

  function projectToWrapper(point3) {
    camera.updateMatrixWorld();
    const projected = point3.clone().project(camera);
    if (projected.z > 1) return null;
    const w = wrapper.clientWidth;
    const h = wrapper.clientHeight;
    return {
      x: (projected.x * 0.5 + 0.5) * w,
      y: (-projected.y * 0.5 + 0.5) * h,
    };
  }

  function updatePins() {
    if (disposed) return;
    const w = wrapper.clientWidth;
    const h = wrapper.clientHeight;
    const tipWorld = printArrowTipLocal.clone().applyQuaternion(hostQuat);
    const tip = projectToWrapper(tipWorld);
    if (tip && tip.x > -10 && tip.x < w + 10 && tip.y > 10 && tip.y < h - 10) {
      printPin.hidden = false;
      const px = Math.max(36, Math.min(w - 36, tip.x));
      const py = Math.max(20, Math.min(h - 20, tip.y));
      printPin.style.transform = `translate(${px.toFixed(1)}px, ${py.toFixed(1)}px) translate(-50%, -50%)`;
    } else {
      printPin.hidden = true;
    }

    const active = hoveredSurface || selectedSurface;
    const entry = active ? surfaceEntries.get(active) : null;
    if (!entry) {
      focusPin.hidden = true;
      return;
    }
    const worldCenter = entry.centerLocal.clone().applyQuaternion(hostQuat);
    const screen = projectToWrapper(worldCenter);
    if (!screen) {
      focusPin.hidden = true;
      return;
    }
    const s = entry.surface;
    const clampedX = Math.max(96, Math.min(w - 96, screen.x));
    const clampedY = Math.max(52, Math.min(h - 54, screen.y - 22));
    focusPin.hidden = false;
    focusPin.style.transform = `translate(${clampedX.toFixed(1)}px, ${clampedY.toFixed(1)}px) translate(-50%, -100%)`;
    focusPin.innerHTML =
      `<strong>${s.label}</strong>`
      + `<span class="wf-pin-nums">`
      + `<em class="wf-num-picked">${fmtSigned(s.picked)}</em>`
      + (showDefault ? `<span class="wf-pin-sep">vs</span><em class="wf-num-default">${fmtSigned(s.default)}</em>` : "")
      + ` mm</span>`;
  }

  function flyTo(pose, immediate = false) {
    const destPos = pose.pos.clone();
    const destTarget = pose.target.clone();
    const destUp = pose.up.clone().normalize();
    const token = ++cameraToken;
    const duration = immediate || matchMedia("(prefers-reduced-motion: reduce)").matches ? 0 : 340;
    if (!duration) {
      camera.position.copy(destPos);
      camera.up.copy(destUp);
      controls.target.copy(destTarget);
      camera.lookAt(destTarget);
      controls.update();
      updateDepthRange();
      updatePins();
      requestCadRender();
      return;
    }
    const startPos = camera.position.clone();
    const startUp = camera.up.clone();
    const startTarget = controls.target.clone();
    const started = performance.now();
    function step() {
      if (disposed || token !== cameraToken) return;
      const t = Math.min((performance.now() - started) / duration, 1);
      const ease = t * (2 - t);
      camera.position.lerpVectors(startPos, destPos, ease);
      camera.up.lerpVectors(startUp, destUp, ease).normalize();
      controls.target.lerpVectors(startTarget, destTarget, ease);
      camera.lookAt(controls.target);
      controls.update();
      updateDepthRange();
      updatePins();
      requestCadRender();
      if (t < 1) requestAnimationFrame(step);
    }
    requestAnimationFrame(step);
  }

  function setApart(nextApart, { immediate = false } = {}) {
    if (nextApart === isApart && !immediate) return;
    isApart = nextApart;
    syncPoseButtons();
    const targetFraction = isApart ? 1 : 0;
    const startFraction = slideFraction;
    const token = ++slideToken;
    const duration = immediate || matchMedia("(prefers-reduced-motion: reduce)").matches ? 0 : 300;

    // Preserve the reader's current orbit direction while re-centering on the updated assembly span.
    const currentDir = camera.position.clone().sub(controls.target);
    const viewDir = currentDir.lengthSq() > 1e-4 ? currentDir.normalize() : defaultViewDirection();
    const nextCamera = selectedSurface
      ? surfaceCameraPose(selectedSurface)
      : frameBoxFromDirection(combinedWorldBox(targetFraction), viewDir, camera.up);

    syncDepthAndShadow(targetFraction);
    updateHighlights();
    flyTo(nextCamera, immediate);

    if (!duration) {
      slideFraction = targetFraction;
      applyGroupTransform(slideFraction);
      return;
    }
    const started = performance.now();
    function step() {
      if (disposed || token !== slideToken) return;
      const t = Math.min((performance.now() - started) / duration, 1);
      const ease = t * (2 - t);
      slideFraction = startFraction + (targetFraction - startFraction) * ease;
      applyGroupTransform(slideFraction);
      if (t < 1) requestAnimationFrame(step);
    }
    requestAnimationFrame(step);
  }

  apartBtn.addEventListener("click", () => setApart(true));
  seatedBtn.addEventListener("click", () => setApart(false));

  function resetView() {
    selectedSurface = null;
    hoveredSurface = null;
    updateHighlights();
    flyTo(defaultCameraPose(isApart));
    return true;
  }
  state.resetViewOverride = resetView;

  function toggleSurface(id) {
    if (selectedSurface === id) {
      selectedSurface = null;
      updateHighlights();
      flyTo(defaultCameraPose(isApart));
    } else {
      selectedSurface = id;
      updateHighlights();
      flyTo(surfaceCameraPose(id));
    }
  }

  // --- 3D surface raycasting (click & hover without blocking trackball drag) ---
  const raycaster = new THREE.Raycaster();
  const pointer = new THREE.Vector2();
  let downPos = null;

  function hitSurface(event) {
    const rect = renderer.domElement.getBoundingClientRect();
    if (!rect.width || !rect.height) return null;
    pointer.x = ((event.clientX - rect.left) / rect.width) * 2 - 1;
    pointer.y = -((event.clientY - rect.top) / rect.height) * 2 + 1;
    raycaster.setFromCamera(pointer, camera);
    const meshes = [...surfaceEntries.values()].map(e => e.pickedMesh);
    const hits = raycaster.intersectObjects(meshes, false);
    return hits[0]?.object?.userData?.clearanceSurface || null;
  }

  const onPointerDown = (e) => {
    cameraToken++;
    downPos = { x: e.clientX, y: e.clientY };
  };
  const onPointerMove = (e) => {
    if (e.buttons) return;
    const hit = hitSurface(e);
    if (hit !== hoveredSurface) {
      hoveredSurface = hit;
      renderer.domElement.style.cursor = hit ? "pointer" : "";
      updateHighlights();
    }
  };
  const onPointerUp = (e) => {
    if (!downPos) return;
    const moved = Math.hypot(e.clientX - downPos.x, e.clientY - downPos.y);
    downPos = null;
    if (moved > 5) return;
    const hit = hitSurface(e);
    if (hit) toggleSurface(hit);
  };
  const onPointerLeave = () => {
    if (hoveredSurface) {
      hoveredSurface = null;
      renderer.domElement.style.cursor = "";
      updateHighlights();
    }
  };
  const onControlsChange = () => updatePins();
  const onControlsStart = () => { cameraToken++; };

  renderer.domElement.addEventListener("pointerdown", onPointerDown);
  renderer.domElement.addEventListener("pointermove", onPointerMove);
  renderer.domElement.addEventListener("pointerup", onPointerUp);
  renderer.domElement.addEventListener("pointerleave", onPointerLeave);
  controls.addEventListener("change", onControlsChange);
  controls.addEventListener("start", onControlsStart);

  // --- Companion SVG cross-sections ---
  function bindSurfaceInteraction(node, surfaceId) {
    node.dataset.surface = surfaceId;
    node.classList.add("wf-interactive");
    node.addEventListener("pointerenter", () => {
      hoveredSurface = surfaceId;
      updateHighlights();
    });
    node.addEventListener("pointerleave", () => {
      if (hoveredSurface === surfaceId) {
        hoveredSurface = null;
        updateHighlights();
      }
    });
    node.addEventListener("click", () => toggleSurface(surfaceId));
  }

  function buildOpeningSvg() {
    const sById = Object.fromEntries(host.surfaces.map(s => [s.id, s]));
    const base = sById["base-cheek"];
    const lever = sById["lever-cheek"];
    const floor = sById["floor"];
    const roof = sById["roof"];

    const svg = svgEl("svg", {
      class: "wf-svg wf-svg-opening",
      viewBox: "0 0 388 254",
      role: "img",
      "aria-label": `${host.label} pocket opening cross-section: picked ${fmtNum(host.picked.opening.short)} by ${fmtNum(host.picked.opening.long)} mm vs default ${fmtNum(host.default.opening.short)} by ${fmtNum(host.default.opening.long)} mm`,
    });

    const defs = svgEl("defs");
    const hatch = svgEl("pattern", {
      id: `wf-hatch-${host.id}`,
      width: 7,
      height: 7,
      patternUnits: "userSpaceOnUse",
      patternTransform: "rotate(45)",
    });
    hatch.append(svgEl("line", { x1: 0, y1: 0, x2: 0, y2: 7, stroke: "#4f6ca8", "stroke-width": 1.4, "stroke-opacity": 0.42 }));
    defs.append(hatch);
    svg.append(defs);

    const kicker = host.hasSupportedRoof ? "OPENING · END VIEW" : "OPENING · TOP VIEW";
    const meta = host.hasSupportedRoof ? "↑ PRINT  ·  GAP MAGNIFIED" : "OPEN TOP  ·  GAP MAGNIFIED";
    svg.append(
      svgEl("text", { x: 10, y: 15, class: "wf-svg-kicker" }, kicker),
      svgEl("text", { x: 378, y: 15, "text-anchor": "end", class: "wf-svg-meta" }, meta),
    );

    const wx0 = 133, wx1 = 227, wy0 = 60, wy1 = 182;
    const G = 46;

    const px0 = wx0 - base.picked * G;
    const px1 = wx1 + lever.picked * G;
    const py0 = wy0 - roof.picked * G;
    const py1 = wy1 + floor.picked * G;

    const dx0 = wx0 - base.default * G;
    const dx1 = wx1 + lever.default * G;
    const dy0 = wy0 - roof.default * G;
    const dy1 = wy1 + floor.default * G;

    const wallPad = 14;
    const ox0 = Math.min(px0, dx0) - wallPad;
    const ox1 = Math.max(px1, dx1) + wallPad;
    const oy0 = Math.min(py0, dy0) - 9;
    const oy1 = Math.max(py1, dy1) + 10;

    // 1. Printed PET-GF host wall block (hollowed by the picked opening via evenodd path).
    const wallPath = `M${ox0},${oy0} H${ox1} V${oy1} H${ox0} Z M${px0},${py0} V${py1} H${px1} V${py0} Z`;
    svg.append(
      svgEl("path", { d: wallPath, "fill-rule": "evenodd", fill: "#132347", stroke: "#5c7ec7", "stroke-width": 1 }),
      svgEl("path", { d: wallPath, "fill-rule": "evenodd", fill: `url(#wf-hatch-${host.id})` }),
    );

    // 2. WAGO body profile + orange lever profiles on lever cheek(s).
    const wagoG = svgEl("g", { class: "wf-svg-part" });
    wagoG.append(svgEl("rect", {
      x: wx0, y: wy0, width: wx1 - wx0, height: wy1 - wy0, rx: 4,
      fill: "#dce3ec", stroke: "#ffffff", "stroke-width": 1.2,
    }));
    const poleCount = data.part.poles || 3;
    const leverW = 10;
    const innerSpan = wy1 - wy0 - 14;
    const pitch = innerSpan / poleCount;
    const leverH = Math.max(12, Math.min(29, pitch - 7));
    for (let i = 0; i < poleCount; i++) {
      const ly = wy0 + 7 + i * pitch + (pitch - leverH) / 2;
      wagoG.append(svgEl("rect", {
        x: wx1 - leverW, y: ly, width: leverW, height: leverH, rx: 2.5,
        fill: "#f56817",
      }));
      if (data.part.stacked) {
        wagoG.append(svgEl("rect", {
          x: wx0, y: ly, width: leverW, height: leverH, rx: 2.5,
          fill: "#f56817",
        }));
      }
    }
    const labelLeft = data.part.stacked ? wx0 + leverW : px0;
    const labelCx = (labelLeft + (wx1 - leverW)) / 2;
    wagoG.append(
      svgEl("text", { x: labelCx, y: (wy0 + wy1) / 2 - 4, "text-anchor": "middle", class: "wf-part-title" }, "WAGO"),
      svgEl("text", { x: labelCx, y: (wy0 + wy1) / 2 + 10, "text-anchor": "middle", class: "wf-part-dim" },
        `${fmtNum(data.part.size.short)}×${fmtNum(data.part.size.long)}`),
    );
    svg.append(wagoG);

    // 3. Press-fit overlap bands (where picked pocket is tighter than WAGO nominal face).
    const overlapBand = (x, y, w, h, sid) => {
      if (w <= 0.4 || h <= 0.4) return;
      const r = svgEl("rect", {
        x, y, width: w, height: h,
        fill: "#ff9152", "fill-opacity": 0.28,
        class: "wf-overlap-band",
      });
      bindSurfaceInteraction(r, sid);
      svg.append(r);
    };
    if (base.picked < 0) overlapBand(wx0, Math.max(wy0, py0), px0 - wx0, Math.min(wy1, py1) - Math.max(wy0, py0), "base-cheek");
    if (lever.picked < 0) overlapBand(px1, Math.max(wy0, py0), wx1 - px1, Math.min(wy1, py1) - Math.max(wy0, py0), "lever-cheek");
    if (floor.picked < 0) overlapBand(Math.max(wx0, px0), py1, Math.min(wx1, px1) - Math.max(wx0, px0), wy1 - py1, "floor");
    if (roof.picked < 0) overlapBand(Math.max(wx0, px0), wy0, Math.min(wx1, px1) - Math.max(wx0, px0), py0 - wy0, "roof");

    // 4. Default clearance guidance outline (dashed cyan, toggled by showDefault).
    if (showDefault) {
      const defEdges = [
        { id: "roof", x1: dx0, y1: dy0, x2: dx1, y2: dy0 },
        { id: "floor", x1: dx0, y1: dy1, x2: dx1, y2: dy1 },
        { id: "base-cheek", x1: dx0, y1: dy0, x2: dx0, y2: dy1 },
        { id: "lever-cheek", x1: dx1, y1: dy0, x2: dx1, y2: dy1 },
      ];
      for (const e of defEdges) {
        const line = svgEl("line", {
          x1: e.x1, y1: e.y1, x2: e.x2, y2: e.y2,
          class: "wf-edge-default",
        });
        bindSurfaceInteraction(line, e.id);
        svg.append(line);
      }
    }

    // 5. Picked mating faces (bold amber + wide transparent hit area).
    const pickedEdges = [
      { id: "roof", x1: px0, y1: py0, x2: px1, y2: py0 },
      { id: "floor", x1: px0, y1: py1, x2: px1, y2: py1 },
      { id: "base-cheek", x1: px0, y1: py0, x2: px0, y2: py1 },
      { id: "lever-cheek", x1: px1, y1: py0, x2: px1, y2: py1 },
    ];
    for (const e of pickedEdges) {
      const g = svgEl("g", { class: "wf-edge-group" });
      g.append(
        svgEl("line", { x1: e.x1, y1: e.y1, x2: e.x2, y2: e.y2, class: "wf-edge-picked" }),
        svgEl("line", { x1: e.x1, y1: e.y1, x2: e.x2, y2: e.y2, stroke: "transparent", "stroke-width": 12 }),
      );
      bindSurfaceInteraction(g, e.id);
      svg.append(g);
    }

    // 6. Left-side face callouts pointing directly onto each picked mating edge.
    const faceTag = (sid, label, y, targetX, targetY) => {
      const s = sById[sid];
      const g = svgEl("g", { class: "wf-face-callout" });
      g.append(
        svgEl("line", { x1: 96, y1: y, x2: targetX, y2: targetY, class: "wf-leader" }),
        svgEl("circle", { cx: targetX, cy: targetY, r: 2.5, class: "wf-leader-dot" }),
        svgEl("text", { x: 92, y: y - 2, "text-anchor": "end", class: "wf-face-name" }, label),
        svgEl("text", { x: 92, y: y + 10, "text-anchor": "end", class: "wf-face-val" },
          `${fmtSigned(s.picked)}` + (showDefault ? ` / ${fmtSigned(s.default)}` : "")),
      );
      bindSurfaceInteraction(g, sid);
      svg.append(g);
    };
    faceTag("roof", host.hasSupportedRoof ? "Roof" : "Pole (+)", 48, px0 + 12, py0);
    faceTag("base-cheek", data.part.stacked ? "Lower levers" : "Base cheek", 121, px0, 121);
    faceTag("floor", host.hasSupportedRoof ? "Floor" : "Pole (−)", 188, px0 + 12, py1);

    // 7. Right-side vertical opening dimensions: Picked (+ sliced) & Default.
    const dimV = (x, yA, yB, text, sub, cls, extFromX) => {
      const g = svgEl("g", { class: `wf-dim ${cls}` });
      g.append(
        svgEl("line", { x1: extFromX, y1: yA, x2: x + 4, y2: yA, class: "wf-dim-ext" }),
        svgEl("line", { x1: extFromX, y1: yB, x2: x + 4, y2: yB, class: "wf-dim-ext" }),
        svgEl("line", { x1: x, y1: yA, x2: x, y2: yB, class: "wf-dim-line" }),
        svgEl("line", { x1: x - 3.5, y1: yA, x2: x + 3.5, y2: yA, class: "wf-dim-tick" }),
        svgEl("line", { x1: x - 3.5, y1: yB, x2: x + 3.5, y2: yB, class: "wf-dim-tick" }),
      );
      const midY = (yA + yB) / 2;
      g.append(svgEl("text", { x: x + 6, y: sub ? midY - 2 : midY + 4, class: "wf-dim-text" }, text));
      if (sub) g.append(svgEl("text", { x: x + 6, y: midY + 10, class: "wf-dim-sub" }, sub));
      svg.append(g);
    };

    const slicedLong = host.picked.sliced ? `${fmtNum(host.picked.sliced.long)} sliced` : null;
    dimV(268, py0, py1, fmtNum(host.picked.opening.long), slicedLong, "wf-dim-picked", px1);
    if (showDefault) {
      dimV(332, dy0, dy1, fmtNum(host.default.opening.long), "default", "wf-dim-default", dx1);
    }

    // 8. Bottom horizontal opening dimensions: Picked & Default.
    const dimH = (y, xA, xB, text, cls, extFromY) => {
      const g = svgEl("g", { class: `wf-dim ${cls}` });
      g.append(
        svgEl("line", { x1: xA, y1: extFromY, x2: xA, y2: y + 4, class: "wf-dim-ext" }),
        svgEl("line", { x1: xB, y1: extFromY, x2: xB, y2: y + 4, class: "wf-dim-ext" }),
        svgEl("line", { x1: xA, y1: y, x2: xB, y2: y, class: "wf-dim-line" }),
        svgEl("line", { x1: xA, y1: y - 3.5, x2: xA, y2: y + 3.5, class: "wf-dim-tick" }),
        svgEl("line", { x1: xB, y1: y - 3.5, x2: xB, y2: y + 3.5, class: "wf-dim-tick" }),
        svgEl("text", { x: (xA + xB) / 2, y: y - 4, "text-anchor": "middle", class: "wf-dim-text" }, text),
      );
      svg.append(g);
    };
    dimH(222, px0, px1, `${fmtNum(host.picked.opening.short)} picked`, "wf-dim-picked", py1);
    if (showDefault) {
      dimH(244, dx0, dx1, `${fmtNum(host.default.opening.short)} default`, "wf-dim-default", dy1);
    }

    return svg;
  }

  function buildDepthSvg() {
    const sById = Object.fromEntries(host.surfaces.map(s => [s.id, s]));
    const base = sById["base-cheek"];
    const lever = sById["lever-cheek"];
    const stop = sById["blind-stop"];
    const inserted = host.mouthY - data.part.bounds.y0;

    const svg = svgEl("svg", {
      class: "wf-svg wf-svg-depth",
      viewBox: "0 0 388 134",
      role: "img",
      "aria-label": `${host.label} side cut: insertion depth ${fmtNum(host.picked.opening.depth)} mm, ${stop.label.toLowerCase()} clearance ${fmtSigned(stop.picked)} mm`,
    });

    const defs = svgEl("defs");
    const hatch = svgEl("pattern", {
      id: `wf-hatch-depth-${host.id}`,
      width: 7,
      height: 7,
      patternUnits: "userSpaceOnUse",
      patternTransform: "rotate(45)",
    });
    hatch.append(svgEl("line", { x1: 0, y1: 0, x2: 0, y2: 7, stroke: "#4f6ca8", "stroke-width": 1.4, "stroke-opacity": 0.42 }));
    defs.append(hatch);
    svg.append(defs);

    const depthMeta = `MOUTH Y=${fmtMouth(host.mouthY)}` + (!host.hasSupportedRoof ? "  ·  PRINT →" : "");
    svg.append(
      svgEl("text", { x: 10, y: 14, class: "wf-svg-kicker" }, "DEPTH · SIDE CUT"),
      svgEl("text", { x: 378, y: 14, "text-anchor": "end", class: "wf-svg-meta" }, depthMeta),
    );

    const wx0 = 96, mouthX = 226, wx1 = 356;
    const wy0 = 37, wy1 = 87;
    const G = 42;

    const pStopX = wx0 - stop.picked * G;
    const dStopX = wx0 - stop.default * G;
    const pyTop = wy0 - lever.picked * G;
    const pyBot = wy1 + base.picked * G;
    const dyTop = wy0 - lever.default * G;
    const dyBot = wy1 + base.default * G;

    const ox0 = Math.min(pStopX, dStopX) - 16;
    const oy0 = Math.min(pyTop, dyTop) - 9;
    const oy1 = Math.max(pyBot, dyBot) + 9;

    // 1. U-shaped PET-GF pocket shell wrapping the left (rear) half.
    const uPath = `M${mouthX},${oy0} H${ox0} V${oy1} H${mouthX} V${pyBot} H${pStopX} V${pyTop} H${mouthX} Z`;
    svg.append(
      svgEl("path", { d: uPath, fill: "#132347", stroke: "#5c7ec7", "stroke-width": 1 }),
      svgEl("path", { d: uPath, fill: `url(#wf-hatch-depth-${host.id})` }),
    );

    // 2. WAGO side profile (sloped front lip + orange lever(s) + wire mouth entry).
    const wagoG = svgEl("g", { class: "wf-svg-part" });
    const housingD = `M${wx0},${wy0 + 2} H${wx1 - 12} L${wx1},${wy0 + 11} V${wy1} H${wx0} Z`;
    wagoG.append(
      svgEl("path", { d: housingD, fill: "#dce3ec", stroke: "#ffffff", "stroke-width": 1.2 }),
      svgEl("rect", { x: wx0 + 40, y: wy0, width: wx1 - wx0 - 48, height: 7, rx: 2, fill: "#f56817" }),
      ...(data.part.stacked ? [svgEl("rect", { x: wx0 + 40, y: wy1 - 7, width: wx1 - wx0 - 48, height: 7, rx: 2, fill: "#f56817" })] : []),
      svgEl("rect", { x: wx1 - 18, y: wy1 - 26, width: 18, height: 17, rx: 2, fill: "#aeb9c7", "fill-opacity": 0.65 }),
      svgEl("text", { x: mouthX + 54, y: (wy0 + wy1) / 2 + 5, "text-anchor": "middle", class: "wf-part-dim" }, "Wires →"),
      svgEl("text", { x: (wx0 + mouthX) / 2, y: (wy0 + wy1) / 2 + 5, "text-anchor": "middle", class: "wf-part-dim" },
        `${fmtNum(inserted)} in`),
    );
    svg.append(wagoG);

    // 3. Mouth plane line.
    svg.append(svgEl("line", {
      x1: mouthX, y1: oy0 - 3, x2: mouthX, y2: oy1 + 5,
      stroke: "#dce6ff", "stroke-opacity": 0.45, "stroke-dasharray": "3 3", "stroke-width": 1,
    }));

    // 4. Press-fit cheek overlap bands inside the pocket.
    if (lever.picked < 0) {
      const r = svgEl("rect", { x: wx0, y: wy0, width: mouthX - wx0, height: pyTop - wy0, fill: "#ff9152", "fill-opacity": 0.28 });
      bindSurfaceInteraction(r, "lever-cheek");
      svg.append(r);
    }
    if (base.picked < 0) {
      const r = svgEl("rect", { x: wx0, y: pyBot, width: mouthX - wx0, height: wy1 - pyBot, fill: "#ff9152", "fill-opacity": 0.28 });
      bindSurfaceInteraction(r, "base-cheek");
      svg.append(r);
    }

    // 5. Default dashed cyan U-outline.
    if (showDefault) {
      const defSegs = [
        { id: "blind-stop", x1: dStopX, y1: dyTop, x2: dStopX, y2: dyBot },
        { id: "lever-cheek", x1: dStopX, y1: dyTop, x2: mouthX, y2: dyTop },
        { id: "base-cheek", x1: dStopX, y1: dyBot, x2: mouthX, y2: dyBot },
      ];
      for (const e of defSegs) {
        const line = svgEl("line", { x1: e.x1, y1: e.y1, x2: e.x2, y2: e.y2, class: "wf-edge-default" });
        bindSurfaceInteraction(line, e.id);
        svg.append(line);
      }
    }

    // 6. Picked amber U-outline (clickable per surface).
    const pickedSegs = [
      { id: "blind-stop", x1: pStopX, y1: pyTop, x2: pStopX, y2: pyBot },
      { id: "lever-cheek", x1: pStopX, y1: pyTop, x2: mouthX, y2: pyTop },
      { id: "base-cheek", x1: pStopX, y1: pyBot, x2: mouthX, y2: pyBot },
    ];
    for (const e of pickedSegs) {
      const g = svgEl("g", { class: "wf-edge-group" });
      g.append(
        svgEl("line", { x1: e.x1, y1: e.y1, x2: e.x2, y2: e.y2, class: "wf-edge-picked" }),
        svgEl("line", { x1: e.x1, y1: e.y1, x2: e.x2, y2: e.y2, stroke: "transparent", "stroke-width": 12 }),
      );
      bindSurfaceInteraction(g, e.id);
      svg.append(g);
    }

    // 7. Stop/floor label on left + depth dimension centered below.
    const stopTag = svgEl("g", { class: "wf-face-callout" });
    stopTag.append(
      svgEl("line", { x1: 62, y1: 62, x2: pStopX, y2: 62, class: "wf-leader" }),
      svgEl("circle", { cx: pStopX, cy: 62, r: 2.5, class: "wf-leader-dot" }),
      svgEl("text", { x: 58, y: 59, "text-anchor": "end", class: "wf-face-name" }, host.hasSupportedRoof ? "Stop" : "Floor"),
      svgEl("text", { x: 58, y: 71, "text-anchor": "end", class: "wf-face-val" }, fmtSigned(stop.picked)),
    );
    bindSurfaceInteraction(stopTag, "blind-stop");
    svg.append(stopTag);

    const depthG = svgEl("g", { class: "wf-dim wf-dim-picked" });
    const dimY = 122;
    const sameDefault = Math.abs(host.picked.opening.depth - host.default.opening.depth) < 1e-4;
    const depthText = fmtNum(host.picked.opening.depth)
      + (showDefault ? (sameDefault ? " (= default)" : ` vs ${fmtNum(host.default.opening.depth)}`) : "");
    depthG.append(
      svgEl("line", { x1: pStopX, y1: pyBot, x2: pStopX, y2: dimY + 4, class: "wf-dim-ext" }),
      svgEl("line", { x1: mouthX, y1: pyBot, x2: mouthX, y2: dimY + 4, class: "wf-dim-ext" }),
      svgEl("line", { x1: pStopX, y1: dimY, x2: mouthX, y2: dimY, class: "wf-dim-line" }),
      svgEl("line", { x1: pStopX, y1: dimY - 3.5, x2: pStopX, y2: dimY + 3.5, class: "wf-dim-tick" }),
      svgEl("line", { x1: mouthX, y1: dimY - 3.5, x2: mouthX, y2: dimY + 3.5, class: "wf-dim-tick" }),
      svgEl("text", { x: (pStopX + mouthX) / 2, y: dimY - 4, "text-anchor": "middle", class: "wf-dim-text" }, depthText),
    );
    svg.append(depthG);

    return svg;
  }

  function renderPaneContent() {
    for (const [id, btn] of hostButtons) {
      btn.setAttribute("aria-pressed", String(id === host.id));
    }

    const hostLink = el("a", "wf-host-link", `${host.material} · ${host.materialName}`);
    hostLink.href = "/parts#" + materialHash(host.material, { panel: "materials" });
    hostLink.addEventListener("click", (event) => {
      if (event.metaKey || event.ctrlKey || event.shiftKey || event.altKey) return;
      event.preventDefault();
      openMaterial(host.material, true, { panel: "materials" });
    });
    hostMeta.replaceChildren(hostLink, el("span", "wf-units", "mm"));

    diagramHost.replaceChildren(buildOpeningSvg(), buildDepthSvg());

    const pOpen = host.picked.opening;
    const dOpen = host.default.opening;
    const inserted = host.mouthY - data.part.bounds.y0;
    const tiles = [
      {
        label: "Short (cheeks)",
        picked: fmtNum(pOpen.short),
        extra: null,
        def: fmtNum(dOpen.short),
        part: fmtNum(data.part.size.short),
      },
      {
        label: host.hasSupportedRoof ? "Long (floor–roof)" : "Long (poles)",
        picked: fmtNum(pOpen.long),
        extra: host.picked.sliced ? `${fmtNum(host.picked.sliced.long)} sliced` : null,
        def: fmtNum(dOpen.long),
        part: fmtNum(data.part.size.long),
      },
      {
        label: "Depth",
        picked: fmtNum(pOpen.depth),
        extra: null,
        def: fmtNum(dOpen.depth),
        part: fmtNum(inserted),
      },
    ];
    summaryHost.replaceChildren(...tiles.map((t) => {
      const card = el("div", "wf-stat");
      card.append(el("span", "wf-stat-label", t.label));
      const row = el("div", "wf-stat-values");
      row.append(el("strong", "wf-num-picked", t.picked));
      if (showDefault) row.append(el("span", "wf-stat-vs", "vs"), el("span", "wf-num-default", t.def));
      card.append(row);
      const sub = el("span", "wf-stat-sub", t.extra ? `${t.extra} · part ${t.part}` : `part ${t.part}`);
      card.append(sub);
      return card;
    }));

    const table = el("table", "wf-table");
    const thead = el("thead");
    const headRow = el("tr");
    headRow.append(
      el("th", "", "Surface"),
      el("th", "wf-col-num", "Picked"),
      el("th", "wf-col-num", "Default"),
      el("th", "wf-col-rule", "Rule"),
    );
    thead.append(headRow);
    const tbody = el("tbody");
    for (const s of host.surfaces) {
      const tr = el("tr");
      const btn = el("button", "wf-row-btn", s.label);
      btn.type = "button";
      const nameTd = el("td");
      nameTd.append(btn);
      const pickedTd = el("td", `wf-col-num wf-num-picked${s.picked < 0 ? " is-press" : ""}`, fmtSigned(s.picked));
      const defaultTd = el("td", "wf-col-num wf-num-default", fmtSigned(s.default));
      const ruleTd = el("td", "wf-col-rule", s.rule);
      tr.append(nameTd, pickedTd, defaultTd, ruleTd);
      tr.dataset.surface = s.id;
      tr.addEventListener("pointerenter", () => { hoveredSurface = s.id; updateHighlights(); });
      tr.addEventListener("pointerleave", () => { if (hoveredSurface === s.id) { hoveredSurface = null; updateHighlights(); } });
      tr.addEventListener("click", () => toggleSurface(s.id));
      tbody.append(tr);
    }
    table.append(thead, tbody);
    tableHost.replaceChildren(table);
  }

  function selectHost(hostId, { updateHash = true, immediateCamera = false } = {}) {
    const next = data.hosts.find(h => h.id === hostId) || data.hosts[0];
    host = next;
    hostQuat = quaternionFromRotation(host.assemblyRotation);
    pullDir = new THREE.Vector3(0, 1, 0).applyQuaternion(hostQuat).normalize();
    selectedSurface = null;
    hoveredSurface = null;
    if (updateHash) {
      const hostParam = host.id === data.hosts[0].id ? null : host.id;
      history.replaceState(history.state, "", "#" + materialHash(material.id, {
        view: "fit",
        fitHost: hostParam,
      }));
    }
    renderPaneContent();
    buildOverlay();
    if (state.mountedDetail?.file === file && state.currentGroup) {
      flyTo(defaultCameraPose(isApart), immediateCamera);
    }
  }

  function go(options = {}) {
    const requestedHost = options.fitHost || data.hosts[0].id;
    syncPoseButtons();
    selectHost(requestedHost, { updateHash: false, immediateCamera: false });
  }

  const onStepMounted = () => {
    if (disposed || state.mountedDetail?.file !== file) return;
    applyGroupTransform();
    syncDepthAndShadow();
    flyTo(selectedSurface ? surfaceCameraPose(selectedSurface) : defaultCameraPose(isApart), true);
  };
  window.addEventListener(HSM_EVENTS.STEP_MOUNTED, onStepMounted);

  syncPoseButtons();

  return {
    go,
    dispose() {
      if (disposed) return;
      disposed = true;
      cameraToken++;
      slideToken++;
      if (state.resetViewOverride === resetView) state.resetViewOverride = null;
      window.removeEventListener(HSM_EVENTS.STEP_MOUNTED, onStepMounted);
      renderer.domElement.removeEventListener("pointerdown", onPointerDown);
      renderer.domElement.removeEventListener("pointermove", onPointerMove);
      renderer.domElement.removeEventListener("pointerup", onPointerUp);
      renderer.domElement.removeEventListener("pointerleave", onPointerLeave);
      renderer.domElement.style.cursor = "";
      controls.removeEventListener("change", onControlsChange);
      controls.removeEventListener("start", onControlsStart);
      resizeObserver.disconnect();
      clearOverlay();
      scene.remove(overlay);
      setExtraDepthBounds("material-wago-fit", null);
      stage.classList.remove("wago-fit-open");
      pane.remove();
      legend.remove();
      poseBar.remove();
      pinLayer.remove();
      if (capturedGroup && savedGroupPose && state.currentGroup === capturedGroup) {
        capturedGroup.position.copy(savedGroupPose.position);
        capturedGroup.quaternion.copy(savedGroupPose.quaternion);
        capturedGroup.updateMatrixWorld(true);
        invalidateModelBounds();
      }
      if (suspendedTools.edge) setEdgePickEnabled(true, { persist: false });
      if (suspendedTools.component) setComponentPickEnabled(true, { persist: false });
      if (suspendedTools.xray) setXrayEnabled(true, { persist: false });
      if (suspendedTools.rulers) setRulersEnabled(true, { persist: false });
      if (state.mountedDetail?.file === file && state.currentGroup) {
        if (hadMountedCamera) {
          camera.position.copy(savedCamera.position);
          camera.up.copy(savedCamera.up);
          controls.target.copy(savedCamera.target);
          camera.lookAt(controls.target);
          controls.update();
        } else {
          resetCamera(state.currentGroup);
        }
        requestCadRender();
      }
    },
  };
}
