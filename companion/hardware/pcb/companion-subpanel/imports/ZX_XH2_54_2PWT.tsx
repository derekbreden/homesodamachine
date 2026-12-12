import type { ChipProps } from "@tscircuit/props"

const pinLabels = {
  pin1: ["pin1"],
  pin2: ["pin2"],
  pin3: ["pin3"],
  pin4: ["pin4"]
} as const

export const ZX_XH2_54_2PWT = (props: ChipProps<typeof pinLabels>) => {
  return (
    <chip
      pinLabels={pinLabels}
      supplierPartNumbers={{
  "jlcpcb": [
    "C7429671"
  ]
}}
      manufacturerPartNumber="ZX-XH2.54-2PWT"
      footprint={<footprint>
        <smtpad portHints={["pin3"]} pcbX="-4.230243mm" pcbY="-3.699891mm" width="1.499997mm" height="3.499993mm" shape="rect" />
<smtpad portHints={["pin2"]} pcbX="1.250061mm" pcbY="3.699891mm" width="1.499997mm" height="3.499993mm" shape="rect" />
<smtpad portHints={["pin1"]} pcbX="-1.250061mm" pcbY="3.700145mm" width="1.499997mm" height="3.499993mm" shape="rect" />
<smtpad portHints={["pin4"]} pcbX="4.230243mm" pcbY="-3.700145mm" width="1.499997mm" height="3.499993mm" shape="rect" />
<silkscreenpath route={[{"x":2.2311105999999654,"y":2.5498297999999977},{"x":3.7999923999998373,"y":2.5498297999999977},{"x":3.7999923999998373,"y":-0.39999920000013844},{"x":3.7999923999998373,"y":-0.4999990000001162},{"x":4.999989999999798,"y":-0.4999990000001162},{"x":4.999989999999798,"y":-1.7999964000001683}]} />
<silkscreenpath route={[{"x":0.24991060000002108,"y":2.5498297999999977},{"x":0.26880819999996675,"y":2.5498297999999977}]} />
<silkscreenpath route={[{"x":-2.231212199999959,"y":2.5498297999999977},{"x":-3.699992600000087,"y":2.5498297999999977},{"x":-3.699992600000087,"y":-0.4999990000001162},{"x":-4.999990000000025,"y":-0.4999990000001162},{"x":-4.999990000000025,"y":-1.7999964000001683}]} />
<silkscreenpath route={[{"x":-0.10825479999994059,"y":2.5498297999999977},{"x":-0.26890980000007403,"y":2.5498297999999977}]} />
<silkscreenpath route={[{"x":-3.248990200000094,"y":-5.2069746000000805},{"x":3.2489901999998665,"y":-5.2069746000000805}]} />
<silkscreenpath route={[{"x":-0.25008839999998145,"y":2.5498297999999977},{"x":0.24991060000002108,"y":2.5498297999999977}]} />
<silkscreencircle pcbX="-3.159887mm" pcbY="3.649853mm" radius="0.199898mm" />
<courtyardoutline outline={[{"x":-5.249990000000025,"y":5.700141499999859},{"x":5.249989999999798,"y":5.700141499999859},{"x":5.249989999999798,"y":-5.700141499999972},{"x":-5.249990000000025,"y":-5.700141499999972},{"x":-5.249990000000025,"y":5.700141499999859}]} />
      </footprint>}
      cadModel={{
        objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C7429671.obj?uuid=cac492324c734378a901f4299e65630d",
        stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C7429671.step?uuid=cac492324c734378a901f4299e65630d",
        pcbRotationOffset: 0,
        modelOriginPosition: { x: 0, y: 0.049961900000016435, z: -0.4 },
      }}
      {...props}
    />
  )
}