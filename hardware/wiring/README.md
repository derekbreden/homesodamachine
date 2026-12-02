# Installed enclosure wiring

The enclosure's electrical graph and selected installed geometry live together in
this model. Every insulated conductor has a stable ID, two named attachments, a
stock profile, an assembly owner and a routed centreline. Each distribution bus
is an explicit electrical interface.

- [Populated enclosure](../manifold-layout/enclosure-assembly.step): hardware,
  printed pieces, wiring, connector housings and fuse-splice insulation together.
- The wiring assembly on its own, `enclosure-wiring.step`, written with the resolved
  model when the wiring is materialized by hand.
- The resolved model, `enclosure-wiring.json`: terminal positions and directions,
  sources, nominal dimensions, connections, routes, lengths and service boundaries.
  The conductor worksheet, `enclosure-wiring.csv`: one row per physical conductor.
  Both are written when the wiring is materialized by hand
  ([Editing and materializing](#editing-and-materializing)), not by the assembly build.
- [Compressor cable views](https://homesodamachine.com/changes/2026-10-20-2338-compressor-cable):
  shared cable corridor and fuse fanout.

The model covers the AC inlet, PSU, compressor/fuse lead, earth bonds, 12 V
distribution, diaphragm pump, all eleven valves, condenser fan, both pump motors,
rear faucet jack, enclosure display, gas sensor, two temperature probes and all
ten reeds. The external line cord and the faucet's outboard umbilical end at
their enclosure interfaces. J2 OUT4, J4 IO23/IO27 and the I2C expansion header
have no installed cable.

## Attachments and fidelity

`modeled` means a location follows the existing native part geometry. It is not a
physical acceptance. `nominal` marks a layout dimension or proposed solder-joint
region. `unlocated` keeps a required electrical connection whose precise device
terminal is absent from the reference model. These states are separate from the
route's status.

Valve attachments use the separate native metal spades. G/J's proposed wire exit
is aft from the tab engagement region; the tabs and disconnects can bend. The
model imposes no rigid Faston boot box on a valve or pump-motor tab. Board pin
identities and physical XY positions come from the fabricated `pcba.circuit.json`,
carried through the native board pose. J10's side wire entries are separate from
the screw-head direction. The tilted display and vertical pump motors retain
their own reference frames. Their terminal locations remain explicitly
unlocated; the shared passage describes proposed installed wire dressing.

The twelve XH housings (`J1`–`J7`, `J9`, `J11`, `J13` on `pcba`, plus `J1` on
`reed-stick-a` and `reed-stick-b`) use nominal dimensions from the
[JST XH drawing](https://www.jst-mfg.com/product/pdf/eng/eXH.pdf): 2.5 mm pitch,
5.7 mm depth, 7.5 mm housing length, 9.8 mm assembled height above the board on
vertical main-board headers and 14.3 mm mated length on the right-angle
reed-stick headers. Their outer profiles and wire throats are layout envelopes;
latch details and the on-hand copies' fit are unmeasured.

The four J13 conductors leave the board stacked 1.9 mm apart, over the J6 leads
and west of the Y-B stem elbow. They cross front-top's common rear electrical
mouth side by side, `AM2`, `AM1`, `BM2` and `BM1` from +X to −X, below the J9
display ribbon. The pairs turn through the integral transverse channel into
the two motor terminal rooms. Each lead ends in a Faston receptacle on its
motor tab. J9 shares that rear mouth and rises through the display chimney;
both 4P silicone ribbons stay bare end to end.
The passage centres come from the same native geometry that cuts front-top.

J9's free fore descent stations lie at Z281.5 beneath the 4 mm flavor-A
crossover. The selected J1-positive-C/D free bends have a 0.6 mm west,
0.8 mm aft offset. Electrical endpoints and the integral passage stations
retain their selected coordinates. The
[scoped native routing reading](../mechanical-qualification/enclosure-above-core/stem-elbow-routing-review.json)
records these six free-bend changes with the front reservoir stem elbows.

The compressor's three conductors share one jacket corridor (`terminal-compressor-cord-jacket`,
8 mm OD) below the funnel frame, through the gap between the valve banks and into the
compressor bay. The two multi-ribbon front-going manifold trunks likewise carry modeled
annular PET braided mesh jackets: `terminal-manifold-a-trunk-jacket` (7.5 mm OD, 1/2-inch
PET mesh around J1's seven front-going leads `COM` and `OUT3`–`OUT8`) and
`terminal-manifold-b-trunk-jacket` (6.0 mm OD, 1/4-inch PET mesh around J2's three
front-top leads `COM`, `OUT1` and `OUT2`). Each jacket's core positions rotate together
through its bends, preserving their section spacing, and each end fanout has independently
editable stations.

The thermal fuse's dressed 1 mm leads continue beyond the reference's fixed
3 mm straight stubs to proposed insulated splice regions beside the retained
power box. The front lead uses the reference's 35 mm side and the aft lead its
20 mm side. The compressor earth runs in its jacket's PE core to port 3 of the
rear PE WAGO.
Final donor contacts remain unlocated beside the native power-cover envelope.

Exact compressor, fan, pump-motor, diaphragm-pump and display terminal details
remain unlocated. The carbonator's earth ring clamps directly to the existing
upper vessel rim. Its wire mouth and upward barrel share the rim attachment's
datums. The lead joins the shared west-side sensor riser above the vessel
plate and terminates in port 2 of the rear PE WAGO below C14.
Power-wire insulation
ODs and recovered heat-shrink dimensions are editable layout allowances. Those
allowances do not establish a reason to change the surrounding hardware.

The two temperature probes' bare leads and the carbonator reeds' leads terminate
at proposed insulated splice regions outside the coil. Their detailed bare-lead
dressing remains part of device integration. The carbonator's reed pair shares
one common.

Each flavor reservoir carries a drop-in SMD reed-stick PCBA (`HSM-0588`) seated
in integral PETG C-rails on its dry wall, with a right-angle 5-pin SMD JST-XH
header (`J1`, `C7429674`) pointing upward. Five insulated 22 AWG conductors crimp
into a mated `XHP-5` housing (`terminal-reed-stick-a`, `terminal-reed-stick-b`)
carrying four level signals and one common return directly from each stick. The
free conductors rise through the foam. A's leads pass through the equipment lid
to `J6`. B's leads exit through the flush-front dovetailed potting boss in the
fore shell wall (sealed with GE Advanced Silicone 2 before pouring) and rise
outside the shell; its four signals terminate at `J7` and its common at
`wago-reeds-b`. [Reservoir level sensing](../printed-parts/cold-core/reservoir/level-sensing.md)

The temperature bus has one shared three-conductor path between probes.
The incoming V/DATA/GND leads feed the coil probe first, then continue to the
carbonator-wall probe. The coil-side route turns aft below the PRV vent at
world Z184, then rises at Y347 to the shared riser. Its tangential splice rows
are proposed harness joints; they do not specify the TO-92 package pin order.

Reservoir B's fore shell wall carries a flush-front dovetailed potting boss at
appliance Z227.4–233.4. Feed the five free lead ends through the boss and pack
its interior with silicone before pouring the foam; fit the lid-side `J7`
housing and `wago-reeds-b` junction after threading. The reed sticks and harness
runs below the foam surface are permanent after cure.

The shared west-side `sensor-cable` loom at world X−48/Y347 carries seven
conductors: the three temperature-bus leads, CLO, CHI, their continuous common
and the green solid carbonator PE lead. It follows an R5.5 transition below
the equipment lid to the Ø7.5 mm opening at world X−78/Y320/Z253.4. The
nominal packed loom envelope is 6.6 mm. The fixed east-side reeds retain
their positions; their three leads transfer over the open vessel head at
world Z225/Y352 to the west riser. Lay these free lead transitions while the
body is open, before the foam pour. Foam locates the loom below the lid.
Thread its free ends through the equipment lid before fitting the outside
terminations. Above the lid the signal looms follow the west PCB approach; PE runs aft and drops into the rear PE WAGO. The
temperature and reed commons keep their separate existing WAGO connections.

## Routing and assembly

Finish the mechanical layout before placing Wagos or routing wires. Position
them around the finished mechanics. Existing Wago positions and wire routes
can move to accommodate a mechanical change.

Insulated wires may lie against a surface or another wire. They need room
to occupy their routed space: avoid trapping them on all sides in a narrow
channel or sending them through solid stock. A uniform 1 mm gap around each
wire is not a design requirement. Local room readings remain manual design
reviews; they add no build or commit check.

`selected_layout` identifies the installed course. The manual routing report
checks its wires and jackets against larger bodies; wire-to-wire and
wire-to-tube contacts are excluded. Endpoint contact is local to the named
attachment. Terminal fidelity and physical harness handling retain their
separate recorded scopes.

The manifest lists every wire crossing between the base, cold core, front-top
and back-top. The four J13 conductors run from the board on the cold core to
the pumps carried by front-top. The lower pump retainer is a mechanical piece;
it carries no separate electrical connection.

A drawn route does not establish that the dressed harness permits every enclosure
assembly and closing motion. Terminal access, actual ribbon web/branch dressing,
sleeve fit and service slack remain assembly details. Centreline lengths exclude
hidden termination insertion and a final cut allowance; the CSV is not a cut list.
The mechanical assembly scorecard retains its mechanical scope. Wiring review is
the separate, manually invoked reading linked above.

## Editing and materializing

The current wiring source is typed Rust and authored route data:

| Source | Responsibility |
| --- | --- |
| `tools/hsm/assembly-docs/src/wiring/graph.rs` | Conductor identities, nets, endpoints, shared buses and owners |
| `tools/hsm/assembly-docs/src/wiring/terminals.rs` | Pin maps, attachment positions, directions and fidelity |
| `installed/connector-map.json` | Fabricated board pin snapshot and its source bindings |
| `tools/hsm/assembly-docs/src/wiring/model.rs` | Stock profiles, rounded paths and modeled lengths |
| `tools/hsm/assembly-docs/src/wiring/routes.rs` / `installed/route-overrides.json` | Hardware-relative route families and authored stations |
| `installed/bundle-routes.json` / `tools/hsm/assembly-docs/src/wiring/bundles.rs` | Shared corridors, fanouts and jackets |
| `tools/hsm/assembly-docs/src/wiring/terminations.rs` | Housings, fuse leads and joint insulation |
| `../manifold-layout/installed-machine/wiring/sources.rs` | Current typed dimensions, placed hardware and fine-model measurements |

The [installed machine](../manifold-layout/installed_machine.rs) resolves the wiring
against its physical hardware and publishes the conductors, terminations and jackets
with the current machine. The print build publishes completed producers progressively.

The optional [native bench export](../../tools/hsm/wiring/README.md) writes the resolved
manifest, conductor worksheet, numeric recipe and standalone wiring geometry on request:

```sh
tools/run -- tools/hsm/target/release/hsm-wiring
```

It reads the normal build's retained placement and physical model and uses the same
native route calculations. The manifest names the physical model, numeric recipe,
producer binaries and written wiring by digest. `--output DIR` selects another bench
destination; `--numbers-only` exports the recipe and worksheet for inspection.

The tracked `connector-map.json` carries the fabricated board's pin positions and source
hashes. Refresh that snapshot alongside its PCB export. The normal machine reads the
tracked map and does not need an ignored circuit export.

Use the current published geometry for a focused design question:

```sh
node tools/find-part.mjs "wire"
hsm where wire-
```

The returned identities locate conductor bodies for `hsm gap`, `hsm overlap` or a saved
`tools/inspect-part.mjs` inspection. These run when the current question needs them.

The installed graph contains 94 conductor routes. Its twelve WAGOs comprise
ten 221-413 connectors and the two manifold commons, one 221-415 and one
221-420. Three 221-413 joins finish the compressor hot, compressor neutral and
pump-positive branches beneath the removable funnel frame. Each has two
populated ports and one unused port. Their separate pigtails preserve the
open-bench preparation and final through-opening connections.
The three connectors seat edge-on in the west wall of back-top. From the display toward the rear, the wells hold compressor neutral, compressor hot and pump positive. The bank joins the front seam rib to the roof. Its wire mouths face inboard and its levers face the display.

The front-going sleeved J1 and J2 manifold trunks (`manifold-a-trunk` and
`manifold-b-trunk`) run east behind the funnel-frame skirt (`Y = 265..274.5`,
`Z = 314..315`), descend through the open canal west of V-B (`X = 10..18`) and
split cleanly over and under V-B's low fore inlet: `manifold-a-trunk` (1/2-inch
PET mesh, 7.5 mm OD) crosses east over V-B's inlet at `Y = 213.5, Z = 294.6`
below the `Z = 299.9` funnel-frame underside and drops into the lower tier of
`foam-cap-lid-top`'s stacked round-bundle cradle (`X = 77.2, Z = 258.8`), while
`manifold-b-trunk` (1/4-inch PET mesh, 6.0 mm OD) crosses east under V-B's
inlet and `drain-outlet-stem` at `Y = 212.5, Z = 266.8` directly into the
cradle's upper tier (`X = 77.2, Z = 266.8`), with bare `J2-FAN` riding beside
it into the cradle's east cusp (`X = 80.2, Z = 263.1`). J9 retains the
`Z = 297.6` crossing and the shared rear electrical mouth and chimney. The
faucet leads pass west of the pump head
and butterfly keys. The rear neutral WAGO stands upright west of the
continuous pump seat, with its wire mouths facing fore and levers facing east.
Load the rear junctions with back-top separated from the cold core. The diaphragm-pump leads follow the saddle's outside
aisles before turning toward the motor's aft lead exits.

The four core junctions drop into the lid from above. V12 and ground share the
pedestal beside V-B, with V12 toward the front. The sensor common sits at the
front edge and the reed common sits aft of V-B on the right. Lift a connector
10 mm straight up to free it for wiring. Remove the funnel and frame for a
straight approach from outside the enclosure.

For board service, remove the funnel and frame. The three final joins can be pulled straight inboard out of their west-wall wells and brought toward the front well for lifting through the opening. Disconnect the
V-B-to-Y-B return and cradled drain before withdrawing J11. The
[current housing sweeps](../mechanical-qualification/enclosure-above-core/connector-service-review.json)
retain J1/J2's 17 mm lift and 8 mm fore movement; J11 lifts 6 mm, moves
10 mm east and lifts another 20 mm, clearing the installed Reservoir B draw.
