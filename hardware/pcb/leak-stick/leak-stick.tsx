/**
 * Front-bay sump differential sealed-capacitive leak-stick PCBA (HSM-0589).
 *
 * A 2-layer 0.8 mm single-sided SMD sensor blade that drops vertically into
 * integral support-free PET-GF C-rails above the plain front-bottom sump
 * (world X 37.70..38.50 mm, Y 80.40..96.40 mm blade, Y 61.90..80.40 mm upper
 * connector tab, Z -3.90..+52.10 mm).
 *
 * Mechanical datum (board (bx, by, bz) → world (X, Y, Z)):
 *   - world X = 38.50 - bz  (FR4 occupies X 37.70..38.50; component face points -X west)
 *   - world Y = 88.40 - bx  (+bx runs fore toward smaller Y where the compressor curves away)
 *   - world Z = 24.10 + by  (+by runs straight up +Z)
 *
 * Sensing architecture — zero exposed metal in the sump:
 *   - Two matched dual-face interdigitated capacitive combs (C_sense at by -26.8..-17.0 /
 *     world Z -2.7..+7.1 mm; dry reference C_ref at by -11.8..-2.0 / world Z +12.3..+22.1 mm)
 *     are drawn purely as copper traces on F_Cu and B_Cu — 100% covered by factory soldermask
 *     (zero mask or paste openings) plus a brushed silicone conformal edge coat over the
 *     lower 30 mm.
 *   - One quad 2-input Schmitt-trigger NAND IC (U1, Nexperia 74HC132D, C5601) implements
 *     two mutually gated RC oscillators (zero injection locking) and an output combiner:
 *       * U1C (3A/3B → 3Y): inverts SEL (J4.IO23) to ~SEL.
 *       * U1A (1A=SEL, 1B=C_sense, 1Y=OSC_S, R1=300 kΩ): runs only when SEL = HIGH.
 *       * U1B (2A=~SEL, 2B=C_ref,   2Y=OSC_R, R2=200 kΩ): runs only when SEL = LOW.
 *       * U1D (4A=OSC_S, 4B=OSC_R → 4Y): buffers the active square wave through R3 (220 Ω)
 *         to J1.FREQ (J4.IO27 / ESP32 PCNT).
 *   - Deliberate 2:3 resistor ratio (R2/R1 = 200k/300k = 0.667 dry) verifies every wire on
 *     every cycle:
 *       * Healthy dry:      ratio f_sense/f_ref ≈ 0.67 (0.61..0.73)
 *       * Wet (any liquid): ratio < 0.55 (works on tap water, RO/DI water, and pH 3.2 syrup)
 *       * Open/short SEL:   R4 (100 kΩ pull-down) forces ratio ≈ 1.00 → SENSOR FAULT
 *       * Open cable / dead: f_ref = 0 Hz → SENSOR FAULT
 *       * Deep flood (both combs submerged): f_ref drops below dry floor → LEAK DETECTED
 *
 * Electrical & DFM:
 *   - 100% single-sided top SMD, zero via-in-pad (no POFV), Lead-Free HASL, 0.8 mm 2-layer
 *     FR4 (1 oz Cu), matte-black soldermask, white silkscreen.
 *   - Only 3 unique Extended parts (C5601 ×1, C7429673 ×1, C96512 ×2); all 7 passives are
 *     JLCPCB 0603 Basic parts → JLCPCB Economic PCBA.
 *   - Top-layer upper-zone GND pour (by >= +4.2 mm, same layer as all SMD pads → zero
 *     auto-stitched via-in-pad) shields the logic while leaving the lower comb window
 *     completely free of ground-plane capacitive loading; explicit bottom GND spines anchor
 *     J1.SH1/SH2 through the FR4.
 *   - 100% hand-authored pcbPath routing; on-board ESD9B3.3ST5G + 220 Ω protection on
 *     both IO23 and IO27, plus R6 (220 Ω) + C1 (100 nF) RC supply filter / short limiter.
 */
import {
  Ic74Hc132,
  JstXh4Ra,
  Esd3v3,
  Res300k,
  Res200k,
  Res100k,
  Res220,
  Cap100n,
} from "./parts"
import { frame, route, type PathPt, type Layer } from "../pcba/routing"
import { boardVersionParts } from "../pcba/board-version"
import type { AmpacityRule } from "../pcba/ampacity-audit"
import type { DecouplingRule } from "../pcba/cap-audit"

