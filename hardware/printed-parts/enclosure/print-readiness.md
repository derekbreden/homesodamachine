# Full enclosure print readiness

The next complete enclosure print is intended for a fully working appliance ready
to ship. Its design, materials, printed structure, surface finish, assembly, sealing
and retention are assessed against that use. Further
iteration is expected when evidence calls for it; the print has no reduced fit-test
acceptance standard. The complete operating assembly includes the integrated cold
core and refrigeration provisions, even when a bench build uses the external Lillium
carbonator.

## Production PET-GF prints, November 26–28

| Full plate | Printer | What the fit evidence covers |
| --- | --- | --- |
| [Enclosure back top](enclosure/prints/2026-11-27-back-top-square-seats-mark1/print-plan.json) | Mark1 | Both 45° funnel seats and all six floor-supported WAGO pockets were checked in the finished G-code. The Pisco and ASSE fitting pairs were accepted. The water regulator’s full cover and receiver fixture fit very well with the 0.40 mm saddle adjustment. The sideways Digiten pocket carries the supported upper guide and ledges into the enclosure. |
| [Accessory plate](rear-equipment-caps/prints/2026-11-26-production-snaps-mark2/print-plan.json) | Mark2 | Thirteen pieces, including the five mating equipment covers. The native slice preserves both crest perimeters on every measured working layer. |
| [Cold-core equipment lid](../cold-core/foam-cap/prints/2026-11-29-lid-clearance-mark2/print-plan.json) | Mark1 or Mark2 | Integral outboard gutter wings, PCB cofferdam, sloped drainage channels and `5.0 mm` front scupper (`X 47.25..52.25`) feed `enclosure-front-bottom`'s integral PET-GF drainage basin and `HSM-0589` sump. Four 221-413 wells load from above clear of all 1/4" tubes, the pump channel clears the PSU (`+1.01 mm` with the `4.0 mm` cap crown), and the V-B post sockets print with the front tray’s peaked roofs. All ten lid holes align with the current HSM-0018 insert pattern. |

The front-top 5-way and 10-way pockets use the accepted 8.10 × 30.20 mm and 15.70 × 30.10 mm openings. Their deposited openings match the Mark2 coupons at 8.10 × 30.18 mm and 15.70 × 29.94 mm. All ten 3-way pockets use the 8.20 × 18.70 mm fit. Back-top prints its six at 8.20 × 18.66 mm. Both enclosure tops use one removable tree in each side-facing pocket. On both equipment-lid slices the four upward-facing wells print clear at 8.20 × 18.70 mm. [Front-top print plan](enclosure/prints/2026-11-27-front-top-fit-d-mark1/print-plan.json) · [5-way bench fit](../../print-tests/wago-pocket-support/prints/2026-11-27-fit-d-mark2/physical-result.json) · [10-way and 3-way bench fits](../../print-tests/wago-pocket-support/prints/2026-11-27-fit-c-mark2/physical-result.json) · [Lid toolpaths](../cold-core/foam-cap/prints/2026-11-28-top-loading-wagos-mark1/valve-and-wago-toolpaths.json)

The full slices were checked for where the first layer of each working surface lands, whether removed support can exit the part and whether it touches a finished face. Both pump catches grow from the lid itself. All five snap covers carry a continuous perimeter on both working crests. [Rear label fit and print check](enclosure/prints/2026-11-27-chamfered-label-stops-mark1/print-check.md) · [Three-plate snap review](enclosure/prints/2026-11-27-fitted-back-top-mark1/print-check.md)

Fit the frame with angled rear screw troughs to this back top. Before lowering the frame, press the two rear M3 inserts in from above the open roof pocket, square to the 45° seats. Use M3 × 12 screws at all six positions. [Matching funnel frame](../zone-c/funnel/README.md) · [Rear insert toolpaths](enclosure/prints/2026-11-27-back-top-square-seats-mark1/funnel-seat-toolpaths.json)

