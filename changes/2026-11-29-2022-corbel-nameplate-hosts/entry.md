---
title: Corbel all four rear nameplate insert hosts and keep their blind backing intact
lede: All four Ø12 mm rear nameplate insert hosts grow off back-top's inner rear wall on 45° ceiling-down corbels and remain whole past the cold-core relief, nested inside matching cold-core recesses with 0.25 mm clearance.
date: 2026-11-29T20:22:50-06:00
commit: da3c56b23625480f4c4f44170f1731abf2106554
model: printed-parts/enclosure/enclosure/enclosure.step
---

## What changed

- **45° ceiling-down corbels on all four nameplate insert hosts** (`snap_geometry.rs`): each Ø12 mm blind insert boss now sweeps upward at 45° (`+Y, +Z`) into the inner rear wall so its first ceiling-down courses land on the wall with zero exterior overhangs steeper than 45° (replacing the unsupported horizontal circular overhangs photographed on Mark1 job `1496124068`).
- **All four blind hosts preserved past `core_fit_pocket`** (`enclosure_back_top.rs`, `rear.rs`): `nameplate_receiver` now applies after `seam_fit_reliefs` so the cold-core wall relief no longer erases both lower insert hosts (which had left open Ø4.0 mm through-holes through a 4.39 mm wall for 5.7 mm inserts) or slices the bottom 4.45 mm and pilot edge off both upper hosts (removing the 0.001 mm thin-material lint finding at `Z253.651`).
- **Matching 45° corbel roofs on `foam-shell`'s lower clearance recesses** (`nameplate_clearance.rs`): the shell's closed recesses sweep at 45° to clear both lower corbelled hosts by `0.250 mm` (`0.000 mm³` overlap seated and along the closing slide) with zero overhangs steeper than 45° and zero supports. `foam-cap-lid-top` ends at `Z253.40` below the upper corbels and stays unchanged (`0.250 mm` clearance).
- **Print plans updated**: both `enclosure-back-top` (`HSM-0081`, Mark1, 98.4–99.8% solid host coverage through the corbel roots) and `foam-shell` (`HSM-0018`, Mark2, support-free) are re-sliced, reviewed and published to the Print tab.

Derek asked: *"These (close up) did not print well and should have been chamfered/corbeled, please fix them and tell me if our repo guides agents well enough already to avoid this in the future, with relevant instructions under the relevant conditions/circumstances not spammed to every agent always."*
