---
title: Solid inward eave ramps and 45° chamfered troughs on the cold-core lid
lede: Replaces the thin 1.4 mm outer gutter lips, 90° vertical channel walls, and thin full-width transverse hinge floor with solid inward-sloping eave ramps and chamfered V-troughs to reduce PET-GF warping lift.
date: 2026-11-29T20:27:37-06:00
commit: a47f7e39e11f49c6276488a26ee1a22e34ac268c
model: printed-parts/cold-core/foam-cap/foam-cap-lid-top.step
---

## Why

Today's Mark2 watershed lid print (`2026-11-29-watershed-lid-top`, job `1502085797`) lifted along the front-west corner, rear edge, mid-west step, and full-width transverse trench line. The narrow 1.4 mm freestanding outer gutter lips, sharp 90° vertical channel step-ups, and 1.2–2.4 mm thin trough floors concentrated cooling contraction along sharp lines and created a full-width living hinge across `Y = 286.5–293.5`.

Derek asked to replace the thin outer lips and sharp vertical step edges with gradual inward-sloping ramps and chamfers.

## What changed

- **Outboard eave ramps (`|X| = 90.2 → 97.8`):** Replaced the freestanding 1.4 mm vertical outer walls on both east (`Z 252.0`) and west (`Z 250.0`) wings with solid inward-sloping eave ramps starting from a 1.0 mm printable outer crest land (`|X| = 96.8–97.8`), paired with 45° upward-inward chamfers back up to the `Z 253.4` deck and 45° front plan tapers eliminating the sharp 90° wing steps.
- **Chamfered gravity channels (`Z 251.6 → 248.4`):** Replaced every vertical-walled rectangular trough (`transverse`, `pump_drain`, `rear_trench`, `east_turn`, `collector_basin`, `front_cross`, `front_scupper`) with monotonically falling chamfered trapezoidal/V-troughs. The transverse floor rises from 1.8–2.4 mm across a 7.0 mm slot to a narrow 1.5 mm apex at 2.85–3.05 mm flaring ~50° back to full 7.4 mm slab thickness, and the front collector/scupper floor doubles from 1.2–1.3 mm to 2.4–2.6 mm while keeping the 5.0 mm scupper top mouth and ≥ 3.2 mm solid walls to `wago-sensors` and M5 #1.
- **PCB cofferdam berm:** Replaced the 2.0 × 2.5 mm vertical fin with a wider, chamfered 1.6 mm berm (`3.4 mm` base to `1.0 mm` crest).
- **Verified clearances:** `0.000 mm³` overlap against `enclosure-back-top` (seated and swept +20/+90/+180 mm), `enclosure-front-top`, `foam-shell`, and `pcba`; `fore-snap-print-regions.json` regenerated.
