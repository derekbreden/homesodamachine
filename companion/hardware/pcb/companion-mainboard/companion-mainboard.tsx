/**
 * companion-mainboard — Home Soda Machine Companion Main Controller & Safety PCBA
 *
 * 4-Layer 85.0 × 65.0 × 1.6 mm (1 / 0.5 / 0.5 / 1 oz Cu), ENIG + Epoxy Filled &
 * Capped Vias (POFV), Matte Black soldermask, single-side top SMT + wave THT.
 *
 * Implements ARCHITECTURE.md §4.2–4.4 and DD-06 / DD-08 with all Phase 3–4 audit fixes:
 *   - C1: J13 (2P 2.54 mm shunt jumper PZ254V-11-02P C492401) gates TPS3823 /RESET -> U1.EN
 *         so blank factory ESP32-S3 boards flash cleanly via SW1+SW2 while U2.N_RESET
 *         continuously locks out pumps via U5.B.
 *   - C3: Unidirectional D11 (1N4148W) + R30 (1 kOhm) + R62 (100 kOhm PD) isolates
 *         SHUTTER_OPEN -> U1.TXD0 (GPIO43) with 0.000 V back-drive into U10.B.
 *   - C5 / N2 / N3 / N6: Exact EasyEDA footprints for RVT1E471M1010, MWSA0603S-100MT,
 *         WAFER-XH2.54-2PZZ/8PZZ, normalized WAFER_OPEN keying, 0 body/connector collisions,
 *         ANT_KEEPOUT.x1 = -34.90 mm (clears U1.GND1/2 stitch vias), full decoupling list.
 *   - M2: I2C1 Pogo bus uses 10 kOhm pull-ups (R39/R40 on mainboard; R3/R4 on tray-scale,
 *         redundant R41/R42 removed) + 100 Ohm series (R43/R44) -> V_MCU <= 0.46 V << 0.825 V.
 *   - M3: Prewired 12V blue ON LED (B08G4Z6KPV) powered from V5_SYS via R56 (0 Ohm link) on J11.
 *   - M4: J11 upgraded to 7P adding dedicated CAM_A (V5_CM4 via R63 = 470 Ohm) + CAM_K (Q6.C)
 *         for external front-brow amber LED (Kingbright WP7113SYC).
 *   - M5: J4 (CM4) upgraded to 8P (WAFER-XH2.54-8PZZ) with 2× 5V_CM4 + 2× GND return pins.
 *   - M6: TPS54302 bucks upgraded to 10 uH MWSA0603S-100MT (C132141) + 33 pF C_ff (C37/C38 C1663).
 *   - M7: Unidirectional SMAJ15A (D1) moved downstream of AO4407A (Q1) onto protected V12 rail
 *         so reversed -12 V never blows soldered SMD fuse F1.
 *
 * Layer stackup:
 *   L1 top    — Top SMD + explicit V12 power bus + signals
 *   L2 inner1 — Solid GND reference plane (clear of ESP32-S3 antenna keepout)
 *   L3 inner2 — Split V3V3_SYS / V5_SYS / V5_CM4 power planes (clear of antenna)
 *   L4 bottom — Secondary GND pour + low-speed signal routing (clear of antenna & pad shadows)
 */
import {
  Cap, Res, Esp32S3, Attiny202, Tps3823, Tps54302, Tps2553, And1, And2,
  Drv8870, Ams1117, Pfet12A, NfetFill, NfetIso, Fuse4A, Inductor10u, Bulk470u,
  Tvs15V, Zener15V, Diode, Npn, Buzzer, UsbC, Usblc6, Esd3v3, Tact, LedBlue,
  LedAmber, Term12V, Jst, Jumper2,
} from "./parts"
import {
  GridRouter, stitchPlanes, pathAnchor, boardPath,
} from "../shared/routing-kit"
import { boardVersionParts } from "../../../../hardware/pcb/pcba/board-version"
import type { AmpacityRule } from "../../../../hardware/pcb/pcba/ampacity-audit"
import type { DecouplingRule } from "../../../../hardware/pcb/pcba/cap-audit"

const ID = boardVersionParts(import.meta.dir)

// ── Board Geometry & Power Plane Polygons (85.0 × 65.0 mm: x∈[-42.5,42.5], y∈[-32.5,32.5]) ──
// ESP32-S3 antenna keepout box (U1 at x=-25.4, y=1.0, rot=90 -> antenna x∈[-41.95,-35.9], y∈[-8.0,10.0])
// East edge at -34.90 clears U1.GND1/GND2 via pads (center -34.445, r=0.25 -> left edge -34.695 mm) by +0.205 mm!
const ANT_KEEPOUT = { x0: -42.5, y0: -10.5, x1: -34.9, y1: 12.0 }

// Full-board pour polygon with rectangular notch cut cleanly around the west antenna keepout
const FULL_MINUS_ANT = [
  { x: -42.0, y: 32.0 },
  { x: 42.0, y: 32.0 },
  { x: 42.0, y: -32.0 },
  { x: -42.0, y: -32.0 },
  { x: -42.0, y: -10.5 },
  { x: -34.9, y: -10.5 },
  { x: -34.9, y: 12.0 },
  { x: -42.0, y: 12.0 },
]

// Split inner2 power planes (non-overlapping with >= 0.8 mm separation, clear of antenna):
// - V3V3_PLANE covers MCU, safety logic, U8/U9 VREF, U4 VOUT1/VOUT2, J5/J10/J11/J12
// - V5_SYS_PLANE covers BZ1._POS, D3.pin1, R56.pin1, U4.VIN, C30, Buck 1 output (L1.pin2, C20-C22, R22, C37), J8.V5S
// - V5_CM4_PLANE covers Buck 2 output (L2.pin2, C26-C28, R25, C38), R54/R63, J4.V5C1/V5C2
const V3V3_PLANE = [
  { x: -42.0, y: 32.0 },
  { x: 10.5, y: 32.0 },
  { x: 10.5, y: 12.6 },
  { x: 24.5, y: 12.6 },
  { x: 24.5, y: -7.0 },
  { x: -2.4, y: -7.0 },
  { x: -2.4, y: -11.8 },
  { x: 3.3, y: -11.8 },
  { x: 3.3, y: -23.8 },
  { x: 14.8, y: -23.8 },
  { x: 14.8, y: -32.0 },
  { x: -42.0, y: -32.0 },
  { x: -42.0, y: -10.5 },
  { x: -34.9, y: -10.5 },
  { x: -34.9, y: 12.0 },
  { x: -42.0, y: 12.0 },
]
// V5_SYS_PLANE covers BZ1._POS, D3.pin1, R56.pin1, U4.VIN, C30, Buck 1 output, J8.V5S
const V5_SYS_PLANE = [
  { x: -1.5, y: -8.0 },
  { x: 42.0, y: -8.0 },
  { x: 42.0, y: -32.0 },
  { x: 16.0, y: -32.0 },
  { x: 16.0, y: -23.0 },
  { x: 4.1, y: -23.0 },
  { x: 4.1, y: -11.0 },
  { x: -1.5, y: -11.0 },
]
// V5_CM4_PLANE covers Buck 2 output (L2.pin2, C26-C28, R25, C38), R54.pin1, R63.pin1, J4.V5C1/V5C2
const V5_CM4_PLANE = [
  { x: 11.8, y: 32.0 },
  { x: 42.0, y: 32.0 },
  { x: 42.0, y: 13.8 },
  { x: 11.8, y: 13.8 },
]

// ── Placed Components (Verified zero courtyard/housing collisions!) ────────────────────────

// 1. MCU + Boot/Reset + Native USB-C
const U1El   = <Esp32S3 name="U1" x={-25.4} y={1.0} rot={90} lx={4.5} ly={0} />
const C1El   = <Cap name="C1" capacitance="10uF" footprint="0805" jlcpcb="C15850" x={-31.6} y={-11.8} rot={0} side="S" />
const C2El   = <Cap name="C2" capacitance="0.1uF" footprint="0603" jlcpcb="C14663" x={-27.2} y={-11.8} rot={0} side="S" />
const R_EN   = <Res name="R1" resistance="10k" jlcpcb="C25804" x={-23.2} y={-11.8} rot={0} side="S" />
const C_EN   = <Cap name="C3" capacitance="1uF" footprint="0603" jlcpcb="C15849" x={-19.2} y={-11.8} rot={0} side="S" />
const R_RST  = <Res name="R2" resistance="1k" jlcpcb="C21190" x={-15.2} y={-11.8} rot={0} side="S" />
const R_BOOT = <Res name="R3" resistance="10k" jlcpcb="C25804" x={-14.0} y={13.2} rot={90} side="E" />
const SW1El  = <Tact name="SW1" x={-19.5} y={22.0} rot={0} />
const SW2El  = <Tact name="SW2" x={-19.5} y={15.6} rot={0} />

const J1El   = <UsbC name="J1" x={-29.5} y={26.5} rot={180} ly={-4.0} />
const U15El  = <Usblc6 name="U15" x={-29.5} y={19.2} rot={0} ly={2.2} />
const C_VBUS = <Cap name="C4" capacitance="0.1uF" jlcpcb="C14663" x={-34.2} y={19.2} rot={90} side="W" />
const R_CC1  = <Res name="R4" resistance="5.1k" jlcpcb="C23186" x={-25.2} y={19.2} rot={90} side="E" />
const R_CC2  = <Res name="R5" resistance="5.1k" jlcpcb="C23186" x={-29.5} y={14.6} rot={0} side="S" />

