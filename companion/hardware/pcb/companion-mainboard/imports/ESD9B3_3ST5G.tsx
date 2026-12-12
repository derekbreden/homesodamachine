import type { ChipProps } from "@tscircuit/props"

const pinLabels = {
  pin1: ["pin1"],
  pin2: ["pin2"]
} as const

export const ESD9B3_3ST5G = (props: ChipProps<typeof pinLabels>) => {
  return (
    <chip
      pinLabels={pinLabels}
      symbol={
        <symbol>
          <schematicpath svgPath="M 0.3 0.14 L 0.1 0 L 0.3 -0.14 Z" strokeColor="#880000" isFilled fillColor="#880000" />
          <schematicpath points={[{"x":0.1,"y":0.14},{"x":0.1,"y":-0.14}]} strokeColor="#880000" />
          <schematicpath svgPath="M -0.3 -0.14 L -0.1 0 L -0.3 0.14 Z" strokeColor="#880000" isFilled fillColor="#880000" />
          <schematicpath points={[{"x":-0.1,"y":-0.14},{"x":-0.1,"y":0.14}]} strokeColor="#880000" />
          <schematicpath points={[{"x":-0.1,"y":0.14},{"x":-0.14,"y":0.18}]} strokeColor="#880000" />
          <schematicpath points={[{"x":-0.1,"y":-0.14},{"x":-0.06,"y":-0.18}]} strokeColor="#880000" />
          <schematicpath points={[{"x":0.1,"y":-0.14},{"x":0.06,"y":-0.18}]} strokeColor="#880000" />
          <schematicpath points={[{"x":0.1,"y":0.14},{"x":0.14,"y":0.18}]} strokeColor="#880000" />
          <schematicpath points={[{"x":-0.1,"y":0},{"x":0.1,"y":0}]} strokeColor="#880000" />
          <port name="pin1" pinNumber={1} aliases={["1"]} direction="left" schX={-0.6} schY={0} schStemLength={0.3} />
          <port name="pin2" pinNumber={2} aliases={["2"]} direction="right" schX={0.6} schY={0} schStemLength={0.3} />
          <schematictext schX={0} schY={0.38} text="{NAME}" fontSize={0.2} anchor="bottom_center" />
        </symbol>
      }
      supplierPartNumbers={{
  "jlcpcb": [
    "C96512"
  ]
}}
      manufacturerPartNumber="ESD9B3.3ST5G"
      footprint={<footprint>
        <smtpad portHints={["pin2"]} pcbX="0.499999mm" pcbY="0mm" width="0.3999992mm" height="0.3999992mm" shape="rect" />
<smtpad portHints={["pin1"]} pcbX="-0.499999mm" pcbY="0mm" width="0.3999992mm" height="0.3999992mm" shape="rect" />
<silkscreenpath route={[{"x":-0.40652700000009645,"y":0.3810000000000855},{"x":0.40627299999994193,"y":0.3810000000000855}]} />
<silkscreenpath route={[{"x":0.40627299999994193,"y":-0.3809999999999718},{"x":-0.40652700000009645,"y":-0.3809999999999718}]} />
<fabricationnotepath route={[{"x":-0.000025400000026820635,"y":-0.0001015999999935957},{"x":-0.000025400000026820635,"y":-0.0001015999999935957},{"x":0.14998700000001008,"y":-0.1501140000000305},{"x":0.14998700000001008,"y":0.1499108000000433},{"x":-0.000025400000026820635,"y":-0.0001015999999935957}]} strokeWidth="0mm" isFilled hasStroke={false} />
<fabricationnotepath route={[{"x":-0.000025400000026820635,"y":-0.0001015999999935957},{"x":-0.000025400000026820635,"y":-0.0001015999999935957},{"x":-0.1500378000001774,"y":0.1499108000000433},{"x":-0.1500378000001774,"y":-0.15003780000006373},{"x":-0.000025400000026820635,"y":-0.0001015999999935957}]} strokeWidth="0mm" isFilled hasStroke={false} />
<courtyardoutline outline={[{"x":-0.9499986000000717,"y":0.549999400000047},{"x":0.9499985999999581,"y":0.549999400000047},{"x":0.9499985999999581,"y":-0.5499993999999333},{"x":-0.9499986000000717,"y":-0.5499993999999333},{"x":-0.9499986000000717,"y":0.549999400000047}]} />
      </footprint>}
      cadModel={{
        objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C96512.obj?uuid=a4c9f70a097a4133a99076e04275cb3c",
        stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C96512.step?uuid=a4c9f70a097a4133a99076e04275cb3c",
        pcbRotationOffset: 0,
        modelOriginPosition: { x: 0.00012700000002041634, y: 0, z: -0.14 },
      }}
      {...props}
    />
  )
}