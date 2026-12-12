/**
 * passives — JLCPCB-imported land patterns + 3D models for the board's chip passives.
 *
 * Every resistor/capacitor carries JLCPCB's EXACT footprint (pads + origin + model) so the
 * CPL rotation matches JLCPCB's library — the same silent-flip guarantee every other part on
 * the board already has. (For a symmetric 2-pad passive there is in fact no rotation offset —
 * the pads are pin-1-west/horizontal exactly like the generic footprint — so this is belt-and-
 * suspenders: zero exceptions to reason about.) The imported silk is dropped; parts.tsx'
 * Cap/Res helper draws the shared symmetric two-line mark + upright ref-des. The pads + courtyard
 * are kept (the courtyard feeds footprint-audit's body model). Six JLCPCB lands cover every
 * value: res 0603 (±0.753), cap 0805 (±1.000), cap 0603 (±0.700), res 0402 (±0.433), cap 0402
 * (±0.480), and the 1206 current-sense land (±1.479).
 */

// deduped land patterns (a fresh <footprint> per call — never share one JSX node across parts)
const RES_0603 = () => (
  <footprint>
    <smtpad portHints={["pin1"]} pcbX="-0.753364mm" pcbY="0mm" width="0.8064754mm" height="0.8640064mm" shape="rect" />
    <smtpad portHints={["pin2"]} pcbX="0.753364mm" pcbY="0mm" width="0.8064754mm" height="0.8640064mm" shape="rect" />
    <courtyardoutline outline={[{"x":-1.647000000000162,"y":0.9103999999999814},{"x":1.6216000000000577,"y":0.9103999999999814},{"x":1.6216000000000577,"y":-0.9103999999998678},{"x":-1.647000000000162,"y":-0.9103999999998678},{"x":-1.647000000000162,"y":0.9103999999999814}]} />
  </footprint>
)
const CAP_0805 = () => (
  <footprint>
    <smtpad portHints={["pin1"]} pcbX="-0.999998mm" pcbY="0mm" width="1.4100048mm" height="1.35001mm" shape="rect" />
    <smtpad portHints={["pin2"]} pcbX="0.999998mm" pcbY="0mm" width="1.4100048mm" height="1.35001mm" shape="rect" />
    <courtyardoutline outline={[{"x":-2.205799999999954,"y":1.1644000000000005},{"x":2.2311999999999443,"y":1.1644000000000005},{"x":2.2311999999999443,"y":-1.13900000000001},{"x":-2.205799999999954,"y":-1.13900000000001},{"x":-2.205799999999954,"y":1.1644000000000005}]} />
  </footprint>
)
const CAP_0603 = () => (
  <footprint>
    <smtpad portHints={["pin1"]} pcbX="-0.700024mm" pcbY="0mm" width="0.7999984mm" height="0.8999982mm" shape="rect" />
    <smtpad portHints={["pin2"]} pcbX="0.700024mm" pcbY="0mm" width="0.7999984mm" height="0.8999982mm" shape="rect" />
    <courtyardoutline outline={[{"x":-1.647000000000162,"y":0.9612000000000762},{"x":1.6216000000000577,"y":0.9612000000000762},{"x":1.6216000000000577,"y":-0.9611999999999625},{"x":-1.647000000000162,"y":-0.9611999999999625},{"x":-1.647000000000162,"y":0.9612000000000762}]} />
  </footprint>
)
// 0402 resistor land (UNI-ROYAL 0402WGF series, same family as the 0603s) — the tight SENSORS
// pocket only fits two 0402s where a 0603 would crowd R9/U10/J4. PASSIVE_SIZE already carries "0402".
const RES_0402 = () => (
  <footprint>
    <smtpad portHints={["pin1"]} pcbX="-0.432816mm" pcbY="0mm" width="0.565658mm" height="0.540004mm" shape="rect" />
    <smtpad portHints={["pin2"]} pcbX="0.432816mm" pcbY="0mm" width="0.565658mm" height="0.540004mm" shape="rect" />
    <courtyardoutline outline={[{"x":-1.1897999999998774,"y":0.7580000000000382},{"x":1.189799999999991,"y":0.7580000000000382},{"x":1.189799999999991,"y":-0.7326000000000477},{"x":-1.1897999999998774,"y":-0.7326000000000477},{"x":-1.1897999999998774,"y":0.7580000000000382}]} />
  </footprint>
)
// 0402 capacitor land (Samsung CL05 series) — the interlock's VCC decoupler (C23) fits an 0402 in
// the shallow band N of U15 where a 0603 would foul U13's south row. Same land family as RES_0402.
const CAP_0402 = () => (
  <footprint>
    <smtpad portHints={["pin1"]} pcbX="-0.48mm" pcbY="0mm" width="0.56mm" height="0.6mm" shape="rect" />
    <smtpad portHints={["pin2"]} pcbX="0.48mm" pcbY="0mm" width="0.56mm" height="0.6mm" shape="rect" />
    <courtyardoutline outline={[{"x":-1.02,"y":0.78},{"x":1.02,"y":0.78},{"x":1.02,"y":-0.78},{"x":-1.02,"y":-0.78},{"x":-1.02,"y":0.78}]} />
  </footprint>
)
// 1206 current-sense land (Milliohm HoLRT1206-1W, C5127778) — R28/R29, the DRV8870 ISEN sense
// resistors. Its own wide pads (1.21 × 1.70 at ±1.479), as `tsci import C5127778` transcribes them.
const RES_1206 = () => (
  <footprint>
    <smtpad portHints={["pin1"]} pcbX="-1.478788mm" pcbY="0mm" width="1.207516mm" height="1.7010126mm" shape="rect" />
    <smtpad portHints={["pin2"]} pcbX="1.478788mm" pcbY="0mm" width="1.207516mm" height="1.7010126mm" shape="rect" />
    <courtyardoutline outline={[{"x":-2.5614000000000487,"y":1.3167999999999438},{"x":2.561399999999935,"y":1.3167999999999438},{"x":2.561399999999935,"y":-1.3421999999999343},{"x":-2.5614000000000487,"y":-1.3421999999999343},{"x":-2.5614000000000487,"y":1.3167999999999438}]} />
  </footprint>
)

