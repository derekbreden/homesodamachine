---
title: R1.5 mm inboard wing-root fillets on the drain elbow cradle
lede: Continuous concave fillets remove the sharp 90° snap-wing root notches while keeping the 1.30 mm wing compliance and rotating the cradle fore-face down (X +90°) for support-free XY-fiber printing.
date: 2026-12-01T01:17:25-06:00
commit: e2f4465b50a9340ad8efc0f0b81e442a121c4e6a
model: printed-parts/zone-c/funnel/elbow-cradle.step
---

Both snap wings on `elbow-cradle` (`HSM-0073`) meet the top deck with symmetric `R1.5 mm` concave inboard root fillets (`WING_ROOT_FILLET` in `hardware/printed-parts/zone-c/numbers/cradle.rs`) along their full Y length, leaving `4.203 mm` of flat deck clear of the elbow pocket and `7.34 mm` below `funnel-frame`'s catch web (`0.000 mm³` interference with `funnel-frame` and `funnel-drain-union`).

- Retains the uniform `1.30 mm` wing thickness from the accepted snap insertion trial (`hardware/printed-parts/zone-c/funnel/README.md`).
- Prints on its flat fore face (`X +90°`, elbow mouth facing upward) with 3 Classic walls and 100% zig-zag solid infill, placing the root fillets, wings and hooks in the XY build plane with zero supports.
