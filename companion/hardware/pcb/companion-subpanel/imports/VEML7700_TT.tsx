import type { ChipProps } from "@tscircuit/props"

const pinLabels = {
  pin1: ["SCL"],
  pin2: ["VDD"],
  pin3: ["GND"],
  pin4: ["SDA"]
} as const

const pinAttributes = {
  pin2: {requiresPower: true, mustBeConnected: true, shouldHaveDecouplingCapacitor: true, recommendedDecouplingCapacitorCapacitance: "100nF"},
  pin3: {requiresGround: true, mustBeConnected: true},
  pin1: {isInput: true, capabilities: ["i2c_scl"], mustBeConnected: true, needsExternalPullup: true},
  pin4: {isInput: true, isOutput: true, isBidirectional: true, capabilities: ["i2c_sda"], mustBeConnected: true, needsExternalPullup: true, canUseOpenDrain: true}
} satisfies NonNullable<ChipProps["pinAttributes"]>

export const VEML7700_TT = (props: ChipProps<typeof pinLabels>) => {
  return (
    <chip
      pinLabels={pinLabels}
      pinAttributes={pinAttributes}
      supplierPartNumbers={{
  "jlcpcb": [
    "C1850416"
  ]
}}
      manufacturerPartNumber="VEML7700-TT"
      footprint={<footprint>
        <smtpad portHints={["pin1"]} pcbX="-1.905mm" pcbY="0mm" width="0.6999986mm" height="1.5999968mm" shape="rect" />
<smtpad portHints={["pin2"]} pcbX="-0.635mm" pcbY="0mm" width="0.6999986mm" height="1.5999968mm" shape="rect" />
<smtpad portHints={["pin3"]} pcbX="0.635mm" pcbY="0mm" width="0.6999986mm" height="1.5999968mm" shape="rect" />
<smtpad portHints={["pin4"]} pcbX="1.905mm" pcbY="0mm" width="0.6999986mm" height="1.5999968mm" shape="rect" />
<silkscreenpath route={[{"x":2.4861519999999473,"y":-0.3810000000000855},{"x":3.4289999999999736,"y":-0.3810000000000855},{"x":3.4289999999999736,"y":2.537993400000005}]} />
<silkscreenpath route={[{"x":1.2161520000000792,"y":-0.3810000000000855},{"x":1.3238479999999981,"y":-0.3810000000000855}]} />
<silkscreenpath route={[{"x":-0.05384800000001633,"y":-0.3810000000000855},{"x":0.05384800000001633,"y":-0.3810000000000855}]} />
<silkscreenpath route={[{"x":-1.3238479999999981,"y":-0.3810000000000855},{"x":-1.2161519999999655,"y":-0.3810000000000855}]} />
<silkscreenpath route={[{"x":-3.4290000000000873,"y":2.537993400000005},{"x":-3.4290000000000873,"y":-0.3810000000000855},{"x":-2.486152000000061,"y":-0.3810000000000855}]} />
<silkscreenpath route={[{"x":-3.4290000000000873,"y":2.537993400000005},{"x":3.4289999999999736,"y":2.537993400000005}]} />
<silkscreencircle pcbX="-2.921mm" pcbY="0.127mm" radius="0.179578mm" />
<fabricationnotepath route={[{"x":-2.413000000000011,"y":0.1270000000000664},{"x":-3.302000000000021,"y":0.1270000000000664},{"x":-3.302000000000021,"y":0.2540000000000191},{"x":-3.302000000000021,"y":0.3810000000000855},{"x":-3.175000000000068,"y":0.3810000000000855},{"x":-2.413000000000011,"y":0.3810000000000855},{"x":-2.413000000000011,"y":0.1270000000000664}]} strokeWidth="0mm" isFilled hasStroke={false} />
<fabricationnotepath route={[{"x":-3.302000000000021,"y":0.3810000000000855},{"x":-3.302000000000021,"y":2.413000000000011},{"x":-3.048000000000002,"y":2.413000000000011},{"x":-3.048000000000002,"y":0.3810000000000855},{"x":-3.302000000000021,"y":0.3810000000000855}]} strokeWidth="0mm" isFilled hasStroke={false} />
<fabricationnotepath route={[{"x":-3.048000000000002,"y":2.413000000000011},{"x":3.302000000000021,"y":2.413000000000011},{"x":3.302000000000021,"y":2.158999999999992},{"x":-3.048000000000002,"y":2.158999999999992},{"x":-3.048000000000002,"y":2.413000000000011}]} strokeWidth="0mm" isFilled hasStroke={false} />
<fabricationnotepath route={[{"x":3.302000000000021,"y":2.158999999999992},{"x":3.302000000000021,"y":0.1270000000000664},{"x":3.048000000000002,"y":0.1270000000000664},{"x":3.048000000000002,"y":2.158999999999992},{"x":3.302000000000021,"y":2.158999999999992}]} strokeWidth="0mm" isFilled hasStroke={false} />
<fabricationnotepath route={[{"x":3.048000000000002,"y":0.1270000000000664},{"x":2.413000000000011,"y":0.1270000000000664},{"x":2.413000000000011,"y":0.3810000000000855},{"x":3.048000000000002,"y":0.3810000000000855},{"x":3.048000000000002,"y":0.1270000000000664}]} strokeWidth="0mm" isFilled hasStroke={false} />
<courtyardoutline outline={[{"x":-3.64999320000004,"y":2.792997200000059},{"x":3.64999320000004,"y":2.792997200000059},{"x":3.64999320000004,"y":-1.0499984000000495},{"x":-3.64999320000004,"y":-1.0499984000000495},{"x":-3.64999320000004,"y":2.792997200000059}]} />
      </footprint>}
      cadModel={{
        objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C1850416.obj?uuid=10989c365deb427c83ad7f5b618a8102",
        stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C1850416.step?uuid=10989c365deb427c83ad7f5b618a8102",
        pcbRotationOffset: 0,
        modelOriginPosition: { x: 0, y: -1.0430002000000513, z: -1 },
      }}
      {...props}
    />
  )
}