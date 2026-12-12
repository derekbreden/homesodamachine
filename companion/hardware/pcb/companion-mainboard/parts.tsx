/**
 * parts.tsx — Component wrappers for companion-mainboard (85.0 × 65.0 × 1.6 mm, 4L ENIG + POFV).
 *
 * Every footprint comes directly from verbatim `tsci import <LCSC#>` imports in ./imports/
 * (matching JLCPCB's library pad geometry, origin, and CPL zero-rotation convention).
 * Upright ref-des silkscreen rides cleanly with each part's (x, y).
 */
import { passiveImport } from "./imports/passives"
import { ESP32_S3_WROOM_1_N16R8 } from "./imports/ESP32_S3_WROOM_1_N16R8"
import { ATTINY202_SSN } from "./imports/ATTINY202_SSN"
import { TPS3823_33DBVR } from "./imports/TPS3823_33DBVR"
import { TPS54302DDCR } from "./imports/TPS54302DDCR"
import { TPS2553DDBVR } from "./imports/TPS2553DDBVR"
import { SN74LVC1G08 } from "./imports/SN74LVC1G08"
import { SN74LVC2G08DCTR } from "./imports/SN74LVC2G08DCTR"
import { DRV8870DDAR } from "./imports/DRV8870DDAR"
import { AMS1117_3_3 } from "./imports/AMS1117_3_3"
import { AO4407A } from "./imports/AO4407A"
import { AO3400A } from "./imports/AO3400A"
import { BSS138 } from "./imports/BSS138"
import { A_0451004_MRL } from "./imports/A_0451004_MRL"
import { MWSA0603S_100MT } from "./imports/MWSA0603S_100MT"
import { RVT1E471M1010 } from "./imports/RVT1E471M1010"
import { PZ254V_11_02P } from "./imports/PZ254V_11_02P"
import { SMAJ15A } from "./imports/SMAJ15A"
import { BZT52C15 } from "./imports/BZT52C15"
import { A_1N4148W } from "./imports/A_1N4148W"
import { S8050_J3Y_RANGE_200_350_ } from "./imports/S8050_J3Y_RANGE_200_350_"
import { MLT_5020 } from "./imports/MLT_5020"
import { TYPE_C_31_M_12 } from "./imports/TYPE_C_31_M_12"
import { USBLC6_2SC6 } from "./imports/USBLC6_2SC6"
import { ESD9B3_3ST5G } from "./imports/ESD9B3_3ST5G"
import { TS_1187A_B_A_B } from "./imports/TS_1187A_B_A_B"
import { Blue_light_0603 } from "./imports/Blue_light_0603"
import { A_19_213_Y2C_CQ2R2L_3T_CY_ } from "./imports/A_19_213_Y2C_CQ2R2L_3T_CY_"
import { KF301_5_0_2P } from "./imports/KF301_5_0_2P"
import { WAFER_XH2_54_2PZZ } from "./imports/WAFER_XH2_54_2PZZ"
import { WAFER_XH2_54_3PZZ } from "./imports/WAFER_XH2_54_3PZZ"
import { WAFER_XH2_54_4PZZ } from "./imports/WAFER_XH2_54_4PZZ"
import { WAFER_XH2_54_5PZZ } from "./imports/WAFER_XH2_54_5PZZ"
import { WAFER_XH2_54_6PZZ } from "./imports/WAFER_XH2_54_6PZZ"
import { WAFER_XH2_54_7PZZ } from "./imports/WAFER_XH2_54_7PZZ"
import { WAFER_XH2_54_8PZZ } from "./imports/WAFER_XH2_54_8PZZ"

export const at = (px: number, py: number) => ({ pcbX: px, pcbY: py, schX: px / 5, schY: py / 5 })

