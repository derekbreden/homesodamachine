# Cable assemblies

The bench-fabrication procedure for the appliance's internal low-voltage harnesses. Every cable assembly is **built complete and tested off the chassis**, then landed during [`wiring.md`](/hardware/assembly/wiring.md). This doc is the *fabrication* view (cut, terminate, sleeve, test); `wiring.md` is the *install* view (route, land, strain-relieve).

## Why pre-built, tested assemblies

The appliance ships sealed and is **not field-serviced** — a fault returns the whole unit, and the repair is to swap the affected cable assembly for a freshly-built, tested one, never to trace and re-crimp a single conductor (if one termination failed, the assembly is suspect end-to-end). Two consequences drive every choice below:

- **A loom is ribbon, cut to its longest leg.** The [AC wiring schedule](/hardware/wiring/ac-wiring-schedule.md) supplies conservative preparation lengths with termination and dressing reserve; trim each conductor at its landing. The [installed wiring model](/hardware/wiring/README.md) records the nominal paths separately. A loom's conductors leave the board together and part only where the branch is: one ribbon cut keeps the shared cruise together. The stock is sold in 3P, 4P and 5P, and one or two of them make every count the board's wafers ask for — see § Ribbon pairs. Bulk wire supplies the branches downstream of the lever nuts.
- **All-black wire.** Per-conductor color is a field-tech's fault-tracing aid, which this model never uses: the build is jig-and-test, the repair is replace-the-assembly, and the conductors are splayed during crimping where color does nothing. All-black also matches the appliance's monochrome language (PET-GF, PCB, John Guest fittings, LLDPE). **Exception — AC mains:** black hot / white neutral / green ground, a safety/code convention (not a service aid) for the line-voltage runs, and hidden inside the black sleeve anyway.

## Scope

In: the cut list (lengths + terminations) from [`/hardware/wiring/ac-wiring-schedule.md`](/hardware/wiring/ac-wiring-schedule.md) "Run table"; the assembly endpoints (board connectors J1–J11 + J13) from [`/hardware/pcb/pcba/pcba.tsx`](/hardware/pcb/pcba/pcba.tsx); bulk wire, sleeve, ferrules, terminals, and Wago lever nuts from [`/hardware/ledger/bom.md`](/hardware/ledger/bom.md) §11.

Out: a set of labelled, continuity-tested cable assemblies, ready to land per [`wiring.md`](/hardware/assembly/wiring.md).

Not in scope: routing, strain-relief, and landing into the chassis ([`wiring.md`](/hardware/assembly/wiring.md)); the AC mains in-place runs; firmware.

## Stock & tooling

