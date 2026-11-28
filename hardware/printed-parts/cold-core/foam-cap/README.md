# Cold-core top lid and bottom cap

The PET-GF casing has three pieces: the taller shell, a top equipment lid and an
open-topped bottom cap. The complete casing is 253.4 mm high in the appliance frame.
The shell's internal vessel and reservoir datums are independent of its upper rim.

[`numbers/`](numbers/lib.rs) holds the cap's numbers, and [`foam_cap.rs`](foam_cap.rs),
the build step, writes the top lid and bottom cap STEP, full-precision model, print mesh and
viewer payload from them, and `foam-cap.numbers.json` for the whole machine. Assembly
and installation readers use the saved full-precision models.

## Top lid

The uniform 7.4 mm plate spans 282.4 × 180.4 mm. Its flat underside is its print face.
In the appliance it occupies Z246.0–253.4 mm; the shell rim is at Z245.85 mm,
leaving the 0.15 mm printed-face fit allowance. The lid installs with its specified
180° half-turn. Ten recessed M5 × 100 screws engage RX-M5×9.5 inserts in the shell.

The PCB, pump bearing, V-B socket, junction wells and tube/cable retainers belong to
the lid. The PCB uses integral posts with regular M3 inserts and the short screws
seated directly on its mounting pads. Its placement and the lid's flat underside
follow the shared deck dimensions.
Its Ø4 × 7.4 mm blind pilots receive RX-M3×5.7 inserts, retain 3.6 mm backing,
and leave 1 mm beyond the seated screw tip. Install these inserts before mounting
the board. Complete the ten M5 clamps before fitting equipment over their driver paths.

Fluid and sensor passages retain their installed axes. Quarter-inch tubes pass through
Ø7.5 mm lid openings. Both independent 4 mm reservoir air tubes use Ø5.2 mm openings.
Install the straight fill, draw and air tubes through their reservoir grips before
the open-body foam pour. Cured foam locates their short dry spans below the lid;
the dip sections inside the closed reservoirs remain free. The shell mouth remains clear for loading the vessels.