// 2. Two-Layer Hardware Safety Watchdog (TPS3823 + J13 WDT_EN + ATtiny202 + 74LVC1G08 + 2× SN74LVC2G08)
const U2El   = <Tps3823 name="U2" x={-10.5} y={15.0} rot={0} ly={2.4} />
const C_U2   = <Cap name="C5" capacitance="0.1uF" jlcpcb="C14663" x={-10.5} y={18.4} rot={0} side="N" />
const R_WDI  = <Res name="R6" resistance="10k" jlcpcb="C25804" x={-6.8} y={15.0} rot={90} side="E" />
const J13El  = <Jumper2 name="J13" x={-14.2} y={21.6} rot={90} lx={0} ly={3.6} pinLabels={{ pin1: "WDT", pin2: "RST" }} />

const U3El   = <Attiny202 name="U3" x={-3.6} y={4.5} rot={0} />
const C_U3   = <Cap name="C6" capacitance="0.1uF" jlcpcb="C14663" x={-3.6} y={9.5} rot={0} side="N" />
const J12El  = <Jst name="J12" x={-11.4} y={-4.6} count={3} labels={["V3V3", "UPDI", "GND"]} label="UPDI" rot={90} labelDx={0} labelDy={-5.8} />

const U5El   = <And1 name="U5" x={2.2} y={7.8} rot={0} ly={2.0} />
const C_U5   = <Cap name="C7" capacitance="0.1uF" jlcpcb="C14663" x={2.2} y={11.2} rot={0} side="N" />
const R_MAXOK = <Res name="R7" resistance="100k" jlcpcb="C25803" x={2.2} y={4.2} rot={0} side="S" />
const R_SAFE = <Res name="R8" resistance="100k" jlcpcb="C25803" x={6.4} y={11.2} rot={0} side="N" />

const U6El   = <And2 name="U6" x={10.0} y={6.5} rot={0} />
const C_U6   = <Cap name="C8" capacitance="0.1uF" jlcpcb="C14663" x={10.0} y={10.2} rot={0} side="N" />
const R_PA1  = <Res name="R9" resistance="100k" jlcpcb="C25803" x={5.8} y={8.0} rot={90} side="W" />
const R_PA2  = <Res name="R10" resistance="100k" jlcpcb="C25803" x={5.8} y={4.0} rot={90} side="W" />
const R_DA1  = <Res name="R11" resistance="100k" jlcpcb="C25803" x={14.0} y={8.0} rot={90} side="E" />
const R_DA2  = <Res name="R12" resistance="100k" jlcpcb="C25803" x={14.0} y={4.0} rot={90} side="E" />

const U7El   = <And2 name="U7" x={10.0} y={-3.5} rot={0} />
const C_U7   = <Cap name="C9" capacitance="0.1uF" jlcpcb="C14663" x={10.0} y={0.2} rot={0} side="N" />
const R_PB1  = <Res name="R13" resistance="100k" jlcpcb="C25803" x={5.8} y={-1.8} rot={90} side="W" />
const R_PB2  = <Res name="R14" resistance="100k" jlcpcb="C25803" x={5.8} y={-5.8} rot={90} side="W" />
const R_DB1  = <Res name="R15" resistance="100k" jlcpcb="C25803" x={14.0} y={-1.8} rot={90} side="E" />
const R_DB2  = <Res name="R16" resistance="100k" jlcpcb="C25803" x={14.0} y={-5.8} rot={90} side="E" />

// 3. Dual DRV8870 Pump H-Bridges + 0.2 Ohm 1W Sense Resistors + PUMPS Header
const U8El   = <Drv8870 name="U8" x={19.4} y={5.4} rot={270} ly={3.5} />
const C_P1   = <Cap name="C10" capacitance="0.1uF" jlcpcb="C14663" x={19.4} y={9.8} rot={0} side="N" />
const R_ISA  = <Res name="R17" resistance="0.2" footprint="1206" jlcpcb="C5127778" x={19.4} y={12.2} rot={0} side="N" />
const C_PB1  = <Cap name="C11" capacitance="10uF" footprint="0805" jlcpcb="C15850" x={14.2} y={11.6} rot={0} side="N" />

const U9El   = <Drv8870 name="U9" x={19.4} y={-3.6} rot={270} ly={-3.5} />
const C_P2   = <Cap name="C12" capacitance="0.1uF" jlcpcb="C14663" x={19.4} y={-8.4} rot={0} side="S" />
const C_PB2  = <Cap name="C13" capacitance="10uF" footprint="0805" jlcpcb="C15850" x={14.4} y={-8.8} rot={0} side="S" />
const R_ISB  = <Res name="R18" resistance="0.2" footprint="1206" jlcpcb="C5127778" x={19.9} y={-10.9} rot={0} side="S" />

const J3El   = <Jst name="J3" x={38.2} y={3.0} count={4} labels={["PA_P", "PA_N", "PB_P", "PB_N"]} label="PUMPS" rot={270} labelDx={-3.4} labelDy={0} />

// 4. 12 V Inlet Protection (J2 -> F1 -> Q1 -> D1 downstream!) + Real 10.3mm Bulk Cans + Dual 10uH TPS54302 Bucks + AMS1117
const J2El   = <Term12V name="J2" x={37.6} y={-18.5} rot={90} lx={-5.5} />
const F1El   = <Fuse4A name="F1" x={30.8} y={-15.4} rot={90} lx={-2.6} />
const Q1El   = <Pfet12A name="Q1" x={25.5} y={-16.0} rot={0} />
const D1El   = <Tvs15V name="D1" x={18.2} y={-14.8} rot={0} ly={2.0} />
const D2El   = <Zener15V name="D2" x={11.2} y={-12.6} rot={0} ly={1.7} />
const R_Q1G  = <Res name="R19" resistance="100k" jlcpcb="C25803" x={15.6} y={-11.7} rot={0} side="N" />

const C_BULK1 = <Bulk470u name="C14" x={29.8} y={10.2} rot={90} />
const C_BULK2 = <Bulk470u name="C15" x={29.8} y={-4.2} rot={90} />

const R_VD1  = <Res name="R20" resistance="100k" jlcpcb="C25803" x={20.8} y={0.9} rot={0} side="N" />
const R_VD2  = <Res name="R21" resistance="10k" jlcpcb="C25804" x={17.2} y={0.9} rot={0} side="S" />
const C_VD   = <Cap name="C16" capacitance="0.1uF" jlcpcb="C14663" x={13.6} y={0.9} rot={0} side="N" />

// Buck 1: 5V_SYS (Always-On) — South-East (10 uH L1 + 33 pF C37 C_ff!)
const U13El   = <Tps54302 name="U13" x={26.2} y={-22.6} rot={0} ly={2.2} />
const C_B1IN1 = <Cap name="C17" capacitance="10uF" footprint="0805" jlcpcb="C15850" x={31.6} y={-22.2} rot={90} side="E" />
const C_B1IN2 = <Cap name="C18" capacitance="0.1uF" jlcpcb="C14663" x={29.0} y={-22.6} rot={90} side="E" />
const C_B1BT  = <Cap name="C19" capacitance="0.1uF" jlcpcb="C14663" x={23.2} y={-22.6} rot={90} side="W" />
const L1El    = <Inductor10u name="L1" x={17.6} y={-20.6} rot={180} />
const C_B1O1  = <Cap name="C20" capacitance="47uF" footprint="1210" jlcpcb="C5440143" x={11.4} y={-21.2} rot={270} side="W" />
const C_B1O2  = <Cap name="C21" capacitance="47uF" footprint="1210" jlcpcb="C5440143" x={8.0} y={-21.2} rot={270} side="W" />
const C_B1O3  = <Cap name="C22" capacitance="22uF" footprint="0805" jlcpcb="C45783" x={11.4} y={-15.6} rot={0} side="N" />
const R_FB1T  = <Res name="R22" resistance="100k" jlcpcb="C25803" x={32.2} y={-26.2} rot={90} side="W" />
const C_FF1   = <Cap name="C37" capacitance="33pF" footprint="0603" jlcpcb="C1663" x={32.2} y={-30.0} rot={90} side="W" />
const R_FB1B1 = <Res name="R23" resistance="10k" jlcpcb="C25804" x={34.8} y={-26.2} rot={90} side="E" />
const R_FB1B2 = <Res name="R24" resistance="3.3k" jlcpcb="C22978" x={34.8} y={-30.0} rot={90} side="E" />

