# Flavor-fill funnel cover

The black PETG cover closes the silicone funnel between fills. Its solid plate
rests on the silicone apron at Z358.
Its fitted top is Z361, 6 mm above the rigid enclosure roof. A locating
skirt enters the existing mouth and locates the cover sideways. The plate rests
on the silicone brim under gravity. Lift the broad front edge to remove it
before pouring or lifting the silicone out for cleaning. Press it down until
the plate rests evenly on the brim after the fill is complete.

![The cover's underside, locating skirt and broad front lifting edge](underside.png)

The front edge extends beyond the brim toward the display. A shallow recess
under that edge gives fingers a grip without opening a hole through the plate.
A lead-in guides the skirt into the mouth, leaving clearance all around.

The cover lifts off vertically, so the refill does not require a horizontal
slide or a hinge swing under the sink bowl. Its removed height does not enter
the bottle's filling envelope.

## Water and cleaning

Direct overhead drips and debris meet the plate instead of the open bowl.
Runoff leaves at the plate perimeter onto the funnel's continuous silicone
apron, which covers the exposed frame joints and reaches the exterior sides.
The apron's flat underside rests on the roof.
Remove external water and debris
before opening it, and clean both faces separately from the funnel.

Plain PETG is used for this part's underside and mouth-contacting skirt.
The print and material have no food-contact qualification. Prusa's
[PETG guidance](https://help.prusa3d.com/article/petg_2059) identifies the
cleaning limits of layered prints; the resin name alone does not qualify the
finished surface. Installed retention, drip exclusion, cleaning and repeated
removal remain physical observations, not results of the CAD checks.

## Manufacture and evidence

The [funnel cover](https://homesodamachine.com/parts#material:HSM-0071?view=print)
prints alone in black PETG on Mark1. The print STEP and STL place the complete
flat exterior on the bed, with the skirt growing upward. Use a 0.20 mm first
layer, 0.24 mm layers, three walls and 100% infill. The underside and skirt
print without supports. Inspect the thinner strip under the front edge after
printing.

The [print plan](prints/2026-12-18-funnel-cover-mark1/print-plan.json) links
the [editable project](https://homesodamachine.com/print-archive/e2a9119d9b0b69f8aac01b0d35551767fab701db/funnel-cover-petg.3mf)
to its [native slice](https://homesodamachine.com/print-archive/4925b8df012bd4a3229d9c719a47b569d95cf687/funnel-cover.gcode.3mf)
and replay. The [slice review](native-slice-review.json) records the material
preset, solid infill and support-free paths. Physical fit and drip exclusion
remain unqualified.

[`prepare_print.rs`](prepare_print.rs) writes the project and slices it offline,
never contacting a printer. The slice must lay only the cover's roads, from the
left hotend, with no supports and its second layer standing on its first:

```sh
tools/run -- cargo build --release --locked -j 2 --manifest-path tools/hsm/Cargo.toml -p hsm-print-prep --bin funnel-cover-print-project
tools/run -- tools/hsm/target/release/funnel-cover-print-project
```

The [native check](geometry-check.json) identifies the cover, funnel and
assembly exports it measures. It checks the solid plate, silicone clearance,
surrounding hardware clearance and vertical removal within that artifact scope. It does not measure
friction, silicone distortion, deposited watertightness or lifetime.

The post-publication [mesh review](mesh-review.json) identifies the lifting
recess, the continuous skirt lead-in and the nominal 3 mm plate at the
thickness ranking's cutoff. The
[lint answers](../../lint-answers/zone-c/funnel-cover/funnel-cover-print.lint-answers)
record these locations and their functions. The recess stays outside the mouth.

```sh
tools/run -- cargo build --release --locked -j 2 --manifest-path tools/hsm/Cargo.toml -p hsm-funnel
tools/run -- tools/hsm/target/release/funnel-cover
```

`funnel-cover.step` and `funnel-cover.stl` use the assembled seating datum.
`funnel-cover-print.step` and `funnel-cover-print.stl` use the flat exterior bed face. The appliance places
the cover on the mouth's plan center and Z358 silicone seating plane.
