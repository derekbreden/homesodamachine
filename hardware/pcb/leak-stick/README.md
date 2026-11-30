# Front-bay sump leak stick — full SMD PCBA

A single-sided JLCPCB-assembled differential sealed-capacitive leak sensor
([`HSM-0589`](/hardware/ledger/materials.json)) that drops vertically into
integral support-free PET-GF15 C-rails molded directly onto the front-bay sump of
[`enclosure-front-bottom`](../../printed-parts/enclosure/enclosure/README.md) (`HSM-0078`). One `34.5 × 56.0 × 0.8 mm` 2-layer L-shaped FR4
blade senses water, RO/DI water, and pH 3.2 soda syrup with **zero exposed
metal in the sump**, cancels temperature and humidity drift via a matched upper
dry reference comb, and detects unplugged or broken wires on every read cycle.

## Building

```sh
cd hardware/pcb/leak-stick
bun render-board.ts leak-stick.tsx
```

regenerates the fabrication package (`out/leak-stick.gerbers.zip`,
`out/leak-stick.bom.csv`, `out/leak-stick.cpl.csv`), the 2D copper/mask views
(`out/leak-stick.{top,bottom,overlay,topmask}.{svg,png}`), the routed
`out/leak-stick.circuit.json`, and `out/leak-stick.picks.json` (which carries
the executable scorecard shown in the site viewer's Board-checks panel).

The 3D assembly (`out/leak-stick.glb` + `top3d`/`bottom3d` textures) and the
automated part-orientation and silkscreen checks run via `hsm-pcb` from the
repository root:

```sh
tools/run -- hsm-pcb model hardware/pcb/leak-stick/out/leak-stick.circuit.json
tools/run -- hsm-pcb orientation hardware/pcb/leak-stick/out/leak-stick.circuit.json
tools/run -- hsm-pcb silk-audit hardware/pcb/leak-stick/out/leak-stick.circuit.json
```

## Geometry, circuit, and pinout

Board coordinates `(bx, by, bz)` map to enclosure world coordinates `(X, Y, Z)`
as:

- `world X = 39.25 − bz` (`0.80 mm` FR4 spans `X 38.45..39.25 mm`; component face points `−X` west)
- `world Y = 88.40 − bx` (lower blade `bx ∈ [−8.0, +8.0]` spans `Y 80.40..96.40 mm`; upper connector tab `bx ∈ [+8.0, +26.5]` spans `Y 61.90..80.40 mm`)
- `world Z = 25.12 + by` (board spans `Z −2.88..+53.12 mm`, resting `0.30 mm` above the `Z −3.18 mm` monolithic PET-GF15 sump floor)

| Zone / Ref | Part | Board `(x, y)` (mm) | World `(Y, Z)` (mm) | Role |
|---|---|---|---|---|
| `C_sense` | Sealed dual-face 4-finger comb (`F_Cu` + `B_Cu`) | `x ∈ [−4.8, +5.2]`, `y ∈ [−26.8, −17.0]` | `Y 83.2..93.2`, `Z −1.68..+8.12` | Sump liquid-detection comb (`0.000 mm²` mask opening) |
| `C_ref` | Identical dual-face 4-finger comb (`F_Cu` + `B_Cu`) | `x ∈ [−4.8, +5.2]`, `y ∈ [−11.8, −2.0]` | `Y 83.2..93.2`, `Z +13.32..+23.12` | Dry upper reference comb for differential ratio |
| `U1` | Nexperia `74HC132D,653` (`C5601`) | `(+0.5, +13.5)` | `Y 87.9`, `Z 38.62` | Quad Schmitt-trigger NAND: mutually gated `C_sense`/`C_ref` oscillators + output combiner |
| `R1` / `R2` | `300 kΩ` (`C23024`) / `200 kΩ` (`C25811`) 0603 1% | `(−1.8, +6.6)` / `(+2.4, +6.6)` | `Z 31.72` | Oscillator timing (`R2/R1 = 2:3 = 0.667` dry ratio) |
| `R3` / `R5` / `R6` | `220 Ω` (`C22962`) 0603 1% | `(+6.8, +22.2/+18.8/+25.4)` | `Z 47.32/43.92/50.52` | `FREQ` & `SEL` series damping/ESD limit; `3V3` RC filter / short limiter |
| `R4` / `C1` | `100 kΩ` (`C25803`) / `100 nF` X7R (`C14663`) 0603 | `(+2.8, +19.8)` / `(−3.3, +20.2)` | `Z 44.92/45.32` | Fail-safe `SEL` pull-down; local HF decoupling on `U1.VCC` |
| `D1`, `D2` | onsemi `ESD9B3.3ST5G` (`C96512`) SOD-923 | `(+16.25/+13.75, +13.4)` | `Y 72.2/74.7`, `Z 38.52` | 3.3 V bidirectional TVS clamps on `SEL` and `FREQ` |
| `J1` | Megastar `ZX-XH2.54-4PWT` (`C7429673`) | `(+17.5, +21.0)` (`rot 180°`) | `Y 70.9`, `Z 46.12` | 4-pin RA SMD JST-XH (mouth `+Z` up) |

### Operating states and self-test

`U1` runs only one oscillator at a time (`U1C` inverts `SEL` so the idle gate
locks static HIGH, eliminating injection locking). `U1D` buffers the active
square wave to `J1.FREQ` for the ESP32 `PCNT` pulse counter:

| `SEL` (`J4.IO23`) | Active oscillator | Nominal dry frequency | Decision / fault signature |
|---|---|---|---|
| `LOW` (`0`) | `U1B` (`R2 = 200 kΩ`, `C_ref`) | `~250–400 kHz` | `f_ref = 0 Hz` → **`SENSOR FAULT`** (unplugged, open wire, or dead stick); `f_ref` far below dry floor → **`LEAK (DEEP FLOOD)`** |
| `HIGH` (`1`) | `U1A` (`R1 = 300 kΩ`, `C_sense`) | `~0.67 × f_ref` | `ratio = f_sense / f_ref ∈ [0.60, 0.74]` → **`OK / DRY`**; `ratio < 0.55` → **`LEAK DETECTED`**; `ratio > 0.85` → **`SENSOR FAULT (SEL OPEN/SHORT)`** |

### `J1` pinout (uncrossed 4P ribbon to `J8` power + `J4` signal pins)

| `J1` Pin | Silk | Net | Mates to main board (`hardware/pcb/pcba/`) |
|---|---|---|---|
| 1 | `G` | `GND` | `J8` pin 1 (`GND`, `XHP-4` housing with cavities 3 `SDA` & 4 `SCL` left empty) |
| 2 | `3V` | `3V3` | `J8` pin 2 (`3V3`, same `XHP-4` housing) |
| 3 | `S` | `SEL` | `J4` pin 7 (`IO23`) |
| 4 | `F` | `FREQ` | `J4` pin 6 (`IO27`, `PCNT` input) |
| 5, 6 | — | `GND` (`SH1`/`SH2`) | SMD mechanical hold-down anchor tabs, stitched through FR4 |

On the main board, `J4.IO23` is dead on batch 1 (an undrilled via) and has not been
exercised on batch 2; see the [bench log](../pcba/bench-log.md#not-exercised-on-batch-2).

Brush clear silicone conformal coating ([`B0FH22F8SB`](https://www.amazon.com/dp/B0FH22F8SB))
over the upper active electronics zone (`by > +6 mm`, masking `J1`'s mating mouth)
and the cut FR4 board edges (leaving the soldermask-sealed sensing combs bare for
nominal wet-film dielectric coupling) before installation so condensation and
acidic syrup cannot corrode SMD leads or wick into exposed fiberglass edges.

## Files

- [`leak-stick.tsx`](leak-stick.tsx) — board source, placement, dual-face sealed capacitive combs, 100% hand-authored `pcbPath` routing, and upper-zone `GNDTOP` pour.
- [`parts.tsx`](parts.tsx) — wrappers binding verbatim `tsci import` footprints and JLCPCB supplier part numbers.
- [`imports/`](imports/) — verbatim `tsci import` land patterns (`A_74HC132D_653`, `ZX_XH2_54_4PWT`, `ESD9B3_3ST5G`, and 5 Basic 0603 passives).
- [`jlcpcb-parts.md`](jlcpcb-parts.md) — JLCPCB library inventory, live stock snapshot, pricing, and verified drop-in second sources.
- [`order.md`](order.md) — exact JLCPCB order-form parameters, Economic PCBA settings, conformal-coating prep, and orientation check table.
- [`review-checklist.md`](review-checklist.md) — closed pre-order design review checklist including independent Shapely Gerber verification.
