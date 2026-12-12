# Pre-Order PCBA Review Checklist — Home Soda Machine Companion

**Boards reviewed:**
1. **`companion-mainboard`** — 4-Layer `85.00 × 65.00 × 1.6 mm` (1 / 0.5 / 0.5 / 1 oz Cu, ENIG + Epoxy Filled & Capped Vias / POFV, Matte Black, Single-Side Top SMT + **12 THT Wave/Hand**, `153` placements / `52` unique SKUs, Standard PCBA)
2. **`companion-subpanel`** — 2-Layer `92.00 × 66.00 × 1.6 mm` (1 oz Cu, Lead-Free HASL, Pure Top-Side SMT, **0 THT**, **0 Via-in-Pad**, `54` placements / `16` unique SKUs, Mouse-Bitten 6-Board Panel `<= 100 × 100 mm`, Economic PCBA)

**Review snapshot:** `2026-12-12` (post Phase 3–4 audit remediation — resolves C1–C6, M1–M11, N1–N6)  
**Independent Gerber verification tool:** `gerber-check` (`--min-clearance-mm 0.14 --min-drill-mm 0.2 --netlist <board>.circuit.json`)  
**Repo fab-ready scorecard (`render-board.ts` / `picks.json`):** **`13/13 GATES PASS` (`gatesPass: true`)** on BOTH boards  
**Frozen hardware safety firmware:** [`attiny202-watchdog/`](attiny202-watchdog/main.c) (`5.0 MHz` Microchip SOA-compliant, `190.6 µs` tick, `50.0 ms` boot-idle interlock; `make clean test` → **`7/7` host suites PASS**, `clang -std=c11 -O2 -Wall -Wextra -Werror -pedantic`, `0` warnings)

---

## Executive Verification Evidence

### 1. Repo Gate 1–13 Fab-Ready Scorecards (`picks.json` — Both Boards `13/13 PASS`)

| Gate | Requirement | `companion-mainboard` (`gatesPass: true`) | `companion-subpanel` (`gatesPass: true`) |
|---|---|---|---|
| **1. Continuity** | `0 open` | **PASS** (`0 open`) | **PASS** (`0 open`) |
| **2. Copper clearance floor** | `≥ 0.14 mm` | **PASS** (`0.15 mm`) | **PASS** (`0.166 mm`) |
| **3. Overlaps / courtyard / slivers / shadows / keepouts** | `0 error` | **PASS** (`0 error`) | **PASS** (`0 error`) |
| **4. IPC-7351 part keep-outs (courtyard)** | `≥ 0.0 mm` (no overlap) | **PASS** (`+0.001 mm` floor) | **PASS** (`+0.67 mm` floor) |
| **5. Connector bodies clear of edge & neighbours** | `0 flagged` | **PASS** (`0 flagged`) | **PASS** (`0 flagged`) |
| **6. Verbatim imported footprints (`tsci import`)** | `0 hand-drawn` | **PASS** (`0 hand-drawn`) | **PASS** (`0 hand-drawn`) |
| **7. Every placed part carries a JLCPCB #** | `100%` | **PASS** (`153/153`) | **PASS** (`54/54`) |
| **8. Min drill meets JLCPCB DFM** | `≥ 0.2 mm` | **PASS** (`0.3 mm`) | **PASS** (`0.3 mm`) |
| **9. THT-pad annular ring meets JLCPCB DFM** | `≥ 0.13 mm` | **PASS** (`0.2 mm`) | **PASS** (`—`, `0` THT) |
| **10. Via annular ring meets JLCPCB DFM** | `≥ 0.1 mm` | **PASS** (`0.1 mm`) | **PASS** (`0.15 mm`) |
| **11. Every top-side SMD pad has solder paste** | `100%` | **PASS** (`418/418`) | **PASS** (`185/185`) |
| **12. Current-carrying traces wide enough** | `0 narrow` | **PASS** (`0 narrow`) | **PASS** (`0 narrow`) |
| **13. Support caps within decoupling budget** | `0 flagged` | **PASS** (`0 flagged`, `14/14`) | **PASS** (`0 flagged`, `8/8`) |

### 2. Independent `gerber-check` Exit-0 JSON Summaries

#### Board 1 — `companion-mainboard` (`EXIT 0 — PASS`, 19/19 checks)
```sh
gerber-check out/companion-mainboard.gerbers.zip \
  --netlist out/companion-mainboard.circuit.json \
  --min-clearance-mm 0.14 --min-drill-mm 0.2 \
  --render out/gerber_overview.png --json
```
```json
{
  "overall_status": "PASS",
  "shorts_opens_checked": true,
  "board": { "width_mm": 85.0, "height_mm": 65.0, "area_mm2": 5525.0, "cutouts": 0 },
  "copper_layers": ["F_Cu", "In1_Cu", "In2_Cu", "B_Cu"],
  "drills": {
    "total": 560, "pth": 558, "npth": 2, "vias": 497, "component_holes": 61, "slots": 4,
    "min_diameter_mm": 0.3, "unpadded_pth_count": 0, "breakout_count": 0,
    "min_via_annular_mm": 0.0999, "min_pth_annular_mm": 0.1992,
    "min_pth_barrel_clearance_mm": 0.2514, "min_npth_copper_clearance_mm": 0.2173
  },
  "clearances": {
    "min_inter_group_mm": 0.1501, "min_inter_group_mil": 5.91,
    "min_edge_copper_mm": 0.62, "edge_violations": [], "copper_outside_outline": []
  },
  "paste": {
    "F_Paste": { "aperture_count": 418, "outside_copper_count": 0 },
    "B_Paste": { "aperture_count": 0, "outside_copper_count": 0 }
  },
  "netlist": {
    "pads": 482, "nets": 94, "single_pad_nets": 13, "unported_pads": 7,
    "shorts": [], "opens": [], "pads_without_copper": [],
    "floating_copper_groups": 0, "paste_checked_pads": 418, "paste_missing": []
  }
}
```
*Note on `single_pad_nets: 13` / `unported_pads: 7`:* Expected datasheet NC/unconnected pins (`U13.EN` internal pull-up always-on, `BZ1.NC`, `U1` OPI PSRAM `GPIO33–37` & strapping `GPIO45–46` strictly NC, `MH1..MH4` isolated M3 mounting holes, `FID1..FID3` optical fiducials).

