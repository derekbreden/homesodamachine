/**
 * Component wrappers for the reservoir reed-stick PCBA.
 *
 * Every footprint is imported verbatim with `tsci import <LCSC#>` (see imports/)
 * so pad dimensions, courtyards, 3D STEP/OBJ models, and JLCPCB CPL rotations
 * match JLCPCB's library convention. Auto `{NAME}` silk is stripped from the
 * imports and drawn upright here clear of copper and pads.
 */
import { A_59170_1_S_00_D } from "./imports/A_59170_1_S_00_D"
import { ZX_XH2_54_5PWT } from "./imports/ZX_XH2_54_5PWT"

export const at = (px: number, py: number) => ({ pcbX: px, pcbY: py, schX: px / 4, schY: py / 4 })

/**
 * Littelfuse 59170-1-S-00-D (LCSC C315909) overmolded SPST-NO SMD reed switch,
 * 10–15 AT sensitivity. Symmetric 2-pin non-polarized gull-wing package
 * (11.43 × 2.29 × 2.29 mm body, 16.25 mm tip-to-tip, 2.417 mm height).
 * Seated at pcbRotation={90} so the glass axis runs strictly vertical (along +Y,
 * parallel to the reservoir float rod and axially magnetized RC62 ring).
 * At rot 90: pin1 sits south (y − 7.80), pin2 sits north (y + 7.80).
 */
export const Reed59170 = ({
  name, x, y, rot = 90, labelX = 4.2,
}: {
  name: string; x: number; y: number; rot?: number; labelX?: number
}) => (
  <>
    <A_59170_1_S_00_D name={name} pcbRotation={rot} {...at(x, y)} />
    <silkscreentext text={name} fontSize="1.0mm" anchorAlignment="center" pcbX={x + labelX} pcbY={y} />
  </>
)

/**
 * Megastar ZX-XH2.54-5PWT (LCSC C7429674) right-angle SMD 5-pin JST-XH wafer
 * with dual SMD mechanical hold-down tabs (pin6/pin7). Verified from EasyEDA
 * 3D OBJ: 17.50 × 10.50 × 6.20 mm; at native rot 0 the mating opening faces −Y
 * and solder tails sit at +Y. Seated at pcbRotation={180} so the mating mouth
 * faces +Y (straight up toward the reservoir top exit) and the pin row reads
 * west→east: R1 (pin5), R2 (pin4), R3 (pin3), R4 (pin2), GND (pin1).
 * Drop-in same-footprint second sources: XUNPU C3029479, SHOU HAN C2681547.
 */
const j1PinLabels = {
  pin1: "GND",
  pin2: "R4",
  pin3: "R3",
  pin4: "R2",
  pin5: "R1",
  pin6: "SH1",
  pin7: "SH2",
} as const

export const JstXh5Ra = ({
  name, x, y, rot = 180,
}: {
  name: string; x: number; y: number; rot?: number
}) => (
  <>
    <ZX_XH2_54_5PWT name={name} pinLabels={j1PinLabels} pcbRotation={rot} {...at(x, y)} />
    <silkscreentext text={name} fontSize="1.0mm" anchorAlignment="center" pcbX={x - 7.5} pcbY={y + 10.5} />
    <silkscreentext text="R1" fontSize="0.85mm" anchorAlignment="center" pcbX={x - 5.0} pcbY={y + 14.5} />
    <silkscreentext text="R2" fontSize="0.85mm" anchorAlignment="center" pcbX={x - 2.5} pcbY={y + 14.5} />
    <silkscreentext text="R3" fontSize="0.85mm" anchorAlignment="center" pcbX={x} pcbY={y + 14.5} />
    <silkscreentext text="R4" fontSize="0.85mm" anchorAlignment="center" pcbX={x + 2.5} pcbY={y + 14.5} />
    <silkscreentext text="G" fontSize="0.85mm" anchorAlignment="center" pcbX={x + 5.0} pcbY={y + 14.5} />
  </>
)
