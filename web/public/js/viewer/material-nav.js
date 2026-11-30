import { state } from "./state.js";
import { explodeBom, locationAssemblies, matchesBody, materialIndex, modelForMaterial, occurrenceBindings } from "/contracts/materials.js";
import { parseStepHash, walkDepth } from "./step-nav.js";
import { dismissViewerHistory } from "./viewer-history.js";
import { materialHash, materialTab } from "/contracts/material-tabs.js";
import { hasMaterialSim } from "/contracts/material-sims.js";
export { materialHash } from "/contracts/material-tabs.js";

const canonicalId = (id) => String(id || "").replace(/^HSM-0*(\d+)$/, (_, n) => "HSM-" + n.padStart(4, "0"));

// Resolve the assembly model that draws a material's installed location without loading its solo STEP first.
export function resolveLocationFile(catalog, id, { assembly = null, instance = null } = {}) {
  const materialId = canonicalId(id);
  if (!catalog || !materialId) return null;
  if (assembly) {
    const file = modelForMaterial(catalog, canonicalId(assembly))?.file;
    if (file) return file;
  }
  const opts = { finish: state.faucetFinish };
  const bodyTarget = instance && instance !== "all" ? instance : null;
  const { roots, fallbacks } = locationAssemblies(catalog);
  const scan = (entries) => {
    let firstMatch = null;
    for (const { id: rootId, model } of entries) {
      if (rootId === materialId) continue;
      const file = model.file;
      const rows = explodeBom(catalog, rootId, opts)
        .filter(row => row.material.id === materialId && occurrenceBindings(catalog, row.path, opts).size > 0);
      if (!rows.length) continue;
      if (!firstMatch) firstMatch = file;
      if (bodyTarget) {
        const bound = rows.some(row => {
          for (const binding of occurrenceBindings(catalog, row.path, opts)) {
            if (matchesBody(bodyTarget, binding)) return true;
          }
          return false;
        });
        if (bound) return { exact: file, first: firstMatch };
      } else {
        return { exact: file, first: firstMatch };
      }
    }
    return { exact: null, first: firstMatch };
  };
  const rootMatch = scan(roots);
  if (rootMatch.exact) return rootMatch.exact;
  const fallbackMatch = scan(fallbacks);
  if (fallbackMatch.exact) return fallbackMatch.exact;
  return rootMatch.first || fallbackMatch.first || modelForMaterial(catalog, materialId)?.file || null;
}