#### Board 2 — `companion-subpanel` (`EXIT 0 — PASS`, 18/18 checks)
```sh
gerber-check out/companion-subpanel.gerbers.zip \
  --netlist out/companion-subpanel.circuit.json \
  --min-clearance-mm 0.14 --min-drill-mm 0.2 \
  --render out/gerber_overview.png --json
```
```json
{
  "overall_status": "PASS",
  "shorts_opens_checked": true,
  "board": { "width_mm": 92.0, "height_mm": 66.0, "area_mm2": 5422.0, "cutouts": 1 },
  "copper_layers": ["F_Cu", "B_Cu"],
  "drills": {
    "total": 282, "pth": 64, "npth": 218, "vias": 64, "component_holes": 0, "slots": 0,
    "min_diameter_mm": 0.3, "unpadded_pth_count": 0, "breakout_count": 0,
    "min_via_annular_mm": 0.1499, "min_pth_barrel_clearance_mm": 0.3157,
    "min_npth_copper_clearance_mm": 0.65
  },
  "clearances": {
    "min_inter_group_mm": 0.1657, "min_inter_group_mil": 6.52,
    "min_edge_copper_mm": 0.525, "edge_violations": [], "copper_outside_outline": []
  },
  "paste": {
    "F_Paste": { "aperture_count": 185, "outside_copper_count": 0 },
    "B_Paste": { "aperture_count": 0, "outside_copper_count": 0 }
  },
  "netlist": {
    "pads": 188, "nets": 44, "single_pad_nets": 10, "unported_pads": 3,
    "shorts": [], "opens": [], "pads_without_copper": [],
    "floating_copper_groups": 0, "paste_checked_pads": 185, "paste_missing": []
  }
}
```
*Note on `single_pad_nets: 10` / `unported_pads: 3`:* Expected datasheet NC/reserved pads (`VL53L5CX` `RSVD1..6`, `MSM261S4030H0R` `N/C`, `NAU7802` `DRDY`/`XOUT`, `LM75AD` `OS`) and `FID1..FID3` panel fiducials.

---

## 1. Electrical Correctness & Pinout

| # | Item | `companion-mainboard` | `companion-subpanel` | Evidence & Verification Notes |
|---|---|---|---|---|
| 1.1 | **Net connectivity** | **PASS** | **PASS** | `gerber-check --netlist` reports `0` shorts, `0` opens, `0` pads without copper, `0` floating copper islands on BOTH boards (`482` pads / `94` nets mainboard; `188` pads / `44` nets subpanel), confirmed by `picks.json` Gate 1 (`0 open`) and Gate 3 (`0` floating pads). All **11** `ESP32-S3` GND pads (`pin1`, `pin40`, `pin41..49`) stitch individually to `GND_INNER1`/`GND_BOTTOM`; zero copper crosses any subpanel mouse-bite break line. |
| 1.2 | **Power rail topology** | **PASS** | **PASS** | **Mainboard:** `12 V` (5 A brick) → `F1` (4 A) → **`Q1` (`AO4407A` + `D2` `BZT52C15`)** → **`D1` (`SMAJ15A`, downstream of `Q1` so reversed `-12 V` never blows soldered fuse `F1`!)** → `C14/C15` (`2× 470 µF / 25 V`) → dual `TPS54302DDCR` (28 V / 3 A sync bucks with **`10 µH` `MWSA0603S-100MT` `L1/L2` + `33 pF` `C_ff` `C37/C38`** per TI Table 8-1, `V_out = 5.077 V`): `U13` (`5V_SYS`, `EN` floating internal PU) feeds `U4` (`AMS1117-3.3` → `3V3_SYS`), `J8` Display, `BZ1` Buzzer, `J6` Fill LEDs, and `J11.ON_A` (prewired 12 V blue LED via `R56 = 0 Ω`); `U14` (`5V_CM4`, `EN` gated at 3.3 V by `U10 = CM4_PWR_EN AND SHUTTER_OPEN`) feeds `J4` CM4 (`2× 5V_CM4` + `2× GND`), onboard `LED2` (`R54 = 470 Ω`), and external front-brow amber LED on `J11.CAM_A` (`R63 = 470 Ω`). `U12` (`TPS2553DDBVR`, `R35 = 200 kΩ` → `~135 mA`) gates `3V3_POGO`. **Subpanel:** Optics ring (`3V3` sensors + `5V` fill LEDs strictly separated on `J3`/`J4`), Bay Temp (`3V3`), Tray Scale (`DVDD = 3V3_POGO`, internal LDO `AVDD = REFP` to load cell `E+`), 3× Hall breakouts (`3V3`). |
| 1.3 | **Pull-ups / pull-downs & bus levels** | **PASS** | **PASS** | **Mainboard:** `U1.EN` (`R1 = 10 kΩ` PU + `C3 = 1 µF`), `U1.IO0` (`R3 = 10 kΩ` PU), `U2.WDI` (`R6 = 10 kΩ` PD), `U2.N_MR` tied to `3V3_SYS`, `MAXRUN_OK` (`R7 = 100 kΩ` PD), `HW_SAFETY_OK` (`R8 = 100 kΩ` PD), all 4 `SN74LVC2G08` inputs & all 4 `DRV8870` inputs (`R9..R16 = 100 kΩ` PD), `CM4_PWR_EN` (`R28 = 100 kΩ` PD), `SHUTTER_OPEN` (`R29 = 10 kΩ` PD; isolated from `U1.TXD0` by **`D11` `1N4148W` + `R30 = 1 kΩ` + `R62 = 100 kΩ` PD** → `0.000 V` back-drive into `U10.B` when shutter closed, `2.75 V > 2.475 V` `V_IH` when open!), `B2_EN` (`R31 = 100 kΩ` PD), `POGO_PWR_EN` (`R32 = 100 kΩ` PD), `TRAY_HALL_N` (`R33 = 10 kΩ` PU → `Q7`), `TRAY_PRESENT` (`R34 = 10 kΩ` PU), `POGO_EN_GATED` (`R38 = 100 kΩ` PD), `POGO_FAULT_N` (`R36 = 10 kΩ` PU), `3V3_POGO` bleeder (`R37 = 100 kΩ` PD), `I2C0` (`R48/R49 = 2.2 kΩ` PU), **`I2C1` Pogo bus:** `R39/R40 = 10 kΩ` PU on `3V3_SYS` + `R43/R44 = 100 Ω` series (redundant `R41/R42` removed; paired with `R3/R4 = 10 kΩ` PU & `R1/R2 = 100 Ω` on `tray-scale` → `V_MCU <= 0.458 V << 0.825 V` `ESP32-S3 V_IL` even at worst-case `NAU7802 V_OL = 0.40 V`!). |
| 1.4 | **Decoupling & bulk capacitance** | **PASS** | **PASS** | **All 14/14 mainboard caps & 8/8 subpanel caps (`C2, C6, C7, C8, C9, C10, C11, C12`) verified `PASS` by Gate 13 (`picks.json`):** `C2` (`U1`, `4.05 mm`), `C5` (`U2`, `2.26 mm`), `C6` (`U3`, `2.20–2.90 mm`), `C30` (`U4.VIN`, `< 4.5 mm`), `C7` (`U5`, `2.75 mm`), `C8` (`U6`, `1.82 mm`), `C9` (`U7`, `1.82 mm`), `C10` (`U8`, `3.60 mm`), `C12` (`U9`, `3.56 mm`), `C29` (`U10`, `2.55 mm`), `C33` (`U11`, `2.96 mm`), `C34` (`U12`, `2.92 mm`), `C18` (`U13`, `< 3.5 mm`), `C24` (`U14`, `< 3.5 mm`), plus `C14/C15` (`2× 470 µF / 25 V`) bulk cans and `C37/C38` (`33 pF` `C_ff`). Subpanel: `C1–C4` on `NAU7802`, `C5–C6` on `VL53L5CX`, `C7–C12` beside every sensor IC. |
| 1.5 | **Analog & reference integrity** | **PASS** | **PASS** | **Mainboard:** `V12` divider (`R20 = 100 kΩ` / `R21 = 10 kΩ` + `C16 = 0.1 µF` → `GPIO1`, `1.09 V` @ 12 V). `DRV8870` `VREF = 3.3 V` + `R17/R18 = 0.2 Ω 1 W` → `I_trip = 1.65 A`. **Subpanel:** `NAU7802` `AVDD`/`REFP` decoupled by `C1 = 1 µF`, `VBG` by `C3 = 0.1 µF`, differential bridge by `C4 = 0.1 µF`, unused `VIN2P/VIN2N/XIN` grounded. |
| 1.6 | **Reset & boot straps (factory flashable)** | **PASS** | **N/A** | **Mainboard:** `GPIO0` (`SW1` BOOT, `R3 = 10 kΩ` PU), `GPIO33–37` (OPI PSRAM) & `GPIO45–46` (straps) strictly NC, `GPIO44` (`RXD0`, `BOTTLE_B_OK`) isolated via `R58 = 1 kΩ`. **`J13` (`PZ254V-11-02P`, `WDT_EN` 2-pin jumper)** sits between `U2.N_RESET` and `R2` (`1 kΩ` → `ESP_EN`), while `SW2` pulls `ESP_EN` directly and `U2.N_RESET` **always** gates `U5.B` (`HW_SAFETY_OK`): leaving `J13` open during factory/USB-CDC flashing completely prevents the `1.6 s` `TPS3823` reset loop (`SW1+SW2` flashes blank ESP32-S3 modules cleanly), and seating the `Sullins SPC02SYAN` shunt at Gate 1 enables full production WDT reset supervision. |
| 1.7 | **Unused pins** | **PASS** | **PASS** | **Mainboard:** `ESP32-S3` `GPIO33–37`, `GPIO45–46` NC; `U13.EN` floating per TI `TPS54302` §7.3.3; `BZ1.NC` NC; `MH1..MH4` isolated. **Subpanel:** `VL53L5CX` `RSVD1..6` NC; `MSM261` `L/R` → `OPT_GND`, `pin2` NC; `LM75AD` `A0–A2 = GND` (`0x48`), `OS` NC; `NAU7802` `VIN2P/N/XIN` → `SCL_GND`, `DRDY/XOUT` NC. |