// Buck 2: 5V_CM4 (Shutter + ESP32 Gated) — North-East (10 uH L2 + 33 pF C38 C_ff!)
const U14El   = <Tps54302 name="U14" x={16.6} y={21.0} rot={0} ly={-2.2} />
const C_B2IN1 = <Cap name="C23" capacitance="10uF" footprint="0805" jlcpcb="C15850" x={12.6} y={18.4} rot={90} side="W" />
const C_B2IN2 = <Cap name="C24" capacitance="0.1uF" jlcpcb="C14663" x={16.6} y={17.8} rot={0} side="S" />
const C_B2BT  = <Cap name="C25" capacitance="0.1uF" jlcpcb="C14663" x={16.6} y={24.2} rot={0} side="N" />
const L2El    = <Inductor10u name="L2" x={22.6} y={21.4} rot={0} />
const C_B2O1  = <Cap name="C26" capacitance="47uF" footprint="1210" jlcpcb="C5440143" x={29.4} y={22.4} rot={90} side="E" />
const C_B2O2  = <Cap name="C27" capacitance="47uF" footprint="1210" jlcpcb="C5440143" x={33.0} y={22.4} rot={90} side="E" />
const C_B2O3  = <Cap name="C28" capacitance="22uF" footprint="0805" jlcpcb="C45783" x={35.0} y={27.8} rot={90} side="E" />
const R_FB2T  = <Res name="R25" resistance="100k" jlcpcb="C25803" x={20.6} y={15.2} rot={0} side="S" />
const C_FF2   = <Cap name="C38" capacitance="33pF" footprint="0603" jlcpcb="C1663" x={16.8} y={15.2} rot={0} side="S" />
const R_FB2B1 = <Res name="R26" resistance="10k" jlcpcb="C25804" x={12.6} y={24.2} rot={0} side="N" />
const R_FB2B2 = <Res name="R27" resistance="3.3k" jlcpcb="C22978" x={12.6} y={22.0} rot={0} side="S" />

// CM4 Shutter/Enable Gate (U10 + D11 unidirectional isolation + R62 PD)
const U10El    = <And1 name="U10" x={7.5} y={19.2} rot={180} ly={2.0} />
const C_U10    = <Cap name="C29" capacitance="0.1uF" jlcpcb="C14663" x={7.5} y={22.4} rot={0} side="N" />
const R_CM4EN  = <Res name="R28" resistance="100k" jlcpcb="C25803" x={7.5} y={15.6} rot={0} side="S" />
const R_SHPD   = <Res name="R29" resistance="10k" jlcpcb="C25804" x={3.4} y={18.2} rot={180} side="S" />
const D11El    = <Diode name="D11" x={-1.8} y={18.2} rot={0} ly={1.7} />
const R_SHSTAT = <Res name="R30" resistance="1k" jlcpcb="C21190" x={-6.4} y={18.6} rot={0} side="N" />
const R_SHGPD  = <Res name="R62" resistance="100k" jlcpcb="C25803" x={-10.5} y={11.8} rot={0} side="S" />
const R_B2EN   = <Res name="R31" resistance="100k" jlcpcb="C25803" x={9.8} y={13.4} rot={0} side="S" />

// 3.3 V LDO (AMS1117-3.3) — rot=270: VOUT1/VOUT2 inside V3V3_PLANE, VIN inside V5_SYS_PLANE
const U4El   = <Ams1117 name="U4" x={2.4} y={-16.4} rot={270} />
const C_LDO1 = <Cap name="C30" capacitance="10uF" footprint="0805" jlcpcb="C15850" x={7.8} y={-16.1} rot={90} side="E" />
const C_LDO2 = <Cap name="C31" capacitance="22uF" footprint="0805" jlcpcb="C45783" x={-3.2} y={-14.8} rot={90} side="W" />
const C_LDO3 = <Cap name="C32" capacitance="0.1uF" jlcpcb="C14663" x={-2.8} y={-20.8} rot={0} side="S" />

// 5. Dead-Rail Pogo Scale Isolation (Hall Inverter + AND Gate + TPS2553 + 2× BSS138 + 100R/10k I2C1 + ESD)
const U11El   = <And1 name="U11" x={-23.0} y={-18.0} rot={0} ly={2.0} />
const C_U11   = <Cap name="C33" capacitance="0.1uF" jlcpcb="C14663" x={-19.2} y={-18.0} rot={90} side="E" />
const R_PGEN  = <Res name="R32" resistance="100k" jlcpcb="C25803" x={-19.2} y={-22.2} rot={90} side="E" />
const Q7El    = <NfetIso name="Q7" x={-14.5} y={-18.0} rot={0} ly={2.2} />
const R_HPU1  = <Res name="R33" resistance="10k" jlcpcb="C25804" x={-14.5} y={-22.4} rot={0} side="S" />
const R_HPU2  = <Res name="R34" resistance="10k" jlcpcb="C25804" x={-10.2} y={-17.8} rot={0} side="N" />

const U12El   = <Tps2553 name="U12" x={-29.5} y={-18.0} rot={0} ly={2.4} />
const C_PG1   = <Cap name="C34" capacitance="1uF" jlcpcb="C15849" x={-34.0} y={-16.2} rot={0} side="N" />
const C_PG2   = <Cap name="C35" capacitance="0.1uF" jlcpcb="C14663" x={-34.0} y={-19.4} rot={0} side="S" />
const R_ILIM  = <Res name="R35" resistance="200k" jlcpcb="C25811" x={-29.5} y={-21.8} rot={0} side="S" />
const R_PGFLT = <Res name="R36" resistance="10k" jlcpcb="C25804" x={-25.2} y={-21.8} rot={0} side="S" />
const R_PGBLD = <Res name="R37" resistance="100k" jlcpcb="C25803" x={-34.0} y={-22.2} rot={0} side="S" />
const R_PGU12 = <Res name="R38" resistance="100k" jlcpcb="C25803" x={-26.0} y={-15.0} rot={0} side="N" />

const Q2El    = <NfetIso name="Q2" x={-38.8} y={-15.2} rot={0} ly={2.2} />
const Q3El    = <NfetIso name="Q3" x={-38.8} y={-20.2} rot={0} ly={2.2} />
const R_I2C1D = <Res name="R39" resistance="10k" jlcpcb="C25804" x={-38.5} y={-11.8} rot={0} side="N" />
const R_I2C1C = <Res name="R40" resistance="10k" jlcpcb="C25804" x={-34.5} y={-14.0} rot={0} side="N" />
// R41/R42 removed (M2: subpanel tray-scale provides 10k pull-ups on V3V3_POGO)
const R_PGS1  = <Res name="R43" resistance="100" jlcpcb="C22775" x={-34.0} y={-24.6} rot={0} side="S" />
const R_PGS2  = <Res name="R44" resistance="100" jlcpcb="C22775" x={-29.5} y={-24.6} rot={0} side="S" />
const D_ESD1  = <Esd3v3 name="D6" x={-25.5} y={-24.6} rot={0} ly={1.2} />
const D_ESD2  = <Esd3v3 name="D7" x={-22.5} y={-24.6} rot={0} ly={1.2} />

// 6. Buzzer (GPIO13) + Fill-LED PWM (GPIO14) + Privacy Indicators + I2C0 / Hall / Button Conditioning
const BZ1El  = <Buzzer name="BZ1" x={-2.4} y={-6.6} rot={90} ly={-4.0} />
const Q4El   = <Npn name="Q4" x={-7.2} y={-14.6} rot={180} ly={-2.2} />
const D3El   = <Diode name="D3" x={4.0} y={-9.6} rot={0} ly={1.7} />
const R_BZ   = <Res name="R45" resistance="1k" jlcpcb="C21190" x={-6.8} y={-11.6} rot={0} side="N" />

const Q5El   = <NfetFill name="Q5" x={3.2} y={22.6} rot={0} ly={-2.2} />
const R_FLG  = <Res name="R46" resistance="220" jlcpcb="C22962" x={-1.2} y={23.6} rot={0} side="N" />
const R_FLPD = <Res name="R47" resistance="100k" jlcpcb="C25803" x={-1.2} y={21.0} rot={0} side="S" />

// I2C0 pull-ups + series 220 + ESD near J5 OPTICS
const R_I2C0D  = <Res name="R48" resistance="2.2k" jlcpcb="C4190" x={-10.2} y={23.6} rot={0} side="S" />
const R_I2C0C  = <Res name="R49" resistance="2.2k" jlcpcb="C4190" x={-6.0} y={23.6} rot={0} side="S" />
const R_I2C0SD = <Res name="R50" resistance="220" jlcpcb="C22962" x={-10.2} y={21.0} rot={0} side="S" />
const R_I2C0SC = <Res name="R51" resistance="220" jlcpcb="C22962" x={-6.0} y={21.0} rot={0} side="S" />
const D_ESD3   = <Esd3v3 name="D8" x={-3.5} y={23.6} rot={90} lx={-1.2} />
const D_ESD4   = <Esd3v3 name="D9" x={-3.5} y={21.0} rot={90} lx={-1.2} />

