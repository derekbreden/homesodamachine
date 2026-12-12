import type { ChipProps } from "@tscircuit/props"

const pinLabels = {
  pin1: ["I2C_RST","A1"],
  pin2: ["RSVD4","A2"],
  pin3: ["INT","A3"],
  pin4: ["IOVDD","A4"],
  pin5: ["LPn","A5"],
  pin6: ["RSVD1","A6"],
  pin7: ["RSVD2","A7"],
  pin8: ["AVDD1","B1"],
  pin9: ["THERMALPAD","B4"],
  pin10: ["AVDD2","B7"],
  pin11: ["GND1","C1"],
  pin12: ["RSVD6","C2"],
  pin13: ["SDA","C3"],
  pin14: ["SCL","C4"],
  pin15: ["RSVD5","C5"],
  pin16: ["RSVD3","C6"],
  pin17: ["GND2","C7"]
} as const

export const VL53L5CXV0GC_1 = (props: ChipProps<typeof pinLabels>) => {
  return (
    <chip
      pinLabels={pinLabels}
      supplierPartNumbers={{
  "jlcpcb": [
    "C3178303"
  ]
}}
      manufacturerPartNumber="VL53L5CXV0GC/1"
      footprint={<footprint>
        <smtpad portHints={["pin1"]} pcbX="2.249932mm" pcbY="-1.049909mm" width="0.499999mm" height="0.499999mm" shape="rect" />
<smtpad portHints={["pin2"]} pcbX="1.500124mm" pcbY="-1.049909mm" width="0.499999mm" height="0.499999mm" shape="rect" />
<smtpad portHints={["pin3"]} pcbX="0.750062mm" pcbY="-1.049909mm" width="0.499999mm" height="0.499999mm" shape="rect" />
<smtpad portHints={["pin4"]} pcbX="0mm" pcbY="-1.049909mm" width="0.499999mm" height="0.499999mm" shape="rect" />
<smtpad portHints={["pin5"]} pcbX="-0.750062mm" pcbY="-1.049909mm" width="0.499999mm" height="0.499999mm" shape="rect" />
<smtpad portHints={["pin6"]} pcbX="-1.49987mm" pcbY="-1.049909mm" width="0.499999mm" height="0.499999mm" shape="rect" />
<smtpad portHints={["pin7"]} pcbX="-2.249932mm" pcbY="-1.049909mm" width="0.499999mm" height="0.499999mm" shape="rect" />
<smtpad portHints={["pin8"]} pcbX="2.649982mm" pcbY="0.000127mm" width="0.499999mm" height="0.499999mm" shape="rect" />
<smtpad portHints={["pin9"]} pcbX="0mm" pcbY="0.000127mm" width="2.3159974mm" height="1.1999976mm" shape="rect" />
<smtpad portHints={["pin10"]} pcbX="-2.649982mm" pcbY="0.000127mm" width="0.499999mm" height="0.499999mm" shape="rect" />
<smtpad portHints={["pin11"]} pcbX="2.249932mm" pcbY="1.049909mm" width="0.499999mm" height="0.499999mm" shape="rect" />
<smtpad portHints={["pin12"]} pcbX="1.500124mm" pcbY="1.049909mm" width="0.499999mm" height="0.499999mm" shape="rect" />
<smtpad portHints={["pin13"]} pcbX="0.750062mm" pcbY="1.049909mm" width="0.499999mm" height="0.499999mm" shape="rect" />
<smtpad portHints={["pin14"]} pcbX="0mm" pcbY="1.049909mm" width="0.499999mm" height="0.499999mm" shape="rect" />
<smtpad portHints={["pin15"]} pcbX="-0.750062mm" pcbY="1.049909mm" width="0.499999mm" height="0.499999mm" shape="rect" />
<smtpad portHints={["pin16"]} pcbX="-1.49987mm" pcbY="1.049909mm" width="0.499999mm" height="0.499999mm" shape="rect" />
<smtpad portHints={["pin17"]} pcbX="-2.249932mm" pcbY="1.049909mm" width="0.499999mm" height="0.499999mm" shape="rect" />
<silkscreenpath route={[{"x":2.725064400000065,"y":1.5000223999999207},{"x":3.200069800000051,"y":1.5000223999999207}]} />
<silkscreenpath route={[{"x":-2.7250135999998975,"y":-1.4999715999999808},{"x":-3.19991739999989,"y":-1.4999715999999808},{"x":-3.19991739999989,"y":1.5000223999999207},{"x":-2.725039000000038,"y":1.5000223999999207}]} />
<silkscreenpath route={[{"x":3.200069800000051,"y":1.5000223999999207},{"x":3.200069800000051,"y":-1.4999715999999808},{"x":2.725039000000038,"y":-1.4999715999999808}]} />
<silkscreencircle pcbX="-1.75006mm" pcbY="0.000127mm" radius="0.22352mm" />
<silkscreencircle pcbX="2.2999954mm" pcbY="-1.7999964mm" radius="0.0999998mm" />
<silkscreenrect pcbX="-1.749933mm" pcbY="0mm" width="0.655066mm" height="0.625094mm" strokeWidth="0.0999998mm" />
<silkscreenrect pcbX="1.800098mm" pcbY="0.000127mm" width="0.700024mm" height="1.199896mm" strokeWidth="0.0999998mm" />
<fabricationnotepath route={[{"x":-2.1299931999999444,"y":-0.35994339999990643},{"x":-2.1299931999999444,"y":0.36004499999990003},{"x":-2.0299933999999666,"y":0.36004499999990003},{"x":-2.0299933999999666,"y":-0.35994339999990643},{"x":-2.1299931999999444,"y":-0.35994339999990643}]} strokeWidth="0mm" isFilled hasStroke={false} />
<fabricationnotepath route={[{"x":-2.0299933999999666,"y":-0.35994339999990643},{"x":-1.379982000000041,"y":-0.35994339999990643},{"x":-1.379982000000041,"y":-0.2699512000000368},{"x":-2.0299933999999666,"y":-0.2699512000000368},{"x":-2.0299933999999666,"y":-0.35994339999990643}]} strokeWidth="0mm" isFilled hasStroke={false} />
<fabricationnotepath route={[{"x":-1.4699487999999974,"y":0.3600195999999869},{"x":-2.1199347999998963,"y":0.3600195999999869},{"x":-2.1199347999998963,"y":0.2700527999999167},{"x":-1.4699233999999706,"y":0.2700274000000036},{"x":-1.4699487999999974,"y":0.3600195999999869}]} strokeWidth="0mm" isFilled hasStroke={false} />
<fabricationnotepath route={[{"x":-1.369948999999906,"y":0.36004499999990003},{"x":-1.3699743999999328,"y":-0.3599179999999933},{"x":-1.4699487999999974,"y":-0.3599179999999933},{"x":-1.4699487999999974,"y":0.3600195999999869},{"x":-1.369948999999906,"y":0.36004499999990003}]} strokeWidth="0mm" isFilled hasStroke={false} />
<fabricationnotepath route={[{"x":1.450035200000002,"y":-0.5999480000000403},{"x":1.450035200000002,"y":0.6000495999999202},{"x":2.15003379999996,"y":0.6000495999999202},{"x":2.15003379999996,"y":-0.5999480000000403},{"x":1.450035200000002,"y":-0.5999480000000403}]} strokeWidth="0mm" isFilled hasStroke={false} />
<fabricationnotepath route={[{"x":-3.2499807999998893,"y":1.5000478000000612},{"x":-3.2499807999998893,"y":-1.499946199999954},{"x":-3.049981199999934,"y":-1.499946199999954},{"x":-3.049981199999934,"y":1.5000478000000612},{"x":-3.2499807999998893,"y":1.5000478000000612}]} strokeWidth="0mm" isFilled hasStroke={false} />
<fabricationnotepath route={[{"x":3.250006199999916,"y":1.5000478000000612},{"x":3.250006199999916,"y":-1.499946199999954},{"x":3.0500065999999606,"y":-1.499946199999954},{"x":3.0500065999999606,"y":1.5000478000000612},{"x":3.250006199999916,"y":1.5000478000000612}]} strokeWidth="0mm" isFilled hasStroke={false} />
<fabricationnotepath route={[{"x":3.0500065999999606,"y":1.5000478000000612},{"x":-3.049981199999934,"y":1.5000478000000612},{"x":-3.049981199999934,"y":1.300048199999992},{"x":3.0500065999999606,"y":1.300048199999992},{"x":3.0500065999999606,"y":1.5000478000000612}]} strokeWidth="0mm" isFilled hasStroke={false} />
<fabricationnotepath route={[{"x":-3.049981199999934,"y":-1.499946199999954},{"x":3.0500065999999606,"y":-1.499946199999954},{"x":3.0500065999999606,"y":-1.2999465999999984},{"x":-3.049981199999934,"y":-1.2999465999999984},{"x":-3.049981199999934,"y":-1.499946199999954}]} strokeWidth="0mm" isFilled hasStroke={false} />
<courtyardoutline outline={[{"x":-3.454971999999998,"y":1.7650337999998555},{"x":3.4550228000000516,"y":1.7650337999998555},{"x":3.4550228000000516,"y":-1.7649830000000293},{"x":-3.454971999999998,"y":-1.7649830000000293},{"x":-3.454971999999998,"y":1.7650337999998555}]} />
      </footprint>}
      cadModel={{
        objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C3178303.obj?uuid=73448b7cd0634db68a08da4d1523c6da",
        stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C3178303.step?uuid=73448b7cd0634db68a08da4d1523c6da",
        pcbRotationOffset: 0,
        modelOriginPosition: { x: 0.00497460000008676, y: -0.000025399999913133797, z: 0 },
      }}
      {...props}
    />
  )
}