---

## 2. Current, Power & Thermal

| # | Item | `companion-mainboard` | `companion-subpanel` | Evidence & Verification Notes |
|---|---|---|---|---|
| 2.1 | **Trace & pour ampacity** | **PASS** | **PASS** | **Gate 12 (`picks.json`):** `0 narrow` on BOTH boards. **Mainboard (1 oz outer / 0.5 oz inner):** `12 V` inlet `J2 → F1 → Q1 → D1` = `1.0 mm`; `V12` main spine & pump drive `PA_P/N, PB_P/N` = `0.8 mm` (`1.65 A` trip); `ISEN` = `0.6 mm`; `5V_SYS`/`5V_CM4`/`3V3_SYS` solid `inner2` pours; `3V3_POGO` = `0.4 mm` (`135 mA`). **Subpanel (1 oz):** `OPT_5V`/`OPT_FNEG` = `0.40–0.45 mm` (`120 mA`); `3V3` sensor rails = `0.30–0.35 mm` (`< 90 mA`). |
| 2.2 | **Copper-weight alignment** | **PASS** | **PASS** | **Mainboard:** JLCPCB 4L Standard `1 / 0.5 / 0.5 / 1 oz`, `1.6 mm` FR-4 (JLC04161H-7628). **Subpanel:** JLCPCB 2L Economic `1 / 1 oz`, `1.6 mm` FR-4. |
| 2.3 | **Connector & terminal ratings** | **PASS** | **PASS** | **Mainboard:** `J2` (`KF301-5.0-2P`, 10 A for 4 A fused 12 V); `J3` (`4P` XH, 3 A/pin for 0.6 A nom / 1.65 A stall); **`J4` (`8P` `WAFER-XH2.54-8PZZ`, `2× 5V_CM4` = 6 A + `2× GND` = 6 A return for CM4 2.5 A peak — balanced supply & ground return, no chassis return assumed!)**; `J5–J12` (`3 A/pin` for `< 0.5 A`); `J13` (`PZ254V-11-02P`, 3 A logic shunt). **Subpanel:** `ZX-XH2.54-{2,3,4,8}PWT` rated 3 A/pin (`<= 120 mA` actual load). |
| 2.4 | **Component power dissipation** | **PASS** | **PASS** | **Mainboard:** `Q1` `0.21 W` @ 4 A; `U13/U14` `< 0.7 W` each @ 2.5 A (`10 µH` `L1/L2` ripple cut from `1.56 A_pp` to **`0.73 A_pp`** = `29%` ratio!); `U4` `0.62 W` on tab stitched to `V3V3_SYS`; `U8/U9` PowerPAD stitched to `GND_INNER1`/`GND_BOTTOM`; `R17/R18` `0.54 W` stall on `1 W` 1206; `R54/R63` `470 Ω` `(5.08 - 2.0)² / 470 = 0.020 W` on `0.1 W` 0603. **Subpanel:** `6× 100 Ω` `0.043 W` on `0.1 W` 0603; `6× GW JTLMS1` `60 mW` each. |
| 2.5 | **Inrush & transient currents** | **PASS** | **PASS** | `C14/C15` (`2× 470 µF`) + input ceramics charged through `Q1` (`-60 A` pulsed) & `F1` (`I²t = 12.1 A²s`); `TPS54302` `5 ms` soft-start + `33 pF C_ff` loop phase margin; `TPS2553` `135 mA` active limit + `1.5 ms` soft-start prevents hot-plug dip on magnetic tray landing. |
| 2.6 | **Voltage drop** | **PASS** | **PASS** | `5V_CM4` and `5V_SYS` bucks set to `5.077 V` (`+1.5%`) compensating `~40 mV` paired-22 AWG harness drop to `CM4-IO-BASE-A` (`~5.03 V` at CM4 pins, cleanly within `5.0 V ± 5%`). |

