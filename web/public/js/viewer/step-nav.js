// Moving between STEP models without leaving the modal.
//
// Selecting a component and taking the part it offers loads that part into the
// open modal and pushes a history entry. The trail of what you came through is
// drawn at the top-left as a breadcrumb, each step a button back to that model;
// the browser's own Back walks the same steps, because each step IS a history
// entry. Going back swaps the model in place — the modal, the canvas, the
// renderer and the render loop all stay up, so a drill down and back up costs
// one mesh fetch each way and never a teardown.
//
// route.js hands popstate here whenever both sides of a move are STEP.

import * as THREE from "three";
import { state } from "./state.js";
import { standsIn } from "/contracts/body-path.js";
import { surfaceText } from "./pick-format.js";
import { stepLocation, stepLabel } from "/contracts/step-locations.js";
import { materialForView } from "/contracts/materials.js";
import { camera, controls, saveCameraState, applyCameraState } from "./scene.js";
import { loadStepFile } from "./step.js";
import { mountScorecard } from "./scorecard-3d.js";
import { mountMissing } from "./missing-parts.js";
import { mountRelated } from "./related-nav.js";

// The models above the one on screen, outermost first. Reset whenever a move
// lands somewhere the trail doesn't explain — a fresh open, a Find that jumped
// sideways to another assembly.
let trail = [];

// One entry per step between files in the live walk. A component step carries
// the translation from the body in its parent assembly to the model opened for
// it; a related-model step carries no translation because it has no body in the
// parent picture. Entries beyond the current depth remain while browser Back is
// standing above them, so Forward can take the same view down again.
let legs = [];

function label(file) {
  return materialForView(state.materialCatalog, file, { finish: state.faucetFinish })?.description || stepLabel(file);
}

// Centre of a body or of the whole mounted model. Only the drawn body meshes
// contribute; x-ray edges and picker overlays are scene furniture.
function bodyCenter(name = null) {
  const names = Array.isArray(name) ? name : name ? [name] : null;
  const box = new THREE.Box3();
  for (const mesh of (state.currentGroup ? state.currentGroup.children : [])) {
    if (!mesh.isMesh || mesh.userData?.side !== "front") continue;
    if (names && !names.some(body => standsIn(mesh.name, body))) continue;
    box.expandByObject(mesh);
  }
  return box.isEmpty() ? null : box.getCenter(new THREE.Vector3());
}

// ── The path in the URL ─────────────────────────────────────────────────────
// THE HASH CARRIES THE WHOLE WALK, outermost first, so a reload or a pasted link
// lands where it says and with the way back out of it:
//
//   #step:manifold-layout%2Fenclosure-assembly.step/cold-core-layout%2Fcold-core-assembly.step
//
// Each step is percent-encoded, which takes the `/` out of a path and leaves the
// separator as the only bare one. A one-step path is a file on its own, which is
// what every link written before there were paths says and what the Find box and
// a card still write.
const STEP_PREFIX = "step:";

export function stepHash(files, { panel = null } = {}) {
  return STEP_PREFIX + files.map(encodeURIComponent).join("/") + (panel === "materials" ? "?panel=materials" : "");
}

const decode = (s) => { try { return decodeURIComponent(s); } catch { return s; } };

/** The models a `step:` hash names, outermost first. `raw` is undecoded. */
export function parseStepHash(raw) {
  const body = raw.slice(STEP_PREFIX.length).split("?")[0];
  const parts = body.split("/").map(decode);
  // A hand-typed path that never went through `stepHash` carries bare `/` and
  // splits into pieces that are not models — it is one file, and it says so by
  // having a piece that does not end in `.step`.
  return parts.length > 1 && parts.every((p) => /\.step$/i.test(stepLocation(p).file)) ? parts : [decode(body)];
}

// WHAT TO LIGHT ON ARRIVAL. A `step:` hash may close on `?find=<pick text>`,
// which the Find box runs once the model is drawn (pick-find.js
// findWhenMounted). Every path in the walk is percent-encoded, so the first
// bare `?` is where the walk ends.
export function stepFind(raw) {
  const q = raw.indexOf("?");
  return q < 0 ? null : new URLSearchParams(raw.slice(q + 1)).get("find");
}

// HOW MANY HISTORY ENTRIES STAND BETWEEN THE PAGE AND THIS MODEL. Dismissing the
// modal pops exactly these, so a walk three models deep closes in one go rather
// than stepping back up through the models it was reached by, and a model opened
// from a pasted link — which pushed nothing — closes without leaving the page.
//
// A drill adds one, and going back takes one off, so this counts where the walk
// stands rather than how far it has been: back twice and then close pops two,
// not four.
let pushed = 0;

export const walkDepth = () => pushed;

