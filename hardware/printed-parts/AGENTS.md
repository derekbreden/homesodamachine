# Printed parts

[Printing the Machine](../printing-the-machine/README.md) tells the lessons behind these
rules on the prints that taught them, sorted by plastic. Use it for both parts and coupons.

## Publish loop

Find a part by the description Derek uses:

    node tools/find-part.mjs "water regulator"

The search shares the website's catalog and matcher. Its source producers and build targets
come from the build graph. Use the returned targets to select the affected parts; include the
assembly producer when changing installation or adding a source to an assembly.

Before the first rebuild of an enclosure geometry change, take its
[before snapshot](../../changes/README.md):

    node tools/changes/change.mjs snapshot

Build and publish through the normal print build, with the selected native targets:

    tools/run -- hsm-print-build -- //:enclosure-back-top

Multiple target labels select related parts together. With no labels this runs the normal
print build. It resolves generator programs and dependencies, carries their completed outputs,
and publishes each changed producer while the rest continue. Use this entry point for an
ordinary edit; standalone Cargo and generator commands serve investigation of a specific stage.

Link the published model as soon as a relevant changed part is available. Continue focused
inspection while Derek can view the attempt, and state what remains under review. A partial
assembly can contain parts from different completed producers; first view does not establish
print readiness.

When a part is ready to print, give Derek the website Print-view link
(`https://homesodamachine.com/parts#material:<id>?view=print`) rather than listing local STL paths,
bed orientation, walls, infill, or support settings in prose — the site's Print tab is how he
previews a print. Slice and review the plate with [`enclosure-print-prep`](enclosure/trial-preparation/README.md)
and publish its replay with `node tools/print-plan.mjs --material <id>` (passing `--all-parts` on a
multi-part plate) so the link opens the current toolpath replay and emitted settings.

The pump retainer's standalone files carry one printable clamp. Its seated model places
independent copies and their purchased hardware in the assemblies and named views. Select the
assembly producer when changing their installation; the publisher retains the installed bodies.

After the publish is live — never before, and never as a gate in the build path — lint the
piece you changed and fix what it flags while Derek is already looking:

    tools/run -- tools/hsm/target/release/geometry-lint <piece>.stl

The [native review command](../../tools/hsm/mesh-review/README.md) reads the saved print mesh
and optional exact-facet source binding; it starts no geometry build.

Findings print as pick text: paste one into the model viewer's Find box, or feed it to `hsm-pick read`.
Answers live in `lint-answers/`, at each piece's own path; its AGENTS.md says when a finding is
answered instead of fixed. A defect fixed at one station usually has siblings; the lint's job is
to find them before Derek does.

Once the publish is live, record the change from that snapshot: the view that shows it, before
and after, as [`changes/README.md`](../../changes/README.md) describes.

## Before and after a print starts

Before a print starts, aim for a final draft ready to ship to customers, not a
rough trial: finish known fixes and audit the slice first. Sessions whose work
meets in one part do not hold or freeze for an unstarted slice — keep landing
work in whatever order it finishes so the next slice picks it up.

Once a print has started or finished, its job is to teach us something. Never
treat a running or recent print as sunk cost, never freeze `main` to stay
matched to what is on the bed, and never recommend a compromised workaround to
save filament or avoid reprinting.

## Feature junctions and fewer edges