const ID = boardVersionParts(import.meta.dir)

const pt = (x: number, y: number): PathPt => ({ x, y })
// tscircuit requires wire@p on both sides of via@p: emit the via point followed by a
// coincident anchor point on the destination layer (matches routing.ts line 169).
const via = (x: number, y: number, toLayer: Layer): PathPt[] => [
  { x, y, via: true, toLayer },
  { x, y },
]

// Placed components — every element owns its coordinates; routing reads pads via frame().
const U1El = <Ic74Hc132 name="U1" x={0.5} y={13.5} rot={0} labelDx={-6.4} labelDy={0.4} />
const J1El = <JstXh4Ra name="J1" x={17.5} y={21.0} rot={180} />

const R1El = <Res300k name="R1" x={-1.8} y={6.6} rot={0} labelDx={0} labelDy={-1.55} />
const R2El = <Res200k name="R2" x={2.4} y={6.6} rot={0} labelDx={0} labelDy={-1.55} />
const C1El = <Cap100n name="C1" x={-3.3} y={20.2} rot={0} labelDx={0} labelDy={1.65} />
const R4El = <Res100k name="R4" x={2.8} y={19.8} rot={180} labelDx={0} labelDy={1.55} />
const R5El = <Res220 name="R5" x={6.8} y={18.8} rot={0} labelDx={0} labelDy={-1.55} />
const R3El = <Res220 name="R3" x={6.8} y={22.2} rot={0} labelDx={0} labelDy={-1.55} />
const R6El = <Res220 name="R6" x={6.8} y={25.4} rot={0} labelDx={0} labelDy={1.55} />

const D2El = <Esd3v3 name="D2" x={13.75} y={13.4} rot={0} labelDx={-2.0} labelDy={0.0} />
const D1El = <Esd3v3 name="D1" x={16.25} y={13.4} rot={0} labelDx={2.1} labelDy={-0.6} />

const U1f = frame(U1El)
const J1f = frame(J1El)
const R1f = frame(R1El)
const R2f = frame(R2El)
const C1f = frame(C1El)
const R4f = frame(R4El)
const R5f = frame(R5El)
const R3f = frame(R3El)
const R6f = frame(R6El)
const D1f = frame(D1El)
const D2f = frame(D2El)

// Continuous non-self-crossing 4-finger U-hairpin comb sweep on one copper layer.
// Each finger loops out from `spineX` to `tipX` at `y ± 0.22 mm`: with 0.45 mm trace width,
// each loop forms a 0.89 mm copper bar with 0.51 mm clearance to interleaved opposite-net bars.
function combSweep(
  spineX: number,
  tipX: number,
  fingerYs: number[],
  halfLoop = 0.22,
): PathPt[] {
  const out: PathPt[] = []
  for (const y of fingerYs) {
    out.push(pt(spineX, y + halfLoop))
    out.push(pt(tipX, y + halfLoop))
    out.push(pt(tipX, y - halfLoop))
    out.push(pt(spineX, y - halfLoop))
  }
  return out
}

// Matched dual-face electrode coordinates (bx ∈ [-4.8, +5.2], clear of PET-GF C-rails at ±6.9):
// C_sense (sump tip, world Z -2.7..+7.1 mm) and C_ref (upper dry ref, world Z +12.3..+22.1 mm).
const SENSE_DRIVEN_YS = [-18.4, -21.2, -24.0, -26.8]
const SENSE_GND_YS    = [-17.0, -19.8, -22.6, -25.4]
const REF_DRIVEN_YS   = [-3.4,  -6.2,  -9.0,  -11.8]
const REF_GND_YS      = [-2.0,  -4.8,  -7.6,  -10.4]

const DRIVEN_SPINE_X = -4.8
const DRIVEN_TIP_X   = 3.8
const GND_SPINE_X    = 5.2
const GND_TIP_X      = -3.4

export const ampacity: AmpacityRule[] = [
  { pin: "J1.V3V3", minWidthMm: 0.35, role: "3.3 V logic supply (< 1 mA normal, 15 mA max via R6)" },
  { pin: "J1.FREQ", minWidthMm: 0.25, role: "3.3 V CMOS frequency output to J4.IO27 (ESP32 PCNT)" },
  { pin: "J1.SEL",  minWidthMm: 0.25, role: "3.3 V CMOS mux select from J4.IO23" },
]

