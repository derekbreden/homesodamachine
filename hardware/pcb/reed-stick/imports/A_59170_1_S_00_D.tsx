import type { ChipProps } from "@tscircuit/props"

const pinLabels = {
  pin1: ["pin1"],
  pin2: ["pin2"]
} as const

export const A_59170_1_S_00_D = (props: ChipProps<typeof pinLabels>) => {
  return (
    <chip
      pinLabels={pinLabels}
      supplierPartNumbers={{
  "jlcpcb": [
    "C315909"
  ]
}}
      manufacturerPartNumber="A_59170_1_S_00_D"
      footprint={<footprint>
        <smtpad portHints={["pin1"]} pcbX="-7.800086mm" pcbY="0mm" width="2.499995mm" height="1.1999976mm" shape="rect" />
<smtpad portHints={["pin2"]} pcbX="7.800086mm" pcbY="0mm" width="2.499995mm" height="1.1999976mm" shape="rect" />
<silkscreenpath route={[{"x":-5.800013799999988,"y":1.450009800000089},{"x":5.800013799999988,"y":1.450009800000089}]} />
<silkscreenpath route={[{"x":5.800013799999988,"y":1.450009800000089},{"x":5.800013799999988,"y":-1.4500097999999753}]} />
<silkscreenpath route={[{"x":5.800013799999988,"y":-1.4500097999999753},{"x":-5.800013799999988,"y":-1.4500097999999753}]} />
<silkscreenpath route={[{"x":-5.800013799999988,"y":-1.4500097999999753},{"x":-5.800013799999988,"y":1.450009800000089}]} />
<courtyardoutline outline={[{"x":-9.292400000000043,"y":1.6977999999999156},{"x":9.317800000000034,"y":1.6977999999999156},{"x":9.317800000000034,"y":-1.6978000000000293},{"x":-9.292400000000043,"y":-1.6978000000000293},{"x":-9.292400000000043,"y":1.6977999999999156}]} />
      </footprint>}
      cadModel={{
        objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C315909.obj?uuid=0f72386ff2ed4a13b38780b5696b3b40",
        stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C315909.step?uuid=0f72386ff2ed4a13b38780b5696b3b40",
        pcbRotationOffset: 0,
        modelOriginPosition: { x: 0, y: 0, z: 0 },
      }}
      {...props}
    />
  )
}
