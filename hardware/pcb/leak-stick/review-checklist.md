# Leak Stick PCBA Review Checklist

Closed pre-order review checklist for [`leak-stick.tsx`](leak-stick.tsx),
following the same seven-section structure as
[`../pcba/review-checklist.md`](../pcba/review-checklist.md) and
[`../reed-stick/review-checklist.md`](../reed-stick/review-checklist.md).
Verified against the rendered fabrication set, automated audits
(`render-board.ts` scorecard, `hsm-pcb orientation`, `hsm-pcb silk-audit`,
`hsm-pcb model`), and an independent Python/Shapely Gerber reconstruction of
`out/leak-stick.gerbers.zip`.

---

## 1. Electrical correctness

- [x] **Net connectivity** — `0` open nets (`scorecard.ts`) AND independently confirmed `12/12` copper nets (`38/38` component pads) match the schematic 100% identically in reconstructed `F_Cu.gbr` + `B_Cu.gbr` + `drill.drl` polygons (`0` shorts, `0` opens, `0` floating copper islands).
- [x] **Power rail topology** — `3.3 V` enters at `J1.V3V3` (from main board `J8` pin 2), passes through `R6` (`220 Ω`) into local `C1` (`100 nF`) and `U1.VCC` (`pin14`). `J8` cavities 3 (`SDA`) and 4 (`SCL`) remain empty in the `XHP-4` plug so the main-board I²C expander bus never leaves the dry electronics bay.
- [x] **Pull-ups / pull-downs** — `R4` (`100 kΩ`) pulls `SEL` (`U1.1A`, `U1.3A`, `U1.3B`) cleanly to `GND` so an open `IO23` wire never floats a CMOS gate and instead forces deterministic `SEL = 0` (`ratio ≈ 1.00 → SENSOR FAULT`).
- [x] **Decoupling / bypass caps** — `C1` (`100 nF` X7R, `C14663`) sits immediately north of `U1.VCC` (`cap-audit.ts`: `0` flagged, well inside the `5.0 mm` HF budget).
- [x] **Reference / analog integrity** — Both `C_sense` and `C_ref` have identical dual-face 4-finger geometry (`72 mm²` driven + `72 mm²` GND across `F_Cu` + `B_Cu`), clear of the upper-zone `GNDTOP` pour (`y >= +17.6 mm` on the left) and clear of the integral PET-GF15 C-rails on `enclosure-front-bottom` (`bx = ±6.9 mm`). Mutually gated oscillators on the same `74HC132D` die eliminate injection locking and cancel threshold/temperature drift.
- [x] **Reset & boot straps** — `J4.IO23` and `J4.IO27` are non-strapping ESP32 GPIOs; neither affects boot mode.
- [x] **Unused pins** — Zero unused pins on `U1` (all four gates active); `J1` mechanical anchor tabs (`SH1`, `SH2`) tie to `net.GND` and stitch through FR4 via dedicated offset through-vias.

## 2. Current, power, and thermal

- [x] **Trace ampacity** — `ampacity-audit.ts`: `0` narrow traces. `3V3` supply runs at `0.40 mm` (`≥ 0.35 mm` rule); `SEL`/`FREQ` run at `0.30–0.35 mm` (`≥ 0.25 mm` rule); comb electrodes run at `0.45 mm`; `GND` spines run at `0.45–0.70 mm` (1 oz Cu).
- [x] **Copper-weight assumption** — 1 oz outer copper, matching [`order.md`](order.md).
- [x] **Connector / terminal current ratings** — `C7429673` JST-XH 4P rated 3 A / 250 V; actual steady load is `< 0.3 mA` at `3.3 V` (`> 10,000×` margin).
- [x] **Component dissipation & heat** — `< 1 mW` normal; `< 50 mW` even under dead-short fault across `R6` (`220 Ω`, `100 mW` rated → 2× margin). All parts rated `−40..+85 °C` or `−40..+125 °C` (bay ambient `15..45 °C`).
- [x] **Voltage drop** — `R6` (`220 Ω`) × `0.25 mA` ≈ `55 mV` (`1.6%` of `3.3 V`); cancels identically between `C_sense` and `C_ref`.

## 3. Protection & fault tolerance

