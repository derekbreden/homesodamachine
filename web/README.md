# web/

The Node web server for **homesodamachine.com**, including the parts viewer, PCB material view and guides. The web service runs on Render and stores availability signups in Postgres.

The hardware, firmware and CAD content the site presents lives in [`hardware/`](/hardware/).
Native `hsm` programs produce the geometry and print files; the PCB and firmware have their
own tools. This document covers the web layer.

## Website style reference

The [website style guide](https://homesodamachine.com/style-guide) is a small working example page for agents and contributors. Read it when adding or changing a web surface. It shows text and color roles, links, buttons, search, selected material rows, tabs and an expandable cost panel, with usage notes, copyable markup and production source links.

The home page sets the visual language: Montserrat, cobalt introductions, pale content surfaces, navy text and orange accents. [`public/css/site.css`](public/css/site.css) shares its 84rem outer width, responsive gutters, type scale and navigation alignment. Interior pages use `renderPageHeader`, a `site-content` main and `renderFooter({ siteFooter: true })` from [`lib/shell.js`](lib/shell.js). Text articles keep a narrower reading column inside those proportions. Immersive CAD tools retain their dark work surfaces; the model shelf uses pale backgrounds and separately rendered thumbnails. Owner pages and the document reader share the typeface and surface colors with layouts suited to setup and reading.

[`lib/style-guide.js`](/web/lib/style-guide.js) uses the shared shell, the exported cost and landing-button CSS, and [`public/css/materials.css`](/web/public/css/materials.css) directly. [`public/css/style-guide.css`](/web/public/css/style-guide.css) supplies documentation layout; [`public/style-guide.js`](/web/public/style-guide.js) supplies local demonstrations and reads displayed font sizes and colors from the browser. Match an existing pattern by its role and importance. Add examples when another reusable pattern needs a reference; correct existing pages where a specific problem is identified.

[`public/css/workspace.css`](/web/public/css/workspace.css) supplies the shared
action menus for model workspaces, document readers, and their style-guide
examples. Each surface owns its toolbar layout.

The guides page at `/guides` groups search with its page title and shelves every
document except the engineering drawings. A material's `engineering-drawing`
document tag marks a drawing, and that material's panel shows it. Search lives
in the URL so reader Back returns to the same results. Covers show the whole
sheet within consistent preview frames.

Standalone document readers have one toolbar for Back, title, page navigation,
fit mode, zoom, and a document action menu. They open fitted to the page; Fit
width is available in the fit selector. Readers with one page omit pagination,
and status announcements do not occupy a separate row after loading. On phones,
page navigation stays visible and zoom steps move to the action menu when space
is needed. Page links, browser history, downloads, selectable text, and bounded
canvas memory use the shared reader implementation.

## Home page audience

The home page is for someone who knows little more than "soda machine" and has no earlier context. Its main job is to explain the equipment under the kitchen counter, the dedicated faucet above it, and cold, carbonated soda poured into a glass. The integrated appliance is presented as under development. The one-time availability notification signup is a small secondary feature after the explanation. The [home page audience brief](/marketing/lincoln/working-materials.md#home-page-audience-brief) sets the priorities for [`lib/landing.js`](/web/lib/landing.js).

### Refreshing the illustrations

[`hsm-marketing kitchen-scene`](../tools/hsm/marketing/README.md) renders the
homepage illustrations on request, outside the print build and website deployment.
It reads the current local CAD payloads through the native geometry reader.
The display artwork follows the glass and cover placement; the flavor images
come from the firmware.

From the repository root, render a draft into a directory for the current run:

```sh
art_dir=".cache/runs/homepage-art-$(date +%s)"
tools/run -- hsm-marketing kitchen-scene --preview --out "$art_dir"
```

`--shots kitchen cabinet` selects views. The available names are `kitchen`,
`faucet` and `cabinet`. Review the draft PNGs, then render the finished views
without `--preview` before converting them with the Sharp dependency under
`tools/render/`:

```sh
tools/run -- hsm-marketing kitchen-scene --out "$art_dir"
HSM_KITCHEN_OUT="$art_dir" tools/run -- node --input-type=module <<'JS'
import { createRequire } from "node:module";
import path from "node:path";
const require = createRequire(path.resolve("tools/render/package.json"));
const sharp = require("sharp");
for (const [source, target] of [
  ["kitchen.png", "kitchen-scene.webp"],
  ["faucet.png", "faucet-detail.webp"],
  ["cabinet.png", "cabinet-detail.webp"],
]) {
  await sharp(path.join(process.env.HSM_KITCHEN_OUT, source))
    .webp().toFile(path.join("web/public/landing", target));
}
JS
```

Check the page on phone and desktop, then commit the finished WebP images.
Updating them requires no CAD rebuild.

## Running it

```bash
cd web
npm ci             # installs package-lock.json exactly — what Render runs
npm start          # production server (port 3001 by default; PORT env overrides)
npm test           # route mount, walkers, contracts — no browser, no DB
npm run test:browser # the browser pass (tests/browser/), on demand
npm run build      # explicitly run the native progressive print build
npm run build -- --source hardware/printed-parts/enclosure/enclosure/back-top/rear.rs
npm run build -- --pcb # explicitly run the separate PCB render and native board model
npm run build:check # requested build, reporting newly dirtied outputs as a failure
npm run subscribers # the signup list; DATABASE_URL comes from Render's dashboard
```

`npm start` runs the production server for troubleshooting. With the assets already
present, `node server.js` opens the same site directly. Browser tests start it on
a temporary port and close it when they finish.

The build command runs [`hsm-print-build`](../tools/hsm/print-build/README.md) through
`tools/run`. `--source` selects a declared input, producer or output and its downstream
producers. The published viewer adopts completed artifacts while other producers continue.

## Dependencies

The Wiring section of `/cost` contains the `/cost#j2-harness` and
`/cost#j13-harness` assembly guides. Their connections, materials and estimates
come from `hardware/assembly/harnesses/j2.json` and `j13.json`;
`lib/harness-guide.js` renders each workbench and its text fallback.
`public/js/harness/main.js` lazily initializes each Three.js model as its guide
approaches the viewport. Clicking a conductor highlights it; the separate
**Open conductor** action opens its end-to-end view. The Build and Parts panels
keep the assembly sequence and components beside the model.

On phone and tablet widths, each guide is a tappable 3D preview. Opening it
uses the full viewport width, with the inspector beneath the model and a
Close button above it. Desktop Expand uses the same dialog. Pinching zooms
the model, and multi-touch gestures do not select conductors.

The harnesses and CAD viewer share `public/js/viewer/navigation.js`: free
Trackball rotation, right-drag and two-finger pan, surface-aware zoom,
ViewCube snaps and camera persistence. Rotate, Pan and Zoom choose the
one-finger or left-drag action. Reset view preserves the assembly state.
`axis-rulers.js` and `xray-render.js` provide the rulers and outlined surfaces
for harness X-ray and CAD Blueprint. Harness rulers switch to the native
PCB view, where the geometry has a physical millimeter scale. Find searches
conductors, endpoints and parts; selections can be hidden and restored.

Both guides include a crop of the native PCB geometry and its printed labels,
with crop assets and provenance in `public/harness/`. Cable reach is compressed
for the bench view; it does not specify installed routing. The labor ledger
includes J2's ten minutes and J13's five minutes once within
Wiring, with the other harnesses listed as individual estimates and
installation counted separately. These are theoretical, unmeasured unit-25
estimates for practiced hands with the map, tools and materials ready;
development and lookup time are excluded.

Regenerate the native PCB crops on demand with
`hsm-pcb harness-crops J2 J13` from the
repository root. The producer clips the published PCB and embeds its original
fabrication pixels; the provenance records its source hashes and bench pose.

`package-lock.json` is tracked, and is what the deployed site installs. `render.yaml` installs it with `npm ci --omit=dev`, which resolves nothing and stops when the lockfile and `package.json` disagree.

The Node version is set in `engines` and `web/.node-version`. `npm run audit` reads the production dependency tree.

## Page request lifecycle

```
HTTP GET /<path>
   │
   ▼
server.js  ── start({ port }) ──┬─ pg.Pool from DATABASE_URL (null if missing)
   │                            └─ for each lib/<name>.js:
   │                                  mountXxxRoutes(app, …)        // attaches GET handlers
   │
   ▼  (route handler in lib/<name>.js)
res.send(
  renderHead({…})          // <head>: meta, fonts, /css/site.css, HEAD_TAGS, page styles
  + renderNav({active})
  + <body fragment>        // either inline HTML or a template fragment from lib/templates/
  + renderFooter()
)

The browser loads /boot.js for the WebSocket and deploy version check.
Page modules handle the controls for their own views.
```

The shared shell in [`lib/shell.js`](/web/lib/shell.js) supplies `renderHead`, `renderFooter` and `renderNav`. The public and engineering navigation includes Home, Latest, Parts, Guides and Cost. Latest opens the `/latest` hub and stays active in the Changes and Updates feeds. Unit navigation includes Your machine, Get started and Guides.

## Module layout

### `lib/` — server-side

| Module | Mounts | Responsibility |
|---|---|---|
| [`server.js`](/web/server.js) | `/api/version` | Entry; mounts routes, starts the signup connection pool and wires the live viewer. Serves the deployment commit at `/api/version`. |
| [`lib/shell.js`](/web/lib/shell.js) | — | Shared head, navigation and footer. Loads the browser entry point. |
| [`lib/landing.js`](/web/lib/landing.js) | `/` | Appliance overview with CAD-based kitchen and detail illustrations. [`lib/landing-support.js`](/web/lib/landing-support.js) supplies the optional film, supplier acknowledgements and secondary availability signup. |
| [`lib/why.js`](/web/lib/why.js) | `/why` | Product rationale and alternatives considered, rendered from [`marketing/why.md`](/marketing/why.md) with real CAD/studio renders, [`lib/why-figures.js`](/web/lib/why-figures.js) data charts, and expandable physics/economics disclosures. |
| [`lib/unit.js`](/web/lib/unit.js) | `/0001`, `/0001/get-started`, `/0001/guides` | Machine overview, included equipment, preparation checklist, and owner documents. Only serials registered in this module resolve. |
| [`lib/cost.js`](/web/lib/cost.js) | `/cost` | The production workspace, parts, planned labor, sale price and investment recovery. [`lib/production-planner.js`](/web/lib/production-planner.js) reads the material catalog, shared stock and supplier offers. [`public/production-planner.js`](/web/public/production-planner.js) shows cumulative unit coverage, editable supplier packs, custom packs and a browser-saved purchase scenario. [`contracts/production-plan.js`](/web/contracts/production-plan.js) and [`contracts/purchase-lots.js`](/web/contracts/purchase-lots.js) share coverage and pack pricing between server and browser. [`lib/part-cost-view.js`](/web/lib/part-cost-view.js) renders the numbered assembly cost tree with each assembly’s own work and supplies, linking to the explorer. |
| [`lib/parts-page.js`](/web/lib/parts-page.js) | `/parts` | Machine and tools catalog, with print plates, made-to-order parts and off-the-shelf parts. |
| [`lib/viewer-pages.js`](/web/lib/viewer-pages.js) | `/guides`, `/3d` | Guide library, shared viewer shell and redirects for older viewer links. |
| [`lib/weld-position.js`](/web/lib/weld-position.js) | `/weld-position` | Tube, recessed endcap and gun orientation; grip, hole and vertical rotations about the laser dot. |
| [`lib/viewer-routes.js`](/web/lib/viewer-routes.js) | `/api/{steps,dxf,pcb,documents}`, `/steps/*`, `/dxfs/*`, `/read/*`, `/docs/*` | API for the viewer's file lists and content, plus document publication gates. The STEP list holds only the models a part number names. |
| [`lib/document-reader.js`](/web/lib/document-reader.js) | `/vendor/pdfjs/<version>/*` | Document reader HTML and the installed PDF.js assets. `/read/*` renders one page at a time through `public/document-reader.js`, with page links, history, selectable text and zoom. `/docs/*?raw=1` supplies range-capable PDF bytes; `?download=1` supplies an attachment. HTML navigations to saved `/docs/*` links redirect to the reader. |
| [`lib/changes.js`](/web/lib/changes.js) | `/changes`, `/changes/<id>`, `/changes/<id>/<file>`, `/api/changes` | Before-and-after feed of recorded changes, newest first. Reads `changes/<id>/entry.md` (frontmatter + the Updates markdown subset) and `views.json` (each view's Before and After images, pixel size and marks); [`changes/README.md`](/changes/README.md) is how an entry is made. Serves the cards, `/api/changes?before=<id>` pages for the infinite scroll, the entry page and its `?fragment=1` modal body, and only the images a view names. Entries do not deploy: on the deployed container it carries those committed since its clone from GitHub when the feed is asked for — main's root tree, then the `changes/` subtree only when it moved, at most once a minute, standing down below 20 calls left in the shared hour. |
| [`lib/latest.js`](/web/lib/latest.js) | `/latest` | The hub the nav's Latest item opens. Changes, then Updates: each section's name, a line on what it is, its newest items as thumbnails and a link into the whole feed. A change's thumbnail is its first view cut down the middle, the Before's left half against the After's right; a post's is its `image`, else its `image_fig`; an item with neither carries its words in the same frame. Each thumbnail opens its item at `/changes/<id>` or `/updates/<slug>`. The entries come through the reader `mountChangesRoutes` hands back, and the page waits on the same carry. |
| [`lib/style-guide.js`](/web/lib/style-guide.js) | `/style-guide` | Production-style examples, usage notes, markup and source links. Sample material names and quantities come from the catalog. |
| [`lib/not-found.js`](/web/lib/not-found.js) | `*` (fallback) | Branded 404 page with site search and destination cards for unmatched HTML routes; JSON for unknown `/api/*` paths and plain text for missing assets. |
| [`lib/events.js`](/web/lib/events.js) | `/ws` | WebSocket channel. One socket per page for deploy detection, heartbeat and publication updates. |
| [`lib/walk.js`](/web/lib/walk.js) | — | Shared `walkFiles(rootDir, exts)` helper, plus the per-kind walkers (`walkPcbBoards`, `walkDocuments`). |
| [`lib/icons.js`](/web/lib/icons.js) | — | Shared SVG glyphs for the site and viewer. |

The pattern: `export function mountXxxRoutes(app, { … } = {})`. `server.js` calls each in sequence. To add a new page or API surface, add `lib/foo.js` with `mountFooRoutes`, import and call it from `server.js`.

### `public/` — browser-side

Served flat via `express.static(public/)`.

| File | Loaded on | Role |
|---|---|---|
| [`public/boot.js`](/web/public/boot.js) | every page | Connects the live viewer and checks the deployed commit on activation. |
| [`public/landing.js`](/web/public/landing.js) | `/` | Loads the film player when its local poster is activated; handles availability signup and feedback. The poster links to YouTube without JavaScript. |
| [`public/landing/`](/web/public/landing/) | `/` | Kitchen and component illustrations rendered from the current CAD meshes by [`hsm-marketing kitchen-scene`](../tools/hsm/marketing/src/kitchen.rs), plus the film poster. The scene renderer is run on demand. |
| [`public/pretty/`](/web/public/pretty/) | `/pretty/`, `/pretty/enclosure/` | Interactive studio views of the PP061208W reducer and full enclosure. Rotate, pan, scroll or pinch to zoom, and reset. The enclosure offers front-open, rear-open, all-open and closed shell views, with a separate core-insulation toggle. |
| [`public/suppliers/`](/web/public/suppliers/) | `/` | White logos for the landing page's suppliers section, each from the supplier's own site. Fresh Water Systems: its white footer logo. JLCPCB: its header logo, the `logo` glyph (U+E6CC) of its icon font, written as a path. SendCutSend: the approved white logo from its [brand assets](https://sendcutsend.com/brand-assets/) page, its canvas trimmed to the artwork; the approved colors are black, red and white, and only its approved logos may be used. Lulu: its site logo, filled white. |
| [`public/cost.js`](/web/public/cost.js) | `/cost` | Cost overview navigation and sales scenario controls. Three accordion cards show per-unit cost, investment recovery and the 5/10/20 forecast in that order, with headline totals visible while collapsed. Jump links and direct section links reveal the relevant card; recovery controls update its summary. `cost-recovery.js` shares recovery math and the SVG chart with the server. `batch-forecast.js` selects the 5/10/20 plan, defaults to Parts category, and filters suppliers and stock-covered parts. Compact purchase lists scroll; each item expands for source, lots and stock evidence. The overview, category grouping and all three batch disclosures work without JavaScript. |
| [`public/unit.js`](/web/public/unit.js) | Unit pages | Opens the included-equipment disclosure from its link and saves preparation checkmarks in this browser, keyed by serial. Navigation and documents are server-rendered links. |
| [`public/changes.js`](/web/public/changes.js) | `/changes` | Loads more cards as the feed scrolls and opens a card's entry in ContentViewer with its `/changes/<id>` URL pushed, so Back closes it. A tap on a picture, or ← and →, flips each view between Before and After; without it the cards are links, the feed ends in a link to older entries, and the views are radios. |
| [`public/style-guide.js`](/web/public/style-guide.js) | `/style-guide` | Local sample search, tabs, row selection, copy markup and computed style readouts. |
| [`public/brand/mark.svg`](/web/public/brand/mark.svg) | every page | The faucet mark in the Home link and landing hero. Generated from [`../brand/mark.svg`](../brand/mark.svg) by [`hsm-marketing brand-assets`](../tools/hsm/marketing/src/brand.rs). |
| [`public/pan-zoom.js`](/web/public/pan-zoom.js) | PCB material view | Pan, pinch and wheel zoom for board views. |
| [`public/content-viewer.js`](/web/public/content-viewer.js) | `/parts`, `/changes` | Shared modal with swipe-down, Escape, close button and backdrop dismissal. |
| `public/js/viewer/*.js` | `/parts`, `/guides` | The model workspace and guide shelf. |
| `public/css/viewer.css` | `/parts`, `/guides` | Viewer styles. |

The studio's `reducer.js` records the reference STL's SHA-256. `enclosure.js`
reads the same published colored assembly tessellation as the Parts workspace and matches its
linear RGB colors to `/finishes.json`. It groups bodies by finish and cutaway
visibility for fewer preview draws. Cutaway surfaces remain in one BVH; their
opacity changes remove them from traced light, while mesh visibility controls
the immediate preview. This avoids rebuilding the assembly on each shell toggle
and adds no second assembly asset. A module worker prepares the assembly's BVH
while its preview remains interactive, and terminates when that work finishes.

Movement uses an immediate preview; the stationary view refines bounced studio
light with a denoising pass. Rendering stops at a sample limit and while the
page is hidden or offscreen. Phones use a lower refinement resolution for the
assembly. The responsive WebGL 2 viewer uses pinned Three.js, mesh BVH and
path-tracer modules from CDNs, with a studio preview available when refinement
is unsupported. It adds no build dependency.

### Parts catalog and viewer

The Parts page renders its overview from the material catalog and [print plate index](/hardware/printed-parts/plates.json). The navigation search can find materials, construction features and the plates on the current page. Model and print links open the shared modal over the catalog, leaving the current group and scroll position in place. `#material:<id>?view=print` opens the workspace's Print view with the published toolpath replay for that plate. `/3d` redirects to `/parts` and carries existing file queries and bookmark fragments through.

Refresh made-to-order and off-the-shelf stills from the repo root with `tools/run -- node web/scripts/render-part-thumbnails.mjs`. Pass material IDs to refresh only those stills. Plate stills read the actual printable geometry and placement from their Bambu projects; [plate preparation](/hardware/printed-parts/enclosure/trial-preparation/README.md) describes the batch.

[`lib/templates/viewer-body.html`](/web/lib/templates/viewer-body.html) supplies the modal shell and Three.js import map. Parts loads the interactive workspace when a visitor follows a model or material link. Guides uses the guide shelf from the same module graph.

| Module | Role |
|---|---|
| `state.js` | Single exported `state` object holding all shared mutable refs (`allFiles`, `currentDetail`, `mountedDetail`, caches, etag maps, `gridEl`). Every other module reads/writes through `state.X`. |
| `scene.js` | Three.js renderer/camera/controls/scene/lighting + ViewCube + animate loop + per-file camera persistence + canvas reparenting (canvases live in `#cad-canvas-host` between opens). |
| `step.js` | STEP loader (occt-import-js), parser, mesher, thumbnail renderer. |
| `faucet-options.js` | The faucet's Sculpted/Industrial style and Black/White finish controls. Style swaps actual assembly payloads in the same view; finish recolors the printed exterior, lever, above-counter gasket, soda faucet tube, including their direct part views. The continuous black 4 mm flavor tubes retain their stock color in both finishes. On narrow screens the choices expand from a compact summary. |
| `xray.js` | Blueprint draws every exposed component with translucent faces and feature edges. The visible component set follows the settled camera and the reader’s visibility choices. |
| `dxf.js` | DXF loader, parser and extrusion mesher. |
| `cad-detail.js` | Shared modal flow for STEP+DXF (`openCadDetail`/`closeCadDetail`); the `CAD_KINDS` table maps type → ext/hashPrefix/loader. |
| `grid.js` | Guide shelf and document search. |
| `parts-entry.js` | Opens the workspace on demand for a Parts link. |
| `material-search.js` | Description, permanent number, alias and manufacturer number lookup in the model companion. |
| `material-panel.js` | Expandable BOM with quantities through assembly levels, geometry selection, reverse ancestry and linked documents. Context representations inspect a named assembly inside an enclosing model while retaining its own BOM. Its selection is the model's: a part chosen in the pane, opened from a search or picked in the model is selected there too (`part-highlight.js`), and **←** steps up one BOM level. A model opened on its own material shows whole and opaque, with nothing selected. |
| `material-sheet.js` | The phone Materials pane: a sheet under the model resting low, at half or near the top. Scrolling its list raises it to the top before the list scrolls, in one stroke; pulling down from the list's top lowers it; a drag, pinch or wheel on the model lowers it, while a tap does not; a part chosen in the list brings it back to half. The canvas keeps its full height under the sheet, and `scene.js` centres the view in the part left uncovered, holding the picture still while the sheet moves. |
| `part-highlight.js` | Draws visible feature edges for Materials selections and marks referenced geometry for checks. A click in the model keeps the component picker's mark and the reader's camera. Leaving a framed Materials selection restores the view held for that file. |
| `instance-view.js` | Frames a Materials selection or installed location and hides the parts crossing its sight lines. Visible surroundings retain their materials. Automatically hidden parts can be restored from the component controls. |
| `material-nav.js` | Permanent `/parts#material:<id>` links and material records with or without geometry. Model drill-downs retain the STEP navigation trail. |
| `live.js` | Refreshes published files and the open model in place on `hsm:files-changed` and `hsm:deploy`. Sets `window.__hsmDeploySoft`. |
| `pcb.js` | Loads on selection of PCB in the Main control PCBA material workspace. Loads its board styles, layers and inspection data. |
| `route.js` | Opens links from the URL hash or `?file=` and follows browser history inside the workspace. |
| `main.js` | Exposes the render tools' browser API, fetches the workspace records and starts routing. |

State sharing pattern is **one shared object** (`state.js`'s exported `state`). Other modules `import { state } from './state.js'` and read/write `state.allFiles` etc. directly. Live binding via the object identity; no per-module proxy or sync ceremony.

`GET /api/materials` reads [`hardware/ledger/materials.json`](/hardware/ledger/materials.json) through `lib/material-catalog.js`, resolving authored part-list imports such as the insertion fixture's `parts.json`. `contracts/materials.js` traverses quantities, ancestry and model bindings in the browser and Node. [`hardware/ledger/materials.md`](/hardware/ledger/materials.md) describes the catalog's identity and authoring rules. The financial BOM remains [`hardware/ledger/bom.md`](/hardware/ledger/bom.md).

The same response carries `costs`. [`lib/part-costs.js`](/web/lib/part-costs.js) allocates every bom.md row and labor.md operation to the part numbers its hidden `<!--parts …-->` tag names ([materials.md](/hardware/ledger/materials.md#costs)), and `contracts/part-costs.js` rolls those up through the BOM. The material panel shows the selected part's cost under its name, with parts in orange and labor in blue. It prices each BOM row at its quantity in the inspected assembly, lists an expanded assembly's own labor and supplies beneath its contents, and can rank the tree by cost. The **Cost** tab itemizes a part's contents, purchase, material, supplies and labor operations. `node web/scripts/part-costs.mjs` reports totals, unallocated rows and catalog counts that disagree with the ledger.

The response also carries `stock`: [`lib/material-stock.js`](/web/lib/material-stock.js) reads physical inputs from [`lib/bom-lines.js`](/web/lib/bom-lines.js) and the material configurations shared with costing. [`lib/stock-ledger.js`](/web/lib/stock-ledger.js) derives opening on-hand and incoming balances from [`purchases.export.json`](/hardware/ledger/purchases.export.json) and [`purchases.md`](/hardware/ledger/purchases.md) through the mappings in [`stock.json`](/hardware/ledger/stock.json), then applies recorded physical activity. The material Stock tab, [`/build`](https://homesodamachine.com/build), `/api/build` and purchasing use those same facts. Completed stock reduces component demand before raw inputs are expanded; incoming stock reduces duplicate purchases and remains unavailable to build until receipt. Purchasing lists inputs without a definition or quote separately from its quoted budget.

[`lib/stock-operations.js`](/web/lib/stock-operations.js) writes completions, receipts and counts through `node tools/stock.mjs`. [Stock records](/hardware/ledger/stock.md) describes the workflow.

3D thumbnails and plain model or material links start with the material companion collapsed. Search results carry `?panel=materials` and open it, including in new tabs and browser Back/Forward. The **Materials** button opens the pane beside the model on wider screens and as a sheet under it on phones, so the model stays in view either way; that manual choice applies to the current view. Component selection updates the material record while preserving whether the panel is open or closed. Closing the panel lets go of a part chosen in it, so the model is whole and opaque again under the same camera, and a drawing being read stays open; material records without geometry open directly as a full panel. `material-panel.js` owns pane visibility and its button state; navigation applies the destination's intent through `applyRoute`.

The workspace toolbar holds the breadcrumb, view switch, drawing controls,
**Materials**, and Close. Component commands float over the canvas so they can
open, expand, and close without moving the model. The view switch fits beside
the navigation controls in 3D and can float below them on narrow phones.
Drawing controls wrap on phones. The embedded reader renders
the sheet without a second header. Zoom and Fit stay in the workspace toolbar;
the drawing's **⋯** menu holds the full reader, PDF download, and pagination for
multi-page documents. On narrow phones, zoom steps also move into that menu.
`DOCUMENT_COMMAND` and `DOCUMENT_STATE` messages connect the same-origin reader
and its host controls. `?embed=1&controls=host` delegates the reader controls to
the workspace; `?embed=1` includes the reader's own toolbar. Escape closes an
open menu before returning to 3D.

Assemblies open their BOM; parts with documents open Documents, with their own
engineering drawing pinned first. Empty relationship tabs are omitted. Material
actions, including the permanent link, sit in the record's **⋯** menu. The **3D /
Drawing** switch preserves the model's camera and selection.

Search results in Materials and expandable BOM rows show direct and total BOM-item counts. Direct counts cover immediate rows. Totals follow every nested assembly path. Each row counts once regardless of its quantity. Faucet counts use the selected style and finish. A `#material:<id>?tab=bom` link opens Materials on its BOM tab. The Materials tabs count the displayed BOM's items, recorded uses (containing assembly paths and associated tools and equipment), and distinct linked documents, including documents inherited from containing assemblies.

Every selected component offers **Open component** or its canonical part model. Source lookup uses the material catalog before name aliases. Components without a standalone STEP use a `?component=` view of the owning model's named body or branch, preserving the STEP breadcrumb and browser Back/Forward behavior. The loader reads the owning file and filters its geometry; the view creates no second CAD file or material identity. Picks continue to name the owning geometry file. Cataloged assemblies include numbered records for their fitted tube runs, context geometry and tooling workpieces.

The Puppeteer escape hatch `window.__hsm` is set from `main.js` after all modules have loaded; its shape is part of the contract with [`tools/render/render-dxf.js`](/tools/render/render-dxf.js) (which lives at the repo root and imports `web/server.js`) and must not change without updating it.

## Unit pages

`/0001` presents the soda machine, faucet, and install kit. Its Get started page links the
seven installation steps to the matching pages of the install guide; Guides opens the quick
start, full booklet, and care pages. The cobalt layout is in `public/css/unit.css`. The common
head supplies boot behavior, icons, and metadata, with IBM Plex Sans and the unit page's theme
color. The pages work without JavaScript; the disclosure's direct link and saved checkmarks
are progressive enhancements.

`public/unit/faucet.webp` is the optimized copy of the install guide's committed
`hardware/install-guide/assets/steps/pour-base.png`. Regenerate it with
`node web/scripts/build-unit-assets.mjs`, using the Sharp dependency in `tools/render/`.

## Live viewer updates

The running site reads the publication pointer and adopts the changed files.
It sends their paths over `/ws` so an open viewer can refresh in place.
The WebSocket hello carries the deployment commit. On focus, visibility
and pageshow, `boot.js` also checks `/api/version` and reconnects a stale socket.

## Where things go (cheat sheet)

| You want to… | Touch |
|---|---|
| Add a new page at `/foo` | `lib/foo.js` (new) with `mountFooRoutes`, `import + mountFooRoutes(app)` in `server.js`. Add to `tests/smoke.test.js`. |
| Add per-page client JS | `public/foo.js`, link from `lib/foo.js`'s body via `<script src="/foo.js" defer>`. |
| Change something on the viewer | The relevant `public/js/viewer/<module>.js`. Don't put viewer-only things in `public/boot.js` — that loads on every page. |
| Add a new feather glyph | `lib/icons.js`, then import and use in the consumer. Don't inline SVG strings elsewhere. |
| Walk a directory by extension | `import { walkFiles } from "./walk.js"` (server-side). |
| Open a CAD detail modal | `openDetail(file)`, `openDxfDetail(file)` or `openGlbDetail(file)` from `cad-detail.js` — one name per kind, which is what `route.js`'s `OPENERS` tables. They are the whole of `openCadDetail(type, …)`; don't write a parallel modal flow. |
| Persist some viewer state across opens | Add to `state.js`'s exported `state` object. Don't introduce a fresh module-scope `let`. |
| Add a live event type | Define the frame in `contracts/ws-frames.js` and its browser event in `contracts/client-events.js`. Dispatch the event from `public/boot.js`. |

## Things that are NOT here

- No bundler (esbuild/webpack/vite). Browser ES modules + the importmap in `lib/templates/viewer-body.html` is the whole story. If you reach for a bundler, ask why first — most "needs a bundler" arguments here are for problems we don't have.
- No framework (React/Vue/Svelte). The viewer uses Three.js + plain DOM; the rest is server-rendered HTML + small client modules.
- The site is public. Viewer preferences live in the browser.
- No browser in `npm test`. The suite holds what stays still — the server boots, the public route surface answers, the walkers and the contracts agree. `npm run test:browser` is the browser pass, on demand. What the viewer renders moves with the hardware: which assemblies exist, which parts fill a branch, what a readout chip reads. If you reach for an assertion on one of those, ask why first.