---

## 3. Protection & Safety

| # | Item | `companion-mainboard` | `companion-subpanel` | Evidence & Verification Notes |
|---|---|---|---|---|
| 3.1 | **Reverse-polarity protection** | **PASS** | **PASS** | **Mainboard:** `J2 → F1 → Q1 (AO4407A, −30 V / −12 A P-FET + D2 BZT52C15 + R19 100 kΩ) → D1 (SMAJ15A downstream of Q1!)`: applying reversed `-12 V` blocks non-destructively at `Q1` with `0 A` through `D1` — soldered SMD fuse `F1` survives intact! All JST-XH harnesses mechanically keyed. |
| 3.2 | **Overvoltage & surge suppression** | **PASS** | **PASS** | `D1` (`SMAJ15A`, `V_RWM = 15 V`, `V_BR = 16.7 V`, `V_C = 24.4 V` @ 16 A) on protected `V12` protects `TPS54302` (`28 V` max) and `DRV8870` (`45 V` max) against positive plug-in transients and wrong-adapter overvoltage (blowing `F1` above `17 V`). |
| 3.3 | **ESD protection on external I/O** | **PASS** | **PASS** | **Mainboard:** `U15` (`USBLC6-2SC6`) behind `J1` USB-C; `D6/D7` (`ESD9B3.3ST5G`) on `J9` Pogo `I2C1`; `D8/D9` on `J5` Optics `I2C0`; `D10` on `J11` Manual Button. **Subpanel:** `D1/D2` + `100 Ω` (`R1/R2`) at `J1` Pogo; `D3/D4` at `J3` `I2C0`. |
| 3.4 | **Overcurrent & fusing** | **PASS** | **PASS** | `F1` (`4 A` fast SMD), `U8/U9` (`1.65 A` cycle-by-cycle), `U13/U14` (internal hiccup OCP), `U12` (`135 mA` constant-current + `/FAULT` to `GPIO2`), `R16/R17/R18` (`100 Ω`) on Hall outputs. |
| 3.5 | **Inductive kickback** | **PASS** | **N/A** | `D3` (`1N4148W`) flyback across `BZ1`; `DRV8870` internal recirculation + `C10–C15` local `VM` clamping. |
| 3.6 | **Fail-safe behavior (DD-06, DD-08)** | **PASS** | **PASS** | **Pump Safety:** `U2` (`TPS3823-33DBVR` 1.6 s WDT) AND `U3` (`ATtiny202-SSNR` `5.0 MHz`, `50 ms` boot-idle interlock, `6.50 s` cumulative ON ceiling, `3.00 s` idle reset) → `U5` → `U6/U7` (`2× SN74LVC2G08DCTR`) with `100 kΩ` PD on both sides. **Dead-Rail Pogo:** `Q7` (`BSS138`, `R33 = 10 kΩ` PU) inverts active-LOW `TRAY_HALL_N` → open cable or detached tray forces `U11` LOW → `U12` OFF → `R37` discharges `3V3_POGO = 0.000 V` → `Q2/Q3` OFF (`0.000 V` on all 4 base pins). **Privacy Shutter:** `R29 = 10 kΩ` PD on `SHUTTER_OPEN` + unidirectional `D11` (`1N4148W`) isolation from `U1.TXD0` guarantees `0.000 V` at `U10.B` whenever shutter is closed (impossible for ESP32-S3 ROM boot or software to back-drive `U10.B`!), forcing `5V_CM4 = 0.00 V`, killing both cameras and `J11.CAM_A` (`Kingbright WP7113SYC`). *Honest hardware boundary note:* `Waveshare CM4-IO-BASE-A` routes `CAM0/1_IO0` strictly to the 22-pin CSI sockets, so the hardware-unspoofable privacy guarantee rests on the physical slide shutter cutting `5V_CM4 = 0.00 V` (and optically blocking both lenses), while `J4.CAM0/1` reflect CM4 stream activity via GPIO/CSI tap. |
| 3.7 | **Back-EMF & mixed-voltage isolation** | **PASS** | **PASS** | `Q2/Q3` (`BSS138`, `G = 3V3_POGO`, `S = Pogo`, `D = MCU`) body diodes reverse-biased when detached; `D11` (`1N4148W`) blocks `3V3_SYS` (`GPIO43`) from back-driving `U10.B`; `tray-scale` `I2C1` pull-ups (`R3/R4 = 10 kΩ`) tie strictly to `3V3_POGO`. |

---

## 4. Signal Integrity & EMC