// Privacy Amber LED (CAM0_EN OR CAM1_EN -> D4/D5 -> Q6 -> LED2 + J11.CAM_A/K via R63) + Blue ON LED
const D4El     = <Diode name="D4" x={-2.0} y={15.2} rot={0} ly={1.6} />
const D5El     = <Diode name="D5" x={-2.0} y={12.4} rot={0} ly={-1.6} />
const R_CAMPD  = <Res name="R52" resistance="100k" jlcpcb="C25803" x={-6.5} y={12.0} rot={0} side="S" />
const R_CAMB   = <Res name="R53" resistance="1k" jlcpcb="C21190" x={-8.4} y={8.4} rot={0} side="N" />
const Q6El     = <Npn name="Q6" x={-8.4} y={4.4} rot={0} ly={-2.2} />
const R_CAMLED = <Res name="R54" resistance="470" jlcpcb="C23179" x={13.4} y={15.2} rot={0} side="S" />
const R_CAMEXT = <Res name="R63" resistance="470" jlcpcb="C23179" x={30.8} y={18.4} rot={0} side="S" />
const LED2El   = <LedAmber name="LED2" x={3.2} y={15.2} rot={0} ly={-1.6} />
const R_ONLED  = <Res name="R55" resistance="470" jlcpcb="C23179" x={-5.6} y={-1.2} rot={0} side="N" />
const LED1El   = <LedBlue name="LED1" x={-1.4} y={-1.2} rot={0} ly={-1.6} />
const R_ONEXT  = <Res name="R56" resistance="0" jlcpcb="C21189" x={8.6} y={-10.4} rot={0} side="N" />

// Hall pull-ups & Bottle B 1k series + Manual button RC/ESD
const R_BA    = <Res name="R57" resistance="10k" jlcpcb="C25804" x={-4.0} y={-23.8} rot={0} side="N" />
const R_BB    = <Res name="R58" resistance="1k" jlcpcb="C21190" x={-0.2} y={-23.8} rot={0} side="N" />
const R_BBPU  = <Res name="R59" resistance="10k" jlcpcb="C25804" x={3.6} y={-23.8} rot={0} side="N" />
const R_BTNS  = <Res name="R60" resistance="220" jlcpcb="C22962" x={-10.8} y={-21.2} rot={0} side="S" />
const R_BTNPU = <Res name="R61" resistance="10k" jlcpcb="C25804" x={-6.6} y={-21.2} rot={0} side="S" />
const C_BTN   = <Cap name="C36" capacitance="0.1uF" jlcpcb="C14663" x={-6.6} y={-18.4} rot={0} side="N" />
const D_ESD5  = <Esd3v3 name="D10" x={-16.5} y={-24.4} rot={0} ly={1.2} />

// 7. Edge JST-XH Connectors (Normalized opening toward edge, >= 1.2 mm gap, ZERO overhang!)
const J5El  = <Jst name="J5" x={-12.0} y={28.4} count={8} labels={["V3V3", "GND", "SDA", "SCL", "TINT", "SCK", "WS", "SD"]} label="OPTICS" rot={0} labelDy={-2.8} />
const J6El  = <Jst name="J6" x={4.8} y={28.9} count={2} labels={["V5S", "FNEG"]} label="FILL" rot={0} labelDy={-3.2} />
const J4El  = <Jst name="J4" x={21.8} y={28.4} count={8} labels={["V5C1", "V5C2", "GND1", "GND2", "TX", "RX", "CAM0", "CAM1"]} label="CM4" rot={0} labelDy={-2.8} />
const J7El  = <Jst name="J7" x={38.2} y={17.5} count={4} labels={["V3V3", "GND", "SDA", "SCL"]} label="TEMP" rot={270} labelDx={-3.4} labelDy={0} />
const J9El  = <Jst name="J9" x={-29.0} y={-28.4} count={4} labels={["V3PG", "GND", "SDA", "SCL"]} label="POGO" rot={180} labelDy={2.8} />
const J11El = <Jst name="J11" x={-11.0} y={-28.4} count={7} labels={["V3V3", "GND", "SHUT", "BTN", "ON_A", "CAM_A", "CAM_K"]} label="UI" rot={180} labelDy={2.8} />
const J10El = <Jst name="J10" x={8.5} y={-28.4} count={5} labels={["V3V3", "GND", "BA", "BB", "TRAY"]} label="HALLS" rot={180} labelDy={2.8} />
const J8El  = <Jst name="J8" x={24.2} y={-28.4} count={4} labels={["V5S", "GND", "TX", "RX"]} label="DISP" rot={180} labelDy={2.8} />

pathAnchor(U1El)

// All components collected in one array for both rendering and GridRouter registration
const ALL_PARTS = [
  U1El, C1El, C2El, R_EN, C_EN, R_RST, R_BOOT, SW1El, SW2El,
  J1El, U15El, C_VBUS, R_CC1, R_CC2,
  U2El, C_U2, R_WDI, J13El, U3El, C_U3, J12El,
  U5El, C_U5, R_MAXOK, R_SAFE,
  U6El, C_U6, R_PA1, R_PA2, R_DA1, R_DA2,
  U7El, C_U7, R_PB1, R_PB2, R_DB1, R_DB2,
  U8El, R_ISA, C_P1, C_PB1, U9El, R_ISB, C_P2, C_PB2, J3El,
  J2El, F1El, D1El, Q1El, D2El, R_Q1G, C_BULK1, C_BULK2, R_VD1, R_VD2, C_VD,
  U13El, C_B1IN1, C_B1IN2, C_B1BT, L1El, C_B1O1, C_B1O2, C_B1O3, R_FB1T, C_FF1, R_FB1B1, R_FB1B2,
  U14El, C_B2IN1, C_B2IN2, C_B2BT, L2El, C_B2O1, C_B2O2, C_B2O3, R_FB2T, C_FF2, R_FB2B1, R_FB2B2,
  U10El, C_U10, R_CM4EN, R_SHPD, D11El, R_SHSTAT, R_SHGPD, R_B2EN,
  U4El, C_LDO1, C_LDO2, C_LDO3,
  U11El, C_U11, R_PGEN, Q7El, R_HPU1, R_HPU2,
  U12El, C_PG1, C_PG2, R_ILIM, R_PGFLT, R_PGBLD, R_PGU12,
  Q2El, Q3El, R_I2C1D, R_I2C1C, R_PGS1, R_PGS2, D_ESD1, D_ESD2,
  BZ1El, Q4El, D3El, R_BZ, Q5El, R_FLG, R_FLPD,
  R_I2C0D, R_I2C0C, R_I2C0SD, R_I2C0SC, D_ESD3, D_ESD4,
  D4El, D5El, R_CAMPD, R_CAMB, Q6El, R_CAMLED, R_CAMEXT, LED2El, R_ONLED, LED1El, R_ONEXT,
  R_BA, R_BB, R_BBPU, R_BTNS, R_BTNPU, C_BTN, D_ESD5,
  J4El, J5El, J6El, J7El, J8El, J9El, J10El, J11El,
]

// ── Plane-Tied Net Lists (Auto-Stitched via POFV by stitchPlanes) ──────────────────────────
const GND_PINS: string[] = [
  // ESP32-S3: ALL 11 GND pads tied individually by pin number (2 castellated + 9 thermal)
  "U1.pin1", "U1.pin40",
  "U1.pin41", "U1.pin42", "U1.pin43", "U1.pin44", "U1.pin45", "U1.pin46", "U1.pin47", "U1.pin48", "U1.pin49",
  // MCU bypass/buttons/USB
  "C1.pin2", "C2.pin2", "C3.pin2", "SW1.pin1", "SW2.pin2",
  "J1.pin1", "J1.pin2", "J1.pin3", "J1.pin4", "J1.pin13", "J1.pin14",
  "U15.GND", "C4.pin2", "R4.pin2", "R5.pin2",
  // Watchdog & Safety Gates
  "U2.GND", "C5.pin2", "R6.pin2",
  "U3.GND", "C6.pin2", "J12.GND",
  "U5.GND", "C7.pin2", "R7.pin2", "R8.pin2",
  "U6.GND", "C8.pin2", "R9.pin2", "R10.pin2", "R11.pin2", "R12.pin2",
  "U7.GND", "C9.pin2", "R13.pin2", "R14.pin2", "R15.pin2", "R16.pin2",
  // Pump drivers & sense
  "U8.GND", "U8.PAD", "R17.pin2", "C10.pin2", "C11.pin2",
  "U9.GND", "U9.PAD", "R18.pin2", "C12.pin2", "C13.pin2",
  // 12V inlet & bucks & LDO
  "J2.pin2", "D1.pin2", "R19.pin2", "C14.pin2", "C15.pin2", "R21.pin2", "C16.pin2",
  "U13.GND", "C17.pin2", "C18.pin2", "C20.pin2", "C21.pin2", "C22.pin2", "R24.pin2",
  "U14.GND", "C23.pin2", "C24.pin2", "C26.pin2", "C27.pin2", "C28.pin2", "R27.pin2",
  "U10.GND", "C29.pin2", "R28.pin2", "R29.pin2", "R62.pin2", "R31.pin2",
  "U4.GND", "C30.pin2", "C31.pin2", "C32.pin2",
  // Dead-rail Pogo isolation
  "U11.GND", "C33.pin2", "R32.pin2", "Q7.S",
  "U12.GND", "C34.pin2", "C35.pin2", "R35.pin2", "R37.pin2", "R38.pin2",
  "D6.pin2", "D7.pin2",
  // Buzzer, Fill LED, I2C0 ESD, Privacy LEDs, Button
  "Q4.E", "Q5.S", "R47.pin2",
  "D8.pin2", "D9.pin2",
  "R52.pin2", "Q6.E", "LED1.pin2",
  "C36.pin2", "D10.pin2",
  // Connectors (M5: J4 carries dual GND1 + GND2 return pins!)
  "J4.GND1", "J4.GND2", "J5.GND", "J7.GND", "J8.GND", "J9.GND", "J10.GND", "J11.GND",
]

