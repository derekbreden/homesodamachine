// The material panel connects a selected material's contents, records and geometry in its model context.
import { state } from "./state.js";
import { holdCameraPose } from "./scene.js";
import { materialIndex, materialForFile, materialForComponent, materialForView, ownStepModel, hasDrawnLocation, explodeBom, bomItems, bomCountText, bomCounts, materialDocuments, materialUses, occurrenceBodies, occurrenceForBody, matchesBody } from "/contracts/materials.js";
import { HSM_EVENTS } from "/contracts/client-events.js";
import { instanceBody } from "/contracts/features.js";
import { highlightParts, clearHighlight, leaveHighlight, scenePartNames } from "./part-highlight.js";
import { clearComponentSelection, hiddenContainsBody } from "./component-picker.js";
import { instancesInScene, locationMaterialHash, membersOfInstance } from "/contracts/material-instances.js";
import { materialTab } from "/contracts/material-tabs.js";
import { makeMaterialLocations } from "./material-locations.js";
import { clearInstancePreview, clearMaterialView, enterInstance, uncoverMaterialParts } from "./instance-view.js";
import { openMaterial, materialHash, resolveLocationFile } from "./material-nav.js";
import { makeMaterialSearch } from "./material-search.js";
import { sceneFeatures } from "./features.js";
import { componentLocation, stepLabel, stepLocation } from "/contracts/step-locations.js";
import { mountMaterialDrawing } from "./material-drawing.js";
import { mountMaterialSheet } from "./material-sheet.js";
import { rollupCost, directCost, laborUsd, money, duration, runText, COST_KINDS } from "/contracts/part-costs.js";
import { planMaterial, stockSummary } from "/contracts/material-stock.js";
import { fittedState } from "/contracts/fitted.js";

const el = (tag, className, text) => {
  const node = document.createElement(tag);
  if (className) node.className = className;
  if (text !== undefined) node.textContent = text;
  return node;
};
const options = () => ({ finish: state.faucetFinish });
// A printed part's standing in the fitted record, as one short line: fitted with the day and
// Derek's words a click away, or not fitted yet.
function fittedLine(fit) {
  if (!fit.fitted) return el("p", "material-fitted not-yet", "Not fitted yet");
  const line = el("details", "material-fitted");
  line.append(el("summary", "", `Fitted · ${fit.rows[0].date}`));
  for (const row of fit.rows) {
    line.append(el("blockquote", "", `“${row.said}”`), el("p", "material-fitted-note", [row.date, row.tried].filter(Boolean).join(" · ")));
  }
  return line;
}
const quantity = (q, unit = "ea") => q == null ? "As required" : `${Number(q.toFixed(3))} ${unit}`;
const pathKey = (path) => path.map((item) => `${item.material}:${item.occurrence}`).join("/");
const docHref = (path) => "/read/" + path;
// Costs appear for the finished unit and everything in it; tooling and
// references have no per-unit cost.
const costedIds = () => new Set(state.materialCatalog?.costs?.costed || []);
const percent = (part, whole) => whole > 0 ? `${Math.max(0, Math.min(100, part / whole * 100)).toFixed(2)}%` : "0%";

// Parts and labor as one bar: orange for what is bought, cut, printed or used up,
// blue for attended time — the split the cost page draws for the whole unit.
function costBar(cost, scale = cost.usd) {
  const bar = el("span", "cost-split");
  bar.setAttribute("aria-hidden", "true");
  const parts = el("i", "p"), labor = el("i", "l");
  parts.style.width = percent(cost.parts, scale); labor.style.width = percent(cost.labor, scale);
  bar.append(parts, labor);
  return bar;
}
const costKey = (kind, text) => {
  const item = el("span", "material-cost-key");
  item.append(el("i", kind === "labor" ? "cost-key l" : "cost-key"), text);
  return item;
};

