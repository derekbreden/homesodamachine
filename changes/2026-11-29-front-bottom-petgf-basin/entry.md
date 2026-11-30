---
title: Monolithic PET-GF front-bay drainage basin and TPU floor liner retirement
lede: Replaces the flat liner pocket and separate drop-in TPU floor liner (HSM-0590) with a monolithic four-surface PET-GF15 drainage basin, flush aft skirt, and integral leak-stick C-rails molded directly onto enclosure-front-bottom (HSM-0078).
date: 2026-11-29T22:42:30-06:00
commit: cc4f4b8a9
model: manifold-layout/enclosure-assembly.step
---
Replaces `quadrants/liner.rs` and the separate drop-in TPU 90A floor liner (`enclosure-floor-liner`, `HSM-0590`) with `front_bottom_drainage_basin` in `quadrants/basin.rs` on `enclosure-front-bottom` (`HSM-0078`).

Four continuous surfaces — a `1.60%` under-compressor recessed cone centered on the sump at `(35.5, 91.0)`, an `8.55%` west flank ramp (`Z +2.00 mm`, `1.00 mm` below the MQ-6 PCB), a `7.91%` east condenser-bay ramp (`Z +2.05 mm`, `6.95 mm` below `condenser+fan`), and a `21.8%` aft core-front skirt — meet along zero-step miter valleys with no vertical cliffs, no post collar rings, and no `0.30 mm` perimeter drop-in gap. The aft skirt meets `core_floor.top` (`Z +2.05 mm`) flush at `Y = 182.60`, widening the PET-GF wall ahead of all three aft M5 counterbores from `1.30 mm` to `12.30 mm`, and raises both `0.55 mm` core-stop moats flush to `+2.05 mm` (`0.35 mm` below `foam-shell`).

The central-aisle `14 × 22 mm` (`R4`) sump keeps the exact `Z = −3.18 mm` floor (`2.82 mm` solid PET-GF15) and `HSM-0589` leak-stick pose (`Z = −2.88..+53.12 mm`), with integral support-free PET-GF15 C-rails and `0.60 mm × 45°` flat-top lead-in chamfers. Slicing on Mark1 thickens `front-bottom`'s top skin to `8` layers / `1.9 mm` (`1.92 mm` solid) directly over `15%` gyroid infill (`25.5 h`, `690.9 g`, `0` warnings, `5` support bodies).

Derek: "Upon further consideration, I'd like to go down the PET-GF path for this surface first - and we can consider the difficulty of printing TPU in that shape later. And regarding full thickness solid infill, I'd rather not, because of how difficult that has been to print (solid infill at large volume). I'd like you to consider simply thickening the solid surface a bit there, the top layers, a reasonable amount like 0.50 mm or 1.00 mm. To say what I just said a different way, drop the TPU, redesign it for PET-GF only, thicken the PET-GF surface on top of the infill there instead of solid infill entirely as you suggested."
