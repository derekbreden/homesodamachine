import type { ChipProps } from "@tscircuit/props"

const pinLabels = {
  pin1: ["pin1"],
  pin2: ["pin2"],
  pin3: ["pin3"],
  pin4: ["pin4"],
  pin5: ["pin5"]
} as const

export const ZX_XH2_54_3PWT = (props: ChipProps<typeof pinLabels>) => {
  return (
    <chip
      pinLabels={pinLabels}
      supplierPartNumbers={{
  "jlcpcb": [
    "C7429672"
  ]
}}
      manufacturerPartNumber="ZX-XH2.54-3PWT"
      footprint={<footprint>
        <smtpad portHints={["pin1"]} pcbX="-2.54mm" pcbY="3.74994805mm" width="1.1999976mm" height="3.999992mm" shape="rect" />
<smtpad portHints={["pin2"]} pcbX="0mm" pcbY="3.74994805mm" width="1.1999976mm" height="3.999992mm" shape="rect" />
<smtpad portHints={["pin4"]} pcbX="-5.739892mm" pcbY="-3.79994795mm" width="1.7999964mm" height="3.8999922mm" shape="rect" />
<smtpad portHints={["pin3"]} pcbX="2.54mm" pcbY="3.74994805mm" width="1.1999976mm" height="3.999992mm" shape="rect" />
<smtpad portHints={["pin5"]} pcbX="5.739892mm" pcbY="-3.79994795mm" width="1.7999964mm" height="3.8999922mm" shape="rect" />
<silkscreenpath route={[{"x":2.0766278000000966,"y":-5.600071349999894},{"x":4.608855400000039,"y":-5.600071349999894}]} />
<silkscreenpath route={[{"x":-4.996179999999981,"y":-0.04989194999996016},{"x":-4.996179999999981,"y":2.200548050000066},{"x":-5.0190399999999045,"y":2.200548050000066}]} />
<silkscreenpath route={[{"x":-3.371138799999926,"y":2.199938449999877},{"x":-5.020005200000014,"y":2.199938449999877}]} />
<silkscreenpath route={[{"x":3.3711388000000397,"y":2.199938449999877},{"x":5.020005200000128,"y":2.199938449999877}]} />
<silkscreenpath route={[{"x":0.8311387999999624,"y":2.199938449999877},{"x":1.7088612000000012,"y":2.199938449999877}]} />
<silkscreenpath route={[{"x":6.269990000000121,"y":-0.049968149999926936},{"x":6.269990000000121,"y":-1.6187991499999725}]} />
<silkscreenpath route={[{"x":5.020005200000128,"y":-0.049968149999926936},{"x":5.020005200000128,"y":-1.6187991499999725}]} />
<silkscreenpath route={[{"x":6.269990000000121,"y":-0.049968149999926936},{"x":5.020005200000128,"y":-0.049968149999926936}]} />
<silkscreenpath route={[{"x":5.020005200000128,"y":-0.049968149999926936},{"x":5.020005200000128,"y":2.199938449999877}]} />
<silkscreenpath route={[{"x":-4.994986199999971,"y":-0.049968149999926936},{"x":-4.994986199999971,"y":-1.6187991499999725}]} />
<silkscreenpath route={[{"x":-4.994986199999971,"y":-0.049968149999926936},{"x":-6.269990000000007,"y":-0.049968149999926936},{"x":-6.269990000000007,"y":-1.6187991499999725}]} />
<silkscreenpath route={[{"x":-4.616627799999833,"y":-5.600071349999894},{"x":2.0766278000000966,"y":-5.600071349999894}]} />
<silkscreenpath route={[{"x":-0.8311387999998487,"y":2.199938449999877},{"x":-1.7088611999998875,"y":2.199938449999877}]} />
<fabricationnotepath route={[{"x":-3.047999999999888,"y":0.43905805000008513},{"x":-2.158999999999878,"y":0.43905805000008513},{"x":-2.0319999999999254,"y":0.43905805000008513},{"x":-2.5399999999999636,"y":1.5820580500000005},{"x":-3.047999999999888,"y":0.43905805000008513}]} strokeWidth="0mm" isFilled hasStroke={false} />
<courtyardoutline outline={[{"x":-6.889890199999854,"y":5.999944050000067},{"x":6.889890199999968,"y":5.999944050000067},{"x":6.889890199999968,"y":-5.999944050000067},{"x":-6.889890199999854,"y":-5.999944050000067},{"x":-6.889890199999854,"y":5.999944050000067}]} />
      </footprint>}
      cadModel={{
        objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C7429672.obj?uuid=f2da0badb0de4627928418adf3571f7c",
        stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C7429672.step?uuid=f2da0badb0de4627928418adf3571f7c",
        pcbRotationOffset: 0,
        modelOriginPosition: { x: -0.000012700000070253736, y: 0.3050095499999088, z: -0.41 },
      }}
      {...props}
    />
  )
}