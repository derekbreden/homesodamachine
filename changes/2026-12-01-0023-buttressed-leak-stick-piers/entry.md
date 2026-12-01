---
title: Monolithic 100%-solid buttressed leak-stick piers on enclosure-front-bottom
lede: Replaces the two fragile vertical sump C-rails on enclosure-front-bottom with two 100%-solid monolithically buttressed piers featuring sloped longitudinal fins, 45° lower lateral wings, and a mitered top lead-in hopper, while keeping exact slot fit for the ordered HSM-0589 leak-stick PCBA.
date: 2026-12-01T00:31:00-06:00
commit: 44149045c6539f6d4e6b6db9c577d18b6f3fc6dd
model: manifold-layout/enclosure-assembly.step
---

## Context

On Mark1 `enclosure-front-bottom` job `1504595618`, the two thin `4.1 × 3.1 × 33.2 mm` vertical sump C-rails snapped right off the floor under light fingertip pressure (Canon video `A_0001C042A261201_001246DE_CANON.MP4`). Because `HSM-0589` (`leak-stick` PCBA, order `W2026112915138906`) is already fabricated, the replacement structure had to keep the exact board slot, bottom stand-off ledges, and open comb drainage window unchanged while becoming rigid and unbreakable in PET-GF15.

## Geometry

- **Monolithic buttressed piers (`basin.rs`):** Two mirror-symmetric piers rising from the sump and basin floor (`Z −3.18..+24.00 mm`, just below the leak-stick's upper shoulder so the full L-blade seats freely). Each pier carries a `6.00 mm` full-height solid backing, a `15.00 mm` sloped longitudinal fin ramping smoothly onto the basin floor (`Y 59.25 mm` fore / `117.55 mm` aft), and `45°` lower lateral buttress wings widening to `X 31.40..44.60 mm` (`13.20 mm` footprint below the compressor drum and condenser clearance envelope, pulled back `0.75 mm` clear of the fore and aft sump `R4` corners). [Open in 3D](https://homesodamachine.com/3d#step:manifold-layout%2Fenclosure-assembly.step?find=click%3A%20x%3D38.000%20y%3D88.400%20z%3D12.000)
- **Preserved board fit & hopper:** Keeps the exact `1.10 × 16.30 mm` (`0.15 mm` slip) vertical board slot (`X 38.30..39.40 mm`, `Y 80.25..96.55 mm`), `0.30 mm` bottom end-stop ledges at `Z −2.88 mm`, `13.70 mm` open comb drainage window (`Y 81.55..95.25 mm`), and a `45°` mitered top lead-in hopper, with zero penetrations through the sump floor.
- **100%-solid print region & checks:** Added a `100%` zig-zag solid infill modifier (`[31.0, 45.0, 59.0, 118.0, −6.0, 24.5]`) in `print_regions.rs` covering both piers and their floor roots. Verified `0.0 mm³` intersection volume against the compressor, condenser+fan, and leak-stick via `hsm_gap`, `0` `[bump]` findings in `geometry-lint`, and 6/6 review checks passing on the republished Mark1 `HSM-0078` print plan (`51.85 mm` minimum bed margin).
