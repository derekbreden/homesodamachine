/**
 * parts.tsx — Component wrappers for companion-subpanel (2-layer Economic PCBA,
 * pure top-side SMT, Lead-Free HASL, zero via-in-pad).
 *
 * Combines 6 mouse-bitten breakouts onto one JLCPCB Economic PCBA panel:
 *   - companion-tray-scale  (NAU7802SGI C2614351 + 2× 4P RA SMD JST-XH + ESD)
 *   - companion-optics-ring (VL53L5CX C3178303 + VEML7700 C1850416 + MSM261S4030H0R
 *                            C2840615 + 6× OSRAM 2835 4000K CRI-90 C5210950)
 *   - companion-bay-temp    (LM75AD-118 C7963 @ 0x48)
 *   - 3× Hall sensor tabs   (DRV5032FADBZR C140921 — Bay A, Bay B, Tray Detect)
 */
import { NAU7802SGI } from "./imports/NAU7802SGI"
import { VL53L5CXV0GC_1 } from "./imports/VL53L5CXV0GC_1"
import { VEML7700_TT } from "./imports/VEML7700_TT"
import { MSM261S4030H0R } from "./imports/MSM261S4030H0R"
import { LM75AD_118 } from "./imports/LM75AD_118"
import { DRV5032FADBZR } from "./imports/DRV5032FADBZR"
import { GW_JTLMS1_EM_GWH4_XX55_1 } from "./imports/GW_JTLMS1_EM_GWH4_XX55_1"
import { ESD9B3_3ST5G } from "./imports/ESD9B3_3ST5G"
import { ZX_XH2_54_2PWT } from "./imports/ZX_XH2_54_2PWT"
import { ZX_XH2_54_3PWT } from "./imports/ZX_XH2_54_3PWT"
import { ZX_XH2_54_4PWT } from "./imports/ZX_XH2_54_4PWT"
import { ZX_XH2_54_8PWT } from "./imports/ZX_XH2_54_8PWT"
import { CC0603KRX7R9BB104 } from "./imports/CC0603KRX7R9BB104"
import { CL10A105KB8NNNC } from "./imports/CL10A105KB8NNNC"
import { A_0603WAF1000T5E } from "./imports/A_0603WAF1000T5E"
import { A_0603WAF1002T5E } from "./imports/A_0603WAF1002T5E"

export const at = (px: number, py: number) => ({ pcbX: px, pcbY: py, schX: px / 5, schY: py / 5 })

type PartProps = {
  name: string; x: number; y: number; rot?: number; lx?: number; ly?: number
  pinLabels?: Record<string, any>
}

const wrap = (Part: (p: any) => any, fontSize = "0.75mm") =>
  ({ name, x, y, rot = 0, lx = 0, ly = 0, pinLabels }: PartProps) => (
    <>
      <Part name={name} pcbRotation={rot} {...(pinLabels ? { pinLabels } : {})} {...at(x, y)} />
      <silkscreentext text={name} fontSize={fontSize} anchorAlignment="center" pcbX={x + lx} pcbY={y + ly} />
    </>
  )

export const Nau7802 = wrap(NAU7802SGI, "0.8mm")
export const Vl53l5cx = wrap(VL53L5CXV0GC_1, "0.75mm")
export const Veml7700 = wrap(VEML7700_TT, "0.7mm")
export const Msm261 = wrap(MSM261S4030H0R, "0.7mm")
export const Lm75a = wrap(LM75AD_118, "0.8mm")
export const Drv5032 = wrap(DRV5032FADBZR, "0.65mm")
export const Led2835 = wrap(GW_JTLMS1_EM_GWH4_XX55_1, "0.7mm")
export const Esd3v3 = wrap(ESD9B3_3ST5G, "0.6mm")

export const Cap100n = wrap(CC0603KRX7R9BB104, "0.65mm")
export const Cap1u = wrap(CL10A105KB8NNNC, "0.65mm")
export const Res100 = wrap(A_0603WAF1000T5E, "0.65mm")
export const Res10k = wrap(A_0603WAF1002T5E, "0.65mm")

export const Jst2Smd = ({ name, x, y, rot = 0, labels, lx = 0, ly = 0 }: PartProps & { labels: [string, string] }) => (
  <>
    <ZX_XH2_54_2PWT
      name={name}
      pcbRotation={rot}
      pinLabels={{ pin1: labels[0], pin2: labels[1], pin3: "SH1", pin4: "SH2" }}
      {...at(x, y)}
    />
    <silkscreentext text={name} fontSize="0.8mm" anchorAlignment="center" pcbX={x + lx} pcbY={y + ly} />
  </>
)

export const Jst3Smd = ({ name, x, y, rot = 0, labels, lx = 0, ly = 0 }: PartProps & { labels: [string, string, string] }) => (
  <>
    <ZX_XH2_54_3PWT
      name={name}
      pcbRotation={rot}
      pinLabels={{ pin1: labels[0], pin2: labels[1], pin3: labels[2], pin4: "SH1", pin5: "SH2" }}
      {...at(x, y)}
    />
    <silkscreentext text={name} fontSize="0.8mm" anchorAlignment="center" pcbX={x + lx} pcbY={y + ly} />
  </>
)

export const Jst4Smd = ({ name, x, y, rot = 0, labels, lx = 0, ly = 0 }: PartProps & { labels: [string, string, string, string] }) => (
  <>
    <ZX_XH2_54_4PWT
      name={name}
      pcbRotation={rot}
      pinLabels={{ pin1: labels[0], pin2: labels[1], pin3: labels[2], pin4: labels[3], pin5: "SH1", pin6: "SH2" }}
      {...at(x, y)}
    />
    <silkscreentext text={name} fontSize="0.8mm" anchorAlignment="center" pcbX={x + lx} pcbY={y + ly} />
  </>
)

export const Jst8Smd = ({ name, x, y, rot = 0, labels, lx = 0, ly = 0 }: PartProps & { labels: [string, string, string, string, string, string, string, string] }) => (
  <>
    <ZX_XH2_54_8PWT
      name={name}
      pcbRotation={rot}
      pinLabels={{
        pin1: labels[0], pin2: labels[1], pin3: labels[2], pin4: labels[3],
        pin5: labels[4], pin6: labels[5], pin7: labels[6], pin8: labels[7],
        pin9: "SH1", pin10: "SH2",
      }}
      {...at(x, y)}
    />
    <silkscreentext text={name} fontSize="0.8mm" anchorAlignment="center" pcbX={x + lx} pcbY={y + ly} />
  </>
)