// The walk this file is the end of. `files` is outermost first and includes the
// model being shown, so a one-step walk is a model opened on its own.
export function setTrail(files, pushedHistory = false) {
  trail = files.slice(0, -1);
  legs = new Array(Math.max(0, files.length - 1)).fill(null);
  pushed = pushedHistory ? 1 : 0;
  syncCrumb(files[files.length - 1]);
}

// ── Breadcrumb ──────────────────────────────────────────────────────────────
// Stands at the left of the workspace toolbar while there is a trail to show;
// the toolbar carries no title.

// WHAT THE PICTURE CAME OFF, ON THE THING THAT NAMES THE PICTURE. The route says `step:` and
// the name says `.step`, and for the fluted pieces neither is what was drawn — the payload
// beside the solid carries the show surface and the solid does not. `surfaceText` is the
// sentence, said on hover where there is room for it.
function surfaceOfOpen(file) {
  return surfaceText(file, state.mountedDetail && state.mountedDetail.surface);
}

function syncCrumb(file, parents = trail) {
  const wrapper = state.currentCadWrapper;
  if (!wrapper) return;
  const context = wrapper.closest(".cad-workspace")?.querySelector(".cad-context") || wrapper;
  let crumb = context.querySelector(".cad-crumb");

  // Nothing above this model: the crumb stands empty rather than
  // hidden-but-still-reading as the last walk taken.
  if (!trail.length) {
    if (crumb) { crumb.classList.remove("show"); crumb.textContent = ""; }
    return;
  }
  if (!crumb) {
    crumb = document.createElement("div");
    crumb.className = "cad-crumb";
    crumb.setAttribute("aria-label", "Breadcrumb");
    context.appendChild(crumb);
  }
  crumb.textContent = "";
  parents.forEach((ancestor, i) => {
    const btn = document.createElement("button");
    btn.type = "button";
    btn.className = "cad-crumb-step";
    btn.textContent = label(ancestor);
    btn.title = `Back to ${ancestor}`;
    // Walking history rather than loading directly, so the entries this drill
    // pushed come off the stack with it.
    btn.addEventListener("click", () => history.go(-(trail.length - i)));
    crumb.appendChild(btn);
    const sep = document.createElement("span");
    sep.className = "cad-crumb-sep";
    sep.textContent = "/";
    crumb.appendChild(sep);
  });
  const here = document.createElement("span");
  here.className = "cad-crumb-here";
  here.textContent = label(file);
  here.title = surfaceOfOpen(file);
  crumb.appendChild(here);
  crumb.classList.add("show");
  crumb.scrollLeft = crumb.scrollWidth;
}

// ── The move ────────────────────────────────────────────────────────────────
// Everything the open modal shows that belongs to a particular file, brought
// over to `file`: its camera, breadcrumb, scorecard bar and the port/box chips
// that bar mounts, and which file the editor writes to. A component step
// carries the live camera in either direction; every unrelated move takes the
// camera stored for its file.
async function showStep(file, push, view = null, { preview = false, target = null, retarget = false } = {}) {
  const from = state.mountedDetail?.file || state.currentDetail?.file;
  if (!from || (file === from && !retarget)) return false;
  if (!preview) state.materialPanel?.applyRoute();
  if (state.mountedDetail?.file === from) saveCameraState(from);
  const keepNonPreview = retarget && file === from && state.currentDetail && !state.currentDetail.preview;
  const detail = state.currentDetail = { type: "step", file, preview: keepNonPreview ? false : preview };
  if (push) {
    location.hash = stepHash([...trail, file]);
    pushed += 1;
  }

  await loadStepFile(file, { preserveCamera: !!view, target });
  if (state.currentDetail !== detail || state.mountedDetail?.file !== file) return false;

  if (view) {
    // Stand in the same place relative to the opened body even when its source
    // file uses its own origin instead of the assembly's machine coordinates.
    // A breadcrumb already carries that step's shift; a new component drill
    // derives it from the two bodies while both ends are known.
    const destination = view.shift ? null : bodyCenter();
    const shift = view.shift
      ? view.shift.clone()
      : destination && view.anchor
        ? destination.sub(view.anchor)
        : new THREE.Vector3();
    camera.position.copy(view.position).add(shift);
    camera.up.copy(view.up);
    controls.target.copy(view.target).add(shift);
    controls.update();
    saveCameraState(file);
    view.appliedShift = shift.clone();
  } else if (!state.currentGroup?.userData.focusedTarget && !state.currentGroup?.userData.instanceView) {
    applyCameraState(file);
  }
  const parents = detail.preview ? [] : trail;
  syncCrumb(file, parents);
  if (state.currentCadWrapper) {
    mountScorecard(state.currentCadWrapper, file);
    mountMissing(state.currentCadWrapper, file);
    mountRelated(state.currentCadWrapper, file, parents);
  }
  return true;
}

