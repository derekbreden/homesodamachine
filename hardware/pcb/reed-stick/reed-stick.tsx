/**
 * Flavor reservoir level-sensing reed stick — full single-sided SMD PCBA.
 *
 * One identical 20.0 × 187.0 × 0.8 mm 2-layer green FR4 strip serves BOTH
 * Reservoir A (+X wall) and Reservoir B (−X wall, rotated 180° around Z so the
 * component face still points outward and the mating mouth still points +Z up).
 *
 * Mechanical datum (shell Z = board y + 106.70 mm):
 *   - Board spans shell Z = 13.20..200.20 mm (clears cup floor at 2.25 mm and
 *     terminates 1.95 mm below the cup rim at 202.15 mm, completely clear of
 *     the gasket and removable reservoir cap).
 *   - S1..S4 sit on the centerline x = 0 (shell Y = +32.50 mm, directly opposite
 *     the float guide rod) at 54.0 mm pitch:
 *       S1: y = -81.0 mm (shell Z =  25.70 mm, appliance Z =  45.70 mm)
 *       S2: y = -27.0 mm (shell Z =  79.70 mm, appliance Z =  99.70 mm)
 *       S3: y = +27.0 mm (shell Z = 133.70 mm, appliance Z = 153.70 mm)
 *       S4: y = +81.0 mm (shell Z = 187.70 mm, appliance Z = 207.70 mm)
 *   - J1 (right-angle SMD 5-pin JST-XH, C7429674, 6.20 mm tall) sits at y = +44.0 mm
 *     (shell Z = 150.70 mm) with its mating opening facing +Y (up), leaving 22.4 mm
 *     of unobstructed insertion room below S4 and 44 mm below Reservoir B's inward
 *     potting boss while clearing the boss by 0.62 mm on vertical drop-in.
 *
 * Electrical & DFM:
 *   - 100% single-sided top-side SMD, zero via-in-pad (no POFV surcharge), Lead-Free
 *     HASL, 2-layer 0.8 mm FR4 (1 oz Cu), green solder mask (required for JLCPCB
 *     Economic PCBA), white silkscreen.
 *   - Only 2 unique Extended parts (C315909 ×4, C7429674 ×1) → JLCPCB Economic PCBA.
 *   - Balanced top + bottom GND copper pours stitched with regular 0.6/0.3 mm through
 *     vias (clear of all SMD pads) prevent reflow bow on the 0.8 × 187 mm strip and
 *     mechanically anchor J1's SMD hold-down tabs (SH1/SH2) through the FR4.
 *   - 100% hand-routed pcbPath traces (0.35 mm signals, 0.50 mm GND ties); monotonic
 *     pinout [1:GND, 2:R4, 3:R3, 4:R2, 5:R1] mates uncrossed to both J6 and J7.
 */
import { Reed59170, JstXh5Ra } from "./parts"
import { frame, route } from "../pcba/routing"
import { boardVersionParts } from "../pcba/board-version"
import type { AmpacityRule } from "../pcba/ampacity-audit"

const ID = boardVersionParts(import.meta.dir)

// Every placed element owns its coordinates; routing frames read pad geometry directly from them.
const S1El = <Reed59170 name="S1" x={0} y={-81.0} rot={90} />
const S2El = <Reed59170 name="S2" x={0} y={-27.0} rot={90} />
const S3El = <Reed59170 name="S3" x={0} y={27.0} rot={90} />
const S4El = <Reed59170 name="S4" x={0} y={81.0} rot={90} />
const J1El = <JstXh5Ra name="J1" x={0} y={44.0} rot={180} />

const S1f = frame(S1El)
const S2f = frame(S2El)
const S3f = frame(S3El)
const S4f = frame(S4El)
const J1f = frame(J1El)