// V3V3_SYS pins INSIDE V3V3_PLANE — auto-stitched to inner2 V3V3_SYS via POFV
const V3V3_PINS: string[] = [
  "U1.pin2", "C1.pin1", "C2.pin1", "R1.pin1", "R3.pin1",
  "U2.VDD", "U2.N_MR", "C5.pin1",
  "U3.VDD", "C6.pin1", "J12.V3V3",
  "U5.VCC", "C7.pin1",
  "U6.VCC", "C8.pin1",
  "U7.VCC", "C9.pin1",
  "U8.VREF", "U9.VREF",
  "U10.VCC", "C29.pin1",
  "U4.VOUT1", "U4.VOUT2", "C31.pin1", "C32.pin1",
  "U11.VCC", "C33.pin1", "R33.pin1", "R34.pin1",
  "U12.IN", "C34.pin1", "R36.pin1",
  "R39.pin1", "R40.pin1",
  "R48.pin1", "R49.pin1",
  "R55.pin1",
  "R57.pin1", "R59.pin1", "R61.pin1",
  "J5.V3V3", "J10.V3V3", "J11.V3V3",
]

// V12 pins are routed via explicit 0.8-1.0 mm traces (no fragmented top pour)
const V12_PINS: string[] = []

// V5_SYS pins INSIDE V5_SYS_PLANE — auto-stitched to inner2 V5_SYS via POFV
const V5_SYS_PINS: string[] = [
  "L1.pin2", "C20.pin1", "C21.pin1", "C22.pin1", "R22.pin1", "C37.pin1",
  "U4.VIN", "C30.pin1", "D3.pin1", "BZ1._POS", "R56.pin1", "J8.V5S",
]

// V5_CM4 pins INSIDE V5_CM4_PLANE — auto-stitched to inner2 V5_CM4 via POFV
const V5_CM4_PINS: string[] = [
  "L2.pin2", "C26.pin1", "C27.pin1", "C28.pin1", "R25.pin1", "C38.pin1",
  "R54.pin1", "R63.pin1", "J4.V5C1", "J4.V5C2",
]

// ── Signal & Power Point-to-Point Route Table ──────────────────────────────────────────────
type NetEdge = { from: string; to: string; net: string; width?: number; preferBottom?: boolean }

