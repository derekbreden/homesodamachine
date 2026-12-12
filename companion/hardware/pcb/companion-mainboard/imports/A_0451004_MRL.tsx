import type { ChipProps } from "@tscircuit/props"

const pinLabels = {
  pin1: ["pin1"],
  pin2: ["pin2"]
} as const

export const A_0451004_MRL = (props: ChipProps<typeof pinLabels>) => {
  return (
    <chip
      pinLabels={pinLabels}
      symbol={
        <symbol>
          <schematicpath points={[{"x":-0.2,"y":0},{"x":0.2,"y":0}]} strokeColor="#880000" />
          <port name="pin1" pinNumber={1} aliases={["1"]} direction="left" schX={-0.4} schY={0} schStemLength={0.2} />
          <port name="pin2" pinNumber={2} aliases={["2"]} direction="right" schX={0.4} schY={0} schStemLength={0.2} />
          <schematicrect schX={0} schY={0} width={0.4} height={0.16} strokeWidth={0.02} color="#A00000" />
          <schematictext schX={0} schY={0.28} text="{NAME}" fontSize={0.2} anchor="bottom_center" />
        </symbol>
      }
      supplierPartNumbers={{
  "jlcpcb": [
    "C27515"
  ]
}}
      manufacturerPartNumber="0451004.MRL"
      footprint={<footprint>
        <smtpad portHints={["pin2"]} pcbX="2.329942mm" pcbY="0mm" width="2.9100018mm" height="2.9052012mm" shape="rect" />
<smtpad portHints={["pin1"]} pcbX="-2.329942mm" pcbY="0mm" width="2.9100018mm" height="2.9052012mm" shape="rect" />
<silkscreenpath route={[{"x":-4.064000000000078,"y":1.3970000000000482},{"x":-4.064000000000078,"y":-1.3969999999999345}]} />
<silkscreenpath route={[{"x":4.0639999999999645,"y":1.3970000000000482},{"x":4.0639999999999645,"y":-1.3969999999999345}]} />
<silkscreenpath route={[{"x":-0.88900000000001,"y":-1.7779999999999063},{"x":-3.6830000000001064,"y":-1.7779999999999063}]} />
<silkscreenpath route={[{"x":-3.6830000000001064,"y":1.77800000000002},{"x":-1.0015982000001031,"y":1.77800000000002}]} />
<silkscreenpath route={[{"x":1.0159999999999627,"y":-1.7779999999999063},{"x":3.6829999999999927,"y":-1.7779999999999063}]} />
<silkscreenpath route={[{"x":3.6829999999999927,"y":1.77800000000002},{"x":1.0007599999999002,"y":1.77800000000002}]} />
<silkscreenpath route={[{"x":0.006045199999903161,"y":-0.8255000000000337},{"x":0.1560696222096567,"y":-0.679043122377152},{"x":0.23746656624985008,"y":-0.48582955721360577},{"x":0.23746656624985008,"y":-0.27617044278633784},{"x":0.1560696222096567,"y":-0.08295687762279158},{"x":0.006045199999903161,"y":0.06350000000009004}]} />
<silkscreenpath route={[{"x":0.006045199999903161,"y":0.8255000000001473},{"x":-0.13862082541595555,"y":0.6589035198267084},{"x":-0.1907147483028666,"y":0.44450000000006185},{"x":-0.13862082541595555,"y":0.23009648017330164},{"x":0.006045199999903161,"y":0.06350000000009004}]} />
<courtyardoutline outline={[{"x":-4.034942899999919,"y":1.7026005999999825},{"x":4.034942899999805,"y":1.7026005999999825},{"x":4.034942899999805,"y":-1.7026005999999825},{"x":-4.034942899999919,"y":-1.7026005999999825},{"x":-4.034942899999919,"y":1.7026005999999825}]} />
      </footprint>}
      cadModel={{
        objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C27515.obj?uuid=7fd7f90ca3ad4eb69fac3d6fa5526814",
        stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C27515.step?uuid=7fd7f90ca3ad4eb69fac3d6fa5526814",
        pcbRotationOffset: 0,
        modelOriginPosition: { x: 0.000012699999956566899, y: -0.000012700000070253736, z: -1.35 },
      }}
      {...props}
    />
  )
}