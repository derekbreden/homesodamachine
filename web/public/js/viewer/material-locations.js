// Location browsing reuses the open canvas to preview each installed unit and its assembly.
import { state } from "./state.js";
import { camera, controls } from "./scene.js";
import { previewStep } from "./step-nav.js";
import { clearHighlight, scenePartNames } from "./part-highlight.js";
import { clearComponentSelection } from "./component-picker.js";
import { clearInstancePreview, enterInstance } from "./instance-view.js";
import { matchesBody } from "/contracts/materials.js";
import { instanceBody } from "/contracts/features.js";

const el = (tag, className, text) => {
  const node = document.createElement(tag);
  if (className) node.className = className;
  if (text !== undefined) node.textContent = text;
  return node;
};

export function makeMaterialLocations({
  material,
  initialAssembly = null,
  initialInstance = null,
  cameFromPart = false,
  soloFile = null,
  canIsolate = false,
  beforeScene,
  onEnter,
  onOpenSolo,
  onLocationChange,
}) {
  const origin = { file: state.currentDetail?.file, position: camera.position.clone(),
    target: controls.target.clone(), up: camera.up.clone() };
  const node = el("section", "material-locations");
  node.setAttribute("aria-label", "Installed locations");
  node.dataset.material = material;
  const title = el("h3", "", "Locations"), assembly = el("select", "location-assembly");
  assembly.setAttribute("aria-label", "Preview assembly"); assembly.hidden = true;
  const controlsRow = el("div", "location-controls");
  const previous = el("button", "location-previous", "←"), position = el("span", "location-position"), next = el("button", "location-next", "→");
  previous.setAttribute("aria-label", "Previous location"); next.setAttribute("aria-label", "Next location");
  const all = el("button", "location-all", "All locations"); all.setAttribute("aria-pressed", "false");
  for (const button of [previous, next, all]) button.type = "button";
  controlsRow.append(previous, position, next, all); controlsRow.hidden = true;
  const label = el("strong", "location-label"), path = el("p", "material-path location-path");
  const actionsRow = el("div", "location-actions"); actionsRow.hidden = true;
  const go = el("a", "location-go", "Inspect in assembly"); go.hidden = true;
  const solo = el("button", "location-solo", "Open part alone"); solo.type = "button"; solo.hidden = true;
  actionsRow.append(go, solo);
  const list = el("ul", "location-list"); list.setAttribute("role", "list"); list.hidden = true;
  const note = el("p", "material-scope", "Finding installed locations…"); note.setAttribute("role", "status");
  node.append(title, assembly, controlsRow, label, path, actionsRow, list, note);
  let groups = [], groupIndex = 0, at = 0, disposed = false, generation = 0, framed = 0;
  let viewedGroup = null, renderedListGroup = null;
  let wantedAssembly = initialAssembly, wantedInstance = initialInstance;
  let waitResolve = null;
  let ready = Promise.resolve(false), finishPreview = () => {};
  const current = () => groups[groupIndex];
  const selection = () => current() && at >= 0 ? { group: current(), instance: current().instances[at] } : null;
  const bodies = () => current() ? (at < 0 ? current().instances : [current().instances[at]]).flatMap(instance => instance.bodies) : [];

  function cancelWait() {
    if (!waitResolve) return;
    const done = waitResolve;
    waitResolve = null;
    done();
  }

  function matchesInstance(inst, targetName) {
    if (!targetName || !inst) return false;
    return inst.name === targetName
      || Boolean(inst.bodies?.some(body => matchesBody(targetName, body) || matchesBody(body, targetName)));
  }

  function findGroupIndex(targetAssembly, targetInstance) {
    if (targetAssembly) {
      const idx = groups.findIndex(group => group.assembly === targetAssembly);
      if (idx >= 0) return idx;
    }
    if (targetInstance && targetInstance !== "all") {
      const idx = groups.findIndex(group => group.instances.some(inst => matchesInstance(inst, targetInstance)));
      if (idx >= 0) return idx;
    }
    const mountedIdx = groups.findIndex(group => group.file === state.mountedDetail?.file);
    return mountedIdx >= 0 ? mountedIdx : 0;
  }

  function findInstanceIndex(group, targetInstance) {
    if (!group) return 0;
    const defaultIndex = group.instances.length > 1 ? -1 : 0;
    if (!targetInstance || targetInstance === "all") return defaultIndex;
    const idx = group.instances.findIndex(inst => matchesInstance(inst, targetInstance));
    return idx >= 0 ? idx : defaultIndex;
  }

  function renderList(group, scrollActive = false) {
    const count = group.instances.length;
    list.hidden = count < 2;
    if (count < 2) {
      if (renderedListGroup) { list.replaceChildren(); renderedListGroup = null; }
      return;
    }
    if (renderedListGroup !== group) {
      list.replaceChildren();
      group.instances.forEach((inst, index) => {
        const li = document.createElement("li");
        const button = el("button", "location-item");
        button.type = "button";
        button.dataset.index = String(index);
        button.dataset.instance = inst.name;
        button.append(
          el("span", "location-item-index", String(index + 1)),
          el("span", "location-item-name", inst.label),
        );
        const subPath = (inst.path || []).filter((step, i) => !(i === 0 && step === group.label));
        if (subPath.length) {
          button.append(el("span", "location-item-sub", subPath.join(" › ")));
        }
        button.addEventListener("click", () => {
          if (at === index) return;
          at = index;
          requestPreview();
        });
        li.append(button);
        list.append(li);
      });
      renderedListGroup = group;
    }
    let activeButton = null;
    for (const button of list.querySelectorAll(".location-item")) {
      const active = Number(button.dataset.index) === at;
      button.classList.toggle("is-active", active);
      if (active) {
        button.setAttribute("aria-current", "true");
        activeButton = button;
      } else {
        button.removeAttribute("aria-current");
      }
    }
    if (scrollActive && activeButton) activeButton.scrollIntoView({ block: "nearest" });
  }

  function describe({ scrollActive = false } = {}) {
    const group = current(), item = selection()?.instance;
    if (!group) return;
    const count = group.instances.length;
    controlsRow.hidden = false;
    previous.disabled = next.disabled = count < 2;
    all.hidden = count < 2;
    all.setAttribute("aria-pressed", String(at < 0));
    position.textContent = at < 0 ? `All ${count}` : `${at + 1} / ${count}`;
    label.textContent = item?.label || "All locations";
    path.textContent = [group.label, ...(item?.path || [])].join(" › ");
    go.hidden = !item;
    if (item) {
      go.href = item.url;
      go.textContent = `Inspect in ${group.label}`;
    }
    solo.hidden = !((soloFile && soloFile !== group.file) || (canIsolate && (item || group.instances.length)));
    actionsRow.hidden = go.hidden && solo.hidden;
    renderList(group, scrollActive);
    node.dataset.instance = item?.name || "";
    onLocationChange?.({
      group,
      instance: item || null,
      index: at,
      count,
      multiAssembly: groups.length > 1,
    });
  }

  function draw() {
    const group = current();
    if (disposed || !group || state.mountedDetail?.file !== group.file) return;
    if (framed === generation && viewedGroup === state.currentGroup) return;
    const mounted = scenePartNames();
    const bindings = bodies();
    const manifest = state.currentGroup?.userData.sharedHead;
    const available = manifest ? manifest.meshes.flatMap(node =>
      node.entries?.map(entry => instanceBody(entry.name)) || [node.name]) : [...mounted];
    const names = [...new Set(available.filter(name => bindings.some(body => matchesBody(name, body))))];
    if (!names.length || !names.every(name => mounted.has(name))) return;
    const locations = at < 0 ? group.instances.map(instance =>
      names.filter(name => instance.bodies.some(body => matchesBody(name, body)))) : [names];
    enterInstance(null, { members: names, locations, fly: framed !== generation, preview: true });
    framed = generation;
    viewedGroup = state.currentGroup;
    note.textContent = "";
    finishPreview(true);
  }

  function sync(event) {
    draw();
    if (waitResolve) {
      const group = current();
      if (disposed || framed === generation || event?.detail?.complete || state.currentDetail?.file !== group?.file) {
        cancelWait();
      }
    }
  }

  async function preview({ scrollActive = false } = {}) {
    const group = current();
    if (disposed || !group) return;
    const run = ++generation;
    cancelWait();
    finishPreview(false);
    ready = new Promise(resolve => { finishPreview = resolve; });
    describe({ scrollActive });
    note.textContent = "Loading location preview…";
    clearComponentSelection();
    beforeScene(group.file);
    draw();
    if (framed === run) return;
    const names = bodies(), sameFile = state.mountedDetail?.file === group.file;
    const loadingSameFile = !sameFile && state.currentDetail?.file === group.file;
    if (loadingSameFile) {
      await new Promise(resolve => { waitResolve = resolve; });
    } else if (!sameFile || state.currentGroup?.userData.sceneLoading) {
      await previewStep(group.file, { target: { bodies: names }, retarget: sameFile });
    }
    if (disposed || run !== generation) return;
    draw();
    if (framed !== run) {
      note.textContent = "The location model could not be loaded.";
      finishPreview(false);
    }
  }

  const requestPreview = (opts) => preview(opts);
  previous.addEventListener("click", () => { at = at <= 0 ? current().instances.length - 1 : at - 1; requestPreview({ scrollActive: true }); });
  next.addEventListener("click", () => { at = (at + 1) % current().instances.length; requestPreview({ scrollActive: true }); });
  all.addEventListener("click", () => { at = at < 0 ? 0 : -1; requestPreview(); });
  assembly.addEventListener("change", () => {
    groupIndex = Number(assembly.value);
    at = findInstanceIndex(current(), null);
    requestPreview();
  });
  solo.addEventListener("click", () => {
    const group = current();
    const picked = selection();
    const chosen = picked
      ? { ...picked, fromAll: false }
      : group?.instances.length
        ? { group, instance: group.instances[0], fromAll: true }
        : null;
    onOpenSolo?.(chosen);
  });
  async function enter() {
    const run = generation;
    if (!await ready) return;
    const chosen = selection();
    if (!disposed && run === generation && chosen) onEnter(chosen.group, chosen.instance);
  }
  go.addEventListener("click", event => {
    if (event.metaKey || event.ctrlKey || event.shiftKey || event.altKey) return;
    event.preventDefault();
    enter();
  });

  function selectInstance(name, targetAssembly) {
    wantedInstance = name || null;
    if (targetAssembly !== undefined) wantedAssembly = targetAssembly;
    if (!groups.length || disposed) return;
    const nextGroup = findGroupIndex(wantedAssembly, wantedInstance);
    const nextAt = findInstanceIndex(groups[nextGroup], wantedInstance);
    const changed = nextGroup !== groupIndex || nextAt !== at;
    groupIndex = nextGroup;
    at = nextAt;
    assembly.value = groupIndex;
    if (changed) requestPreview();
    else describe();
  }

  async function discover() {
    try {
      const response = await fetch(`/api/material-instances/${encodeURIComponent(material)}?finish=${encodeURIComponent(state.faucetFinish)}`);
      if (!response.ok) throw new Error("Installed locations unavailable");
      const result = await response.json();
      if (disposed) return;
      groups = result.groups;
      if (!groups.length) { note.textContent = "No installed locations drawn in an assembly."; return; }
      groupIndex = findGroupIndex(wantedAssembly, wantedInstance);
      at = findInstanceIndex(groups[groupIndex], wantedInstance);
      assembly.replaceChildren();
      for (const [index, group] of groups.entries()) {
        const option = el("option", "", group.label); option.value = index; assembly.append(option);
      }
      assembly.value = groupIndex; assembly.hidden = groups.length < 2;
      await requestPreview();
    } catch {
      if (disposed) return;
      note.textContent = "Installed locations could not be loaded. ";
      const retry = el("button", "location-retry", "Retry"); retry.type = "button";
      retry.addEventListener("click", () => { note.textContent = "Finding installed locations…"; discover(); });
      note.append(retry);
    }
  }
  discover();
  return { material, node, selection, bodies, enter, selectInstance, sync,
    async dispose({ restore = false, keepView = false, keepHighlight = false } = {}) {
      if (disposed) return;
      disposed = true; generation++;
      cancelWait();
      finishPreview(false);
      if (!keepHighlight) clearHighlight({ owner: "materials" });
      if (!keepView) clearInstancePreview();
      if (!restore || !cameFromPart || !origin.file || origin.file === current()?.file
          || state.currentDetail?.file !== current()?.file) return;
      beforeScene(origin.file);
      await previewStep(origin.file);
      if (state.mountedDetail?.file !== origin.file || state.currentDetail?.file !== origin.file) return;
      camera.position.copy(origin.position); camera.up.copy(origin.up); controls.target.copy(origin.target);
      controls.update();
    },
  };
}