- [x] **ESD / overvoltage** — `D1` and `D2` (`ESD9B3.3ST5G`, `C96512`, bidirectional 3.3 V TVS) sit directly at `J1.SEL` and `J1.FREQ`, backed by `220 Ω` series resistors `R5` and `R3`, protecting bare ESP32 silicon on `J4.IO23` and `J4.IO27`.
- [x] **Supply short-circuit containment** — `R6` (`220 Ω`) limits worst-case stick supply fault current to `15 mA`, preventing a crushed wet-bay stick from browning out the main board `3V3` rail or DS18B20 temperature bus.
- [x] **Fail-safe behavior** — Deliberate `R2/R1 = 200 kΩ / 300 kΩ` (`0.667`) ratio catches every failure mode: unplugged/open wire (`f_ref = 0 Hz`), open/shorted `SEL` (`ratio ≈ 1.00`), liquid leak (`ratio < 0.55`), and deep flood submerging both combs (`f_ref` drops below dry floor).
- [x] **Environmental & mechanical protection** — Zero exposed metal in the sump (`F_Mask` comb opening = `0.000 mm²`, `B_Mask` total = `0.000 mm²`); all 18 through-vias specified tented; upper active circuit (`by > +6 mm`, `J1` mouth masked) and cut FR4 edges receive brushed clear silicone conformal coating ([`B0FH22F8SB`](https://www.amazon.com/dp/B0FH22F8SB)).

## 4. Signal integrity & EMC

- [x] **EMI immunity** — Capacitance-to-frequency conversion happens right at the sump tip (`U1`), sending a low-impedance 3.3 V CMOS square wave (`~100–400 kHz`, edge-damped by `R3 = 220 Ω`) up the `~480 mm` ribbon rather than a high-impedance capacitive wire beside the 120 VAC compressor.
- [x] **Ground strategy & zero floating copper** — Upper-zone `GNDTOP` pour (`y >= +17.6 mm` left / `y >= +12.0 mm` tab) shields `J1`/`R3`–`R6`/`C1`/`D1`–`D2` without loading the `C_sense`/`C_ref` comb zone; Shapely Gerber audit confirms **0 floating copper islands**.

## 5. Layout & manufacturability (DFM)

- [x] **Clearances** — Scorecard copper floor `0.400 mm` (independent Shapely Gerber floor: `0.3462 mm` on `F_Cu`, `0.5100 mm` on `B_Cu` — `2.7×` to `4.0×` JLCPCB's `0.127 mm` minimum); IPC-7351 courtyard floor `0.502 mm`.
- [x] **Via sizes & annular rings** — 18 plated through-vias at `0.60 mm` pad / `0.30 mm` drill (`0.15 mm` annular ring vs `0.10 mm` JLCPCB min), `0` NPTH holes. **0 via-in-pad** verified independently against `F_Paste.gbr` — standard tented vias, no POFV needed.
- [x] **Solder mask & silkscreen** — `hsm-pcb silk-audit`: **0 silk-on-bare-copper, 0 silk-on-silk-path, 0 silk-on-silk-text**. Scorecard: **0 errors, 0 slivers, 0 shadows**.
- [x] **Single-sided assembly** — 100% top-side SMD (`B_Paste.gbr` = `0.000 mm²`, 0 THT parts) → JLCPCB Economic PCBA.
- [x] **Fiducials & paste coverage** — 3 non-collinear global vision fiducials (`FID1`–`FID3`, 1.0 mm copper / 2.0 mm mask); `41/41` top SMD pads paste-covered (`scorecard.ts`).

## 6. Component sourcing, BOM, and footprint fidelity

- [x] **Every part sourced** — `11/11` placements carry live-verified JLCPCB part numbers (`3` Extended, `5` Basic).
- [x] **Stock & second sources** — Verified live 2026-11-28: `C5601` (16,686 stock; `0.000001 mm` drop-in TI `C350560` 5,373 stock), `C7429673` (69,860 stock; fallback `C52037460` 2,464 stock), `C96512` (87,330 stock; fallback `C2682285` 18,469 stock), and 5 Basic passives (`431k–43M` stock). See [`jlcpcb-parts.md`](jlcpcb-parts.md).
- [x] **Footprint provenance & orientation** — `0` hand-drawn footprints (`8/8` verbatim `tsci import`); `hsm-pcb orientation`: **11 placed parts, 0 flagged**. 3D OBJ bounds verified against compressor, condenser, and `tube-refrig-1` clearances.

## 7. Documentation — driven from the board

- [x] **BOM, wiring, and CAD match the board** — `quadrants/basin.rs` (`enclosure-front-bottom`, `HSM-0078`) integral PET-GF15 C-rails (`X 38.45..39.25, Z −2.88..+53.12`), `leak-stick-board.step`, `installed-machine`, wiring (`J4` pin 7 `IO23` / pin 6 `IO27` + `J8` pin 1 `GND` / pin 2 `3V3`), ledgers, and `HSM-0589` website PCB view mode all derive from the exact board coordinates.
- [x] **Snapshots dated & honest** — Stock snapshot in [`jlcpcb-parts.md`](jlcpcb-parts.md) dated 2026-11-28.

---

## Sign-off

All static, 3D, and independent Shapely Gerber checks pass (`13/13` scorecard
gates, `100%` manual routing, `12/12` copper nets verified in Gerber polygons,
`0` floating copper islands, `0` via-in-pad, `0` orientation flags, `0` silk
overlaps, `0.000 mm²` mask openings over the combs). JLCPCB live BOM match
(`11/11`) and 3D placement preview (`U1` pin-1 bottom-left, `J1` mouth `+Y` up,
`0` rotation fixes) verified on batch `W2026112915138906` (2026-11-29).
Remaining physical check: confirm dry/wet frequency ratio on the bench after
silicone edge coating.
