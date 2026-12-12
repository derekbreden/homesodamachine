# Home Soda Machine Companion — Wet-Zone Countertop Electrical Safety

**Applies To:** [`companion/ARCHITECTURE.md`](../ARCHITECTURE.md) (§0, §1.3, §2.4, §4.2–4.4), [`companion-mainboard`](../hardware/pcb/companion-mainboard/companion-mainboard.tsx), [`companion-subpanel`](../hardware/pcb/companion-subpanel/companion-subpanel.tsx), [`attiny202-watchdog`](../hardware/pcb/attiny202-watchdog/main.c), and [`companion/hardware/bom.md`](../hardware/bom.md)  
**Design Ethos ([`business/regulatory.md`](../../business/regulatory.md)):** Personal conscience and physical reality govern over third-party checklists. Eliminate hazardous energy from the kitchen sink zone physically; enforce every electrical, corrosion, and runaway-actuator ceiling in hardware that firmware or cloud bugs cannot bypass.

---

## 1. Zero 120 VAC on the Countertop — Class-II 2×MOPP SELV Supply

Companion sits directly beside an active kitchen sink and grounded stainless-steel fixtures. No line voltage (`120 VAC`) enters the countertop chassis.

| Parameter | Locked Specification | Physical / Safety Basis |
|---|---|---|
| **External Power Brick** | **Mean Well `GSM60B12-P1J`** (Digi-Key `1866-2022-ND`, `12.0 VDC / 5.0 A / 60 W`, `2.1 × 5.5 mm` center-positive) | External desktop brick keeps mains below the counter away from sink spray and spills. |
| **AC Mains Cord** | **Qualtek `223020-01`** (Digi-Key `Q348-ND`, UL-listed 6 ft `18 AWG SPT-2`, `105 °C`, `NEMA 1-15P → IEC 320-C7`) | 2-prong double-insulated figure-8 cord matching the brick's `IEC 60320-C8` inlet. |
| **Insulation & Isolation** | **Class-II (2×MOPP)**, UL/cUL ES60601-1 & IEC/UL 62368-1, **`4,000 VAC`** primary-to-secondary, `8 mm` internal creepage/clearance | Eliminates protective-earth ground loops against grounded stainless sinks and faucets. **Never substitute Class-I `A`-suffix bricks** (`GST60A12`, C14 PE-referenced, up to `3.5 mA` leakage). |
| **Touch Leakage Current** | **`< 50 µA`** (datasheet medical Class-II limit) | `70×` lower than Class-I ITE (`3.5 mA`) and `> 120×` below a `6 mA` UL 943 Class-A GFCI trip threshold; zero perceptible tingle current even on an outlet with an open ground. |
| **Countertop Voltage Class** | **`12.0 VDC` SELV** (IEC 62368-1 ES1) | Across wet skin (`1,000–1,500 Ω`, IEC 60479-1 model), `12.0 VDC` yields `8.0–12.0 mA DC` — well below DC let-go and fibrillation thresholds. Direct immersion trips the brick's hiccup OCP. |

### 1.1 System Power Budget & Rail Margins

All regulated DC/DC rails use `≥ 28 V` rated synchronous bucks (`TPS54302DDCR`, `LCSC C311983`) fed from `V12_ISLAND` with `100 kΩ / (10 kΩ + 3.3 kΩ)` feedback (`V_out = 0.596 × (1 + 100 / 13.3) = 5.077 V` nominal).

| Operating Regime | `12 V` Input Power | `12 V` Input Current | Headroom on `60 W / 5.0 A` Brick | Key Active Loads |
|---|---:|---:|---:|---|
| **Idle — Shutter Closed** | `~1.2 W` | `0.10 A` | `98.0%` | `ESP32-S3`, `1.47"` display ambient, sensors (`5V_CM4 = 0.0 V`) |
| **Idle — Shutter Open** | `~3.2 W` | `0.27 A` | `94.7%` | Above + `CM4102000` passive idle (`~1.9 W`), cameras OFF |
| **Active Pour (Nominal)** | `~16.5 W` | `1.38 A` | `72.5%` | `1× KPHM600` (`20 kHz` PWM) + `CM4102000` + `2× IMX708` HDR (`~6.5 W` / `1.28 A` on `5V_CM4`, **`57.3%` margin** on `3.0 A` buck) + fill LEDs |
| **Worst-Case Locked-Rotor Peak** | `~32.5 W` | `2.71 A` | **`45.8%`** | Stalled pump hitting `DRV8870` `1.65 A` OCP + peak `CM4`/Wi-Fi + `5V_SYS` loads — zero brownout |