const ROUTES: NetEdge[] = [
  // --- M7: High-current 12 V inlet: J2 -> F1 -> Q1 (reverse polarity) -> D1 (SMAJ15A downstream!) ---
  { from: "J2.pin1", to: "F1.pin2", net: "V12_RAW", width: 1.0 },
  { from: "F1.pin1", to: "Q1.D4", net: "V12_FUSED", width: 1.0 },
  { from: "Q1.D4", to: "Q1.D3", net: "V12_FUSED", width: 0.6 },
  { from: "Q1.D3", to: "Q1.D2", net: "V12_FUSED", width: 0.6 },
  { from: "Q1.D2", to: "Q1.D1", net: "V12_FUSED", width: 0.6 },
  { from: "Q1.S1", to: "Q1.S2", net: "V12", width: 0.6 },
  { from: "Q1.S2", to: "Q1.S3", net: "V12", width: 0.6 },
  { from: "Q1.S1", to: "D1.pin1", net: "V12", width: 1.0 },
  { from: "D1.pin1", to: "D2.pin1", net: "V12", width: 0.4 },
  { from: "Q1.G", to: "D2.pin2", net: "VGATE", width: 0.3 },
  { from: "D2.pin2", to: "R19.pin1", net: "VGATE", width: 0.3 },

  // V12 main power spine: Q1/D1 -> Buck 1 (U13), Pump B (U9/C12/C13/C15), Pump A (U8/C10/C11/C14), V12 div (R20), Buck 2 (U14)
  { from: "Q1.S3", to: "C18.pin1", net: "V12", width: 0.8 },
  { from: "C18.pin1", to: "C17.pin1", net: "V12", width: 0.6 },
  { from: "C18.pin1", to: "U13.VIN", net: "V12", width: 0.5 },

  { from: "D1.pin1", to: "C13.pin1", net: "V12", width: 0.8 },
  { from: "C13.pin1", to: "C12.pin1", net: "V12", width: 0.6 },
  { from: "C12.pin1", to: "U9.VM", net: "V12", width: 0.8 },
  { from: "U9.VM", to: "C15.pin1", net: "V12", width: 0.8 },
  { from: "C15.pin1", to: "U8.VM", net: "V12", width: 0.8 },
  { from: "U8.VM", to: "C14.pin1", net: "V12", width: 0.8 },
  { from: "U8.VM", to: "C10.pin1", net: "V12", width: 0.6 },
  { from: "C10.pin1", to: "C11.pin1", net: "V12", width: 0.8 },
  { from: "C11.pin1", to: "R20.pin1", net: "V12", width: 0.3 },

  { from: "C10.pin1", to: "C24.pin1", net: "V12", width: 0.6 },
  { from: "C24.pin1", to: "C23.pin1", net: "V12", width: 0.6 },
  { from: "C24.pin1", to: "U14.VIN", net: "V12", width: 0.5 },

  // Buck 1 (U13 -> 10 uH L1) SW, BOOT, FB + C37 (33 pF C_ff)
  { from: "U13.SW", to: "L1.pin1", net: "B1_SW", width: 0.45 },
  { from: "U13.SW", to: "C19.pin2", net: "B1_SW", width: 0.25 },
  { from: "U13.BOOT", to: "C19.pin1", net: "B1_BOOT", width: 0.25 },
  { from: "U13.FB", to: "R22.pin2", net: "B1_FB", width: 0.2 },
  { from: "R22.pin2", to: "C37.pin2", net: "B1_FB", width: 0.2 },
  { from: "C37.pin2", to: "R23.pin1", net: "B1_FB", width: 0.2 },
  { from: "R23.pin2", to: "R24.pin1", net: "B1_FBMID", width: 0.2 },

  // Buck 2 (U14 -> 10 uH L2) SW, BOOT, FB + C38 (33 pF C_ff)
  { from: "U14.SW", to: "L2.pin1", net: "B2_SW", width: 0.45 },
  { from: "U14.SW", to: "C25.pin2", net: "B2_SW", width: 0.25 },
  { from: "U14.BOOT", to: "C25.pin1", net: "B2_BOOT", width: 0.25 },
  { from: "U14.FB", to: "R25.pin2", net: "B2_FB", width: 0.2 },
  { from: "R25.pin2", to: "C38.pin2", net: "B2_FB", width: 0.2 },
  { from: "R25.pin2", to: "R26.pin1", net: "B2_FB", width: 0.2 },
  { from: "R26.pin2", to: "R27.pin1", net: "B2_FBMID", width: 0.2 },

  // V5_SYS feed to off-plane plated-hole J6.V5S (all SMD V5_SYS pads stitch directly to inner2 V5_SYS plane)
  { from: "D3.pin1", to: "J6.V5S", net: "V5_SYS", width: 0.5, preferBottom: true },

  // J7 TEMP 3V3 (outside x=24.5 V3V3_PLANE) + ISEN + High-current Motor Outputs
  { from: "U8.VREF", to: "J7.V3V3", net: "V3V3_SYS", width: 0.25, preferBottom: true },
  { from: "U8.ISEN", to: "R17.pin1", net: "ISEN_A", width: 0.6 },
  { from: "U9.ISEN", to: "R18.pin1", net: "ISEN_B", width: 0.6 },
  { from: "U8.OUT1", to: "J3.PA_P", net: "PA_P", width: 0.8 },
  { from: "U8.OUT2", to: "J3.PA_N", net: "PA_N", width: 0.8 },
  { from: "U9.OUT1", to: "J3.PB_P", net: "PB_P", width: 0.8 },
  { from: "U9.OUT2", to: "J3.PB_N", net: "PB_N", width: 0.8 },

  // --- USB-C + USBLC6 -> ESP32-S3 GPIO19/20 ---
  { from: "J1.pin15", to: "J1.pin16", net: "VBUS", width: 0.3 },
  { from: "J1.pin16", to: "C4.pin1", net: "VBUS", width: 0.3 },
  { from: "C4.pin1", to: "U15.VBUS", net: "VBUS", width: 0.3 },
  { from: "J1.pin6", to: "R4.pin1", net: "USB_CC1", width: 0.2 },
  { from: "J1.pin12", to: "R5.pin1", net: "USB_CC2", width: 0.2 },
  { from: "J1.pin8", to: "J1.pin10", net: "USB_DP", width: 0.2 },
  { from: "J1.pin8", to: "U15.pin1", net: "USB_DP", width: 0.2 },
  { from: "U15.pin1", to: "U15.pin6", net: "USB_DP", width: 0.2 },
  { from: "U15.pin6", to: "U1.IO20", net: "USB_DP", width: 0.2, preferBottom: true },
  { from: "J1.pin7", to: "J1.pin9", net: "USB_DN", width: 0.2 },
  { from: "J1.pin7", to: "U15.pin3", net: "USB_DN", width: 0.2 },
  { from: "U15.pin3", to: "U15.pin4", net: "USB_DN", width: 0.2 },
  { from: "U15.pin4", to: "U1.IO19", net: "USB_DN", width: 0.2, preferBottom: true },

  // --- C1: MCU Reset (SW2 -> ESP_EN directly; U2.N_RESET -> J13 WDT_EN jumper -> R2 -> ESP_EN) ---
  { from: "U1.EN", to: "R1.pin2", net: "ESP_EN", width: 0.25 },
  { from: "R1.pin2", to: "C3.pin1", net: "ESP_EN", width: 0.25 },
  { from: "C3.pin1", to: "R2.pin1", net: "ESP_EN", width: 0.25 },
  { from: "SW2.pin3", to: "R2.pin1", net: "ESP_EN", width: 0.25, preferBottom: true },
  { from: "U1.IO0", to: "R3.pin2", net: "BOOT_BTN", width: 0.25 },
  { from: "R3.pin2", to: "SW1.pin4", net: "BOOT_BTN", width: 0.25 },
  { from: "R20.pin2", to: "R21.pin1", net: "V12_DIV", width: 0.25 },
  { from: "R21.pin1", to: "C16.pin1", net: "V12_DIV", width: 0.25 },
  { from: "C16.pin1", to: "U1.IO1", net: "V12_DIV", width: 0.25, preferBottom: true },

  // --- Two-Layer Pump Watchdog + Safety Gating ---
  { from: "U1.IO11", to: "R6.pin1", net: "WDT_HB", width: 0.25 },
  { from: "R6.pin1", to: "U2.WDI", net: "WDT_HB", width: 0.25 },
  { from: "U2.N_RESET", to: "U5.B", net: "WDT_OK", width: 0.25 },
  { from: "U2.N_RESET", to: "J13.WDT", net: "WDT_OK", width: 0.25 },
  { from: "J13.RST", to: "R2.pin2", net: "WDT_RST_SW", width: 0.25, preferBottom: true },
  { from: "U3.PA0", to: "J12.UPDI", net: "UPDI", width: 0.25 },
  { from: "U3.PA3", to: "R7.pin1", net: "MAXRUN_OK", width: 0.25 },
  { from: "R7.pin1", to: "U5.A", net: "MAXRUN_OK", width: 0.25 },
  { from: "U5.Y", to: "R8.pin1", net: "HW_SAFETY_OK", width: 0.25 },
  { from: "R8.pin1", to: "U6.2B", net: "HW_SAFETY_OK", width: 0.25 },
  { from: "U6.2B", to: "U6.1B", net: "HW_SAFETY_OK", width: 0.25 },
  { from: "U6.1B", to: "U7.2B", net: "HW_SAFETY_OK", width: 0.25 },
  { from: "U7.2B", to: "U7.1B", net: "HW_SAFETY_OK", width: 0.25 },
  { from: "U5.Y", to: "U1.IO12", net: "HW_SAFETY_OK", width: 0.25, preferBottom: true },

  // Pump A/B inputs from ESP32 -> ATtiny202 -> SN74LVC2G08 -> DRV8870
  { from: "U1.IO4", to: "U3.PA6", net: "PUMP_A_IN1", width: 0.25, preferBottom: true },
  { from: "U3.PA6", to: "R9.pin1", net: "PUMP_A_IN1", width: 0.25 },
  { from: "R9.pin1", to: "U6.1A", net: "PUMP_A_IN1", width: 0.25 },
  { from: "U6.1Y", to: "R11.pin1", net: "DRV_A_IN1", width: 0.25 },
  { from: "R11.pin1", to: "U8.IN1", net: "DRV_A_IN1", width: 0.25 },

  { from: "U1.IO5", to: "U3.PA7", net: "PUMP_A_IN2", width: 0.25, preferBottom: true },
  { from: "U3.PA7", to: "R10.pin1", net: "PUMP_A_IN2", width: 0.25 },
  { from: "R10.pin1", to: "U6.2A", net: "PUMP_A_IN2", width: 0.25 },
  { from: "U6.2Y", to: "R12.pin1", net: "DRV_A_IN2", width: 0.25 },
  { from: "R12.pin1", to: "U8.IN2", net: "DRV_A_IN2", width: 0.25 },

  { from: "U1.IO6", to: "U3.PA1", net: "PUMP_B_IN1", width: 0.25, preferBottom: true },
  { from: "U3.PA1", to: "R13.pin1", net: "PUMP_B_IN1", width: 0.25 },
  { from: "R13.pin1", to: "U7.1A", net: "PUMP_B_IN1", width: 0.25 },
  { from: "U7.1Y", to: "R15.pin1", net: "DRV_B_IN1", width: 0.25 },
  { from: "R15.pin1", to: "U9.IN1", net: "DRV_B_IN1", width: 0.25 },

  { from: "U1.IO7", to: "U3.PA2", net: "PUMP_B_IN2", width: 0.25, preferBottom: true },
  { from: "U3.PA2", to: "R14.pin1", net: "PUMP_B_IN2", width: 0.25 },
  { from: "R14.pin1", to: "U7.2A", net: "PUMP_B_IN2", width: 0.25 },
  { from: "U7.2Y", to: "R16.pin1", net: "DRV_B_IN2", width: 0.25 },
  { from: "R16.pin1", to: "U9.IN2", net: "DRV_B_IN2", width: 0.25 },

  // --- C3: CM4 Enable + Unidirectional Diode-Isolated SHUTTER_OPEN + UART1 + M4 External Amber LED ---
  { from: "U1.IO18", to: "R28.pin1", net: "CM4_PWR_EN", width: 0.25, preferBottom: true },
  { from: "R28.pin1", to: "U10.A", net: "CM4_PWR_EN", width: 0.25 },
  { from: "J11.SHUT", to: "R29.pin1", net: "SHUTTER_OPEN", width: 0.25, preferBottom: true },
  { from: "R29.pin1", to: "U10.B", net: "SHUTTER_OPEN", width: 0.25 },
  { from: "R29.pin1", to: "D11.pin2", net: "SHUTTER_OPEN", width: 0.25 },      // D11 anode (pin2)
  { from: "D11.pin1", to: "R30.pin1", net: "SHUTTER_ISO", width: 0.25 },       // D11 cathode (pin1) -> 1k
  { from: "R30.pin2", to: "R62.pin1", net: "SHUTTER_STAT", width: 0.25 },      // 100k PD -> 0.000V closed / 2.75V open
  { from: "R62.pin1", to: "U1.TXD0", net: "SHUTTER_STAT", width: 0.25, preferBottom: true },
  { from: "U10.Y", to: "R31.pin1", net: "B2_EN", width: 0.25 },
  { from: "R31.pin1", to: "U14.EN", net: "B2_EN", width: 0.25 },

  { from: "U1.IO38", to: "J4.TX", net: "CM4_TX", width: 0.25, preferBottom: true },
  { from: "U1.IO39", to: "J4.RX", net: "CM4_RX", width: 0.25, preferBottom: true },
  { from: "J4.CAM0", to: "D4.pin2", net: "CAM0_EN", width: 0.25, preferBottom: true },
  { from: "J4.CAM1", to: "D5.pin2", net: "CAM1_EN", width: 0.25, preferBottom: true },
  { from: "D4.pin1", to: "D5.pin1", net: "CAM_OR", width: 0.25 },
  { from: "D4.pin1", to: "R52.pin1", net: "CAM_OR", width: 0.25 },
  { from: "R52.pin1", to: "R53.pin1", net: "CAM_OR", width: 0.25 },
  { from: "R53.pin2", to: "Q6.B", net: "CAM_BASE", width: 0.25 },
  { from: "R54.pin2", to: "LED2.pin2", net: "CAM_LED_A", width: 0.25 },
  { from: "R63.pin2", to: "J11.CAM_A", net: "CAM_EXT_A", width: 0.25, preferBottom: true },
  { from: "LED2.pin1", to: "Q6.C", net: "CAM_LED_K", width: 0.25, preferBottom: true },
  { from: "Q6.C", to: "J11.CAM_K", net: "CAM_LED_K", width: 0.25, preferBottom: true },

  // --- M3: Hardwired Blue ON LED (onboard 3V3 + external B08G4Z6KPV driven from V5_SYS via 0R R56) ---
  { from: "R55.pin2", to: "LED1.pin1", net: "ON_LED_INT", width: 0.25 },
  { from: "R56.pin2", to: "J11.ON_A", net: "ON_LED_EXT", width: 0.25, preferBottom: true },

  // --- Display UART2 (J8) ---
  { from: "U1.IO40", to: "J8.TX", net: "DISP_TX", width: 0.25, preferBottom: true },
  { from: "U1.IO41", to: "J8.RX", net: "DISP_RX", width: 0.25, preferBottom: true },

  // --- Optics Harness (J5: I2C0 + ToF INT + I2S0 Mic) + Bay Temp (J7) + Fill LED PWM (J6) ---
  { from: "U1.IO8", to: "R48.pin2", net: "I2C0_SDA_MCU", width: 0.25, preferBottom: true },
  { from: "R48.pin2", to: "R50.pin1", net: "I2C0_SDA_MCU", width: 0.25 },
  { from: "R50.pin2", to: "D8.pin1", net: "I2C0_SDA_EXT", width: 0.25 },
  { from: "D8.pin1", to: "J5.SDA", net: "I2C0_SDA_EXT", width: 0.25 },
  { from: "D8.pin1", to: "J7.SDA", net: "I2C0_SDA_EXT", width: 0.25, preferBottom: true },

  { from: "U1.IO9", to: "R49.pin2", net: "I2C0_SCL_MCU", width: 0.25, preferBottom: true },
  { from: "R49.pin2", to: "R51.pin1", net: "I2C0_SCL_MCU", width: 0.25 },
  { from: "R51.pin2", to: "D9.pin1", net: "I2C0_SCL_EXT", width: 0.25 },
  { from: "D9.pin1", to: "J5.SCL", net: "I2C0_SCL_EXT", width: 0.25 },
  { from: "D9.pin1", to: "J7.SCL", net: "I2C0_SCL_EXT", width: 0.25, preferBottom: true },

  { from: "U1.IO10", to: "J5.TINT", net: "TOF_INT_N", width: 0.25, preferBottom: true },
  { from: "U1.IO15", to: "J5.SCK", net: "MIC_SCK", width: 0.25, preferBottom: true },
  { from: "U1.IO16", to: "J5.WS", net: "MIC_WS", width: 0.25, preferBottom: true },
  { from: "U1.IO17", to: "J5.SD", net: "MIC_SD", width: 0.25, preferBottom: true },

  { from: "U1.IO14", to: "R46.pin1", net: "FILL_PWM", width: 0.25, preferBottom: true },
  { from: "R46.pin2", to: "R47.pin1", net: "FILL_GATE", width: 0.25 },
  { from: "R47.pin1", to: "Q5.G", net: "FILL_GATE", width: 0.25 },
  { from: "Q5.D", to: "J6.FNEG", net: "FILL_NEG", width: 0.5 },

  // --- Buzzer (GPIO13 -> R45 -> Q4 -> BZ1 + D3 flyback) ---
  { from: "U1.IO13", to: "R45.pin1", net: "BUZZER_PWM", width: 0.25 },
  { from: "R45.pin2", to: "Q4.B", net: "BZ_BASE", width: 0.25 },
  { from: "Q4.C", to: "BZ1._NEG", net: "BZ_NEG", width: 0.25 },
  { from: "BZ1._NEG", to: "D3.pin2", net: "BZ_NEG", width: 0.25 },

  // --- Halls (J10) & Front Pushbutton (J11) ---
  { from: "J10.BA", to: "R57.pin2", net: "BOTTLE_A_OK", width: 0.25 },
  { from: "R57.pin2", to: "U1.IO3", net: "BOTTLE_A_OK", width: 0.25, preferBottom: true },
  { from: "J10.BB", to: "R59.pin2", net: "BOTTLE_B_RAW", width: 0.25 },
  { from: "R59.pin2", to: "R58.pin2", net: "BOTTLE_B_RAW", width: 0.25 },
  { from: "R58.pin1", to: "U1.RXD0", net: "BOTTLE_B_OK", width: 0.25, preferBottom: true },

  { from: "J11.BTN", to: "D10.pin1", net: "BTN_RAW", width: 0.25 },
  { from: "D10.pin1", to: "R60.pin2", net: "BTN_RAW", width: 0.25 },
  { from: "R60.pin1", to: "R61.pin2", net: "MANUAL_BTN_N", width: 0.25 },
  { from: "R61.pin2", to: "C36.pin1", net: "MANUAL_BTN_N", width: 0.25 },
  { from: "C36.pin1", to: "U1.IO21", net: "MANUAL_BTN_N", width: 0.25, preferBottom: true },

  // --- Hall-Gated 0.000 V Dead-Rail Pogo Scale Interface (U11 + Q7 + U12 + Q2/Q3 + J9) ---
  { from: "J10.TRAY", to: "R33.pin2", net: "TRAY_HALL_N", width: 0.25, preferBottom: true },
  { from: "R33.pin2", to: "Q7.G", net: "TRAY_HALL_N", width: 0.25 },
  { from: "Q7.D", to: "R34.pin2", net: "TRAY_PRESENT", width: 0.25 },
  { from: "Q7.D", to: "U11.B", net: "TRAY_PRESENT", width: 0.25 },
  { from: "U1.IO42", to: "R32.pin1", net: "POGO_PWR_EN", width: 0.25, preferBottom: true },
  { from: "R32.pin1", to: "U11.A", net: "POGO_PWR_EN", width: 0.25 },
  { from: "U11.Y", to: "R38.pin1", net: "POGO_EN_GATED", width: 0.25 },
  { from: "R38.pin1", to: "U12.EN", net: "POGO_EN_GATED", width: 0.25 },
  { from: "U12.ILIM", to: "R35.pin1", net: "POGO_ILIM", width: 0.25 },
  { from: "U12.N_FAULT", to: "R36.pin2", net: "POGO_FAULT_N", width: 0.25 },
  { from: "R36.pin2", to: "U1.IO2", net: "POGO_FAULT_N", width: 0.25, preferBottom: true },

  // 3V3_POGO rail (TPS2553 OUT -> C35, R37 bleeder, Q2/Q3 gates, J9.V3PG)
  { from: "U12.OUT", to: "C35.pin1", net: "V3V3_POGO", width: 0.4 },
  { from: "C35.pin1", to: "R37.pin1", net: "V3V3_POGO", width: 0.35 },
  { from: "R37.pin1", to: "J9.V3PG", net: "V3V3_POGO", width: 0.4 },
  { from: "C35.pin1", to: "Q3.G", net: "V3V3_POGO", width: 0.3 },
  { from: "Q3.G", to: "Q2.G", net: "V3V3_POGO", width: 0.3 },

  // M2: Dead-rail I2C1 (GPIO47/48 + 10k PU -> Q2/Q3 D->S -> 100 Ohm -> ESD9B3.3ST5G -> J9 POGO)
  { from: "U1.IO47", to: "R39.pin2", net: "POGO_SDA_MCU", width: 0.25, preferBottom: true },
  { from: "R39.pin2", to: "Q2.D", net: "POGO_SDA_MCU", width: 0.25 },
  { from: "Q2.S", to: "R43.pin1", net: "POGO_SDA_ISO", width: 0.25 },
  { from: "R43.pin2", to: "D6.pin1", net: "POGO_SDA_EXT", width: 0.25 },
  { from: "D6.pin1", to: "J9.SDA", net: "POGO_SDA_EXT", width: 0.25 },

  { from: "U1.IO48", to: "R40.pin2", net: "POGO_SCL_MCU", width: 0.25, preferBottom: true },
  { from: "R40.pin2", to: "Q3.D", net: "POGO_SCL_MCU", width: 0.25 },
  { from: "Q3.S", to: "R44.pin1", net: "POGO_SCL_ISO", width: 0.25 },
  { from: "R44.pin2", to: "D7.pin1", net: "POGO_SCL_EXT", width: 0.25 },
  { from: "D7.pin1", to: "J9.SCL", net: "POGO_SCL_EXT", width: 0.25 },
]

