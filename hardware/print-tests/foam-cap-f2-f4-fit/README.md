# Foam-Cap Lid F2–F4 Fit & Strength Coupon Plate

Four-piece Mark 2 fit and strength coupon plate matching the redesigned [`foam-cap-lid-top`](../../printed-parts/cold-core/foam-cap/README.md) (`HSM-0020`) features in exact production Z orientation and local 100%-solid zig-zag deposition.

## Pieces

1. **`f2-flavor-a-corbel`** (`13.2 × 20.1 × 21.0 mm`): Exact `flavor_a` clip (`X = 24.7–32.7`, `8.0 mm` span) carried off a mini V-B wall stub (`Z = 278.65–299.65`) by a continuous `49.1°` self-supporting corbel (`Z = 284.6–294.5`), fore jaw fused square into V-B, `2.00 mm` aft free jaw offset `+0.15 mm` for `4 mm` black LLDPE (`Ø4.10 mm` bore).
2. **`f4-flavor-b-plinth`** (`19.1 × 24.0 × 20.8 mm`): Exact `flavor_b` clip (`16.0 mm` span, `2.00 mm` twin jaws, `Ø4.10 mm` bore) over its monolithic west plinth buttress (`11.05 × 16.0 mm` root footprint) on a `7.4 mm` lid-thickness pad.
3. **`f3a-manifold-3lane`** (`24.6 × 23.5 × 18.85 mm`): Option A ultra-low 3-lane `[4+4+3]` manifold cable bank (`11.45 / 11.45 / 9.60 mm` tall above deck, `2.50 mm` walls, `2.20 mm` slots, analytic `R1.10` U-floors, `0.75 mm` retaining beaks, `15.5 mm` span) on a `7.4 mm` lid-thickness pad.
4. **`f3b-level-hook`** (`20.7 × 24.0 × 20.7 mm`): Lowered 5-lead rear level hook (`13.30 mm` tall above deck, `3.00 mm` walls, `2.20 mm` slot, analytic `R1.10` U-floor, `0.75 mm` retaining beak, `+4.5 mm` `45°` east buttress with `0.8 mm` deck toe) on a `7.4 mm` lid-thickness pad.

## Rebuild

```sh
tools/run -- cargo run --release --locked --manifest-path tools/hsm/sandbox/Cargo.toml --example foam-cap-f2-f4-fit
tools/run -- tools/hsm/target/release/enclosure-print-prep foam-cap-f2-f4-fit --slice --review --output hardware/print-tests/foam-cap-f2-f4-fit/prints/mark2
```

## Mark 2 Test Print (2026-12-01)

- **Job**: Mark 2 task [`1512631790`](prints/mark2/2026-12-01-foam-cap-f2-f4-fit-mark2-e85deeba/launch.json), launched `2026-12-02T02:45:41Z` (`88` layers, `34 min`, `17.07 g`, `0` supports).
- **Archive**: [`2026-12-01-foam-cap-f2-f4-fit-mark2-e85deeba.gcode.3mf`](prints/mark2/2026-12-01-foam-cap-f2-f4-fit-mark2-e85deeba/2026-12-01-foam-cap-f2-f4-fit-mark2-e85deeba.gcode.3mf) (`PET-CF #161616`, left `0.4 mm` hardened Standard nozzle, Textured PEI, `G29.1 Z0` + `G29.1 Z0.08`, `101.1 mm` min bed margin, 100% zig-zag solid modifier `3.0 mm` into each root).
- **Result**: [`physical-result.json`](prints/mark2/2026-12-01-foam-cap-f2-f4-fit-mark2-e85deeba/physical-result.json) — `FINISH` (`88/88` layers, `0` errors). Derek (`2026-12-01`): *"Tube fit verified good on that last print from mark 2."* (`f2-flavor-a-corbel` and `f4-flavor-b-plinth` accepted; `f3a-manifold-3lane` superseded by the stacked PET-sleeved U-cradle in `f63c60c1f`).

## Bench Check

1. **`f2-flavor-a-corbel`**: Snap `4 mm` black LLDPE into the `2.00 mm` single-free-jaw clip; confirm firm retention without over-pinching the tube, clean support-free `49.1°` corbel underside, and high resistance to downward/sideways thumb force.
2. **`f4-flavor-b-plinth`**: Snap `4 mm` black LLDPE into the `16 mm` twin-jaw `2.00 mm` clip; compare snap effort against `f2` and test lateral thumb load against the west plinth buttress.
3. **`f3a-manifold-3lane`**: Press `22 AWG` insulated leads (`Ø1.7 mm`) into the 3 low slots (`[4+4+3]`) past the `0.75 mm` beaks; confirm smooth seating in the `R1.10` U-floors, reliable retention, and solid resistance to thumb flex on the `2.5 mm` walls.
4. **`f3b-level-hook`**: Press 5 `22 AWG` leads into the lowered slot and check thumb/wrench-bump resistance against the `+4.5 mm` east buttress.
