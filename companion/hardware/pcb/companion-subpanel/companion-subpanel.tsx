/**
 * companion-subpanel — Home Soda Machine Companion 2-Layer Economic PCBA Sub-Board Panel
 *
 * 2-Layer 92.0 × 66.0 × 1.6 mm (1 oz Cu), Lead-Free HASL, Pure Top-Side SMT,
 * ZERO via-in-pad (no POFV surcharge -> JLCPCB Economic PCBA <= 100×100 mm tier!).
 *
 * Combines all 6 companion satellite boards onto ONE mouse-bitten panel
 * (Ø0.5 mm NPTH stamp perforations along every break line; zero copper crosses
 * any break line):
 *   1. companion-optics-ring (44.0 × 48.0 mm, central 26.0 × 25.0 mm Cam 1 cutout):
 *        VL53L5CX 8×8 ToF (C3178303, 0x29) + VEML7700 lux (C1850416, 0x10) +
 *        MSM261S4030H0R top-port I2S mic (C2840615) + 6× OSRAM DURIS E 2835 4000K
 *        CRI-90 fill LEDs (C5210950) w/ 6× 100 Ohm Basic ballasts + ESD9B3.3ST5G +
 *        8P & 2P pure-SMD RA JST-XH headers (exact EasyEDA footprints).
 *   2. companion-bay-temp (30.0 × 16.0 mm):
 *        NXP LM75AD-118 (C7963, A0=A1=A2=GND -> 0x48) + 0.1 uF + 4P SMD JST-XH.
 *   3. companion-tray-scale (46.0 × 24.0 mm — fits tray.rs 60.0 × 26.0 mm rear bay):
 *        Nuvoton NAU7802SGI 24-bit I2C load-cell ADC (C2614351, 0x2A) + 1 uF AVDD /
 *        0.1 uF DVDD / VBG / VIN1 diff filter + 100 Ohm series / 10 kOhm pull-ups
 *        (M2 V_IL fix: V_MCU <= 0.46 V @ V_OL=0.4 V) + 2× ESD9B3.3ST5G +
 *        4P POGO (J1) & 4P TAL220B load-cell (J2) SMD JST-XH headers.
 *   4. 3× Hall Sensor Breakouts (Bay A, Bay B, Base Tray-Detect, 22.0 × 19.0 mm each):
 *        TI DRV5032FADBZR (C140921) + 0.1 uF + 100 Ohm series protection + 3P SMD JST-XH.
 */
import {
  Nau7802, Vl53l5cx, Veml7700, Msm261, Lm75a, Drv5032, Led2835, Esd3v3,
  Cap100n, Cap1u, Res100, Res10k,
  Jst2Smd, Jst3Smd, Jst4Smd, Jst8Smd,
} from "./parts"
import { GridRouter, pathAnchor, boardPath, type Box } from "../shared/routing-kit"
import { boardVersionParts } from "../../../../hardware/pcb/pcba/board-version"
import type { AmpacityRule } from "../../../../hardware/pcb/pcba/ampacity-audit"
import type { DecouplingRule } from "../../../../hardware/pcb/pcba/cap-audit"

const ID = boardVersionParts(import.meta.dir)

// ── Panel Envelope (92.0 × 66.0 mm: x ∈ [-46.0, +46.0], y ∈ [-33.0, +33.0]) ────────────────
// Sub-board bounding regions (separated by 2.0 mm mouse-bite channels with Ø0.5 mm NPTH holes):
//   OPTICS_RING: x ∈ [-46.0,  -2.0], y ∈ [-15.0, +33.0]  (44.0 × 48.0 mm; Cam 1 cutout 26×25)
//   BAY_TEMP:    x ∈ [-46.0, -16.0], y ∈ [-33.0, -17.0]  (30.0 × 16.0 mm)
//   TRAY_SCALE:  x ∈ [ +0.0, +46.0], y ∈ [ +9.0, +33.0]  (46.0 × 24.0 mm; fits 60×26 mm CAD bay)
//   HALL_A:      x ∈ [ +0.0, +22.0], y ∈ [-12.0,  +7.0]  (22.0 × 19.0 mm)
//   HALL_B:      x ∈ [+24.0, +46.0], y ∈ [-12.0,  +7.0]  (22.0 × 19.0 mm)
//   HALL_TRAY:   x ∈ [ +0.0, +22.0], y ∈ [-33.0, -14.0]  (22.0 × 19.0 mm)

// Central 26.0 × 25.0 mm Cam 1 aperture cutout inside optics-ring (center -24.0, +10.0)
const CAM1_CUTOUT: Box = { x0: -37.0, y0: -2.5, x1: -11.0, y1: 22.5 }

// Generate mouse-bite NPTH perforation holes along every sub-board break line (Ø0.5 mm @ 1.1 mm pitch)
type BiteHole = { x: number; y: number }
function biteLine(x0: number, y0: number, x1: number, y1: number, pitch = 1.1): BiteHole[] {
  const dist = Math.hypot(x1 - x0, y1 - y0)
  const n = Math.max(1, Math.floor(dist / pitch))
  const out: BiteHole[] = []
  for (let k = 1; k < n; k++) {
    out.push({ x: x0 + ((x1 - x0) * k) / n, y: y0 + ((y1 - y0) * k) / n })
  }
  return out
}