---

## 2. Countertop Ingress, Top-Spill & Drip Containment Geometry

Designed to survive real kitchen wet-zone abuse — a knocked-over 16 oz drink, sink sprayer splash, countertop puddles, and wet hands — through physical watershed geometry first and conformal sealing second (`companion/hardware/cad/body.rs`, `tray.rs`, `numbers.rs`).

| Boundary / Zone | Locked Physical Geometry | Engineering Function |
|---|---|---|
| **Rear DC Inlet Pocket** | Recessed `44 × 34 × 28 mm` pocket (`Z = 18.0 .. 52.0 mm`, `Y = 208 .. 236 mm`); **`Same Sky PJ-063AH`** (`8 A / 24 VDC`, `CP-063AH-ND`, never `2.5 A` `PJ-002A`) mounted at **`Z = 35.0 mm`**; integral downward **drip-loop clip (`Z = 21–25 mm`)** + bottom rear cord notch | Holds DC plug `≥ 18 mm` above countertop puddles, lets the rear wall sit flush against a backsplash, and forces cord runoff to drip off the loop bottom onto the counter rather than wicking into the jack or running to the under-counter brick. |
| **Monolithic Top Hood & Seam** | **`companion-upper`** (`Z = 136.0 .. 260.0 mm`) is one seamless PET-GF15 shell (zero upward seams, zero roof screw bores, zero top vents) overlapping `companion-lower` (`Z = 5.0 .. 136.0 mm`) via a **`6.0 mm` downward drip skirt** (`3.0 mm` wall, `Z = 130.0 .. 136.0 mm`) + **`0.80 mm` radial capillary break** inside the `16.0 mm` smooth seam band at **`Z_SEAM = 136.0 mm`** | Top spills sheet down exterior walls and break capillary climb at `Z_SEAM`. Clamped internally from below via 4× vertical `M5 × 100 mm` corner tie-rods (`ruthex M5 × 9.5` inserts). |
| **Puddle-Clearing Base Feet** | **4× cast 40A platinum-silicone feet (`5.0 mm` tall, `Ø16 mm`)** on main body + **4× coplanar `5.0 mm` feet** on scale tray (`Z = 0.0 .. 5.0 mm`) | Holds chassis floor and ballast recess clear of `1–3 mm` countertop puddles and prevents sliding on wet stone. |
| **Internal Dry Vault & Bulkheads** | Solid `5.0 mm` PET-GF15 bulkhead (`Y = 90–95 mm`) isolates bottle bays from pump bay (`Y = 95–172 mm`); rear divider (`Y = 172–176 mm`) isolates **`companion-mainboard`** in an elevated dry rear vault (`Z = 56.0 .. 136.0 mm`, harness pass-through sill at `Z = 116 .. 137 mm`); `CM4102000` sits above in the pierced-flute chimney (`Z = 180 .. 236 mm`, `3.1 mm` vertical rear louvers `< 6 mm` finger/rodent limit) | Liquid leaks in the bottle or pump bays drain to the `Z = 14.0 mm` floor below the `Z = 56.0 mm` dry vault shelf; harnesses rise over the `Z = 116 mm` sill dam with downward drip loops before entering JST-XH headers. |
| **Front Brow, Optics & Mic Seals** | `Waveshare 1.47"` display seated behind a **`1.0 mm` Bambu TPU 90A perimeter gasket**; `E-Switch PV5S64011` (`IP65`) front button; `2× Esslinger #201100` `Ø15.0 × 1.0 mm` mineral glass camera crystals & `ePlastics 3143` ToF window sealed with neutral RTV (`GE Silicone 2`); **`Amphenol LTW VENT-PS1NBK-N8001`** (`IP67/IP69K` hydrophobic ePTFE) over `MSM261S4030H0R` | Prevents splash ingress at every exterior aperture while isolating `VL53L5CX` `940 nm` IR optics from Cam 1 via a full-depth matte-black PET-GF septum. |
| **Conformal Coating & Scale Potting** | **`1DFAUL` clear silicone conformal coating** (`HSM-0549`, `B0FH22F8SB`) brush-coated on `companion-mainboard` and `companion-optics-ring` (connectors, switches, ToF/mic apertures masked); **`companion-tray-scale` (`NAU7802SGI`) potted/conformal-coated** inside the dry rear bay of `drip-tray-base` (`Y = -32 .. -6 mm`, `Z = 10.5 .. 22.8 mm`) beneath the silicone drip basin's `3.0 mm` overhanging mushroom-cap eave (`2.0 mm` radial anti-capillary air gap) | Protects cut FR4 edges and fine-pitch SMT pins from kitchen steam, condensation, and accidental splash. Lower scale plinth is marked *"Hand wipe — do not submerge"*; the cast silicone basin and `316L` grate lift off completely for `75 °C` dishwashing. |

