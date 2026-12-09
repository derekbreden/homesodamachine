---
title: Monolithic 45° handholds aft of the Y seam and bed-rooted lower piers
lede: Lifting handholds now sit wholly inside back-bottom (Y 230..310 mm) with planar 45° mitered arches, while both front Y-seam piers stand solid on the print bed with support-free stepped M5 counterbores.
date: 2026-12-09T15:30:49-06:00
commit: 2527c01ec5aa0df6ae3351b15b8f65526cc00010
model: printed-parts/enclosure/enclosure/enclosure.step
---

## Why this changed

On Mark2 job `1539243921` (`enclosure-back-bottom`, reviewed in Canon clip C057), straddling the 80 mm lifting handhold across the `Y = 200.0` seam left a 14.65 mm floating 45° corbel cantilever sliced in half by the Ø9.0 mm lower Y-joint screw bore—creating an un-supportable knife-edge fang on both flanks and a deep front-corner bed cut-in where the west corner lifted off bare Textured PEI.

Derek asked to reconsider the geometry to avoid trying to support that tiny point, add our heavy snap-off perimeter brims, and start a new print.

## What changed

- **Monolithic aft handholds (`Y 230..310 mm`):** Both 80 mm lifting handholds move completely aft of the Y-seam overlap into `enclosure-back-bottom` (closer to the appliance's loaded center of gravity) and switch from rounded horizontal-tangent arches to planar 45° end bevels mitered cleanly into the 45° lifting corbel, eliminating all handhold supports.
- **Bed-rooted front Y-seam piers (`Y 200.15..217.80`):** Both lower Y-joint knuckles extend straight down to the print bed (`Z -6.0 mm`) across `|X| 90.75..107.50`, eliminating the hanging seam-lip fang, the front-corner cut-in, and both front-corner tree supports.
- **Support-free M5 screw counterbores:** Each vertical Ø9.0 mm lower Y-stack counterbore rises straight from the bottom face to `Z 60.8 mm` and transitions to Ø5.4 mm through a 2-layer stepped bridge (`0.28 mm` per step), keeping the 67 mm blind bore completely support-free.
- **Matched bottom mating fit:** `front-bottom`'s floor tongue and basin seam pad narrow cleanly to `|X| <= 90.50` (`0.250 mm` running fit verified across all 11 `front-bottom ↔ back-bottom` mating patches), and `front-bottom` loses its split rear handhold cutout for an unbroken vertical Y seam down to the bed.