const RAW_MOUSE_BITES: BiteHole[] = [
  // Vertical spine separating West (optics-ring + bay-temp) from East (tray-scale + halls) at x = -1.0
  ...biteLine(-1.0, -32.0, -1.0, 32.0, 1.1),
  // Horizontal split below optics-ring (y = -16.0, west half)
  ...biteLine(-45.0, -16.0, -2.0, -16.0, 1.1),
  // Vertical split on right side of bay-temp (x = -15.0, south strip)
  ...biteLine(-15.0, -32.0, -15.0, -17.0, 1.1),
  // Horizontal split below tray-scale (y = +8.0, east half -> 24.0 mm tall tray-scale!)
  ...biteLine(0.0, 8.0, 45.0, 8.0, 1.1),
  // Horizontal split between Hall A/B and Hall Tray (y = -13.0, east half)
  ...biteLine(0.0, -13.0, 45.0, -13.0, 1.1),
  // Vertical split between Hall A and Hall B (x = +23.0, south-east)
  ...biteLine(23.0, -32.0, 23.0, 7.0, 1.1),
]
// Keep >= 0.85 mm center-to-center spacing at break-line T/X intersections (Ø0.5 mm holes -> >= 0.35 mm web)
const MOUSE_BITES: BiteHole[] = []
for (const h of RAW_MOUSE_BITES) {
  if (!MOUSE_BITES.some((e) => Math.hypot(e.x - h.x, e.y - h.y) < 0.85)) MOUSE_BITES.push(h)
}

// ── 1. companion-optics-ring Components (x ∈ [-46, -2], y ∈ [-15, +33]) ────────────────────
const U2El  = <Vl53l5cx name="U2" x={-24.0} y={27.5} rot={0} ly={3.0} />
const C5El  = <Cap1u name="C5" x={-30.5} y={29.5} rot={0} ly={1.5} />
const C6El  = <Cap100n name="C6" x={-30.5} y={25.5} rot={0} ly={-1.5} />
const R5El  = <Res10k name="R5" x={-17.5} y={27.0} rot={0} ly={-1.5} /> // VL53L5CX I2C_RST PD
const R6El  = <Res10k name="R6" x={-17.5} y={30.0} rot={0} ly={1.5} />  // VL53L5CX LPn PU
const R7El  = <Res10k name="R7" x={-17.5} y={24.2} rot={0} ly={-1.3} /> // VL53L5CX INT PU

const U3El  = <Veml7700 name="U3" x={-38.5} y={28.5} rot={0} ly={2.5} />
const C7El  = <Cap100n name="C7" x={-38.5} y={24.5} rot={0} ly={-1.5} />

const U4El  = <Msm261 name="U4" x={-10.2} y={27.2} rot={0} ly={2.8} />
const C8El  = <Cap100n name="C8" x={-4.8} y={27.2} rot={270} lx={1.5} />

// 6× OSRAM DURIS E 2835 4000K CRI-90 Fill LEDs + 6× 100 Ohm Basic Ballasts around Cam 1 aperture
// Uniform 4.5 mm pitch -> >= 0.9 mm body clearance on every LED-to-resistor pair (fixes R12-LED6!)
const LED1El = <Led2835 name="LED1" x={-42.4} y={21.0} rot={90} lx={-2.5} />
const R8El   = <Res100 name="R8" x={-42.4} y={16.5} rot={0} ly={-1.4} />
const LED2El = <Led2835 name="LED2" x={-42.4} y={12.0} rot={90} lx={-2.5} />
const R9El   = <Res100 name="R9" x={-42.4} y={7.5} rot={0} ly={-1.4} />
const LED3El = <Led2835 name="LED3" x={-42.4} y={3.0} rot={90} lx={-2.5} />
const R10El  = <Res100 name="R10" x={-42.4} y={-1.5} rot={0} ly={-1.4} />

const LED4El = <Led2835 name="LED4" x={-5.6} y={21.0} rot={90} lx={2.5} />
const R11El  = <Res100 name="R11" x={-5.6} y={16.5} rot={0} ly={-1.4} />
const LED5El = <Led2835 name="LED5" x={-5.6} y={12.0} rot={90} lx={2.5} />
const R12El  = <Res100 name="R12" x={-5.6} y={7.5} rot={0} ly={-1.4} />
const LED6El = <Led2835 name="LED6" x={-5.6} y={3.0} rot={90} lx={2.5} />
const R13El  = <Res100 name="R13" x={-5.6} y={-1.3} rot={0} ly={-1.4} />

// Exact centered EasyEDA footprints: J3 (-41.75..-16.25) vs J4 (-13.75..-3.25) -> 2.50 mm clearance!
const J3El   = <Jst8Smd name="J3" x={-29.0} y={-9.2} rot={0} labels={["V3V3", "GND", "SDA", "SCL", "TINT", "SCK", "WS", "SD"]} ly={-4.6} />
const J4El   = <Jst2Smd name="J4" x={-8.5} y={-9.2} rot={0} labels={["V5S", "FNEG"]} ly={-4.4} />
const D3El   = <Esd3v3 name="D3" x={-43.8} y={-8.0} rot={90} ly={1.4} />
const D4El   = <Esd3v3 name="D4" x={-43.8} y={-11.8} rot={90} ly={-1.4} />

