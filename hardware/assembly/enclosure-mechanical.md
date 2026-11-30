# Enclosure Mechanical Assembly

The mechanical build joins the refrigeration base, cold core, front valve manifold
and above-core equipment inside four printed quadrants. The funnel frame installs
after the accessible central plumbing and wiring connections. The electronics
ceiling is continuous; rear connections are prepared on the open back-top.
The [above-core arrangement](/hardware/manifold-layout/above-core.md) defines native
component poses and mechanical ownership. The procedures for the fluid paths and
conductors are [internal plumbing](internal-plumbing.md) and [wiring](wiring.md).

The current fit adjustment covers PET-GF mating with PET-GF in the enclosure. Rigid-part
fits elsewhere remain subject to the same printed-face allowances and are unresolved by
this pass. Compliant gaskets and seals use their specified installed squeeze in the compression
direction. The core's nominal crown remains Z253.4 and its hold-down foot is Z253.65.
The [native fit review](/hardware/printed-parts/enclosure/enclosure/y-seam-fit-review.json)
binds the measured enclosure interfaces and local stock to their production artifacts.
Its cradle finish and protected-joint comparison retain the named hook, web and
silicone-bearing measurements. It does not establish physical assembly force or lifetime.

## The box

Four printed PET-GF15 quadrants — `enclosure-front-bottom`, `enclosure-front-top`, `enclosure-back-bottom`, `enclosure-back-top` — measuring over the outside ([`enclosure.rs`](/hardware/printed-parts/enclosure/enclosure/enclosure.rs)), plus an identical screw-fastened flange retainer for each pump (`enclosure-pump-retainer`). Every standing face is a wall of a quadrant: the rear face is the back pieces' own +Y wall, and the complete front face, 30° display plane and tangent curves belong to `enclosure-front-top`. Its fitted motor guides and tapered pump-loading wells occupy continuous stock into the display housing and roof. The funnel opening is cut in the top wall, both top pieces taking their share of it.

- **The Y seam is stated at.** The front pieces' +Y walls telescope into the back pieces — a proud tongue on the side walls and ceiling, and a full-thickness, square-ended tongue inside the floor slab, so the floor stays flat where the cold core rides across it. Four identical fully threaded M5 × 100 screws hold the alternating corner knuckles. At each ±X corner, a enters upward through back-bottom, front-bottom and back-bottom into the insert under the Z seam. An enters downward through front-top's roof head block, back-top's middle block and front-top's lower insert block, ending in a blind pocket. Each end pair belongs to one piece and captures the other piece's middle knuckle on the screw.
- **The Z seam is one stated plane, both columns, at ** — the seam line runs level round the box and the four pieces meet at a four-way corner on each side wall. Both columns run solid there (the compressor bay and flavour deck forward, the cold core and service bay aft), so the seam runs through each on the lane its lip's ring keeps of the pack. The bottom pieces carry the lips and hooked rails; the top pieces carry the mating feet and channels. The Z seams take no screws; at the corners the seam's screws hold the tops down.
- **The wall is a fact about a face, not about the box.** is the section a piece starts from and every exterior wall carries at least, each grown INWARD — the stated silhouette and `interior_x` both stand still, and only the piece carrying a section knows about it. A bottom piece gets its for nothing down all three of its lipped sides, the lip's own skin carried to the slab. On the top pieces it is stated per face: on `enclosure-front-top`'s ±X flanks, on `enclosure-back-top`'s, 9 mm on its +Y wall and 9 mm on its ceiling, a slab the piece prints on, pocketed over every body that stands in it back to the unchanged z = pack lane. The front face is; the complete flavour pack stands behind front-top's continuous exterior face. **The floor is the one section that grows OUTWARD** — of slab under both bottom pieces, and the stated height is struck to its underside, so the slab stands in the silhouette rather than in the cavity and everything the pack sets on the floor stays where it was. What noses into a section is never moved for it: the wall gives that station back as a stated, 45°-chamfered relief — a Wago well, the PRV chase's rib, the CO2 nut's clamp stack — and `back_wall_t_at`, `box-front` and `back-top-flank-clear` are what read those back against the pack.
- Three quadrants bed on their Z− face — the bottoms on their floor slabs, front-top on its seam rim, mouth down — and back-top beds on its ceiling's outer face, its mouth up. The lower pump retainer takes its own print orientation; the bed-fit checks belong to each part's source.

**Width is a stated bound, not a consequence of what stands inside.**, struck symmetric about x = 0 — the axis the whole pack is centred on — exactly as the height and the rear plane are stated. No body sets it: a narrower body taking a wider one's place does not make the machine narrower, and a pack that outgrows it reads red on `box-width` rather than quietly resizing the appliance. What that check requires OF a body on the floor is one side band of clearance to the ±X walls **where the seam's corner stacks stand**. The lower knuckles reach 13.75 mm into that band, leaving 0.25 mm to the core. Their reach is in Y and in Z as much as in X: a stack runs from a front knuckle's root fore of the seam to the back pieces' thickened flank; the lower stands from the handhold ceiling to the Z seam, the upper from Z to the ceiling. Outside those footprints the band is open. The widest thing on the slab is the **cold core**: yawed a quarter turn so its short face crosses the machine, it still measures against the mated compressor and condenser's.

