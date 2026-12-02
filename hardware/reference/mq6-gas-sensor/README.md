# MQ-6 gas sensor module

`model.rs` draws the received ACEIRMC / Flying-Fish MQ-6 module's PCB (with its four Ø3.0 mm
corner mounting holes), offset stepped sensor can, six unclipped back-side sensor legs (6.1 mm),
blue `3362P` trimmer potentiometer (5.9 mm), `LM393` comparator, and right-angle 4-pin 2.54 mm
male header (`AO` / `DO` / `GND` / `VCC` exiting 6.0 mm straight off the fore edge, with 1.6 mm
solder tails on the sensor face). The PCB retains the `mq6-gas-sensor` body identity;
`sensor-base`, `sensor-cap`, `header-pins`, `header-shroud` and `trimmer-pot` carry the
other material regions.

The carrier layout and component protrusions are measured from Canon R50 V bench video `C044`
(`2026-12-02`, dual-calibrated to `0.16%` agreement against the `7.62 mm` 4-pin header pitch and
the adjacent `22.00 mm` printed cradle gap; [physical result](../../print-tests/f3a-f5-f7-fit/prints/mark2/2026-12-01-f3a-f5-f7-fit-mark2-477032a3/physical-result.json)).
The [Winsen mechanical drawing](https://www.winsen-sensor.com/d/files/manual/mq-6.pdf) provides
the stepped cylindrical base, shoulder and tapered mesh cap proportions.

[`replica-evidence.json`](replica-evidence.json) records the source and dimensional basis.
[`reference-parameters.json`](reference-parameters.json) retains the board card-plane station
consumed by its mount.