// ── 2. companion-bay-temp Components (x ∈ [-46, -16], y ∈ [-33, -17]) ──────────────────────
const U5El  = <Lm75a name="U5" x={-38.2} y={-25.2} rot={90} ly={-4.6} />
const C9El  = <Cap100n name="C9" x={-43.5} y={-25.2} rot={90} lx={-1.4} />
const J5El  = <Jst4Smd name="J5" x={-24.5} y={-25.2} rot={0} labels={["V3V3", "GND", "SDA", "SCL"]} ly={-4.6} />

// ── 3. companion-tray-scale Components (x ∈ [0, +46], y ∈ [+9, +33]) ───────────────────────
const U1El  = <Nau7802 name="U1" x={23.5} y={27.2} rot={0} ly={4.4} />
const C1El  = <Cap1u name="C1" x={15.2} y={30.0} rot={0} ly={1.5} />   // AVDD 1uF
const C2El  = <Cap100n name="C2" x={15.2} y={25.5} rot={0} ly={-1.5} /> // DVDD 0.1uF (< 5 mm from U1!)
const C3El  = <Cap100n name="C3" x={33.5} y={30.0} rot={0} ly={1.5} /> // VBG 0.1uF
const C4El  = <Cap100n name="C4" x={33.5} y={25.5} rot={0} ly={-1.5} /> // VIN1 diff cap
const R1El  = <Res100 name="R1" x={7.5} y={29.4} rot={0} ly={1.5} />   // SDA 100R (M2 V_IL fix)
const R2El  = <Res100 name="R2" x={7.5} y={25.6} rot={0} ly={-1.5} />  // SCL 100R (M2 V_IL fix)
const R3El  = <Res10k name="R3" x={11.5} y={29.4} rot={0} ly={1.5} />  // SDA 10k PU (M2 V_IL fix)
const R4El  = <Res10k name="R4" x={11.5} y={25.6} rot={0} ly={-1.5} /> // SCL 10k PU (clears U1!)
const D1El  = <Esd3v3 name="D1" x={3.0} y={29.4} rot={90} lx={-1.2} />
const D2El  = <Esd3v3 name="D2" x={3.0} y={25.6} rot={90} lx={-1.2} />
const J1El  = <Jst4Smd name="J1" x={12.0} y={15.8} rot={0} labels={["V3V3", "GND", "SDA", "SCL"]} ly={-4.6} />
const J2El  = <Jst4Smd name="J2" x={34.5} y={15.8} rot={0} labels={["EP", "EN", "AP", "AN"]} ly={-4.6} />

// ── 4. Three DRV5032FADBZR Hall Sensor Breakouts (22.0 × 19.0 mm each) ─────────────────────
// Hall Bay A (x ∈ [0, 22], y ∈ [-12, +7])
const U6El  = <Drv5032 name="U6" x={11.0} y={3.8} rot={0} ly={2.0} />
const C10El = <Cap100n name="C10" x={5.0} y={3.8} rot={0} ly={1.6} />
const R16El = <Res100 name="R16" x={17.0} y={3.8} rot={0} ly={1.6} />
const J6El  = <Jst3Smd name="J6" x={11.0} y={-5.2} rot={0} labels={["V3V3", "GND", "OUT"]} ly={-4.6} />

// Hall Bay B (x ∈ [24, 46], y ∈ [-12, +7])
const U7El  = <Drv5032 name="U7" x={35.0} y={3.8} rot={0} ly={2.0} />
const C11El = <Cap100n name="C11" x={29.0} y={3.8} rot={0} ly={1.6} />
const R17El = <Res100 name="R17" x={41.0} y={3.8} rot={0} ly={1.6} />
const J7El  = <Jst3Smd name="J7" x={35.0} y={-5.2} rot={0} labels={["V3V3", "GND", "OUT"]} ly={-4.6} />

// Hall Base Tray-Detect (x ∈ [0, 22], y ∈ [-33, -14])
const U8El  = <Drv5032 name="U8" x={11.0} y={-17.2} rot={0} ly={2.0} />
const C12El = <Cap100n name="C12" x={5.0} y={-17.2} rot={0} ly={1.6} />
const R18El = <Res100 name="R18" x={17.0} y={-17.2} rot={0} ly={1.6} />
const J8El  = <Jst3Smd name="J8" x={11.0} y={-26.2} rot={0} labels={["V3V3", "GND", "OUT"]} ly={-4.6} />

pathAnchor(U1El)

const ALL_PARTS = [
  U2El, C5El, C6El, R5El, R6El, R7El, U3El, C7El, U4El, C8El,
  LED1El, R8El, LED2El, R9El, LED3El, R10El, LED4El, R11El, LED5El, R12El, LED6El, R13El,
  J3El, J4El, D3El, D4El,
  U5El, C9El, J5El,
  U1El, C1El, C2El, C3El, C4El, R1El, R2El, R3El, R4El, D1El, D2El, J1El, J2El,
  U6El, C10El, R16El, J6El,
  U7El, C11El, R17El, J7El,
  U8El, C12El, R18El, J8El,
]

