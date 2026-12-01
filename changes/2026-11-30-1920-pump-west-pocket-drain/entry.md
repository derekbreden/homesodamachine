---
title: Chamfered west drain channel empties the pump snap-cap pocket
lede: Cuts a monotonically sloped chamfered channel from the pump west snap-cap pocket into the west perimeter trough, eliminating a 1.18 mL closed standing-water trap on foam-cap-lid-top.
date: 2026-11-30T19:20:02-06:00
commit: 8b00e954eddc70513a8d5ddad957fc6f465bc5c6
model: printed-parts/cold-core/foam-cap/foam-cap-lid-top.step
---

## Context

The pump west snap-cap wing pocket sat 3.06 mm below the lid deck with no outlet, forming a 1.18 mL closed basin (while the east pocket already drained into Reservoir A's air passage).

Derek: *"Oh, the 'cost of one extra set of edges' - yes, understood - precisely the sort of thing we should calibrate on - and I do consider the additional edges as a cost, and there is a payment on that cost, a purpose, a need - one that I can understand now that you've explained it, and one that is at least possible to infer, and likely to be inferred by a subject matter expert. Yes, proceed, cut the channel and do all else that is needed."*

## Geometry

- **Chamfered lateral drain (`pump_west_drain`):** Runs across the open west deck from the pocket floor (`Z 250.34 mm`) down a 3.4% grade into the west perimeter trough (`Z 249.21 mm`), with a `2.0 mm` flat bottom, `41°–50°` chamfered walls, and `≥ 3.21 mm` solid PET-GF backing over the flat `Z 246.0 mm` bed face. [Open in 3D](https://homesodamachine.com/3d#step:manifold-layout%2Fenclosure-assembly.step?find=click%3A%20x%3D-73.500%20y%3D392.300%20z%3D250.900)
- **Junction alignment & clearances:** The south deck edge sits flush with the pocket's fore wall (`Y 387.82 mm`, zero lip), `8.22 mm` aft of the fore west M5 dam and `5.67 mm` fore of the pump discharge clip root.
- **Verification:** `geometry-lint --classes ponding --all` dropped from 9 to 8 closed basins (removing the 1.18 mL pump pocket completely, leaving only the 4 upright WAGO wells and 4 blind PCB insert pilots); `geometry-lint --all` stayed at 48 baseline findings with zero new slivers, steps, bumps, or thin walls; Mark2 print plan re-sliced support-free with 7/7 review checks passing.
