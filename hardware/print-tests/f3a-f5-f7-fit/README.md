# F3a / F5 / F7 Outstanding Fit & Strength Coupon Plate

Five-piece support-free Mark 2 fit and strength coupon plate covering every remaining unverified geometry update across [`foam-cap-lid-top`](../../printed-parts/cold-core/foam-cap/README.md) (`HSM-0020`) and the enclosure quadrants (`HSM-0078`, `HSM-0079`, `HSM-0081`), printed in exact production Z orientation and 100%-solid zig-zag local deposition.

## Pieces

1. **`f3a-manifold-cradle`** (`foam-cap-lid-top`, `HSM-0020`): Stacked open-top round-bundle U-cradle (`8.4 mm` bore, analytic `R4.20` floor, `3.0 mm` walls, opposed `45°` `1.5 mm` beaks with `1.0 mm` nose lands, `5.4 mm` entry mouth, `1.2 mm` `45°` exterior root feet, `15.5 mm` span) on a `7.4 mm` lid pad.
2. **`f5-hook-dc1-pair`** (`enclosure-back-top`, `dc1-west-pair`): Hardened `16 AWG` power-pair hook (`16.0 mm` span, `3.5 mm` seat depth, analytic `R1.75` U-floor, `4.0 mm` outer arm, `0.75 mm` beak / `2.75 mm` mouth) on a `9.0 mm` flank wall root.
3. **`f5-hook-j11-4p`** (`enclosure-front-bottom`, `j11-west-ribbon`; same seat/mouth section as `j5-west-ribbon` and `fan-east-pair`): Hardened `4P 22 AWG` ribbon hook (`16.0 mm` span, `2.2 mm` seat depth, analytic `R1.10` U-floor, `4.5 mm` outer arm, `0.75 mm` beak / `1.45 mm` mouth) on a `9.0 mm` flank wall root.
4. **`f5-hook-vk-single`** (`enclosure-back-top`, `vk-positive-east`): Widened single-lead hook (`14.0 mm` span, `2.2 mm` seat depth, analytic `R1.10` U-floor, `4.5 mm` outer arm, `0.60 mm` beak / `1.60 mm` mouth) on a `9.0 mm` flank wall root.
5. **`f7-mq6-cradle`** (`enclosure-front-bottom`, `west_cradle`): Complete two-pier MQ-6 gas-sensor card cradle (`5.0 mm` fore end wall with flushed header cutout above its `3.87 mm` lower pocket, full-height closed `5.25 × 3.0 × 20.0 mm` aft C-channel inner lip with `3.0 mm` aft wall) on a `6.0 mm` floor slab and `6.0 mm` west flank wall.

## Rebuild

```sh
tools/run -- cargo run --release --locked --manifest-path tools/hsm/sandbox/Cargo.toml --example f3a-f5-f7-fit
tools/run -- tools/hsm/target/release/enclosure-print-prep f3a-f5-f7-fit --slice --review --output hardware/print-tests/f3a-f5-f7-fit/prints/mark2
```

## Mark 2 Test Print (2026-12-01)

- **Job**: Mark 2 task [`1512931993`](prints/mark2/2026-12-01-f3a-f5-f7-fit-mark2-477032a3/launch.json), launched `2026-12-02T05:00:01Z` (`121` layers, `82 min`, `50.11 g`, `0` supports).
- **Archive**: [`2026-12-01-f3a-f5-f7-fit-mark2-477032a3.gcode.3mf`](prints/mark2/2026-12-01-f3a-f5-f7-fit-mark2-477032a3/2026-12-01-f3a-f5-f7-fit-mark2-477032a3.gcode.3mf) (`PET-CF #161616`, left `0.4 mm` hardened Standard nozzle, Textured PEI, `G29.1 Z0` + `G29.1 Z0.08`, `81.56 mm` min bed margin, 100% zig-zag solid modifiers across all five features and roots).

## Bench Check

1. **`f3a-manifold-cradle`**: Press `1/2"` PET-sleeved `J1` (7× `22 AWG` silicone) into the lower `R4.20` seat, `1/4"` PET-sleeved `J2` (3× `22 AWG`) above it, and one bare `22 AWG` (`J2-FAN`) into the east cusp past the `5.4 mm` top mouth; confirm insertion feel, retention, and wall stiffness.
2. **`f5-hook-dc1-pair`**: Press two `16 AWG` (`Ø3.0 mm`) black silicone wires past the `2.75 mm` mouth against the solid `4.0 mm` arm; confirm insertion effort, retention, and break resistance.
3. **`f5-hook-j11-4p`**: Press `4P` bare `22 AWG` (`Ø1.70 mm`) silicone ribbon past the `1.45 mm` mouth against the stiffer solid `4.5 mm` arm; verify it still snaps in cleanly without catching insulation.
4. **`f5-hook-vk-single`**: Press one bare `22 AWG` silicone wire past the provisional `1.60 mm` mouth on the widened `14.0 mm` span; verify insertion feel and retention.
5. **`f7-mq6-cradle`**: Slide a real ACEIRMC MQ-6 sensor module (with 4-pin `J11` header + connector plug) into both piers; verify PCB slot slip fit, full-height aft C-channel clearance to the sensor can, and fore header/plug clearance above the `3.87 mm` lower pocket.