// ── Complete Point-to-Point Net Routes (Zero Copper Crossing Any Break Line!) ──────────────
type NetEdge = { from: string; to: string; net: string; width?: number }

const ROUTES: NetEdge[] = [
  // === 1. companion-optics-ring (strictly inside x∈[-46,-2], y∈[-15,+33], clearing Cam 1 cutout) ===
  // 3V3 bus
  { from: "J3.V3V3", to: "C7.pin1", net: "OPT_3V3", width: 0.35 },
  { from: "C7.pin1", to: "U3.VDD", net: "OPT_3V3", width: 0.3 },
  { from: "C7.pin1", to: "C5.pin1", net: "OPT_3V3", width: 0.35 },
  { from: "C5.pin1", to: "C6.pin1", net: "OPT_3V3", width: 0.3 },
  { from: "C6.pin1", to: "U2.AVDD2", net: "OPT_3V3", width: 0.25 },
  { from: "U2.AVDD2", to: "U2.IOVDD", net: "OPT_3V3", width: 0.25 },
  { from: "U2.IOVDD", to: "U2.AVDD1", net: "OPT_3V3", width: 0.25 },
  { from: "U2.AVDD1", to: "R6.pin1", net: "OPT_3V3", width: 0.25 },
  { from: "R6.pin1", to: "R7.pin1", net: "OPT_3V3", width: 0.25 },
  { from: "R6.pin1", to: "U4.VDD", net: "OPT_3V3", width: 0.25 },
  { from: "R6.pin1", to: "U4.CHIPEN", net: "OPT_3V3", width: 0.25 },
  { from: "U4.CHIPEN", to: "C8.pin1", net: "OPT_3V3", width: 0.3 },

  // OPT_GND bus (every GND pad + connector hold-down tabs explicitly connected — ZERO via-in-pad!)
  { from: "J3.GND", to: "J3.SH2", net: "OPT_GND", width: 0.4 },
  { from: "J3.GND", to: "J3.SH1", net: "OPT_GND", width: 0.4 },
  { from: "J3.SH1", to: "J4.SH1", net: "OPT_GND", width: 0.4 },
  { from: "J4.SH1", to: "J4.SH2", net: "OPT_GND", width: 0.4 },
  { from: "J3.GND", to: "D3.pin2", net: "OPT_GND", width: 0.3 },
  { from: "D3.pin2", to: "D4.pin2", net: "OPT_GND", width: 0.3 },
  { from: "J3.SH2", to: "U3.GND", net: "OPT_GND", width: 0.35 },
  { from: "U3.GND", to: "C7.pin2", net: "OPT_GND", width: 0.3 },
  { from: "C7.pin2", to: "C5.pin2", net: "OPT_GND", width: 0.3 },
  { from: "C5.pin2", to: "C6.pin2", net: "OPT_GND", width: 0.3 },
  { from: "C6.pin2", to: "U2.GND2", net: "OPT_GND", width: 0.25 },
  // U2.GND2 <-> U2.THERMALPAD <-> U2.GND1 routed via explicit interior top-layer bridges (0.20mm clearance)
  { from: "U2.GND1", to: "R5.pin2", net: "OPT_GND", width: 0.25 },
  { from: "U2.GND1", to: "U4.pin5", net: "OPT_GND", width: 0.25 }, // L/R -> GND (Left I2S slot)
  { from: "R5.pin2", to: "U4.GND", net: "OPT_GND", width: 0.3 },
  { from: "U4.GND", to: "C8.pin2", net: "OPT_GND", width: 0.3 },

  // I2C0 (SDA/SCL) + ToF control + I2S0 Mic
  { from: "J3.SDA", to: "D3.pin1", net: "OPT_SDA", width: 0.22 },
  { from: "D3.pin1", to: "U3.SDA", net: "OPT_SDA", width: 0.22 },
  { from: "U3.SDA", to: "U2.SDA", net: "OPT_SDA", width: 0.22 },
  { from: "J3.SCL", to: "D4.pin1", net: "OPT_SCL", width: 0.22 },
  { from: "D4.pin1", to: "U3.SCL", net: "OPT_SCL", width: 0.22 },
  { from: "U3.SCL", to: "U2.SCL", net: "OPT_SCL", width: 0.22 },
  { from: "U2.I2C_RST", to: "R5.pin1", net: "TOF_RST", width: 0.22 },
  { from: "U2.LPn", to: "R6.pin2", net: "TOF_LPN", width: 0.22 },
  { from: "U2.INT", to: "R7.pin2", net: "OPT_TINT", width: 0.22 },
  { from: "R7.pin2", to: "J3.TINT", net: "OPT_TINT", width: 0.22 },
  { from: "U4.SCK", to: "J3.SCK", net: "OPT_SCK", width: 0.22 },
  { from: "U4.WS", to: "J3.WS", net: "OPT_WS", width: 0.22 },
  { from: "U4.SD", to: "J3.SD", net: "OPT_SD", width: 0.22 },

  // 6× 2835 4000K CRI-90 Fill LEDs (5V_SYS -> anode; cathode -> 100 Ohm -> FILL_NEG)
  { from: "J4.V5S", to: "LED6.anode", net: "OPT_5V", width: 0.45 },
  { from: "LED6.anode", to: "LED5.anode", net: "OPT_5V", width: 0.4 },
  { from: "LED5.anode", to: "LED4.anode", net: "OPT_5V", width: 0.4 },
  { from: "LED4.anode", to: "LED1.anode", net: "OPT_5V", width: 0.4 },
  { from: "LED1.anode", to: "LED2.anode", net: "OPT_5V", width: 0.4 },
  { from: "LED2.anode", to: "LED3.anode", net: "OPT_5V", width: 0.4 },

  { from: "LED1.cathode", to: "R8.pin1", net: "LED1_K", width: 0.3 },
  { from: "LED2.cathode", to: "R9.pin1", net: "LED2_K", width: 0.3 },
  { from: "LED3.cathode", to: "R10.pin1", net: "LED3_K", width: 0.3 },
  { from: "LED4.cathode", to: "R11.pin1", net: "LED4_K", width: 0.3 },
  { from: "LED5.cathode", to: "R12.pin1", net: "LED5_K", width: 0.3 },
  { from: "LED6.cathode", to: "R13.pin1", net: "LED6_K", width: 0.3 },

  { from: "J4.FNEG", to: "R13.pin2", net: "OPT_FNEG", width: 0.45 },
  { from: "R13.pin2", to: "R12.pin2", net: "OPT_FNEG", width: 0.4 },
  { from: "R12.pin2", to: "R11.pin2", net: "OPT_FNEG", width: 0.4 },
  { from: "R13.pin2", to: "R10.pin2", net: "OPT_FNEG", width: 0.4 },
  { from: "R10.pin2", to: "R9.pin2", net: "OPT_FNEG", width: 0.4 },
  { from: "R9.pin2", to: "R8.pin2", net: "OPT_FNEG", width: 0.4 },

  // === 2. companion-bay-temp (LM75AD-118 @ 0x48, x∈[-46,-16], y∈[-33,-17]) ===
  { from: "J5.V3V3", to: "C9.pin1", net: "TMP_3V3", width: 0.3 },
  { from: "C9.pin1", to: "U5.VCC", net: "TMP_3V3", width: 0.3 },
  { from: "J5.GND", to: "J5.SH1", net: "TMP_GND", width: 0.35 },
  { from: "J5.GND", to: "J5.SH2", net: "TMP_GND", width: 0.35 },
  { from: "J5.GND", to: "U5.GND", net: "TMP_GND", width: 0.3 },
  { from: "U5.GND", to: "U5.A2", net: "TMP_GND", width: 0.25 },
  { from: "U5.A2", to: "U5.A1", net: "TMP_GND", width: 0.25 },
  { from: "U5.A1", to: "U5.A0", net: "TMP_GND", width: 0.25 },
  { from: "U5.GND", to: "C9.pin2", net: "TMP_GND", width: 0.3 },
  { from: "J5.SDA", to: "U5.SDA", net: "TMP_SDA", width: 0.25 },
  { from: "J5.SCL", to: "U5.SCL", net: "TMP_SCL", width: 0.25 },

  // === 3. companion-tray-scale (NAU7802SGI @ 0x2A, x∈[0,+46], y∈[+9,+33]) ===
  // Digital 3V3 + Analog AVDD/REFP
  { from: "J1.V3V3", to: "C2.pin1", net: "SCL_3V3", width: 0.35 },
  { from: "C2.pin1", to: "U1.DVDD", net: "SCL_3V3", width: 0.3 },
  { from: "C2.pin1", to: "R3.pin1", net: "SCL_3V3", width: 0.25 },
  { from: "R3.pin1", to: "R4.pin1", net: "SCL_3V3", width: 0.25 },
  { from: "U1.AVDD", to: "C1.pin1", net: "SCL_AVDD", width: 0.3 },
  { from: "U1.AVDD", to: "U1.REFP", net: "SCL_AVDD", width: 0.3 },
  { from: "U1.REFP", to: "J2.EP", net: "SCL_AVDD", width: 0.35 },
  { from: "U1.VBG", to: "C3.pin1", net: "SCL_VBG", width: 0.25 },

  // Local Scale GND (AVSS, DVSS, REFN, unused VIN2N/VIN2P/XIN, shield tabs)
  { from: "J1.GND", to: "J1.SH1", net: "SCL_GND", width: 0.35 },
  { from: "J1.GND", to: "J1.SH2", net: "SCL_GND", width: 0.35 },
  { from: "J1.SH2", to: "J2.SH1", net: "SCL_GND", width: 0.35 },
  { from: "J2.SH1", to: "J2.SH2", net: "SCL_GND", width: 0.35 },
  { from: "J2.SH1", to: "J2.EN", net: "SCL_GND", width: 0.35 },
  { from: "J1.GND", to: "D1.pin2", net: "SCL_GND", width: 0.25 },
  { from: "D1.pin2", to: "D2.pin2", net: "SCL_GND", width: 0.25 },
  { from: "J1.GND", to: "C2.pin2", net: "SCL_GND", width: 0.3 },
  { from: "C2.pin2", to: "C1.pin2", net: "SCL_GND", width: 0.3 },
  { from: "C2.pin2", to: "U1.DVSS", net: "SCL_GND", width: 0.3 },
  { from: "U1.DVSS", to: "U1.AVSS", net: "SCL_GND", width: 0.3 },
  { from: "U1.AVSS", to: "U1.REFN", net: "SCL_GND", width: 0.25 },
  { from: "U1.REFN", to: "C3.pin2", net: "SCL_GND", width: 0.25 },
  { from: "U1.DVSS", to: "U1.XIN", net: "SCL_GND", width: 0.25 },
  { from: "U1.AVSS", to: "U1.VIN2P", net: "SCL_GND", width: 0.25 },
  { from: "U1.VIN2P", to: "U1.VIN2N", net: "SCL_GND", width: 0.25 },

  // Differential Wheatstone bridge (TAL220B A+/A- -> C4 -> VIN1P/VIN1N)
  { from: "J2.AP", to: "C4.pin1", net: "SCL_AP", width: 0.25 },
  { from: "C4.pin1", to: "U1.VIN1P", net: "SCL_AP", width: 0.25 },
  { from: "J2.AN", to: "C4.pin2", net: "SCL_AN", width: 0.25 },
  { from: "C4.pin2", to: "U1.VIN1N", net: "SCL_AN", width: 0.25 },

  // I2C1 across pogo (J1 -> ESD -> 100R -> 10k PU -> NAU7802 SDIO/SCLK)
  { from: "J1.SDA", to: "D1.pin1", net: "SCL_SDA_EXT", width: 0.25 },
  { from: "D1.pin1", to: "R1.pin1", net: "SCL_SDA_EXT", width: 0.25 },
  { from: "R1.pin2", to: "R3.pin2", net: "SCL_SDA", width: 0.25 },
  { from: "R3.pin2", to: "U1.SDIO", net: "SCL_SDA", width: 0.25 },
  { from: "J1.SCL", to: "D2.pin1", net: "SCL_SCL_EXT", width: 0.25 },
  { from: "D2.pin1", to: "R2.pin1", net: "SCL_SCL_EXT", width: 0.25 },
  { from: "R2.pin2", to: "R4.pin2", net: "SCL_SCL", width: 0.25 },
  { from: "R4.pin2", to: "U1.SCLK", net: "SCL_SCL", width: 0.25 },

  // === 4a. Hall Bay A (x∈[0,22], y∈[-12,+7]) ===
  { from: "J6.V3V3", to: "C10.pin1", net: "HA_3V3", width: 0.3 },
  { from: "C10.pin1", to: "U6.VCC", net: "HA_3V3", width: 0.3 },
  { from: "J6.GND", to: "J6.SH1", net: "HA_GND", width: 0.35 },
  { from: "J6.GND", to: "J6.SH2", net: "HA_GND", width: 0.35 },
  { from: "J6.GND", to: "C10.pin2", net: "HA_GND", width: 0.3 },
  { from: "C10.pin2", to: "U6.GND", net: "HA_GND", width: 0.3 },
  { from: "U6.OUT", to: "R16.pin1", net: "HA_OUT_RAW", width: 0.25 },
  { from: "R16.pin2", to: "J6.OUT", net: "HA_OUT", width: 0.25 },

  // === 4b. Hall Bay B (x∈[24,46], y∈[-12,+7]) ===
  { from: "J7.V3V3", to: "C11.pin1", net: "HB_3V3", width: 0.3 },
  { from: "C11.pin1", to: "U7.VCC", net: "HB_3V3", width: 0.3 },
  { from: "J7.GND", to: "J7.SH1", net: "HB_GND", width: 0.35 },
  { from: "J7.GND", to: "J7.SH2", net: "HB_GND", width: 0.35 },
  { from: "J7.GND", to: "C11.pin2", net: "HB_GND", width: 0.3 },
  { from: "C11.pin2", to: "U7.GND", net: "HB_GND", width: 0.3 },
  { from: "U7.OUT", to: "R17.pin1", net: "HB_OUT_RAW", width: 0.25 },
  { from: "R17.pin2", to: "J7.OUT", net: "HB_OUT", width: 0.25 },

  // === 4c. Hall Tray-Detect (x∈[0,22], y∈[-33,-14]) ===
  { from: "J8.V3V3", to: "C12.pin1", net: "HT_3V3", width: 0.3 },
  { from: "C12.pin1", to: "U8.VCC", net: "HT_3V3", width: 0.3 },
  { from: "J8.GND", to: "J8.SH1", net: "HT_GND", width: 0.35 },
  { from: "J8.GND", to: "J8.SH2", net: "HT_GND", width: 0.35 },
  { from: "J8.GND", to: "C12.pin2", net: "HT_GND", width: 0.3 },
  { from: "C12.pin2", to: "U8.GND", net: "HT_GND", width: 0.3 },
  { from: "U8.OUT", to: "R18.pin1", net: "HT_OUT_RAW", width: 0.25 },
  { from: "R18.pin2", to: "J8.OUT", net: "HT_OUT", width: 0.25 },
]

