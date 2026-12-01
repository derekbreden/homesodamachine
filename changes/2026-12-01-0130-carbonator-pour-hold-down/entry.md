---
title: Four tapered carbonator hold-down legs on the cold-core pour rails
lede: Integral full-depth arms and 2.7° tapered legs on pour-rail-left and pour-rail-right seat on the recessed carbonator top plate to hold the empty vessel down during the open-body foam pour.
date: 2026-12-01T01:32:50-06:00
commit: e9d64b91218dbf4432869f936591f7e3c00c35a6
model: cold-core-layout/cold-core-pour.step
---

Both temporary cold-core pour rails (`pour-rail-left`, `HSM-0586`; `pour-rail-right`, `HSM-0587`) carry two tapered carbonator hold-down legs each (`CARBONATOR_HOLD_DOWN_STATIONS` in `hardware/printed-parts/cold-core/foam-shell/numbers.rs`), bolted down with the same eight existing M5 × 100 lid screws.

- Full-depth `14.4 mm` arms run flush with the rail spine underside (`wall`) to four stations surrounding the vessel axis (`[31, 30]`, `[-25, 38]`, `[-30, -36]`, `[12, -45]`), where `2.7°` tapered posts (`r = 5.5 mm` to `3.25 mm`) seat flush on `carbonator::TOP_PLATE_Z[1]` (`178.05 mm`).
- Cleared with `0.000 mm³` overlap in `cold-core-pour.step.mesh`: `11.4–12.8 mm` inside `carbonator-tube`, `9.27 mm` off `prv-shroud`, `11.58 mm` off `carbonator-elbow-prv`, `15.21 mm` off `carbonator-elbow-water-in`, `20.78 mm` off `carbonator-earth-screw`, `10.20 mm` off `line-co2-in`, and `> 10 mm` clear of the `sensor-cable` loom.
- Both rails print upside down on Mark 2 without supports (`259` layers, `21.19 mm` minimum bed margin, `0` support moves) and lift straight upward after foam cure.
