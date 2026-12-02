# Enclosure

What the pieces have actually been printed in, and at what settings:
[print-log.md](print-log.md).

A PET-GF15 box. is the section a piece starts from and every exterior
wall carries at least, each taken INWARD so the silhouette
and `interior_x` both stand still: a bottom piece's three lipped sides get
 as the lip's own skin carried to the slab, front-top's ±X
flanks are, back-top's are and its
+Y wall 9 mm. The floor is the one section taken OUTWARD:
 of slab under both bottom pieces, with the stated height struck to
its underside, so it stands in the silhouette and the cavity's floor plane — the
one the pack sets its bodies on — does not move. **Split into four printable pieces** — front/back × bottom/top, every piece inside the H2C bed. Each
column's top SLIDES onto its bottom on hooked rails; the two halves telescope and four M5
screws, two at each Y-seam corner, close the whole box.
It measures, and **width, height and both Y walls
are all stated bounds**. `_dims` measures the pack against each one and enters the
reading in `BOUNDS`; the box comes back at its stated size regardless, so a pack
that overruns one gets a wall drawn through it, a red row naming by how much, and a
clash in `pack-closes` at the body that overran.

- **Width** is `appliance_width`, struck symmetric about x = 0. What the pack owes
  it is clearance: a body on the floor slab spans the interior wall to wall, so a
  floor body stands one `side_band_inset` in from the wall **where it meets one of the
  seam's corner stacks in depth and in height** (`seam_bosses`), leaving every knuckle its
  full section. The lower stacks stand from the slab to the Z seam; the
  upper ones from their floor to the ceiling. Outside those footprints the band is air. The cold
  core is the widest of the floor bodies, yawed a quarter turn
  (`enclosure_assembly.FOAM_YAW`) so what crosses the machine is its 181 mm short face
  instead of its 283 mm long one. The yaw is the thin machine.
- **Height** is a stated, floor slab's underside to the
  top wall's outer face. The contents do not lift it; they have to fit under it.

**Depth** is stated at both walls: the front plane `FRONT_PLANE_Y`
([`numbers/shell.rs`](numbers/shell.rs)) and the rear plane `REAR_PLANE_Y`
([`interface/lib.rs`](interface/lib.rs)). The contents do not move either wall.
The compressor bay stands on the floor at the front and the cold core sits
behind it, front face mated flush against the compressor bay's aft plane.

Both columns take their bottom↔top seam on **one stated plane**, `enclosure.z_seam`,
inside the band both of a column's pieces print in (`_bed_band`): the piece under the
seam runs the floor slab to the lip rim, the piece over it the seam to the top wall,
and all four stand on the bed. The seam line runs level round the box, and the four
pieces meet at a four-way corner on each side wall.

Neither column leaves the plane an **open band** — a range with `z_joint_clear` of air
on either side of it, read off the pack, where no body straddles the seam and neither
does whatever holds one. The compressor bay and the flavour deck run the front
column solid; the cold core stands from the floor slab and the whole service bay
stands on its lid in the back. So the seam runs **through** both columns, on the lane
each lip needs — the cavity's own one-`wall` skin (`_lip_band`, the same shape `_z_lip`
fuses onto a piece), held open at every height by the standoffs the pack is packed to,
one wall off the front and +Y walls and one `side_band_inset` off the sides. Being the skin
and not a box, it **wraps every column standing in a vertical**, and that wrap stands a
whole `column_round` inboard of any wall segment — so a body clear of all four walls
can still be in the lip's way there.
`_lip_denied` measures that lane per column, each seam answering for its own half of
the box (`z-seam-front-lane`, `z-seam-back-lane`) — the ring read one rail deeper down
the straight runs, where the groove, arm and head ride. The cold core spans the
seam in both columns.

The plane stands where the seam's own machinery fits the pack: the seam ring's foot
over the condenser's fin crown, and the rim under the forward valve tray's
wall roots (`z-seam-under-deck` — a plate roots on a wall only above the rim).
Each root follows its outermost valve row. The staggered aft tray's lower band and
its foot run below, inset on the lip's own face. The ring's front segment across
the flat span is the pump mount's (`_front_flat_lip_drop`): its underside loading
opening and retainer occupy that run, so the flat front carries no lip there.

The enclosure program, [`enclosure.rs`](enclosure.rs), cuts the four printable pieces
(`enclosure-front-bottom`, `enclosure-front-top`, `enclosure-back-bottom`,
`enclosure-back-top`), the underside pump retainer `enclosure-pump-retainer` and the pump
tube-setting jig, then `enclosure.step`: the pieces as separate solids in assembled position,
seams intact, with the pump dock's tees and elbows (mirrors `faucet/faucet-shell`).

## Seams + corner stacks

Three seams. Front↔back: the front pieces' rear lip telescopes into the back pieces. That
**proud** lip is **3-sided** — both side walls and the ceiling. A proud
tongue is the wall continued one `wall` *into* the cavity, and on those faces the
cavity is free; the floor's is not — the cold core rides on it — so a proud floor
tongue would drive straight into the core. The floor runs on anyway, as a
**full-thickness tongue inside the slab** (`_floor_tongue`): the front floor runs aft
on the print bed and ends square; the back floor starts square one running fit aft of
it. Both ends keep the slab's whole section, the assembled top stays flat under the
core, and both printed bearing faces remain support-free. The handholds remove the slab
at both flanks; the tongue continues across the middle under the cold core. Its square
ends stand on the plane each handhold's inner wall ends on, the wall at its full 3 mm
section, so the floor and both inner walls close on one pair of plumb faces with one
running fit between them. The baseline slab is 5.65 mm thick. Across the core footprint the two quadrants carry the same raised plane, keeping 8.05 mm of stock at the square joint. The corner knuckle stacks and their M5 rods align
the halves.

Each ±X corner of that seam is a **stack of knuckles**: blocks of one piece standing in the
other's overlap, alternating up the corner, with two vertical M5 screws through them
(`_y_stacks`). A front knuckle roots fore of the seam in its own
flank and runs aft one running fit inside the back piece's skin; a back knuckle grows out of
that skin and on into the thickened flank. Every knuckle stands in the
overlap and the side band, its screw mid-overlap in Y.

- **The lower stack** is three knuckles inside the bottom pieces: back-bottom's
  knuckle over the handhold, front-bottom's, and back-bottom's under the Z seam. An
  drives up from the handhold ceiling at Z,
  its head seated at Z60.8 in the lower back knuckle, through front-bottom's knuckle into a ruthex RX-M5x9.5
  pressed into the top of the upper back knuckle, flush with the Z seam; its tip stands just
  past the insert's open top. Back-bottom holds the screw at both ends and front-bottom's
  knuckle hangs on it between them, so a pull that opens the seam meets the screw at two
  faces, both bearing on its fully threaded shaft. Nothing of either
  bottom stands above the Z seam.
- **The upper stack**, from the head downward, is front-top's roof head block,
  back-top's middle block and front-top's lower insert block. The
  enters from above and ends in a closed pocket below the insert.
  Front-top's lower block rises from Z to its insert mouth at
  Z; the head block's underside crosses the screw axis at
  Z. Both front-top blocks join its wall and capture
  back-top between them. The middle block retains its running fit; tightening the screw
  seats its head in front-top rather than directly clamping back-top axially.
  Front-top's −X insert block has a 5.1 mm inboard-aft chamfer (`y_stack_upper_chamfer`).
  The head block keeps its square corner, cut only by the funnel's actual clearance.
  Both 4 mm flavor tubes pass inboard of the stack on R25 detours before their rear rises.
  The head block carries the complete rounded outer flank at its station. Its underside
  retains full stock beneath the funnel clearance, and its fore root continues into the lower block.
  The head opening continues aft into the funnel opening without a narrow collar between them.
  Behind that block's running end, back-top's middle-knuckle wall root continues into its roof.

The knuckle faces follow their pieces' print orientations: front-bottom's knuckle rises
aft off its handhold roof, back-bottom's upper knuckle rises inboard off its skin and
front-top's insert block rises inboard off its lip band. Front-top's head block has an
aft-rising underside matched by back-top's middle block; back-top prints roof-down.
Cavity recipes use branching trees with accessible removal lanes.
Front-bottom's fore knuckle root stands directly on its handhold roof.
The slopes run across the slide or close as the front half slides aft, and a top
that rises toward a free face levels off one wall short of it. Every face between knuckles
keeps a running fit, measured square to the face.

