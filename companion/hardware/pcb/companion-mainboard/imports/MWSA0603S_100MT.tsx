import type { InductorProps } from "@tscircuit/props"

export const MWSA0603S_100MT = (props: Omit<InductorProps, "inductance">) => {
  return (
    <inductor
      inductance="10uH"
      supplierPartNumbers={{
  "jlcpcb": [
    "C132141"
  ]
}}
      manufacturerPartNumber="MWSA0603S-100MT"
      footprint={<footprint>
        <smtpad portHints={["pin2"]} pcbX="2.912872mm" pcbY="0mm" width="2.1500084mm" height="3.3200086mm" shape="rect" />
<smtpad portHints={["pin1"]} pcbX="-2.912872mm" pcbY="0mm" width="2.1500084mm" height="3.3200086mm" shape="rect" />
<silkscreenpath route={[{"x":3.302000000000021,"y":1.840128400000026},{"x":3.302000000000021,"y":3.302000000000021},{"x":-3.3020000000001346,"y":3.302000000000021}]} />
<silkscreenpath route={[{"x":-3.3020000000001346,"y":-1.8401283999999123},{"x":-3.3020000000001346,"y":-3.3019999999999072},{"x":3.302000000000021,"y":-3.3019999999999072},{"x":3.302000000000021,"y":-1.8401283999999123}]} />
<silkscreenpath route={[{"x":-3.3020000000001346,"y":3.302000000000021},{"x":-3.3020000000001346,"y":1.840128400000026}]} />
<courtyardoutline outline={[{"x":-4.23787619999996,"y":3.5499933999999485},{"x":4.23787619999996,"y":3.5499933999999485},{"x":4.23787619999996,"y":-3.5499933999999485},{"x":-4.23787619999996,"y":-3.5499933999999485},{"x":-4.23787619999996,"y":3.5499933999999485}]} />
      </footprint>}
      cadModel={{
        objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C132141.obj?uuid=0b2f3a6975f24ed8b415db8419764f7a",
        stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C132141.step?uuid=0b2f3a6975f24ed8b415db8419764f7a",
        pcbRotationOffset: 0,
        modelOriginPosition: { x: 0, y: 0.000500000000000167, z: 0 },
      }}
      {...props}
    />
  )
}