export async function openMaterial(id, pushHistory = true, options = {}) {
  const { instance = null, assembly = null } = options;
  // Links written with six-digit ids (`HSM-000546`) open the same material.
  id = canonicalId(id);
  const material = materialIndex(state.materialCatalog).get(id);
  if (!material) {
    const notice = document.createElement("p"); notice.className = "material-catalog-status";
    notice.textContent = `Material ${id} is not in the catalog.`;
    const host = state.gridEl ?? document.getElementById("parts-catalog");
    host?.querySelector(".material-route-error")?.remove();
    notice.classList.add("material-route-error"); notice.setAttribute("role", "alert");
    host?.prepend(notice); return;
  }
  const isLocation = materialTab(options.tab).tab === "location";
  const file = (isLocation
    ? resolveLocationFile(state.materialCatalog, id, { assembly, instance })
    : null) || modelForMaterial(state.materialCatalog, id)?.file;
  if (file) {
    const bodyTarget = instance && instance !== "all" ? instance : null;
    const target = bodyTarget ? { instance: bodyTarget } : null;
    const nextHash = "#" + materialHash(id, options);
    let moving = null;
    const originHash = location.hash.slice(1);
    const originID = originHash.startsWith("material:") ? decodeURIComponent(originHash.slice(9).split("?")[0]) : null;
    const originFile = originID && modelForMaterial(state.materialCatalog, canonicalId(originID))?.file;
    const alreadyMounted = state.mountedDetail?.file === file;
    const fromPreview = Boolean(state.currentDetail?.preview);
    const enterPreview = !isLocation && bodyTarget && pushHistory && fromPreview && originFile && originFile !== file && alreadyMounted;
    if (state.currentCadWrapper && (pushHistory || alreadyMounted)) {
      const { drillTo, jumpToStep, enterStepPreview } = await import("./step-nav.js");
      if (isLocation) {
        if (alreadyMounted) {
          if (state.currentDetail?.file === file) state.currentDetail.preview = false;
          if (pushHistory && location.hash !== nextHash) {
            history.replaceState({ ...history.state, viewerDepth: walkDepth() }, "");
            const parents = history.state?.materialPath?.slice(0, -1) || [];
            enterStepPreview(file, parents);
          }
        } else {
          if (pushHistory) {
            history.replaceState({ ...history.state, viewerDepth: walkDepth() }, "");
            enterStepPreview(file, []);
          }
          moving = jumpToStep(file, { target, replace: false });
        }
      } else if (enterPreview) {
        history.replaceState({ ...history.state, viewerDepth: walkDepth() }, "");
        const parents = history.state?.materialPath;
        enterStepPreview(file, parents?.at(-1) === originFile ? parents : [originFile]);
      } else if (bodyTarget && alreadyMounted) {
        if (pushHistory && location.hash !== nextHash) {
          history.replaceState({ ...history.state, viewerDepth: walkDepth() }, "");
          enterStepPreview(file, []);
        }
      } else if (bodyTarget) {
        if (pushHistory) {
          history.replaceState({ ...history.state, viewerDepth: walkDepth() }, "");
          enterStepPreview(file, []);
        }
        moving = jumpToStep(file, { target, replace: false });
      } else if (state.mountedDetail?.type === "step") {
        history.replaceState({ ...history.state, viewerDepth: walkDepth() }, "");
        await drillTo(file);
      } else {
        await jumpToStep(file);
      }
      if (state.currentDetail?.file !== file) return;
    } else {
      const { openDetail } = await import("./cad-detail.js");
      openDetail(file, pushHistory, null, target);
    }
    const raw = location.hash.slice(1);
    const remembered = raw.startsWith("step:") ? parseStepHash(raw) : history.state?.materialPath;
    const materialPath = remembered?.at(-1) === file ? remembered : [file];
    history.replaceState({ materialPath, viewerDepth: walkDepth() }, "", nextHash);
    state.materialPanel?.setRoot(id, { preserveLocation: isLocation, deferShow: isLocation || Boolean(bodyTarget) });
    state.materialPanel?.applyRoute(options);
    await moving;
  } else {
    const depth = state.currentCadWrapper ? walkDepth() : 0;
    const { mountMaterialPanel } = await import("./material-panel.js");
    const workspace = document.createElement("div");
    workspace.className = "material-record-workspace";
    let actions;
    if (state.materialCatalog.fittedClearances?.records.some(fit => fit.host === id || fit.mate === id) || hasMaterialSim(id)) {
      const { mountWorkspaceHeader } = await import("./cad-detail.js");
      workspace.classList.add("cad-record-views");
      actions = mountWorkspaceHeader(workspace);
      const stage = document.createElement("div"); stage.className = "material-record-stage"; workspace.append(stage);
    }
    const materialPanel = mountMaterialPanel(workspace, { material: id });
    function escapeView(event) {
      if (event.key === "Escape" && workspace.isConnected && materialPanel.closeView()) {
        event.preventDefault(); event.stopPropagation();
      }
    }
    if (actions) document.addEventListener("keydown", escapeView, true);
    state.currentDetail = null; // an existing modal's teardown must not navigate history
    ContentViewer.open({ content: workspace, filename: material.description, onOpen: () => {
      const close = workspace.closest(".cv-card")?.querySelector(".cv-close");
      if (actions && close) actions.append(close);
    }, onClose: () => {
      document.removeEventListener("keydown", escapeView, true);
      materialPanel.dispose();
      if (state.currentDetail?.type === "material") {
        state.currentDetail = null;
        dismissViewerHistory(pushHistory ? depth + 1 : 0);
      }
    } });
    state.currentDetail = { type: "material", file: id };
    if (pushHistory) history.pushState(null, "", "#" + materialHash(id, options));
    materialPanel.applyRoute(options);
  }
}