The screws pass through printed holes, the selected
[M5 sample fit](https://github.com/derekbreden/homesodamachine/blob/6e2695bee227cf6ad5ea6089fb934eba0f8d47ec/hardware/print-tests/m5-seam-bearing/physical-result.json).
Long passages may require turning the screw before the insert engages. Each insert and
the manufacturer's minimum stock round it, about the axis, fit
inside the side band. The lower axes stand in from the exterior,
where the head passes the handhold's inner wall on its way up; the upper axes
, which leaves 3 mm outboard of the roof opening and 3 mm inboard
of front-top's insert. Each head bears on a printed floor in a Ø9 opening,
 up into the handhold ceiling and down
into the roof. The lower opening ends on the plane of the handhold's inner wall; the upper
one runs on into the funnel opening. Seat the heads with a 4 mm hex key and stop when they
meet their floors; the printed joint has no qualified installation torque.

The [native fit reading](m5-pass-fit-review.json) binds the four current quadrants.
Only the M5 passages and their sloped entries gain material; the knuckle mating
planes retain their stated datums. The [aggregate reading](m5-pass-fit-aggregate-review.json)
identifies the same four native parts in both assemblies and preserves every
other native record and viewer body.

**The lower opening and the handhold:** each screw's head passage opens through the
handhold toward its inner wall. The lifting corbel keeps the driver passage accessible
and retains the wall's clearance from the cold core.

Remove the two upper screws to free front-top, which draws fore off its rails. Removing all
four lets the halves part. The upper screws need about 110 mm of clear space above the roof,
the lower screws about 110 mm below the enclosure with the flank supported over the bench
edge. The handhold's inner wall over the seam is front-bottom's, standing on its own floor
tongue to the joint with back-bottom's wall, one fit under the lowest knuckle
(`_handhold_frame`).

A drop that opens the Y seam loads the screws in shear at the faces between knuckles: two
per lower corner and two per upper corner. The floor tongue supplies no tensile interlock. Drop
resistance requires assembled physical qualification.

## Exterior disposal warning

The +Y wall of back-bottom carries the full [household disposal warning](../../../markings/README.md)
as integral raised lettering in the enclosure's own material. Each line is centered on the
rear wall. The bottom of the lettering stands above the enclosure's
base. Its H capitals are high, and the letters are raised
 from the wall.
The generator measures every warning letter's outline against the 6.4 mm minimum.

Back-bottom prints floor-down, so the letters stand on a vertical wall. Every stroke's
underside is raked: it rises out of the wall at 45° to the letter's face, a face the layer
beneath carries. Every top is level and meets the face square, and the face keeps the
letter's whole outline.

The wall stays flat beneath the text and its margin, over a
 by field. The surrounding
flutes fade into this smooth area. It is the wall's own surface, without a border or a
separate carrier. The raised text is fused into the STEP body and retained on the printable
STL and viewer payload after the mesh flute cut.
The production slice adds no support contacts beneath the lettering.

## Exterior form

[`exterior.json`](exterior.json) owns the circular seam band, standing columns,
their concave roots and the continuous upper edge. The band grows out of the
straight walls and meets the columns tangentially. The columns retain the same
circle through the band's height. The upper round and its print-down bevel
continue around the display sides, front lip and rear edge. The display plane
and its blend into the roof retain their construction datums.

The flutes use the same pitch, depth and 5 mm runout on these surfaces. Their
ends taper into the rounded shoulder; the smooth shoulder continues through
the corner and onto the lifting ceiling. The band, standing columns and their
roots remain smooth. The handhold openings retain their exterior edge locations.
The wall, component, aperture and joint datums stay fixed.
Straight-wall groove coordinates also locate the condenser vents.

The display cover and its matching seat follow the rear nameplate's rounded
outline style. Its optical opening follows the glass. The funnel's mouth, collar and brim
are concentric rounded rectangles with constant-width bands; the supporting
recess follows the brim. The rear First Edition nameplate uses an R5 outline.
Hardware openings follow their mating parts.

## Handholds

One handhold in each ±X flank opens through the standing floor. Its continuous planar
corbel runs from the exterior roof edge down to the lower inner edge. Complete end walls
join the lifting roof to the floor and the corner stack above it. The exterior opening
edge keeps its authored location.
One complete handhold profile spans both Y halves and is mirrored onto the two
flanks. It cuts the finished shell and seam blocks together, with a common gripping
surface across the seam.

The printed corbel is the exposed gripping surface and retains the shared ordinary
layer schedule. Local native tree targets support the back-bottom's rounded mouth
and seam lip after the [handhold coupon result](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/print-tests/petgf-dense-roofs/D-representative-mark2/physical-result.json).
The inclined gripping interior remains outside those forced regions.
The grip is integral with the quadrant. Surface finish and gripping comfort remain
unqualified on the complete production handholds.

The inner wall stands between |X|90.75 and |X|93.75,
0.25 mm outboard of the cold core's |X|90.5 flank. The complete wall, including its
rounded ends, uses that offset. Each opening
is closed toward the interior and open outward and downward. Both bottom pieces form each
handhold; its inner wall closes on square, full-thickness ends with one running
fit between the faces.
The floor tongue continues across the middle of the enclosure. The lower seam screws remain
accessible through the handholds, with their head passages open toward the inner wall.

`handholds` reads the upward entry space, full lifting sections, complete end posts and inner walls
on the finished pair, including the inner-wall joint's running clearance. These are geometry
checks; no physical lifting-load test is recorded.
The [wall-end check](https://github.com/derekbreden/homesodamachine/blob/2fe626524a2af57d1b057789d2359bd71bab89c9/hardware/printed-parts/enclosure/enclosure/handhold-joint/geometry-check.json) measures the complete
3 mm section through the wall's full height and verifies the floor overlap,
lifting roof, screw passages and assembled fit.

## The Z seams slide home

Bottom↔top, per column, at `enclosure.z_seam`: **a full-travel slide on hooked rails, and
no screw anywhere on it.** Down each flank's **straight run** the bottom piece raises an
**4.5 mm arm** on its mouth, standing one inboard of the top's own wall,
and the arm's **head** steps back out over the **groove** between them: a
 overlap on the front column and on the back.
The top piece's wall runs to the mouth at full section — the **foot**, its caught face
 over the mouth — with a **notch** in its inboard face that swallows
the head. Back-top closes that channel back to the full wall on one horizontal roof;
front-top alone uses a 45° roof over the void it prints mouth-down. The storey is
mouth to rim, and **the flavour deck is its ceiling** — the rim stands under the lowest
valve plate (`z-seam-under-deck`), which is the whole height the box has to spend here.
It buys the groove first: of it, the top piece's own sliding tongue,
with of head over the front catch. The rear groove is
 tall with of head over it. That height is the Z seam's own — `lip_len` is the Y
seam's overlap, which its corner stacks stand in, and the two are independent figures. The two columns
enter from opposite ends: **front-top enters fore of home and slides AFT**, over the front
wall's own plane in open air ahead of the box; **back-top enters aft of home and slides FORE**,
over the open Y-seam mouth before the halves telescope. Both broad mouth-to-shoulder
gaps are 0.25 mm. Front-top's mating shoulder face prints on the bed and adds no
supported-overhang allowance.

At the nominal assembled position, each foot's end face has **0.25 mm of running
clearance** to its stop block, a local allowance above the 0.15 mm head-on minimum. The blocks
retain 3.75 mm of length and bound overtravel; the upper seam screws join the two
tops. Reaching the assembled position does not require compressing the rail ends.

Each rear alignment rib shares the lower rail head's outboard and fore faces.
The opening of its groove shares that fore plane in the seated assembly. Each groove's
outboard wall continues the upper channel wall. The grooves locate both flanks in X
as the top slides home. Breakaway support necks root on the grooves' inboard shoulders.

On both columns, the foot carries the flank's full 6 mm inward section from `interior_x` to
the nominal 9 mm face on both sides: in front and
 in back. Each bottom hook carries a 5 mm bearing overlap at that
face's inboard edge. Their arms reach in front and
 in back from `interior_x`, inside the 14 mm body-free seam
band. Each catch lies wholly over its six-millimetre foot and keeps a complete exterior wall
outside its channel.

**Lifting a seated top lands each foot's flat top face on its head's flat underside,
along both whole runs** — per flank on the front column,
 and on the back — horizontal printed
face on horizontal printed face after the specified clearance is taken up. The two
back flanks differ by the PRV passage: it crosses the −X run and takes
 of it, which is the figure that flank is already short by.
The front rails begin beside the pump-loading wells, behind the rounded front corners.
Their heads and matching channels follow `front_rail_start_y` in the shell numbers. The
tee wall and pump stations keep their own positions. Both front quadrants form a matched
rail pair, and the complete forward slide must be clear before either is fitted or removed.

**The two columns end their runs on different things.** Aft of the front run the top
piece carries nothing but its own seam band and the Y-seam tongue, and both are inboard
surfaces the channel may cut — so that lane runs clear off the piece's aft end, nothing is
left to sweep around, and the run reaches its own structural limit: `wall + z_lip_y_margin`
short of the joint, where the Y telescope's overlap begins and the Z lip must stop. **The
back column is that mirrored**: back-top enters AFT of home and slides FORE, so what sweeps
its run is what it carries fore of it — its own Y-seam band, inboard surface the same
channel may cut. That run needs no horizon either and reaches the rear wall's own corner
round. Neither flank stops short for the PRV chase either, because the chase's two halves
are held to different rules (`_vent_chase`): the RIB keeps out of the band the joint reaches,
since it is solid and would sweep the rail, and it parts on the seam's rim so each piece
stands its own height of it and neither crosses into the other's travel; the PASSAGE is the
hole through that rib, sweeps nothing, and goes straight across — the rail gives up
 where the one opening that has to cross it does, and the duct keeps
its whole section. Both pieces cut that passage, so the groove's discharge leaves through
the flank on either side of the seam rather than half of it standing in the other's wall.
**Each top escapes toward the end of the box it stands at** — front-top fore into the room,
back-top aft toward the wall — so neither has to be lifted over the other. Front-top's
escape is open air, and what holds it there is the Y
seam's **two upper screws** — so with those two out front-top draws straight off the
front of the box, the back column and whatever the box is built under never touched.
Four M5 screws close the box; the same four open it.

**Every catch is square.** The head's broad underside and the foot's broad top face bear
flat against lift along both complete runs. Each bottom piece prints the head with support
under that abrupt ledge. The rail trees root on the cavity's own floor and leave through
its open sliding lane. Front-top prints its caught face up from its mouth; back-top prints
its caught face down from its ceiling and support carries it. The arm's base falls back to
the lip's underwall on a 45° under-flare. On either column the notch is an open rebate in the
wall's own inboard face. Back-top closes the channel across that bulk with one **broad,
horizontal roof**, with slicer support underneath it. Front-top's
mouth-down channel alone has a gabled roof of two 45° faces. Every sliding and bearing face
is vertical or horizontal, and the top's outer skin keeps its full `wall` of flute backing
down to the mouth.

**The corners give the slide its lane.** Over the seam band each bottom piece carries its
two pillars **solid to the rim**, flats one `slide_slip` off the walls the top's faces
sweep along; the top piece stands off that whole band and its pillar regrows above on the
45° pair every ceiling over a void here closes at. **The channel is the run's own span
and the sweep aft of it**: what a station of the sliding piece has to clear is the head,
so behind the stop block the lane is carried at **full section right off the front piece's
aft end**, through the Y-seam tongue's own flank segment and past its tip. The flank's
mouth band comes out as one unbroken rebate with no blunt face standing in it. At the
front column's Y/Z crossing, the channel opens from the flank's inboard face to the tongue's
slipped outer face below one broad 45° roof. That roof rises aft from the full wall on the
Y-joint plane, and the symmetric channel gable resumes above it. The tongue returns at full
section **above that ramp** — which is the height the Y telescope bears on.

**And the slide is proved, not asserted.** `_report_slide` sweeps each built top from full
entry to home against its built bottom — a ladder of stations, dense where the joint
closes — and lifts it a millimetre off its catch. The `z-slide-front-clear`,
`z-slide-back-clear`, and two `-catch` build checks fail the generator if any swept station
intersects or either seated catch misses its mate.

**What makes all of that fit is the band the walls keep.** A body standing on the
floor slab spans the interior wall to wall, so a body laid on a wall's face would
leave the seam machinery nowhere to stand. A **floor body is held one
`side_band_inset` in from the ±X walls where it meets the seam's furniture** — the
Y seam's corner stacks, or the rail band over the seam's own storey. Each column's full-section foot,
groove, arm and head reach inward from `interior_x`, inside that same
band.
The **+Y wall keeps one `rear_seam_clear`**, the rear Z-seam lip's own thickness. That is a requirement
on the body where it meets one, not a rule about the wall: beside one — over or under
one — the band is the wall's own air. Of the three bodies on the slab only the cold
core meets the band at the seam's storey; the compressor and condenser stand wholly
under the mouth. Across the core footprint, the floor rises to Z2.05. The shell slides in with 0.35 mm nominal clearance before the anchors are tightened. The 8.05 mm floor carries the counterbores on both quadrants. The print-corner relief runs
on the standing verticals and the Y-seam's floor joint stays inside the slab.

The pack's enclosing seam features retain their applicable fit allowances, and both
walls carry their corner stacks at full section.

**A wall that lip stands on is `2 * wall` thick, floor slab to lip rim.** The lip is
the cavity's own one-`wall` skin standing proud of the interior face, and a skin that
began at the seam would land its underside in air: a one-`wall` soffit round three
sides of a piece that prints floor-down, with nothing under it to print on.
`_lip_underwall` carries that same skin from the shoulder down to the slab, so the
two fuse into one wall with no step in it and the bottom pieces come off the bed with
no bridge in them. What it spends is the cavity, one `wall` off three sides of each
bottom piece — which is what the pack already stands off them (`front_seam_clear`,
`rear_seam_clear`, `side_band_inset`), measured rather than assumed by
`wall-under-lip`. `lip_face_x` is the flank a body down there meets: the MQ-6's can
bottoms on it through the well cut back to it, the condenser's aft fin roots on it, and
the compressor's suction lane is struck from it.

The Y seam is a stated plane, `enclosure.y_seam`, checked against those bands
rather than derived from them: which pieces the box comes apart into is a decision
about the pieces — what each has to carry, and what a hand reaches when the front
assembly is off.

`rear_seam_clear` is the single source for the +Y wall: `enclosure_assembly` seats the
rear-wall bodies against it and the declared Box the pieces are cut from is built to it, so the wall
the bulkheads mount through and the wall the box is built to cannot drift apart.

The [rear identification plates](../rear-identification/README.md) seat in
flush pockets at the [back-top connections](../y-wall-of-back-top/README.md).
The two channel floors grow from the rear wall on 45° chamfers in the
ceiling-down print. The DRAIN channel also follows the flared corner back to
the outer rail on a 45° face. Slide FLAVOR B and DRAIN down first. The small
flats behind the retaining lips set both tiles at Z240.6 and align the bores.

The [screw-mounted nameplate](../nameplate/README.md) bears on its receiver.
The [fit review](../nameplate/production-fit.json) records the receiver
stock and clearance to the installed PSU and cold core.

Each printed piece fits the H2C left-nozzle build envelope (325 × 320 × 320 mm)
even though the whole enclosure does not — that is the point of the split.

## Above-core mounts

The [production arrangement](/hardware/manifold-layout/above-core.md) owns the native
component frames. Back-top carries integral upper seats for the ASSE and
Pisco, an east-wall meter seat, and the water regulator's ceiling seat.
Each removable cap has two 2.00 mm spring walls with a 1.5 mm inside root
radius. The [equipment cap drawings and fit records](../rear-equipment-caps/README.md)
identify the bearing surfaces at each station.
The ASSE and Pisco load 16 mm fore of their seated positions and slide aft;
the meter slides aft onto its soda outlet stub before its cap enters from
the west. Ordinary supporting stock is at least 3 mm.
Fit and service the meter cap with back-top separated from the cold core.
Fit it before the ASSE cap. For removal, disconnect and dress the tubes and
leads aside, remove the ASSE cap, spread the meter leaves and withdraw the
cap 20 mm west. Relax the leaves, move another 25 mm west, then 40 mm fore.
This bench sequence leaves room for
the complete lower leaf to open.

The PSU mounts base-up on its ceiling hosts with its AC end aft. The relay
boards bear on the dry west wall. Each board fastens through its corner holes
with M2 socket-head screws in flush heat-set inserts. Fit each board before
landing its terminal wires.

The shared V69 socket sections carry V-A and V-K. Preserve the
[accepted valve-fit scope](/hardware/mechanical-qualification/README.md).
The PCB, bare carbonator pump and V-B belong to the cold-core lid. The pump
rests on two rails between fore and aft stops. Its 54.5 mm cover engages the
lid's two integral catches. The cover's east shoulder clears the ASSE.
[Pump installation and measured fit](../../cold-core/foam-cap/README.md)

Junction wells follow their branch points on the rear wall, core lid and front manifold.

The rear fluid field retains its relieved clamping land. The mains inlet uses
an internal flange pocket and inward screw access in a broad wall-rooted tunnel;
only its cord passage opens on the outside. RJ11 uses its keyed
receptacle. Their stations and the two-column fluid grid are defined in the
shared arrangement. The rear ceiling is continuous. No wiring or device
mount attaches to the removable funnel frame.

## Condenser cradle

The condenser's four sheet flanges are the block's whole purchase. Its two fore flanges slide
into rails on the front wall; its two aft holes screw into fingers on a standing fin at the +X
wall. The base rail and lower finger run to the floor slab. The crown rail and upper finger do
not: each carries its entire down-facing plane on a 45° corbel rooted on the wall or fin it grows
from (`_cond_cradle_corbel`, `_cond_mount_corbel`).

The crown wedge is only the rail's reach. The aft wedge is longer, but it
lies wholly in the donor block's open end recess and stops on the fin's west face. The condenser stays fixed and the closer
one keeps `cond_mount_clear` of assembly air.

Each fore-flange groove keeps its exact opening at the seated wall stop,
then its roof rises toward the bay at 45° and leaves through the rail's aft face higher, a full rail wall under the crown.
The groove keeps 0.25 mm on each face of the sheet at its datum. Its sloping roof prints without support.

## Front-bay drainage basin & leak-stick piers

`enclosure-front-bottom` (`HSM-0078`) molds a monolithic PET-GF15 compound-slope watershed basin (`front_bottom_drainage_basin` in [`basin.rs`](quadrants/basin.rs)) directly into the front-bay floor, printed with thickened top shell layers (`8` layers / `1.92 mm` solid PET-GF15 skin over `15%` gyroid infill) rather than full-thickness solid infill:

- **Zero-step four-surface watershed:** a `1.60%` (`0.92°`) under-compressor recessed cone centered on the sump at `(X +35.5, Y 91.0)`, an `8.55%` (`4.89°`) west flank ramp from `Z +2.00 mm` (`1.00 mm` clear under the MQ-6 card), a `7.91%` (`4.52°`) east condenser-bay ramp from `Z +2.05 mm` (`6.95 mm` clear under the suspended condenser), and a `21.8%` (`12.3°`) aft core-front skirt meeting `core_floor.top` (`Z +2.05 mm`) flush at `Y 182.60` with full solid floor stock ahead of all three aft M5 counterbores. All four surfaces meet along continuous miter valleys with no vertical cliffs, draining into one `14 × 22 mm` (`R4`) central-aisle sump pocket (`Z −3.18 mm`, retaining `2.82 mm` solid PET-GF15 floor above `Z −6.00 mm`, `0.80 mm` rim at `Z −2.38 mm`). Every perimeter wall, front corner pillar, core stop, condenser mount/cradle, and `Ø12 mm` compressor post remains seamlessly rooted into the floor slab.
- **Monolithic buttressed PET-GF15 leak-stick piers:** two mirror-symmetric, 100%-solid-infill piers rising directly from the sump and basin floor (`Z −3.18..+24.00`) along both vertical edges of the [front-bay sump leak stick (`HSM-0589`)](../../../pcb/leak-stick/README.md) (`Y 80.40..96.40`, FR4 seated at `X 38.45..39.25`). Each pier combines a `6.00 mm` full-height solid backing, a `15.00 mm` sloped longitudinal fin ramping down onto the basin floor (`Y 59.25` fore / `117.55` aft), and `45°` lower lateral buttress wings widening to `X 31.40..44.60` (`13.20 mm` footprint below the compressor drum and condenser clearance envelope, pulled back `0.75 mm` clear of the sump `R4` corners). The vertical channel keeps a `1.10 × 16.30 mm` (`0.15 mm` slip) slot, a `13.70 mm` open comb drainage window (`Y 81.55..95.25`), `0.30 mm` bottom end-stop ledges at `Z −2.88 mm`, a `45°` mitered top lead-in hopper, and zero penetrations through the sump floor.

## Closing and final access

The [mechanical procedure](/hardware/assembly/enclosure-mechanical.md) names the
carrying pieces, preparation and cross-quadrant handoffs. Back-top carries its
PSU, relays, meter, V-A/V-K and fitted plumbing while the core carries the PCB,
pump and V-B. The motion records state the actual tested groups and clearances;
they do not establish flexible tube handling or physical assembly force.

Keep the drop-in funnel frame separate during final cross-quadrant connections.
Lift the silicone and remove the frame's recessed screws to reopen that
aperture. Its drain cradle snaps into the frame's original 3 mm web. The plug,
stub, elbow and cradle travel with the frame; disconnect the V-B feed before
lifting it. Disconnect and support crossing connections before reversing the
enclosure slides.

## Cold-core grips

The equipment lid’s crown sits at appliance Z253.4 mm. Ten M5 × 100 screws
fasten the flat-bottom shell to the enclosure. Seven pass upwards through
back-bottom and three through front-bottom. Each head sits in a printed
counterbore. Remove the three front screws before sliding front-bottom away.
[Floor and fastening dimensions](../../../cold-core-layout/pour-and-floor-fit.json)

The following four enclosure features locate the core as the quadrants close.
The pour rails used at the bench come off before enclosure assembly.
The [seam fit review](y-seam-fit-review.json) records the locating surfaces
on the print revision identified in that review.

- **Front corner blocks** (`_core_stops`, on `enclosure-front-bottom`). A block in each front
  corner of the slab, across — the ±X wall inboard to one corner round
  past the tangent — and off the slab. **The pocket in it is the core's
  own rounded plan outline offset by 0.25 mm**: a Ø
  bore on the round's own axis outboard of the tangent, and the core's own flat front face
  inboard of it. So the block bears flat where the core is flat and round where it is round —
  the flat bounds forward travel and the round bounds sideways travel and yaw after the
  modeled allowance is taken up. The web ahead of that outline is at every point of it,
  including the tangent, where a bore alone leaves it thinnest. Underside on the slab, outboard
  face on the wall: a corner bracket in one piece with both faces it stands on, the card slot's
  own form.
- **Aft brackets** (`_core_holds`, on `enclosure-back-top`). A right trapezoid in section,
  wide on the west and 9 mm on the east: the bearing face along the cap from
  forward of the core's aft face back to the wall, a leg up that wall in
  the `rear_seam_clear` band, and one straight from the head of the leg down to the foot's tip,
  over the bracket's foot plane. The whole bracket profile stands
  0.25 mm above the core's cap crown, putting the cap-facing foot at Z253.65.
  This face prints upward with back-top inverted and adds no supported-face allowance.
  The straight web carries the flange. The west bracket occupies X−43.6..−37.5;
  the east bracket occupies X6.55..15.55, ending on the wet-field recess boundary.
  Both retain their complete 40 mm wall legs and the Z253.65 bearing plane.
  The populated back column slides over the core before the final flexible
  handoffs are connected. Printed fit and restraint strength remain unqualified.
  The [native hold reading](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/printed-parts/enclosure/enclosure/core-hold-review/native.json) binds the complete east profile,
  wall root and cap gap to the current export, and preserves the west hold exactly.
  The [current slice](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/printed-parts/enclosure/enclosure/core-hold-review/slice.json) binds its print preparation.

The whole core pocket follows that same rounded plan with 0.25 mm around it,
from the floor to Z253.65 above its cap crown. The 8.05 mm floor under it reaches Z2.05 on both quadrants. The shell underside is at Z2.40 in the sliding position. Seven rear and three front M5 × 100 screws enter through printed exterior counterbores. The floor, front blocks, rear seam band and cap brackets bound
the nominal core envelope in all directions with the modeled allowance at their mating faces.
The [core-stop native review](../pump-dock/core-stop-native-review.json) records the
lower quadrants' bearing faces, supporting webs and pairwise closure against its
bound Box and native pieces. It establishes nominal geometry, with no physical load qualification.

**The core enters from ahead, and only from ahead.** The back column closes empty — its
+Y wall cannot pass over a seated core — so the core rides in through the open Y-seam
mouth, aft over the slab to its seat, the crown sliding under the brackets' eased feet. The front assembly then slides aft onto it and
the corner blocks' pockets close around the front face with the same 0.25 mm allowance.

**The front blocks need no support**: they print floor-down with no overhang in them.
The aft brackets print with back-top ceiling-down. Each cap-facing flat looks print-up;
the gusset face grows from the rear wall at more than 45° to the bed.
The production preparation retains Tree(auto)/Default.

## The reeded skin

The standing walls' flat show faces are **fluted** — half-round grooves
 across and deep, with the profile from
`reeding` in [`scalars.json`](/tools/hsm/shared-data/catalog/scalars.json). The four R12 standing corners are smooth through their full
90° turn, at the same outer envelope as the flute tips. The exterior field adds
up to 1.2 mm of material where a corner groove would otherwise cut inward.

The [native skin construction](solid/skin.rs) cuts the fluted show surface into
its completed solid. The STL and viewer payload derive from that same result.
The fade follows the distance from each show face's openings, pockets and seams.

At every station the field asks the piece whether it has
material AT the nominal plan — by level cut, not by naming features — and takes a distance
transform of the answer. A flank opening, a port chip's seat, the nameplate's pocket, the bay's
own mouth, the seam a piece simply ends on, the bed, the rounded top and display surround are
one fact to it, and every one of them gets the same ramp over.
The rounded plan stations are kept plain; the same distance field fades the
adjacent straight-wall grooves into them. The structural solid defines the
internal seats, joints and complete outer corner envelope.

A rim that runs WITH the flutes is not one of them: a groove ending along its own length has
nothing to stop. The Y seam is one, and so is every jamb.

**The field closes on itself.** nominal stations go round
 of plan, struck by arc length from a datum on the front
wall's centreline. The phase continues across each smooth
corner turn. No station restarts the array and no two arrays meet anywhere. The pitch is what that count lands
on, against the coupon's. The **Y seam** — the
one straight line running the full height of both side walls — lands
off a groove's centre, in the shadow that is already there rather than on a land.
**`flute-closes`** holds the pitch to the coupon's.

The datum is a groove centre on **x = 0**, the plane the whole machine is struck about,
so the field is symmetric in x whatever its pitch. Front-top carries the continuous
front and side skins across the pump-mount height; its exterior field follows that same
closed plan without a cartridge joint.

The pump pockets, lower retainer, skirt lands, tube passages and wire passages are functional
interior surfaces. They stay plain. `flute_rails` supplies the exterior plan only; the
integral upper mount and its broad stock do not create an indoor decorative field.

**Nothing may relieve into the outermost of a fluted face.** The exterior
profile ([print-log.md](print-log.md)) lays two wall loops a side at 0.42 and 0.45, so one
`wall` is 1.74 mm of solid perimeter and a groove floor still has all four of them, with 0.06 mm
to spare. Take more out of the far side and the two pairs of loops meet: the slicer stops laying
four walls, and the change in what it lays under the groove reads THROUGH to the show face as a
mark you can find with a fingertip. What a groove leaves is, and
**`flute-backed`** reads every stated section on a fluted face against the rule — with two of
them computed rather than typed, because the survey that measured this found them and the file
had not stated them: the measured backing below the front curve, and
`east_boss_bore_end` for an insert bore behind a corner round, where the turn carries the
surface inboard of the plane the bore was struck on.

**It is free to print.** Every groove runs down the build axis, so its own side surfaces are
drawn by the nozzle in XY, carry no layer quantisation at all, and hang over nothing. The ramps
are `flute_depth` of relief over `flute_rise` of height — off the wall at the
smoothstep's steepest, against the 45° every relief on this box is struck at.

## The condenser's vents

**The vent is the flutes, pierced.** The condenser's fan draws through one flank of the block
and blows out the other, and both flanks of the box already carry the reeded field — so a slot
 across is struck down the FLOOR of every groove standing over the finstack,
on the field's own centres, clean through the a bottom piece's lipped flank
carries. Both jambs run WITH the flute and the groove carries on past both ends of the slot at
full depth, so nothing crosses a flute anywhere here and no edge it makes is one the skin stops
on. Off-normal the wall reads as unbroken reeding; head-on it is a grille.

**The mullion is the governing number, not the section behind the groove.** A slot takes its
width out of the pitch, and what is left between two of them is at
 centres — against the of loops the exterior
profile lays (2 × 0.42 outer + 2 × 0.45 inner, [print-log.md](print-log.md)), which leaves
 and ceilings a slot down every groove at. The
two figures move OPPOSITE ways: the jamb stands half a slot off the groove's centre, out on the
half-ellipse where the groove is shallower, so the flank behind a jamb is
 rather than the 4.8 under the groove's own floor — a wider slot never
thins the wall and only ever thins the mullion.
The coupon at `c65c1a51e` printed this scheme beside the ceiling slot and a full-groove-width slot
down alternate grooves, on a section of this same flank at this same pitch.

**Every groove, and the stations are the field's own.** `vent_grooves` walks `flute_centres` and
asks `plan_at` where each one landed, so a slot is struck at a groove centre by construction and
the vent follows the field if `flute_count` is ever retuned — there is no Y station typed
anywhere in the feature. A groove is in when its whole slot lies inside the block's AIRWAY: the
 between the block's two recesses, which is finstack. The 20 mm at
either end is the sheet the box holds the block by, and the fan draws through neither.
 grooves stand in that window on each flank.

**In height the band is the FAN, not the airway.** What moves air through this wall is the axial
fan bolted to the block's own flank; the finstack either side of it is served by whatever that fan
pushes, and wall opened opposite it is opening on metal. So the band is the placed block brought
in at its base and at its crown —
, a band, the fan's own footprint and nothing wider.
Both insets are read against the block where it stands, so raising the block raises the vent.

**Less whatever the flank carries behind that particular groove.** Nothing is listed: the piece
is asked, groove by groove, what stands ROOTED on its inner face, probing one
 wall inward and keeping that same margin past both jambs and both ends. The
transoms are the opening vocabulary: if a root's margin enters one course, that whole segment
stays solid and fluted rather than becoming a one-off short slit. A single opening marooned past
such a land stays wall too. The MQ-6's two posts stop below the vent band, and its can stands
off the flank face, so nothing of the sensor reaches the vent. All
 realized intake openings are the full segment;
 have a different height.

** transom bands cross that vent, and they are why it prints.** A mullion is
 across. Pierced clean over the whole band it would stand
 — a picket that tall with nothing tying its top to anything. The brace
is **not** a bar between two mullions, and nothing stands at 45° across a groove: at
 heights — — the wall is simply **not
pierced**, so every mullion and both jambs run into one plate of full section
 tall. Nothing bridges and nothing grows out of a tower. What is left is
 slot segments of apiece, and the four of them plus the
three transoms close exactly on the band — `vent_transoms` divides the band rather than listing
stations, so the layout stays symmetric about its own mid-height whichever of the three figures
moves.

**The groove runs through a transom unbroken.** Only the piercing stops. The field is struck on
the flank's whole plan, so a transom is invisible off-normal and the reeding reads continuous down
the wall — head-on it is a grille in four courses. Both ends of every one of those
 segments are closed by a 45° hip, the angle every relief on this box rises at:
each hip sits down inside the groove's own shadow, the sill only takes material away as the print
climbs, and the ceiling closes at exactly the angle the box supports nothing steeper than.

| | slots | openings | thinnest mullion | tallest opening | free area |
|---|---|---|---|---|---|
| −X intake | | | | | |
| +X exhaust | | | | | |

Both read off the built piece at the flank's mid-section, over the fan's own band. A pierced field
is open where every slot runs; the readings above are what the band came
out at with the transoms, the hips and the intake's rail in it. The tallest opening on either flank is on a
 mullion, which is.

**The air path is the donor's.** The condenser, its fan and shroud, and the compressor beside
them stand in the donor ice maker's own arrangement
([`reference/ice-maker/`](/hardware/reference/ice-maker/README.md)), and these flanks are
pierced more openly than the donor's grilles. The compressor in the pack is a clearance
envelope: [`compressor.step`](/hardware/reference/compressor/README.md) runs the shell's
calipered section straight through its full height, so the gap that envelope leaves at the
condenser's intake face is packing room, not the air passage. The heat the loop
rejects, ~240 W at worst, and the 40 mm side gap that keeps the cabinet from being the
restriction are in [`install-envelope.md`](/marketing/install-envelope.md); the cabinet with
its doors shut is in the [enclosure README](/hardware/printed-parts/enclosure/README.md).

## Mating clearances

[The native fit catalog](/tools/hsm/catalog/src/lib.rs) supplies the per-face allowances
for PET-GF parts mating with other PET-GF parts in the enclosure:

| Mating surface | CAD clearance |
|---|---:|
| Static | 0.15 mm |
| Sliding | 0.25 mm |
| Static with retained bridge strands | 0.40 mm |
| Static with retained bridge strands on both mating faces | 0.65 mm |
| Sliding with retained bridge strands on one face | 0.50 mm |
| Sliding with retained bridge strands on both opposing faces | 0.75 mm |

The modeled gaps reserve room for rough or oozed printed material, including at
seating and clamping faces. Each supported overhang contributes one bridge allowance
in its print direction, applied to that face or its mate. Both Z-seams' broad
seating shoulders have 0.25 mm running clearance. Front-top's mating face is bedded;
the rear pair's mating faces look print-up. Neither broad shoulder adds an overhang
allowance. The separate front catch has one supported
face and uses 0.50 mm; the rear catch has two and uses 0.75 mm.
Y-normal closure faces approach head-on and use 0.15 mm static clearance. The existing
0.25 mm rail-end gaps remain a local conservative fit.
Sliding covers constrained motion that needs to move easily, including short
spring-driven engagement. The [low-force rule](../clearance-audit.md) adds a working
0.50 mm only to an identified gap requiring low actuation force. The accepted tee-carrier
trial records 1.00 mm above and 0.25 mm below for its identified article; the flat-wing nameplate uses static fits.
A bore receives twice the base per-face allowance in its diameter; only its supported crown
receives the extra 0.25 mm. Where a pocket's enclosing wall is 3 mm thick, its outer stock
moves with the pocket or the mating part retreats. Printed bearing, locating, seating
and clamping faces require the same applicable allowances; a datum does not waive them.
This enclosure pass covers the PET-GF-to-PET-GF interfaces in its stated scope.
Rigid-part fits elsewhere remain subject to the same printed-face allowances and are
unresolved by this pass. Compliant gaskets and seals use their specified installed squeeze
in the compression direction. Screw-head floors retain their nominal source planes and
are outside this pass's fit assessment.
Heat-set pilots follow the manufacturer's installation dimensions.
Finger openings, flexible-tube routing and vibration-isolation spaces have their own envelopes.

[`petgf.3mf`](https://homesodamachine.com/print-archive/e7f2f1c9e55e5bcf29c4533b92afc3b21c22e805/petgf.3mf) owns Support D's contact and interface recipe.
Prepared projects inherit it; the native archive owns the emitted contact planes.
The requested vertical gap does not describe a uniform clearance around an incline.

`petgf.3mf` uses `auto_brim`. Enclosure projects retain that automatic setting by default;
individual prepared plates record their brim setting in their own folder under
[`prints/`](prints/). Tooling projects may specify a brim.

## Support-removal strategy

Enclosure parts and receiver test coupons use the tree support settings from
`../../petgf.3mf` in each part's production print orientation. The screw-mounted
nameplate prints with its flat back on the bed and its screw seats facing upward.

Use Tree (auto) for accessible exterior features. Supports inside enclosed cavities
must be branching trees; normal rectangular supports are not removable there. The rear
enclosure, front pump cavities and lower pump retainer select Tree Slim. Inspect
the actual branches and removal openings in the emitted native slice. A smaller
footprint or an open-looking lane alone does not establish easy cleanup.

Back-top prints ceiling-down with its rear flutes clear of the bed. Manual Tree
Slim carries the exposed joint ends and valve seat. The two 45° rear funnel-frame
seats grow from the flanks. Press each rear insert in from above the open roof pocket, square to its seat.
The fill tube seat's free upper wing prints on breakaway strips rooted on its
corbelled lower wing. The cable hooks' beak lands overhang too little
to need support, as front-bottom's same hooks print without it. The first model courses on the tube-seat and relay-boss arcs
have dense interface or adjacent deposited stock throughout the sampled contact
areas. The native layers retain that local backing. Joint targets follow the
raked ends and counterbore roofs above the bed chamfer.

The nameplate receiver's rounded crown and lower mouth edge grow from the
rear wall on corbels. The lower rear edge of the nameplate follows the mouth
slope. One continuous floating hollow rail strand covers each bearing span from its stop to its rear end,
breaking only at the vent's open passage, floating `0.30 mm` above the cavity floor clear of the alignment groove and `0.24 mm` below the bearing roof so the whole span pulls out inward through the open sliding lane in one piece. The
native slice review confirms the strand air gaps, bed border and clear fitted
interiors. The rear funnel screw passages and insert bores stay open. The
power inlet's blind pilots bridge inside its supported flange pocket and cord passage.
Each of the six WAGO pockets carries its roof on a single removable tree. The
tree starts on that pocket’s floor and can be reached through its connector mouth.
The [production print plan](prints/2026-11-30-back-top-single-strand-rails-mark1/print-plan.json)
binds those results to the exact enclosure mesh and toolpaths. Physical cleanup
and fit of this prepared plate await its first print.

The four rear receivers and the carbonator pump use the
[shared fitted spring and cheek](numbers/equipment_snap.rs). Check seating
against the installed hardware. Each rear catch has a solid retaining face. The pilot on each spring foot
guides the cover into the pair of cheeks. On the fitted water regulator the
curved saddle meets the body before the feet reach their stops. The Pisco
wings clear the rear corner column as the cap tips into position.
[Measured rear cap fits](../rear-equipment-caps/production-fit.json)

The ASSE, Pisco and water-regulator catches grow in the ceiling-down orientation.
A common ceiling recess over the ASSE and Pisco runs between the flanks and
flush to the rear wall, whose panel relief runs from the rim up to it at the
face of the core's pocket, and it runs round the connector wells' row on the
west flank. The bulkhead nuts and the Pisco's shoulder seat on that relief's face. The receivers, both rear corner
columns, the power-supply bosses and the inlet tunnel are rooted in that
recessed ceiling. The receivers have plain end walls around the fitted
passages and wing catches. The Pisco body retains its fitted span.

The meter’s upper catch ends at the Pisco receiver’s fore wall. Both
sideways channels return to the flank on bevels. The aft boss-channel crown
grows from a permanent 45° slope with a taper at the upper spring’s end.
The Pisco clears the shoulder as it tips in. On the meter, removable interfaces
back the upper guide and retaining return, the shelf behind the long cheek,
the fore shoulder, the boss and screw-head ledges, and the wire chamber roof.
They are accessible through the west side before the meter is installed.
[Supported receiver trial](../../../print-tests/equipment-snap-pairs/parts/supported-meter/fit-check.json)

Preserve the
[approved](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/print-tests/pointed-snaps/physical-result/physical-result.json)
component seats and the spring walls and roots. Component bearing profiles and
spring walls retain their fitted geometry. Receiver coupons retain this
production layer direction; ordinary layers apply except where a specific show
round requires a fine band. The
[corner fit print](../../../print-tests/rear-equipment-corner/README.md) retains
the complete receivers and enclosure roof in the production layer direction.
Native construction emits the exclusions beside the STL, bound to its digest;
preparation carries them through orientation and placement as blockers and
painted surfaces. The covered bulkhead bores and horizontal valve sockets use
teardrop roofs pointing in the build direction; build-axis valve sockets remain
circular and open. The PRV cap has a rooted chamfer and end-wall backing, and
its short mouth lip bridges between the side walls. The native review reads
support beads inside these named regions, including ordinary support paths
without interface labels.

A production-profile slice reports the connected support bodies which reach the model and their
separate interface islands. One body can reach several distinct contact regions. Two further
readings are recorded per body: its build-up, the vertical distance from its own base to its
first model interface, and its root, the print bed or model material.

Connected bodies and interface islands describe the support topology. Apply the physical
result for the corresponding geometry: Derek confirms that short tree supports rooted
inside the rail cavity are easy to remove. Rectangular normal supports and tall trees
starting below that cavity do not share that acceptance. Keep the saved Bambu tree style,
allow roots on model material, and inspect the actual rail-tree bases in the native slice.

The [front rail support reading](front-rail-support-review.json) binds the current
meshes to their prepared native projects and measured roots. The front-bottom recipe
keeps its rail trees inside their cavities; front-top's gabled rail roofs print without
support contacts.

Back-bottom uses the same `Tree (auto)` / `default` rail cavity recipe (`tree_support_branch_angle: 15`) so all three rail spans (east, west fore, and west aft) root on their own cavity floors with cleanly separated pegs under one continuous single-strand interface ribbon, keeping the PRV vent passage clear. Its local handhold
requests produce dense support under the flat seam lips and tree tips under the
rounded mouths. The handhold interiors use their integral corbels.

The rail support's root and removal lane both matter. Keep its branches inside the cavity
above their local floor, with the sliding lane open until cleanup is complete. The Z-seam catches
retain their flat sliding bearings and local solid stock. Their supports must
remain reachable through the open sliding lanes. Localized bridge and foundation
cooling follows the newly supported bearing courses. The
[full rear enclosure result](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/enclosure/enclosure/prints/2026-11-05-back-top-smooth-corners-mark2/physical-result.json)
records removable rail supports with a loose underside and glossy later courses,
and inaccessible receiver supports. The
[rear equipment fit trial](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/print-tests/rear-snap-retention/physical-result/physical-result.json)
records easy screwdriver removal of tiny supports in accessible coupons; that
result applies only where the same access remains available in the complete part.
Inspect the complete part rather than applying a coupon's cleanup result where
walls block the tool.

The audit records each support's actual root. Its position, contact and removal
lane determine whether it is accessible in the ceiling-down part.

**Expanding print-down show rounds use an additive chamfer/taper at 0.24 mm.**
The shared [native construction](interface/lib.rs) fills the lower corner
inside its unrounded envelope, with a 0.5 outward/build-rise slope tangent to the
retained circular taper. R6 has a 3.317 mm straight transition and a 2.292 mm initial
inset; each 0.24 mm layer advances at most 0.12 mm on that section. The enclosure applies it to
roof side edges. Handhold lifting roofs use their continuous planar corbels and the shared
ordinary layer schedule. Mating planes keep their required dimensions.

Use a 0.20 mm first bed layer, six walls locally through the expanding band,
and the saved wall-first order, speeds and 15% overlap. Keep support contacts off
those transitions. **Inward/top show rounds retain 0.08 mm**. The
[carrier physical record](https://github.com/derekbreden/homesodamachine/blob/a5e21ae84af9e907ee83d64db26d29ae19bc407f/hardware/printed-parts/enclosure/tee-carrier/physical-acceptance.json) includes its
complete top R6 and qualifies the chamfer/taper's surface on that article; sliding fit and the other parts' physical
surfaces remain separate checks. Each fresh slice must verify first/second-layer
bead overlap and absence of support contacts on the show transitions, including
short support bodies without an interface label.

Printed working faces meet the clearance, supported-surface and stock requirements.
A seating or bearing role does not waive them. The face keeps its required working
shape. Accessible trees or anchored bridge paths carry it in the print.
The C14 inlet's flange pocket keeps its floor, because that floor is what the receptacle lands
on; the Z-seam catches are broad square planes because they bear against lift along the
complete rails; a corner stack's knuckles keep their square bearing
faces; a pump boss lands on a flat shoulder. A corbel carries the material behind one of
those faces. It does not replace the bearing, locating, sliding, sealing, clamping, insertion or
access face with a slope.

The fixed fluid supports use broad roof/wall roots and separate snap caps.
The four DC/sensor junction wells belong to the core lid; the equipment lid's
four upward-facing wells print open and clear for insertion from above. Support removal
access is assessed on each current slice before hardware is installed; accepted
results from a different part or orientation retain their recorded scope.

**A support audit does not authorize a layout or mechanism change.** It does not move a placed
component, shorten a guide, narrow a bearing, reduce retention or alter a working envelope merely
because the other numeric gates still pass. Those are design changes reviewed on their own. If an
independent design change moves a component, the support audit measures the consequence; support
count is never the reason that makes the move valid. Preserve the feature. Where the support
leaves cleanly, take the support: an accessible body is not a debt and is not designed away.
This policy applies to every printable part in the enclosure assembly, not only the four shell
quadrants.

Each piece's retained slice reading is `<piece>.support-audit.json` beside its STL, and it
identifies its model, profile and G-code by digest. The readings are bench references outside
the normal build and publish path.
The `support-audit` program ([`support_audit.rs`](/hardware/printed-parts/cadlib/support_audit.rs))
reads an exported Bambu G-code or sliced archive directly, or refreshes only the mesh in a
temporary copy of the named production project before slicing it:

```sh
git show c8e1a41e96f422781847c5e175d9bbb6cd203b1f:hardware/printed-parts/enclosure/enclosure/enclosure-back-top-petgf.3mf \
  > /tmp/enclosure-back-top-petgf.3mf
tools/hsm/target/release/support-audit \
  --piece enclosure-back-top --slice-current \
  --model hardware/printed-parts/enclosure/enclosure/enclosure-back-top.stl \
  --profile /tmp/enclosure-back-top-petgf.3mf \
  --profile-label git:c8e1a41e96f422781847c5e175d9bbb6cd203b1f:hardware/printed-parts/enclosure/enclosure/enclosure-back-top-petgf.3mf \
  --json-out hardware/printed-parts/enclosure/enclosure/enclosure-back-top.support-audit.json
```

The result carries the model, profile and derived G-code hashes, the slicer's support settings,
all interface islands and both plate and CAD coordinates.

**Retained native slice evidence is bound to its identified geometry.** The following
readings describe the four quadrants and separate pump cradle/cap listed by their archived
STL digests. They do not qualify the integral pump mount, revised front-top or underside
retainer. Current native print preparation and review are recorded beside the
[pump-mount review](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/printed-parts/enclosure/enclosure/pump-mount-review/README.md).
The current integral-mount front-top is STEP `6120cf94…`, paired with retainer
`bd394956…`. The native assembly record binds these exact parts separately from
its original complete-path inputs and identifies the M5-joint review for the
four Y-seam hosts. Pump, valve, glass-seat, wing and cleanout stock keep their
separate native comparisons.

The 3MF snapshots are evidence inputs in Git history: four at
`37c256e01e908581c8a9ea24a6a7a6d31ec4f8a0`, the cap's crown-down project at
`27f4d93c1895365821d06e6b47077fb6d767b2c0`, and back-top's ceiling-down project at
`c8e1a41e96f422781847c5e175d9bbb6cd203b1f`. The retained October 25 Mark1 cap,
front-top and front-bottom slices identify STLs `fa10132c600a`, `317721279647` and
`1a1c2762f71e`, recipe `45c16e8c8517`; the Mark2 back-bottom slice identifies
STL `a967b77ebfbc`.

| identified piece | bodies | interface islands | root | shortest build-up |
|---|---|---|---|---|
| `enclosure-pump-cap` | 2 | 2 | bed | 14.16 mm |
| `enclosure-back-bottom` | 4 | 12 | 3 bed, 1 model | 8.16 mm |
| `enclosure-front-bottom` | 4 | 4 | 2 bed, 2 model | 7.92 mm |
| `enclosure-back-top` | 13 | 35 | 2 bed, 11 model | 1.44 mm |
| `enclosure-front-top` | 2 | 6 | bed | 96.95 mm |

These counts establish no cleanup effort. The identified cradle has no supports; the cap's
two bodies leave through its bed-facing screw-counterbore mouths. The identified front-top
slice has one bed-rooted body at its lintel/display region and one at its east WAGO pockets,
with the recorded empty-bay removal routes. Those geometries retain that specific scope.
Four bed-rooted bodies carry the handhold ceilings, one per flank on each bottom piece,
each with 34.08 mm of build-up, and each comes out through the open bottom. On back-bottom
the edge fins split each ceiling's contact into several islands, and the same two bodies also
stand in the M5 head counterbores above the handholds at Z39.8–40.3, 45.6 mm up; each is
walled by its bore and leaves downward through the counterbore's mouth and the handhold. The other bottom-quadrant supports carry one feature
standing on all four flanks: the **Z seam's slide-head catch**, the joint's one down-looking flat and the
whole of its bearing against lift. Back-bottom's west catch reaches the bed from outside its
flank through the 12 mm PRV passage that crosses it — the same opening that splits that catch
into two interface islands. The other three have no lane to the bed and root on the arm's own 45°
under-flare below the catch they carry: 7.92 mm for front-bottom's pair and 8.16 mm
for back-bottom's east catch. These are the material-rooted bodies on the two bottoms, and the
reading says nothing about what they cost: the groove under a catch is open air from the arm's
sliding face out past the exterior plane, so each of the four stands on the outside of its flank
with a face exposed down the whole run. Front-bottom's pair is printed and pulled — the easiest
support on the piece, off cleanly in one piece, reachable without going near the cavity.

Back-top's [support-removal packet](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/printed-parts/enclosure/enclosure/support-removal-review/README.md) binds the native
paths to their source geometry and printer recipe. It reads the receiver interiors,
covered bores, valve sockets and vent passage, together with the support bodies and
their contact islands. Release exposed contacts and remove branches before installing
hardware. Native access establishes geometric lanes; physical cleanup effort and
finish remain observations of the print.
Back-bottom's two slide-head bodies carry the broad flat undersides: the west run from the bed through the PRV passage and the east from the arm's under-flare 8.16 mm below.

## Print orientation + corner relief

The bottom pieces print floor-down and front-top prints mouth-down on its seam rim.
Back-top prints ceiling-down, with its rear flutes clear of the bed. The native
preparation owns this manufacturing pose, and receiver coupons retain its layer direction. Construction retains the piece's own
Z sign for its roof, foot and relief geometry (`enclosure.print_up`).
The mounting forms are described in [Support-removal strategy](#support-removal-strategy).
The anti-warp relief goes on the arrises
that run along the box's Z axis: the box's **standing verticals**, rounded to match the foam
shell's 12 mm outer radius — concentric inner one wall in, so the wall is
preserved.

A quadrant owns only **two** of those four. Its other two "corners" are the
Y-seam — a telescoping mating face, with no exterior arris there to relieve
(the side walls run straight through the seam). So the front pieces round the
front-left and front-right verticals, the back pieces the back-left and
back-right, and **every seam edge stays 90°**. Assembled, all four verticals
read as relieved, each sourced from a different quadrant. Of the horizontal
front-to-back arrises, side-wall↔floor is square and side-wall↔ceiling is the top's
rounded side edge (`SIDE_RADIUS` in [`interface/swept.rs`](interface/swept.rs)).

The display facet raises no fifth standing vertical: running wall to wall, it ends
on the ±X exterior walls and runs out into their own rounds.

Inside those verticals stand the **columns**, and each one is that relief
**mirrored** — congruent, which is what fixes it. The relief outside is a **quarter turn**
of; a mirror is congruent or it is not a mirror, so the column's face is
a quarter turn of the same radius — the **same arc and the same length**. The only place such
a turn fits inside the cavity with its ends on the two inner faces is swung from the corner
they meet at, and that is the whole construction: one radius, one centre.

It lands on each face at 90°, so a standing vertical presents **two sharp corners** opposite
each other, along each inner face, with the arc between them. The
section stands out of the cove at the corner's diagonal.

**The corner behind it is solid.** The face is the column's only free surface — a second arc
back there would leave a through slot the column's whole height — so the column is everything
within the radius and the wall keeps the rest. The cove the wall had turned stops being a
surface at all: what the room meets at a standing vertical is **one arc, congruent with the
one it meets outside**. All four verticals carry one (`enclosure.column_corners`), so each
quadrant prints the two its own two exterior arrises stand behind.

A wall's inner face is **flat only past that landing**, so anything ROOTED on it answers to
`enclosure.wall_flat_from_corner` rather than to the relief's own tangent. The C14 tunnel
follows `c14_station_x`.

**Front-top owns the complete front exterior and the upper pump mount.** The central
opening is underneath, between the continuous front skin and tee wall. The plain lower
retainers secure the pumps after they enter motor-first. Their outer form is
rectangular, with a broad flange-bearing lip and local screw seats.
Above the fitted upper half the surrounding stock continues to the existing enclosure roof.

A column is the cavity's own shape (`enclosure._cavity`), not a feature bolted into
it, so everything held inside the cavity meets one the way it meets a wall: the
Z-seam lip wraps its face and telescopes on it, a seam block is clipped by it, and
anything standing inside its footprint is **absorbed** — the boss becomes the column's
own material and keeps only its bore.

Where what stands there is a **body** rather than a boss, the column is the one that gives:
`_dims` measures every placed body against every column and hands `build_piece` a pocket per
lump one actually reaches into (`Box.column_reliefs`), cut last of all and clipped to the
pillar so it can never take the wall behind it or the boss beside it. A column is a
print-corner feature — what it buys is a fat vertical on the bed, and it buys that over the
height it does have; a body hung on a wall has already answered to the boss that holds it and
to whatever the pack packed it against. `main()` prints every relief, so a hollowed column is
never silent. The condenser's flanges relieve the front-east column:

- **X+/Y-** — the condenser's two sheet flanges, at z 8.0–10.4 and 144.6–147.0. The pocket
  shares material with the cradle groove. Its ceiling keeps the column's two 45° walks through
  that overlap, while the groove roof rises toward its insertion mouth; the rail's east end and
  the lens print as one body without restoring a flat roof over the pocket.

What a column cannot absorb is a seam station:
the lens runs along the wall to its cusp and would be a leaf-shaped hole through a socket
collar's root, so a station landing there stands one collar radius clear of that cusp
instead and the collar comes out whole — the front column's front-wall station
(`enclosure._z_front_station_y`) and the back column's rear-wall one
(`enclosure._z_back_station_y`), which are the two seam ends that sit in a standing corner.

The rest of the seam furniture follows the orientation rule: the Z seams' rails run
the straight flanks only — a slide neither turns a corner nor stands where a corner's
own skin sweeps — and the deep channel that lets the bay floor and the posts pass the
rails is the one mark the slide leaves inside a standing corner. The Y-seam lip sits
mid-wall where there is no vertical arris, so it stays square.

The Y-seam lip is the one joint the orientation costs something. Front-top's ceiling
tongue juts one overlap past the body into the space the back piece's ceiling
occupies — a cantilever that cannot be buttressed without colliding with the back
piece, and so wants print support. The floor does not share that cost: its tongue
runs aft at the slab's full thickness with its underside on the bed and ends square.
The back half's floor starts square from the bed one running fit aft, so the cold-core
bearing plane carries no supported surface. The side-wall
segments, vertical to the bed, are free. Back-top's upper corner blocks grow directly from
the ceiling slab. Their flat lower ends face print-up, and front-top's passages open around
them through the ceiling tongue.

The −X flank is a continuous 9 mm wall in the rear service bay. The ASSE vent connects through a printed TPU sleeve directly to the white 4 mm LLDPE return, which follows two R25 bends to the middle-row DRAIN bulkhead. [ASSE drain assembly](/hardware/assembly/asse-drain.md) gives the tube and fitting sequence.

The ASSE and regulator saddles join the fixed roof, with their bodies removed
while supports are cleared. Their circular bearing faces retain their functional
geometry. Use the shared Tree(auto)/Default policy and inspect the current slice;
no physical cleanup result for an older anchor transfers to these supports.

The **pump-loading opening** reaches the underside of loose front-top. It removes the
central floor under the prepared unit while keeping the continuous front skin, both flanks
and the tee wall's supporting end regions. Each pump enters through its loading well and is secured by its own flange retainer before chassis closure.

The **tee wall** grows from the seam region into the continuous upper stock. Each branch
bore and collet opening has a teardropped roof. Flexible pump stubs feed through the
closed bores during loading. The bore-face lands
locate the fixed tee barrels. The shared rear wire passage has a diamond roof forward of
the bulkhead; its motor rooms close with 36° conical roofs. The cross passage has one level
floor and a 45° roof. The display receiver carries the glass seat, PCB opening and blind side-screw pilots. The exact native slice supplies the support/contact reading for those
functional faces; no earlier slice establishes cleanup of this geometry.

The rear fluid bores retain their circular hardware envelopes inside teardrop
roofs. Their covered interiors and the mains inlet's blind insert pilots remain
free of supports in the ceiling-down rear-quadrant print; the inlet's internal
flange pocket and cord passage take removable support through their open sides.
The inlet's broad stock joins the west flank and ceiling;
its rim bears on the pocket floor and its screws enter from inside. Exterior
trees remain on accessible surfaces outside the native exclusions.

The **PRV chase's closed roof leans from the −X wall too**. Where its open exterior groove
becomes the closed fall, the groove's roof is level across the
 show-skin section: it looks print-up on back-top and meets the show
face square. The closed passage's roof is one X plane
from its liner inside the flank through the wall and out to the cold-core lip, and the lip
keeps of solid land below the square mouth. The lip ends
at X−90.75, 0.25 mm outboard of the core's X−90.5 flank. Back-top's share of the rib
stands square on the seam rim, which looks print-up on that piece. Its exterior crown is flat
at the lip's height across the to the grown flank, with the complete
first printed section carried by removable tree support. The inner passage roof keeps its
45° plane. The mouth's floor is a `vent_channel_w` bridge
between the passage's two jambs. The exterior groove edge, the square passage and the back
slide's opening remain on their own datums.

## Fixed fluid supports

Back-top carries the ASSE chain, the Pisco gas regulator, the flow meter and the water
regulator in integral snap receivers on its ceiling and east wall
([`back-top/supports.rs`](back-top/supports.rs)). Each body seats in its receiver and a
[snap cap](../rear-equipment-caps/README.md) closes over it. Main component
placements, actual fitting engagement, insulated routes and support loads retain
the scope stated in the [arrangement](/hardware/manifold-layout/above-core.md).

The native clearance readings establish geometric separation at the recorded datums; they
do not establish cap retention, printed load capacity or lifetime.

## Integral pump mount

`enclosure-front-top` carries independent motor-first loading wells in continuous stock
from its seam to the display housing and roof. Each well tapers into the existing fitted
cylindrical motor guide. Narrow keyways clear the motor terminals during insertion. The retained cylindrical surface supports the motor along a straight band and keeps the
pump aligned while local bearings capture its molded flange.

Each pump uses an identical `enclosure-pump-retainer`. The retainer is a solid bar with
a broad flange-bearing lip, local screw seats and an open relief behind the lip for the
head. Socket-head screws enter from the underside and engage regular heat-set inserts in
front-top's local posts. Stock separates the retainers; each recess ends at its pump.
The screw heads seat within the retainer; their bearing floors set engagement in the regular inserts.
The dimensions live in [retainer-numbers](retainer-numbers/lib.rs).

The [scan-derived pump](../../../reference/kamoer-kphm400/scan-review.md) supplies the
rigid head, flange, adapter, motor and outlet geometry. Its identified motor-side scan
artifact is replaced by the independently fitted barrel surface. The motor guide keeps
the bore size with the accepted physical fit. The enclosure's outer face and pump poses
remain the production datums.

## Integral routing snaps

Front-top carries the V-H reservoir draw tube on a sloping shelf integral with the pump
bulkhead. The split clip follows the level bend before the tube drops into the valve.
Its jaws open upward with the funnel frame out. The [hand-fit record](https://github.com/derekbreden/homesodamachine/blob/401ad700c560df60f449ee3c1901a6970b1076c4/hardware/print-tests/vh-entry-clip/prints/2026-11-21-mark1/physical-result/physical-result.json)
covers the printed crop of this seat.

Back-top carries the reservoir fill tube in one east-wall seat and has integral
cable hooks for the relay ribbon, DC power pair and V-K lead; front-top hosts the
east fan-pair hook and front-bottom hosts the west J11 ribbon hook. The
[routing source](quadrants/routes.rs) owns their sections and sites. Each wall
cable hook pairs a 4.5 mm outer arm (4.0 mm on `dc1-west-pair` and
`fan-east-pair` to preserve core-pocket and V-G coil clearance) inside its
continuous 45° underside corbel with an analytic `R = seat_depth / 2` semicircular
U-floor coaxial with the seated bottom wire (`vk-positive-east` spans 14 mm along
the lead straight). Every hook and back-top's 8 mm fill-tube C-snap (with its 45°
corbel) carry 100% zig-zag solid infill modifiers through their host flank wall in
[`print-regions.json`](heat-set-review/print-regions.json). The tube seat's lower
jaw has a wall corbel; its free upper jaw and the removable support strips use the
[production print features](enclosure-back-top.print-features.json). The strips
root on the lower jaw and can be reached through the tube mouth.

On `enclosure-front-bottom`, the west-wall MQ-6 gas-sensor card cradle
([`quadrants/floor.rs`](quadrants/floor.rs)) prints at 100% zig-zag solid infill
rooted into the west flank and floor slab, sized to the received Flying-Fish MQ-6
board (`C044` metrology). Its aft pier carries a full-height closed C-channel with
a 1.75 mm grip clearing the offset Ø19 mm sensor collar, six 6.1 mm back pins and
aft 0805 SMD resistors, backed by a 3.0 mm end wall clearing the `J11` riser. Its
fore pier carries a 4.5 mm lower U-slot (`Z3.0..7.5`, 3.0 mm grip) below the
right-angle header shroud and west solder tails and ahead of the `3362P` trimmer
pot, topped by a 5.0 mm fore end-stop wall ending flush at `X−81.65` and `Y38.05`
so the right-angle 4-pin header exits straight forward (`−Y`) without bending pins.

The [routing review](route-snap-review/README.md) describes the print direction,
other tube clips and release access. The [hand-fit record](https://github.com/derekbreden/homesodamachine/blob/f15bb9b4dbab8cd2046ea8e1e8e08d13539381d2/hardware/print-tests/tube-snap-corbel/prints/2026-11-20-mark1-upper-wing-support/physical-result/physical-result.json)
accepts the fill tube's fit in a printed crop of this back-top geometry. Complete
back-top cleanup and support release still need observation on a full print.

## Prepared tubes and underside loading

Each pump carries straight stubs of the machine's black quarter-inch LLDPE in its flexible
BPT ends. The [tube-length gauge](enclosure-pump-tube-setting-jig.stl) prepares the blanks
on the bench. Their final position is set by the actual tees seated on the tee wall before
tightening the pump head's tube clamp. The gauge does not attach to the installed mount.

Install the inserts and thread the bare DC-5 pump end through the common wire passage
with front-top loose. Crimp, ring out and land the Fastons with the motors accessible.
Raise each pump motor-first through its well, guide its flexible stubs through the closed
tee-wall bores, and draw wire slack aft. Fit its retainer and screws from below. The
[internal plumbing procedure](../../../assembly/internal-plumbing.md#3-flavor-manifold-v-a-through-v-j--y-a-y-b-y-c-y-d-y-f-y-g--pumps)
owns the remaining tee, valve and tube assembly order.

## Fixed plumbing behind the mount

Purchased PP0208E tees enter straight from aft over the prepared pump tubes. Each branch
barrel lands on the tee wall's bore face, its extended collet grips the stub, and the O-ring
seals it. Each upper tube joins its fore valve; each lower return uses trimmed stem elbows
and a continuous formed tube to its rear valve. Complete these connections with front-top
loose and the rear valve row absent until the fore groups are seated.

The tee wall is continuous around its teardropped branch bores and collet openings. Flexible
stubs feed through the closed bores during pump loading. Front-bottom's front lip clears
the loading run. Its flank rails run beside the pump wells, and the tee wall's lower feet
retain their chassis interfaces.

## Pump retention, printing and service

The motor guide keeps the pump straight. Broad fixed stops above the flange and the local
retainer below it resist axial movement. The insert posts root in surrounding stock. Their
pockets and the head wells open at the underside; there is no connecting retainer channel.
The loading wells taper toward the motor guide to reduce flat overhang area.

Front-top prints on its seam plane. The retainer prints on its Y end with
local solid infill at the bearing and screw seats. Its short screw openings
bridge across their walls and the head seats print clear.

Service takes place with front-top open, power disconnected and the pump plumbing and
motor leads released. Support the pump, remove its retainer screws and lower it motor-first
out of the guide. Each pump and retainer is independent of the other.

The [accepted holder record](../../../reference/kamoer-kphm400/physical-fit.json) covers
its identified holder. The current flange clamp and tapered loading well require a
physical assembly trial. Geometry and insertion measurements are recorded beside this
revision; they do not establish vibration performance or lifetime.

## The pump lead

DC-5 and SIG-7 use one rear wire passage through the continuous pump/display body. Its
 diamond passage is centred at X0/Z280 and opens through Y99.
Its rear upper half opens straight over the bulkhead lip, leaving no tapered banks.
The pump branches reach their terminal rooms through a cross passage between the two motor
axes. Its level floor at Z274.224 joins the motor rooms and shared outlet beneath a 45° roof.
SIG-7 reaches the open display receiver through one straight-sided corridor containing the
terminal entry, rising link and chimney.

Thread DC-5's bare pump end from aft to the open underside before crimping the Fastons.
Ring out and land the motor pairs while the pumps are loose, with +X serving pump A and
−X serving pump B. Draw slack aft as the prepared pump/retainer unit enters motor-first.
Thread SIG-7 with its display end free and the facet open. Both ribbons stay bare end to end. Complete the central board
connections through the open funnel aperture before the frame goes in. Unplug J13 by its
housing before separating the quadrants.

The [installed wiring model](../../../wiring/installed/) supplies the proposed routes;
its native review records their geometric scope. The
[fixed pump lead review](fixed-pump-lead-review.json) describes only its identified earlier
exports and does not qualify this passage or actual harness dressing.

## Display housing

The machine display sits on its declared inclined plane within the enclosure's
outside dimensions. Its tangent blend into the roof follows the shared swept
profile. The upper edge in [`exterior.json`](exterior.json) follows the display
sides and front lip continuously through the standing columns. Front-top's fine
layers follow the inward upper rounds and the display-to-roof blend.
The print-down roof fill follows the curved display junction at both side edges;
it joins the retained rounds without an exposed horizontal underside.

The flat display bezel uses the enclosure's nominal wall section and the rear
nameplate's rounded-corner and shallow screw-seat style. Side borders carry the
screws with equal insets from the nearest outside edges. Its face seats flush with
the display facet. The [mount dimensions](../display-cover/mount-dimensions.json)
define its glass lap, gasket stack, counterbores, regular inserts and engagement.

Blind insert pilots sit in the broad housing stock beside the glass and PCB.
Install the inserts from the open display face. The flat gasket ring spreads the
light clamp load around the glass border. Start all screws before drawing the
bezel onto its seats.

The display sits off the box's middle toward −X, and the
[status plate](../display-cover/README.md#status-plate) takes the rest of the facet's flat
run, with equal margins at both side edges and between the two. Its seat is the cover's in
form: a flush pocket with blind pilots for the same regular inserts, its screws level with the
cover's. Under the plate's light a bore sets the LED back behind the aperture. A channel from
the bore's foot to the display's PCB pocket carries the LED's leads; its section stands on one
corner in the print frame, so no face of it overhangs flat. The bore and channel share the
sloping lower faces, with no separate flat floor or stopped channel cap at their junction.

The 19 mm housing joins the enclosure sides and the continuous pump-mount stock. That
stock runs to the existing outer roof around the actual display pocket; it has no separate
ceiling over an empty pump-to-display storey. The display backing presents one broad aft
face at Y92.75, 0.25 mm ahead of the funnel frame's flat front. Front-top keeps its complete
9 mm flanks to the roof opening. The receiver pockets and the shared pump/display passages
are the functional cuts in this broad field.

The vertical flutes fade over their existing 5 mm end field as the front and sides
turn into the smooth top curves. The rounded display bezel and funnel rim remain
smooth. Print meshes use a 0.005 mm absolute surface tolerance and 0.05 radian
angular tolerance before the flute field is cut.

The display loom shares the pump lead's rear exit at X0/Z280. Its unbraided
ribbon follows the common display corridor from the module's nominal rear terminal plane
to the shared exit; the rear mouth also carries DC-5's pump ribbon. Keep both runs clear of the
frame seats and closing slides. The [wiring procedure](../../../assembly/wiring.md) owns
termination and dressing, and [The pump lead](#the-pump-lead) gives the bench threading order.

## Funnel opening

The silicone funnel sits in a separate solid PET-GF frame, extended 35 mm aft.
The drain and collar share the center at Y179.19575.
Its brim bearing is Z349 and lower body reaches Z299.9. Two full-width end
corbels stand 30° from vertical. The flange is 196.5 mm wide and lower body
176.5 mm wide; its aft shoulders clear the upper M5 seam blocks.

The frame drops vertically through both upper shell openings. Its two rear
wedges match the sloped seats on this back top. Six M3 × 12 screws engage
RX-M3×5.7 inserts in the shell. The two rear screws pass through the frame’s
angled head troughs, square to their seats. The complete silicone brim retains 3 mm
of bearing stock. Its apron covers the screw wells; lift the silicone for access.

The drain cradle snaps into the frame's lower web and supports the elbow and
standing drain stub. Finish the tubing and PCB connections beneath the open
aperture, then fit the frame, engage the cradle's snap seat and complete the
drain connection. The plug, stub, elbow and cradle travel with the frame;
disconnect the V-B feed before lifting it. The
[drop-in review](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/printed-parts/zone-c/funnel/drop-in-review/native-review.json) records
nominal fastener stacks and sampled motion; the
[funnel source](../../zone-c/funnel/README.md) owns its dimensions and physical
qualification limits.

The upper insert mouth is Z265 and the head seat is Z347. The fully threaded
M5 × 100 retains 9.5 mm of insert engagement and ends at Z247 in a blind pilot
with 2.5 mm nominal tip clearance. The source allows ±0.8 mm of screw length,
leaving at least 1.7 mm beyond the longest tip.

## back-top's ceiling

Back-top prints on its exterior roof face at Z355. The 9 mm slab's ordinary
underside is Z346. Broad pockets over the ASSE and gas fittings retain 3 mm roof;
the water-regulator pocket retains 6 mm. The source data names each pocket's
plan and top plane, and the [back-top hosts](back-top/rear.rs) construct the fixed supports
from the same part frames. The ASSE’s two east-sector seats stand at Y340 and
Y364. Their broad lower plane is Z315.926, above the populated core’s meter
during the back-column ride; the circular bearing retains at least 3.34 mm of
stock beneath its west edge.

Aft of the funnel opening the slab is continuous, with component recesses and
no access panel. The funnel opening and its frame ledges span the front/back
roof seam.

The rear nameplate's plain field stands 2.2 mm beyond the rear wall. Its
complete 3.6 mm backing clears the cold core by 1.09 mm. The named receiver
and disposal lettering are the exterior-stock exceptions to the quadrant
silhouette; the wall and component datums stay fixed.

## Regenerate

    tools/run -- cargo build --release --locked -j 2 --manifest-path tools/hsm/Cargo.toml -p hsm-enclosure-back-top --bin enclosure-back-top
    tools/run -- tools/hsm/target/release/enclosure-back-top

→ back-top's `.step`, `.step.npz`, `.step.mesh` and `.stl`, from the declared Box. Each printed
piece has its own program, named as its files are: `enclosure-front-bottom`,
`enclosure-front-top`, `enclosure-back-bottom`, `enclosure-back-top`, `enclosure-pump-retainer`
and `enclosure-pump-tube-setting-jig`. `enclosure` reads the shown pieces' fine models and writes
`enclosure.step`, the enclosure model, with the pump dock's tees and stem elbows.

Each program is compiled from its own recipe, the numbers it takes and the construction it
shares, all typed Rust:

- [`numbers/`](numbers/): the Box's types, the wall, seam and boss constants in
  [`numbers/shell.rs`](numbers/shell.rs), the catalog, the structure and the rear wall's lands;
- [`retainer-numbers/`](retainer-numbers/) and [`dock-numbers/`](dock-numbers/): the numbers
  front-top and the model take from the retainer and the dock;
- [`quadrants/`](quadrants/): the construction two or more quadrants share, and
  [`front/`](front/), the front half both front pieces are cut from;
- each piece's own recipe: [`front-bottom/`](front-bottom/), [`front-top/`](front-top/),
  [`back-bottom/`](back-bottom/), [`back-top/`](back-top/) and [`retainer/`](retainer/), the jig's
  in its program;
- [`solid/`](solid/): the plan, its evaluator, and the steps every piece's files share.

[`solid/cache.rs`](solid/cache.rs) retains exact intermediate solids under
`.cache/realized/rust-stages`. An entry names its operation, input identities and
compiled geometry implementation. The evaluator loads reusable stages before
constructing their ancestors. Missing or unreadable entries are rebuilt; storage
is bounded and disposable. `HSM_STAGE_CACHE_OFF` requests fresh construction.

The seam band is an authored addition before the openings and joint limits.
Those operations apply to both it and the mechanical body. Back-top retains the
body's completed print surface independently, so a band-only dimension edit
reuses it. Editing [`exterior.json`](exterior.json) needs no recompilation.

The piece payload shows the printed triangles directly. `hsm-publish` grafts
completed piece payloads into the existing enclosure and appliance viewers;
print preparation and slicing consume the exports separately. Optional
`HSM_STAGE_PROFILE` and `HSM_PHASE_PROFILE` paths record requested timing data.