type Side = "N" | "S" | "E" | "W"
const PASSIVE_SIZE: Record<string, { len: number; yOut: number; ax: number; pe: number }> = {
  "0402": { len: 0.15, yOut: 0.38, ax: 0.78, pe: 0.38 },
  "0603": { len: 0.24, yOut: 0.52, ax: 1.23, pe: 0.52 },
  "0805": { len: 0.23, yOut: 0.74, ax: 1.43, pe: 0.74 },
  "1206": { len: 0.73, yOut: 0.91, ax: 2.03, pe: 0.91 },
  "1210": { len: 0.65, yOut: 1.40, ax: 2.35, pe: 1.40 },
}

const passiveSilk = (name: string, footprint: string, x: number, y: number, rot: number, side?: Side) => {
  const sz = PASSIVE_SIZE[footprint] ?? PASSIVE_SIZE["0603"]!
  const vertical = rot % 180 !== 0
  const s = side ?? (vertical ? "E" : "N")
  const rad = (rot * Math.PI) / 180, c = Math.cos(rad), sn = Math.sin(rad)
  const R = (px: number, py: number) => ({ x: x + px * c - py * sn, y: y + px * sn + py * c })
  const mark = (yy: number) => [R(-sz.len, yy), R(sz.len, yy)]
  const ns = s === "N" || s === "S"
  const axisSide = vertical ? ns : !ns
  const off = (ns ? (vertical ? sz.ax : sz.pe) : (vertical ? sz.pe : sz.ax)) + 0.5 + (axisSide ? name.length * 0.28 : 0)
  const [lx, ly] = s === "N" ? [0, off] : s === "S" ? [0, -off] : s === "E" ? [off, 0] : [-off, 0]
  return (
    <>
      <silkscreenpath route={mark(sz.yOut)} strokeWidth="0.12mm" />
      <silkscreenpath route={mark(-sz.yOut)} strokeWidth="0.12mm" />
      <silkscreentext text={name} fontSize="0.7mm" anchorAlignment="center" pcbX={x + lx} pcbY={y + ly} pcbRotation={vertical ? 90 : 0} />
    </>
  )
}

export const Cap = ({ name, capacitance, footprint = "0603", jlcpcb, x, y, rot = 0, side }: {
  name: string; capacitance: string; footprint?: string; jlcpcb: string
  x: number; y: number; rot?: number; side?: Side
}) => {
  const imp = passiveImport(jlcpcb)
  return (
    <>
      <capacitor name={name} capacitance={capacitance} footprint={imp.footprint()} cadModel={imp.cadModel} supplierPartNumbers={{ jlcpcb: [jlcpcb] }} pcbRotation={rot} {...at(x, y)} />
      {passiveSilk(name, footprint, x, y, rot, side)}
    </>
  )
}

export const Res = ({ name, resistance, footprint = "0603", jlcpcb, x, y, rot = 0, side }: {
  name: string; resistance: string; footprint?: string; jlcpcb: string
  x: number; y: number; rot?: number; side?: Side
}) => {
  const imp = passiveImport(jlcpcb)
  return (
    <>
      <resistor name={name} resistance={resistance} footprint={imp.footprint()} cadModel={imp.cadModel} supplierPartNumbers={{ jlcpcb: [jlcpcb] }} pcbRotation={rot} {...at(x, y)} />
      {passiveSilk(name, footprint, x, y, rot, side)}
    </>
  )
}

const centred = (Part: (props: any) => any, fontSize = "0.75mm") =>
  ({ name, x, y, rot = 0, lx = 0, ly = 0, allowOffBoard, pinLabels }: {
    name: string; x: number; y: number; rot?: number; lx?: number; ly?: number
    allowOffBoard?: boolean; pinLabels?: Record<string, any>
  }) => (
    <>
      <Part name={name} pcbRotation={rot} allowOffBoard={allowOffBoard} {...(pinLabels ? { pinLabels } : {})} {...at(x, y)} />
      <silkscreentext text={name} fontSize={fontSize} anchorAlignment="center" pcbX={x + lx} pcbY={y + ly} />
    </>
  )