// A location preview changes the existing canvas without navigating away from its material.
export async function previewStep(file, { target = null, retarget = false } = {}) {
  return showStep(file, false, null, { preview: true, target, retarget });
}

// Opening a preview adds the navigation entry its background model load did not add.
export function enterStepPreview(file, parents) {
  if (state.currentDetail?.file === file) state.currentDetail.preview = false;
  trail = [...parents];
  legs = new Array(trail.length).fill(null);
  const path = [...trail, file];
  history.pushState({ materialPath: path }, "", "#" + stepHash(path));
  pushed += 1;
  syncCrumb(file);
}

async function drill(file, view = null) {
  const from = state.mountedDetail && state.mountedDetail.file;
  if (!from || file === from) return;
  legs.length = trail.length;
  const leg = { from, to: file, shift: null };
  legs.push(leg);
  trail.push(from);
  if (!(await showStep(file, true, view))) {
    trail.pop();
    legs.pop();
    return;
  }
  if (view && view.appliedShift) leg.shift = view.appliedShift.clone();
}

// A neighbouring or otherwise-related model keeps the view stored for that
// model; it has no body in the current picture to inherit a view from.
export async function drillTo(file) {
  return drill(file);
}

// Opening a component is a subtraction in the current shot. The camera keeps
// its position, roll and orbit point relative to that body while the assembly
// around it disappears. `anchor` carries the translation between an assembly's
// machine coordinates and a source model's own origin.
export async function drillToComponent(file, component) {
  const anchor = bodyCenter(component);
  return drill(file, {
    position: camera.position.clone(),
    up: camera.up.clone(),
    target: controls.target.clone(),
    anchor,
  });
}

// The live view carried across a known run of component steps. A descent adds
// each parent-to-child translation; an ascent subtracts it. A path containing
// a related-model step has no common body to hold in frame and keeps that
// file's own saved camera instead.
function viewAcrossWalk(files) {
  const current = state.mountedDetail && state.mountedDetail.file;
  if (!current) return null;
  const here = [...trail, current];
  const down = here.length < files.length
    && here.every((file, i) => files[i] === file);
  const up = files.length < here.length
    && files.every((file, i) => here[i] === file);
  if (!down && !up) return null;

  const start = Math.min(here.length, files.length) - 1;
  const end = Math.max(here.length, files.length) - 1;
  const path = down ? files : here;
  const crossed = legs.slice(start, end);
  if (crossed.length !== end - start || crossed.some((leg, i) =>
    !leg || !leg.shift || leg.from !== path[start + i] || leg.to !== path[start + i + 1])) {
    return null;
  }

  const shift = new THREE.Vector3();
  for (const leg of crossed) shift.add(leg.shift);
  if (up) shift.multiplyScalar(-1);
  return {
    position: camera.position.clone(),
    up: camera.up.clone(),
    target: controls.target.clone(),
    shift,
  };
}

// popstate landed on another STEP with this modal already open. Same move, no
// new history entry — and the trail is taken from the URL rather than guessed
// against it, so forward, back and a pasted path all leave it describing what
// is shown. `files` is the whole walk, outermost first.
export async function routeToStep(files, target = null, historyDepth = null) {
  const file = files[files.length - 1];
  const view = viewAcrossWalk(files);
  // The move is one history entry per level, so the levels it crosses are the
  // entries it crosses — forwards or back.
  pushed = historyDepth ?? Math.max(0, pushed + (files.length - 1) - trail.length);
  trail = files.slice(0, -1);
  await showStep(file, false, view, { target });
  syncCrumb(file);
}

// A file swap that isn't a drill — the Find box jumping to where a pick lives.
// The trail can't describe it, so it says nothing rather than something wrong.
// `pushed` is left where it is on purpose: the jump replaces the entry it lands
// on rather than adding one, so the entries the walk already pushed are still
// under it and still have to come off when the modal closes.
export async function jumpToStep(file, { target = null, replace = true } = {}) {
  trail = [];
  legs = [];
  const moved = await showStep(file, false, null, { target });
  if (moved && replace) history.replaceState(null, "", "#" + stepHash([file]));
  else syncCrumb(file);
  return moved;
}

// A style is the same faucet in the same coordinate frame. It replaces this
// entry in the walk and keeps the live camera, roll, zoom and orbit point.
export async function switchStepVariant(file) {
  const from = state.mountedDetail?.file;
  const moved = await showStep(file, false, {
    position: camera.position.clone(), up: camera.up.clone(),
    target: controls.target.clone(), shift: new THREE.Vector3(),
  });
  if (moved) {
    history.replaceState(null, "", "#" + stepHash([...trail, file]));
  } else if (state.currentDetail?.file === file && state.mountedDetail?.file === from) {
    state.currentDetail = { type: "step", file: from };
    const loading = state.currentCadWrapper?.querySelector(".cad-loading");
    if (loading) loading.style.display = "none";
  }
  return moved;
}