// ── Run 2-Layer Zero-Via-In-Pad GridRouter (with Hard Break-Line Keepouts + Pad Shadow Guard) ──
const pinNetByComp: Record<string, Record<string, string>> = {}
const tagPin = (rp: string, net: string) => {
  const dot = rp.indexOf(".")
  ;(pinNetByComp[rp.slice(0, dot)] ||= {})[rp.slice(dot + 1)] = net
}
for (const e of ROUTES) { tagPin(e.from, e.net); tagPin(e.to, e.net) }
tagPin("U2.THERMALPAD", "OPT_GND")

const router = new GridRouter({
  x0: -46.0,
  x1: 46.0,
  y0: -33.0,
  y1: 33.0,
  step: 0.20,
  edgeMargin: 0.55,
  viaPadR: 0.30,        // 0.60 mm pad / 0.30 mm drill -> 0.15 mm annular ring!
  clearance: 0.16,
  allowViaInPad: false, // STRICTLY ZERO via-in-pad -> JLCPCB Economic PCBA + HASL!
  avoidPadShadow: true, // Gate 3: zero foreign bottom traces under top SMD pads!
  shadowClearance: 0.15,
})

// Hard keepout walls along every mouse-bite break line + Cam 1 cutout + fiducials
router.addKeepout({ x0: CAM1_CUTOUT.x0 - 0.35, y0: CAM1_CUTOUT.y0 - 0.35, x1: CAM1_CUTOUT.x1 + 0.35, y1: CAM1_CUTOUT.y1 + 0.35 })
router.addKeepout({ x0: -1.7, y0: -33.0, x1: -0.3, y1: 33.0 })      // vertical panel spine
router.addKeepout({ x0: -46.0, y0: -16.7, x1: -1.0, y1: -15.3 })    // below optics-ring
router.addKeepout({ x0: -15.7, y0: -33.0, x1: -14.3, y1: -16.0 })   // right of bay-temp
router.addKeepout({ x0: -1.0, y0: 7.3, x1: 46.0, y1: 8.7 })         // below tray-scale (y = +8.0)
router.addKeepout({ x0: -1.0, y0: -13.7, x1: 46.0, y1: -12.3 })     // between Hall A/B & Tray
router.addKeepout({ x0: 22.3, y0: -33.0, x1: 23.7, y1: 8.0 })       // between Hall A & Hall B