// ── Build Pin-Net Map & Run Deterministic Obstacle-Aware GridRouter ────────────────────────
const pinNetByComp: Record<string, Record<string, string>> = {}
const tagPin = (refPin: string, net: string) => {
  const dot = refPin.indexOf(".")
  const ref = refPin.slice(0, dot), pin = refPin.slice(dot + 1)
  ;(pinNetByComp[ref] ||= {})[pin] = net
}
for (const p of GND_PINS) tagPin(p, "GND")
for (const p of V3V3_PINS) tagPin(p, "V3V3_SYS")
for (const p of V12_PINS) tagPin(p, "V12")
for (const p of V5_SYS_PINS) tagPin(p, "V5_SYS")
for (const p of V5_CM4_PINS) tagPin(p, "V5_CM4")
for (const e of ROUTES) {
  tagPin(e.from, e.net)
  tagPin(e.to, e.net)
}

const router = new GridRouter({
  x0: -42.5,
  x1: 42.5,
  y0: -32.5,
  y1: 32.5,
  step: 0.18,
  edgeMargin: 0.50,
  viaPadR: 0.25,
  clearance: 0.15,
  allowViaInPad: true,
  avoidPadShadow: true,
  shadowClearance: 0.11,
})

// Register mounting holes, fiducials, and antenna keepout
for (const [mx, my] of [[-39.0, 29.0], [39.0, 29.0], [39.0, -29.0], [-39.0, -29.0]]) {
  router.addHole(mx, my, 2.35) // 4.0mm outer pad + margin
}
for (const [fx, fy] of [[-39.5, 16.0], [39.5, 24.5], [-40.2, -23.5]]) {
  router.addKeepout({ x0: fx - 1.2, y0: fy - 1.2, x1: fx + 1.2, y1: fy + 1.2 }, ["top"])
}
router.addKeepout(ANT_KEEPOUT, ["top", "bottom"])

for (const el of ALL_PARTS) {
  const name = el.props.name as string
  router.addComponent(el, pinNetByComp[name] ?? {})
}

