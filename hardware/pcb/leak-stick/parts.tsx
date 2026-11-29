/**
 * Component wrappers for the front-bay sump leak-stick PCBA (HSM-0589).
 *
 * Every footprint is imported verbatim with `tsci import <LCSC#>` (see imports/)
 * so pad dimensions, courtyards, 3D STEP/OBJ models, and JLCPCB CPL rotations
 * match JLCPCB's library convention. Auto `{NAME}` silk is stripped from the
 * imports and drawn upright here clear of copper, pads, and vias.
 */
import { A_74HC132D_653 } from "./imports/A_74HC132D_653"
import { ZX_XH2_54_4PWT } from "./imports/ZX_XH2_54_4PWT"
import { ESD9B3_3ST5G } from "./imports/ESD9B3_3ST5G"
import { A_0603WAF3003T5E } from "./imports/A_0603WAF3003T5E"
import { A_0603WAF2003T5E } from "./imports/A_0603WAF2003T5E"
import { A_0603WAF1003T5E } from "./imports/A_0603WAF1003T5E"
import { A_0603WAF2200T5E } from "./imports/A_0603WAF2200T5E"
import { CC0603KRX7R9BB104 } from "./imports/CC0603KRX7R9BB104"

export const at = (px: number, py: number) => ({ pcbX: px, pcbY: py, schX: px / 4, schY: py / 4 })

/**
 * Nexperia 74HC132D,653 (LCSC C5601) quad 2-input Schmitt-trigger NAND gate,
 * SO-14 (8.60 × 6.01 × 2.00 mm OBJ). Operating supply 2.0–6.0 V, −40..+125 °C.
 * Drop-in same-footprint second source: TI SN74HC132DR (C350560) and onsemi MM74HC132MX (C232781).
 */
export const Ic74Hc132 = ({
  name, x, y, rot = 0, labelDx = 0, labelDy = 0,
}: {
  name: string; x: number; y: number; rot?: number; labelDx?: number; labelDy?: number
}) => (
  <>
    <A_74HC132D_653 name={name} pcbRotation={rot} {...at(x, y)} />
    <silkscreentext text={name} fontSize="0.95mm" anchorAlignment="center" pcbX={x + labelDx} pcbY={y + labelDy} />
  </>
)

/**
 * Megastar ZX-XH2.54-4PWT (LCSC C7429673) right-angle SMD 4-pin JST-XH wafer
 * with dual SMD mechanical hold-down tabs (pin5/pin6). Verified from EasyEDA
 * 3D OBJ: 15.00 × 10.50 × 6.20 mm; at native rot 0 the mating opening faces −Y
 * and solder tails sit at +Y. Seated at pcbRotation={180} so the mating mouth
 * faces +Y (straight up toward +Z in the appliance) and the pin row reads
 * west→east (aft→fore in world): pin4 FREQ, pin3 SEL, pin2 3V3, pin1 GND.
 * Drop-in second source: XUNPU XH2.54-4PWT (C52037460).
 */
const j1PinLabels = {
  pin1: "GND",
  pin2: "V3V3",
  pin3: "SEL",
  pin4: "FREQ",
  pin5: "SH1",
  pin6: "SH2",
} as const

export const JstXh4Ra = ({
  name, x, y, rot = 180,
}: {
  name: string; x: number; y: number; rot?: number
}) => (
  <>
    <ZX_XH2_54_4PWT name={name} pinLabels={j1PinLabels} pcbRotation={rot} {...at(x, y)} />
    <silkscreentext text={name} fontSize="0.95mm" anchorAlignment="center" pcbX={x - 5.8} pcbY={y - 3.6} />
    <silkscreentext text="F" fontSize="0.8mm" anchorAlignment="center" pcbX={x - 3.75} pcbY={y + 6.4} />
    <silkscreentext text="S" fontSize="0.8mm" anchorAlignment="center" pcbX={x - 1.25} pcbY={y + 6.4} />
    <silkscreentext text="3V" fontSize="0.8mm" anchorAlignment="center" pcbX={x + 1.25} pcbY={y + 6.4} />
    <silkscreentext text="G" fontSize="0.8mm" anchorAlignment="center" pcbX={x + 3.75} pcbY={y + 6.4} />
  </>
)

/**
 * onsemi ESD9B3.3ST5G (LCSC C96512) bidirectional 3.3 V low-capacitance TVS diode,
 * SOD-923 (1.00 × 0.60 × 0.42 mm). Same part used on main board pcba.tsx.
 */
export const Esd3v3 = ({
  name, x, y, rot = 0, labelDx = 0, labelDy = -1.3,
}: {
  name: string; x: number; y: number; rot?: number; labelDx?: number; labelDy?: number
}) => (
  <>
    <ESD9B3_3ST5G name={name} pcbRotation={rot} {...at(x, y)} />
    <silkscreentext text={name} fontSize="0.8mm" anchorAlignment="center" pcbX={x + labelDx} pcbY={y + labelDy} />
  </>
)

type PassiveProps = {
  name: string; x: number; y: number; rot?: number; labelDx?: number; labelDy?: number
}

export const Res300k = ({ name, x, y, rot = 0, labelDx = 0, labelDy = -1.55 }: PassiveProps) => (
  <>
    <A_0603WAF3003T5E name={name} pcbRotation={rot} {...at(x, y)} />
    <silkscreentext text={name} fontSize="0.8mm" anchorAlignment="center" pcbX={x + labelDx} pcbY={y + labelDy} />
  </>
)

export const Res200k = ({ name, x, y, rot = 0, labelDx = 0, labelDy = -1.55 }: PassiveProps) => (
  <>
    <A_0603WAF2003T5E name={name} pcbRotation={rot} {...at(x, y)} />
    <silkscreentext text={name} fontSize="0.8mm" anchorAlignment="center" pcbX={x + labelDx} pcbY={y + labelDy} />
  </>
)

export const Res100k = ({ name, x, y, rot = 0, labelDx = 0, labelDy = 1.55 }: PassiveProps) => (
  <>
    <A_0603WAF1003T5E name={name} pcbRotation={rot} {...at(x, y)} />
    <silkscreentext text={name} fontSize="0.8mm" anchorAlignment="center" pcbX={x + labelDx} pcbY={y + labelDy} />
  </>
)

export const Res220 = ({ name, x, y, rot = 0, labelDx = 0, labelDy = 1.55 }: PassiveProps) => (
  <>
    <A_0603WAF2200T5E name={name} pcbRotation={rot} {...at(x, y)} />
    <silkscreentext text={name} fontSize="0.8mm" anchorAlignment="center" pcbX={x + labelDx} pcbY={y + labelDy} />
  </>
)

export const Cap100n = ({ name, x, y, rot = 0, labelDx = 0, labelDy = 1.6 }: PassiveProps) => (
  <>
    <CC0603KRX7R9BB104 name={name} pcbRotation={rot} {...at(x, y)} />
    <silkscreentext text={name} fontSize="0.8mm" anchorAlignment="center" pcbX={x + labelDx} pcbY={y + labelDy} />
  </>
)