for (const h of MOUSE_BITES) router.addHole(h.x, h.y, 0.35)
for (const [fx, fy] of [[-44.0, 31.0], [44.0, 31.0], [44.0, -31.0]]) {
  router.addKeepout({ x0: fx - 1.2, y0: fy - 1.2, x1: fx + 1.2, y1: fy + 1.2 }, ["top"])
}

for (const el of ALL_PARTS) {
  router.addComponent(el, pinNetByComp[el.props.name as string] ?? {})
}

const overlaps = router.checkPadOverlaps(0.30)
if (overlaps.length) {
  throw new Error(`Subpanel pad overlaps (${overlaps.length}):\n` + overlaps.slice(0, 25).join("\n"))
}

const ORDERED_ROUTES = [...ROUTES].sort((a, b) => {
  const da = Math.hypot(router.pin(a.from).x - router.pin(a.to).x, router.pin(a.from).y - router.pin(a.to).y)
  const db = Math.hypot(router.pin(b.from).x - router.pin(b.to).x, router.pin(b.from).y - router.pin(b.to).y)
  return da - db
})

// Explicit top-layer interior bridges inside VL53L5CX (U2 at -24.0, 27.5):
// clears pin12/16 (x=±1.75) by 0.20mm and AVDD1/2 (x=±2.40) by 0.25mm — zero vias needed!
const MANUAL_TRACES = [
  {
    key: "tr-u2-th-gnd1",
    from: "U2.THERMALPAD",
    to: "U2.GND1",
    thickness: "0.2mm",
    path: ["U2.THERMALPAD", { x: -24.0 + 2.05, y: 27.5 }, { x: -24.0 + 2.05, y: 27.5 + 1.05 }, "U2.GND1"],
  },
  {
    key: "tr-u2-th-gnd2",
    from: "U2.THERMALPAD",
    to: "U2.GND2",
    thickness: "0.2mm",
    path: ["U2.THERMALPAD", { x: -24.0 - 2.05, y: 27.5 }, { x: -24.0 - 2.05, y: 27.5 + 1.05 }, "U2.GND2"],
  },
]
router.addManualSegment(-24.0, 27.5, -21.95, 27.5, 0.2, "top", "OPT_GND")
router.addManualSegment(-21.95, 27.5, -21.95, 28.55, 0.2, "top", "OPT_GND")
router.addManualSegment(-24.0, 27.5, -26.05, 27.5, 0.2, "top", "OPT_GND")
router.addManualSegment(-26.05, 27.5, -26.05, 28.55, 0.2, "top", "OPT_GND")