// Register all POFV stitch vias as permanent through-stack obstacles for foreign nets
const registerStitchVias = (pins: string[], net: string, sameLayerTop: boolean) => {
  if (sameLayerTop) return
  for (const rp of pins) {
    const p = router.pin(rp)
    if (p.kind === "smtpad") router.addFixedVia(p.x, p.y, 0.25, net)
  }
}
registerStitchVias(GND_PINS, "GND", false)
registerStitchVias(V3V3_PINS, "V3V3_SYS", false)
registerStitchVias(V5_SYS_PINS, "V5_SYS", false)
registerStitchVias(V5_CM4_PINS, "V5_CM4", false)

const overlaps = router.checkPadOverlaps(0.30)
if (overlaps.length) {
  throw new Error(`Pad overlaps (${overlaps.length}):\n` + overlaps.slice(0, 30).join("\n"))
}

// Sort short local connections first (keeping high-current power traces first), then long cross-board nets
const ORDERED_ROUTES = [...ROUTES].sort((a, b) => {
  const pa = (a.width ?? 0.22) >= 0.45 ? 0 : 1
  const pb = (b.width ?? 0.22) >= 0.45 ? 0 : 1
  if (pa !== pb) return pa - pb
  const da = Math.hypot(router.pin(a.from).x - router.pin(a.to).x, router.pin(a.from).y - router.pin(a.to).y)
  const db = Math.hypot(router.pin(b.from).x - router.pin(b.to).x, router.pin(b.from).y - router.pin(b.to).y)
  return da - db
})

// Compute all collision-free orthogonal routes with automatic priority-promotion retry
const ROUTED = router.routeAll(
  ORDERED_ROUTES.map((e) => ({
    from: e.from,
    to: e.to,
    net: e.net,
    width: e.width && e.width > 0.25 ? e.width : 0.20,
    preferBottom: e.preferBottom,
  })),
  25,
)

// ── Executable Design-Intent Exports (Gates 12 & 13) ───────────────────────────────────────
export const ampacity: AmpacityRule[] = [
  { pin: "J2.pin1", minWidthMm: 0.8, role: "12 V 5 A brick inlet to 4 A fuse F1" },
  { pin: "F1.pin1", minWidthMm: 0.8, role: "Fused 12 V inlet to AO4407A reverse-polarity FET" },
  { pin: "U8.OUT1", minWidthMm: 0.6, role: "Pump A KPHM600 motor drive (1.65 A trip)" },
  { pin: "U8.OUT2", minWidthMm: 0.6, role: "Pump A KPHM600 motor drive (1.65 A trip)" },
  { pin: "U9.OUT1", minWidthMm: 0.6, role: "Pump B KPHM600 motor drive (1.65 A trip)" },
  { pin: "U9.OUT2", minWidthMm: 0.6, role: "Pump B KPHM600 motor drive (1.65 A trip)" },
]

export const decoupling: DecouplingRule[] = [
  { cap: "C2",  near: "U1",  role: "ESP32-S3 3V3_SYS HF bypass", kind: "hf" },
  { cap: "C5",  near: "U2",  role: "TPS3823-33DBVR 3V3_SYS HF bypass", kind: "hf" },
  { cap: "C6",  near: "U3",  role: "ATtiny202-SSNR 3V3_SYS HF bypass", kind: "hf" },
  { cap: "C30", near: "U4",  role: "AMS1117-3.3 VIN bulk/HF bypass", kind: "hf" },
  { cap: "C7",  near: "U5",  role: "74LVC1G08GW safety combiner bypass", kind: "hf" },
  { cap: "C8",  near: "U6",  role: "SN74LVC2G08DCTR Pump A gate bypass", kind: "hf" },
  { cap: "C9",  near: "U7",  role: "SN74LVC2G08DCTR Pump B gate bypass", kind: "hf" },
  { cap: "C10", near: "U8",  role: "DRV8870 #1 VM HF bypass", kind: "hf" },
  { cap: "C12", near: "U9",  role: "DRV8870 #2 VM HF bypass", kind: "hf" },
  { cap: "C29", near: "U10", role: "74LVC1G08GW CM4 shutter gate bypass", kind: "hf" },
  { cap: "C33", near: "U11", role: "74LVC1G08GW pogo enable gate bypass", kind: "hf" },
  { cap: "C34", near: "U12", role: "TPS2553DDBVR IN bypass", kind: "hf" },
  { cap: "C18", near: "U13", role: "TPS54302 #1 (5V_SYS) VIN HF bypass", kind: "hf" },
  { cap: "C24", near: "U14", role: "TPS54302 #2 (5V_CM4) VIN HF bypass", kind: "hf" },
]

const netTrace = (rp: string, net: string, idx: number) => {
  const dot = rp.indexOf(".")
  const ref = rp.slice(0, dot), pin = rp.slice(dot + 1)
  return <trace key={`nt-${net}-${idx}`} from={`.${ref} > .${pin}`} to={`net.${net}`} />
}

export default () => stitchPlanes(
  <board
    layers={4}
    thickness="1.6mm"
    schematicDisabled
    routingDisabled
    isViaInPadAllowed
    outline={[
      { x: -42.5, y: -32.5 },
      { x: 42.5, y: -32.5 },
      { x: 42.5, y: 32.5 },
      { x: -42.5, y: 32.5 },
    ]}
    minTraceWidth="0.2mm"
    minViaHoleDiameter="0.3mm"
    minViaPadDiameter="0.5mm"
    pcbStyle={{ silkscreenFontSize: "0.75mm", viaPadDiameter: "0.5mm", viaHoleDiameter: "0.3mm" }}
  >
    {ALL_PARTS}

    {/* Corner M3 mounting holes (isolated; 3.75 mm top fastener annulus) */}
    <platedhole name="MH1" shape="circle" holeDiameter="3.2mm" outerDiameter="4.0mm" fastenerAnnulus="3.75mm top" pcbX={-39.0} pcbY={29.0} />
    <platedhole name="MH2" shape="circle" holeDiameter="3.2mm" outerDiameter="4.0mm" fastenerAnnulus="3.75mm top" pcbX={39.0} pcbY={29.0} />
    <platedhole name="MH3" shape="circle" holeDiameter="3.2mm" outerDiameter="4.0mm" fastenerAnnulus="3.75mm top" pcbX={39.0} pcbY={-29.0} />
    <platedhole name="MH4" shape="circle" holeDiameter="3.2mm" outerDiameter="4.0mm" fastenerAnnulus="3.75mm top" pcbX={-39.0} pcbY={-29.0} />

    {/* Three non-collinear global vision fiducials (1.0 mm copper / 2.0 mm mask opening) */}
    <fiducial name="FID1" padDiameter="1mm" pcbX={-39.5} pcbY={16.0} />
    <fiducial name="FID2" padDiameter="1mm" pcbX={39.5} pcbY={24.5} />
    <fiducial name="FID3" padDiameter="1mm" pcbX={-40.2} pcbY={-23.5} />

    {/* Board identity silkscreen */}
    <silkscreentext text="HSM COMPANION" fontSize="1.0mm" anchorAlignment="center" pcbX={-24.5} pcbY={14.5} />
    <silkscreentext text="MAINBOARD 4L" fontSize="0.8mm" anchorAlignment="center" pcbX={-24.5} pcbY={12.9} />
    <silkscreentext text={`${ID.date} ${ID.rev}`} fontSize="0.65mm" anchorAlignment="center" pcbX={-24.5} pcbY={11.5} />
    <silkscreentext text="ANT KEEPOUT" fontSize="0.75mm" anchorAlignment="center" pcbX={-38.5} pcbY={1.0} pcbRotation={90} />

    {/* Plane-tied power & ground nets (stitched via POFV by stitchPlanes) */}
    {GND_PINS.map((rp, i) => netTrace(rp, "GND", i))}
    {V3V3_PINS.map((rp, i) => netTrace(rp, "V3V3_SYS", i))}
    {V12_PINS.map((rp, i) => netTrace(rp, "V12", i))}
    {V5_SYS_PINS.map((rp, i) => netTrace(rp, "V5_SYS", i))}
    {V5_CM4_PINS.map((rp, i) => netTrace(rp, "V5_CM4", i))}

    {/* All routed signal & power traces */}
    {ROUTED.map((r) => (
      <trace key={r.key} from={r.from} to={r.to} thickness={r.thickness} {...boardPath(r.path)} />
    ))}

    {/* 4-Layer Power & Reference Pours (all pulled back strictly from ESP32-S3 antenna keepout) */}
    <copperpour name="GND_INNER1" layer="inner1" connectsTo="net.GND" clearance="0.22mm" outline={FULL_MINUS_ANT} />
    <copperpour name="V3V3_INNER2" layer="inner2" connectsTo="net.V3V3_SYS" clearance="0.22mm" outline={V3V3_PLANE} />
    <copperpour name="V5SYS_INNER2" layer="inner2" connectsTo="net.V5_SYS" clearance="0.25mm" outline={V5_SYS_PLANE} />
    <copperpour name="V5CM4_INNER2" layer="inner2" connectsTo="net.V5_CM4" clearance="0.25mm" outline={V5_CM4_PLANE} />
    <copperpour name="GND_BOTTOM" layer="bottom" connectsTo="net.GND" clearance="0.22mm" outline={FULL_MINUS_ANT} />
  </board>
)
