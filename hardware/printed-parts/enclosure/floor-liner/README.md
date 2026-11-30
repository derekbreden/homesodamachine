# Front-Bay TPU Floor Basin Liner (`HSM-0590`)

Monolithic, 100%-solid **Bambu TPU 90A** drop-in waterproof drip pan and leak-sensor carrier for the enclosure's front refrigeration bay (`enclosure-front-bottom`, `HSM-0078`).

## Geometry & Sealing

- **Seat & drop-in fit:** Sits dead-flat on `enclosure-front-bottom`'s uniform recessed pocket floor (`Z = -4.20 mm`, keeping `1.80 mm` solid PET-GF15 above `Z = -6.00 mm`) with `0.30 mm` uniform lateral drop-in clearance against all walls, front corner pillars, core corner stops, condenser aft east mount, condenser front slot cradle, and MQ-6 west cradle plinths.
- **Watertight 100%-solid sump:** `14 × 22 mm` (`R4`) central-aisle sump pocket centered at `(X +35.5, Y 91.0)` with a **`1.02 mm` solid TPU floor** (`Z = -4.20 → -3.18 mm`, five fused solid layers on Mark2's 0.6 mm nozzle: `0.30 + 4 × 0.18 mm`), `0.80 mm` rim depth (`Z = -2.38 mm`), and zero holes or seams through the sump floor.
- **Compound-slope watershed:**
  - Under-compressor recessed cone: `1.62%` (`0.93°`) from `Z = -2.38 mm` (`r = 6.5 mm`) to `Z = -0.35 mm` (`r = 131.7 mm`), keeping `≥ 0.35 mm` air clearance below the compressor baseplate (`Z = 0.00 mm`).
  - East & aisle coaxial cone (`X ≥ 27.5`): `5.40%` (`3.09°`) capped at `Z = +2.00 mm` (`≥ 7.0 mm` clear under the suspended condenser at `Z = +9.0 mm`).
  - West flank ramp (`X ≤ -70.0`): `8.2%` (`4.7°`) from `Z = +2.00 mm` down to `Z = -0.35 mm` (`1.00 mm` clear under the MQ-6 card at `Z = +3.0 mm`).
  - Aft core-front skirt (`Y ≥ 171.6`): `19.1%` (`10.8°`) from `Z = +1.75 mm` (`0.30 mm` below the cold-core seat at `Z = +2.05 mm`) down to `Z = -0.35 mm`.
- **Integral aft cold-core wiper lip:** Across `X = -65.5..+65.5` (clearing the core front stops at `|X| = 66.5` by `1.00 mm`), a self-supporting `45°` flexible TPU lip steps aft above `core_floor.top` (`Z = +2.05 mm`) from `Y = 182.30 mm` to `Y = 182.58 mm` (`Z = +2.43..+5.50 mm` with a `45°` top shedding bevel). It keeps full `0.30 mm` drop-in clearance inside the PET-GF pocket while making gentle soft wiping contact against the `0.11 mm` 3M 3340 foil tape on the cold-core front face (`Y = 182.60 mm`), routing lid-scupper runoff onto the TPU basin rather than into the drop-in perimeter gap.
- **Integral post-sealing collars:** Four raised `2.00 mm`-wall TPU sleeves (`R 8.15 mm` OD, `R 6.15 mm` / `Ø12.30 mm` drop-in bore over the four `Ø12.0 mm` compressor posts) rise to `Z = -0.35 mm` — standing proud above the surrounding sloped floor everywhere so liquid routes around every post without reaching a bore seam.
- **Monolithic leak-stick C-rails:** Two vertical support-free C-rails (`X 36.50..40.60`, fore `Y 78.45..81.55`, aft `Y 95.25..98.35`, `Z = -4.20..+30.00`, `1.80 mm` compressor-side and Y-spine walls, `1.20 mm` condenser-side wall, fore/aft base buttresses along `Y 74.45..78.45` and `98.35..102.35`, `0.30 mm` bottom stops at `Z = -2.88 mm`, `45°` top lead-in bevels) capture the `HSM-0589` capacitive leak-stick PCBA (`X 38.45..39.25, Y 80.40..96.40, Z = -2.88..+53.12 mm`) with `0.15 mm` slip fit, a `13.70 mm` open comb window (`1.65 mm` clear of `C_sense`/`C_ref` on each side), `~2.00 mm` upper-tab clearance to the vibrating compressor bell, and built-in elastomeric isolation.

## Printing

- **Printer & hotend:** Mark2, fixed right `0.6 mm` Standard nozzle, glued Engineering Plate, no supports (`enable_support: 0`), `100%` solid zig-zag infill, `0.30 mm` first layer + `0.18 mm` layers.
- **Filament:** Black Bambu TPU 90A (`#161616`), using the proven TPU 90A flat-seal profile (`hardware/printed-parts/prototype-gaskets-2026-10-08/white90-faucet/2026-10-08-faucet-counter-gasket-white-tpu90a-right06-engineering-mark2.profile.json`).
- **Orientation:** Exported underside (`Z = -4.20 mm`) sits dead-flat on the bed; all slopes, post collars, and C-rails build upward with zero overhangs and zero supports.

## Regeneration

```sh
tools/run -- cargo run --release -j 2 --manifest-path tools/hsm/Cargo.toml -p hsm-enclosure-floor-liner
```

Geometry source: [`floor_liner.rs`](floor_liner.rs) and shared front-bay pocket specification [`liner.rs`](../enclosure/quadrants/liner.rs).