const CAP_1210 = () => (
  <footprint>
    <smtpad portHints={["pin1"]} pcbX="-1.5174mm" pcbY="0mm" width="1.635mm" height="2.7mm" shape="rect" />
    <smtpad portHints={["pin2"]} pcbX="1.5174mm" pcbY="0mm" width="1.635mm" height="2.7mm" shape="rect" />
    <courtyardoutline outline={[{"x":-2.5849,"y":1.6},{"x":2.5849,"y":1.6},{"x":2.5849,"y":-1.6},{"x":-2.5849,"y":-1.6},{"x":-2.5849,"y":1.6}]} />
  </footprint>
)

// per-part 3D model (its own JLCPCB/EasyEDA asset)
const CAD: Record<string, any> = {
  C98220: {  // 10k 0603 (YAGEO RC0603FR-0710KL) — R7/R8/R17/R18; shared 0603 resistor body
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C98220.obj?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C98220.step?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    pcbRotationOffset: 90,
    modelOriginPosition: { x: -0.004999999999999977, y: 0, z: -0.01 },
  },
  C22787: {
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C22787.obj?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C22787.step?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    pcbRotationOffset: 90,
    modelOriginPosition: { x: -0.004999999999999977, y: 0, z: -0.01 },
  },
  C23162: {
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C23162.obj?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C23162.step?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    pcbRotationOffset: 90,
    modelOriginPosition: { x: -0.004999999999999977, y: 0, z: -0.01 },
  },
  C23179: {
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C23179.obj?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C23179.step?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    pcbRotationOffset: 90,
    modelOriginPosition: { x: -0.004999999999999977, y: 0, z: -0.01 },
  },
  C23186: {
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C23186.obj?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C23186.step?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    pcbRotationOffset: 90,
    modelOriginPosition: { x: -0.004999999999999977, y: 0, z: -0.01 },
  },
  C21190: {
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C21190.obj?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C21190.step?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    pcbRotationOffset: 90,
    modelOriginPosition: { x: -0.004999999999999977, y: 0, z: -0.01 },
  },
  C4190: {
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C4190.obj?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C4190.step?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    pcbRotationOffset: 90,
    modelOriginPosition: { x: -0.004999999999999977, y: 0, z: -0.01 },
  },
  C22978: {
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C22978.obj?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C22978.step?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    pcbRotationOffset: 90,
    modelOriginPosition: { x: -0.004999999999999977, y: 0, z: -0.01 },
  },
  C49678: {
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C49678.obj?uuid=b87ab0c5465a48b3a1c9a6dac8d30bc5",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C49678.step?uuid=b87ab0c5465a48b3a1c9a6dac8d30bc5",
    pcbRotationOffset: 0,
    modelOriginPosition: { x: 0, y: -0.000012700000070253736, z: -0.65 },
  },
  C15850: {
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C15850.obj?uuid=b87ab0c5465a48b3a1c9a6dac8d30bc5",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C15850.step?uuid=b87ab0c5465a48b3a1c9a6dac8d30bc5",
    pcbRotationOffset: 0,
    modelOriginPosition: { x: 0, y: -0.000012700000070253736, z: -0.65 },
  },
  C45783: {
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C45783.obj?uuid=b87ab0c5465a48b3a1c9a6dac8d30bc5",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C45783.step?uuid=b87ab0c5465a48b3a1c9a6dac8d30bc5",
    pcbRotationOffset: 0,
    modelOriginPosition: { x: 0, y: -0.000012700000070253736, z: -0.65 },
  },
  C15849: {
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C15849.obj?uuid=ac9b32e974bc448eab36b1293f859dcb",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C15849.step?uuid=ac9b32e974bc448eab36b1293f859dcb",
    pcbRotationOffset: 0,
    modelOriginPosition: { x: 0, y: 0, z: -0.4 },
  },
  C100444: {  // 4.7k 0402 (CR0402FF4701G) — same 0402 body as the other 0402 resistors
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C25900.obj?uuid=026a4a15ab5c4a92ac0e421d6d013717",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C25900.step?uuid=026a4a15ab5c4a92ac0e421d6d013717",
    pcbRotationOffset: 0,
    modelOriginPosition: { x: 0, y: -0.000012700000070253736, z: 0 },
  },
  C11702: {
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C11702.obj?uuid=026a4a15ab5c4a92ac0e421d6d013717",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C11702.step?uuid=026a4a15ab5c4a92ac0e421d6d013717",
    pcbRotationOffset: 0,
    modelOriginPosition: { x: 0, y: -0.000012700000070253736, z: 0 },
  },
  C25091: {
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C25091.obj?uuid=026a4a15ab5c4a92ac0e421d6d013717",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C25091.step?uuid=026a4a15ab5c4a92ac0e421d6d013717",
    pcbRotationOffset: 0,
    modelOriginPosition: { x: 0, y: -0.000012700000070253736, z: 0 },
  },
  C60491: {   // 100k 0402 — same UNI-ROYAL/YAGEO 0402 body as the other 0402 resistors
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C60491.obj?uuid=026a4a15ab5c4a92ac0e421d6d013717",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C60491.step?uuid=026a4a15ab5c4a92ac0e421d6d013717",
    pcbRotationOffset: 0,
    modelOriginPosition: { x: 0, y: -0.000012700000070253736, z: 0 },
  },
  C17168: {   // 0Ω 0402 link — same 0402 body
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C17168.obj?uuid=026a4a15ab5c4a92ac0e421d6d013717",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C17168.step?uuid=026a4a15ab5c4a92ac0e421d6d013717",
    pcbRotationOffset: 0,
    modelOriginPosition: { x: 0, y: -0.000012700000070253736, z: 0 },
  },
  C1525: {    // 0.1µF 0402 cap (Samsung CL05) — its own EasyEDA 0402 cap body
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C1525.obj?uuid=32fe2cf9314f444ca2785a33c2db7189",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C1525.step?uuid=32fe2cf9314f444ca2785a33c2db7189",
    pcbRotationOffset: 0,
    modelOriginPosition: { x: 0, y: -0.000012700000070253736, z: -0.25 },
  },
  C5127778: { // 0.2Ω 1W 1206 current sense (Milliohm HoLRT1206) — its own EasyEDA body
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C5127778.obj?uuid=da5f078ee43c429f91838a456f48f0a8",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C5127778.step?uuid=da5f078ee43c429f91838a456f48f0a8",
    pcbRotationOffset: 0,
    modelOriginPosition: { x: 0, y: 0, z: 0 },
  },
  C25803: {  // 100k 0603 Basic (UNI-ROYAL 0603WAF1003T5E)
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C25803.obj?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C25803.step?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    pcbRotationOffset: 90,
    modelOriginPosition: { x: -0.005, y: 0, z: -0.01 },
  },
  C25804: {  // 10k 0603 Basic (UNI-ROYAL 0603WAF1002T5E)
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C25804.obj?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C25804.step?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    pcbRotationOffset: 90,
    modelOriginPosition: { x: -0.005, y: 0, z: -0.01 },
  },
  C25811: {  // 200k 0603 Basic (UNI-ROYAL 0603WAF2003T5E)
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C25811.obj?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C25811.step?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    pcbRotationOffset: 90,
    modelOriginPosition: { x: -0.005, y: 0, z: -0.01 },
  },
  C22962: {  // 220Ω 0603 Basic (UNI-ROYAL 0603WAF2200T5E)
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C22962.obj?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C22962.step?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    pcbRotationOffset: 90,
    modelOriginPosition: { x: -0.005, y: 0, z: -0.01 },
  },
  C14663: {  // 0.1µF 50V 0603 Basic (YAGEO CC0603KRX7R9BB104)
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C14663.obj?uuid=ac9b32e974bc448eab36b1293f859dcb",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C14663.step?uuid=ac9b32e974bc448eab36b1293f859dcb",
    pcbRotationOffset: 0,
    modelOriginPosition: { x: 0, y: 0, z: -0.4 },
  },
  C5440143: { // 47µF 16V 1210 X7R (Samwha CS3225X7R476K160NRL)
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C5440143.obj?uuid=0f62590f50b54fa48364a4157b2b6286",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C5440143.step?uuid=0f62590f50b54fa48364a4157b2b6286",
    pcbRotationOffset: 0,
    modelOriginPosition: { x: 0, y: -0.0000127, z: -1.25 },
  },
  C1663: {    // 33pF 50V 0603 C0G Basic (Samsung CL10C330JB8NNNC) — TPS54302 C_ff
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C1663.obj?uuid=ac9b32e974bc448eab36b1293f859dcb",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C1663.step?uuid=ac9b32e974bc448eab36b1293f859dcb",
    pcbRotationOffset: 0,
    modelOriginPosition: { x: 0, y: 0, z: -0.4 },
  },
  C22775: {   // 100Ω 0603 Basic (UNI-ROYAL 0603WAF1000T5E) — I2C1 pogo series (M2)
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C22775.obj?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C22775.step?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    pcbRotationOffset: 90,
    modelOriginPosition: { x: -0.005, y: 0, z: -0.01 },
  },
  C21189: {   // 0Ω 0603 Basic (UNI-ROYAL 0603WAF0000T5E) — external prewired LED link (M3)
    objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C21189.obj?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C21189.step?uuid=6bd5cd867e9542ebae21caaf5d2d4c4d",
    pcbRotationOffset: 90,
    modelOriginPosition: { x: -0.005, y: 0, z: -0.01 },
  },
}