## Scope

Start with the charged refrigeration-loop assembly, the printed quadrants, the
pump retainer, the fixed front manifold, and the unpowered components in
[electronics-bay.md](electronics-bay.md). End with the shell joined around the core,
each pump captured by its cylindrical guide and screw-fastened flange retainer and the funnel opening clear for the final
connections and commissioning. The funnel frame drops in after commissioning. Native fit records describe nominal geometry;
physical assembly force and durability retain the qualification limits below.

## Inputs per appliance

Per-unit BOM lives in [`/hardware/ledger/bom.md`](/hardware/ledger/bom.md) §7 (printed enclosure parts), §8 (the rear SODA, DRAIN and FLAVOR bulkheads), §3 (the PP010822E TAP inlet), §4 (the PISCO secondary), §5 (the C14 inlet), and §13 (mechanical attach hardware). The compressor's four floor screws, their M5 inserts and their fender washers are §13 rows of their own, and so are the condenser's screws and inserts; **the cold core's grips bill nothing** — they are printed features of the pieces themselves, closed by the seam's corner screws already in §13. Status (ACQUIRED / ON-ORDER) lives in [`/hardware/ledger/purchases.md`](/hardware/ledger/purchases.md) §6 + §11. The table below is the procedure-level summary.

| Item | Source / spec | Notes |
|---|---|---|
| Integrated refrigerant-loop assembly | Output of [`refrigerant-loop.md`](/hardware/assembly/refrigerant-loop.md) | Cold core + plumbed compressor + condenser/fan, charged, run-up-verified, leak-checked |
| Printed enclosure pieces | [`/hardware/printed-parts/enclosure/`](/hardware/printed-parts/enclosure/) | PET-GF15 enclosure quadrants and independent pump flange retainers |
| Nameplate | [`/hardware/printed-parts/enclosure/nameplate/`](/hardware/printed-parts/enclosure/nameplate/) | Printed per unit with its identity encoded in the QR; scanned and screwed in at [`finish-pack-ship.md`](/hardware/assembly/finish-pack-ship.md), not here |
| Rear fluid fittings, C14 and RJ11 | [Production arrangement](/hardware/manifold-layout/above-core.md) | Six fluid fittings in a 2 × 3 grid; C14 west/upper, RJ11 west/lower |
| Drop-in funnel frame and snap-in drain joint | [Funnel](/hardware/printed-parts/zone-c/funnel/README.md) | Cradle snaps into the frame’s 3 mm web; frame fastens from above |

Tooling: standard hand tools — Phillips + hex (2.5 mm for M3 socket caps, 4 mm for M5), soldering iron + ruthex insert tips for any inserts not pre-installed at the printed-part stage, a level, and a bench fixture that holds the pieces square while the pack goes in (not yet specified).

## Procedure

**The box closes in slides, and the slides fix the order.** Each column's top slides onto its bottom on the Z seams' hooked rails, and **the two columns are mirrored**: front-top enters fore of home, in open air ahead of the box, and draws AFT; back-top enters aft of home, in open air behind it, and draws FORE. Each arrives from the end of the box it stands at, so neither is lifted over the other. A top slides over everything its bottom holds, so the front column closes over the seated stratum with the flavour pack riding the moving piece (§4), and the back column closes over **nothing**: its tub is bare when back-top comes on (§6), because the cold core cannot pass under that piece's own +Y wall. The core enters afterward, through the mouth — the closed back assembly rides forward over the core where it stands tethered to the compressor bay, one continuous motion that ends in the Y seam's own telescope — and the four corner screws close the box. The same four open it. The DRAIN port and its rectangular chip are fitted while back-top is open on the bench.

### 1. Stage the printed pieces

The bottom pieces' printed lifting ceilings are the finger-contact surfaces of the
handholds. Both halves share one R6 opening and exterior transition, mirrored on the
two flanks, so the lifting edge follows one profile across the Y seam.
Remove loose support material before closing the two halves. The current
bare surfaces' finish, cleanup and comfort remain unqualified by other parts' underside
results.