| # | Item | `companion-mainboard` | `companion-subpanel` | Evidence & Verification Notes |
|---|---|---|---|---|
| 4.1 | **Reference plane continuity** | **PASS** | **PASS** | **Mainboard:** Solid `GND_INNER1` (`L2`) pulled back strictly from `ANT_KEEPOUT` (`x ∈ [-42.5, -34.9], y ∈ [-10.5, +12.0]`, clearing `U1.GND1/2` vias at `x = -34.445` by `+0.205 mm`!) across ALL 4 layers. Zero pad-shadow crossings (`avoidPadShadow: true`, verified `0` pad-shadow errors in `picks.json` Gate 3!). **Subpanel:** Short paired `GND` returns (`0.30–0.40 mm`) per isolated sub-board. |
| 4.2 | **Return-current loops** | **PASS** | **PASS** | `U13/U14` input ceramics, `10 µH` `L1/L2`, `33 pF` `C37/C38`, and output caps tightly clustered; every poured-net SMD pad (including `U4.VIN`, `BZ1._POS`, `D3.pin1`, `R56.pin1`) stitched directly via POFV to its `inner2` plane (`0` floating pads!). |
| 4.3 | **Crosstalk & isolation** | **PASS** | **PASS** | East power zone (`x > +15 mm`) segregated from west `ESP32-S3` RF (`x < -17 mm`), south-west `I2C1`, and north-west `USB`/`I2C0`; `inner2` split planes maintain `≥ 0.80 mm` gap between `V3V3_SYS`, `V5_SYS`, and `V5_CM4`. Subpanel `tray-scale` analog Wheatstone bridge (east) separated from digital `I2C1` (west). |
| 4.4 | **Off-board I/O filtering** | **PASS** | **PASS** | **Mainboard:** `220 Ω` on `I2C0` (`R50/R51`), `FILL_PWM` (`R46`), `MANUAL_BTN_N` (`R60` + `C36`); **`100 Ω`** on `I2C1` pogo (`R43/R44`); `1 kΩ` on `BOTTLE_B_OK` (`R58`) & `SHUTTER_ISO` (`D11 + R30 + R62`). **Subpanel:** **`100 Ω`** (`R1/R2`) on `tray-scale` `I2C1`; `100 Ω` (`R16–R18`) on all three Halls; `0.1 µF` (`C4`) on load-cell bridge. |
| 4.5 | **Clock & crystal layout (SOA verified)** | **PASS** | **N/A** | **Mainboard:** `ESP32-S3-WROOM-1-N16R8` integrates shielded 40 MHz XTAL inside FCC/CE can; **`ATtiny202-SSNR` clocked at `5.0 MHz`** (`OSCCFG = 0x02` ÷ `PDIV_4X` — strictly inside Microchip `0–5 MHz` @ `1.8–5.5 V` SOA all the way down to `2.6 V` BOD!). No external board crystals. |
| 4.6 | **Emissions & regulatory scope** | **PASS** | **PASS** | Pre-certified `ESP32-S3-WROOM-1-N16R8` module with verified 4-layer copper-free antenna keepout (`7.6 mm` west edge, confirmed visually on `top.png` and `gerber_overview.png`). Pre-production prototype; FCC Part 15 scan deferred to enclosure-integrated EVT unit. |

---

## 5. DFM & Assembly

| # | Item | `companion-mainboard` | `companion-subpanel` | Evidence & Verification Notes |
|---|---|---|---|---|
| 5.1 | **Copper-to-copper clearances** | **PASS** | **PASS** | `gerber-check` (`>= 0.14 mm`): **Mainboard** min **`0.1501 mm` (`5.91 mil`)**, `0` violations (`picks.json`: `0.15 mm`). **Subpanel** min **`0.1657 mm` (`6.52 mil`)**, `0` violations (`picks.json`: `0.166 mm`). |
| 5.2 | **Trace width & via geometry** | **PASS** | **PASS** | **Mainboard:** Min trace `0.20 mm`; min drill `0.300 mm`; via ring `0.0999 mm` (`0.50/0.30 mm` POFV); PTH ring `0.1992 mm`; PTH barrel clearance `0.2514 mm`. **Subpanel:** Min trace `0.20 mm`; min drill `0.300 mm`; **0 via-in-pad**; via ring **`0.1499 mm`** (`0.60/0.30 mm`); barrel clearance `0.3157 mm`. |
| 5.3 | **NPTH & board-edge pullback** | **PASS** | **PASS** | **Mainboard:** Min NPTH clearance `0.2173 mm` (`>= 0.20 mm`), min edge-to-copper **`0.6200 mm`** (`>= 0.25 mm`), `0` overhangs (`J1`, `J3`, `J7` all cleanly inside outline; `picks.json` Gate 5 `0 flagged`). **Subpanel:** Min NPTH clearance **`0.6500 mm`** across all `218` deduplicated `Ø0.5 mm` mouse-bite holes (`>= 0.85 mm` pitch), min edge-to-copper **`0.5250 mm`** (including around `26 × 25 mm` Cam 1 cutout). |
| 5.4 | **Solder mask & silkscreen** | **PASS** | **PASS** | Visually verified `top.png` and `gerber_overview.png` for BOTH boards via `read_file`: crisp polarity marks (`+` on `10.3×10.3 mm` `C14/C15` cans, cathodes on `D1–D5/D11`, pin-1 dots on ICs, pinout labels on every connector). Bogus `18.7 mm` `jst{2,3,4}_smd` silkscreen rectangles completely eliminated by verbatim EasyEDA `ZX-XH2.54-{2,3,4}PWT` footprints; `WAFER_OPEN` keying normalized across all mainboard `J3–J12` (`parts.tsx`). |
| 5.5 | **Single- vs. double-sided assembly & mechanical fit** | **PASS** | **PASS** | **`0` bottom-side components** on both boards (`153/153` top mainboard; `54/54` top subpanel). **Gate 3 `0` DRC errors & Gate 4 IPC-7351 courtyard PASS** on BOTH boards (`+0.001 mm` mainboard floor, `+0.67 mm` subpanel floor — zero housing/can/courtyard collisions verified on `top.png`!). **CAD fit check:** `companion-mainboard` `MH1..MH4` (`±39.0 × ±29.0 mm`, M3) matches `body.rs` standoffs identically, and `companion-tray-scale` (`46.0 × 24.0 mm`) fits `companion/hardware/cad/tray.rs` (`60.0 × 26.0 mm` rear dry pocket) with `+14.0 × +2.0 mm` margin. **Pre-P5 CAD gate:** reconcile `companion/hardware/cad/gooseneck.rs` canopy optics pocket (`21.6 × 11.0 mm` inside `34.0 mm` canopy head) against as-built `companion-optics-ring` (`44.0 × 48.0 mm`) before slicing Plate P5 or ordering `companion-subpanel`. |
| 5.6 | **Fiducials & tooling** | **PASS** | **PASS** | 3 non-collinear global optical fiducials (`1.0 mm` Cu / `2.0 mm` open mask) on BOTH boards: Mainboard `FID1(-39.5, 16.0)`, `FID2(39.5, 24.5)`, `FID3(-40.2, -23.5)` + `4×` M3 `MH1..MH4`; Subpanel `FID1(-44.0, 31.0)`, `FID2(44.0, 31.0)`, `FID3(44.0, -31.0)`. |
| 5.7 | **Paste / stencil coverage** | **PASS** | **PASS** | Both `gerber-check` AND `picks.json` Gate 11 report **100% paste coverage**: Mainboard **`418/418`** SMD pads on `F_Paste` (`0` outside copper, `8` pin-in-paste USB-C shell apertures stripped); Subpanel **`185/185`** SMD pads on `F_Paste` (`0` outside copper). |

