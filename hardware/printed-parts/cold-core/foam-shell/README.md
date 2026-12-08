# Cold-core shell

The PET-GF shell supports the carbonator and both closed flavor reservoirs. Its 2 mm flat floor prints directly on the bed. The equipment lid lifts off the shell. The foam captures the R14 B-fill holder around its removable pour locator. [Production cold core](https://homesodamachine.com/3d#step:cold-core-layout%2Fcold-core-assembly.step)

## Dimensions and datums

The shell is 282.4 × 180.4 × 243.45 mm, with 11.7 mm plan corner radii and 2.38 mm standing walls. The installed bottom is at Z2.40, the inside floor at Z4.40, the rim at Z245.85 and the lid underside at Z246.00. The equipment deck is at Z253.40. The shell's source frame has its origin 20 mm above appliance zero.

## Vessel supports

Four open sectors of the taller carbonator stand reach its rim at Z52. Each reservoir sits on five independent stands at Z22.25. Two locate the far wall on either side of the foil-covered reed pad, two locate the ends, and one follows the curved wall facing the vessel. Each lip rises 4 mm with 0.25 mm nominal lateral clearance. Foam can flow between the legs into the 17.85 mm space beneath each reservoir.

Two removable rails bolt to the tops of the long shell walls using eight existing M5 insert bosses. Eight Ø4.9 mm tapered feet land on the reservoir cap skirts directly over the lower supports (two on each side of each cap), and four taller tapered legs (`CARBONATOR_HOLD_DOWN_STATIONS` in [`numbers.rs`](numbers.rs)) extend down onto the recessed carbonator top plate to restrain the empty vessel against foam uplift while clearing the elbows, PRV shroud, earth bond, fluid lines and sensor loom. The left rail clears the water riser at its scallop. Both rails print upside down on their continuous upper faces without support. [Two-rail print plan](prints/2026-12-01-pour-rails-mark2/print-plan.json) · [Pour assembly](https://homesodamachine.com/3d#step:cold-core-layout%2Fcold-core-pour.step)

## M5 closure stations

Each face takes ten M5 × 100 fully threaded socket-head screws in RX-M5×9.5
inserts. Shell-native stations are X−135.4 at Y−60/0/+60, X+135.4 at Y−60/0/+56, and X45/110 at Y±84.4 mm.
They clamp the short ends and aft long flanks while clearing the tube lanes,
PCB inserts, and copper exits. The spun top lid carries the inverse pattern;
the enclosure floor uses the shell pattern directly.

Each Ø6.4 × 10.5 mm insert pilot has 2.6 mm radial stock in an Ø11.6 host
joined to the outer wall. The same section runs between both insert faces,
leaving 3.2 mm around the Ø5.2 screw-tail passages. Each tail has 2.5 mm of
full-bore nominal tip air. Bottom-facing pilot transitions and blind ends
narrow by 0.5 mm per millimetre of build rise, above their complete cylindrical
clearance depths. The casing wall remains continuous behind the host webs.

The upper screws reach 97.6 mm beyond the insert mouth. The lower screws reach 96.75 mm in the nominal sliding position. Their heads seat at appliance Z−0.85 in printed Ø9 × 5.15 mm counterbores. Both enclosure floors are 8.05 mm across the footprint, with 2.90 mm of stock behind the heads. Seven screws pass through the rear quadrant and three through the front. All ten accept a 4 mm hex driver from below.

The rear nameplate's two lower corbelled insert hosts dip into the shell's rear wall. Each takes a
recess with a matching 63.4° (`0.5:1`) gable roof and `0.55 mm` (`running + foil`) clearance from
outside, and a `63.4°` corbelled closing wall seals it off from the foam
([`nameplate_clearance.rs`](../nameplate_clearance.rs)). The closing walls are casing
stock that every passage is cut through. The west one ends beside the rear west screw
host and runs on into it, so its inner face meets the host's round.

## Plumbing and cable passages

All wet paths are continuous tubes or their specified fittings. The main foam
closes on their outside surfaces. The lid's quarter-inch passages are Ø7.5 mm;
reservoir air-tube passages are Ø5.2 mm for separate 4 mm tubes. The top of the
B-fill holder fills its mating window in the equipment lid.
The PCB's four full-length M3 inserts belong to the lid, above its flat bed face.

The water line keeps R14 turns in the west lane. Its two opposed turns pass
inboard of the M5 host before reaching the outer lane and fixed lid guide.
The CO2 descent stands 2.5 mm inboard of the copper lane and retains R14 turns
and the complete support-ring slot crossing. The soda and gas lines,
PRV vent, reservoir tubes and carbonator sensor/earth loom retain their endpoints.

Reservoir B's five level leads exit the front (−X) wall through a flush-front
dovetailed silicone potting boss centered on the reed column (`Y32.5`,
`Z211.6–221.6` at the mouth). The boss projects `1.8 mm` inward over a `63.4°` (`0.5:1`)
lower corbel and rises flush to the shell rim—clearing `reed-stick-b`'s `J1` header
by `0.62 mm` during vertical drop-in while keeping the exterior wall flat—and flares
`0.9 mm` per side inside into an `8.4 mm` chamber before pinching `0.6 mm` per side to
a square `0.6 mm` inner cheek (`7.2 mm` throat) under a pointed `63.4°` gable so cured
GE Advanced Silicone 2 locks against foam pour pressure and cable pull alike.

## Copper feed-throughs

The two copper feed-throughs are round Ø7.5 mm holes at native Y±77.5,
Z28.425 mm, pointing out of the −X face. The nominal Ø6.35 copper has 0.575 mm
radial clearance. Feed the bare tails during the carbonator's descent, then form
the final bends and close each annulus with burnished 3M 425 collars per the
[assembly procedure](../../../assembly/cold-core.md#5-body-side-install).

## Seam channel

The +Y casing seam channel is 9.5 mm wide and 1.5 mm deep. Its folded inner face
retains the 2.38 mm wall section to the full raised rim. The PRV's vent chase
retains its separate open discharge route.

## Bottom foam and open-body pour

Pour with the shell upright, the equipment lid removed, the two rails installed and the vessels on their stands. The open passages connect the foam below the reservoirs to the main pour. After cure and trim, wrap all four exterior walls and the flat shell floor in 3M 3340 UL 181A-P aluminum foil tape (`4.0 mil / 0.102 mm`) within the `0.30 mm` casing foil allowance, shingling vertical overlaps aft and keeping double laps off the locating stops, rear holds, and lower M5 insert mouths. Keep the air tubes, relief discharge, copper mouths, B's potting boss, screw heads and B-fill route accessible. [Assembly procedure](../../../assembly/cold-core.md#7-close-and-populate-the-top-lid)

## Print settings

Print the shell floor-down on the configured Mark2 left 0.4 mm hardened Standard-flow nozzle.
Use the saved PET-GF recipe (`265 °C` Layer 1 → `280 °C` Layers 2+; keep the `265 °C` Layers 1–5 hold off large flat-floor prints per [C056](prints/2026-12-06-final-draft-265-270-mark2/physical-result.json)), three Classic walls, 15% gyroid, 15 mm/s overhangs, and the Full Coupon 8 heavy snap-off perimeter brim clearing the `+Y` seam channel. The
[print plan](prints/2026-12-08-final-draft-265-280-mark2/print-plan.json) binds the
shell's mesh to its project, native slice and review: the full-bead bed margin, local
solid deposition and support bodies. The [kernel print review](kernel-print-review.json)
and the [native print review](printability-review.json) hold the recipe's first
readings, on the mesh each names.
The [local solid regions](../foam-cap/fore-snap-print-regions.json) fill all ten
M5 hosts and their wall roots at 100%; the surrounding casing keeps its bulk recipe.
Print the equipment lid on its uniform underside and the R14 holder on its D back.

Use the smooth `.stl` print export. The kernel writes the STEP and the full-precision
`.step.npz` model beside it; `.step.mesh` is the viewer surface cut from the STL.
Native assembly callers retain the shell's construction builder.

Assembly sequence: [cold-core assembly](../../../assembly/cold-core.md).
Component geometry: [cold-core layout](../../../cold-core-layout/README.md).
[Equipment lid and enclosure fasteners](../foam-cap/README.md).

## Sources

[Numbers](numbers.rs), and the [build step](foam_shell.rs) that cuts the shell and its
viewer payload from them.