// Signal traces carry ~33 uA (MCP23017 100k pull-up at 3.3 V) but are drawn at 0.35 mm for
// ruggedness against etch variation and thermal/foam stress.
export const ampacity: AmpacityRule[] = [
  { pin: "J1.R1", minWidthMm: 0.3, role: "Reservoir reed S1 sense (MCP23017 3.3V pull-up)" },
  { pin: "J1.R2", minWidthMm: 0.3, role: "Reservoir reed S2 sense (MCP23017 3.3V pull-up)" },
  { pin: "J1.R3", minWidthMm: 0.3, role: "Reservoir reed S3 sense (MCP23017 3.3V pull-up)" },
  { pin: "J1.R4", minWidthMm: 0.3, role: "Reservoir reed S4 sense (MCP23017 3.3V pull-up)" },
]

export default () => (
  <board
    layers={2}
    thickness="0.8mm"
    schematicDisabled
    outline={[
      { x: -10.0, y: -93.5 },
      { x: 10.0, y: -93.5 },
      { x: 10.0, y: 93.5 },
      { x: -10.0, y: 93.5 },
    ]}
    minTraceWidth="0.3mm"
    minViaHoleDiameter="0.3mm"
    minViaPadDiameter="0.6mm"
    pcbStyle={{ silkscreenFontSize: "0.9mm", viaPadDiameter: "0.6mm", viaHoleDiameter: "0.3mm" }}
    autorouter={{ traceClearance: 0.25, viaMode: "through-hole", viaInPad: false, viaRingKeepout: false }}
  >
    {/* Four overmolded 10–15 AT SMD reed switches on the float rod axis (54 mm pitch). */}
    {S1El}
    {S2El}
    {S3El}
    {S4El}

    {/* Right-angle SMD 5-pin JST-XH header (opening +Y up, 22 mm insertion clearance to S4). */}
    {J1El}

    {/* Global vision fiducials (three non-collinear 1 mm copper dots, 2 mm mask openings). */}
    <fiducial name="FID1" padDiameter="1mm" pcbX={7.2} pcbY={-88.0} />
    <fiducial name="FID2" padDiameter="1mm" pcbX={7.2} pcbY={88.0} />
    <fiducial name="FID3" padDiameter="1mm" pcbX={-7.2} pcbY={-88.0} />

    {/* Orientation & board identity silkscreen (clear of all copper pads, vias, and fiducials). */}
    <silkscreentext text="TOP" fontSize="1.1mm" anchorAlignment="center" pcbX={0} pcbY={91.8} />
    <silkscreentext text="HOME SODA" fontSize="1.0mm" anchorAlignment="center" pcbX={3.4} pcbY={6.5} />
    <silkscreentext text="MACHINE" fontSize="1.0mm" anchorAlignment="center" pcbX={3.4} pcbY={4.0} />
    <silkscreentext text="REED STICK" fontSize="1.0mm" anchorAlignment="center" pcbX={3.4} pcbY={0.5} />
    <silkscreentext text={ID.date} fontSize="0.85mm" anchorAlignment="center" pcbX={3.4} pcbY={-3.5} />
    {ID.rev && <silkscreentext text={ID.rev} fontSize="0.85mm" anchorAlignment="center" pcbX={3.4} pcbY={-5.8} />}

    {/* Signal routing — 100% hand-authored top-layer 0.35 mm traces, zero crossovers. */}
    <trace
      from="S1.pin2"
      to="J1.R1"
      thickness="0.35mm"
      pcbPathRelativeTo="board"
      pcbPath={route("S1.pin2", { col: J1f.pin("R1").x }, "J1.R1")}
    />
    <trace
      from="S2.pin2"
      to="J1.R2"
      thickness="0.35mm"
      pcbPathRelativeTo="board"
      pcbPath={route("S2.pin2", { col: J1f.pin("R2").x }, "J1.R2")}
    />
    <trace
      from="S3.pin2"
      to="J1.R3"
      thickness="0.35mm"
      pcbPathRelativeTo="board"
      pcbPath={route("S3.pin2", "J1.R3")}
    />
    <trace
      from="S4.pin1"
      to="J1.R4"
      thickness="0.35mm"
      pcbPathRelativeTo="board"
      pcbPath={route("S4.pin1", { col: J1f.pin("R4").x }, "J1.R4")}
    />

    {/* Ground network — top GND pour plus explicit bottom-layer GND spines stitched with
        regular 0.5/0.3 mm through-vias (all clear of SMD pads, ZERO via-in-pad → no POFV
        needed, standard Economic PCBA + Lead-Free HASL). The wide bottom spines also balance
        copper across the 0.8 × 187 mm strip, and the SH1/SH2 vias anchor J1's SMD hold-down
        tabs through the FR4 against plug-insertion peel forces. */}
    <trace from=".S1 > .pin1" to="net.GND" />
    <trace from=".S2 > .pin1" to="net.GND" />
    <trace from=".S3 > .pin1" to="net.GND" />
    <trace from=".S4 > .pin2" to="net.GND" />
    <trace from=".J1 > .GND" to="net.GND" />
    <trace from=".J1 > .SH1" to="net.GND" />
    <trace from=".J1 > .SH2" to="net.GND" />

    <trace
      from="J1.SH1"
      to="J1.SH2"
      thickness="0.8mm"
      pcbPathRelativeTo="board"
      pcbPath={route("J1.SH1", { row: 50.8 }, { via: "bottom" }, { col: J1f.pin("SH2").x }, { via: "top" }, "J1.SH2")}
    />
    <trace
      from="J1.SH1"
      to="S1.pin1"
      thickness="0.8mm"
      pcbPathRelativeTo="board"
      pcbPath={route(
        "J1.SH1",
        { row: 52.8 },
        { via: "bottom" },
        { col: -7.6 },
        { row: -84.0 },
        { col: -3.2 },
        { row: S1f.pin("pin1").y },
        { via: "top" },
        "S1.pin1",
      )}
    />
    <trace
      from="J1.GND"
      to="S4.pin2"
      thickness="0.8mm"
      pcbPathRelativeTo="board"
      pcbPath={route(
        "J1.GND",
        { col: 6.8 },
        { via: "bottom" },
        { row: 84.0 },
        { col: 3.2 },
        { row: S4f.pin("pin2").y },
        { via: "top" },
        "S4.pin2",
      )}
    />
    <trace
      from="J1.GND"
      to="S3.pin1"
      thickness="0.8mm"
      pcbPathRelativeTo="board"
      pcbPath={route(
        "J1.GND",
        { row: 38.0 },
        { col: 6.8 },
        { via: "bottom" },
        { row: S3f.pin("pin1").y },
        { col: 3.2 },
        { via: "top" },
        "S3.pin1",
      )}
    />
    <trace
      from="S3.pin1"
      to="S2.pin1"
      thickness="0.8mm"
      pcbPathRelativeTo="board"
      pcbPath={route(
        "S3.pin1",
        { col: 5.0 },
        { via: "bottom" },
        { col: 6.8 },
        { row: S2f.pin("pin1").y },
        { col: 3.2 },
        { via: "top" },
        "S2.pin1",
      )}
    />
    <trace
      from="S2.pin1"
      to="S1.pin1"
      thickness="0.8mm"
      pcbPathRelativeTo="board"
      pcbPath={route(
        "S2.pin1",
        { col: 5.0 },
        { via: "bottom" },
        { col: 6.8 },
        { row: -84.0 },
        { col: 3.2 },
        { row: S1f.pin("pin1").y },
        { via: "top" },
        "S1.pin1",
      )}
    />

    {/* Top-layer GND copper pour (same layer as all SMD pads → zero auto-stitched via-in-pad). */}
    <copperpour name="GNDTOP" layer="top" connectsTo="net.GND" boardEdgeMargin="0.5mm" clearance="0.4mm" />
  </board>
)