Fewer edges takes priority over thicker material. Prefer broad continuous faces
and simple pocket boundaries ([Simple, geometrically](../../calibration/Glossary.md#simple-geometrically)). With equally simple boundaries, prefer thicker
stock and greater printed volume. Add a curve, step or local recess only for
a named fit, bearing, drainage or access requirement.

A pocket near a wall extends flush to that wall. Do not leave a lip, strip or
ledge between the pocket and the wall. When a larger pocket with a uniformly
lower floor replaces a group of small pockets, choose the simpler floor and
carry it clear to the wall, even when that removes more material. Preserving
printed volume does not justify extra edges.

One job is one solid object: a part that needs a second part to hold it together is
redesigned, not covered or keyed. Fewer edges is better. Saving material is not a goal;
no part is thinned, skeletonized or pocketed to use less of it.

Features that meet — a standing boss on a face, two intersecting cuts, a sloped
trough meeting a cross-channel, a dry island or apron meeting a wall — take their
shared plane, bound or elevation from one named constant or helper, never from a
second literal number. Intersecting sloped cuts terminate on a coplanar miter
plane rather than a vertical end wall.

After publishing a geometry edit, inspect close-up rendered views of every
junction the edit created or touched alongside `geometry-lint`. `geometry-lint`
flags micro-artifacts (`step`, `bump`, `sliver`, `thin`); close-up views catch
clean-sided unnecessary edges (vertical stub cliffs, short aprons, misplaced
bounds, warped quads) that whole-part views hide and numeric checks pass. Account
for every visible edge at the junction by the functional job it performs.

## What each file shows

The physical print is the part. The files answer different questions about it:

- Rust source and `.step.npz` — the authored construction and its fine model, with recorded
  surfaces and source contributors. A standalone `.step` is an export where a consumer needs it.
- `.stl` — the tessellated geometry the slicer reads: the closest file to the print.
- `.step.mesh` — the payload the model viewer draws. Assembly payloads reference immutable part meshes
  and their placements. Picks name the displayed payload and its digest.
- `hsm where`, `gap`, `section` and `ray` answer questions about those exported meshes without
  rebuilding them. A source edit reaches a query after its producer writes the new payload.
- [`hsm-pick compose`](../../tools/hsm/inspection/README.md) composes typed numeric picks;
  `hsm-pick read` locates pasted pick text on the available representations.

That last reading is a LOCATION AND NOT A VERDICT. The payload's tolerance is a distance
bound, so a feature shorter than it is collapsed and bridged while the reading never leaves
budget: a coordinate can be real on the payload alone and still be a real defect — that is the
payload reporting geometry it could not draw, and what cannot be drawn at that scale usually
cannot be printed at it either. A surface comparison says where a thing shows up. It never
settles whether what somebody saw in the viewer was there.

## Supports

PET-GF uses Support D's contact and bridge settings from the shared
[`petgf.profile.json`](petgf.profile.json). Current preparers inherit those settings even when
their other settings come from an accepted older print. Keep embedded filament
bridge speeds consistent with the project. The
[rollout record](support-D-rollout.json) identifies the current projects and
their slice status. Historical print archives retain their original settings.
Support D selects contact and interface treatment; each part retains its
support style, rooting, removal access, authored fins and support-free regions.
Check the actual emitted contact planes and underside recovery paths when
preparing a part. Coupon acceptance applies only where the same removal access
remains available in the complete part.

Faucet incline, curved-rim and fin-wall support trials live in
[`faucet/README.md`](faucet/README.md#supports).

Use Tree (auto) with the saved Bambu default style for accessible exterior
features. Enclosed cavities must not contain rectangular normal supports,
whether explicitly added or chosen automatically. Select Tree Slim for the
front pump cavities, lower pump retainer and rear enclosure, and inspect the
emitted branches and their removal openings. Geometric access alone does not
establish easy removal. A bed-footprint constraint does not justify trapped
normal supports.

Every tree support stands on a trunk that thickens toward its root and branches
thinner only near its tips. No support is a trunkless tower, whether a cluster
of tip-sized columns or one or two alone. Recipes keep the shared profile's
branch diameter, diameter growth and wall count (`tree_support_branch_diameter`,
`tree_support_branch_diameter_angle`, `tree_support_wall_count`), and a
`tree_support_branch_angle` override still leans enough for tips to merge into
a trunk. The
[stopped Mark 1 back-top](https://github.com/derekbreden/homesodamachine/blob/be9d14cbe9c55f91699b08e664847ef8d858125e/hardware/printed-parts/enclosure/enclosure/prints/2026-11-14-back-top-engineering-stock-z-mark1/physical-result/physical-result.json)
records tip-sized towers that did not survive, so some of the surfaces they
were to carry printed with no support under them.

Short Bambu tree supports rooted on a cavity floor with an open sliding or
removal lane are accepted; normal supports and tall trees starting well below
the cavity do not share that acceptance. Read the actual tree bases, interfaces
and first deposited courses of every exposed underside from the native slice —
allowing supports on model material or reading support topology alone does not
establish where the slicer roots them or whether every underside is covered. A
bridge path needs a landing at both ends; follow the first paths across an
opening to the deposited courses that carry them, and keep blind pilot roofs
outside support enforcers.

For visible overhang edges with reported roughness, follow the edge with a
removable fin wall and retain Tree(auto)/Default on the remaining surfaces.
Use interrupted arcs on curved edges, with release gaps away from the most
visible midpoint, and keep each manual support's reason and scope beside its
part (see [`faucet/README.md`](faucet/README.md#supports) for the accepted
faucet-base arc result).

Every printable piece in the enclosure assembly follows **Support-removal strategy** in
[`enclosure/enclosure/README.md`](enclosure/enclosure/README.md#support-removal-strategy).
Enclosure parts and their receiver coupons use the shared `petgf.profile.json` tree supports and their
production print orientation. The four-screw nameplate prints without supports, with its flat back
directly on the bed and counterbores facing upward. Ordinary enclosure walls, webs and joint ends
use the nominal 3 mm wall section. Remove cut remnants and tapered tips that leave thin fins.
Apply thinner-section exceptions only to the specific flexure, cover or other feature that
requires them.

Use the shared project's first bed layer and ordinary layer schedule. Keep the
production schedule for geometry and fit comparisons. If a requested dimension
slices to the same opening, report the emitted dimension. Treat any change to
the layer schedule as its own experiment. Expanding
print-down show rounds use an additive chamfer tangent to their retained taper,
following [`enclosure/enclosure/numbers/structure.rs`](enclosure/enclosure/numbers/structure.rs): 0.5 mm outward per millimetre of build rise.
Use six walls locally through that transition band, saved speeds and wall-first order,
15% infill/wall overlap, and no supports on that exterior transition. Derek's accepted
tee-carrier surface is recorded in
[`enclosure/tee-carrier/physical-acceptance.json`](https://github.com/derekbreden/homesodamachine/blob/a5e21ae84af9e907ee83d64db26d29ae19bc407f/hardware/printed-parts/enclosure/tee-carrier/physical-acceptance.json).

Retain 0.08 mm for inward/top show rounds. Functional flat lifting ceilings, sliding
seats and retention bearings keep their required shape and receive accessible supports
where needed. Check emitted first/second-layer bead overlap and support contacts;
small bodies without interface labels count. A fine layer band alone excludes no support.
Other parts using the shared geometry still require their own native slice and physical
surface check before claiming the tee result transfers to them.

## Bed adhesion (PET-GF on bare Textured PEI)

Large PET-GF parts printed on bare Textured PEI (all four enclosure quadrants,
cold-core shell and lid, funnel frame, and sharp-cornered flat bases) use our
separate-object **Full Coupon 8 heavy snap-off perimeter brim** (`heavy_perimeter_brim`
in [`pieces.json`](enclosure/trial-preparation/pieces.json): `10.0 × 3.08 mm` box-beam
collar with 2-layer discrete snap teeth, `brim_type: no_brim`, `brim_width: 0`). Do
not fall back to Bambu Studio's `auto_brim` (which silently emits zero brim beads on
broad footprints and breaks away on sharp corners), and do not skip the brim because
a part has lower chamfers or exterior tree roots — configure the brim to fit them:

- **Vertical walls (`elefant_foot_compensation = 0.15`)**: `collar_gap_mm = 0.75`,
  `contact_gap_mm = -0.06`, `part_elephant_foot_mm = 0.15`.
- **Expanding lower chamfers/corbels (`elefant_foot_compensation = 0`, e.g., `back-top`,
  `funnel-frame`)**: widen `collar_gap_mm` (e.g., `2.30`) so the `3.08 mm` collar stays
  clear of the flared wall, with `contact_gap_mm = 0.06` and `part_elephant_foot_mm = 0.12`.
- **Open interior cavities with bed-rooted trees (e.g., `front-top`, snap caps)**: set
  `exterior_only: true`.
- **Exterior bed-rooted trees or detached Z = 0 islands (e.g., `back-top`, `funnel-frame`)**:
  open bare-bed pads with `exclude_boxes_print_mm` (in pre-yaw print coordinates) and
  inspect the generated brim overlay against the `Z = 0..3.08 mm` cross-section and tree
  feet before slicing.

## Filament use

PET-GF uses the [localized cooling policy](cooling/README.md): ordinary part
cooling and auxiliary part cooling are off. High cooling is for the bridges
and substantially unsupported wall paths and their fresh foundation courses, not whole layers,
short layer times or ordinary walls. The shared `petgf.profile.json` and current
preparers select 70% bridge/overhang cooling at the 50% unsupported-width
threshold. A 0% threshold cools every exterior wall in Bambu Studio and does
not express this policy. Keep fan-always-on and fan pre-start off. A feature
may use up to 100% cooling when its underside needs it; scope that choice to
the actual paths. The shared output stage retains cooling and bridge-limited
deposition speed in those recent underside footprints. Ordinary structural
paths retain their selected recipe. Historical G-code is evidence, not the current recipe.

Derek wants every spool used fully, with reloading during a print as needed. Remaining
spool quantity is not a launch condition: do not ask for its weight or an estimate, or
hold a ready print for a quantity confirmation. Use the correct material mapping and
ask for reloading only when an actual runout requires it.

## Printer allocation

Read [bed placement guidance](../../tools/bambu-printers.md#placement-on-unseasoned-plates)
before laying out a plate. On unseasoned outer regions, keep model/support/brim
beads at least 20 mm inside the usable bed boundary; center small coupon plates
and aim for 80 mm where the complete test fits. Verify the native full-bead
envelope, not only the CAD bounds.

Derek's request to start a print on a printer confirms that its bed is clear.
Do not ask for a separate bed-clear confirmation.

When both printers are loaded with suitable material, have clear beds and are ready,
distribute the authorized test parts across both printers. Derek prefers using both
ready machines to leaving one loaded and idle while combining everything on a single
plate. Preserve each printer's own profile, nozzle mapping and Z trim, and keep the
startup spacing below.

For a single job that either ready printer can handle, prefer the printer that
has been idle with suitable filament loaded longer. Compare the idle-and-loaded
period, not idle time alone. A printer without the required material loaded is
not an equivalent candidate; both printers are not always loaded with PET-GF.

## Printer startup spacing

H2C and Mark2 share a circuit. Wait at least **three minutes after one printer accepts
a job before starting or resuming a job on the other**. Apply this to power-loss
recovery too, checking for an already-running job before sending anything. This is
Derek's trial interval for the reported startup breaker trips. The sender serializes
app access but does not enforce the interval. Record both launch times; see
[`tools/bambu-printers.md`](../../tools/bambu-printers.md#shared-circuit-startup-spacing).
