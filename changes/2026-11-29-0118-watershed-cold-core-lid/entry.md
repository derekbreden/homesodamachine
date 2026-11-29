---
title: Add watershed gutter wings, PCB cofferdam, and front drain scupper to cold-core lid
lede: Outboard east and west gutter wings, a 2.5 mm PCB cofferdam, and monotonically sloped channels route all 29 above-core wet points through one front scupper onto the front-bottom watershed basin.
date: 2026-11-29T01:18:19-06:00
commit: 6e4e34e25
model: printed-parts/cold-core/foam-cap/foam-cap-lid-top.step
---

Integral support-free watershed geometry is folded into `foam-cap-lid-top` (`HSM-0020`), completing the upper half of the machine's drainage path into `enclosure-front-bottom`'s watershed basin and `HSM-0589` leak-stick sump:

- **Outboard gutter wings (`|X| = 90.2 → 97.8 mm`, flat on `Z 246.0 mm`):** Close both `8.3 mm` side lanes under V-A, V-K, and the DIGITEN soda meter while keeping `0.7 mm` clearance to `enclosure-back-top` (seated and swept `ΔY = −20/−90/−180 mm`) and tapering aft of `Y 456.8` for its R12 corners. Four `2.3 mm` solid dams seal the side M5 screw counterbores while preserving `Ø9.0 mm` vertical driver access.
- **PCB cofferdam & sloped channels:** A `2.5 mm` raised curb (`Y 284–286`, `X 19.5–21.5`) shields the controller PCB and front-west WAGO wells. Sloped troughs and wet-deck aprons keep all six conduit bores on proud `Z 253.4 mm` dry islands, with the rear collector at `Y 449.5–452.8` leaving a `1.90 mm` solid wall ahead of rear M5 #4.
- **Front drain scupper (`X 51.25–54.25, Y 182.6, Z 247.2`):** Centered between `wago-sensors` and front M5 #1, discharging down the front core face onto `enclosure-front-bottom`'s `5.40%` east coaxial cone into the `HSM-0589` sump.
- **Zero added supports and fixed PET-GF cooling:** Both Mark1 and Mark2 Textured PEI slices retain the single `b_channel` tree support and `+0.04 mm` large-surface Z trim (`G29.1 Z0.02`), while `cooling_foundation.rs` now suppresses spurious 70% fan on internal top-shell bridges over 15% gyroid (cutting fan-on extrusion time from `320.3 min` to `5.68 min`).

Derek: *"I'd like to review the print (view mode) on homesodamachine.com first so please implement it."*
