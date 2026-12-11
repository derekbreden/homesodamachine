# Faucet styles

The faucet has two styles, each in Black or White PET-GF.

| Faucet style | Shape | PET-GF print project |
|---|---|---|
| **Sculpted** | Smooth curves and softly blended transitions. | [Production project](https://homesodamachine.com/print-archive/e49a30bc0fa81c295a6088851bd3639e2147647a/faucet-petgf.3mf) · [print settings](sculpted/README.md) |
| **Industrial** | Simple cylinders and crisp shoulders. | [Production project](https://homesodamachine.com/print-archive/bb8860df553c4cd22b3bbb116e0372a24315975d/faucet-industrial-petgf.3mf) · [print settings](industrial/faucet-industrial-petgf.md) |

**Finish** is a separate Black or White choice in the [3D viewer](/3d).
It applies to the PET-GF shell, display cover and above-counter plate.
The retained Westbrass lever, display glass, tubing and TPU gasket keep their
own materials and colors. Each style uses one geometry in either finish.
Both styles include one black PET-GF [umbilical organizer](umbilical-organizer/README.md)
below the mounting workspace, with A's accepted Ø6.65 mm soda bore and
three Ø4.40 mm flavor/drain bores. The Ø4.40 mm fit is accepted on the white
drain stock; black 4 mm flavor-stock fit is unmeasured. The measured ribbon uses a 5.4 × 1.8 mm
flat signal slot in the organizer.

The [Sculpted texture timing study](https://github.com/derekbreden/homesodamachine/blob/2fe626524a2af57d1b057789d2359bd71bab89c9/hardware/printed-parts/faucet/texture-comparison/2026-09-24/README.md)
compares selected 0.08 mm regions with the saved 0.24 mm finish and an all-0.08 mm
plate. It also times the accepted printed lever separately.

## Overflow drip indicator

The upper bend and tip have smooth tangent walls around the tube and flat
ribbon clearances. The flavors share a capsule without a central divider
or outlet cusp. The curved joint is at 70°, with a female base and male tip. The white 4 mm OD / 2.5 mm ID drain
tube ends square with 3 mm of local mouth clearance. A round Ø4 mm underside
hole opens from the common passage clearance over the bowl. The drink tubes
continue to the dispense face: Ø9.525 mm soda and two Ø4 mm black flavors,
inside a smooth shared opening without a divider between the flavor clearances. No drain gasket, bung or insertion
tool is required.

The intended result is a visible drip indicating a major fault. Incidental
liquid escape into the housing is accepted for that event; the faucet is not
a sealed drain connection. [Drain geometry evidence](vent-qualification/README.md)
records the actual tube clearance and hole-to-passage connection. Physical
drip behavior and complete fault-vent capacity are unmeasured.

## Parts

Both styles enclose the same harvested Westbrass, printed lever, Waveshare
faucet display, four LLDPE tubes and continuous insulated signal conductors. They share
the curved gooseneck joint, the three hidden mounting screws and the stainless
under-counter plate. They also share one head: the tip, whose ledge carries the lowered
display with a recess for each of its feet and a pocket for each of its switches, and the
display cover. The cover's preformed side walls seat their broad lips in the tip's retaining
grooves. The printed cover is its relaxed shape. Assembly models show its nominal
seated surface.

| Piece | Sculpted | Industrial |
|---|---|---|
| Shell base | [STEP](faucet-shell/faucet-shell-base.step) · [STL](faucet-shell/faucet-shell-base.stl) | [STEP](industrial/industrial-shell-base.step) · [STL](industrial/industrial-shell-base.stl) |
| Shell tip, shared | [STEP](faucet-shell/faucet-shell-tip.step) · [STL](faucet-shell/faucet-shell-tip.stl) | Same part |
| Display cover, shared | [STEP](faucet-display-cover/faucet-display-cover.step) · [STL](faucet-display-cover/faucet-display-cover.stl) | Same part |
| Above-counter plate | [STEP](above-counter-plate/above-counter-plate.step) · [STL](above-counter-plate/above-counter-plate.stl) | [STEP](industrial/industrial-above-counter-plate.step) · [STL](industrial/industrial-above-counter-plate.stl) |
| Above-counter gasket, TPU | [STL](above-counter-gasket/above-counter-gasket.stl) | [STL](industrial/industrial-above-counter-gasket.stl) |
| Umbilical organizer, shared | [STEP](umbilical-organizer/umbilical-organizer.step) · [STL](umbilical-organizer/umbilical-organizer.stl) · [accepted fit and settings](umbilical-organizer/README.md) | Same part |

Use the matching base, plate and gasket for the selected style.
Both current PET-GF projects contain the base, tip, cover, plate and
side-down lever replica.
The gasket is a separate TPU print.
The organizer is a separate PET-GF print, fitted during
[umbilical assembly](../../assembly/faucet-and-umbilical.md).

The [display acceptance record](faucet-display-cover/physical-acceptance.json)
identifies the tested physical article. The current complete Industrial
project takes the [faucet plate's selections](../../../tools/hsm/print-prep/faucet-plate.json)
over the recorded Industrial project's object settings:
Back with A2 on the base, tip and mounting plate, rear-center seam enforcement
through the base's full rear silhouette and the tip's exposed curved neck, default Aligned/15%/scarf-off
seams on the cover and lever, **Bambu’s 0.20 mm first bed layer and 0.24 mm later
layers**, with no fine bands.
The [production selection](industrial/production-selection.json) names the
five generated parts the Industrial plate prints, the Industrial base, the shared
tip and cover, the rigid Industrial plate and the side-down lever, and beside each
the mesh of the approved print it is read against. The [October 25 approval](faucet-display-cover/prints/2026-10-25-front-overlap-black-mark2/physical-result/physical-result.json)
accepts the remaining visible corner gap as good enough, with no further
iteration requested. The cover in its current shape, with reach on its sides
and pockets at its crown, is approved on the shared tip by the
[complete Sculpted faucet's result](https://github.com/derekbreden/homesodamachine/blob/b818b34788d36448453f6ec134f152037335905d/hardware/printed-parts/faucet/sculpted/prints/2026-11-13-sloped-underside-complete-mark2/physical-result/physical-result.json),
which Derek calls the best fit so far. The one flaw he names is a hole in the tip
that the cover does not quite cover. Historical physical and sealed-cavity records retain
their identified geometry and material scope.

The [assembly procedure](faucet-shell/ASSEMBLY.md) supplies the shared mounting,
tube routing and display seating order. The Industrial base has a round foot
and rectangular lever opening; its mounting stations and hardware are shared.
The complete printed assembly supplies the physical readings of lever travel,
display fit, snap retention and surface finish.

## Prepare a product plate

```
tools/run -- faucet-plate sculpted OUT_DIR --production
tools/run -- faucet-plate industrial OUT_DIR --production
```

Both styles print one recipe, the faucet plate's: each lays its own base and above-counter
plate beside the shared tip, display cover and lever. `--production` writes the style's
editable project, its report and its plate record at the production project above, and keeps
its print-only archive on this Mac. [`faucet-plate`'s header](/tools/hsm/print-prep/src/bin/faucet_plate.rs)
shows how it is built and installed. Preparing a plate does not submit it to a printer.

`hsm --scene faucet` reads the current exported assembly for positions,
clearances, intersections, sections and rays. [`inspect-part.mjs`](/tools/inspect-part.mjs)
retains the selected geometry, camera and targeted measurements between exports.
The [native printed-mesh review](/tools/hsm/mesh-review/README.md) ranks local
anomalies in the print meshes without rebuilding the faucet.

The [simple drip geometry reading](vent-qualification/simple-drip-check.json)
binds both bases and the shared tip, verifies the joint and nominal tube
clearance, and records the absent material at the two picked defects.
The retained centered-vent and sealed-port records apply to their exact
sealed-cavity source and artifact hashes.

The [4 mm dispense specification](flavor-lines/README.md) covers the outlet valves, reducers, rear fittings, tube supports, mounting stack and tip. The 27 mm gooseneck retains the water/cable datums and two 2 mm joint walls. Its current minimum inner joint wall is 2.21 mm; the smaller flavor tubes reduce the shared passage and dispense opening.

## Supports

The [inclined faucet result](https://github.com/derekbreden/homesodamachine/blob/94f7a44970408dd8fe81d9cb90f4d68b908ce31d/hardware/print-tests/petgf-dense-roofs/D-representative-mark2/physical-result.json)
records broken tree stems with contact material retained on the base. Support D's
removal acceptance covers the tested flat rail ceilings and their access;
inclined and curved faucet contacts remain unqualified. Prepare the incline
comparisons before treating D as an accepted faucet support recipe.
The [explicit Slim faucet trial](https://github.com/derekbreden/homesodamachine/blob/84f0e2d2dd7b0ed9269d94046b3d1431fc4d7dab/hardware/print-tests/petgf-dense-roofs/inclines/prints/2026-11-10-faucet-slim-mark1/physical-result/physical-result.json)
also failed release despite generating interface paths along the curve. The
[larger-gap trial](https://github.com/derekbreden/homesodamachine/blob/49e214484782b7df83377dbadf14c84467be8c61/hardware/print-tests/petgf-dense-roofs/inclines/prints/2026-11-10-faucet-slim-gap048-mark1/physical-result/physical-result.json)
records easier release with connected roof mats and essentially unchanged
underside finish. The [nonplanar faucet result](https://github.com/derekbreden/homesodamachine/blob/32dc3da95439f7d4851745f9cd94192f41326e29/hardware/print-tests/petgf-dense-roofs/inclines/prints/2026-11-10-faucet-nonplanar-gap024-widebands-mark1/physical-result/physical-result.json)
records improved underside finish and trapped insert supports. Keep the heat-insert
recesses clear of support. Bridge the shoulders and blind pilot roofs, and read the
emitted paths through both stages. The [rim-fin release observation](https://github.com/derekbreden/homesodamachine/blob/f70240ebd0a95b9180abebfb2d880580f59cc0a5/hardware/print-tests/petgf-dense-roofs/inclines/prints/2026-11-10-faucet-nonplanar-rim-fins-mark1/physical-result/physical-result.json)
records the dense roof and support coming off together. The [tree and contoured-rim trial](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/print-tests/petgf-dense-roofs/inclines/prints/2026-11-11-faucet-trees-only-mark1/print-job.json)
uses the dense roof and bridge-only pockets on the complete lower curve.
The [archived incline comparisons](https://github.com/derekbreden/homesodamachine/blob/1cc889852188373f444f598b862383333729bf74/hardware/print-tests/petgf-dense-roofs/inclines/matrix.json)
retain D's dense interface and vary contact gap and tree generation. Interface
density and the contact footprint selected by the tree algorithm are distinct.

The [accepted faucet-base arc result](https://github.com/derekbreden/homesodamachine/blob/2fe626524a2af57d1b057789d2359bd71bab89c9/hardware/printed-parts/faucet/finish-coupons/2026-10-15-edge-supports/base-mark2/physical-result/physical-result.json)
records the best observed underside and very easy snap-off in PET-GF at the
retained −15° pose using interrupted fin-wall arcs with release gaps away from
the most visible midpoint. Contact placement, release breaks and bed anchorage
belong to the specific edge geometry; this result does not establish other
features' finish or release.
