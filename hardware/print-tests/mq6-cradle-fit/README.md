# Flying-Fish MQ-6 card cradle fit coupon

Standalone bench-fit crop of `enclosure-front-bottom`'s redesigned `west_cradle`
([`quadrants/floor.rs`](../../printed-parts/enclosure/enclosure/quadrants/floor.rs)),
calibrated to the received ACEIRMC / Flying-Fish MQ-6 module measured in Canon video `C044`
([physical result](../f3a-f5-f7-fit/prints/mark2/2026-12-01-f3a-f5-f7-fit-mark2-477032a3/physical-result.json)).

## What it tests

- **Tool-free drop-in fit** with zero bent or clipped pins: sensor can facing west, back
  electronics (six `6.1 mm` steel sensor legs, blue `3362P` trimmer pot, `LM393`) facing east
  into open air, and the right-angle 4-pin header (`AO`/`DO`/`GND`/`VCC` top to bottom) exiting
  straight forward (`-Y`) past the flush `X = -81.65` fore end-stop wall.
- **Clearances:**
  - Aft pier (`1.75 mm` grip): `+1.55 mm` clear of the offset `Ø19 mm` chrome sensor collar,
    `+6.95 mm` clear of the 6 back pins, and clear of the aft `0805` SMD resistors.
  - Fore pier (`4.5 mm` lower U-slot `Z3.0..7.5`, `3.0 mm` grip): `+1.08 mm` below the header
    shroud, `+1.50 mm` below the west header solder tails, `+2.35 mm` below the lowest pin
    (`VCC`), and `+1.50 mm` ahead of the blue `3362P` pot.
- **Poka-yoke keying:** physically blocks reversed (header aft) or flipped (can east) insertion.

## Regenerate

```sh
tools/run -- cargo run --release --locked --manifest-path tools/hsm/sandbox/Cargo.toml --example mq6-cradle-fit
```
