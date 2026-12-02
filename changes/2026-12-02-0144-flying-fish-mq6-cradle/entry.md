---
title: Rebuild Flying-Fish MQ-6 model and redesign front-bottom cradle for unbent right-angle pins
lede: Models the received ACEIRMC / Flying-Fish MQ-6 board from bench video C044 and reshapes enclosure-front-bottom's west cradle so the card drops straight in with zero bent or clipped pins.
date: 2026-12-02T01:48:22-06:00
commit: f69f7e3796fa3c906e2eff367c8eb78dce9ae1df
model: manifold-layout/enclosure-assembly.step
---

Bench testing the received Flying-Fish MQ-6 module (`HSM-0039`, `B0978JSCZ8`) against the previous `f7-mq6-cradle` coupon in Canon video `C044` showed four unmodeled carrier features: six `6.1 mm` unclipped steel sensor legs and a `5.9 mm` blue `3362P` trimmer pot on the back (`+X`) face, an offset `Ø19 mm` chrome sensor base leaving only `3.3 mm` of bare PCB at the aft end, four `Ø3.0 mm` corner mounting holes, and a right-angle 4-pin header (`AO`/`DO`/`GND`/`VCC`) exiting `6.0 mm` straight forward (`-Y`) with `1.6 mm` solder tails on the west face.

## What changed

- **Reference MQ-6 model (`hardware/reference/mq6-gas-sensor/model.rs`):** Rebuilt from calibrated 1080p `C044` stills (`0.16%` scale agreement between the `7.62 mm` header pitch and the `22.00 mm` printed cradle gap). Sets `MQ6_Y0 = 32.3` in `pack.rs` so the PCB remains at `Y 38.3..70.3` (`X −83.5..−81.9`, `Z 3.0..23.0`) while its right-angle pins exit straight into `Y 32.3..38.3`, and aligns `mq6.1..4` terminals and `J11` exit stations directly to the `-Y` pin tips.
- **Asymmetric poka-yoke cradle (`quadrants/floor.rs::west_cradle`):** Shortens the aft closed C-channel grip to `1.75 mm` (`+1.55 mm` clear of the chrome collar, `+6.95 mm` clear of the back sensor pins, clearing aft `0805` resistors) and replaces the closed fore wall with a `4.5 mm` lower U-slot (`Z 3.0..7.5`, `3.0 mm` grip clearing the header shroud, west solder tails, pins, and `3362P` pot) topped by a `5.0 mm` fore end-stop wall ending flush at `X −81.65` and `Y 38.05`.
- **Verification & print prep:** Verified `0.000 mm³` external overlap across all six MQ-6 sub-bodies (`+6.70 mm` to compressor, `+1.55 mm` collar, `+1.50 mm` pot, `+1.23 mm` pins), `0` `geometry-lint` findings in the cradle, republished `enclosure-front-bottom` (`HSM-0078`), and sliced standalone `39 min` `mq6-cradle-fit` coupons ready for both Mark 1 and Mark 2.

[Inspect the MQ-6 cradle in 3D](/parts#step:manifold-layout%2Fenclosure-assembly.step?find=feature%3A%20enclosure-front-bottom%3A%3Agas-sensor-cradle)
