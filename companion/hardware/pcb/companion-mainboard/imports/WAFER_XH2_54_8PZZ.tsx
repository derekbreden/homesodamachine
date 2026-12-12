import type { ChipProps } from "@tscircuit/props"

const pinLabels = {
  pin1: ["pin1"],
  pin2: ["pin2"],
  pin3: ["pin3"],
  pin4: ["pin4"],
  pin5: ["pin5"],
  pin6: ["pin6"],
  pin7: ["pin7"],
  pin8: ["pin8"]
} as const

export const WAFER_XH2_54_8PZZ = (props: ChipProps<typeof pinLabels>) => {
  return (
    <chip
      pinLabels={pinLabels}
      supplierPartNumbers={{
  "jlcpcb": [
    "C5359636"
  ]
}}
      manufacturerPartNumber="WAFER-XH2.54-8PZZ"
      footprint={<footprint>
        <platedhole  portHints={["pin1"]} pcbX="8.750046mm" pcbY="0mm" outerDiameter="1.999996mm" holeDiameter="1.1000232mm" shape="circle" />
<platedhole  portHints={["pin2"]} pcbX="6.249924mm" pcbY="0mm" outerDiameter="1.999996mm" holeDiameter="1.1000232mm" shape="circle" />
<platedhole  portHints={["pin3"]} pcbX="3.750056mm" pcbY="0mm" outerDiameter="1.999996mm" holeDiameter="1.1000232mm" shape="circle" />
<platedhole  portHints={["pin4"]} pcbX="1.249934mm" pcbY="0mm" outerDiameter="1.999996mm" holeDiameter="1.1000232mm" shape="circle" />
<platedhole  portHints={["pin5"]} pcbX="-1.249934mm" pcbY="0mm" outerDiameter="1.999996mm" holeDiameter="1.1000232mm" shape="circle" />
<platedhole  portHints={["pin6"]} pcbX="-3.750056mm" pcbY="0mm" outerDiameter="1.999996mm" holeDiameter="1.1000232mm" shape="circle" />
<platedhole  portHints={["pin7"]} pcbX="-6.249924mm" pcbY="0mm" outerDiameter="1.999996mm" holeDiameter="1.1000232mm" shape="circle" />
<platedhole  portHints={["pin8"]} pcbX="-8.750046mm" pcbY="0mm" outerDiameter="1.999996mm" holeDiameter="1.1000232mm" shape="circle" />
<silkscreenpath route={[{"x":-7.467295199999995,"y":2.3999951999999922},{"x":-7.467295199999995,"y":1.7999963999999977},{"x":7.499984999999995,"y":1.7999963999999977},{"x":7.499984999999995,"y":2.3999951999999922}]} />
<silkscreenpath route={[{"x":-11.200002999999995,"y":1.7512538000000006},{"x":-8.79998239999999,"y":1.7512538000000006},{"x":-8.79998239999999,"y":2.3999951999999922}]} />
<silkscreenpath route={[{"x":11.20000300000001,"y":1.7588737999999893},{"x":8.799982400000005,"y":1.7588737999999893},{"x":8.799982400000005,"y":2.3999951999999922}]} />
<silkscreenpath route={[{"x":-11.200002999999995,"y":1.0174223999999867},{"x":-10.499978999999996,"y":1.0174223999999867},{"x":-10.499978999999996,"y":-2.5999948000000046},{"x":10.299979399999984,"y":-2.5999948000000046},{"x":10.299979399999984,"y":0.9999979999999908},{"x":11.20000300000001,"y":0.9999979999999908}]} />
<silkscreenpath route={[{"x":-11.200002999999995,"y":-3.3999931999999973},{"x":-11.200002999999995,"y":2.3999951999999922},{"x":11.20000300000001,"y":2.3999951999999922},{"x":11.20000300000001,"y":-3.3999931999999973},{"x":-11.200002999999995,"y":-3.3999931999999973}]} />
<fabricationnotepath route={[{"x":10.299979400000012,"y":0.9999979999999908},{"x":11.200002999999995,"y":0.9999979999999908},{"x":11.200002999999995,"y":-3.3999931999999973},{"x":-11.20000300000001,"y":-3.3999931999999973},{"x":-11.20000300000001,"y":1.0174223999999867},{"x":-10.499978999999996,"y":1.0174223999999867},{"x":-10.499978999999996,"y":-2.5999948000000046},{"x":10.299979400000012,"y":-2.5999948000000046},{"x":10.299979400000012,"y":0.9999979999999908}]} strokeWidth="0mm" isFilled hasStroke={false} />
<fabricationnotepath route={[{"x":8.799982400000005,"y":2.3999951999999922},{"x":8.799982400000005,"y":1.7588737999999893},{"x":11.200002999999995,"y":1.7588737999999893},{"x":11.200002999999995,"y":2.3999951999999922},{"x":8.799982400000005,"y":2.3999951999999922}]} strokeWidth="0mm" isFilled hasStroke={false} />
<fabricationnotepath route={[{"x":-7.399985199999989,"y":2.3999951999999922},{"x":-7.399985199999989,"y":1.8673063999999897},{"x":-7.467295199999981,"y":1.7999963999999977},{"x":7.499984999999995,"y":1.7999963999999977},{"x":7.499984999999995,"y":2.3999951999999922},{"x":-7.399985199999989,"y":2.3999951999999922}]} strokeWidth="0mm" isFilled hasStroke={false} />
<fabricationnotepath route={[{"x":-11.20000300000001,"y":1.6999966000000057},{"x":-11.20000300000001,"y":2.3999951999999922},{"x":-8.79998239999999,"y":2.3999951999999922},{"x":-8.79998239999999,"y":1.7512538000000006},{"x":-8.8512396,"y":1.6999966000000057},{"x":-11.20000300000001,"y":1.6999966000000057}]} strokeWidth="0mm" isFilled hasStroke={false} />
<courtyardoutline outline={[{"x":-11.484978800000007,"y":2.665006599999998},{"x":11.514976200000007,"y":2.665006599999998},{"x":11.514976200000007,"y":-3.6349818000000056},{"x":-11.484978800000007,"y":-3.6349818000000056},{"x":-11.484978800000007,"y":2.665006599999998}]} />
      </footprint>}
      cadModel={{
        objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C5359636.obj?uuid=383702b45de5485abf2b4dee7dc607a0",
        stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C5359636.step?uuid=383702b45de5485abf2b4dee7dc607a0",
        pcbRotationOffset: 180,
        modelOriginPosition: { x: 0.014998700000006693, y: -0.48498759999999663, z: 0.09999300000000044 },
      }}
      {...props}
    />
  )
}