The flat-bottom HSM-0018 shell uses this lid’s ten insert positions. [Matching shell print](../cold-core/foam-shell/prints/2026-11-28-flat-floor-mark2/print-plan.json) · [Hole measurements](../cold-core/foam-cap/prints/2026-11-26-production-snaps-mark1/shell-bolt-pattern.json)

The standalone full-size meter receiver finished printing on Mark2. On both native slices the last full course on the meter’s lower hook is 1.01 mm wide. Both stop 0.13 mm short of the CAD tip and give 1.44 mm of calculated hook engagement at the checked seat. After cleanup, the first full build will establish how the cover inserts and holds in the enclosure and how the pump holds while running. [Lower-hook and shell measurements](enclosure/prints/2026-11-27-fitted-back-top-mark1/back-native-section-coverage.json) · [Meter receiver print](../../print-tests/equipment-snap-pairs/prints/2026-11-26-mark2-supported-meter/print-job.json) · [Regulator hand fit](../../print-tests/equipment-snap-pairs/prints/2026-11-26-mark1-firm-regulator/physical-result.json) · [Pump contact measurements](../cold-core/foam-cap/pump-snap-fit.json)

Slide the chamfered FLAVOR B and DRAIN cards into their channels first. Each rests on two small flats behind the rails, setting the bore height. The two channels print clear. Remove the flow-meter supports through the open west side before installing the meter. [Matching nameplate and labels plate](rear-identification/prints/2026-11-27-chamfered-stop-mark1/print-plan.json) · [Meter installation and service](rear-equipment-caps/README.md#installation-and-service)

The production assembly shows the three flow-meter leads clearing the receiver and V‑B clip. The review gives their clearances and the measured funnel-frame clearance with the lid seated on its shell. [Back-top and cold-core lid before the full print](final-draft-review-2026-11-27.md)

## Earlier enclosure reviews

The earlier four-part review covered back-top HSM-0081, front-top HSM-0079,
lower pump retainer HSM-0082 and equipment lid HSM-0020. Their
[manual full-part review](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/print-tests/receiver-tool-access/full-part-review/readiness.json)
binds the final meshes, reinforcement regions and reviewed complete native slices.
The [prepared print set](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/print-tests/receiver-tool-access/full-part-review/finished/README.md)
includes the actual support-removal routes, surface readings, printer mappings and
print-only archive hashes. Front-top HSM-0079's archive went to Mark1 as job
1405624302. Back-top, the lower retainer and equipment lid have prepared archives.
What has printed since, and on which machine, is in the [print log](enclosure/print-log.md)
and each part's `prints/` records.
The ASSE bench feedback called for the adapter and its conforming cavity to rise 0.18 mm. The integrated
production parts include that alignment and continuous rear receiver bases;
the front paired-pump pry windows retain their geometry. ASSE combined seating
will be verified during the normal full-enclosure assembly.

The complete enclosure print includes the four shell quadrants (front-top, front-bottom,
back-top, back-bottom), lower pump retainer, machine display cover, drop-in
funnel frame and six rear identification labels. The
[cold-core equipment lid](../cold-core/foam-cap/README.md) carries its PCB posts,
V-B wall and curved return tube clip as integral stock. Front-top's tee wall holds the four purchased PP0208E pump tees in its
[bores](pump-dock/README.md#tees-and-tee-wall), each branch collet extended in the collet plate's
hole ahead of the bore face. The front flanks are continuous across the fixed dock room.

The complete dock requires assembled physical qualification: the tees' seals and the
collets' grip on the pump tubes, the tees' running fit in their bores and
the pump heads' tube clamps.
The [pump-holder acceptance](../../reference/kamoer-kphm400/physical-fit.json)
retains its identified cradle/cap article scope; its firm retention and no reported
vertical play do not qualify the integral upper mount and underside retainer.
The current mount’s [native assembly](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/printed-parts/enclosure/enclosure/pump-mount-review/native-review.json)
and [slice readings](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/printed-parts/enclosure/enclosure/pump-mount-review/print-review.json) establish their
listed geometry and emitted paths, not physical fit, support cleanup, load capacity or
wet seals and retention under pressure.

The [current surface review](../../mechanical-qualification/enclosure-above-core/surface-review.json)
reads all seven anomaly classes on the actual four quadrant STLs, pump retainer
and equipment lid. Exact anchors identify the specified working profiles and
approved flute and vent sections. The shared motor/display room and joined
flavor root retain no intervening cut skins. Physical print quality, cleanup
and load capacity retain their own article scopes.

Each reviewed print archive, the printer and settings it is sliced for, the geometry it binds
by hash and its support-removal review are in that print's folder under
[`enclosure/prints/`](enclosure/prints/). The reviews of the September and October prints are
in the [archived slice reviews](https://github.com/derekbreden/homesodamachine/blob/c4c14e076dc4b541a01bf724889156f60828bf2b/hardware/printed-parts/enclosure/tee-readiness/full-enclosure-print/native-slice-reviews/README.md). What
printed, when and on which machine is in the [print log](enclosure/print-log.md).

Derek's PET-GF print request is the go and the plate-clear: send the named reviewed archive with the
black PET-GF mapping. There is no print order. A productive print keeps running while checks
proceed; a concretely defective one is cancelled and replaced.

New PET-GF jobs use the saved [PET-GF profile](https://homesodamachine.com/print-archive/e7f2f1c9e55e5bcf29c4533b92afc3b21c22e805/petgf.3mf): two ordinary wall loops,
15% gyroid infill, black PET-GF on the fixed left 0.4 mm nozzle and `auto_brim`.
The two-wall/15% gyroid baseline remains in use unless Derek explicitly requests a change;
comparison-print results alone do not change it. Local solid reinforcement and six-wall
surface bands retain their specified settings.
Both printers use the [PET-GF trim for Textured PEI](../../../tools/bambu-printers.md#z-trim).
Both configured printable areas are 325 × 320 mm, with
at least 20 mm border around the complete emitted model, support and brim beads. Use a 0.20 mm first bed layer and 0.24 mm layers on
expanding print-down show edges, with an additive chamfer/taper and six walls locally.
Inward/top show rounds use 0.08 mm across their complete curved span. Other regions
use the normal 0.24 mm profile. Each actual slice reports
emitted brim and support paths, and every support contact has an accessible removal lane before
hardware installation, following the
[support-removal strategy](enclosure/README.md#support-removal-strategy).

The [trial preparation](trial-preparation/README.md) writes each piece's fresh native project
from its current mesh with this recipe: the measured fine and six-wall bands, support-blocked
show transitions, back-top's sliding-groove ribbons, and the
solid-host modifiers below. Its review reads each sliced archive for those readings.

Current fastener hosts and their roots also require the local 100% infill
[region specification](enclosure/heat-set-review/print-regions.json), including
the Y seam's interlocking blocks and their roots, Z hooks and end stops, and the
complete insert hosts and blind caps. The general 15% infill recipe does not
establish solid material in those regions. Each fresh native review must verify
their actual placement and emitted deposition as well as the show surfaces.
Bind these settings and modifier regions to each production native project and emitted paths; they do not establish support removal or physical load capacity.

Front-top’s fitted upper pump inverse grows in broad continuous stock into the
existing roof and display housing. The display seat, motor/terminal wells,
loading gates and internal wire passages are functional voids. J13’s pump leads
and SIG-7’s display ribbon leave through one rear mouth below the funnel frame.
The [native mount review](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/printed-parts/enclosure/enclosure/pump-mount-review/native-review.json) and
[installed wiring review](https://github.com/derekbreden/homesodamachine/blob/4a946b5244ef0c8415e1b16741c4e932af14863e/hardware/wiring/installed/above-core-review/README.md)
record their current artifact scopes. The earlier
[display-backing review](enclosure/fixed-pump-lead-review.json) retains its
identified export scope.

The show transitions require support-free deposition. Back-top's roof side edges use
the additive 0.24 mm treatment. Keep supports for separate functional features and
use face-specific blockers on the show transitions. Inspect all emitted support paths, including short bodies without labelled
interfaces, against the rounded surfaces before sending a slice. Previously prepared archives
also require this check; their 0.08 mm layer-band checks alone do not establish it.

The current [bottom preparation policy](https://github.com/derekbreden/homesodamachine/blob/2fe626524a2af57d1b057789d2359bd71bab89c9/hardware/printed-parts/enclosure/enclosure/layer-policy-correction/README.md)
uses 0.24 mm through the front-bottom/back-bottom flute runouts. Their shallow
decorative fade does not require fine layers. Each new native revision binds the
frozen mesh, local wall bands, required support paths and complete dense fastener hosts.

Each retained inward/top curve is a fine band of its piece in the
[preparation](trial-preparation/pieces.json), and `enclosure-print-prep <piece> --slice --review`
reads the emitted wall layers across every band's print-Z
span. The emitted wall layers must cover the full span at 0.08 mm; the range setting in the
project alone does not establish this. The first bed layer stays 0.20 mm; verify
the emitted overlap into the next layer. New meshes require fresh slices and
support reviews; old archives do not establish the new treatment.

Every spool is used fully, with reloading during a print as needed; remaining filament
quantity is not a launch condition ([filament-use policy](https://github.com/derekbreden/homesodamachine/blob/c4c14e076dc4b541a01bf724889156f60828bf2b/hardware/printed-parts/enclosure/tee-readiness/full-enclosure-print/filament-use-policy.json)).

## Reviewed front-top v17 H2C archive

The [front-top v17 review](https://github.com/derekbreden/homesodamachine/blob/c4c14e076dc4b541a01bf724889156f60828bf2b/hardware/printed-parts/enclosure/tee-readiness/full-enclosure-print/native-slice-reviews/2026-10-03-enclosure-front-top-current-h2c-v17/README.md)
binds the native STEP/STL and saved PET-GF recipe to one unmodified H2C archive.
Its results apply only to the source hashes in that review; they do not certify
the current recessed insert seats, seam stations or solid host/root regions.
The [launch receipt](https://github.com/derekbreden/homesodamachine/blob/c4c14e076dc4b541a01bf724889156f60828bf2b/hardware/printed-parts/enclosure/tee-readiness/full-enclosure-print/native-slice-reviews/2026-10-03-enclosure-front-top-current-h2c-v17/front-top-h2c-launch.json)
records H2C's acceptance as task **1305315362** at **2026-10-03 15:22:21 UTC**,
with one Send and 267.488 seconds since Mark2's recorded acceptance.
It has 878 model layers and estimates **25 h 44 min 45 sec**. All actual model slabs
have finite left-tool roads and every native stock section component receives
model walls. The full roof-round span has 0.08 mm walls and first-layer overlap
passes. All 1,526,926 support roads clear the protected
native exterior show faces. The native review assigns the 76 support bodies routes
through the empty bay, display storey, exposed flanks and aft opening.
The complete flank jaw retains 3 mm tip stock and 2.532 mm frame clearance;
its local DC5 entry lane remains clear. Exact source/road records name the
retained pogo seat, display recess and funnel receiver mating transitions.
The [physical result](https://github.com/derekbreden/homesodamachine/blob/c4c14e076dc4b541a01bf724889156f60828bf2b/hardware/printed-parts/enclosure/tee-readiness/full-enclosure-print/native-slice-reviews/2026-10-03-enclosure-front-top-current-h2c-v17/physical-result.json)
is rejected: top-rim support removal is nearly impossible, supported 0.08 mm
material has extreme spaghettification, normal snug and tree supports are
fused into masses too large for their cavities, and one embedded tee-carrier
window-cover holder broke. The [seam and frame review](enclosure/y-seam-plain-review.json)
records closed native quadrants, full funnel-brim bearing and sampled assembly motions
for its listed artifacts. The [fit review](enclosure/y-seam-fit-review.json) records
finite native gaps and complete local stock for its identified exports. The
[M5×100 review](enclosure/y-seam-100-review.json) records the current three-block seams,
finished screw passages, head floors, blind caps and local withdrawal motion. The
[frame motion record](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/printed-parts/zone-c/funnel/integration-review/rail-motion-check.json) records
insertion and capture for its listed source and native hashes. Physical receiver/rail fit,
cleanup, loom retention, load capacity and lifetime remain unqualified. The
[flush-roof review](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/printed-parts/zone-c/funnel/flush-roof-review/README.md) applies to its identified
frame and back-top geometry.

## Reviewed back-top v9 native archive

The [back-top v9 review](https://github.com/derekbreden/homesodamachine/blob/c4c14e076dc4b541a01bf724889156f60828bf2b/hardware/printed-parts/enclosure/tee-readiness/full-enclosure-print/native-slice-reviews/2026-10-03-enclosure-back-top-current-mark2-v9/README.md)
binds its corrected PRV crown, native STEP/STL and saved PET-GF recipe to one
unmodified Mark2 archive. It has 813 model layers and estimates **26 h 8 min
54 sec**; it has not been submitted. Both initial crown slabs contain model
roads across the full crown. All 1,050,514 support roads clear the nine protected
native exterior faces, and the 13 bodies and 34 labelled contacts have removal
routes through the empty shell. Model and support borders meet the respective
15 mm and 5 mm requirements. The complete cable retaining seat and both jack
catches have dense emitted coverage. The ground mounting annulus's final round
terminal has an explicit 0.126 mm layer-lattice deviation. Physical insert and
cable retention, show finish, cleanup effort and assembled fit remain separate.
These results apply only to its bound source hashes. Current enlarged hosts,
recessed PCBA entries, complete solid roots and the capped `carb-1` rib with its two
bridged catch windows need their own native slice; the v9 support review supplies no
load-capacity or drop result.

## Physical evidence

| Part or interface | Established result and current use |
| --- | --- |
| Integral handhold corbels | The bottom pieces' continuous planar corbels form the gripping surfaces, spanning the Y seam and mirrored on both flanks. They use the shared ordinary layer schedule and support-free gripping surfaces. Their bare-surface finish, comfort and loaded lifting remain unqualified on the complete production handholds. |
| Back-top support cleanup and wall finish | The [Mark1 print record](enclosure/prints/2026-11-15-back-top-nameplate-corbels-mark1/print-job.json) binds the corbelled nameplate receiver, dense interfaces on the exposed contacts and cavity-rooted rail caps to the textured PEI slice. Native review verifies the bead margins and protected passages. Physical cleanup, finish and installed fit await the full print. |
| Front-top v17 rim and support cleanup | Rejected for nearly impossible cleanup, fused normal/tree support masses, extreme supported fine-layer spaghettification and a broken tee-carrier window-cover holder. The [seam and frame review](enclosure/y-seam-plain-review.json) records native bearing, closed clearances and sampled assembly motions for its listed artifacts; the [fit review](enclosure/y-seam-fit-review.json) records its identified exports' finite gaps and local stock. The [flush-roof review](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/printed-parts/zone-c/funnel/flush-roof-review/README.md) retains its identified geometry scope. Physical cleanup and assembled fit remain pending. [Physical result](https://github.com/derekbreden/homesodamachine/blob/c4c14e076dc4b541a01bf724889156f60828bf2b/hardware/printed-parts/enclosure/tee-readiness/full-enclosure-print/native-slice-reviews/2026-10-03-enclosure-front-top-current-h2c-v17/physical-result.json); [bounded tree-clearance correction](https://github.com/derekbreden/homesodamachine/blob/2fe626524a2af57d1b057789d2359bd71bab89c9/hardware/printed-parts/enclosure/enclosure/support-bottom-gap/README.md). |
| Tee-carrier visible rounds | The additive bottom chamfer/taper is physically accepted. It uses a 0.20 mm first layer, 0.24 mm bottom/body, 0.08 mm top R6, six walls in the lower 6.1 mm, and saved wall-first order, speeds and 15% overlap. No supports. Sliding is accepted with 1.00 mm above and 0.25 mm below against the existing front-top, with less tilt reported. Spring return and other parts remain separate checks. [Surface record](https://github.com/derekbreden/homesodamachine/blob/a5e21ae84af9e907ee83d64db26d29ae19bc407f/hardware/printed-parts/enclosure/tee-carrier/physical-acceptance.json); [sliding-fit record](https://github.com/derekbreden/homesodamachine/blob/a5e21ae84af9e907ee83d64db26d29ae19bc407f/hardware/printed-parts/enclosure/tee-carrier/low-force-trial/physical-acceptance.json). |
| Kamoer cradle/cap acceptance record | Derek confirms both pumps firmly held with screws tightened and no vertical play in the identified assembled cradle/cap. That physical result remains scoped to that article. The current integral mount preserves its fitted lower-well, boss and motor profiles while using explicit skirt capture and an underside retainer; the report does not establish physical fit or no-play performance of this assembly. [Physical record](../../reference/kamoer-kphm400/physical-fit.json). |
| Integral pump mount and lower retainers | The [pump dock](pump-dock/README.md) defines the fitted motor guides and independent screw-fastened flange retainers. Physical support removal, fit, retention, vibration, load capacity and life are unassessed on the complete assembly. |
| Pump tee joints | Each purchased PP0208E tee slides over its prepared pump tube after the pumps and their retainers are secured, then stands in front-top’s bore. Its branch collet grips the tube. The tees’ running fit, insertion effort, collet grip, sealing and cleanability remain physical qualifications. |
| Beduan sockets | The [upright hand-fit selection](https://github.com/derekbreden/homesodamachine/blob/2fe626524a2af57d1b057789d2359bd71bab89c9/hardware/printed-parts/enclosure/enclosure/magnet-retention/fit-coupons/physical-fit-selection.json) sets V69 / Ø6.90 mm for production sockets. V70 / Ø7.00 mm is the conditional alternate for a valve or print orientation that does not fit V69 well. The shared seat retains its exterior envelope and zip-tie passages. The earlier Ø7.2 coupon's easy-insertion and positive tie-retention result retains its [bound scope](https://github.com/derekbreden/homesodamachine/blob/6e2695bee227cf6ad5ea6089fb934eba0f8d47ec/hardware/printed-parts/fixtures/valve-socket-fit/physical-acceptance.json). Installed tie access, retention force and endurance remain full-assembly observations. |
| Faucet lever | The flat-sided lever with the 9 mm cylinder channel has accepted fit and function. Reuse it. [Physical record](../faucet/lever-replica/physical-acceptance.json). |
| Faucet display cover | Its broad, substantial flexing walls and retaining lips work in PET-GF. This is Derek's accepted simple snap-fit example. [Physical record](../faucet/faucet-display-cover/physical-acceptance.json). |
| Machine display cover | The [screw-mounted bezel](display-cover/README.md) seats over the glass gasket with insert-backed mounting screws. Its [mount record](display-cover/mount-dimensions.json) defines the stations, bearing floors and hardware engagement; [native preparation](trial-preparation/README.md) provides its print project. The [archived flat-wing acceptance](https://github.com/derekbreden/homesodamachine/blob/e5f2bb5d5b5c330bc8cd068c9ee34dfa1b76e930/hardware/printed-parts/enclosure/display-cover/face-up-trial/physical-acceptance.json) records the shake test and appearance of that trial article. |
| Nameplate | The [screw-mounted nameplate](nameplate/README.md) seats on the rear receiver. The [production fit review](nameplate/production-fit.json) records modeled clearances. Physical fit and support cleanup await an assembled trial. |
| C14 inlet and cord | The identified inlet/C13 station has earlier acceptance in the [native interface record](https://github.com/derekbreden/homesodamachine/blob/c4c14e076dc4b541a01bf724889156f60828bf2b/hardware/printed-parts/enclosure/tee-readiness/full-enclosure-print/hard-contact-review/README.md). The [October 17 assembly feedback](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/printed-parts/enclosure/enclosure/assembly-fit-review/assembly-feedback.json) reports that the female side fits and the mating cord body needs 3 mm more X access. The [assembly-fit review](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/printed-parts/enclosure/enclosure/assembly-fit-review/README.md) specifies a centered 28.3 × 19.3 mm cord bore, independent of the flange pocket's 0.65 mm per-edge X/Z clearance, fixed Y seating depth and screw stations. Physical fit of the wider bore is unmeasured. |
| G Ganen pump mounting | The [cold-core pump saddle](../cold-core/foam-cap/README.md) seats the bare casing with its discharge toward −X. Remove the rubber feet and legs before seating the motor and closing the upper snap. Check the casing seats and the snap engages during assembly. |

## Above-core production geometry

The [production arrangement](../../manifold-layout/above-core.md) places the flat
PCB, pump and V-B on the cold core. Back-top carries the ceiling PSU, west-wall
relays, meter, V-A/V-K and fitted plumbing beneath a continuous rear ceiling.
Its printable set includes the upper quadrants, cold-core shell and equipment lid,
compact rear chips and the 35 mm deeper funnel family. The cold core has a
7.4 mm equipment lid with four integral PCB posts. Ten M5 × 100 screws secure the lid and another ten pass through printed counterbores in the enclosure floor into the shell.
Its continuous B-fill tube uses an independent R14 holder inside the foam. The frame installs
vertically after the final connections, with the drain cradle snapped into its
3 mm web. The plug, stub, elbow and cradle travel with the frame; disconnect
the V-B feed before lifting it.

The [cap review](../cold-core/foam-cap/above-core-native-review.json),
[rear identification review](rear-identification/native-review.json) and
[frame review](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/printed-parts/zone-c/funnel/drop-in-review/native-review.json) apply to the
components and artifact hashes they identify. The C14 flange is accessible outside the wall, with
washer-backed M3 × 10 screws in blind hosts. The low nameplate field retains
the accepted flat-wing receiver.
The [populated closure review](../../mechanical-qualification/enclosure-above-core/README.md)
identifies its actual exported components, tested motions and stock readings.
Those records do not establish the strength or assembly fit of new wall hosts.

## Pump tees and returns

Four purchased PP0208E tees take the pump tubes in front-top's tee wall. Each stands in a teardropped Ø17 mm bore through the wall, which holds the branch collar in X and Z, and its branch collet stands extended in a teardropped Ø11.93 mm hole through the wall's collet plate, ahead of the bore face, gripping its pump tube. A lower return joins each tee's lower collet to its rear valve's bottom collet: a trimmed stem elbow in each and one straight LLDPE tube between them, the elbows' lowest surface 5.1 mm over the condenser's top at the east-outer station. A short upper tube joins the tee to its fore valve. The rear valve row stands 8 mm above its deck reference to clear the compressor and condenser, all four rear valves at one height. The valve elbow's stem cut allows a layout estimate of the valve's seat; actual fully seated marks govern the factory cuts.

Two more purchased PP0208E tees form the source crossbar. The PP0208E's registered envelope
uses a conservative Ø16.5 fixed collar, run in a Ø17.0 bore through the tee wall. The received-part
[run and branch measurements](../../reference/jg-pp0208e-tee/branch-operating-measurements.json)
retain their commercial-fitting scope. See the [pump dock](pump-dock/README.md) for its
stations, manufacturing outputs and assembly order.

## Remaining work for the complete working appliance

The current record does not establish release of a complete production print set or
a machine ready to ship. The following work remains in the readiness assessment.
Each item needs a resolved design or a specific decision; a statement that it is
unmeasured does not by itself supply a task or test for the founder.

| Area | Work needed |
| --- | --- |
| Final pump dock | The tees' running fit in their bores, the collets' grip on the pump tubes and each tee’s insertion over its secured tube remain scoped to the actual parts. See the [pump dock](pump-dock/README.md). |
| Remaining enclosure geometry | Resolve the front-top seam-to-roof and display-wing corners, plus the sensor/scarf, rear-interface, handhold/floor, warning, lid-perimeter and valve-fixture findings in the [manual interface review](pump-dock/lint-interface-review.json) and the [front-top findings](../lint-answers/enclosure/enclosure/enclosure-front-top.lint-answers). Keep each classifier diagnosis and supported functional section tied to its exact feature; unresolved inherited geometry remains open. |
| Production deposition and finish | Complete fresh native preparations for the final meshes, dense fastener hosts and roots, support removal, visible transitions and the back-top sliding grooves. The rejected full-shell articles and accepted local surfaces above retain their recorded scopes. Prepared settings do not establish deposited material or usable cleanup. |
| Complete assembly | Close the current [assembly feedback](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/printed-parts/enclosure/enclosure/assembly-fit-review/README.md) against the populated machine: cord and driver access, valve and tube installation, pump feet and washers, routing, lid/deck stations, funnel frame and all four closing quadrants. A nominal CAD gap is not complete assembly acceptance. Production LLDPE routes retain nominal ¼-inch and ⅜-inch outside diameters. |
| Cold-core moisture boundary | The warm-side vapor barrier wraps all four exterior walls and the flat floor of the PET-GF shell plus the flat underside of `foam-cap-lid-top` (inside its 2.38 mm rim bearing face) in 3M 3340 2.5" UL 181A-P aluminum foil tape (`4.0 mil / 0.102 mm`, within the `0.30 mm` casing foil allowance), closes the lid-to-shell perimeter seam, B-fill guide seam, and tube/copper exits with burnished foil collars, and pots the Reservoir A 5P ribbon, Reservoir B front-wall boss, and 7-core carbonator loom exits with GE Advanced Silicone 2 ([cold core](../../assembly/cold-core.md#7-close-and-populate-the-top-lid)). The [seam review](../cold-core/foam-cap/seam-moisture-review.json) retains its identified geometry scope. The casing needs no printed sealing land; its long-term effect on condensation inside the core is unmeasured. |
| Condensate and refill water | Condensate is addressed by insulating the meter, union and tails and by the umbilical's drip loop. The funnel's integral silicone apron covers the exposed frame/roof joints to the exterior sides; its broad, flat underside rests on the roof. The [overflow review](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/printed-parts/zone-c/funnel/overflow-review/README.md) records the native geometry and assembly checks. Physical overpour and roof-runoff exclusion remain unqualified. Floor water needs feet under the slab, a purchase. |
| Loads and retention | Assess the complete grip-to-floor and seam load paths, fastener/insert backing, the fixed mount’s skirt capture, both snap-wing roots, hooks and receiver floors, and the four tees’ collet joints for actual operating and handling conditions. The dock's geometric motion allowance still needs the manufacturing, temperature and loaded-deformation contributions. Complete-assembly pressure/leak/prime performance, the collets' hold on the four pump tubes against pressure, individual tee insertion effort, cleanability/drainage and creep/lifetime remain open. The [mechanical register](../../mechanical-qualification/README.md) identifies the current basis and limits. Coupon fit and saved infill settings retain their specific scopes. |
| Finished appliance function | Close the relevant material, cleaning, fluid, electrical, control and commissioning work in [acceptance and burn-in](../../assembly/acceptance-and-burn-in.md). Any resolution that changes a printed part, access, load path or manufacturing process belongs in this print's design review. The current Lillium-fed soda observation retains its complete stated scope. |

Known design and manufacturing problems are addressed before releasing the affected
print. The actual printed assembly then supplies the evidence that depends on real
parts: cleanup and finish, complete seating and closure, fluid sealing and retention,
electrical contact and handling. Its complete operating
and cleaning results are part of readiness for shipping; they are not waived by the
print's development stage. The design and the evidence need their own conclusions.

This is a manual assessment of the requested readiness question. It adds no recurring
commit, edit or build check and requests no measurement, destructive test or purchase.
Any proposed physical check needs its decision, complete procedure, available tools
and application-derived acceptance criteria before the founder is asked to run it.
