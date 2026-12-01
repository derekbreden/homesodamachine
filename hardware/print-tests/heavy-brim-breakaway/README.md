# Heavy Snap-Off Perimeter Brim — Breakaway Seam Coupons

Eight `58 × 24 × 5.48 mm` PET-GF15 lid-deck coupons (matching `foam-cap-lid-top`'s `R11.7` corner, `M5` counterbore pocket, `3` walls, `15%` gyroid infill, `10.0 × 3.08 mm` heavy brim collar, and `+0.04 mm` / `G29.1 Z0.02` Textured PEI Z-trim) testing separate-object heavy snap-off brim seams on bare Textured PEI without glue.

On every coupon, the brim is emitted as a **separate 3MF `<object>`** with `elefant_foot_compensation = 0`, so the coupon prints its own closed 3-loop outer perimeter on Layer 1 (`Z = 0.20 mm`) and Layer 2 (`Z = 0.44 mm`), preventing 45° Layer 1 bottom-skin peeling into the part. Tier 1 of the brim shifts inward by `0.15 mm` to compensate for the coupon's `0.15 mm` Layer 1 elephant-foot inset so actual extruded beads achieve the exact nominal `contact_gap_mm` on every contact layer. All eight variants share the same `10.0 mm` wide, `3.08 mm` (13-layer) tall heavy outer anchor collar starting at `+0.75 mm` outboard, segmented by `1.4 mm` full-depth radial relief slots into two isolated straight tabs and two corner anchors (`R11.7` and `R3.0`).

| Coupon | Code | Contact Layers | Nominal Bead Gap (`g`) | Pattern | What It Tests |
| --- | --- | --- | --- | --- | --- |
| **1** | `1L / 0.00` | 1 (`0.20 mm`) | `0.00 mm` | Continuous | Cleanest 1-layer parallel wall-to-wall kiss |
| **2** | `1L / −0.08` | 1 (`0.20 mm`) | `−0.08 mm` | Continuous | Stronger 1-layer outer-wall overlap weld (closed coupon wall acts as peel stop) |
| **3** | `2L / +0.08` | 2 (`0.44 mm`) | `+0.08 mm` | Continuous | Light 2-layer kiss gap (tighter than Bambu's `0.10 mm`, twice as tall) |
| **4** | `2L / +0.04` | 2 (`0.44 mm`) | `+0.04 mm` | Continuous | Snug 2-layer kiss gap |
| **5** | `2L / 0.00` | 2 (`0.44 mm`) | `0.00 mm` | Continuous | Exact 2-layer zero-gap parallel wall-to-wall kiss |
| **6** | `2L / −0.06` | 2 (`0.44 mm`) | `−0.06 mm` | Continuous | Maximum hold-down 2-layer positive outer-wall weld |
| **7** | `3L / +0.05` | 3 (`0.68 mm`) | `+0.05 mm` | Continuous | 3-layer offset light-kiss seam |
| **8** | `2L / TEETH` | 2 (`0.44 mm`) | `−0.06 mm` at teeth | `1.8 mm` teeth / `5.5 mm` pitch (33%) | Discrete 2-layer welded snap teeth (mouse-bite removal) |

## Physical result

- **Coupon trial ([Mark2 job `1508445023`](prints/2026-11-30-mark2/physical-result.json)):** Coupon **8** (`2L / TEETH`) broke cleanly with the least risk of bottom-layer peeling; Coupons 1–2 tore perimeter/floor material from the part, and Coupons 3–7 tore worse and required excessive force.
- **Full-lid validation ([Mark2 job `1508822033`](../../printed-parts/cold-core/foam-cap/prints/2026-11-30-lid-coupon8-brim-mark2/physical-result/physical-result.json)):** Held `foam-cap-lid-top` (`282.4 × 195.6 mm`) flat on bare Textured PEI without glue (zero corner lift; one slight interior mark under the aft-east PCB post). Segmented collars snapped off easily by hand with zero floor peeling and leftover tooth nubs scraped clean with a snapped collar piece. A faint 2-layer witness mark remains along the bed-face edge, so use this brim on hidden, interior, or taped bed faces rather than polished exterior show edges.

## Regenerate and prepare

```sh
tools/run -- cargo run --release --manifest-path tools/hsm/Cargo.toml \
  -p hsm-sandbox --example heavy-brim-breakaway
tools/run -- tools/hsm/target/release/enclosure-print-prep heavy-brim-breakaway \
  --printer Mark2 --bed "Textured PEI Plate" --slice --review
```
