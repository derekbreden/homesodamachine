import type { ChipProps } from "@tscircuit/props"

const pinLabels = {
  pin1: ["GND"],
  pin2: ["N","C"],
  pin3: ["WS"],
  pin4: ["CHIPEN"],
  pin5: ["L","R"],
  pin6: ["SCK"],
  pin7: ["SD"],
  pin8: ["VDD"]
} as const

const pinAttributes = {
  pin1: {requiresGround: true},
  pin8: {requiresPower: true}
} as const

export const MSM261S4030H0R = (props: ChipProps<typeof pinLabels>) => {
  return (
    <chip
      pinLabels={pinLabels}
      pinAttributes={pinAttributes}
      supplierPartNumbers={{
  "jlcpcb": [
    "C2840615"
  ]
}}
      manufacturerPartNumber="MSM261S4030H0R"
      footprint={<footprint>
        <smtpad portHints={["pin1"]} pcbX="0.950087mm" pcbY="-1.499997mm" width="1.1999976mm" height="0.7500112mm" shape="rect" />
<smtpad portHints={["pin2"]} pcbX="0.950087mm" pcbY="-0.499999mm" width="1.1999976mm" height="0.7500112mm" shape="rect" />
<smtpad portHints={["pin3"]} pcbX="0.950087mm" pcbY="0.499999mm" width="1.1999976mm" height="0.7500112mm" shape="rect" />
<smtpad portHints={["pin4"]} pcbX="0.950087mm" pcbY="1.499997mm" width="1.1999976mm" height="0.7500112mm" shape="rect" />
<smtpad portHints={["pin5"]} pcbX="-0.949833mm" pcbY="1.499997mm" width="1.1999976mm" height="0.7500112mm" shape="rect" />
<smtpad portHints={["pin6"]} pcbX="-0.949833mm" pcbY="0.499999mm" width="1.1999976mm" height="0.7500112mm" shape="rect" />
<smtpad portHints={["pin7"]} pcbX="-0.949833mm" pcbY="-0.499999mm" width="1.1999976mm" height="0.7500112mm" shape="rect" />
<smtpad portHints={["pin8"]} pcbX="-0.949833mm" pcbY="-1.499997mm" width="1.1999976mm" height="0.7500112mm" shape="rect" />
<silkscreencircle pcbX="-0.000127mm" pcbY="0.999871mm" radius="0.150114mm" />
<silkscreenrect pcbX="0mm" pcbY="0mm" width="3.599942mm" height="4.400042mm" strokeWidth="0.254mm" />
<fabricationnotepath route={[{"x":0.7999729999997953,"y":-1.299997400000052},{"x":0.6999731999998176,"y":-1.299997400000052},{"x":0.8999727999998868,"y":-1.0999977999998691},{"x":0.9999725999998645,"y":-1.0999977999998691},{"x":0.9999725999998645,"y":-1.7999963999999409},{"x":1.19997219999982,"y":-1.7999963999999409},{"x":1.19997219999982,"y":-1.8999962000000323},{"x":0.6999731999998176,"y":-1.8999962000000323},{"x":0.6999731999998176,"y":-1.7999963999999409},{"x":0.8999727999998868,"y":-1.7999963999999409},{"x":0.8999727999998868,"y":-1.299997400000052},{"x":0.7999729999997953,"y":-1.299997400000052}]} strokeWidth="0mm" isFilled hasStroke={false} />
<courtyardoutline outline={[{"x":-1.79983180000022,"y":2.2499959999998964},{"x":1.8000857999998061,"y":2.2499959999998964},{"x":1.8000857999998061,"y":-2.24999600000001},{"x":-1.79983180000022,"y":-2.24999600000001},{"x":-1.79983180000022,"y":2.2499959999998964}]} />
      </footprint>}
      cadModel={{
        objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C2840615.obj?uuid=9eca57fbe4724261b43d5cfa131d2af2",
        stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C2840615.step?uuid=9eca57fbe4724261b43d5cfa131d2af2",
        pcbRotationOffset: 0,
        modelOriginPosition: { x: -0.00010159999987990886, y: 0.000050000000000105516, z: 0 },
      }}
      {...props}
    />
  )
}