---

## 3. Exposed `YYFKGCP` Magnetic Pogo Safety (Zero-Corrosion & Wet-Fork Proof)

When the Scale Tray is detached for Sink-Side Mode, the base-side 4-pin magnetic pogo interface (`YYFKGCP B0GCBNTBT8`, `2.54 mm` pitch, `12 V / 2 A`, `≤ 30 mΩ`, `10,000` cycles) sits directly beside the sink bowl.

### 3.1 Mechanical Orientation & Self-Draining Pocket (`body.rs`, `tray.rs`, `numbers.rs`)
- **Flush FEMALE gold pads on Base (`Y = 4.0 mm, Z = 16.0 mm`); spring-loaded MALE pins on removable Scale Tray (`Y = 3.60 mm` snout → `0.60 mm` compression in `1.10 mm` travel):** Moving spring barrels off the base eliminates dishwater/syrup trapping and galvanic spring seizure beside the sink. Flush gold pads wipe dry in one towel pass.
- **Self-draining drip alcove:** Base female pads sit recessed **`4.0 mm`** behind the flush `Y = 0.0 mm` front plinth (forming a **`4.0 mm` overhanging drip brow** above `Z = 20.5 mm`), with a **`45°` open lower drainage chamfer (`Z = 9.5 .. 11.5 mm`)** so splashed liquid sheets out and cannot pool across the pads.

### 3.2 Four-Layer Hardware Protection Circuit (`companion-mainboard.tsx` & `companion-subpanel.tsx`)

```text
MAINBOARD (companion-mainboard.tsx)                              BASE -Y ALCOVE         SCALE TRAY (Potted Dry Bay)
                                                                 [Flush Female Pads]    [Male Spring Pins]
Tray Hall (DRV5032FA, active-LOW) ─► Q7 (BSS138 inv, fail-LOW)
                                          │
ESP32 GPIO42 (POGO_PWR_EN, 100k PD) ──► [U11 SN74LVC1G08 AND] ──► U12.EN (100k PD R38)
                                                                      │
V3V3_SYS ──► [U12 TPS2553DDBVR, R35=200k => 135 mA] ──► V3V3_POGO ─┬─► Pin 1 (V3PG) ═══► Pin 1 ──► NAU7802SGI (0x2A) + R3/R4 10k PU
              ├─ /FAULT (R36 10k PU) ──► ESP32 GPIO2 IRQ           ├─► R37 100k bleeder     │      (3.0V ratiometric LDO,
              └─ 2 us fast short clamp + reverse-current block     └─► Q2/Q3 gates          │       >90 dB PSRR, 5.5 mA)
                                                                 Pin 2 (GND)        ═══► Pin 2 ──► GND
I2C1_SDA (GPIO47, R39 10k)  ─► [Q2 BSS138] ─► [R43 100R] ─┬─────► Pin 3 (SDA_EXT)   ═══► Pin 3 ──► [R1 100R+D1] ─► SDA (R3 10k PU)
I2C1_SCL (GPIO48, R40 10k)  ─► [Q3 BSS138] ─► [R44 100R] ─┼─────► Pin 4 (SCL_EXT)   ═══► Pin 4 ──► [R2 100R+D2] ─► SCL (R4 10k PU)
                                             [D6,D7 ESD9B3.3ST5G]                                  (D1,D2 ESD9B3.3ST5G)
```