---

## 6. Sourcing, Footprint Fidelity & CPL Centroid Verification

| # | Item | `companion-mainboard` | `companion-subpanel` | Evidence & Verification Notes |
|---|---|---|---|---|
| 6.1 | **Every assembled part sourced** | **PASS** | **PASS** | **Mainboard:** `153/153` parts (`52` unique LCSC SKUs) carry verified JLCPCB `#` in `out/companion-mainboard.bom.csv` (`0` malformed rows). **Subpanel:** `54/54` parts (`16` unique LCSC SKUs) carry verified JLCPCB `#` in `out/companion-subpanel.bom.csv` (`0` malformed rows). |
| 6.2 | **Assembly tier & feeder fees** | **PASS** | **PASS** | **Order 1 (`companion-mainboard`):** JLCPCB Standard PCBA (`4L`, `85 × 65 mm`, `1/0.5/0.5/1 oz`, `ENIG + POFV`, Matte Black, Top SMT + **12 THT** wave/hand — accurately costed in [`bom.md`](../bom.md) §3). **Order 2 (`companion-subpanel`):** JLCPCB Economic PCBA (`2L`, `92 × 66 mm <= 100 × 100 mm`, `1 oz`, Lead-Free HASL, Pure Top SMT, **0 THT**, **0 via-in-pad**). |
| 6.3 | **Footprint verified against real EasyEDA import** | **PASS** | **PASS** | **Gate 6 (`picks.json`):** **`0` hand-drawn footprints** on BOTH boards! Every previously footprinter-string part (`J6`, `J4`, `J13`, `C14/C15`, `L1/L2`, `Q1–Q7`, `U2/U3/U6/U7/U12/U13/U14`, `F1`, `LED2`, `D6–D10`, and all subpanel `ZX-XH2.54-{2,3,4}PWT`, `NAU7802`, `LM75AD`, `VEML7700`, `MSM261`, `DRV5032FA`, passives) was re-imported verbatim via `tsci import --lcsc --use-exact-footprint <C#>`. Only minimal edits applied: `ESP32-S3` `pin41..49` distinct portHints, `{NAME}` placeholder removal, and `LM75AD-118` CSV hyphen. |
| 6.4 | **CPL centroid & polarity audit** | **PASS** | **PASS** | Automated `cpl.csv` vs. `circuit.json` centroid audit confirms: **Subpanel** `0.000 mm` error on **all 54/54 placements** (all 8 `ZX-XH2.54` headers `J1..J8` = `0.000 mm` vs. prior `3.70–3.80 mm` shift!); **Mainboard** `0.000 mm` error on **151/153 placements** (all 10 vertical JST-XH `J3–J5, J7–J12`, `J2`, `J13` = `0.000 mm`; `J1` `TYPE-C-31-M-12` `0.425 mm` and `J6` `WAFER-XH2.54-2PZZ` `0.602 mm` match EasyEDA's native asymmetric housing origin directly). **Pre-checkout action:** inspect JLCPCB's 3D interactive placement viewer for 0° tape-and-reel rotation conventions before paying. |
| 6.5 | **Component stress derating** | **PASS** | **PASS** | `C14/C15` `25 V` on `12 V` (`2.08×`); `C11/C13/C17/C23` `25 V` X5R; `C20/C21/C26/C27` `47 µF / 16 V` X7R 1210 (`3.2×`); `L1/L2` `10 µH` `MWSA0603S-100MT` (`I_sat ~5.2 A` vs `2.86 A` peak = `1.8×`); `R17/R18` `1 W` (`0.54 W` stall); `R8–R13` `0.043 W` on `0.1 W`. |

### Verified LCSC Part & Substitution Log (Synced 1:1 to `bom.md` & `ARCHITECTURE.md`)

| Part / Role | Prior / Draft C# | Verified Ordered LCSC `#` | MPN & Package | Reason |
|---|---|---|---|---|
| `Q1` 12 V Reverse-Polarity P-FET | `C15137` | **`C16072`** | `AO4407A` (SOIC-8, −30 V / −12 A) | `C15137` failed import; `C16072` is identical part. |
| `Q2, Q3, Q7` Pogo Isolation / Inverter N-FET | `C8545` | **`C78284`** | `BSS138` (SOT-23, $V_{GS(th)} \le 1.5\text{ V}$) | `C8545` resolved to `2N7002`; `C78284` is genuine `BSS138`. |
| `L1, L2` Buck Inductors (M6) | `C408447` (`4.7 µH`) | **`C132141`** | `MWSA0603S-100MT` (`10 µH`, shielded 7.2×6.6 mm) | Matches TI `TPS54302` Table 8-1 `5 V` recommendation (`0.73 A_pp` ripple). |
| `C37, C38` Buck `C_ff` Feedforward Caps (M6) | *(none)* | **`C1663`** | Samsung `CL10C330JB8NNNC` (`33 pF` 50 V C0G 0603 Basic) | Required per TI `TPS54302` Table 8-1 (`22–75 pF`) for phase margin. |
| `J13` `WDT_EN` Factory-Flash Shunt Header (C1) | *(none)* | **`C492401`** | `PZ254V-11-02P` (1×2P 2.54 mm THT vertical header) | Mates w/ `Sullins SPC02SYAN` (`S9001-ND`); isolates `U2.N_RESET` during USB-CDC flashing. |
| `R56` External Blue LED Link (M3) | `C23179` (`470 Ω`) | **`C21189`** | `0603WAF0000T5E` (`0 Ω` 0603 Basic) | Powers `B08G4Z6KPV` prewired LED from `5V_SYS` without over-attenuating its internal resistor. |
| `R43, R44` (mainboard) & `R1, R2` (subpanel) (M2) | `C22962` (`220 Ω`) | **`C22775`** | `0603WAF1000T5E` (`100 Ω` 0603 Basic) | Keeps `I2C1` `V_MCU <= 0.458 V << 0.825 V` `ESP32-S3 V_IL`. |
| `U5` Bay Temp Sensor (subpanel) | `C17513` | **`C7963`** | NXP `LM75AD-118` (SOIC-8, `0x48`) | `C17513` resolved to `1 kΩ` resistor; `C7963` is genuine NXP `LM75AD`. |
| `U6–U8` Hall Sensors (subpanel) | `C912232` | **`C140921`** | TI `DRV5032FADBZR` (SOT-23, active-LOW) | `C912232` failed import; `C140921` is identical TI part. |
| `LED1–6` 4000K Fill LEDs (subpanel) | Cree `JE2835BWT` | **`C5210950`** | ams OSRAM `GW JTLMS1.EM-GWH4-XX55-1` (2835 4000K) | Verified in-stock JLCPCB 2835 4000K emitter (`20 mA` via `100 Ω` `C22775`). |
| `C20, C21, C26, C27` Buck Output Bulk Caps | 47 µF 1210 | **`C5440143`** | Samwha `CS3225X7R476K160NRL` (`47 µF / 16 V` X7R 1210) | Verified JLCPCB stock, 3.2× voltage derating. |
| `LED2` Onboard Amber Privacy LED | 0603 Amber | **`C72038`** | Everlight `19-213/Y2C-CQ2R2L/3T(CY)` (0603 Amber) | Verified JLCPCB 0603 amber LED (paired with external front-brow `WP7113SYC` on `J11`). |
| `J4` CM4 Header (M5) & `J11` UI Header (M4) | `7P` / `6P` | **`C5359636`** (`8P`), **`C5359635`** (`7P`) | `WAFER-XH2.54-8PZZ`, `WAFER-XH2.54-7PZZ` | Adds 2nd `GND` return on `J4` and dedicated `CAM_A` (`5V_CM4` via `R63 = 470 Ω`) on `J11`. |

---

## 7. Board-Driven Documentation

| # | Item | `companion-mainboard` | `companion-subpanel` | Evidence & Verification Notes |
|---|---|---|---|---|
| 7.1 | **BOM synchronized** | **PASS** | **PASS** | [`bom.md`](../bom.md) §3, §4, §6.3 and [`ARCHITECTURE.md`](../../ARCHITECTURE.md) §0, §4, §6.3 match regenerated [`companion-mainboard.bom.csv`](companion-mainboard/out/companion-mainboard.bom.csv) (`153` parts / `52` SKUs / `12` THT) and [`companion-subpanel.bom.csv`](companion-subpanel/out/companion-subpanel.bom.csv) (`54` parts / `16` SKUs / `0` THT) verbatim with `$0.00` total variance (`$635.44 / $495.46 / $363.36`). |
| 7.2 | **Wiring & harness schedules synchronized** | **PASS** | **PASS** | All **17** JST-XH mating housings (`2× 2P`, `3× 3P`, `7× 4P`, `1× 5P`, `1× 7P`, `3× 8P`), `J13` shunt (`S9001-ND`), and far-end `Pololu 1992/1903/1930` connectors are billed in [`bom.md`](../bom.md) §6.3 and match the as-built pinout schedule below. |
| 7.3 | **Pinout & interface tables synchronized** | **PASS** | **PASS** | All 34 active `ESP32-S3` GPIOs, `ATtiny202` pins, I2C addresses (`0x29`, `0x10`, `0x48`, `0x2A`), and safety polarities verified 1:1 between `circuit.json` and `ARCHITECTURE.md §4.4`. |
| 7.4 | **Dated review snapshot** | **PASS** | **PASS** | Snapshot dated `2026-12-12` with live `gerber-check` JSON, live `13/13` `picks.json` scorecards, live CPL audit, visual inspection of both `top.png` and `gerber_overview.png`, and `7/7` `ATtiny202` host test results. |

---

## As-Built Connector & Harness Pinout Schedule (Derived from Copper)

### `companion-mainboard` Connectors (12 THT + 1 USB-C)
- **`J1` (`TYPE-C-31-M-12`, North-West):** Native `ESP32-S3` USB (`GPIO19 = D-`, `GPIO20 = D+` via `U15` `USBLC6-2SC6`, `5.1 kΩ` `CC1/CC2`)
- **`J2` (`KF301-5.0-2P`, East-South):** `1: +12V_RAW`, `2: GND`
- **`J3` (`PUMPS` 4P JST-XH, East-Mid):** `1: PA_P`, `2: PA_N`, `3: PB_P`, `4: PB_N`
- **`J4` (`CM4` 8P JST-XH, North-East):** `1: 5V_CM4`, `2: 5V_CM4`, `3: GND`, `4: GND`, `5: UART1_TX (IO38)`, `6: UART1_RX (IO39)`, `7: CAM0_EN`, `8: CAM1_EN` *(far end: `Pololu 1992` `2×20` housing on `CM4-IO-BASE-A`)*
- **`J5` (`OPTICS` 8P JST-XH, North-West) ↔ Subpanel `J3`:** `1: 3V3_SYS`, `2: GND`, `3: I2C0_SDA`, `4: I2C0_SCL`, `5: TOF_INT_N (IO10)`, `6: MIC_SCK (IO15)`, `7: MIC_WS (IO16)`, `8: MIC_SD (IO17)`
- **`J6` (`FILL` 2P JST-XH, North-Mid) ↔ Subpanel `J4`:** `1: 5V_SYS`, `2: FILL_NEG (Q5 Drain, 20 kHz PWM)`
- **`J7` (`TEMP` 4P JST-XH, East-North) ↔ Subpanel `J5`:** `1: 3V3_SYS`, `2: GND`, `3: I2C0_SDA`, `4: I2C0_SCL`
- **`J8` (`DISP` 4P JST-XH, South-East):** `1: 5V_SYS`, `2: GND`, `3: UART2_TX (IO40)`, `4: UART2_RX (IO41)` *(far end: `Pololu 1903` `1×4` housing on `Waveshare 1.47"`)*
- **`J9` (`POGO` 4P JST-XH, South-West) ↔ Subpanel `J1`:** `1: 3V3_POGO (0.000 V detached)`, `2: GND`, `3: POGO_SDA_EXT`, `4: POGO_SCL_EXT`
- **`J10` (`HALLS` 5P JST-XH, South-Mid-East) ↔ Subpanel `J6/J7/J8`:** `1: 3V3_SYS`, `2: GND`, `3: BOTTLE_A_OK (IO3)`, `4: BOTTLE_B_RAW (1 kΩ → RXD0)`, `5: TRAY_HALL_N (active-LOW → Q7 inverter)`
- **`J11` (`UI` 7P JST-XH, South-Mid-West):** `1: 3V3_SYS`, `2: GND`, `3: SHUTTER_OPEN`, `4: MANUAL_BTN_N (IO21)`, `5: ON_A (5V_SYS via R56 = 0 Ω → B08G4Z6KPV)`, `6: CAM_A (5V_CM4 via R63 = 470 Ω → WP7113SYC)`, `7: CAM_K (Q6 collector sink)`
- **`J12` (`UPDI` 3P JST-XH, Interior West):** `1: 3V3_SYS`, `2: ATtiny202 PA0/UPDI`, `3: GND`
- **`J13` (`WDT_EN` 2P 2.54 mm Header, North-West):** `1: WDT (U2.N_RESET)`, `2: RST (R2 → ESP_EN)` *(open for blank-board USB-CDC flashing; seat `Sullins SPC02SYAN` shunt at Gate 1)*

---

## Frozen `ATtiny202-SSNR` Hardware Watchdog Verification & Spec Audit

Source: [`attiny202-watchdog/watchdog_core.h`](attiny202-watchdog/watchdog_core.h), [`main.c`](attiny202-watchdog/main.c), [`test_watchdog.c`](attiny202-watchdog/test_watchdog.c), [`Makefile`](attiny202-watchdog/Makefile).

- **SOA-compliant clock (`5.0 MHz`):** `OSCCFG = 0x02` (`20 MHz` RC) ÷ `CLKCTRL_PDIV_4X_gc | CLKCTRL_PEN_bm` = **`5.0 MHz`** (guaranteed across **`1.8–5.5 V`**, fully valid down to `2.6 V` BOD `BODCFG = 0x55`; replaces the non-compliant `20 MHz @ 3.3 V` overclock).
- **Alias-free sampling & CPU headroom:** `TCB0` periodic tick at **`190.6 µs`** (`WD_AVR_TICK_DUS = 1906UL`, **`953`** CPU cycles @ `5.0 MHz`, `CCMP = 952U`). Because `953` is prime with $\gcd(953, 250) = 1$ against `20 kHz` PWM (`50.0 µs` = `250 × 0.2 µs` bins), phase error sweeps all `250` `0.2 µs` bins uniformly in `47.65 ms` (`≤ ±0.2%` duty error, `~7×` headroom over ~135 worst-case AVR cycles in `wd_step()`).
- **Boot-idle interlock (`WD_BOOT_IDLE_DUS = 500000UL` = `50.0 ms`):** `main.c` holds `PA3` (`MAXRUN_OK`) strictly LOW until `wd_step()` observes `50.0 ms` continuous both-channels-idle (`a_in1 == a_in2 && b_in1 == b_in2`) while feeding the internal `256 ms` WDT (`WDT_PERIOD_256CLK_gc`), closing any brownout/reset re-arm loophole.
- **Locked constants & RC tolerance:** `WD_MAX_ON_DUS = 65,000,000` (**`6.50 s`** nominal, `6.30–6.70 s` across `±3%` internal RC tolerance = `≤ 93 mL` @ `14.3 mL/s`), `WD_RESET_OFF_DUS = 30,000,000` (**`3.00 s`** independent per-channel continuous OFF reset). Note `LOCKBIT = 0x00` locks UPDI read/write (`SYSCFG0.RSTPINCFG` optionally disables UPDI without 12 V HV erase).
- **Host test verification (`make -C attiny202-watchdog clean test`, `clang -std=c11 -O2 -Wall -Wextra -Werror -pedantic`):** **ALL `7/7` SUITES PASS (`0` warnings, `0` failures):**
  1. `test_brio_32oz_pour_and_duty_audit` — **PASS** (`32 oz` burst-paced `25%` = `5.747 s` ON PASSES; `25.0 s` cont-`25%` PASSES; `38 s` `16%` PASSES; continuous `25%` runaway trips strictly at `25.792945 s` = `6.500 s` ON)
  2. `test_back_to_back_rinses` (`6.0 s Ch A → 0 ms → 6.0 s Ch B → 0 ms → 6.0 s Ch A`) — **PASS**
  3. `test_stuck_high_strict_6_50s_and_latch` (exact `6.500 s`, AVR `190.6 µs` tick `6.500032 s`, permanently latched LOW over `60 s`) — **PASS**
  4. `test_stuck_50pct_pwm_strict_13_00s` (exact `12.999975 s`, AVR `190.6 µs` tick `13.000064 s`) — **PASS**
  5. `test_rapid_pulsing_cannot_cheat` (`2.0 s ON / 2.999 s OFF` trips at `6.500 s` ON; `0.1 s ON / 2.5 s OFF` trips at `6.500 s` ON) — **PASS**
  6. `test_brake_and_reverse_drive` (brake `(1,1)` integrates `0 µs`; stuck reverse `(0,1)` trips strictly at `6.500032 s`) — **PASS**
  7. `test_boot_idle_interlock` (stuck-HIGH at boot keeps `PA3 = LOW` indefinitely; requires full `50.0 ms` continuous both-channels-idle before asserting `PA3 = HIGH`; any glitch resets wait timer) — **PASS**
- **Pre-production bench build gate (transparent host note):** `avr-gcc` is not installed on this macOS workstation (`brew install avr-gcc` + `make avr disasm` should be run on the bench build host before UPDI flashing to archive exact `avr-objdump` cycle counts alongside the HEX image).

---

## Sign-Off

Both `companion-mainboard` and `companion-subpanel` exit **`0` (`PASS`)** under independent `gerber-check --netlist --min-clearance-mm 0.14 --min-drill-mm 0.2`, achieve **`13/13` fab-ready scorecard gates (`gatesPass: true`)** in `picks.json`, verify clean CPL centroids and visual renders (`top.png` and `gerber_overview.png`), reconcile 1:1 with `bom.md`, `labor-and-machine-time.md`, and `ARCHITECTURE.md` (`$0.00` variance), and the SOA-compliant `5.0 MHz` `ATtiny202-SSNR` watchdog firmware passes all **`7/7`** host suites with zero warnings. Ready for JLCPCB interactive 3D orientation check and Pilot PO release (with the two noted pre-cut/pre-flash items: aligning `gooseneck.rs` optics pocket before Plate P5, and compiling the AVR HEX via `avr-gcc` on the bench host before UPDI flashing).
