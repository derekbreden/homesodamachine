---
title: Solid inward eave ramps and 45° chamfered troughs on the cold-core lid
lede: Solid inward-sloping eave ramps, 45° chamfered drainage channels, and a chamfered 1.6 mm PCB berm on foam-cap-lid-top.
date: 2026-11-29T20:27:37-06:00
commit: a47f7e39e11f49c6276488a26ee1a22e34ac268c
model: printed-parts/cold-core/foam-cap/foam-cap-lid-top.step
---

## Context

On Mark2 job `1502085797` (`2026-11-29-watershed-lid-mark2`), bed lifting occurred at the front-west corner, the rear edge, the mid-west wing step, and along a visible crease across the underside at the transverse trench.

Derek: *"In any case, what you'll see in the video I think points pretty clearly at the lip (screenshot in red) as the cause of much lifting, it is adding that not wide (in xy) structure on top of the thin (~3 - 6 mm) foundation that causes lift from that tiny wall . So, I wonder, can we simply remove them? Do we need a ramp from outside in? or vice versa?"*

Derek: *"Honestly even these edges are causing lifting on those lower layers, and if we had a chamfer here instead."*

## Geometry

- **Outboard eave ramps (`|X| = 90.2 → 97.8`):** East (`Z 252.0`) and west (`Z 250.0`) eaves slope inward from a `1.0 mm` outer crest land (`|X| = 96.8–97.8`) down into a `1.4 mm` trough bottom, with 45° chamfers rising back to the `Z 253.4` deck and 45° front plan tapers (`Y 222.0–226.3` east, `Y 285.5–289.8` west).
- **Chamfered gravity channels (`Z 251.6 → 248.4`):** Monotonically falling chamfered trapezoidal troughs across `transverse` (`1.5 mm` bottom at `Z 249.05→248.85`, ~50° flanks within `Y 286.0–294.4`), `pump_drain`, `rear_trench`, `east_turn`, `collector_basin` (`Z 248.50`), `front_cross`, and `front_scupper` (`5.0 mm` top mouth at `X 47.25–52.25`, `2.40 mm` floor at `Z 248.40`, `≥ 3.2 mm` solid walls to `wago-sensors` and M5 #1).
- **PCB cofferdam berm:** `1.6 mm` tall (`Z 253.4 → 255.0`), `3.4 mm` base tapering to a `1.0 mm` crest along `Y 282.6–286.0` and `X 18.4–21.8`.
- **Measured clearances:** `0.000 mm³` overlap against `enclosure-back-top` (seated and swept `+20/+90/+180 mm`), `enclosure-front-top`, `foam-shell`, and `pcba`; `fore-snap-print-regions.json` updated.