1. **Hall-Gated `0.000 V` Dead-Rail When Detached:**
   - The base tray-detect Hall sensor (`companion-subpanel` `U8` `DRV5032FADBZR`, active-LOW on the tray's concealed `K&J D62-N52` magnet) drives mainboard `Q7` (`BSS138` inverter with `R33 = 10 kΩ` gate pull-up and `R34 = 10 kΩ` drain pull-up). When the tray is detached **or if the Hall harness is unplugged**, `Q7` conducts and forces `TRAY_PRESENT = LOW` (fail-safe OFF).
   - `U11` (`SN74LVC1G08`) requires **both** `TRAY_PRESENT` **and** `ESP32 GPIO42` (`POGO_PWR_EN`, `R32 = 100 kΩ` PD) HIGH to assert `U12.EN` (`R38 = 100 kΩ` PD).
   - On detach, `U12` opens immediately and permanent bleeder `R37` (`100 kΩ`) discharges `C35` (`0.1 µF`) with time constant $\tau = 100\text{ k}\Omega \times 0.1\ \mu\text{F} = \mathbf{10.0\text{ ms}}$ (`5τ = 50 ms` to **`0.000 VDC`**). Because `Q2`/`Q3` (`2× BSS138`, `C78284`) gates tie directly to `V3V3_POGO`, both I2C FETs switch OFF cleanly (with `R41`/`R42` removed from the base side), leaving `Pin 3` and `Pin 4` completely floating Hi-Z (`0.000 VDC`, zero pull-up source).
2. **Active Current-Limit Fault Clamp (`U12` `TPS2553DDBVR`, `LCSC C521201`):**
   - Programmed with `R35 (R_ILIM) = 200 kΩ` (`C25811`, strictly inside TI's `15–232 kΩ` datasheet window; `2 µs` short-circuit response, integrated reverse-current blocking):
     $$I_{\text{OS,min}} = \frac{25{,}230}{200^{1.016}} = \mathbf{115.9\text{ mA}}, \quad I_{\text{OS,nom}} = \frac{23{,}950}{200^{0.977}} = \mathbf{135.3\text{ mA}}, \quad I_{\text{OS,max}} = \frac{22{,}980}{200^{0.940}} = \mathbf{157.9\text{ mA}}$$
   - On overcurrent, `U12` pulls `POGO_FAULT_N` (`GPIO2`, `R36 = 10 kΩ` PU) LOW. `SafetyInterlocks` (`safety_interlocks.cpp`) immediately drops `GPIO42` (`POGO_PWR_EN = LOW`), enforces a `2.0 s` cooldown, and after `3` consecutive faults latches `PogoState::FaultLatched` (`0.000 V`) until the user detaches and wipes the tray.
3. **Internal I2C Immunity & Dual-Ended ESD:**
   - `Q2`/`Q3` (`2× BSS138`, `C78284`) isolate external `I2C1` from MCU-side `I2C1` (and completely separate from `I2C0` serving `VL53L5CX`, `VEML7700`, and `LM75A`). Both base (`R43/R44 = 100 Ω`, `D6/D7 = ESD9B3.3ST5G`) and tray (`R1/R2 = 100 Ω`, `R3/R4 = 10 kΩ` PU, `D1/D2 = ESD9B3.3ST5G`) keep `V_MCU <= 0.458 V << 0.825 V` `ESP32-S3 V_IL` and clamp `±15 kV` air / `±8 kV` contact ESD right at the pogo entry.
4. **Ratiometric Contact-Resistance Immunity:**
   - Normal tray current is `~5.5 mA` (`3.0 V / 1 kΩ` `TAL220B` bridge + `2.5 mA` `NAU7802SGI`). Even a `10×` contact-resistance increase (`30 mΩ → 300 mΩ` per pin = `0.60 Ω` round trip) drops only `3.30 mV` across `V3V3_POGO`/`GND` — rejected by `NAU7802SGI`'s internal `3.0 V` ratiometric AVDD LDO (`> 90 dB` PSRR), keeping zero scale drift across mating cycles.

### 3.3 Wet-Fork & Salty-Puddle Fault Proof

| Abuse Scenario | Active Rail State | Electrical Result | Physical Outcome |
|---|---|---|---|
| **Salty dishwater or Diet Pepsi (pH 2.5) puddle across detached base pads** | `V3V3_POGO = 0.000 V`, `SDA/SCL = 0.000 V` | `0.0 V` electrochemical potential → `0 µA` leakage | **Zero electrolysis**, zero nickel/brass dissolution, zero green corrosion or dendrites over 10 years beside a sink. |
| **Wet stainless fork pressed across all 4 detached base pads** | `0.000 V` dead-rail | `0 mA`, `0 mW` | Zero spark, zero heat, zero sensor disturbance. |
| **Stainless fork dead-shorts `Pin 1–Pin 2` while tray attached (or stray magnet trips base Hall)** | `U12` clamps in `2 µs` at `135.3 mA` nom (`157.9 mA` max) | Worst-case short power $= 3.3\text{ V} \times 0.1353\text{ A} = \mathbf{0.45\text{ W}}$ nom (`0.52 W` max) for `< 1 ms` until `GPIO2` IRQ disables `U12`; latches `0.000 V` after 3 retries | Zero spark, zero trace/pad burn, zero sag on `V3V3_SYS` (`ESP32-S3` and `CM4` unaffected). |
| **Wet fork shorts `Pin 3`/`Pin 4` (`SDA`/`SCL`) to `GND` while powered** | Tray `R3/R4` (`10 kΩ`) + `R1/R2` (`100 Ω`) + `R43/R44` (`100 Ω`) and MCU `R39/R40` (`10 kΩ`) limit current | `I_short ≈ 0.33 mA` tray side + `≈ 0.33 mA` across `Q2/Q3` (`< 0.7 mA` total); `I2C0` (`VL53L5CX`/`LM75A`) completely unaffected | Zero internal bus lockup; firmware flags scale bus fault cleanly. |

---

## 4. Input Protection Chain & Two-Layer Unbypassable Pump Safety

### 4.1 12 V Front-End Input Protection (`companion-mainboard.tsx`)

`PJ-063AH` (8 A barrel jack) → `16 AWG` silicone wire → `J2` (`KF301-5.0-2P`, `17 A`) → **`F1` (`Littelfuse 0451004.MRL`, `4.0 A` fast-acting SMD fuse, `C27515`)** → **`Q1` (`AO4407A`, `C16072`, SOIC-8 P-FET, `-30 V / -12 A / 14 mΩ / ±20 V V_GS`)** + **`D2` (`BZT52C15`, `15 V` gate Zener)** + `R19` (`100 kΩ`) → **`D1` (`SMAJ15A`, `C571368`, downstream of `Q1` on protected `V12`, `15 V` standoff / `16.7 V` min breakdown / `24.4 V` max clamp)** → `2× 470 µF / 25 V` SMD bulk capacitors (`C14`, `C15`) on `V12_ISLAND`.

- **Thermal dissipation across `Q1`:** At `2.71 A` worst-case locked-rotor peak, $P_{Q1} = 2.71^2 \times 0.014 = \mathbf{0.103\text{ W}}$; even at full `4.0 A` fuse rating, $P_{Q1} = 4.0^2 \times 0.014 = \mathbf{0.224\text{ W}}$ (imperceptible rise in SOIC-8).
- **Reverse-polarity adapter (`-12 V` center-negative):** `Q1` gate pulls positive relative to drain/source → P-FET stays OFF, blocking reverse current losslessly (`0 W`).
- **Overvoltage adapter (`24 V` laptop brick):** `D1` (`SMAJ15A`) breaks down above `16.7 V`, clamps surge below the `25 V` bulk capacitor and `28 V` `TPS54302` ratings, and draws fault current through `F1` (`4.0 A` fast fuse) which opens cleanly before traces or downstream silicon overheat.
- **Rail supervision (`V12_DIV_ADC`, `GPIO1`):** `R20 = 100 kΩ` / `R21 = 10 kΩ` (`11:1` ratio) reads `1.091 V` at `12.0 V` and `2.218 V` at `24.4 V` clamp (safely within ESP32-S3 ADC limits). Firmware (`safety_interlocks.cpp`) inhibits pumps and maintenance on brownout (`< 10.2 V`, recovers `≥ 10.8 V`) or overvoltage (`> 14.2 V`, recovers `≤ 13.6 V`).

### 4.2 Two-Layer Unbypassable Hardware Pump Safety Watchdog

No cloud LLM response, Linux `CM4` hang, or frozen/runaway `ESP32-S3` GPIO can hold a peristaltic pump ON indefinitely. Both layers sit downstream of the `ESP32-S3` with zero software bypass pin:

```text
ESP32 GPIO11 (10 Hz WDT_HB, R6 10k PD) ──► [U2 TPS3823-33DBVR (1.6 s)] ──► WDT_OK ──┐
                                                                                     ├──► [U5 SN74LVC1G08] ──► HW_SAFETY_OK
ESP32 PUMP_A_IN1/2 (GPIO4/5) ──┬──────────► [U3 ATtiny202-SSNR, UPDI-locked]         │         │               (R8 100k PD;
ESP32 PUMP_B_IN1/2 (GPIO6/7) ──┤            (5.0 MHz RC, 190.6 us tick, 6.50 s max)  │         │                read on GPIO12)
                               │            └──► PA3 MAXRUN_OK (R7 100k PD) ─────────┘         ▼
                               │                                              [U6, U7 2× SN74LVC2G08DCTR]
                               └──── (R9,R10,R13,R14 100k PDs) ─────────────► (R11,R12,R15,R16 100k PDs)
                                                                                     │
                                                                                     ▼ (<100 ns coast-off on fault)
                                                                              [U8, U9 2× DRV8870DDAR]
                                                                              (R17,R18 0.2 Ω 1W -> 1.65 A HW OCP)
```

1. **Layer A — `1.6 s` MCU Freeze Supervisor (`U2` `TPS3823-33DBVR`, `LCSC C7719`):**
   - `ESP32-S3 GPIO11` toggles at `10 Hz` (`50 ms` half-period) into `WDI` (with mandatory `R6 = 10 kΩ` pull-down so Hi-Z boot/fault states cannot float-disable the watchdog).
   - Any firmware hang `> 1.6 s` asserts `WDT_OK` (`N_RESET`) LOW, simultaneously resetting `ESP32-S3` (`J13` `WDT_EN` jumper → `R2` → `ESP_EN`; leave `J13` open only during factory USB-CDC flashing) and dropping `HW_SAFETY_OK` LOW.
2. **Layer B — Frozen Non-OTA Hardware Pump Integrator (`U3` `ATtiny202-SSNR`, `LCSC C615531`, SOIC-8):**
   - **Independent & immutable:** Runs `~60` lines of bare-metal C ([`attiny202-watchdog/main.c`](../hardware/pcb/attiny202-watchdog/main.c), [`watchdog_core.h`](../hardware/pcb/attiny202-watchdog/watchdog_core.h)) from its internal `20 MHz / 4 = 5.0 MHz` RC oscillator (Microchip SOA-compliant across `1.8–5.5 V` down to `2.6 V` BOD) with its own `256 ms` internal WDT (`WDT_PERIOD_256CLK_gc`) and `50.0 ms` boot-idle interlock (`PA3` held LOW until both channels read continuously idle for `50.0 ms`). Programmed once via `J12` (`UPDI`) and **NVMCTRL / UPDI fuse-locked at factory commissioning** — physically unmodifiable via OTA, UART, USB, or BLE.
   - **Alias-free `20 kHz` PWM integration:** `TCB0` polls `PUMP_A_IN1/2` (`PA6/PA7`) and `PUMP_B_IN1/2` (`PA1/PA2`) every **`190.6 µs`** (`953` clock cycles @ `5.0 MHz`). Because `953` (`0.2 µs` cycles) is prime with $\gcd(953, 250) = 1$ against the `50.0 µs` (`250`-cycle @ `5.0 MHz`, `20 kHz`) PWM period, every `250` samples (`47.65 ms`) sweeps all `250` phase bins uniformly with `0.00%` duty-cycle aliasing bias (`~7×` CPU headroom).
   - **DRV8870 truth-table decoding (`ch_on = in1 ^ in2`):** Coast `(0,0)` and active Brake `(1,1)` accumulate `0 µs`; both Forward `(1,0)` and Reverse `(0,1)` integrate toward the ceiling (preventing stuck-reverse motor overheating).
   - **Hard `6.50 s` (`≤ 93 mL`) ceiling & independent `3.00 s` idle reset:**
     - **Stuck-HIGH (`100%` duty) or stuck-reverse:** Trips `MAXRUN_OK` (`PA3`) LOW strictly at **`6.500 s`** (`< 200 µs` latency), limiting worst-case single-fault discharge on the faster Head B (`14.3 mL/s`) to **`6.50 × 14.3 = 92.95 mL` (`≤ 93 mL`)** — fits inside a standard glass or the `129.8 mL` drip tray! At normal `2.30 mL/s` laminar rate, `6.50 s` is `14.95 mL`.
     - **Low-duty runaway immunity:** Stuck `50%` `20 kHz` PWM trips strictly at `13.000 s` wall-clock (`6.50 s` cumulative ON); rapid pulsing with `< 3.00 s` OFF gaps never resets the accumulator.
     - **Permanent latch:** Once tripped, `MAXRUN_OK` stays latched LOW indefinitely until a full `VDD` power-on reset.
     - **Zero false trips on legitimate kitchen use:** Independent per-channel `3.00 s` continuous OFF reset passes `38 s` Brio 32 oz pours (`≤ 6.08 s` cumulative ON), back-to-back `6.0 s` Ch A → `0 ms` → `6.0 s` Ch B rinses, and the `6.0 s` forward → `3.0 s` settle → `2.0 s` reverse Cup Rinse with zero bypass pin.
3. **Hardware Gate & Motor OCP Stage (`U5`, `U6`, `U7`, `U8`, `U9`):**
   - `U5` (`SN74LVC1G08`) combines `MAXRUN_OK AND WDT_OK → HW_SAFETY_OK` (also sampled by `ESP32-S3 GPIO12` for persistent fault logging).
   - `2× SN74LVC2G08DCTR` (`U6`, `U7`, `C352973`) AND all four `DRV8870` inputs with `HW_SAFETY_OK`; `100 kΩ` pull-downs (`R9–R16`) on both sides of the gates eliminate boot twitches and force both `DRV8870DDAR` H-bridges (`U8`, `U9`) to **Coast `(0,0)` within `< 100 ns`** on any fault.
   - Each `DRV8870DDAR` enforces **`1.65 A` hardware OCP** via `R17/R18 = 0.2 Ω 1 W 1206` (`I_TRIP = V_REF / (10 × R_ISEN) = 3.3 / 2.0 = 1.65 A`; peak sense resistor dissipation `0.544 W` on a `1 W` package), protecting brushed motors and harnesses against locked-rotor stall.

---

## 5. Regulatory Scope (Direct-to-Consumer US)

Per [`business/regulatory.md`](../../business/regulatory.md), Companion is sold direct-to-consumer via `homesodamachine.com`; no UL or ETL end-product listing is held or sought, and no refrigerant regulations (EPA Section 608 / SNAP / UL 60335-2-24 / AIM Act) apply because Companion contains zero refrigeration circuit.

| Regulatory Domain | Current Posture & Exact Technical Scope | Open Pre-Commercial Gate |
|---|---|---|
| **Electrical Safety (Class-II SELV)** | Powered strictly by UL/cUL ES60601-1 (2×MOPP) & 62368-1 listed **`Mean Well GSM60B12-P1J`** + UL `Qualtek 223020-01` cord; countertop appliance runs strictly at `≤ 12.0 VDC` ES1 SELV (`0 VAC` inside enclosure). | Verify brick/cord lot markings and `PJ-063AH` / `4 A` fuse clearing during Unit-1 bench & Commissioning Gate 1. |
| **FCC Part 15 Subpart C (Modular Radio Grants)** | Integrates two pre-certified modular transceivers: **`ESP32-S3-WROOM-1-N16R8`** (**FCC ID `2AC7Z-ESPS3WROOM1`**, 2.4 GHz Wi-Fi/BLE Single Modular Approval, 20 cm mobile separation; full 4-layer antenna keepout enforced on `companion-mainboard.tsx`) and **`Raspberry Pi CM4102000`** (**FCC ID `2ABCB-RPICM4`**, 2.4/5 GHz Wi-Fi 5 + BT 5.0 Modular Approval, onboard PCB trace antenna). `Waveshare 1.47"` display module radio stays disabled in firmware (pure `UART2` slave). Rear nameplate/label displays *"Contains FCC ID: 2AC7Z-ESPS3WROOM1, 2ABCB-RPICM4"*. | Confirm simultaneous-transmission / co-location MPE evaluation (if ESP32-S3 BLE and CM4 Wi-Fi transmit concurrently within `20 cm`) before commercial scale shipments. |
| **FCC Part 15 Subpart B (Unintentional Radiators)** | Modular grants cover intentional RF transmission only; the integrated countertop host (digital clocks, `TPS54302` bucks, `20 kHz` PWM pump drives, CSI-2 ribbons) is subject to **FCC Part 15 Subpart B Class B (residential)** unintentional-radiator SDoC before commercial US marketing. | Pre-compliance & SDoC emissions scan on a finished Rev A unit prior to general commercial sale (exempt during R&D / non-commercial evaluation). |
| **CPSC General Safety Duty (15 U.S.C. § 2064)** | Applies to every US consumer product regardless of listing: product must not present an unreasonable risk of injury. Directly addressed by `0 VAC` countertop SELV, `4 A` fuse + `AO4407A` + `SMAJ15A`, `0.000 V` dead-rail pogo, `ATtiny202` `6.50 s` pump ceiling, and `4.76 mm` steel base ballast (`20.4 N` tip resistance). | Maintained continuously across FMEA ([`fmea.md`](fmea.md)) and 7-gate factory commissioning. |

---

## 6. Verification & Commissioning Proof Matrix

| Requirement | Automated / Source Verification | Physical Bench / Factory Gate |
|---|---|---|
| **PCB Clearance, Drills, Netlist, Ampacity & Decoupling** | `gerber-check --netlist --min-clearance-mm 0.14 --min-drill-mm 0.2` + Gates 1–13 on `companion-mainboard` & `companion-subpanel` | Rev A JLCPCB first-article inspection |
| **ATtiny202 `6.50 s` Ceiling, `3.00 s` Reset & `190.6 µs` Co-Prime PWM** | [`attiny202-watchdog/test_watchdog.c`](../hardware/pcb/attiny202-watchdog/test_watchdog.c) (all `7` host suites: Brio 32 oz, back-to-back rinses, stuck-HIGH `6.500 s` latch, `50%` PWM `13.000 s`, rapid-pulse anti-cheat, brake/reverse, `test_boot_idle_interlock`) + [`test_safety_interlocks.cpp`](../firmware/test/test_safety_interlocks/test_safety_interlocks.cpp) | Commissioning Gate 1: inject stuck-HIGH on Ch A & B → verify `MAXRUN_OK` trips at `6.50 ± 0.05 s`, latches LOW, enforces `50.0 ms` boot-idle interlock, and requires `VDD` POR |
| **`0.000 V` Dead-Rail Pogo, `135 mA` Clamp & `V12` Hysteresis** | [`test_safety_interlocks.cpp`](../firmware/test/test_safety_interlocks/test_safety_interlocks.cpp)`::test_hall_gated_dead_rail_pogo_short_fault_and_recovery`, `test_hw_safety_fb_latch_logging_and_v12_hysteresis` | Commissioning Gate 1: DMM verifies `< 0.005 V` on detached pads; intentional `Pin 1–Pin 2` dead-short verifies `≤ 160 mA` clamp + `GPIO2` IRQ lockout; Gate 5: 10-cycle pogo repeatability `≤ ±0.5 g` |
| **12 V Input Protection & IPX4 Splash Containment** | CAD seam/pocket geometry verified in [`body.rs`](../hardware/cad/body.rs) & [`tray.rs`](../hardware/cad/tray.rs) | Unit-1 Qualification: `24 V` brick / reverse-polarity plug test (`0` smoke, fuse clears cleanly); `16 oz` top-pour splash & wet-fork salty-puddle soak test |