export const Esp32S3 = centred(ESP32_S3_WROOM_1_N16R8, "0.9mm")
export const Attiny202 = centred(ATTINY202_SSN)
export const Tps3823 = centred(TPS3823_33DBVR, "0.65mm")
export const Tps54302 = centred(TPS54302DDCR, "0.65mm")
export const Tps2553 = centred(TPS2553DDBVR, "0.65mm")
export const And1 = centred(SN74LVC1G08, "0.65mm")
export const And2 = centred(SN74LVC2G08DCTR, "0.65mm")
export const Drv8870 = centred(DRV8870DDAR)
export const Ams1117 = centred(AMS1117_3_3)
export const Pfet12A = centred(AO4407A)
export const NfetFill = centred(AO3400A, "0.65mm")
export const NfetIso = centred(BSS138, "0.65mm")
export const Fuse4A = centred(A_0451004_MRL, "0.75mm")
export const Inductor10u = centred(MWSA0603S_100MT, "0.75mm")
export const Bulk470u = centred(RVT1E471M1010, "0.8mm")
export const Jumper2 = centred(PZ254V_11_02P, "0.7mm")
export const Tvs15V = centred(SMAJ15A, "0.7mm")
export const Zener15V = centred(BZT52C15, "0.65mm")
export const Diode = centred(A_1N4148W, "0.65mm")
export const Npn = centred(S8050_J3Y_RANGE_200_350_, "0.65mm")
export const Buzzer = centred(MLT_5020, "0.75mm")
export const UsbC = centred(TYPE_C_31_M_12, "0.8mm")
export const Usblc6 = centred(USBLC6_2SC6, "0.65mm")
export const Esd3v3 = centred(ESD9B3_3ST5G, "0.55mm")
export const Tact = centred(TS_1187A_B_A_B, "0.75mm")
export const LedBlue = centred(Blue_light_0603, "0.65mm")
export const LedAmber = centred(A_19_213_Y2C_CQ2R2L_3T_CY_, "0.65mm")
export const Term12V = centred(KF301_5_0_2P, "0.85mm")

const WAFER_BY_COUNT: Record<number, (props: any) => any> = {
  2: WAFER_XH2_54_2PZZ,
  3: WAFER_XH2_54_3PZZ,
  4: WAFER_XH2_54_4PZZ,
  5: WAFER_XH2_54_5PZZ,
  6: WAFER_XH2_54_6PZZ,
  7: WAFER_XH2_54_7PZZ,
  8: WAFER_XH2_54_8PZZ,
}

// Intrinsic mating-opening direction at rot=0 (+1 = +Y north, -1 = -Y south).
// Absorbed inside Jst so caller's `rot` is uniform across all pin counts:
// rot=0 -> opening faces +Y (north), 90 -> -X (west), 180 -> -Y (south), 270 -> +X (east).
const WAFER_OPEN: Record<number, number> = { 2: 1, 3: 1, 4: 1, 5: -1, 6: -1, 7: -1, 8: -1 }

export const Jst = ({
  name, x, y, count, labels, label, rot = 0, labelDx = 0, labelDy = 2.6,
}: {
  name: string; x: number; y: number; count: number; labels: string[]
  label: string; rot?: number; labelDx?: number; labelDy?: number
}) => {
  const Wafer = WAFER_BY_COUNT[count]
  if (!Wafer) throw new Error(`Unsupported JST pin count ${count}`)
  const wafRot = WAFER_OPEN[count]! > 0 ? ((rot % 360) + 360) % 360 : (((rot + 180) % 360) + 360) % 360
  const pinLabelObj = Object.fromEntries(labels.map((lbl, i) => [`pin${i + 1}`, lbl]))
  return (
    <>
      <Wafer name={name} pcbRotation={wafRot} pinLabels={pinLabelObj} {...at(x, y)} />
      <silkscreentext text={`${name} ${label}`} fontSize="0.8mm" anchorAlignment="center" pcbX={x + labelDx} pcbY={y + labelDy} />
    </>
  )
}
