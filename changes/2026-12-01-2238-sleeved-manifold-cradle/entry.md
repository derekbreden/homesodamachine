---
title: PET-sleeved J1/J2 manifold trunks and stacked cold-core lid cradle
lede: Modeled 1/2 in (J1) and 1/4 in (J2) PET braided mesh jackets route over and under V-B's inlet into a single open-top stacked U-cradle on foam-cap-lid-top, with zero overlap across all 735 solids.
date: 2026-12-01T22:38:36-06:00
commit: f63c60c1f1c2cca806ca3d95d28f250e79918b49
model: manifold-layout/enclosure-assembly.step
---

Derek spotted that the prior 3-lane bare-wire comb on `foam-cap-lid-top` treated the eleven front-manifold leads as bare loose wires and scrambled `J1` and `J2` leads across shared slots, asking to "focus on fixing the root causes here, and build the foundation from the bottom up, and carry that through everywhere."

## Canonical sleeve policy and modeled 3D PET jackets

- PET braided mesh sleeves cover only the two multi-ribbon front-going manifold trunks: `terminal-manifold-a-trunk-jacket` (`J1` / `HSM-0343`, 7 front-going leads `COM` and `OUT3`–`OUT8` in `1/2"` PET mesh, `OD = 7.5 mm`, `ID = 5.6 mm`, `~252 mm` sleeved) and `terminal-manifold-b-trunk-jacket` (`J2` / `HSM-0344`, 3 front-top leads `COM`, `OUT1`, `OUT2` in `1/4"` PET mesh, `OD = 6.0 mm`, `ID = 4.4 mm`, `~188 mm` sleeved).
- Single-ribbon looms (`J3`, `J5`, `J6`, `J9`, `J11`, `J13`), immediately branching sensor harnesses (`J4/J8`, `J7`), and `J2-FAN` run as bare flat black silicone ribbon end to end; unused `3/4"` PET sleeve (`B074GMCGZX`) moved from the BOM to bench stock.
- `J1` routes west of `valve-v-b` (`X = 18.0 mm`), crosses over V-B's low fore inlet (`Y = 213.5 mm`, `Z = 294.6 mm`, clear of `funnel-frame` at `+1.54 mm`), and drops into the cradle's lower tier (`Z = 258.8 mm`). `J2` drops west of V-B and crosses under V-B's inlet (`Y = 212.5 mm`, `Z = 266.8 mm`, `+1.17 mm` from `J1`) straight into the cradle's upper tier (`Z = 266.8 mm`). Bare `J2-FAN` rides beside `J1` and nests in the cradle's east cusp (`X = 80.2 mm`, `Z = 263.1 mm`).
- Both sleeves stop at `Y = 185.0 mm` immediately ahead of the cradle so the bare leads fan out into `wago-mana` and `wago-manb`. All four updated cable/jacket solids report `0.000 mm³` overlap across all 735 machine solids.

## Stacked open-top U-cradle on `foam-cap-lid-top`

- Replaces the 3-lane comb with a single open-top U-cradle (`X = 70.0..84.4 mm`, `Y = 185.2..200.7 mm`, `Z = 253.4..274.2 mm`) sized around the real sleeved trunks: `8.4 mm` bore with an analytic `R4.20 mm` semicircular floor, `3.0 mm` solid walls, opposed support-free `45°` `1.5 mm` beaks (`5.4 mm` mouth with `1.0 mm` nose lands), and `1.2 mm` `45°` exterior root feet, backed by a 100% solid zig-zag infill modifier in `fore-snap-print-regions.json`.
- Clears `wago-mana/1` by `+2.408 mm` and `wago-manb/1` by `+6.466 mm`; `geometry-lint` reports zero `[thin]`, `[ledge]`, `[overhang]`, `[narrow]`, or `[stair]` findings in the cradle region.
- Reconciled across `hardware/assembly/cable-assemblies.md`, `hardware/assembly/wiring.md`, `hardware/wiring/ac-wiring-schedule.md`, `hardware/wiring/README.md`, `hardware/ledger/bom.md` (Wiring Harness $35.61 → $33.95), and the `/cost#j2-harness` interactive workbench.