const ROUTED = [
  ...MANUAL_TRACES,
  ...router.routeAll(
    ORDERED_ROUTES.map((e) => ({
      from: e.from,
      to: e.to,
      net: e.net,
      width: e.width && e.width >= 0.35 ? e.width : 0.20,
    })),
    10,
  ),
]

export const ampacity: AmpacityRule[] = [
  { pin: "J4.V5S",  minWidthMm: 0.35, role: "5V fill-LED ring supply (6× 20 mA = 120 mA)" },
  { pin: "J4.FNEG", minWidthMm: 0.35, role: "20 kHz PWM fill-LED low-side return (120 mA)" },
  { pin: "J3.V3V3", minWidthMm: 0.25, role: "Optics 3.3 V sensor supply (< 90 mA peak)" },
  { pin: "J1.V3V3", minWidthMm: 0.25, role: "NAU7802 + TAL220B bridge supply (< 10 mA)" },
]

export const decoupling: DecouplingRule[] = [
  { cap: "C2",  near: "U1", role: "NAU7802SGI DVDD 0.1 uF bypass", kind: "hf" },
  { cap: "C6",  near: "U2", role: "VL53L5CX 3V3 HF bypass", kind: "hf" },
  { cap: "C7",  near: "U3", role: "VEML7700 VDD HF bypass", kind: "hf" },
  { cap: "C8",  near: "U4", role: "MSM261S4030H0R VDD HF bypass", kind: "hf" },
  { cap: "C9",  near: "U5", role: "LM75AD VCC HF bypass", kind: "hf" },
  { cap: "C10", near: "U6", role: "Hall Bay A DRV5032 VCC bypass", kind: "hf" },
  { cap: "C11", near: "U7", role: "Hall Bay B DRV5032 VCC bypass", kind: "hf" },
  { cap: "C12", near: "U8", role: "Hall Tray DRV5032 VCC bypass", kind: "hf" },
]

