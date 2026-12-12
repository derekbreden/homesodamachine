import type { ChipProps } from "@tscircuit/props"

const pinLabels = {
  pin1: ["pin1"],
  pin2: ["pin2"],
  pin3: ["pin3"],
  pin4: ["pin4"],
  pin5: ["pin5"],
  pin6: ["pin6"]
} as const

export const ZX_XH2_54_4PWT = (props: ChipProps<typeof pinLabels>) => {
  return (
    <chip
      pinLabels={pinLabels}
      supplierPartNumbers={{
  "jlcpcb": [
    "C7429673"
  ]
}}
      manufacturerPartNumber="ZX-XH2.54-4PWT"
      footprint={<footprint>
        <smtpad portHints={["pin6"]} pcbX="6.729984mm" pcbY="-3.92496675mm" width="1.499997mm" height="3.499993mm" shape="rect" />
<smtpad portHints={["pin5"]} pcbX="-6.729984mm" pcbY="-3.92496675mm" width="1.499997mm" height="3.499993mm" shape="rect" />
<smtpad portHints={["pin4"]} pcbX="3.750056mm" pcbY="3.67496725mm" width="1.499997mm" height="3.999992mm" shape="rect" />
<smtpad portHints={["pin3"]} pcbX="1.249934mm" pcbY="3.67496725mm" width="1.499997mm" height="3.999992mm" shape="rect" />
<smtpad portHints={["pin2"]} pcbX="-1.249934mm" pcbY="3.67496725mm" width="1.499997mm" height="3.999992mm" shape="rect" />
<smtpad portHints={["pin1"]} pcbX="-3.750056mm" pcbY="3.67496725mm" width="1.499997mm" height="3.999992mm" shape="rect" />
<silkscreenpath route={[{"x":-7.349972600000001,"y":-0.6749605499999234},{"x":-7.499985000000152,"y":-0.6749605499999234},{"x":-7.499985000000152,"y":-1.9446811499999512}]} />
<silkscreenpath route={[{"x":7.499984999999924,"y":-0.6749605499999234},{"x":7.499984999999924,"y":-1.9446811499999512}]} />
<silkscreenpath route={[{"x":2.768828600000006,"y":2.325033449999978},{"x":2.6999945999998545,"y":2.325033449999978},{"x":2.499994999999899,"y":2.1250338500000225}]} />
<silkscreenpath route={[{"x":6.1500003999999535,"y":2.1750464500000817},{"x":6.1500003999999535,"y":2.325033449999978},{"x":4.731130999999891,"y":2.325033449999978}]} />
<silkscreenpath route={[{"x":-6.14997500000004,"y":2.325033449999978},{"x":-4.731156400000145,"y":2.325033449999978}]} />
<silkscreenpath route={[{"x":-7.349972600000001,"y":-0.6749605499999234},{"x":-6.14997500000004,"y":-0.6749605499999234},{"x":-6.14997500000004,"y":2.325033449999978}]} />
<silkscreenpath route={[{"x":6.1500003999999535,"y":2.1750464500000817},{"x":6.1500003999999535,"y":-0.6749605499999234},{"x":7.499984999999924,"y":-0.6749605499999234}]} />
<silkscreenpath route={[{"x":2.2311359999999922,"y":2.325033449999978},{"x":2.768828600000006,"y":2.325033449999978}]} />
<silkscreenpath route={[{"x":-0.2688590000000204,"y":2.325033449999978},{"x":0.2688335999998799,"y":2.325033449999978}]} />
<silkscreenpath route={[{"x":-2.768854000000033,"y":2.325033449999978},{"x":-2.2311613999999054,"y":2.325033449999978}]} />
<silkscreenpath route={[{"x":5.748832800000059,"y":-5.474950949999993},{"x":-5.748858199999972,"y":-5.474950949999993}]} />
<silkscreencircle pcbX="-5.499862mm" pcbY="3.42503125mm" radius="0.199898mm" />
<courtyardoutline outline={[{"x":-7.749985000000152,"y":5.924963249999905},{"x":7.749984999999924,"y":5.924963249999905},{"x":7.749984999999924,"y":-5.924963249999905},{"x":-7.749985000000152,"y":-5.924963249999905},{"x":-7.749985000000152,"y":5.924963249999905}]} />
      </footprint>}
      cadModel={{
        objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C7429673.obj?uuid=6e8930eaefe24256a08363df4122fb0f",
        stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C7429673.step?uuid=6e8930eaefe24256a08363df4122fb0f",
        pcbRotationOffset: 0,
        modelOriginPosition: { x: 0, y: 0.2249360499999966, z: -0.4 },
      }}
      {...props}
    />
  )
}