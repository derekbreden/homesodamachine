# Electronics above the cold core

The PCB lies flat on the west side of the cold-core roof, with its long axis
fore–aft. The diaphragm pump and V-B belong to that core. Back-top carries
V-A/V-K, their fitted plumbing, the water header, the PSU and both relays.
The PSU mounts base-up in its shallow ceiling recess; both relays mount to the dry west wall. The display,
the two pumps with their underside retainer and the front valve coils belong to `enclosure-front-top`.

The fore–aft flow meter travels with back-top between the CO₂ group and pump.
Its fixed body sits in an integral east-wall seat with a separate snap cap;
the moving collets remain free. Its three leads leave the downward-facing native wire boss.
The accepted R14 holder, continuous inlet and foam sleeve travel with the meter;
the uncut tube passes through the core's plain guide.

The ceiling is continuous behind the funnel aperture, so every end beneath it
is landed while back-top is open on the bench. Once the box is closed, the
final connections are made through the funnel opening with the drop-in frame,
silicone and cover off. The frame stays out through commissioning. The plug,
stub, elbow and drain cradle travel with the removable frame; disconnect the
V-B feed before lifting it.

The production placements are in
[`machine_layout.rs`](/hardware/manifold-layout/machine_layout.rs) and
[`routes.rs`](/tools/hsm/assembly-docs/src/wiring/routes.rs).
The complete installed electrical graph, native terminal frames, individual
conductors, connector housings and shared cable routes are in
[`installed/`](/hardware/wiring/installed/). These are proposed installed
geometry. The [native review records](https://github.com/derekbreden/homesodamachine/blob/4a946b5244ef0c8415e1b16741c4e932af14863e/hardware/wiring/installed/above-core-review/README.md)
state their artifact-bound geometry scopes. Actual harness dressing, connector
fit and donor terminal locations retain their stated qualification limits.

## Junctions and mounting parents

| Junction | Connector | Parent | Connections |
|---|---|---|---|
| H | 221-413 | Back-top rear wall | C14 L; PSU L; relay 1 COM |
| N | 221-413 | Back-top rear wall | C14 N; PSU N; compressor neutral pigtail |
| G | 221-413 | Back-top rear wall | C14 PE; carbonator bond; compressor PE |
| V12 | 221-413 | Cold-core lid | PSU V12; relay 2 COM; PCB J10 V12 |
| GND | 221-413 | Cold-core lid | PSU GND; pump negative; PCB J10 GND |
| Sensor common | 221-413 | Cold-core lid | PCB J4 GND; temperature common; flow-meter common |
| Reservoir B common | 221-413 | Cold-core lid | PCB J7 GND; reservoir B reed common; carbonator reed common |
| Manifold A common | 221-420 | Front-top east wall | PCB J1 COM; valve A–H positive leads |
| Manifold B common | 221-415 | Front-top east wall | PCB J2 COM; valve I/J/K and condenser-fan positive leads |
| Compressor N join | 221-413 | Back-top west wall, front well | N junction pigtail; compressor neutral core |
| Compressor H join | 221-413 | Back-top west wall, middle well | Relay 1 NO pigtail; compressor switched-H core |
| Pump positive join | 221-413 | Back-top west wall, rear well | Relay 2 NO pigtail; pump positive |

The rear H/G connectors share a column at X−85, with H at Z264 and G at
Z296.5. N sits beside H at X−54/Z266. All three centres are Y457.5. Their
wire entries face fore, their levers open upward and their individual wells
have 45° roofs back to the rear wall. They stand below the PSU and clear
C14, the data jack and pump.
The four core-side
221-413 connectors sit in two vertical pairs on the PCB-facing back of V-B's
wall. The fore pair holds sensor common above V12; the aft pair holds
reservoir-B common above GND. Their wire entries face fore or aft and their
levers open west toward the PCB. The printed wells capture each connector's blank
rear half with 3 mm stock. The manifold common connectors retain their native
front-top stations and their two lever faces remain accessible from the front
assembly's open interior and through the funnel opening. Three more 221-413s
seat in the west wall of the back-top below the removable frame. From front
to rear, the wells hold compressor neutral, compressor hot and pump positive.
Make these joins through the opening with the frame off. Each connector has
one spare port. Close its levers and push its blank rear half into the well
with the wire mouths facing inward.

The PSU's wire entries face fore/aft. Its screw axes point down from the ceiling. Land and inspect these terminals on accessible back-top before
closing the quadrants; the continuous ceiling provides no separate rear hatch.

## Inputs

Use the per-unit [BOM](/hardware/ledger/bom.md),
[AC and DC wiring schedule](/hardware/wiring/ac-wiring-schedule.md), and
[cable assembly instructions](cable-assemblies.md) for wire stock, contact
assignments, preparation, stripping and termination. Preserve the schedule's
run IDs and loom labels. Use the specified connector graph.

The PCB's native mounting-hole pattern follows the four posts integral to the
cold-core equipment lid.
Fit the short M3 screws directly through the board mounting pads into the regular
M3 inserts. Slide the complete rubber foot-and-leg assemblies off the
water pump's fixed rails. Lower the bare pump into the lid's fitted half pipe
and close its continuous 54.5 mm upper clip before installing the PCB, per the
[pump installation](../reference/g-ganen-pump/installation/README.md).
Each relay fastens through its PCB corner holes with the acquired Sutemribor
M2 × 6 screws. Press ruthex RX-M2x4 inserts flush in the matching west-wall
bearing faces before placing the board. The [received-board record](../reference/teyleten-relay/mounting-fit.json)
identifies the screw family.
The PSU ceiling and relay wall-host stacks are defined by
[`rear.rs`](/hardware/printed-parts/enclosure/enclosure/back-top/rear.rs)
and allocated in the [BOM](/hardware/ledger/bom.md); use the stack assigned to
each device.

Tools: ESD mat, suitable wire and contact crimpers, soldering tools for the
specified soldered joints, helping hands, insulated driver and multimeter.
Keep the appliance unplugged throughout this assembly.

Follow the carrying parts and closing order in
[enclosure-mechanical.md](enclosure-mechanical.md); [wiring.md](wiring.md)
tables the stage at which each end lands. The
[carried-group review](../mechanical-qualification/enclosure-above-core/approved-carried-group-review.json)
records the current rigid-slide and final-connection limits.

## Assembly

1. Prepare the cold-core internal wiring and the lid-mounted equipment while
   their entries and screws are exposed. Each reservoir reed column has one
   five-conductor loom. A rises through the equipment lid's aligned bore
   before turning toward J6. Feed B's five free wire ends through its
   nominal 8 × 6 mm cable opening at world Z227.4–233.4 in the fore side
   window. Its peaked roof reaches Z241.65, below the raised Z245.85 rim.
   Dress them outside the shell to J7 and the existing common
   WAGO; fit their lid-side terminations after threading. The shared
   `sensor-cable` loom rises at world X−48/Y347 and follows an R5.5 transition
   to its Ø7.5 mm lid opening at X−78/Y320. It carries seven cores: temperature
   V/DATA/GND, carbonator CLO/CHI/common, and the solid green PE lead. Feed the temperature bus at
   the coil probe first; its free leads turn aft below the PRV vent at Z184
   and rise toward the shared riser at Y347. Keep the east reeds fixed and lay
   their transfer across the open head at Z225/Y352 before the body pour.
   Foam locates the sensor/earth loom below the lid. Thread the lid over all
   seven free ends. Dress the signals along the west PCB approach and
   leave PE free for the west-wall PE WAGO above the relays. Complete the
   cold-core assembly in
   [cold-core.md](cold-core.md).
2. On open back-top, seat V-A/V-K with their fitted plumbing. Land their legs
   on the downward blades: J1 `OUT1` and positive-A at V-A, J2 `OUT3` and
   positive-K at V-K, each XH contact crimped but left out of its housing.
   Female-housing fit and connection force remain unqualified.
   Seat the mains junctions in the west-wall wells above the relays, with their
   wire entries facing inward, and label their electrical purpose.
   Check that each seated body's levers can open and close before populating
   it. Fasten the ceiling PSU on open back-top before dressing the west-wall WAGOs. Mount the relays and
   meter, and prepare the meter’s inlet and concealed outlet plumbing. Solder
   J4's flow pair and the sensor-GND branch to the meter's three factory leads,
   heat-shrink each joint, and dress them below V-K's coil, east ahead of the
   foam and forward to the funnel opening. Keep the funnel frame removed.
3. Still on open back-top, land the fixed AC runs by the schedule: C14 to
   H/N/G, H/N to the PSU primary, and H to relay 1 COM. Then land the back-top
   ends of the runs that finish under the funnel opening: the PSU secondary
   (DC-1), relay 2 COM (DC-2), the relay 1 NO and N-junction pigtails (AC-4,
   AC-5), the relay 2 NO pigtail (DC-3), and J5 at the two
   relay modules: IO19 to relay 1 IN, IO2 to relay 2 IN, V5 and GND to both
   modules. Fasten each relay through all its mounting holes before these
   wires; keep the terminal entries and screwdriver wells clear. Punch J3 down on the rear
   keystone. Dress every free end forward so it lies within the funnel
   opening's footprint once the box is closed, clear of the seams and every
   sliding surface, and flag it with its run ID. Seat the solid wire
   directly in the screw cages, including the AC-4 and DC-3 pigtails. Fit
   the J5 relay-control leads with their specified ferrules.
4. Fasten the equipment lid with its mounts clear and feed B-fill from
   the front through the seated lid and holder. Carry this out before
   the PCB covers the closure-driver approaches. [Cold-core closure](cold-core.md#7-close-and-populate-the-top-lid)
   Land the two prepared J10 power
   leads on the loose PCB, `V12` and `GND` each in the clamp beside its silk
   label. Mount the PCB, pump and V-B on their core features. Land the J10 leads' free ends in the V12 and GND
   junctions, and the pump negative in GND. Land the pump positive on the
   pump's lead and dress it forward to the funnel opening. Land V-B's leg on
   its blades: J1 `OUT2` and positive-B, `OUT2`'s contact crimped but out of
   its housing. Seat J6, J7 and J4 at the PCB, J4 with cavities 4, 5, 6 and 7 empty.
   Populate the sensor and reservoir-B common junctions without adding
   junctions to the continuous reservoir-A reed common.
   On open back-top, land the carbonator's stripped solid bond lead in G's
   port 2 and the compressor's ferruled PE core in port 3. The carbonator lead
   drops straight into its port. The compressor core rises over the keystone
   and drops into its port. Connect the carbonator's bond before the rear
   assembly closes over the core.
5. Close the box per [enclosure-mechanical.md](enclosure-mechanical.md); the
   front-bottom and front-top looms have landed at their devices by then
   ([wiring.md](wiring.md)). Through the funnel opening, with the frame out:
   - Land the free ends of DC-1 and DC-2 in the V12 and GND junctions.
   - Make the three joins: the compressor's switched-H core with the relay 1
     NO pigtail, its neutral core with the N-junction pigtail, and the pump
     positive with the relay 2 NO pigtail, each in a 221-413.
   - Seat the loose contacts: J1 cavities 2 and 3 (`OUT1`, `OUT2`), J2
     cavities 2 and 4 (`FAN`, `OUT3`), J4 cavities 5 and 4 (`V5`, `IO25`)
     and cavities 6 and 7 (`IO27`, `IO23` from the front-bottom `SIG-13`
     leak-stick ribbon). Seat the `SIG-13` `J8` `XHP-4` (`GND`/`3V3` in
     cavities 1–2, cavities 3–4 `SDA`/`SCL` empty). Then seat J1 and J2 on
     their wafers. Land the V-A, V-B, V-K and fan positives in the manifold
     commons and the meter's GND in the sensor common.
   - Seat J3 and J5. Seat J11 before pressing the V-B return tube into its lid clip.
     The return lies over J11 and the J10 clamps. See [internal plumbing](internal-plumbing.md).
   - Feed the J9 display end from inside through the shared pump/display passage,
     whose rear diamond mouth is centred at X0/Z280, and out the open facet. Land it on the display's terminals,
     seat the display ([enclosure-mechanical.md](enclosure-mechanical.md) §8),
     then seat J9.
   - Seat the J13 pump ribbon's XHP-4. Its Fastons are already landed and the pumps
     retained from the loose front-top bench assembly
     ([internal plumbing §3](internal-plumbing.md#3-flavor-manifold-v-a-through-v-j--y-a-y-b-y-c-y-d-y-f-y-g--pumps)).
   Keep both shared-passage looms clear of the funnel-frame seats. Keep the leads with their mounting parents and dress each crossing below
   the closing surfaces. Dress the leads around the V-B return clip and keep its mouth clear. Keep the coil leads clear of the
   continuous soda inlet's rigid holder; V-K's two downward leads leave through
   the locally compressed side of its foam sleeve.
   Route lengths describe centerlines; allow the
   specified termination reserve and assembly slack when fabricating looms.
6. Inspect the wiring and plumbing in the central four-quadrant connection
   region while the roof opening is clear. Leave the rigid frame out for
   [firmware-and-commissioning.md](firmware-and-commissioning.md): its USB
   console at J14 and its rail test points lie beneath the frame. The frame
   carries no electrical connection.

## Unpowered completion checks

Confirm continuity from C14 L/N/PE to each scheduled destination, with H, N
and PE isolated from one another, per [wiring.md](wiring.md) step 3. Check
the DC polarity at J10 (`V12` west, `GND` east) and at both pump supply
leads. Confirm protective-earth continuity through each completed metal bond
back to C14 PE. Confirm each populated terminal and join retains its wire and
each plug is squarely seated and labeled. Inspect the funnel opening's edge
and the seams for trapped conductors.

The compressor, fan, display and carbonator bond interfaces retain the
installed model's nominal or unlocated status. A plastic mounting screw does
not provide a carbonator metal bond. These limits prevent claiming a completed
bond or exact donor termination from CAD alone.

Leave the assembly unpowered. Firmware and first power-up belong to
[firmware-and-commissioning.md](firmware-and-commissioning.md).
