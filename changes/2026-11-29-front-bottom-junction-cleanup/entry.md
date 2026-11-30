---
title: Front-bottom corner cradle relief, aft pocket shelves, and MQ-6 plinth cleanup
lede: Extends the front-east condenser corner relief flush to the east flank wall, removes both phantom aft floor-pocket shelves, and merges the MQ-6 rail plinths into one continuous base.
date: 2026-11-29T21:51:44-06:00
commit: b9973d101
model: manifold-layout/enclosure-assembly.step
---
Extends `column_relief` and `column_relief_rise` in `quadrants/columns.rs` flush to `front_bottom_flank_face()[1]` (`X = 98.5 mm`) using an oversized non-coplanar cut envelope and matching `cond_cradle`'s 45° slot roof elevation, removing the `1.0 mm` east-wall overhang lip, the `0.000 mm` pinch at `(91.1, 20.7, 153.0)`, and the stepped notch on the lower corner pedestal.

Derives the aft handhold keep-out bounds in `quadrants/liner.rs` from `handholds::band_x()` (`|X| = 90.75 mm`) and `handholds::handhold_y()` instead of hardcoded `|X| = 78.0 mm`, removing both `12.75 × 5.05 mm` phantom raised shelves on `enclosure-front-bottom` and mitering `west_ramp` cleanly into `aft_skirt` along one valley crease on `enclosure-floor-liner`.

Merges the fore and aft MQ-6 card rail footprints in `bay_footprint()` into one flat `Z = −0.35 mm` rectangular plinth, removing four interior pocket corners on `enclosure-front-bottom` and the protruding TPU finger between the rails on `enclosure-floor-liner`.

Derek: "Actually, apologies, let's make that audit on enclosure front bottom please, the other thing we are planning to print next, it worries me most." / "I don't want to be involved in the iterations - if there is an obvious fix then please just make it - if you have something that involves trade-offs then bring that to me."