Print-inspect the enclosure quadrants, pump flange retainers and this unit’s nameplate. Inspect the tapered loading wells, cylindrical motor guides, terminal keyways, flange-bearing lips, screw seats and insert posts. Inspect the closed tee-wall collet openings and teardropped branch bores; flexible pump stubs feed through these openings during loading. Check the shared pump/display wire passage through the continuous upper stock and its shared rear exit at X0/Z280; the display backing's cavity face remains continuous around its required openings. Install the pump-retainer inserts and screw-retain each pump while front-top is loose, before its tees, valves and chassis closure, per [`internal-plumbing.md`](/hardware/assembly/internal-plumbing.md) §3. Wipe down every interior face; remove brim residue and any stray support material at the +Y wall's bores, the rails' heads and channels — a bead in a channel can bind the slide at one station — the Y seam's lips and knuckles, and — above all — **the floor slab the cold core lands on**. The core bears on that slab across its whole footprint, so a bead of brim under it is a high spot, not a blemish. Both halves of the floor joint print on their bed faces and end square, one running fit apart. Set the nameplate aside in the unit's build folder; it does not go on at this step (see [`finish-pack-ship.md`](/hardware/assembly/finish-pack-ship.md)). **The display's two printed parts go in that folder with it**, not loose on the bench: the cover plate ([`/hardware/printed-parts/enclosure/display-cover/`](/hardware/printed-parts/enclosure/display-cover/README.md)) and, under it, the TPU gasket ring that goes between the plate's lap and the display's glass ([`/hardware/printed-parts/enclosure/display-gasket/`](/hardware/printed-parts/enclosure/display-gasket/README.md)). Both go on at §8, and the ring is soft, black and one wipe from being swept off a bench unnoticed — a display closed without it is a display the cover plate does not hold.