const LAND: Record<string, () => any> = {
  C98220: RES_0603,
  C25803: RES_0603,
  C25804: RES_0603,
  C25811: RES_0603,
  C22962: RES_0603,
  C14663: CAP_0603,
  C1663: CAP_0603,
  C22775: RES_0603,
  C21189: RES_0603,
  C5440143: CAP_1210,
  C22787: RES_0603,
  C23162: RES_0603,
  C23179: RES_0603,
  C23186: RES_0603,
  C21190: RES_0603,
  C4190: RES_0603,
  C22978: RES_0603,
  C49678: CAP_0805,
  C15850: CAP_0805,
  C45783: CAP_0805,
  C15849: CAP_0603,
  C100444: RES_0402,  // 4.7k (CR0402FF4701G) — R22 flow-meter pull-up
  C11702: RES_0402,
  C25091: RES_0402,   // 220Ω (UNI-ROYAL 0402WGF2200) — R26/R27 faucet-UART series backstop
  C60491: RES_0402,   // 100k (YAGEO RC0402FR-07100KL) — R23 gate pulldown + R24 interlock B-node pulldown
  C17168: RES_0402,   // 0Ω (UNI-ROYAL 0402WGF0000) — R25 DOUT-polarity invert-select link
  C1525: CAP_0402,    // 0.1µF (Samsung CL05B104KO5NNNC) — C23 interlock VCC decoupler
  C5127778: RES_1206, // 0.2Ω 1W (Milliohm HoLRT1206-1W-200mR-1%) — R28/R29 DRV8870 ISEN sense
}

export const passiveImport = (jlcpcb: string): { footprint: () => any; cadModel: any } => ({
  footprint: LAND[jlcpcb] ?? RES_0603,
  cadModel: CAD[jlcpcb],
})