export const decoupling: DecouplingRule[] = [
  { cap: "C1", near: "U1", role: "U1 74HC132D local 3.3 V HF bypass", kind: "hf" },
]

export default () => (
  <board
    layers={2}
    thickness="0.8mm"
    schematicDisabled
    outline={[
      { x: -8.0, y: -28.0 },
      { x: 8.0, y: -28.0 },
      { x: 8.0, y: 8.5 },
      { x: 11.0, y: 11.5 },
      { x: 26.5, y: 11.5 },
      { x: 26.5, y: 28.0 },
      { x: -8.0, y: 28.0 },
    ]}
    minTraceWidth="0.25mm"
    minViaHoleDiameter="0.3mm"
    minViaPadDiameter="0.6mm"
    pcbStyle={{ silkscreenFontSize: "0.85mm", viaPadDiameter: "0.6mm", viaHoleDiameter: "0.3mm" }}
    autorouter={{ traceClearance: 0.25, viaMode: "through-hole", viaInPad: false, viaRingKeepout: false }}
  >
    {/* Active silicon, ESD clamps, passives, and 4-pin RA SMD JST-XH wafer. */}
    {U1El}
    {J1El}
    {R1El}
    {R2El}
    {C1El}
    {R4El}
    {R5El}
    {R3El}
    {R6El}
    {D1El}
    {D2El}

    {/* Three non-collinear global vision fiducials (1.0 mm copper / 2.0 mm mask opening). */}
    <fiducial name="FID1" padDiameter="1mm" pcbX={-6.2} pcbY={26.0} />
    <fiducial name="FID2" padDiameter="1mm" pcbX={24.8} pcbY={13.4} />
    <fiducial name="FID3" padDiameter="1mm" pcbX={-3.4} pcbY={3.2} />

    {/* Board identity and electrode zone silkscreen (clear of copper pads, vias, and fiducials). */}
    <silkscreentext text="TOP" fontSize="0.95mm" anchorAlignment="center" pcbX={0.2} pcbY={26.9} />
    <silkscreentext text="HOME SODA" fontSize="0.8mm" anchorAlignment="center" pcbX={-0.6} pcbY={24.8} />
    <silkscreentext text="LEAK STICK" fontSize="0.8mm" anchorAlignment="center" pcbX={-0.6} pcbY={23.5} />
    <silkscreentext text="REF" fontSize="0.85mm" anchorAlignment="center" pcbX={-0.4} pcbY={2.8} />
    <silkscreentext text="SENSE" fontSize="0.85mm" anchorAlignment="center" pcbX={0.0} pcbY={-13.5} />
    <silkscreentext text={ID.date} fontSize="0.72mm" anchorAlignment="center" pcbX={0.0} pcbY={-14.6} />
    {ID.rev && <silkscreentext text={ID.rev} fontSize="0.72mm" anchorAlignment="center" pcbX={0.0} pcbY={-15.6} />}

    {/* ── 1. SEALED DUAL-FACE INTERDIGITATED CAPACITIVE COMBS (ZERO MASK OPENINGS) ── */}

    {/* C_sense driven comb: R1.pin1 → down west riser (-6.4) → top 4-finger comb →
        tented via (-6.4, -27.02) → bottom 4-finger comb (aligned directly behind top) →
        tented via (-6.4, -15.2) → back to top → U1.pin2 (1B). */}
    <trace
      from="R1.pin1"
      to="U1.pin2"
      thickness="0.45mm"
      pcbPathRelativeTo="board"
      pcbPath={[
        "R1.pin1",
        pt(-6.4, R1f.pin("pin1").y),
        pt(-6.4, -18.18),
        ...combSweep(DRIVEN_SPINE_X, DRIVEN_TIP_X, SENSE_DRIVEN_YS),
        pt(-6.4, -27.02),
        ...via(-6.4, -27.02, "bottom"),
        ...combSweep(DRIVEN_SPINE_X, DRIVEN_TIP_X, [...SENSE_DRIVEN_YS].reverse()),
        pt(-6.4, -18.18),
        pt(-6.4, -15.2),
        ...via(-6.4, -15.2, "top"),
        pt(-6.4, 8.9),
        pt(U1f.pin("pin2").x, 8.9),
        "U1.pin2",
      ]}
    />

    {/* C_ref driven comb: R2.pin1 → top 4-finger comb → tented via (-4.8, -13.0) →
        bottom 4-finger comb (exact 1:1 geometry clone of C_sense) → tented via (-4.8, -0.4) →
        back to top → U1.pin5 (2B). */}
    <trace
      from="R2.pin1"
      to="U1.pin5"
      thickness="0.45mm"
      pcbPathRelativeTo="board"
      pcbPath={[
        "R2.pin1",
        pt(R2f.pin("pin1").x, 1.2),
        pt(DRIVEN_SPINE_X, 1.2),
        ...combSweep(DRIVEN_SPINE_X, DRIVEN_TIP_X, REF_DRIVEN_YS),
        pt(DRIVEN_SPINE_X, -13.0),
        ...via(DRIVEN_SPINE_X, -13.0, "bottom"),
        ...combSweep(DRIVEN_SPINE_X, DRIVEN_TIP_X, [...REF_DRIVEN_YS].reverse()),
        pt(DRIVEN_SPINE_X, -0.4),
        ...via(DRIVEN_SPINE_X, -0.4, "top"),
        pt(DRIVEN_SPINE_X, 1.2),
        pt(R2f.pin("pin1").x, 1.2),
        pt(R2f.pin("pin1").x, 8.9),
        pt(U1f.pin("pin5").x, 8.9),
        "U1.pin5",
      ]}
    />

    {/* Interleaved GND fingers for BOTH C_ref and C_sense on top + bottom layers,
        tied into U1.pin7 (GND) and anchored up to the upper-zone GND plane. */}
    <trace
      from="U1.pin7"
      to="D2.pin2"
      thickness="0.45mm"
      pcbPathRelativeTo="board"
      pcbPath={[
        "U1.pin7",
        pt(GND_SPINE_X, U1f.pin("pin7").y),
        pt(GND_SPINE_X, 0.4),
        ...combSweep(GND_SPINE_X, GND_TIP_X, REF_GND_YS),
        pt(GND_SPINE_X, -14.4),
        ...combSweep(GND_SPINE_X, GND_TIP_X, SENSE_GND_YS),
        pt(GND_SPINE_X, -26.8),
        ...via(GND_SPINE_X, -26.8, "bottom"),
        ...combSweep(GND_SPINE_X, GND_TIP_X, [...SENSE_GND_YS].reverse()),
        pt(GND_SPINE_X, -14.4),
        ...combSweep(GND_SPINE_X, GND_TIP_X, [...REF_GND_YS].reverse()),
        pt(GND_SPINE_X, 4.8),
        ...via(GND_SPINE_X, 4.8, "top"),
        pt(6.6, 4.8),
        pt(6.6, 10.6),
        pt(9.8, 12.2),
        pt(D2f.pin("pin2").x, 12.2),
        "D2.pin2",
      ]}
    />

    {/* ── 2. OSCILLATOR FEEDBACK & COMBINER LOGIC (100% HAND-ROUTED) ── */}

    {/* U1A (C_sense oscillator) feedback: U1.pin3 (1Y) → R1.pin2 */}
    <trace
      from="U1.pin3"
      to="R1.pin2"
      thickness="0.3mm"
      pcbPathRelativeTo="board"
      pcbPath={route("U1.pin3", { row: 8.1 }, { col: R1f.pin("pin2").x }, "R1.pin2")}
    />
    {/* U1A output → combiner U1D input 4A (pin12): straight vertical hop under U1 body */}
    <trace
      from="U1.pin3"
      to="U1.pin12"
      thickness="0.3mm"
      pcbPathRelativeTo="board"
      pcbPath={route("U1.pin3", "U1.pin12")}
    />

    {/* U1B (C_ref oscillator) feedback: U1.pin6 (2Y) → R2.pin2 */}
    <trace
      from="U1.pin6"
      to="R2.pin2"
      thickness="0.3mm"
      pcbPathRelativeTo="board"
      pcbPath={route("U1.pin6", { row: 8.1 }, { col: R2f.pin("pin2").x }, "R2.pin2")}
    />
    {/* U1B output (pin6) → combiner U1D input 4B (pin13) via bottom under U1 body */}
    <trace
      from="U1.pin6"
      to="U1.pin13"
      thickness="0.3mm"
      pcbPathRelativeTo="board"
      pcbPath={[
        "U1.pin6",
        pt(U1f.pin("pin6").x, 12.6),
        ...via(U1f.pin("pin6").x, 12.6, "bottom"),
        pt(U1f.pin("pin13").x, 12.6),
        pt(U1f.pin("pin13").x, 14.3),
        ...via(U1f.pin("pin13").x, 14.3, "top"),
        "U1.pin13",
      ]}
    />

    {/* U1C (SEL inverter) output 3Y (pin8) → U1B enable 2A (pin4) cleanly inside U1 */}
    <trace
      from="U1.pin8"
      to="U1.pin4"
      thickness="0.3mm"
      pcbPathRelativeTo="board"
      pcbPath={[
        "U1.pin8",
        pt(U1f.pin("pin8").x, 13.8),
        pt(U1f.pin("pin4").x, 13.8),
        "U1.pin4",
      ]}
    />

    {/* ── 3. SEL (J4.IO23) INPUT, ESD CLAMP, SERIES 220 Ω, PULL-DOWN & GATING ── */}

    <trace
      from="J1.SEL"
      to="D1.pin1"
      thickness="0.35mm"
      pcbPathRelativeTo="board"
      pcbPath={route("J1.SEL", { row: 14.6 }, { col: D1f.pin("pin1").x }, "D1.pin1")}
    />
    <trace
      from="J1.SEL"
      to="R5.pin2"
      thickness="0.35mm"
      pcbPathRelativeTo="board"
      pcbPath={[
        "J1.SEL",
        pt(J1f.pin("SEL").x, 14.6),
        ...via(J1f.pin("SEL").x, 14.6, "bottom"),
        pt(11.6, 14.6),
        pt(11.6, R5f.pin("pin2").y),
        pt(8.6, R5f.pin("pin2").y),
        ...via(8.6, R5f.pin("pin2").y, "top"),
        "R5.pin2",
      ]}
    />
    <trace
      from="R5.pin1"
      to="U1.pin9"
      thickness="0.3mm"
      pcbPathRelativeTo="board"
      pcbPath={[
        "R5.pin1",
        pt(R5f.pin("pin1").x, 18.2),
        pt(U1f.pin("pin9").x, 18.2),
        "U1.pin9",
      ]}
    />
    <trace
      from="U1.pin9"
      to="U1.pin10"
      thickness="0.3mm"
      pcbPathRelativeTo="board"
      pcbPath={route("U1.pin9", { row: 18.2 }, { col: U1f.pin("pin10").x }, "U1.pin10")}
    />
    <trace
      from="U1.pin10"
      to="R4.pin1"
      thickness="0.3mm"
      pcbPathRelativeTo="board"
      pcbPath={[
        "U1.pin10",
        pt(U1f.pin("pin10").x, 18.2),
        pt(R4f.pin("pin1").x, 18.2),
        "R4.pin1",
      ]}
    />
    <trace
      from="U1.pin10"
      to="U1.pin1"
      thickness="0.3mm"
      pcbPathRelativeTo="board"
      pcbPath={[
        "U1.pin10",
        pt(U1f.pin("pin10").x, 18.2),
        ...via(U1f.pin("pin10").x, 18.2, "bottom"),
        pt(-5.2, 18.2),
        pt(-5.2, 10.8),
        ...via(-5.2, 10.8, "top"),
        "U1.pin1",
      ]}
    />

    {/* ── 4. FREQ (J4.IO27) COMBINER OUTPUT, SERIES 220 Ω & ESD CLAMP ── */}

    <trace
      from="U1.pin11"
      to="R3.pin1"
      thickness="0.3mm"
      pcbPathRelativeTo="board"
      pcbPath={route("U1.pin11", { row: 22.2 }, "R3.pin1")}
    />
    <trace
      from="R3.pin2"
      to="J1.FREQ"
      thickness="0.35mm"
      pcbPathRelativeTo="board"
      pcbPath={[
        "R3.pin2",
        pt(10.4, R3f.pin("pin2").y),
        pt(10.4, 15.0),
        pt(J1f.pin("FREQ").x, 15.0),
        "J1.FREQ",
      ]}
    />
    <trace
      from="J1.FREQ"
      to="D2.pin1"
      thickness="0.35mm"
      pcbPathRelativeTo="board"
      pcbPath={route("J1.FREQ", { row: 14.6 }, { col: D2f.pin("pin1").x }, "D2.pin1")}
    />

    {/* ── 5. 3.3 V SUPPLY FILTER (J1.V3V3 → R6 220 Ω → C1 100 nF → U1.VCC) ── */}

    <trace
      from="J1.V3V3"
      to="R6.pin2"
      thickness="0.4mm"
      pcbPathRelativeTo="board"
      pcbPath={[
        "J1.V3V3",
        pt(J1f.pin("V3V3").x, 14.5),
        ...via(J1f.pin("V3V3").x, 14.5, "bottom"),
        pt(J1f.pin("V3V3").x, 21.2),
        pt(8.6, 21.2),
        pt(8.6, R6f.pin("pin2").y),
        ...via(8.6, R6f.pin("pin2").y, "top"),
        "R6.pin2",
      ]}
    />
    <trace
      from="R6.pin1"
      to="C1.pin1"
      thickness="0.4mm"
      pcbPathRelativeTo="board"
      pcbPath={[
        "R6.pin1",
        pt(R6f.pin("pin1").x, 26.2),
        pt(-4.6, 26.2),
        pt(-4.6, 22.6),
        pt(C1f.pin("pin1").x, 22.6),
        "C1.pin1",
      ]}
    />
    <trace
      from="C1.pin1"
      to="U1.pin14"
      thickness="0.4mm"
      pcbPathRelativeTo="board"
      pcbPath={route("C1.pin1", { row: 18.0 }, { col: U1f.pin("pin14").x }, "U1.pin14")}
    />

    {/* ── 6. GROUND NETWORK & J1 MECHANICAL ANCHOR STITCHING (ZERO VIA-IN-PAD) ── */}

    <trace from=".U1 > .pin7" to="net.GND" />
    <trace from=".C1 > .pin2" to="net.GND" />
    <trace from=".R4 > .pin2" to="net.GND" />
    <trace from=".D1 > .pin2" to="net.GND" />
    <trace from=".D2 > .pin2" to="net.GND" />
    <trace from=".J1 > .GND" to="net.GND" />
    <trace from=".J1 > .SH1" to="net.GND" />
    <trace from=".J1 > .SH2" to="net.GND" />

    {/* Explicit GND return spine anchoring J1.SH1, J1.SH2, J1.GND, D1/D2, C1, and R4 through FR4. */}
    <trace
      from="J1.SH1"
      to="J1.SH2"
      thickness="0.7mm"
      pcbPathRelativeTo="board"
      pcbPath={[
        "J1.SH1",
        pt(24.23, 27.1),
        ...via(24.23, 27.1, "bottom"),
        pt(10.77, 27.1),
        ...via(10.77, 27.1, "top"),
        "J1.SH2",
      ]}
    />
    <trace
      from="J1.GND"
      to="J1.SH1"
      thickness="0.7mm"
      pcbPathRelativeTo="board"
      pcbPath={route("J1.GND", { col: 24.23 }, "J1.SH1")}
    />
    <trace
      from="J1.GND"
      to="D1.pin2"
      thickness="0.5mm"
      pcbPathRelativeTo="board"
      pcbPath={route("J1.GND", { row: 13.4 }, "D1.pin2")}
    />
    <trace
      from="D1.pin2"
      to="D2.pin2"
      thickness="0.5mm"
      pcbPathRelativeTo="board"
      pcbPath={route("D1.pin2", { row: 12.2 }, { col: D2f.pin("pin2").x }, "D2.pin2")}
    />
    <trace
      from="C1.pin2"
      to="R4.pin2"
      thickness="0.45mm"
      pcbPathRelativeTo="board"
      pcbPath={[
        "C1.pin2",
        pt(-1.3, 20.2),
        ...via(-1.3, 20.2, "bottom"),
        pt(1.35, 20.2),
        pt(1.35, R4f.pin("pin2").y),
        ...via(1.35, R4f.pin("pin2").y, "top"),
        "R4.pin2",
      ]}
    />

    {/* Top-layer upper-zone GND pour ONLY (y >= +19.0 on left, y >= +12.0 on connector tab):
        stays clear of U1's interior and the high-Z R1/R2 comb zone (zero floating copper
        islands) while bathing J1, D1/D2, R4, and C1 in one connected ground sheet with zero
        auto-stitched via-in-pad. */}
    <copperpour
      name="GNDTOP"
      layer="top"
      connectsTo="net.GND"
      clearance="0.35mm"
      outline={[
        { x: -7.5, y: 17.6 },
        { x: 10.8, y: 17.6 },
        { x: 10.8, y: 12.0 },
        { x: 26.0, y: 12.0 },
        { x: 26.0, y: 27.5 },
        { x: -7.5, y: 27.5 },
      ]}
    />
  </board>
)