export function mountMaterialPanel(workspace, { file = null, material = null } = {}) {
  const panel = el("aside", "material-panel");
  panel.setAttribute("aria-label", "Material explorer");
  workspace.append(panel);
  const wrapper = workspace.querySelector(".cad-wrapper");
  const toggle = wrapper ? el("button", "materials-toggle", "Materials") : null;
  const sheet = wrapper ? mountMaterialSheet({ workspace, panel }) : null;
  let panelDirty = false, detailFrame = 0, detailTask = 0;
  function setOpen(open) {
    workspace.classList.toggle("materials-open", open);
    toggle?.setAttribute("aria-expanded", String(open));
    sheet?.setOpen(open);
    if (open && panelDirty) render();
  }
  if (toggle) {
    toggle.type = "button";
    toggle.addEventListener("click", () => {
      const open = !workspace.classList.contains("materials-open");
      if (open) drawingView?.closeInspection();
      setOpen(open);
      if (!open) keepSelection();
    });
    workspace.querySelector(".cad-header-actions").append(toggle);
    setOpen(false);
  }
  const viewHost = wrapper || workspace.querySelector(".material-record-stage");
  const drawingView = viewHost ? mountMaterialDrawing(viewHost, { hideMaterials: () => setOpen(false), recordOnly: !wrapper }) : null;
  const contextHost = workspace.querySelector(".cad-context");
  const locationTitle = contextHost ? el("span", "cad-location-title") : null;
  if (locationTitle) contextHost.prepend(locationTitle);
  let locationTitleText = "";
  let root = material || materialForView(state.materialCatalog, file, options())?.id;
  let selected = root, selectedPath = [], tab = null;
  let selectedBody = null;
  let activeInstance = null, activeAssembly = null, locationCameFromPart = false;
  let sortByCost = false;
  const expanded = new Set();
  let lastFile = file;
  const scroll = el("div", "material-panel-scroll");
  function revealMaterialFocus() {
    const focus = scroll.querySelector(".material-tree-focus");
    if (!focus) return;
    const observer = new IntersectionObserver(([entry]) => {
      observer.disconnect();
      if (focus.isConnected && workspace.classList.contains("materials-open") && entry.intersectionRatio < 1) {
        focus.scrollIntoView({ block: "nearest" });
      }
    }, { root: scroll, threshold: 1 });
    observer.observe(focus);
  }
  const headHost = el("div", "material-head-host"), tabsHost = el("div", "material-tabs-host");
  const search = makeMaterialSearch({ compact: true, featuresInView: sceneFeatures });
  panel.append(search, headHost, tabsHost, scroll);
  let disposed = false;
  // A selection made while its model is still loading waits here for STEP_MOUNTED.
  let pending = null;
  let status = "";
  // The selection came from a click in the model rather than from this pane or a search.
  let modelPick = false;
  let locations = null, pendingInstance = null, pendingSection = null;
  const recordsVersion = () => state.materialCatalogTag || state.materialCatalog;
  let shownRecords = recordsVersion();
  const isIsolatedComponentView = () => Boolean(
    lastFile && stepLocation(lastFile).component
    && materialForView(state.materialCatalog, lastFile, options())?.id === root
  );
  function contextPaths() {
    if (!lastFile || isIsolatedComponentView()) return [];
    const parent = materialForFile(state.materialCatalog, lastFile);
    if (!parent || parent.id === root) return [];
    const occurrences = explodeBom(state.materialCatalog, parent.id, options())
      .filter((r) => r.material.id === root)
      .map((r) => r.path);
    if (occurrences.length) return occurrences;
    const relation = parent.relations?.find((r) => r.material === root && r.bodies?.length);
    return relation ? [[relation]] : [];
  }
  const bindingsFor = (path, names) => {
    const prefixes = contextPaths();
    if (!prefixes.length) return occurrenceBodies(state.materialCatalog, path, names, options());
    return [...new Set(prefixes.flatMap((prefix) =>
      occurrenceBodies(state.materialCatalog, [...prefix, ...path], names, options())))];
  };

  // A material chosen in the panel or from search is framed with its obstructions hidden.
  // The model's own material opens whole, and a canvas pick keeps the reader's camera.
  function hasSubject() {
    return Boolean(selectedBody || selectedPath.length || selected !== root || contextPaths().length);
  }
  function subjectNames(names) {
    if (selectedBody) return [...names].filter((name) => hiddenContainsBody(selectedBody, name));
    if (selectedPath.length) return bindingsFor(selectedPath, names);
    if (selected !== root) {
      const relation = materialIndex(state.materialCatalog).get(root)?.relations?.find((r) => r.material === selected && r.bodies?.length);
      return relation ? [...names].filter((name) => relation.bodies.some((body) => matchesBody(name, body))) : [];
    }
    return [...new Set(contextPaths().flatMap((path) =>
      occurrenceBodies(state.materialCatalog, path, names, options())))];
  }

  // Bring the model into line with the panel. `fly` frames a new selection, or flies back out
  // to the view from before one that ended; a pick made in the model keeps the camera where
  // the reader has it.
  function show({ fly = true, hold = fly ? true : null } = {}) {
    if (disposed || !lastFile || locations || pendingInstance) return;
    if (state.mountedDetail?.file !== lastFile) {
      pending = { fly, hold };
      setStatus(hasSubject() ? "The model is loading." : "");
      return;
    }
    if (!hasSubject()) {
      pending = null;
      clearMaterialView();
      setStatus("");
      if (fly) leaveHighlight({ owner: "materials" });
      else clearHighlight({ owner: "materials" });
      return;
    }
    const mounted = scenePartNames(), view = state.currentGroup?.userData;
    const names = subjectNames(mounted);
    if (!modelPick && view?.sceneLoading) {
      const available = view.sharedHead?.meshes.flatMap(node =>
        node.entries?.map(entry => instanceBody(entry.name)) || [node.name]);
      if (!names.length || (available && subjectNames(available).some(name => !mounted.has(name)))) {
        pending = { fly, hold };
        setStatus("The model is loading.");
        return;
      }
    }
    pending = null;
    if (!modelPick && names.length) {
      if (hold) holdCameraPose();
      uncoverMaterialParts(selected, names, { fly });
    } else clearMaterialView();
    highlightParts(names, {
      owner: "materials", onRelease: released, fly: false,
      fill: !modelPick, visibleOnly: true, hold: modelPick || hold === false ? false : null,
      onDraw: (drawn) => setStatus(modelPick ? ""
        : !names.length ? "This material has no drawn geometry in the current model."
        : drawn.shown ? "All visible occurrences highlighted in this model."
        : drawn.hidden ? "Hidden in this view." : ""),
    });
  }

  function setStatus(text) {
    status = text;
    let note = panel.querySelector(".material-selection-note");
    if (!text) { note?.remove(); return; }
    const tree = tab === "structure" && scroll.querySelector(".bom-tree");
    if (!note && tree) {
      note = el("p", "material-selection-note"); note.setAttribute("role", "status");
      tree.parentElement.prepend(note);
    }
    if (note) note.textContent = text;
  }

  function updateHeaderTitle(current, rootMaterial) {
    if (!locationTitle) return;
    if (locations && locationTitleText) {
      locationTitle.textContent = locationTitleText;
    } else {
      locationTitle.textContent = current?.description || rootMaterial?.description || (lastFile ? stepLabel(lastFile) : "");
    }
  }

  // The material this panel is open on. A material shown inside a larger model gives way to
  // that model's own; the URL follows, so a reload opens what is shown.
  function reroot(id) {
    const open = workspace.classList.contains("materials-open");
    history.replaceState(history.state, "", "#" + materialHash(id, { panel: open ? "materials" : null }));
    activeInstance = null; activeAssembly = null; locationCameFromPart = false;
    root = id; selected = id; selectedPath = []; selectedBody = null; expanded.clear(); tab = null;
  }

  function setRoot(id, { preserveLocation = false, deferShow = false } = {}) {
    if (!(preserveLocation && locations?.material === id)) stopLocations();
    pendingInstance = null;
    activeInstance = null; activeAssembly = null; locationCameFromPart = false;
    lastFile = state.currentDetail?.type === "step" ? state.currentDetail.file : lastFile;
    clearComponentSelection();
    modelPick = false;
    root = id; selected = id; selectedPath = []; selectedBody = null; expanded.clear(); tab = null;
    render();
    if (!deferShow) show();
  }

  // `fromModel`: the reader picked it in the model, so the camera stays, the model stays
  // opaque and the picker keeps its own mark on the body clicked.
  function select(id, path = [], { fromModel = false } = {}) {
    pendingSection = null;
    if (locations?.material !== id) stopLocations();
    if (!fromModel) {
      clearComponentSelection();
      activeInstance = null;
      activeAssembly = null;
    }
    modelPick = fromModel;
    if (!fromModel) sheet?.reveal();
    selectedBody = null;
    selected = id; selectedPath = path;
    render({ fromPick: fromModel });
    if (!fromModel && workspace.classList.contains("materials-open")) revealMaterialFocus();
    show({ fly: !fromModel });
  }

  // One level up from the selection: the BOM item holding it, then the material this panel is
  // open on, then — for a material shown inside a larger model — that model's own material.
  function parentOfSelection() {
    const index = materialIndex(state.materialCatalog);
    if (selectedPath.length > 1) {
      const path = selectedPath.slice(0, -1);
      const material = index.get(path.at(-1).material);
      return material ? { material, path } : null;
    }
    if (selectedBody || selected !== root) return index.has(root) ? { material: index.get(root), path: [] } : null;
    const model = contextPaths().length ? materialForFile(state.materialCatalog, lastFile) : null;
    return model ? { material: model, path: [], reroot: true } : null;
  }
  function up() {
    const parent = parentOfSelection();
    if (!parent) return;
    if (parent.reroot) reroot(parent.material.id);
    select(parent.material.id, parent.path);
  }

  // Let go of the selection altogether: back to the model's own material with nothing picked
  // out, flying back to the view from before it unless the reader let go in the model.
  // Answers whether there was a selection to let go of.
  function leave({ fromModel = false } = {}) {
    const marked = !fromModel && clearComponentSelection();
    clearInstancePreview();
    if (!hasSubject()) return marked;
    const model = contextPaths().length ? materialForFile(state.materialCatalog, lastFile) : null;
    if (model) reroot(model.id);
    activeInstance = null; activeAssembly = null;
    selectedBody = null; selected = root; selectedPath = []; modelPick = false;
    render({ fromPick: fromModel });
    show({ fly: !fromModel });
    return true;
  }

  function stopLocations(options) {
    const previous = locations;
    locations = null;
    locationTitleText = "";
    return previous?.dispose(options);
  }

  // Closing Materials carries its installed selection into the ordinary component view.
  async function keepSelection() {
    if (locations) {
      if (locations.selection()) await locations.enter();
      return;
    }
    if (modelPick || !hasSubject()) return;
    const names = subjectNames(scenePartNames());
    const model = materialForFile(state.materialCatalog, lastFile);
    const units = model && instancesInScene(state.materialCatalog, model.id, selected, [...scenePartNames()], options())
      .filter(instance => instance.bodies.every(body => names.includes(body)));
    if (units?.length === 1 || selectedBody) {
      const name = selectedBody || units[0].name;
      if (model) history.replaceState(history.state, "", "#" + materialHash(model.id, { instance: name }));
      await enterInstance(name, { members: selectedBody ? names : units[0].bodies, fly: false });
    } else show({ fly: false, hold: false });
  }

  function showInstalled() {
    if (!pendingInstance || state.mountedDetail?.file !== lastFile) return;
    const wanted = pendingInstance;
    const mounted = scenePartNames(), group = state.currentGroup;
    if (group?.userData.sceneLoading && ![...mounted].some(name => matchesBody(name, wanted.name))) return;
    const names = group?.userData.sharedHead?.meshes.flatMap(node =>
      node.entries?.map(entry => entry.name) || [node.name]) || [...mounted];
    const members = membersOfInstance(state.materialCatalog, lastFile, wanted.name, names, options());
    if (group?.userData.sceneLoading && (!members.length || !members.every(name => mounted.has(name)))) return;
    pendingInstance = null;
    if (members.length) enterInstance(wanted.name, { members, fly: wanted.fly });
  }

  // Reset and other selection surfaces release the panel's selection and its temporary hides.
  function released() {
    clearMaterialView();
    clearInstancePreview();
    if (disposed || !hasSubject()) return;
    clearComponentSelection();
    const model = contextPaths().length ? materialForFile(state.materialCatalog, lastFile) : null;
    if (model) reroot(model.id);
    activeInstance = null; activeAssembly = null;
    selectedBody = null; selected = root; selectedPath = []; status = ""; modelPick = false;
    render();
  }

  function materialLink(m, label = m.description, view = { panel: "materials" }) {
    const link = el("a", "material-link", label);
    link.href = "/parts#" + materialHash(m.id, view);
    link.addEventListener("click", (event) => {
      if (event.metaKey || event.ctrlKey || event.shiftKey || event.altKey) return;
      event.preventDefault(); openMaterial(m.id, true, view);
    });
    return link;
  }

  function render({ fromPick = false, resetScroll = false } = {}) {
    cancelAnimationFrame(detailFrame);
    clearTimeout(detailTask);
    panelDirty = false;
    shownRecords = recordsVersion();
    const deferDetails = toggle && (!workspace.classList.contains("materials-open") || fromPick);
    const top = deferDetails || resetScroll ? 0 : scroll.scrollTop;
    scroll.replaceChildren();
    const index = materialIndex(state.materialCatalog), current = index.get(selected), rootMaterial = index.get(root);
    const drawings = current?.documents?.filter(doc => doc.kind === "engineering-drawing" && doc.path.endsWith(".pdf")) || [];
    const activeDrawing = drawings.find(doc => doc.path === drawingView?.drawingPath()) || drawings[0];
    drawingView?.setDrawing(activeDrawing || null);
    drawingView?.setPrint(current?.id, state.materialCatalog?.printPlaybacks?.[current?.id]);
    drawingView?.setBench(current);
    drawingView?.setPcb(current?.pcb);
    drawingView?.setClearances(current, state.materialCatalog.fittedClearances, state.materialCatalog.wagoFits?.[current?.id] || null);
    drawingView?.setSim(current);
    updateHeaderTitle(current, rootMaterial);
    const title = current?.description || (selectedBody || stepLabel(lastFile)).replace(/[-_]/g, " ") || "Material explorer";
    if (deferDetails) {
      // The selected identity and toolbar are immediate. Build the record tree when its pane can use it.
      const heading = el("h2", "", title);
      const head = el("div", "material-panel-head");
      head.append(heading);
      headHost.replaceChildren(head);
      tabsHost.replaceChildren();
      panelDirty = true;
      if (fromPick && workspace.classList.contains("materials-open")) {
        detailFrame = requestAnimationFrame(() => {
          detailTask = setTimeout(() => {
            if (disposed || !workspace.classList.contains("materials-open")) return;
            render({ resetScroll: true });
            if (modelPick) revealMaterialFocus();
          }, 0);
        });
      }
      return;
    }
    const head = el("div", "material-panel-head");
    const actions = el("div", "material-actions");
    const identity = el("div", "material-identity");
    const parent = parentOfSelection();
    if (parent) {
      const back = el("button", "material-context", "← " + parent.material.description);
      back.type = "button"; back.addEventListener("click", up); head.append(back);
    }
    identity.append(el("span", "material-eyebrow", current ? `${current.id} · ${current.kind}` : selectedBody ? "Component in assembly" : "CAD model"));
    identity.append(el("h2", "", title));
    head.append(identity);
    if (selectedBody) {
      const context = rootMaterial?.bom?.context?.find(item => item.bodies?.some(body => matchesBody(selectedBody, body)));
      identity.append(el("p", "material-meta", context?.description || "No material record linked to this component."));
      const open = el("button", "", "Open component"); open.type = "button";
      open.addEventListener("click", async () => {
        const { drillToComponent } = await import("./step-nav.js");
        drillToComponent(componentLocation(lastFile, selectedBody), subjectNames(scenePartNames()));
      });
      actions.append(open);
    }
    if (current?.manufacturer_number) identity.append(el("p", "material-meta", "Manufacturer part: " + current.manufacturer_number));
    const fit = current && fittedState(state.materialCatalog.fitted, current.id);
    if (fit) identity.append(fittedLine(fit));
    const costed = costedIds(), memo = new Map();
    const costOf = (id) => rollupCost(state.materialCatalog, id, options(), memo);
    const costedCurrent = Boolean(current && costed.has(current.id));
    if (selectedPath.length) {
      const row = explodeBom(state.materialCatalog, root, options()).find((r) => pathKey(r.path) === pathKey(selectedPath));
      const cost = costedCurrent && row?.quantity != null && costOf(current.id);
      if (row) {
        const container = parent?.material || rootMaterial;
        const perParent = parent?.material && parent.material.id !== rootMaterial?.id ? row.item.quantity : row.quantity;
        const totalNote = perParent != null && row.quantity != null && row.quantity !== perParent
          ? ` (${quantity(row.quantity, row.item.unit)} total)` : "";
        identity.append(el("p", "material-meta",
          `${quantity(perParent, row.item.unit)} in ${container.description}${totalNote}` +
          (cost?.costed && row.quantity !== 1 ? ` · ${money(row.quantity * cost.usd)}` : "")));
      }
    }
    if (current) {
      const permanent = materialLink(current, "Permanent link");
      // A regular anchor supports copying, opening in another tab and bookmarks.
      actions.append(permanent);
      const model = current.models?.find((m) => !m.type || m.type === "step");
      if (model && model.file !== lastFile) {
        const open = el("button", "", "Open 3D"); open.type = "button";
        open.addEventListener("click", async () => {
          if (state.currentCadWrapper) {
            const { drillTo } = await import("./step-nav.js"); drillTo(model.file);
          } else openMaterial(current.id);
        }); actions.prepend(open);
      }
    }
    if (actions.childElementCount) {
      const menu = el("details", "workspace-menu material-record-menu");
      const summary = el("summary", "", "⋯"); summary.setAttribute("aria-label", "Material actions"); summary.title = "Material actions";
      actions.classList.add("workspace-menu-body"); menu.append(summary, actions); head.append(menu);
    }
    headHost.replaceChildren(head);
    const focus = current || rootMaterial;
    const rows = focus ? explodeBom(state.materialCatalog, focus.id, options())
      .map(row => ({ ...row, path: [...selectedPath, ...row.path] })) : [];
    const used = current ? materialUses(state.materialCatalog, current.id, options()) : { assemblies: [], tools: [], equipment: [] };
    const docs = materialDocuments(state.materialCatalog, (current || rootMaterial)?.id, options());
    const counts = { structure: rows.length + used.assemblies.length + used.tools.length + used.equipment.length,
      "stock-cost": Number(costedCurrent || Boolean(current && state.materialCatalog.stock)),
      location: Number(Boolean(wrapper && current && hasDrawnLocation(state.materialCatalog, current.id, options()))), docs: docs.length };
    if (!tab) tab = rows.length ? "structure" : counts.docs ? "docs" : counts.structure ? "structure" : counts["stock-cost"] ? "stock-cost" : "structure";
    panel.classList.toggle("locations-active", tab === "location" && !!counts.location);
    panel.classList.toggle("records-compact", ["structure", "stock-cost", "location"].includes(tab));
    const tabs = el("div", "material-tabs"); tabs.setAttribute("role", "tablist"); tabs.setAttribute("aria-label", "Material relationships");
    for (const [key, label] of [["structure", "BOM & Where used"], ["stock-cost", "Stock & Cost"], ["location", "Location"], ["docs", "Documents"]]) {
      if (!counts[key] && tab !== key) continue;
      const button = el("button", "", key === "docs" ? `${label} (${counts[key]})` : label); button.type = "button";
      button.dataset.tab = key;
      button.setAttribute("role", "tab"); button.setAttribute("aria-selected", String(tab === key));
      button.addEventListener("click", () => {
        const wasLocations = tab === "location";
        tab = key;
        pendingSection = null;
        scroll.scrollTop = panel.scrollTop = 0;
        if (key === "location" && current) {
          const ownFile = ownStepModel(state.materialCatalog, current.id)?.file || null;
          const assemblyFile = resolveLocationFile(state.materialCatalog, current.id, {
            assembly: activeAssembly,
            instance: activeInstance,
          });
          locationCameFromPart = Boolean(lastFile
            && ((ownFile && ownFile === lastFile) || isIsolatedComponentView())
            && lastFile !== assemblyFile);
          if (root !== current.id) {
            root = current.id;
            selected = current.id;
            selectedPath = [];
            selectedBody = null;
            expanded.clear();
          }
        }
        const shouldRestore = wasLocations && key !== "location" && locationCameFromPart;
        const keepAssemblyView = wasLocations && key !== "location" && !locationCameFromPart;
        const restoring = key !== "location" && stopLocations({
          restore: shouldRestore,
          keepView: keepAssemblyView,
          keepHighlight: keepAssemblyView,
        });
        history.replaceState(history.state, "", "#" + materialHash(
          key === "location" ? current.id : root,
          key === "location"
            ? { tab: key, panel: "materials", instance: activeInstance }
            : { tab: key, panel: "materials" },
        ));
        render();
        if (shouldRestore && restoring) restoring.then(() => { if (tab === key) show({ fly: false }); });
      }); tabs.append(button);
    }
    tabsHost.replaceChildren(tabs);
    const content = el("div", "material-tab-content"); content.setAttribute("role", "tabpanel");
    content.setAttribute("aria-label", { structure: "BOM and where used", "stock-cost": "Stock and cost", location: "Installed locations", docs: "Documents" }[tab]);
    scroll.append(content);
    if (tab === "structure") renderStructure(content, focus, used, index, rows, costedCurrent ? costOf : null);
    if (tab === "stock-cost") {
      renderStock(materialSection(content, "stock", "Stock"), current, index);
      const costs = materialSection(content, "cost", "Cost");
      if (costedCurrent) costs.append(costSummary(current, costOf(current.id)));
      renderCost(costs, current, index, costedCurrent ? costOf : null);
    }
    if (tab === "location") renderLocations(content, current);
    if (tab === "docs") renderDocs(content, docs);
    if (top) scroll.scrollTop = top;
    if (pendingSection) {
      const target = pendingSection;
      requestAnimationFrame(() => {
        if (disposed || pendingSection !== target) return;
        const section = scroll.querySelector(`[data-material-section="${target}"]`);
        if (section) { section.scrollIntoView({ block: "start" }); pendingSection = null; }
      });
    }
  }

  function materialSection(content, key, title) {
    const section = el("section", "material-subsection");
    section.dataset.materialSection = key;
    section.setAttribute("aria-label", title);
    section.append(el("h3", "material-subsection-title", title));
    content.append(section);
    return section;
  }

  function renderStructure(content, current, used, index, rows, costOf) {
    if (!current) return;
    const structure = el("div", "material-structure"); content.append(structure);
    const parents = materialSection(structure, "used", "Where used");
    const paths = used.assemblies.map(result => result.path);
    const full = paths.filter(path => !paths.some(other => other.length > path.length
      && path.every((id, i) => id === other[other.length - path.length + i])));
    const roots = new Map();
    for (const path of full) {
      let branch = roots;
      for (const [depth, id] of path.slice(0, -1).entries()) {
        if (!branch.has(id)) branch.set(id, { id, direct: false, children: new Map() });
        const node = branch.get(id);
        node.direct ||= depth === path.length - 2;
        branch = node.children;
      }
    }
    function parentBranches(branch) {
      const list = el("ul", "material-parent-tree");
      for (const { id, direct, children } of branch.values()) {
        const material = index.get(id); if (!material) continue;
        const node = el("li", "material-parent-branch"), row = el("div", "material-parent-node");
        row.append(materialLink(material, material.description, { panel: "materials", tab: "structure" }));
        row.append(el("span", "material-parent-meta", `${material.id} · ${direct ? "Direct parent" : "Ancestor"}`));
        node.append(row);
        if (children.size) node.append(parentBranches(children));
        list.append(node);
      }
      return list;
    }
    if (roots.size) parents.append(parentBranches(roots));
    else parents.append(el("p", "material-empty", "No containing assemblies recorded."));
    const focus = el("div", "material-tree-focus"); focus.dataset.material = current.id;
    focus.append(el("span", "material-tree-caption", "This material"), el("strong", "", current.description), el("span", "material-meta", current.id));
    structure.append(focus);
    renderBom(materialSection(structure, "bom", "BOM"), current, index, rows, costOf);
    if (used.tools.length) {
      const tools = materialSection(content, "tools", "Tools for this material");
      used.tools.forEach(material => tools.append(materialLink(material)));
    }
    if (used.equipment.length) {
      const equipment = materialSection(content, "equipment", "Used with");
      used.equipment.forEach(material => equipment.append(materialLink(material)));
    }
  }

  function renderStock(content, material, index) {
    if (!material || !state.materialCatalog.stock) return;
    const stock = state.materialCatalog.stock;
    const plan = planMaterial(state.materialCatalog, material.id, 1, options());
    content.append(el("h3", "material-stock-verdict", stockSummary(plan)));
    content.append(el("p", "material-scope", "Materials to make one, using dated stock balances. Incoming orders are shown separately."));
    const link = el("a", "material-link", "Plan a quantity and view stock evidence →");
    link.href = "/build?material=" + encodeURIComponent(material.id) + "&finish=" + encodeURIComponent(options().finish);
    content.append(link);
    const needed = plan.resources.filter(row => row.status !== "covered");
    for (const row of needed.slice(0, 6)) {
      const resource = stock.resources[row.resource];
      const item = el("div", "material-stock-item");
      item.append(el("strong", "", resource.name));
      item.append(el("p", "material-meta", row.status === "short" ? `${quantity(row.short, resource.unit)} short`
        : row.quantityKnown ? "Usable stock count needed" : "Required usable quantity needs recording"));
      if (resource.incoming) item.append(el("p", "material-meta", quantity(resource.incoming, resource.unit) + " incoming"));
      content.append(item);
    }
    for (const gap of plan.gaps.slice(0, Math.max(0, 6 - needed.length))) {
      const item = el("div", "material-stock-item");
      item.append(materialLink(index.get(gap.material) || { id: gap.material, description: gap.material }), el("p", "material-meta", gap.reason));
      content.append(item);
    }
    if (needed.length + plan.gaps.length > 6) content.append(el("p", "material-scope", "The full plan includes the remaining stock records and covered materials."));
    if (!needed.length && !plan.gaps.length) content.append(el("p", "material-scope", plan.estimated ? "The recorded estimates cover these materials. Confirm remaining quantities as work uses them." : "Recorded available stock covers these materials."));
  }

  function costSummary(material, cost) {
    const box = el("div", "material-cost");
    if (!cost.costed) {
      box.append(el("p", "material-cost-none", "No per-unit cost is recorded for this material."));
      return box;
    }
    const total = el("p", "material-cost-total");
    total.append(el("strong", "", money(cost.usd)), el("span", "", material.id === state.materialCatalog.costs.root ? "per finished unit" : "each"));
    const legend = el("p", "material-cost-legend");
    legend.append(costKey("parts", `Parts ${money(cost.parts)}`));
    if (cost.minutes) legend.append(costKey("labor", `Labor ${money(cost.labor)} · ${duration(cost.minutes)}`));
    box.append(total, costBar(cost), legend);
    return box;
  }

  function renderBom(content, rootMaterial, index, rows, costOf) {
    if (!rootMaterial?.bom?.items.length) {
      content.append(el("p", "material-empty", rootMaterial ? "No child materials listed for this part." : "Assembly relationships have not been recorded for this model."));
    } else {
      const summary = el("p", "material-bom-counts", bomCountText({ direct: rows.filter(row => row.depth === 0).length, total: rows.length }));
      summary.title = "One item per BOM row; the total includes every nested level. Quantities appear beside each row.";
      content.append(summary);
      const tools = el("div", "bom-tools");
      const all = el("button", "", "Expand all"); all.type = "button";
      const collapse = el("button", "", "Collapse all"); collapse.type = "button";
      all.hidden = collapse.hidden = !rows.some(row => row.depth > 0);
      all.addEventListener("click", () => { rows.forEach((r) => expanded.add(pathKey(r.path))); render(); });
      collapse.addEventListener("click", () => { expanded.clear(); render(); });
      tools.append(all, collapse);
      if (costOf && rows.length > 2) {
        const order = el("div", "bom-order"); order.setAttribute("role", "group"); order.setAttribute("aria-label", "Order");
        for (const [byCost, label] of [[false, "BOM order"], [true, "By cost"]]) {
          const button = el("button", "", label); button.type = "button";
          button.setAttribute("aria-pressed", String(sortByCost === byCost));
          button.addEventListener("click", () => { sortByCost = byCost; render(); });
          order.append(button);
        }
        tools.append(order);
      }
      content.append(tools);
      const columns = el("div", "bom-columns");
      columns.append(el("span", "", "Item"), el("span", "", costOf ? "Qty · cost in this assembly" : "Qty in this assembly"));
      content.append(columns);
      const tree = el("ul", "bom-tree");
      const total = costOf ? costOf(rootMaterial.id).usd : 0;
      const extended = (row) => costOf && row.quantity != null ? row.quantity * costOf(row.material.id).usd : 0;
      const children = new Map();
      for (const row of rows) {
        const parent = pathKey(row.path.slice(0, -1));
        if (!children.has(parent)) children.set(parent, []);
        children.get(parent).push(row);
      }
      const emit = (host, parentKey) => {
        const list = children.get(parentKey) || [];
        for (const row of costOf && sortByCost ? [...list].sort((a, b) => extended(b) - extended(a)) : list) {
          const node = el("li", "bom-node");
          node.append(bomRow(row, costOf, total, extended(row)));
          const key = pathKey(row.path);
          if (expanded.has(key)) {
            const branch = el("ul", "bom-branch");
            emit(branch, key);
            if (branch.childElementCount) node.append(branch);
          }
          host.append(node);
        }
      };
      emit(tree, pathKey(selectedPath));
      content.append(tree);
      if (rootMaterial.bom.scope) content.append(el("p", "material-scope", rootMaterial.bom.scope));
      if (status) {
        const note = el("p", "material-selection-note", status); note.setAttribute("role", "status");
        content.prepend(note);
      }
    }
    renderRelations(content, index.get(selected) || rootMaterial, index);
  }

  function bomRow(row, costOf, total, extendedUsd) {
    const childCounts = bomCounts(state.materialCatalog, row.material.id, options());
    const key = pathKey(row.path), branch = childCounts.total > 0;
    const line = el("div", "bom-row" + (selectedPath.length && key === pathKey(selectedPath) ? " selected" : ""));
    line.style.setProperty("--depth", row.depth);
    const disclosure = el("button", "bom-disclosure", branch ? (expanded.has(key) ? "−" : "+") : "·");
    disclosure.type = "button"; disclosure.disabled = !branch;
    disclosure.setAttribute("aria-label", `${expanded.has(key) ? "Collapse" : "Expand"} ${row.material.description}`);
    if (branch) disclosure.setAttribute("aria-expanded", String(expanded.has(key)));
    disclosure.addEventListener("click", () => { if (expanded.has(key)) expanded.delete(key); else expanded.add(key); render(); });
    const pick = el("button", "bom-select"); pick.type = "button";
    pick.append(el("span", "bom-description", row.material.description), el("span", "bom-number", row.material.id));
    if (branch) pick.append(el("span", "bom-counts", bomCountText(childCounts)));
    const cost = costOf ? costOf(row.material.id) : null;
    const costText = cost ? (cost.costed ? money(extendedUsd) : "—") : null;
    pick.setAttribute("aria-label", `${row.material.description}, ${quantity(row.quantity, row.item.unit)} in this assembly${costText ? ", " + (cost.costed ? costText : "no recorded cost") : ""}${branch ? ", " + bomCountText(childCounts) : ""}`);
    pick.setAttribute("aria-pressed", String(selectedPath.length > 0 && key === pathKey(selectedPath)));
    pick.addEventListener("click", () => select(row.material.id, row.path));
    const amount = el("span", "bom-amount");
    amount.append(el("span", "bom-quantity", quantity(row.quantity, row.item.unit)));
    if (costText) {
      const value = el("span", "bom-cost" + (cost.costed ? "" : " bom-cost-none"), costText);
      if (!cost.costed) value.title = "No per-unit cost is recorded for this material";
      amount.append(value);
    }
    line.append(disclosure, pick, amount);
    if (cost?.costed) {
      const share = el("span", "bom-share");
      const pieces = row.quantity ?? 0;
      share.append(costBar({ parts: pieces * cost.parts, labor: pieces * cost.labor, usd: extendedUsd }, total));
      line.append(share);
    }
    return line;
  }

  function renderCost(content, current, index, costOf) {
    if (!current || !costOf) {
      content.append(el("p", "material-empty", "No per-unit cost is recorded for this material. Costs cover the finished unit and every part in it."));
      return;
    }
    const cost = costOf(current.id);
    const own = directCost(state.materialCatalog, current.id);
    const rate = state.materialCatalog.costs.rate;
    const section = (title, amount) => {
      const head = el("div", "material-cost-head");
      head.append(el("h3", "", title), el("span", "", amount));
      content.append(head);
    };
    const contents = bomItems(current, options()).filter((item) => typeof item.quantity === "number")
      .map((item) => ({ item, material: index.get(item.material), cost: costOf(item.material) }))
      .filter((entry) => entry.material && entry.cost.costed)
      .map((entry) => ({ ...entry, usd: entry.item.quantity * entry.cost.usd }))
      .sort((a, b) => b.usd - a.usd);
    if (contents.length) {
      const subtotal = contents.reduce((sum, entry) => sum + entry.usd, 0);
      section("Contents", money(subtotal));
      const list = el("div", "material-cost-lines");
      for (const entry of contents) {
        const line = el("button", "material-cost-line material-cost-link"); line.type = "button";
        const name = el("span", "material-cost-name");
        name.append(el("span", "", entry.material.description), el("span", "material-cost-meta", `${entry.material.id} · ${quantity(entry.item.quantity, entry.item.unit)}`));
        line.append(name, el("span", "material-cost-value", money(entry.usd)));
        line.append(costBar({ parts: entry.item.quantity * entry.cost.parts, labor: entry.item.quantity * entry.cost.labor, usd: entry.usd }, cost.usd));
        line.addEventListener("click", () => {
          const path = [...selectedPath];
          const row = explodeBom(state.materialCatalog, root, options()).find((r) =>
            r.material.id === entry.material.id && pathKey(r.path.slice(0, -1)) === pathKey(path));
          select(entry.material.id, row ? row.path : []);
        });
        list.append(line);
      }
      content.append(list);
    }
    for (const kind of COST_KINDS) {
      const elements = (own?.elements || []).filter((element) => element.kind === kind.id);
      if (!elements.length) continue;
      const minutes = elements.reduce((sum, element) => sum + (element.minutes || 0), 0);
      const usd = elements.reduce((sum, element) => sum + (element.usd || 0), 0) + laborUsd(state.materialCatalog, minutes);
      section(kind.label, minutes ? `${duration(minutes)} · ${money(usd)}` : money(usd));
      const list = el("div", "material-cost-lines");
      for (const element of elements.sort((a, b) => (b.usd || b.minutes || 0) - (a.usd || a.minutes || 0))) {
        const line = el("div", "material-cost-line");
        const name = el("span", "material-cost-name");
        const label = element.href ? el("a", "", element.label) : el("span", "", element.label);
        if (element.href) { label.href = element.href; label.target = "_blank"; label.rel = "noopener"; }
        const meta = [];
        if (element.measure) meta.push(`${+element.measure.value.toFixed(element.measure.value < 1 ? 3 : 2)} ${element.measure.unit}`);
        if (kind.id === "labor" && element.of && Math.abs(element.of - element.minutes) > 0.01) meta.push(`share of ${duration(element.of)}`);
        if (kind.id !== "labor" && kind.id !== "price" && element.of && Math.abs(element.of - element.usd) > 0.005) meta.push(`share of ${money(element.of)}`);
        if (element.section) meta.push(element.section.replace(/^\d+\.\s*/, ""));
        name.append(label);
        if (meta.length) name.append(el("span", "material-cost-meta", meta.join(" · ")));
        const run = element.run ? runText(element.run, state.materialCatalog.costs.batch) : element.lot ? `Lot: ${element.lot.label}` : "";
        if (run) name.append(el("span", "material-cost-run", run));
        const value = element.minutes ? `${duration(element.minutes)} · ${money(element.minutes * rate / 60)}` : money(element.usd);
        line.append(name, el("span", "material-cost-value", value));
        list.append(line);
      }
      content.append(list);
    }
    const batch = state.materialCatalog.costs.batch;
    content.append(el("p", "material-scope", `Per piece. Purchases, stock and supplies carry their delivered cost from the per-unit cost ledger; labor is attended time at ${money(rate, { cents: false })} an hour. Bulk stock and shared operations are divided across the pieces of a finished unit${batch ? `, and a run's setup across a batch of ${batch} machines` : ""}.`));
  }

  function renderLocations(content, current) {
    if (!current) return;
    if (wrapper) {
      if (locations?.material !== current.id) {
        stopLocations({ keepView: !locationCameFromPart });
        const soloFile = ownStepModel(state.materialCatalog, current.id)?.file || null;
        const canIsolate = !soloFile && current.kind !== "assembly" && !current.bom?.items?.length;
        locations = makeMaterialLocations({
          material: current.id,
          initialAssembly: activeAssembly,
          initialInstance: activeInstance,
          cameFromPart: locationCameFromPart,
          soloFile,
          canIsolate,
          beforeScene: file => { lastFile = file; },
          onEnter: (group, instance) => {
            stopLocations({ keepView: true });
            openMaterial(group.assembly, true, { instance: instance.name, fly: false });
          },
          onOpenSolo: async (chosen) => {
            if (soloFile && soloFile !== chosen?.group?.file) {
              stopLocations({ keepView: false });
              locationCameFromPart = false;
              activeInstance = null;
              activeAssembly = null;
              openMaterial(current.id, true, { panel: "materials" });
              return;
            }
            if (!chosen?.group || !chosen?.instance) return;
            const { group, instance, fromAll } = chosen;
            stopLocations({ keepView: false });
            locationCameFromPart = false;
            activeInstance = null;
            activeAssembly = null;
            const { drillTo, drillToComponent, parseStepHash, stepHash, walkDepth } = await import("./step-nav.js");
            history.replaceState({ ...history.state, viewerDepth: walkDepth() }, "");
            const targetFile = componentLocation(group.file, instance.name);
            if (fromAll) await drillTo(targetFile);
            else await drillToComponent(targetFile, instance.bodies);
            if (state.mountedDetail?.file !== targetFile) return;
            const raw = location.hash.slice(1);
            const trailFiles = raw.startsWith("step:") ? parseStepHash(raw) : [group.file, targetFile];
            history.replaceState(
              { materialPath: trailFiles, viewerDepth: walkDepth() },
              "",
              "#" + stepHash(trailFiles, { panel: "materials" }),
            );
            setOpen(true);
          },
          onLocationChange: ({ group, instance, count, multiAssembly }) => {
            const hashInstance = instance?.name || (count > 1 ? "all" : null);
            activeInstance = hashInstance;
            activeAssembly = group.assembly;
            locationTitleText = instance
              ? `${instance.label} · ${group.label}`
              : `All ${count} locations · ${group.label}`;
            if (locationTitle) locationTitle.textContent = locationTitleText;
            history.replaceState(history.state, "", "#" + locationMaterialHash(current.id, {
              assembly: group.assembly,
              instance: hashInstance,
              multiAssembly,
            }));
          },
        });
      }
      content.append(locations.node);
    }
  }

  function renderDocs(content, docs) {
    if (!docs.length) content.append(el("p", "material-empty", "No documents linked to this material or its assemblies."));
    const ownDrawing = d => !d.inherited && d.kind === "engineering-drawing";
    for (const d of [...docs].sort((a, b) => Number(ownDrawing(b)) - Number(ownDrawing(a)))) {
      const link = el("a", "material-document" + (ownDrawing(d) ? " material-drawing-feature" : ""));
      link.href = docHref(d.path); link.target = "_blank"; link.rel = "noopener";
      if (ownDrawing(d)) {
        link.setAttribute("aria-label", "View engineering drawing: " + d.title);
        link.append(el("span", "material-document-kind", "Engineering drawing"));
        if (drawingView) link.addEventListener("click", event => {
          if (event.metaKey || event.ctrlKey || event.shiftKey || event.altKey) return;
          event.preventDefault(); drawingView.showDrawing(d);
        });
      }
      link.append(el("strong", "", d.title), el("span", "", ownDrawing(d) ? "Open in Drawing →" : "PDF" + (d.inherited ? " · " + d.owner : ""))); content.append(link);
    }
  }

  function renderRelations(content, current, index) {
    const relations = current?.relations || [];
    if (!relations.length) return;
    content.append(el("h3", "", "Connected materials"));
    for (const relation of relations) {
      const m = index.get(relation.material); if (!m) continue;
      const row = el("div", "material-related");
      const label = { "tool-for": "Used to build", "used-with": "Used with", "installation-context": "Installation context", variant: "Alternative style" }[relation.kind] || relation.kind;
      row.append(el("span", "material-meta", label + (relation.quantity ? " · " + quantity(relation.quantity, relation.unit) : "")), materialLink(m)); content.append(row);
    }
  }

  function sync(event) {
    if (disposed) return;
    if (event?.type === HSM_EVENTS.FAUCET_OPTIONS || (event?.type === HSM_EVENTS.STEP_MOUNTED && search.hasQuery?.())) {
      search.refresh();
    }
    const mountedFile = state.mountedDetail?.file || file;
    if (file && mountedFile !== lastFile) {
      stopLocations(); pendingInstance = null;
      activeInstance = null; activeAssembly = null; locationCameFromPart = false;
      // Another model: its own material, nothing selected, under the camera it opened with.
      drawingView?.closeView();
      selectedBody = null; pending = null; status = ""; modelPick = false;
      lastFile = mountedFile; root = materialForView(state.materialCatalog, mountedFile, options())?.id; selected = root; selectedPath = []; expanded.clear(); tab = null;
      render();
      show({ fly: false });
      return;
    }
    if (locations) { locations.sync(event); return; }
    if (pendingInstance) { showInstalled(); return; }
    // Geometry arrivals update the highlight without replacing the record tree under a click.
    if (shownRecords !== recordsVersion() || event?.type === HSM_EVENTS.FAUCET_OPTIONS) render();
    if (state.mountedDetail?.file !== lastFile) return;
    // A selection waiting on the model frames it once the opener has set the camera.
    const waiting = pending;
    if (waiting) requestAnimationFrame(() => { if (pending === waiting) show(waiting); });
    else show({ fly: false });
  }
  // A click in the model (Component mode) selects what it hit; a click on empty space,
  // or the Component panel's ×, lets go.
  function picked(event) {
    if (event.detail.file !== state.mountedDetail?.file) return;
    if (event.detail.feature) return;
    if (!event.detail.name) {
      activeInstance = null;
      activeAssembly = null;
      if (locations) {
        stopLocations();
        const model = materialForFile(state.materialCatalog, lastFile);
        if (model) reroot(model.id);
      }
      leave({ fromModel: true });
      return;
    }
    activeInstance = event.detail.name;
    activeAssembly = materialForFile(state.materialCatalog, lastFile)?.id || null;
    if (locations) {
      const index = materialIndex(state.materialCatalog);
      const parent = materialForFile(state.materialCatalog, lastFile);
      const contexts = contextPaths();
      const row = contexts.length ? explodeBom(state.materialCatalog, root, options()).filter(r =>
        contexts.some(prefix => occurrenceBodies(state.materialCatalog, [...prefix, ...r.path], [event.detail.name], options()).length))
        .sort((a, b) => b.depth - a.depth)[0] : occurrenceForBody(state.materialCatalog, root, event.detail.name, options());
      const relation = index.get(root)?.relations?.find((r) =>
        r.bodies?.some((body) => matchesBody(event.detail.name, body)));
      const outside = parent && occurrenceForBody(state.materialCatalog, parent.id, event.detail.name, options());
      const clickedMaterial = row?.material
        || (relation && index.get(relation.material))
        || outside?.material
        || materialForComponent(state.materialCatalog, lastFile, event.detail.name, options());
      if (clickedMaterial && hasDrawnLocation(state.materialCatalog, clickedMaterial.id, options())) {
        clearComponentSelection();
        modelPick = false;
        locationCameFromPart = false;
        tab = "location";
        root = clickedMaterial.id;
        selected = clickedMaterial.id;
        selectedPath = [];
        selectedBody = null;
        expanded.clear();
        if (locations.material === clickedMaterial.id) {
          locations.selectInstance(event.detail.name, activeAssembly);
          render();
        } else {
          stopLocations({ keepView: true });
          render();
        }
        return;
      }
      stopLocations();
      if (parent) reroot(parent.id);
    }
    const pick = { fromModel: true };
    const rootMaterial = materialIndex(state.materialCatalog).get(root);
    const names = [...scenePartNames()];
    const hasDrawnChildren = explodeBom(state.materialCatalog, root, options())
      .some(row => row.item.bodies?.length || row.item.placements?.length || row.item.prefix);
    if (rootMaterial && (
      (isIsolatedComponentView() && !hasDrawnChildren
        && materialForComponent(state.materialCatalog, lastFile, event.detail.name, options())?.id === root)
      || (names.length && names.every(name => matchesBody(name, event.detail.name))
        && (!stepLocation(lastFile).component || !hasDrawnChildren || rootMaterial.models?.some(model => model.file === lastFile)))
    )) {
      select(root, [], pick); return;
    }
    const contexts = contextPaths();
    const row = contexts.length ? explodeBom(state.materialCatalog, root, options()).filter(r =>
      contexts.some(prefix => occurrenceBodies(state.materialCatalog, [...prefix, ...r.path], [event.detail.name], options()).length))
      .sort((a, b) => b.depth - a.depth)[0] : occurrenceForBody(state.materialCatalog, root, event.detail.name, options());
    if (row) { row.path.forEach((_, i) => expanded.add(pathKey(row.path.slice(0, i + 1)))); select(row.material.id, row.path, pick); }
    else {
      const relation = materialIndex(state.materialCatalog).get(root)?.relations?.find((r) =>
        r.bodies?.some((body) => matchesBody(event.detail.name, body)));
      if (relation) select(relation.material, [], pick);
      else {
        const parent = materialForFile(state.materialCatalog, lastFile);
        const outside = parent && occurrenceForBody(state.materialCatalog, parent.id, event.detail.name, options());
        if (outside) {
          reroot(parent.id);
          outside.path.forEach((_, i) => expanded.add(pathKey(outside.path.slice(0, i + 1))));
          select(outside.material.id, outside.path, pick);
        } else {
          selected = null; selectedPath = []; selectedBody = event.detail.name; modelPick = true;
          render({fromPick: true});
          show({ fly: false });
        }
      }
    }
  }
  function onFindShortcut(event) {
    if (disposed || !workspace.isConnected) return;
    const isModK = (event.metaKey || event.ctrlKey) && !event.altKey && !event.shiftKey && event.key.toLowerCase() === "k";
    const isSlash = event.key === "/" && !event.metaKey && !event.ctrlKey && !event.altKey
      && !event.target?.closest?.("input, textarea, select, [contenteditable]");
    if (!isModK && !isSlash) return;
    const dialog = workspace.closest("dialog");
    if (dialog && !dialog.open) return;
    event.preventDefault();
    event.stopPropagation();
    if (toggle && !workspace.classList.contains("materials-open")) {
      drawingView?.closeInspection();
      setOpen(true);
    }
    const field = search.querySelector("input");
    field?.focus({ preventScroll: true });
    field?.select();
  }
  window.addEventListener(HSM_EVENTS.STEP_MOUNTED, sync);
  window.addEventListener(HSM_EVENTS.MATERIAL_PICKED, picked);
  window.addEventListener(HSM_EVENTS.FAUCET_OPTIONS, sync);
  document.addEventListener("keydown", onFindShortcut, true);
  // Visibility belongs to this navigation. Manual toggles last for this view;
  // model links start closed, and material lookups open the pane.
  function applyRoute({ panel = null, tab: requestedTab = null, instance = null, assembly = null, view = null, fly = true, benchCase = null, landmark = null, fitHost = null, simId = null, simCase = null, drawingPath = null } = {}) {
    if (requestedTab === "clearances" || requestedTab === "fit") view ||= "fit";
    if (view === "clearances") view = "fit";
    const route = materialTab(requestedTab);
    tab = route.tab; pendingSection = route.section;
    if (route.tab === "location") {
      pendingInstance = null;
      activeInstance = instance || null;
      activeAssembly = assembly || null;
      const ownFile = ownStepModel(state.materialCatalog, selected)?.file || null;
      const assemblyFile = resolveLocationFile(state.materialCatalog, selected, {
        assembly: activeAssembly,
        instance: activeInstance,
      });
      locationCameFromPart = Boolean(lastFile
        && ((ownFile && ownFile === lastFile) || isIsolatedComponentView())
        && lastFile !== assemblyFile);
      setOpen(true);
      if (locations && locations.material === selected) {
        locations.selectInstance(activeInstance, activeAssembly);
        render();
      } else {
        stopLocations();
        render();
      }
    } else {
      stopLocations();
      const bodyTarget = instance && instance !== "all" ? instance : null;
      pendingInstance = bodyTarget ? { name: bodyTarget, fly } : null;
      if (bodyTarget) {
        activeInstance = bodyTarget;
        activeAssembly = materialForFile(state.materialCatalog, lastFile)?.id || null;
      }
      setOpen(panel === "materials" || !!tab);
      render();
      showInstalled();
    }
    if (view === "drawing") {
      const current = materialIndex(state.materialCatalog).get(selected);
      const drawings = current?.documents?.filter(doc => doc.kind === "engineering-drawing" && doc.path.endsWith(".pdf")) || [];
      const doc = (drawingPath && drawings.find(d => d.path === drawingPath)) || drawings[0];
      if (doc) drawingView?.showDrawing(doc);
    } else {
      drawingView?.applyRoute(view, { benchCase, landmark, fitHost, simId, simCase });
    }
  }
  const handle = { select, setRoot, sync, applyRoute, leave, closeView: () => Boolean(search.closeIfOpen?.() || drawingView?.closeView()), dispose: () => {
    disposed = true;
    cancelAnimationFrame(detailFrame);
    clearTimeout(detailTask);
    stopLocations();
    locationTitle?.remove();
    if (state.materialPanel === handle) clearMaterialView();
    search.dispose?.();
    drawingView?.dispose();
    sheet?.dispose();
    document.removeEventListener("keydown", onFindShortcut, true);
    window.removeEventListener(HSM_EVENTS.STEP_MOUNTED, sync);
    window.removeEventListener(HSM_EVENTS.MATERIAL_PICKED, picked);
    window.removeEventListener(HSM_EVENTS.FAUCET_OPTIONS, sync);
    if (state.materialPanel === handle) state.materialPanel = null;
  } };
  state.materialPanel = handle;
  render();
  return handle;
}