Install ruthex heat-set inserts everywhere the pieces call for them. Press each
insert straight down until flush while the carrying part is loose and accessible.
Use the regular M3 and M5 bodies selected in [the BOM](/hardware/ledger/bom.md#13-mechanical-attach-hardware).

- The nameplate, display and status-plate seats take regular M3 inserts. Clear
  the display cavity supports before fitting hardware or glass. The nameplate's
  blind lands stand in matching closed recesses in the cold-core casing.
- Install regular M3 inserts in the PSU hosts, mains-inlet block, condenser
  fingers, funnel ledges and pump-retainer hosts before fitting their parts.
  Back-top's two funnel-ledge inserts press in square to the ledges' 45° seats,
  flush with the seat, from above through the open roof pocket.
- The core's PCB columns use the [deck mount schedule](/hardware/printed-parts/cold-core/foam-cap/numbers/deck.rs).
  Fit the short screws directly through the board; keep the lid removed for heat setting.
- Seat the ruthex RX-M2x4 inserts flush in the west-wall relay bearings.
  Secure each relay through its PCB corner holes with Sutemribor M2 × 6 screws
  before landing its terminal wires. See [electronics-bay.md](electronics-bay.md).
- The compressor posts and chassis corner stacks take regular M5 inserts.
  Use the matching heat-set tip and keep their axes square to the bearing faces.

Clear front-top's functional-cavity support through the empty display seat and
open underside before installing hardware. The
[native print reading](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/printed-parts/enclosure/enclosure/pump-mount-review/print-review.json)
identifies those branches; physical cleanup and the revised interfaces require
bench confirmation. Use locally solid deposition through the hosts and their
wall roots, as specified in the owning print recipes.

**Prepare the supports on the bench.** Seat the ASSE, water regulator,
PISCO and meter in back-top's integral seats and close their separate snap
caps. The ASSE cap captures the lower halves of both hexes and leaves the
vent elbow in its bottom slot. Keep release collets clear.
Fit bare V-A and V-K to its integral seats, attach their prepared blade leads
and complete their fitted plumbing and inlet header while back-top is open
on the bench. Mount the PSU, relays and meter on back-top; prepare its
continuous external inlet, holder, foam and concealed rear join there. Land the
back-top wiring ends per [electronics-bay.md](electronics-bay.md) steps 2–3: the
V-A and V-K legs with their XH contacts loose; J4's flow pair on the meter's
leads; DC-1, DC-2 and the three join pigtails; J5, and J3 at the
keystone. Dress each free end to the funnel opening's footprint. Keep
the funnel frame separate. V-B, the pump and PCB travel with the cold core.

Dry-fit the seams with the box empty: slide each column's top onto its bottom — front-top entering fore of front-bottom's front wall and running AFT to its stop blocks, back-top entering aft of back-bottom's rear wall and running FORE to its own — then part them again and telescope front-bottom into back-bottom, front-top into back-top. Confirm every slide runs its whole travel without shaving, reaches its assembled position, and every knuckle passes its neighbours as the halves telescope.

**Check the printed screw passages at the dry fit.** Each screw must pass through its
 clearance holes by hand and start in its insert without forcing the
parts sideways. Remove loose support material from the open passages. Confirm the blocks
pass one another during the closing slide. The modeled gaps accommodate printed surface
roughness, including at seating faces; they are not a promise of open space after tightening.
**Then take it all apart again** — the pack goes in first.

### 2. Populate the rear connection face

Work with back-top loose. Viewed from behind the appliance, populate the grid
below. Coordinates are world X/Z millimetres; screen-left is positive X.

| Row | Left column X76.5 | Right column X28.8 |
|---|---|---|
| Z331.2 | CO2: 1/4-inch inlet, Ø13.857 bore | TAP: 1/4-inch water inlet, Ø19.307 bore |
| Z294.2 | SODA: 1/4-inch outlet, Ø17.44 bore | FLAVOR: 4 mm outlet, Ø15.3 bore |
| Z264 | DRAIN: 4 mm atmospheric vent, Ø15.3 bore | FLAVOR: 4 mm outlet, Ø15.3 bore |

The water inlet's fitted bore centre is X29.026/Z330.865. The other five bores
use the nominal grid centres.

Load the cards before fitting the connectors. The fluid panel uses nominal seat
planes 6 mm apart. Its 42 × 38 × 1.8 mm identification
tiles slide in continuous side channels. Each rail overlaps its edge by 2 mm,
leaving a 38 × 38 mm visible color face; adjacent tiles have a 0.2 mm seam.
Load each column's bottom tile first. Install the per-unit nameplate at final
finishing in the receiver beside the cards, using its regular inserts and the
short black M3 screws. The rear identification plan owns its placement.
See [`finish-pack-ship.md`](finish-pack-ship.md) §3.
Seat the SODA, FLAVOR and DRAIN bulkhead flanges outside and their panel nuts
on the relieved inside lands. Fit TAP with the threaded backflow-preventer
assembly and CO₂ with the PISCO secondary regulator assembly, following
[internal plumbing](internal-plumbing.md). Keep the release collets free and
mark the seated depths on the received fittings.

Install the mains inlet from inside, with its solder tabs facing into the bay.
Seat the raised rim against the internal pocket floor; the flange and its screws
stay behind the exterior wall. Fit the washer-backed screws from inside into
the regular inserts, using the hardware listed in the ledger. The washers bear
on the flat inboard ear faces. Check that the inlet is seated before tightening and
that the unmodified cord plug reaches it through the rounded exterior passage.
Fit and tighten the inlet before installing the power supply and relays; the
supply occupies the straight tool approach to the inner screw after assembly.
Remove the supply for later access to that screw. Fit
RJ11 at X−64/Z291.5 from inside, tang first, and seat its snap latch on the printed
catch. Its receptacle retains the fitted 1 mm shoulder above the swing ease,
3 mm pocket surround and broad wall-rooted corbel. Complete solder/IDC
preparation while the piece is accessible and unpowered.

### 3. Stand the compressor bay on the floor

The compressor body comes in as part of the integrated refrigerant-loop assembly with all refrigerant lines already brazed to it. **It is never separated from that assembly at any point in this procedure.**

**The compressor is the one body in the box that is bolted down to it.** `enclosure._floor_bosses` stands a post on the floor slab under each of the four holes in the compressor's own mounting plate, and each post rises *through* the rubber grommet in that hole to just under the grommet's crown — so the posts locate the body before a screw is turned, and the standoff a screw crosses is the one the plate asked for rather than a number typed anywhere. **The post is the sleeve the mount needs**: Ø12 standing in a Ø14 bore, the rubber round it working in shear, and its crown the surface the washer comes to rest on after squeezing the top flange mm. Sequence:

1. Set the assembly down with the compressor's **covered power box facing the front**. Its bolt pattern is symmetric about the plate's centre and the power box is not, so the box is the only feature that tells the two ends apart ([`/hardware/reference/compressor/README.md`](/hardware/reference/compressor/README.md) "Frame") — a plate that will not take all four posts is on the wrong end. Confirm the donor's moulded terminal cover is present, uncracked, unmodified, and securely retained; it stays with the compressor throughout the build.
2. Lower it straight down onto the four posts, the cold-core assembly steady on its cart with no tension on the refrigerant lines.
3. Drop an M5 × 25 fender washer over each post and drive one M5 into its ruthex insert. **Draw it down until the washer lands on the post's crown, then stop.** The post's crown stands mm under the grommet's, so the washer squeezes the top flange by that much on its way and the post takes the load after it — the preload is printed in and no torque figure sets it. A screw that still turns freely has not reached its post; one that needs a bar on it is being driven into a stop that is already home. The washer spans the grommet's bore and lands on nothing but rubber and post, so the can still stands on its four grommets.

The condenser+fan stands east of it, hard against the depth the +X wall's own furniture leaves free, and **off the slab on its own mount**. **An oblong can has no flat face.** The compressor's discharge stub stands on the tangent at its own +X extreme, and the block's header is re-dressed to that stub's column and plane ([`compressor.stations()`](/hardware/reference/compressor/README.md)) — so the lane the block's east position opens is crossed by one straight length of tube and nothing about the two bodies has to touch. Its air crosses the machine through the flank grilles ([the condenser's vents](/hardware/printed-parts/enclosure/enclosure/README.md#the-condensers-vents)).

Both of the block's Y faces stand 20 mm back over its whole width, leaving 0.4 mm of folded sheet at the crown and at the base of each ([`/hardware/reference/condenser-block/README.md`](/hardware/reference/condenser-block/README.md)). Those four flanges are what the box takes:

4. **Feed the aft end onto the fin.** A single fin stands off the +X wall in the bay's east lane with a finger reaching west off it at either end (`enclosure._cond_mount`). Bring the block in with those fingers entering its aft recess, then push it **forward** until the two fore flanges are 3 mm into the grooves of the front wall's two rails (`enclosure._cond_cradle`) and its fore face is flat against the rails' shoulder. **The rails are the datum in Y and their grooves in Z** — the same bargain the gas sensor's card slot strikes. The block is now standing on the lower rail's crown and the lower finger, 9 mm clear of the slab — the depth the lower finger's own bore takes.
5. **Two screws close it.** Both go **down** the one vertical line the donor drilled through its aft flanges. Fit the selected flat washers beneath the short M3 screw heads and drive them through the flanges into the fingers' regular inserts. **The lower one is reached from behind** — in through the open aft face of that recess, on a long ball-end key leaned aft of the upper finger, with the bay's east lane and the core's bay still clear. Snug both; the sheet is four tenths.

**Seat the TPU floor liner and leak stick first.** Wipe the flat recessed pocket floor (`Z −4.20`) of `enclosure-front-bottom` clean, then drop the 100%-solid black Bambu TPU 90A [`enclosure-floor-liner`](/hardware/printed-parts/enclosure/floor-liner/README.md) (`HSM-0590`) straight down over the four Ø12 mm compressor posts until its flat underside sits flush across the pocket and all four post-sealing collars stand level at `Z −0.35`. When the foil-taped cold core seats behind the front bay, the liner's integral aft wiper lip (`X −65.5..+65.5, Z +2.43..+5.50`) kisses the 3M 3340 foil face at `Y 182.6` so runoff from the lid's front scupper rides directly onto the TPU basin instead of behind it. Slide the conformal-coated sump leak-stick PCBA (`HSM-0589`) vertically into the liner's integral C-rails until it bottoms on the `Z −2.88` stops and plug in its `SIG-13` `XHP-4` ribbon.

**The gas sensor goes in before either body does.** The MQ-6 card lies ALONG the −X strip and drops straight down into the two grooved posts printed on the floor of it (`enclosure._west_cradle`), can facing WEST toward the flank and header facing EAST into the bay — down until the card lands on the shoulder at the foot of each groove, and there is no screw because the card has no hole. Do it with the front-bottom piece still open on the bench: once the compressor is down, the slot is a reach past a charged assembly for no reason. Its loom lands later, in [`wiring.md`](/hardware/assembly/wiring.md). **Card in the wrong way round is the one error this slot allows** — the can must face the wall, with the four pins standing out into the open bay where the loom can reach them.

With front-bottom open, land the compressor end of the SJOOW lead (SF76E splice, donor interface, and the AC-6 ring on the can's earth screw), both fan leads (J2's `FAN` leg, its XH contact left out of the housing, and the fan positive), and the J11 loom's MQ-6 end. Their free ends wait in the front column ([wiring.md](wiring.md#where-each-end-lands), "Where each end lands").

After the compressor is bolted down, check it stands square on its four posts, each washer is on its post's crown with the grommet taken up but not squashed, the green ring is on the can's earth screw, and the AC lead's jacket is unbroken.

### 4. Close the front column

**The flavour manifold arrives with `enclosure-front-top`.** Its eight fixed valves
press into the two valve trays, four seats per deck. Y-C, Y-D, Y-F and Y-G are purchased
PP0208E pump tees, one on each pump port, each branch standing in a bore through front-top's
tee wall with its collet extended in the hole ahead of the bore. A short straight upper tube joins each tee to the
fore valve over it, and a lower return of two stem elbows and one tube with two tangent arcs joins its lower collet to its rear valve. Keep the
valve terminals and release collets accessible during bench assembly.

**Secure the pumps before fitting the tees or closing front-top.** Prepare their tube
blanks with the bench length gauge. Install the retainer inserts, thread DC-5 through the
shared rear wire passage, crimp and land its Fastons with the motors accessible. Load each
pump motor-first through its tapered well and into the fitted cylindrical guide, feeding
its flexible stubs through the closed wall bores. Fit its independent flange retainer and
snug the screws from below. Inspect each pump's straightness, flange capture and lead
clearance while front-top is loose. Seat the actual tees on their wall datums to set the
stubs before tightening the pump-head tube clamps.

With the rear row absent, bring each tee with its upper tube and fore valve straight in from aft,
pushing the branch onto its fixed pump tube and into the wall bore as the fore valve seats
on its posts. Seat all four fore groups, then fit the rear valves and the lower returns
from underneath. Dress the display loom through
the same wire passage while front-top is loose. The complete bench order is in
[`internal-plumbing.md`](/hardware/assembly/internal-plumbing.md) §3.

The front quadrants form a matched rail pair. Their rails and channels begin beside the pump wells, behind the rounded front corners. Keep the complete forward withdrawal path clear, and engage both lead-ins before sliding the top aft. Print both halves of the rail pair from matching current files.

`enclosure-front-top` **slides AFT onto `enclosure-front-bottom`** — brought in from the front, standing proud of the bottom piece's front wall and drawn straight back to its assembled position at the stop blocks aft of the tee wall. The broad shoulder has 0.25 mm of modeled allowance, and each rail end has 0.25 mm to its stop. This is the piece that carries the display facet, front half of the funnel opening, fixed valve trays, tee wall and the manifold prepared at [`internal-plumbing.md`](/hardware/assembly/internal-plumbing.md) §3. Both pumps, their independent flange retainers, the pump tees, upper tubes and lower returns travel with front-top during this chassis slide. The lowest tee-return elbow is Z160.913, above the Z160 entering wall; the upper links have 5.251 mm exposed straight tube. A slide that binds mid-travel is something standing in the channel's lane; a slide that will not close the last millimetre is a foot meeting something on a stop block's face.

The dock's wet sealing, retention under pressure and endurance remain separate qualifications.

The cold core stays **on its cart** through this step, tethered to the compressor bay by the two drawn refrigerant legs hanging out the open back. Keep the cart tracking the bench so neither leg is ever in tension; the core's own seating is §6's ride.

### 5. Populate the cold-core roof and fixed west wall

Mount the PCB flat west/forward on the core lid. Slide the feet and legs off
the pump. Seat its motor fore–aft in the integral saddle with discharge −X,
then engage the upper snap. V-B enters its
upright socket wall east of the PCB. Use the actual mount holes, fasteners and
insert datums in [electronics-bay.md](electronics-bay.md) and the
[core mount source](/hardware/printed-parts/cold-core/foam-cap/numbers/lib.rs).
The lid's below-board fluid fittings and routes go in before the PCB.

Fit the PSU into back-top's shallow ceiling recess and both relays to its dry
west wall. Use the common M3 screws through the PSU ears into regular inserts.
Fasten each relay through its PCB corners with the Sutemribor M2 × 6 screws
and ruthex RX-M2x4 inserts specified in the [BOM](/hardware/ledger/bom.md).
Fit the meter to its rear-facing snap seat and prepare its continuous inlet
and short, straight rear outlet there.
Seat the mains WAGOs in the west-wall wells above the relays, with their wire
entries facing inward; core-side junctions go in their lid mounts;
front manifold commons go in front-top. Leave the cross-quadrant conductor ends
accessible for final connection. Keep PSU terminal screwdriver approaches clear.
The carbonator bond and the compressor's PE core land in ports 2 and 3 of the
west-wall PE WAGO on open back-top. Complete the carbonator bond before closing
back-top over the core. The compressor's H and N cores join under the funnel
opening after closing.

### 6. Close the box

The column seams use their mirrored slides and four M5 screws. The pump,
PCB and V-B belong to the core. Back-top carries the PSU, relays, meter,
its external continuous inlet/holder/foam and concealed rear join, V-A/V-K
and their fitted plumbing, the complete inlet header, ASSE and gas group.
The V-A low feed connects to front-top's Y-A. Complete rear connections on
the open back-top; keep the funnel opening available for central handoffs.
Keep the V-A feed tube loose during the ride over the core. With the column
home, connect the white tube to the nested outlet elbow, carry it over the
pump, seat it in the lid clip and connect it to Y-A through the funnel opening.
Rotate the pump's reinforced suction joint up and the lower
pump-side push-fit elbow down at their existing round joints so
they pass each other during the slide. After the column is home, rotate them
back to their installed clocking and connect the loose pump-inlet link
([Derek's assembly direction](/hardware/mechanical-qualification/enclosure-above-core/pump-inlet-rotation-assembly.json)). The
[manual closing readings](/hardware/mechanical-qualification/enclosure-above-core/README.md)
record the named rigid group and seventeen sampled offsets. They do not
establish a continuous populated path or flexible connection handling.
Seat Reservoir A's lines in both clip pairs on the open core. Leave the front
valve ends free for the slide and dress the flexible spans clear of passing
fittings, using the loose elbow joints' rotation as needed. Keep the selected
anchor stations and core entries; finish dressing the free spans and connect
the front ends once the column is home. Their drawn intermediate bends are
not assembly restraints.

Prepare the three continuous core-to-header tubes while the core is open:
white water inlet, red gas inlet and blue soda outlet. Their plain cap guides
add no joints. Keep their back-top ends free during the ride, then insert
white into the pump-discharge stem check, red into the gas stem check and
blue into the meter. Mark and use each actual receiving depth. The blue
inlet passes through the straight foam sleeve and R14 holder before its
meter socket. The meter's rear outlet joins SODA directly.

Keep the atmospheric drain path open while dressing its final connection.

1. **Back column.** Slide back-top fore onto the empty back-bottom from its aft entry position, through the 237.5 mm rail travel to the stops. Keep the wiring ends supported inside the column and clear of its seam. The ASSE, gas group, source valves and header, PSU, relays, meter and external inlet belong to back-top. Keep the funnel frame and named loose handoff pieces separate. The manual readings retain their exact sampled-group scope.

2. **The back assembly rides forward over the core.** Stand the closed back column behind the core's cart, mouth facing the core's aft face, and bring it FORE — the Y-seam mouth swallowing the core, the slab passing under it, the hold-down feet's eased tips riding over the cap's crown — one continuous motion that runs the column's whole depth and ends as the Y seam's own telescope: over the last the front assembly's proud tongue enters the back's mouth, the floor's tongue closes square inside the slab, the corner stacks' knuckles pass one another into place, and the handholds' inner walls close. The rear seam band, front-bottom's corner pockets and cap brackets provide 0.25 mm around the nominal core plan and above its crown. Across the core footprint the 8.05 mm floor is at Z2.05, leaving 0.35 mm beneath the shell during the slide. The hold-down foot is Z253.65. These are allowances for printed material under the [fit policy](/hardware/printed-parts/enclosure/clearance-audit.md). **Set the core's lid tenants before this ride**: the water pump and everything else that stands on the cap goes on at [`internal-plumbing.md`](/hardware/assembly/internal-plumbing.md) while the core is still on the open cart, where every face of it is bench work.

   The meter and rear outlet join remain together on back-top. Support the
   continuous inlet where it crosses the plain core guide and keep the
   inter-quadrant tube and wire handoffs free. Do not use the enclosure
   screws to force a fluid joint or a binding slide home.

3. **Close the Y seam and anchor the core.** Support the flank securely over the bench edge.
   Allow about 110 mm clear below the enclosure for the lower screws to enter or withdraw,
   and about 110 mm above the roof for the upper screws.

   Once the lower quadrants are home, drive ten M5 × 100 screws upward through the printed counterbores into the shell. Seven go through back-bottom and three through front-bottom. Remove those three before withdrawing front-bottom for service.

   For the four separate Y-seam screws, feed each lower screw upward through the handhold's head pocket and
   the knuckles into the insert in back-bottom's knuckle under the Z seam. For each upper
   station, insert the screw downward through front-top's roof head
   block and back-top's middle block into front-top's lower insert block. The upper pocket
   continues into the funnel opening above the frame. Start every screw in its
   cooled insert by fingers for several turns. Put the long leg of a 4 mm hex key in
   the head and turn its short leg with thumb and forefinger. Stop at the first distinct
   seating resistance, with the head on its floor and free play removed. Do not use a
   screw to pull a binding slide home. The modeled PET-GF-to-PET-GF block allowances
   accommodate printed material; the heads bear on nominal pocket floors. Tightening
   does not guarantee a visible block gap remains.

   No installation torque or retained clamping force is established for these printed parts.
   The lower screws connect both bottom pieces to back-top; the upper screws connect the two
   tops and retain front-top on its sliding rails. The hooked rails retain each top vertically.

   **The brackets retain the core's nominal envelope.** Two brackets
   (`enclosure._core_holds`) stand in the band behind the nominal
   core. The west bracket is 6 mm wide at X−43.6..−37.6 beside the rear
   jack; the east bracket is 9 mm wide at X56.6..65.6 beside the pump. Each has its foot
   forward onto the aft edge of the cap. Their feet are Z253.65,
   0.25 mm above the nominal cap crown.

Complete rear-wall wiring and tubing on the open back-top subassembly.
Use the remaining funnel opening for the accessible central handoffs between
the front manifold, core and back-top.
Inspect the rear soda engagement and connect the drain-vent line last.
Follow [internal plumbing §4](internal-plumbing.md#4-rear-beverage-connections)
for the bench preassembly and actual insertion marks. The manual rear record
retains the nominal fitting contact and does not qualify hand/tool access,
collet fit, connection force or thread tightening.
The nearby PCB connections remain accessible until the funnel frame is fitted.
Check that all tubing and conductors stay clear of the seam screws and closure
bearings. Keep power disconnected during this work.

The pumps and retainer are already secured in front-top. Through the open funnel aperture,
finish dressing DC-5 and SIG-7 from their shared rear passage, clear of the slide bearings,
fluid paths and funnel-frame seats. Confirm the four pump tube insertion marks at their
tees and plug the DC-5 XHP-4 into J13. Support the free harness ends during this work.

Leave the funnel frame out. The final connections through the funnel opening
([electronics-bay.md](electronics-bay.md) step 5) and commissioning come first:
J14's USB console and the rail test points lie beneath the frame
([firmware-and-commissioning.md](firmware-and-commissioning.md)). The frame drops in
after commissioning (§8).

For teardown, lift the silicone, remove the funnel-frame screws and lift the
frame. The plug, elbow and cradle travel with the frame; disconnect the V-B
feed before withdrawing it. Disconnect and support the tubing and leads that cross
the separating quadrants, unplugging J13 by its housing, then reverse the M5 joints
and slides.

### 7. Check the vent route

The white 4 mm atmospheric-vent line connects the ASSE's downward vent elbow to
the lower-left rear fitting, viewed from behind, and the faucet's separate open outlet over the bowl.
Keep that entire path unobstructed. Its actual sleeve fit, retention and venting
performance remain subject to the part's qualification record.

### 8. Let the display into the facet, and clear the funnel opening

The machine display sits in the rounded 30° top. Flash the 4.3B on the bench first
([firmware-and-commissioning.md](firmware-and-commissioning.md) step 4): its USB-C
is enclosed once it is seated. Feed the J9 loom's display end from inside through
the shared pump/display passage and out the open facet, and land it on the display's terminals
([wiring.md](wiring.md) §5). Before seating the display, fit the status light: press the
status plate's regular inserts flush in its seat, then push the blue prewired LED into the
bore under the plate's aperture, lens first, feeding its leads down the channel at the bore's
foot until they come out into the display pocket. Land the LED's blue positive lead on the display's VIN
terminal beside the loom's V12 and its black lead on DOUT0. Then seat the glass in the shallow
counterbore with the PCB passing through the housing. Handle it ESD-safe.

Place the flat TPU ring on the glass border, aligned with the cover window.
Seat the bezel on its housing lands. Start the side screws in the regular inserts
before tightening any of them, then draw them down evenly until the cover rests
on its seats and the glass is retained. The heads sit in their shallow recesses.
The [cover's mount dimensions](../printed-parts/enclosure/display-cover/mount-dimensions.json)
identify the hardware and engagement.

Seat the [status plate](../printed-parts/enclosure/display-cover/README.md#status-plate) in its
pocket beside the cover, its aperture over the LED, and draw its four screws down the same way.
Power the machine and check that the light comes on as the display boots.

The display loom and J13 pump ribbon share the diamond passage centred at X0/Z280,
22 × 22 mm and open through Y99. Its rear upper half opens over the bulkhead lip.
Deburr the passage before threading the leads. DC-5's
motor ends are landed before pump insertion on loose front-top (§4); its free board end
connects to J13 through the open funnel aperture. Dress both runs clear of the frame and
closing surfaces ([cable assemblies](/hardware/assembly/cable-assemblies.md)).

The silicone funnel seats in a separate drop-in PET-GF frame across the Y seam.
The elbow cradle’s two wings snap through the frame’s 3 mm lower web; the frame
carries the uncut ATEU44W stem elbow. The plug bears on the released hook
tops. Complete and inspect the drain connection before fitting the silicone funnel.

After commissioning, snap the cradle into the frame, seat the uncut stem elbow
and fit its aft outlet turn. Make the 36.469 mm descending `fluid-4` link to
V-B's inlet turn through the open roof, with both 16.891 mm socket engagements
fully seated. Lower the frame vertically onto its ledges
([internal-plumbing.md](internal-plumbing.md) §5). Install the M3 × 12 screws from
above into the RX-M3×5.7 inserts. Drive the two back screws along their 45° bores,
square to back-top's seats, from above the funnel opening. Seat the frame by hand, then tighten in alternating
left and right stations to hold the flange flush. The [manual drop-in review](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/printed-parts/zone-c/funnel/drop-in-review/native-review.json)
models the bare frame with the cradle, elbow and tubing removed, plus the
static web/socket and screw stack. Disconnect the V-B feed before withdrawing
the frame with its plug, elbow and cradle. The V-G dispense tube stays in
the machine. Connected-tube motion,
snap-release access and force, physical fit and the drain seal remain separate
qualifications.

The silicone funnel seats on its elbow stem and frame separately; its apron rests on the
roof and covers the frame screw wells. Lift it for cleaning and frame screw access.

## Output condition

- Compressor and condenser retained on their specified floor/wall mounts, with the donor electrical cover intact and the refrigerant loop supported.
- Ten lower core screws seated in the enclosure counterbores. PCB, pump and V-B secured on the equipment lid.
- Four quadrants home, four M5 seam screws seated, no tube or conductor trapped in a joint.
- Fixed front manifold and rear connection bodies installed; V-A/V-K and their complete inlet header on back-top; PSU, relays and meter on back-top; junctions on their specified parents.
- Machine display retained by the accepted cover and gasket.
- Each pump captured between front-top and its screw-fastened flange retainer, their four tubes bottomed in the tees' gripping collets, and DC-5's four Fastons on the motor tabs with its housing seated at J13.
- Rear connections completed on the open back-top; accessible central handoffs completed before the drop-in frame is fitted.

Native geometry does not establish physical slide effort, printed support cleanup,
load capacity or lifetime. Preserve accepted results at the
[mechanical qualification index](/hardware/mechanical-qualification/README.md).
The populated build still needs its physical fixture and build-orientation record
before a production procedure can claim a completed assembly qualification.