export default () => (
  <board
    layers={2}
    thickness="1.6mm"
    schematicDisabled
    routingDisabled
    outline={[
      { x: -46.0, y: -33.0 },
      { x: 46.0, y: -33.0 },
      { x: 46.0, y: 33.0 },
      { x: -46.0, y: 33.0 },
    ]}
    minTraceWidth="0.2mm"
    minViaHoleDiameter="0.3mm"
    minViaPadDiameter="0.6mm"
    pcbStyle={{ silkscreenFontSize: "0.75mm", viaPadDiameter: "0.6mm", viaHoleDiameter: "0.3mm" }}
  >
    {ALL_PARTS}

    {/* Central 26.0 × 25.0 mm Cam 1 optical aperture cutout inside companion-optics-ring */}
    <cutout shape="rect" width="26mm" height="25mm" pcbX={-24.0} pcbY={10.0} />

    {/* Mouse-bite NPTH stamp perforations along every sub-board break line (Ø0.5 mm) */}
    {MOUSE_BITES.map((h, i) => (
      <hole key={`mb-${i}`} pcbX={h.x} pcbY={h.y} diameter="0.5mm" />
    ))}

    {/* Three non-collinear panel global optical fiducials (1.0 mm copper / 2.0 mm mask) */}
    <fiducial name="FID1" padDiameter="1mm" pcbX={-44.0} pcbY={31.0} />
    <fiducial name="FID2" padDiameter="1mm" pcbX={44.0} pcbY={31.0} />
    <fiducial name="FID3" padDiameter="1mm" pcbX={44.0} pcbY={-31.0} />

    {/* Sub-board silkscreen labels & break-line guides */}
    <silkscreentext text="OPTICS RING" fontSize="0.9mm" anchorAlignment="center" pcbX={-24.0} pcbY={31.6} />
    <silkscreentext text="CAM1 26x25" fontSize="0.8mm" anchorAlignment="center" pcbX={-24.0} pcbY={-2.2} />
    <silkscreentext text="BAY TEMP 0x48" fontSize="0.85mm" anchorAlignment="center" pcbX={-31.0} pcbY={-18.0} />
    <silkscreentext text="TRAY SCALE 0x2A" fontSize="0.9mm" anchorAlignment="center" pcbX={23.5} pcbY={31.8} />
    <silkscreentext text="HALL A" fontSize="0.85mm" anchorAlignment="center" pcbX={11.0} pcbY={-11.2} />
    <silkscreentext text="HALL B" fontSize="0.85mm" anchorAlignment="center" pcbX={35.0} pcbY={-11.2} />
    <silkscreentext text="HALL TRAY" fontSize="0.85mm" anchorAlignment="center" pcbX={11.0} pcbY={-32.0} />
    <silkscreentext text="HSM COMPANION" fontSize="1.0mm" anchorAlignment="center" pcbX={34.5} pcbY={-20.0} />
    <silkscreentext text="SUBPANEL 2L" fontSize="0.85mm" anchorAlignment="center" pcbX={34.5} pcbY={-22.2} />
    <silkscreentext text={`${ID.date} ${ID.rev}`} fontSize="0.75mm" anchorAlignment="center" pcbX={34.5} pcbY={-24.2} />

    {/* All routed traces (strictly zero via-in-pad, zero traces crossing break lines) */}
    {ROUTED.map((r) => (
      <trace key={r.key} from={r.from} to={r.to} thickness={r.thickness} {...boardPath(r.path)} />
    ))}
  </board>
)