The separate Reservoir B fill guide has a flush rectangular top and a lower
exit over the reservoir's TPU grip. Locate the guide with a removable tube
offcut and keep its approach clear during the pour. Once the lid seats around
the guide, feed the final tube lengthwise through the fore entry and into the
TPU grip. Seal the seating seam with 3M 425, leaving the tube lumen open.
[Cold-core assembly](../../../assembly/cold-core.md#6-open-body-foam-pour)

The guide and its rectangular top grow from the flat print face, with a
self-supporting teardrop channel roof.

The bare G Ganen pump seats in one broad block carved into the lid and uses a
separate upper clip. Its complete rubber feet and legs are removed. Both fixed
rails bear on fitted floors from native X16.75–77.75. The joined stock stops
both rails at each end. One straight 49.62 mm channel is recessed 2.5 mm below
the lid face, leaving a 4.9 mm floor. A single fore plane clears both head lugs. The two rail bearing strips
are 3.419 mm and 3.329 mm wide.
The 54.5 mm cover spans native X20–74.5. Its filled crown has a straight east
shoulder for ASSE clearance. Each 2.0 mm spring grows from a 1.5 mm root blend.
The two broad feet start over the beveled receiver mouths. The inward-curved
springs follow the fixed guides, then catch on the backed 45° shoulders.
The east release pocket opens into Reservoir A's air passage at the aft corner.

With the motor resting on its rail floors, the cover reaches the motor can
after 0.358 mm of downward travel in CAD. The two final print files place the
motor higher on the rail courses. At first contact with both printed bearings,
the estimated hook engagement is 1.27 mm on each side and the feet have 0.28 mm
to the pocket floors. Center the cover between the end walls, press on its rigid
crown and feel both sides engage. [Production motor and cover measurements](pump-snap-fit.json)

Print the equipment lid on [Mark1](prints/2026-11-28-top-loading-wagos-mark1/print-plan.json) or [Mark2](prints/2026-11-28-top-loading-wagos-mark2/print-plan.json). Its motor cover prints on the [Mark2 accessory plate](../../enclosure/rear-equipment-caps/prints/2026-11-26-production-snaps-mark2/print-plan.json). The lid’s ten screw positions match the current HSM-0018 shell. The shell hand-fitted in October has a different pattern. [Hole and insert measurements](prints/2026-11-26-production-snaps-mark1/shell-bolt-pattern.json)

The [pump installation](../../../reference/g-ganen-pump/installation/README.md)
locates the bearing datums, axial stops and removable sliders.

V-B’s four blind post holes use the front-top V69 valve tray’s 36° tangent roof.
Each retains the 6.90 mm round post fit and a 6.20 mm blind depth.
The four 221-413 connectors seat from above in 8.20 × 18.70 mm wells with 3 mm floors.
V12 and ground stand beside V-B. The sensor common sits at the front edge of the lid
and the reed common sits to the rear of the valve on the right. Lift each housing
10 mm to clear its rim. The fixed tube clips can stay in place throughout.
[Installed access measurements](wago-access.json)
The PCB and plumbing poses belong to the [above-core arrangement](../../../manifold-layout/above-core.md).

The [top-lid print recipe](../../enclosure/trial-preparation/pieces.json) uses the PET-GF
tree support process for exterior overhangs and the underside inlet groove.
The valve-post sockets and upward-facing WAGO wells print clear.

The V-B return presses into a curved C2 seat that follows the tube from its
valve-side tangent to its fore-going tangent. A round-bottomed radial slot
splits both lips into independently opening wings. The floor under the tube is
continuous. Derek seated the black return tube in the crop of the complete
bend and its lid footing. “Fit is good.” [Mark 1 fit record and photos](https://github.com/derekbreden/homesodamachine/blob/436ebff8a1b814e7b35ca8ff5585fb9bdd505d8c/hardware/print-tests/vb-return-clip/prints/2026-11-21-mark1/physical-result/physical-result.json).

The V-A feed presses into an upward-opening C2 seat beside the PCB. The seat
follows the end of the feed's bend and continues along the straight tube toward
Y-A. A radial slot separates the wings on each side. The floor supports the
tube across the slot, and the board-side end leaves clearance to the PCB.

The white pump-discharge tube snaps down into a short seat between the check
valve and the water-in passage. Its two free jaws follow the crest of the bend.
The foot and jaws print upright on the lid.

The Reservoir A fore fill/draw clips remain at X50.5/64.0, Y209.75, Z258.5 mm,
with Ø6.35 seats, 2.40 mm spring walls and 8 mm spans. The aft fill/draw clips are the
same seats, each turned along its line's last level turn before the reservoir. The draw
line's stands on the taller root, and the fill line's is filled square against that root
up to its jaw's top, so the pair is one body. That jaw of the fill clip is square along its
whole length and joined to the root over the aft part of it, so it bends little. The clip's
free jaw takes the fit of back-top's east-wall fill seat, which has one fixed jaw: a thinner
jaw, standing further out from the stiff one
([`reservoir_a::aft`](numbers/reservoir_a.rs)). The pair's [hand fit](https://github.com/derekbreden/homesodamachine/blob/62ee60e57a37209f04aed1586ca333b5fc9a9c97/hardware/print-tests/reservoir-a-aft-snaps/prints/2026-11-20-mark1/physical-result/physical-result.json)
is accepted on a printed crop of the lid. The front-going J1/J2 cable bank has ordinary 3 mm
outer/shared walls and 16 mm span. These features print above the lid's flat bed face.
The tube clips' jaws stand side by side at the same print height, with both roots
on the lid. Their openings face away from the lid, so they do not use the
back-top's lower-jaw corbel or upper-jaw support strips.

## Bottom cap

`foam-cap-bottom` is one open-topped part. Its outside face is the flat print face
and the plane the core stands on. Its 2 mm floor, 2.38 mm casing walls and local M5
head pads enclose a 17.85 mm central foam depth beneath the shell's fixed floor.
There is no printed ceiling in the cap. In the appliance its upper rim is Z19.85 mm,
0.15 mm below the shell's Z20 mm base.

Print the cap on its outside floor. Its ten outward-open M5 head pockets use
Normal(auto)/Snug supports with no extra initial support-foot flange. This
part-specific choice keeps the complete native model/support bead envelope
21.02 mm inside the Mark2 bed; automatic tree feet exceed the required 20 mm
border on this wide part. All ten support bodies stay under the head-pocket
ceilings. Remove them outward before fitting hardware or foil. Other casing
pieces retain their own support settings. The native reading establishes
contact locations and removal access; physical release remains article-specific.

Four Ø30 mm pour ports form a 2 × 2 pattern at native X±75/Y±40 mm.
Two Ø6 mm holes vent air. Allocate the measured foam charge across the four local
pour points so each quarter is filled directly. Foam appearing at a vent is not the
fill criterion. Follow the foam's mixing, working-time and cure instructions.

Bolt the cap to the empty shell and mask its dry perimeter and open-sided head
pockets before pouring. Invert the empty casing onto its upper rim, pour through the
underside, let it cure and trim the ports flush. Apply the exterior foil patches and
seam band after cure. Return the casing upright before loading the vessels.
The cap stays fastened to the shell throughout the body assembly.

## M5 closure hardware

Each face has ten screws: three on each short end and two on each aft long flank.
The shell end at X−135.4 carries screws at Y−60/0/+60 mm. The end at
X+135.4 uses Y−60/0/+56 mm, placing its sixth screw at (−135.4, −56)
in the turned lid frame. The remaining four shell axes are X45/110 at Y±84.4 mm.

The selected fully threaded M5 × 100 screws have Ø8.5 × 5 mm heads and 4 mm hex sockets.
The printed passages are Ø5.2 and the outward-open head pockets are Ø9.
RX-M5×9.5 inserts seat in Ø6.4 × 10.5 mm pilots, with 2.6 mm radial host stock.
Continuous Ø11.6 hosts join the casing wall and retain 3.2 mm around the Ø5.2
screw-tail bores. Bottom-facing blind ends and pilot transitions narrow by
0.5 mm per millimetre of build rise, beyond their full cylindrical clearances.

The upper screws project 97.6 mm beyond their insert mouths, the lower screws 85.4 mm.
Each blind tail passage has 2.5 mm nominal tip air. All twenty clamp screws are the
same stock as the enclosure's four seam screws.

The rear nameplate's two upper insert hosts dip into the lid's rear edge, and each takes
a plain recess there ([`nameplate_clearance.rs`](../nameplate_clearance.rs)). The recess
beside the rear middle screw opens into that screw's head pocket: one pocket on the
head's floor, in as far as the screw's axis.

At all ten lid axes, a straight Ø4.8 × 80 mm driver envelope clears the printed
lid's integral features above the lid face. The [kernel print and driver review](kernel-print-review.json)
records the Rust meshes, saved recipes, emitted paths and driver envelopes.
The [native M5 driver reading](m5-lid-driver-review.json) retains the native reference.

The [local solid regions](fore-snap-print-regions.json) give the V-A feed, V-B return and pump-discharge clips,
the two motor catches, the reservoir A clip pairs, the casing screw hosts and head bearings, and the PCB
insert posts solid infill through their roots. Before preparing a print project,
regenerate the regions from the cap dimensions and the exported pieces with
[`foam-cap-print-regions`](print_regions.rs).

Assembly order and foam work: [cold-core assembly](../../../assembly/cold-core.md).

## Receiver service

With the lid on the bench, dress the pump plumbing and leads aside, spread the
exposed leaves until both hooks clear their ledges and lift the cap straight up.
The open side pockets give both feet room to swing out with the leaves.

The [complete snap set](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/print-tests/receiver-tool-access/README.md)
records the earlier receiver trials. The [pump fixture](../../../print-tests/pump-seated-snaps/README.md)
preserves the production lid orientation, rail floors and end stops for bench checks.