Every loom is **BNTECHGO 22 AWG black silicone ribbon** — 3P, 4P and 5P, one or two ribbons per loom (§ Ribbon pairs). Its conductors are hand-crimped into **SXH-001T-P0.6** contacts and seated in the XH housing its wafer takes; [`/hardware/ledger/bom.md`](/hardware/ledger/bom.md) §11 carries housings and loose terminals in 4, 5, 6, 7 and 9-way kits. Bulk silicone, 600 V, cut-to-length covers what a loom is not: **22 AWG black** for the fan-out branches downstream of the lever nuts — a valve's COM leg, a reed's GND leg, XH at neither end — **28 AWG 4P black ribbon** for the umbilical, and **16 AWG stranded silicone** for the pump leads, plus **16 AWG solid black/white/green** for the fixed power runs, join pigtails and vessel bond in the [wiring schedule](/hardware/wiring/ac-wiring-schedule.md#conductor-construction). The other bought multiconductor run is the GEARit 18 AWG SJOOW 3-conductor compressor lead.

Terminations: stripped solid copper directly into screw cages and WAGO clamps on the fixed power runs, all three join pigtails and the carbonator bond’s WAGO end; insulated bootlace ferrules (Preciva kit) for the stranded screw-cage landings and the compressor earth core at the rear PE WAGO; female Faston disconnects (6.3 mm / 4.8 mm) at valves, motors, and fan; the Antarctic Star donor's factory-external electrical interface is Open item 1 in [`wiring.md`](/hardware/assembly/wiring.md); a solid-wire-rated closed M3 ring at the carbonator rim and an insulated ring at the compressor's terminal-box earth screw; JST-XH housings at the main board's labeled wafers — every loom XH, J7 (REEDS B) included. J7 and J4 (SENSORS) share the same 7P housing, so **label both looms at the housing** and dress them to their own edges: a swapped pair would put J4's 3V3/5V on J7's MCP reed inputs. Distribution / fan-out: **221-413** for the rear mains H/N/G blocks and the core-lid sensor, reed and DC commons; **221-415** for MANIFOLD B COM; **221-420** for MANIFOLD A COM.

Dress: **black PET braided sleeve** on the two multi-ribbon front-going manifold trunks only — 1/2" for J1 (`manifold-a-trunk`, 7 front-going leads) and 1/4" for J2 (`manifold-b-trunk`, 3 front-top leads); every cut sleeve end finished with heat-shrink so it can't fray; black UV-nylon zip ties, **flush-cut** (no proud tail). Single-ribbon looms (`J3`, `J5`, `J6`, `J9`, `J11`, `J13`) and the immediately branching sensor harnesses (`J4/J8`, `J7`) stay bare flat black silicone ribbon end to end; `J2-FAN` rides bare alongside the sleeved `J2` trunk through the lid cradle's east cusp. Tools: ferrule crimper (Preciva 28–5), Faston/insulated-terminal crimper (Haisstronica 22–10), JST-XH crimper (iCrimp SN-2549), impact punchdown tool (Klein VDV427-300) and modular-plug crimper (VCE) for the SIG-6 rear keystone and separate umbilical plug, wire stripper (Klein 11063W), flush cutters, heat gun, multimeter — see [`/hardware/ledger/tools.md`](/hardware/ledger/tools.md).

### Ribbon pairs

The stock is 3P, 4P and 5P. One or two of them make every count from three to ten — 6 = 3+3,
7 = 3+4, 8 = 4+4, 9 = 4+5, 10 = 5+5 — and the board's wafers ask for {4, 5, 6, 7, 9}, so every
loom in the box is one ribbon or two side by side. A 6P is made in this gauge and is not bought:
two 3P cover the one six-way wafer and reach four counts besides.

| Loom | Conductors | Ribbon | Preparation cut per ribbon | Carries |
|---|---:|---|---|---|
| J1 MANIFOLD A | | 5P + 4P | | `OUT1`–`OUT8` to the eight coils, `COM` to the 221-420; `OUT1` and `OUT2` seat after the box closes |
| J2 MANIFOLD B | | 3P + 3P | | five populated; the conductor that would land in contact 3 is trimmed at the housing, not crimped; FAN sets the blank length; `FAN` and `OUT3` seat after the box closes |
| J3 FAUCET | | 4P | | the inboard half only, board to the keystone on the +Y wall |
| J4 SENSORS | | 4P + 3P | | the 1-wire and flow pairs (`3V3`/`IO26`, `V5`/`IO25`) on the 4P; the shared `GND` on the 3P; the flow pair (`IO25`, `V5`) and the sump leak-stick pair (`IO27`, `IO23` off `SIG-13`) seat after the box closes |
| J8 / SIG-13 LEAK STICK | | 4P | | `GND`, `3V3`, `SEL`, `FREQ` on one 600 mm 4P ribbon (`XHP-4` at `leak-stick J1`; `GND`/`3V3` in `J8` `XHP-4` pins 1–2 with cavities 3–4 `SDA`/`SCL` empty; `SEL`/`FREQ` crimped loose for `J4` cavities 7 `IO23` and 6 `IO27`) |
| J5 RELAYS | | 4P | | both Teyleten modules |
| J6 REEDS A | | 5P | | reservoir A's column entire — four reeds and the common |
| J7 REEDS B | | 5P + 3P | | reservoir B's column on the 5P; `CLO`/`CHI` and their common on the 3P; peel commons to the lid WAGO before the housing |
| J9 DISPLAY | | 4P | | the 4.3B's RS485 pair and its 12 V |
| J11 GAS | | 4P | | the MQ-6 |
| J13 PUMPS | | 4P | | both pumps' motor tabs, the pump end split into one pair per pump |

A pair is two ribbons, not a spliced one: they are cut to the same length, laid edge to edge and
dressed as one until the branch point. **Which ribbon carries which conductor is set by where the
conductors part, not by the wafer's pin order** — J7's 5P is the five that climb reservoir B's reservoir wall together; J4 cavities 6 (`IO27`) and 7 (`IO23`) take the two crimped signal contacts from the front-bottom `SIG-13` sump leak-stick ribbon after closure, while `SIG-13`'s `GND` and `3V3` pair lands in `J8` cavities 1 and 2 (`SDA`/`SCL` cavities 3 and 4 remain empty). Where a pair overfills its wafer by one — J2 and J7 — the
spare conductor is trimmed back at the housing and never crimped.

A loom is cut to its longest leg and the shorter legs are peeled off the web early and trimmed.
Both J2 blanks retain the FAN allowance; its shorter valve and common legs are trimmed at fitting.
The 50 ft spool supplies 15.24 m, so these looms require no length splice. Final connections
between the quadrants are made through the open funnel aperture before its frame and silicone
drop in.

### Legs that land on another piece

A loom's housing seats on the main board, on the cold core, once the box is closed. A leg whose
device stands on another piece lands on that piece's open bench first, so its XH contact is
crimped, ring-tested and left out of the housing until the box closes
([`wiring.md`](/hardware/assembly/wiring.md) "Where each end lands"):

| Loom | Leg | Device and bench | Cavity |
|---|---|---|---|
| J1 | `OUT1` | V-A, open back-top | 2 |
| J1 | `OUT2` | V-B, open core | 3 |
| J2 | `FAN` | condenser fan, open front-bottom | 2 |
| J2 | `OUT3` | V-K, open back-top | 4 |
| J4 | `IO25`, `V5` | DIGITEN flow meter, open back-top | 4, 5 |
| J4 | `IO27`, `IO23` | `HSM-0589` sump leak stick (`SIG-13`), open front-bottom | 6, 7 |

The same holds for the fan-out branches: positive-A and positive-B land at V-A and V-B and take
their 221-420 ports, and the fan and V-K positives take their 221-415 ports, once the box
closes. J4's flow pair and the sensor-GND branch are soldered to the meter's three factory
leads and heat-shrunk on the open back-top.

The [installed wiring model](../wiring/README.md) gives each conductor a stable
ID in the populated enclosure, including its attachment direction, proposed
route and modeled length. Its worksheet, `hardware/wiring/enclosure-wiring.csv`, is a
routing record, not a finished cut list; it is written when the wiring is materialized
([`hsm-wiring`](/tools/hsm/wiring/README.md)). Each reservoir column uses one continuous
common with four insulated reed taps; the carbonator pair shares a separate
common. Their Wagos join the column/pair commons to the board return.
The carbonator's CLO, CHI and continuous common join the temperature-bus
leads and solid green earth lead in the shared seven-core west-side loom
at world X−48/Y347. Lay the loom's R5.5 transition before the body pour;
foam locates it below the Ø7.5 mm lid opening at X−78/Y320/Z253.4. Thread
its free wire ends through the lid before fitting the outside terminations.
Dress the three reed ends on the west PCB approach to J7 and the existing
reed-common WAGO. Trim only the unused ribbon end above its branch. The 500 mm preparation
blank covers the modeled carbonator paths; final dressing and service reserve
are set on the assembled core.

### XH contacts

Every board-end termination inside the enclosure is hand-crimped: a ribbon conductor cannot arrive
pre-crimped, since the crimp is what joins it to the housing it shares with its neighbours. The
contact is **SXH-001T-P0.6** — conductor #28 to #22, insulation OD 0.9 to 1.9 mm, tin — and the
ribbon's 1.7 mm conductor sits mid-range in it. Housings and loose terminals come in the CQRobot
XH kits, 4, 5, 6, 7 and 9-way ([`/hardware/ledger/bom.md`](/hardware/ledger/bom.md) §11).

What holds a contact square in the die is a **locator**, and no low-cost tool has one: the contact
is placed by hand and held there. JST's own hand tools do — **WC-110** (#22–#28, side entry) covers
both gauges in this build. With a ratcheting tool and no locator, close the ratchet one click onto
the contact so it is captive, then feed the wire. Splay the ribbon's conductors at the housing end
before crimping so each one enters its die straight; a conductor still webbed to its neighbour
enters at an angle. Rework on a 28 AWG XH termination has a second contact option:
**SXH-002T-P0.6** is the #30 to #26 part, insulation OD 0.9 to 1.3 mm, and its barrel closes on
0.08 mm² near the middle of its range rather than at the floor of the -001T's.

## Procedure (per assembly)

The [J2 bench map](harnesses/j2.md) and [interactive J2 guide](https://homesodamachine.com/cost#j2-harness)
put one complete harness, its ribbon-edge assignment, dressing order, far-end
terminations and provisional attended-time estimate together. Its ribbon and
stripe assignment is a proposed build convention, not an observation of the
completed reference sample.

The reservoir reed-stick handoffs are **HSM-0348 J6** and **HSM-0349 J7**.
Crimp a 5-pin JST-XH plug (`XHP-5`) onto the reservoir end of each 5P silicone ribbon (pin 1 `GND`, pin 2 `R4`, pin 3 `R3`, pin 4 `R2`, pin 5 `R1` — identical uncrossed pinout on both sticks), seat each `HSM-0588` reed-stick PCBA in its reservoir's integral C-rails, plug into `J1`, and prove all four switching stations (`S1`–`S4`) with the float before loading the reservoirs into the shell. Leave the board ends free. Take A's through the lid bore and feed B's through the flush-front dovetailed potting boss in the shell wall, sealing around all five leads with GE Advanced Silicone 2 before the pour. Complete the board-end housings and J7 common junction after threading. The carbonator reed pair travels with **HSM-0554 instrumented carbonator**, with its three leads potted in the bridge's top dovetailed well and exiting radially between evaporator wraps 6 and 7.

For each cable assembly in the schedule below:

1. **Cut to length.** For a loom, take the pair and preparation length in § Ribbon pairs; those blanks include termination and dressing reserve. Trim the shorter conductors at their landings. For a fan-out branch or an AC run, use its preparation length from the AC wiring schedule. All-black except the AC mains trio.
2. **Strip & terminate.** Strip to the termination's barrel length and land each end: bare stripped solid for the fixed power runs and join pigtails, or an insulated ferrule for a stranded screw landing (correct barrel length, one conductor per ferrule unless a specified twin ferrule joins two stranded leads); a female Faston at a valve/motor tab; a ring at a metalwork earth screw; an XH pin into its housing. No solder splices on any field-serviceable branch.
3. **Fan-out / distribution.** Where a shared rail feeds many devices, land the feed and all branches in the assembly's Wago lever nut. The manifold COM blocks sit in front-top's east-wall holders. The sensor, reed and DC common blocks sit on the core lid; the three mains blocks sit on the rear wall. Seat each block in its holder with its ports and levers accessible. Reservoir A's continuous common returns directly to J6. The stations are tabled in [`ac-wiring-schedule.md`](/hardware/wiring/ac-wiring-schedule.md) "Loom terminations".
4. **Sleeve & dress.** On `J1` (the 7 front-going leads `COM` and `OUT3`–`OUT8`, after `OUT1` and `OUT2` peel off at the board) and `J2` (the 3 front-top leads `COM`, `OUT1` and `OUT2`, after `OUT4` is discarded and `OUT3`/`FAN` peel off), gather the trunk leads and slip them into black PET braided sleeve (`1/2"` on `J1`, `1/4"` on `J2`); heat-shrink each cut end; flush-cut every zip tie. Keep single-ribbon looms (`J3`, `J5`, `J6`, `J9`, `J11`, `J13`) and the immediately branching sensor harnesses (`J4/J8`, `J7`) bare flat silicone ribbon end to end.
5. **Test.** Continuity end-to-end, pin-to-pin against the schedule; confirm no short between adjacent conductors; on the manifold and reed assemblies verify the Wago commons exactly the intended pins. **Label the assembly by name, not per-conductor.**
6. **Bag & stage** for [`wiring.md`](/hardware/assembly/wiring.md).

## Back-top clip preparation and service

Back-top's [integral routing clips](../printed-parts/enclosure/enclosure/route-snap-review/README.md)
hold the DC-1 insulated 16 AWG pair, J5's insulated 22 AWG 4P ribbon and one
V-K positive lead (`J2-positive-K`). Their [site datums](/tools/hsm/assembly-docs/src/wiring/cable-sites.json) and
[route dressing](/tools/hsm/assembly-docs/src/wiring/routes.rs) define the
retained conductors, local straight spans and dressing positions.
The existing connector, relay and WAGO junctions retain their electrical
assignments; clip placement does not change the termination schedule.

Seat the bare insulated conductors straight across each clip span: 16 mm for DC-1
and J5, and 8 mm for the single V-K lead. Keep J5's bare 4P ribbon web flat against the wall, with the
four insulated conductors stacked across the seat height, and begin its
fan-out beyond the clip. Keep their connector order through the web: GND, V5,
IO2, IO19 from installed +Z to −Z. Insulation remains intact throughout each seat.

With back-top open, dress and seat the prepared runs through the accessible
mouths. All three cable mouths face down in installed machine coordinates;
back-top's ceiling-down print pose reverses that direction on the printer.
Angle and pull the J5 ribbon into its mouth; straight sliding entry can be tight.
The [physical result](https://github.com/derekbreden/homesodamachine/blob/3ab1ec6115ec6c853b0ac3bf33d2a4caf3e08c4e/future/snap-fit-tests/2026-10-26-mark2-combined/physical-result.json)
accepts the 16 mm-span clip's 4P fit and qualitative retention. The DC-1 pair and
V-K single-wire seats remain provisional. The
[review](../printed-parts/enclosure/enclosure/route-snap-review/README.md#cable-hooks)
retains the coupon scope and the complete production print's separate status.

Before sliding back-top for opening, release its clipped cables and tubes so
the shell cannot pull their terminals or junctions. Support the freed runs and
follow [`wiring.md`](wiring.md) for the existing inter-quadrant connections.
Body ties and the ledger's tie quantities retain their assigned scope; these
routing clips carry no counted tie-removal credit.

## Assembly schedule

Conductor counts are the main board's connector pin counts (`pcba.tsx` J1–J11 = {,,,,,,,,,, }, J13 =; there is no J12, and J14 is the USB programming port — no loom). The fan-out to the 11 valves (10 manifold + V-K) / many reeds happens **at the device end**, downstream of the connector — so each trunk carries its connector's count, never the fanned-out total.

| Assembly | Board conn. | Conductors | Wire | Terminations | Sleeve |
|---|---|---|---|---|---|
| Manifold A | J1 | (8 OUT + COM) | 22 AWG black 5P + 4P ribbon | Fastons at 8 valves; COM → **221-420** fan-out at the manifold; V-A's and V-B's legs land on back-top and the core, their contacts loose until the box closes | 1/2" (`COM`, `OUT3`–`OUT8` trunk) |
| Manifold B | J2 | 5 of (2 OUT + FAN + COM + OUT3) | 22 AWG black 3P + 3P ribbon | **XHP-6 housing, contact 3 (`OUT4`) left empty** — see below; Fastons at 2 valves + fan; `OUT3` + a `COM` tap to V-K on back-top’s east sidewall mount (DC-9); COM → **221-415**; the `FAN` and `OUT3` contacts loose until the box closes | 1/4" (`COM`, `OUT1`, `OUT2` trunk; `FAN` rides bare beside it) |
| Reservoir A reeds | J6 | (4 reed + GND) | 22 AWG black 5P ribbon | one ribbon board to column, a conductor given up at each reed height; continuous GND returns directly to J6 | — |
| Reservoir B + carb reeds | J7 | (6 reed + GND) | 22 AWG black 5P + 3P ribbon | reservoir B's column on the 5P, the two carbonator reeds on the 3P; female JST-XH housing (XHP-7) + XH contacts — the same 7P housing as SENSORS (J4), so **label both looms at the housing** (a swap would put J4's 3V3/5V on the MCP reed inputs); GND → **221-413** on the core lid aft of the PCB | — |
| Sensors | J4 / J8 | | 22 AWG black 4P + 3P ribbon + 4P (`SIG-13`) | the DS18B20 and flow pairs on the 4P; shared GND on the 3P (`GND` → **221-413** on the core lid forward of the PCB); `SIG-13` 600 mm 4P ribbon (`XHP-4` at `leak-stick J1`, `GND`/`3V3` in `J8` `XHP-4` cavities 1–2 with `SDA`/`SCL` empty, `IO27`/`IO23` loose contacts seating in `J4` cavities 6–7 after closure) | — |
| Relays | J5 | (`IO19` / `IO2` / `V5` / GND) | 22 AWG black 4P ribbon | XH at J5; screw terminals at both relay modules, `V5`/GND teed to both at the relay end (LV-1/2/3 — lands at the two west-wall relays on the open back-top, [`electronics-bay.md`](/hardware/assembly/electronics-bay.md)) | — |
| Faucet display | J3 / SIG-6 | (TX / RX / 5 V / GND) | 22 AWG black 4P ribbon | **Ends at the wall, not at the faucet** — XH on J3, 110 IDC on the back of the keystone jack the umbilical plugs into. The ribbon outboard of that jack is the umbilical's, built at [`faucet-and-umbilical.md`](/hardware/assembly/faucet-and-umbilical.md). **The TTL lines are ESD-clamped on the main board at U1** (D10/D11, 2× low-cap TVS — see the ESD note below); a faucet-end TVS is now optional | — |
| Enclosure display | J9 / SIG-7 | (`B` / `A` / GND / `V12`) | 22 AWG black 4P ribbon | A/B pair to the 4.3B's RS485 terminals; `V12` + GND to its 7–36 V screw input on the same loom | — |
| Gas sensor | J11 | (GND / `V5` / `DOUT` / `AOUT`) | 22 AWG black 4P ribbon | MQ-6 leads | — |
| Pumps | J13 / DC-5 | (`AM2` / `AM1` / `BM2` / `BM1`) | 22 AWG black 4P ribbon, | XH contacts at J13; four insulated female Fastons on the pump-motor tabs, crimped after the free end passes front-top's shared electrical passage | — |
| 12 V input | J10 / DC-4 | (`V12` / GND) | 16 AWG solid | bare solid copper in the J10 screw cages, each beside its silk label; from the core-lid V12 and GND junctions ([`electronics-bay.md`](/hardware/assembly/electronics-bay.md)) | — |
| AC mains | AC-1…6 | per run | 16 AWG solid on AC-1/2/3 and the AC-4/5 pigtails and the carbonator bond; 18 AWG stranded SJOOW for AC-4/5/6 | bare solid or the specified stranded termination → **221-413**; current-donor external-interface connector TBD at compressor; rings to ground | SJOOW jacket on the compressor lead |

### Faucet display (SIG-6)

Build the inboard loom from **black 22 AWG 4P ribbon**. Its XH housing plugs
into J3; its other end punches down onto the **RiteAV CAT3 USOC jack**.
The separate outboard ribbon is black 28 AWG: mark one edge white at both free ends,
call that edge **C1**, and count C1-C4 across from it before separating wires.

| Inboard J3 lead | Jack IDC pin and printed label | Outboard plug pin | Outboard ribbon wire | Display pad |
| --- | --- | ---: | --- | --- |
| Pin 3 / V5 | 2 / white-orange | 2 | C1, white index mark | VBUS / P1-1 |
| Pin 4 / GND | 3 / blue | 3 | C2 | GND / P1-3 |
| Pin 2 / IO35, main RX | 4 / white-blue | 4 | C3 | TXD / P1-5, GPIO43 |
| Pin 1 / IO33, main TX | 5 / orange | 5 | C4 | RXD / P1-7, GPIO44 |

![SIG-6 plug orientation and exact jack punchdown destinations](../faucet-assembly-guide/sig6-connector-wiring.svg)

All four inboard leads are black; the colors in this table identify **labels
printed on the jack**. Punch the insulated lead from **J3 3/V5 into jack 2,
J3 4/GND into jack 3, J3 2/IO35 into jack 4 and J3 1/IO33 into jack 5**.
Leave jack terminals 1 and 6 open. Use the 110 tool with its cutting edge
outward and refit the dust cover after trimming. At the outboard plug, gold
contacts face you, nose up, cable down and latch behind: **C1-C4 occupy
positions 2-5 left to right**, with positions 1 and 6 empty.

With the PCB component side up and J3 on the lower edge, its silk reads
**GND, V5, IO35, IO33 left to right**, corresponding to physical pins
**4, 3, 2, 1**. The wafer's 180-degree rotation is included in those numbers
([`pcba.tsx`](../pcb/pcba/pcba.tsx), [`parts.tsx`](../pcb/pcba/parts.tsx)).
Pages [2](https://homesodamachine.com/read/faucet-assembly-guide/faucet-assembly-guide.pdf#page=2)
and [15](https://homesodamachine.com/read/faucet-assembly-guide/faucet-assembly-guide.pdf#page=15)
show the same assignment at the display and wall connector.

### Pump leads — DC-5

One piece of the BNTECHGO 22 AWG 4P ribbon runs from J13 to both pumps'
motor tabs: J13's XH contacts at one end, and at the other the ribbon peeled into its two pairs
back 70 mm, each conductor ending in an insulated female Faston receptacle. The ribbon runs
below the funnel frame and passes front-top's
[shared rear electrical mouth](/hardware/printed-parts/enclosure/enclosure/README.md#the-pump-lead),
below the display ribbon. Inside the integral upper pump mount, its two pairs follow the
transverse channel to their motor terminal rooms. Both ribbons stay bare end to end.

With front-top loose, feed the free pump end through the common mouth and out underneath
before crimping the Fastons. Ring out the completed harness, land the Fastons on the loose
pumps, then raise each prepared pump motor-first into front-top while
drawing slack aft. The [J13 bench guide](harnesses/j13.md) gives the complete piece.

The pump ribbon passes the common mouth in J13 order, read in machine X with its striped
edge at +X:

| conductor, +X to −X | J13 net | Device |
|---:|---|---|
| A1, striped | `AM2` | pump A, +X |
| A2 | `AM1` | pump A, +X |
| A3 | `BM2` | pump B, −X |
| A4 | `BM1` | pump B, −X |

Ring out each XH cavity to its Faston before the Fastons land, verify no adjacent short, and
verify J13 net-to-tab polarity. The pump's stated normal current is ~0.8 A. Each DRV8870's ISEN
returns through a 0.2 Ω sense resistor ([`pcba.tsx`](/hardware/pcb/pcba/pcba.tsx)), which holds
a starting or stalled pump at 1.65 A nominal, 1.54–1.81 A across tolerances; batch-1 and
batch-2 boards ground ISEN and are bounded only by the driver's 3.7–6.4 A overcurrent
protection.

### MANIFOLD B — the empty contact

J2 is the one loom whose housing is wider than its conductor count. The main board's wafer is -way, labelled from contact 1 `COM`, `FAN`, `OUT4`, `OUT3`, `OUT2`, `OUT1` ([`pcba.tsx`](/hardware/pcb/pcba/pcba.tsx)) — and `OUT4` drives no valve. It is a fully-routed spare channel, so the harness crimps **five contacts into an XHP-6 and leaves contact 3 empty**.

**Contact 3 is in the middle of the housing, not on an end.** Crimp the five in their labelled positions and skip the third; do not close the gap. A loom that fills contacts 1–5 consecutively lands every conductor one position off — `FAN` on `OUT4`, `COM` on `FAN` — which puts the shared 12 V rail on a driver output. The empty cavity is the guard, so leave it empty and verify it at the step-5 continuity test. On the bench the housing carries `COM`, `OUT2` and `OUT1` in contacts 1, 5 and 6; `FAN` and `OUT3` seat in 2 and 4 once the box is closed, and cavity 3 stays empty.

## Faucet-display ESD protection (SIG-6)

The faucet flavor LCD is the one user-touched surface at the far end of a ~2 m umbilical, so its
TTL UART pins are the main board's most exposed ESD path. The **primary** clamp is now **on the main board, at
the ESP32** — so no cable-assembly step is required for ESD; the faucet-end TVS drops to an optional
belt-and-braces extra. The protection is:

- **On the main board (primary — required, already placed):** each faucet TTL line is clamped at U1 by a
  low-capacitance TVS shunting the U1-side of its series resistor to the GND plane — **D10 on IO33
  (TX) and D11 on IO35 (RX)**, onsemi **ESD9B3.3ST5G** (SOD-923, 3.3 V working / bidirectional,
  ~15 pF, LCSC C96512). Each sits after its series resistor (topology: J3 → 220 Ω → clamp-at-the-IC →
  U1), with the shunt riding a **via-in-pad straight to the GND plane** — the shortest possible loop,
  which is what sets clamp effectiveness. A strike arriving up the ribbon is current-limited by the
  220 Ω and clamped to ~3.3 V at the ESP32 pin. See `pcb/pcba/jlcpcb-parts.md` (D10/D11) and
  `pcb/pcba/pcba.tsx` (FAUCET block). This mirrors the RS485 side, where D1 (SM712) clamps the A/B
  pair at J9.
- **At the driver end (series backstop — already on the main board):** R26 (IO33) and R27 (IO35), ~220 Ω
  0402 in series in each line, give series damping on the long-cable edges and set the current limit
  that lets the on-board clamp do its job. They are the series element of the clamp topology, not a
  standalone protection.
- **At the faucet-display end (optional — NOT required):** because the main board now clamps the ESP32
  pin, a cable-end TVS is no longer needed. If a builder wants defense-in-depth at the user-touch
  source, the same low-cap part class works: **2× ESD9B3.3-class / PESD3V3-class, ≤ 15 pF, SOD-923**
  (e.g. onsemi ESD9B3.3ST5G or Nexperia PESD3V3L1BA), one from each TTL line to the faucet-side GND on
  the last ~10 mm of ribbon, shortest loop. This is a build-time option, not a build requirement.

The 5 V and GND ribbon conductors need no clamp (5 V is a rail, GND is the return); only the two TTL
signals are protected.
