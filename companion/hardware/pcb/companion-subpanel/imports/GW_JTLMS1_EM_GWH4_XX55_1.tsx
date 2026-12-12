import type { LedProps } from "@tscircuit/props"

const pinLabels = {
  pin1: ["anode","pos"],
  pin2: ["cathode","neg"]
} as const

export const GW_JTLMS1_EM_GWH4_XX55_1 = (props: LedProps) => {
  const { name = "LED1", ...restProps } = props

  return (
    <led
      name={name}
      pinLabels={pinLabels}
      supplierPartNumbers={{
  "jlcpcb": [
    "C5210950"
  ]
}}
      manufacturerPartNumber="GW JTLMS1.EM-GWH4-XX55-1"
      footprint={<footprint>
        <smtpad portHints={["pin1","anode","pos"]} pcbX="-1.4899767mm" pcbY="0mm" width="1.7999964mm" height="2.1999956mm" shape="rect" />
<smtpad portHints={["pin2","cathode","neg"]} pcbX="1.1899773mm" pcbY="0mm" width="2.3999952mm" height="2.1999956mm" shape="rect" />
<silkscreenpath route={[{"x":-1.8299810999998272,"y":1.3299185999999281},{"x":1.7699863000001415,"y":1.3299185999999281}]} />
<silkscreenpath route={[{"x":1.7699863000001415,"y":-1.3400532000001704},{"x":-1.8299810999998272,"y":-1.3400532000001704}]} />
<fabricationnotepath route={[{"x":1.9600545000000693,"y":-0.09001760000001013},{"x":0.34004250000009506,"y":-0.09001760000001013},{"x":0.34004250000009506,"y":0.07998459999987517},{"x":1.9600545000000693,"y":0.07998459999987517},{"x":1.9600545000000693,"y":-0.09001760000001013}]} strokeWidth="0mm" isFilled hasStroke={false} />
<fabricationnotepath route={[{"x":-1.4199996999999485,"y":0.7619746000000305},{"x":-1.4199996999999485,"y":-0.8580374000000575},{"x":-1.5900018999998338,"y":-0.8580374000000575},{"x":-1.5900018999998338,"y":0.7619746000000305},{"x":-1.4199996999999485,"y":0.7619746000000305}]} strokeWidth="0mm" isFilled hasStroke={false} />
<fabricationnotepath route={[{"x":-0.6999858999998878,"y":-0.08996680000007018},{"x":-2.319972499999949,"y":-0.08996680000007018},{"x":-2.319972499999949,"y":0.08003539999992881},{"x":-0.6999858999998878,"y":0.08003539999992881},{"x":-0.6999858999998878,"y":-0.08996680000007018}]} strokeWidth="0mm" isFilled hasStroke={false} />
<fabricationnotepath route={[{"x":1.720049900000049,"y":-0.8600185999999894},{"x":1.720049900000049,"y":-1.400022599999943},{"x":1.230058500000041,"y":-1.400022599999943},{"x":1.720049900000049,"y":-0.8600185999999894}]} strokeWidth="0mm" isFilled hasStroke={false} />
<courtyardoutline outline={[{"x":-2.6399748999998565,"y":1.6499209999999493},{"x":2.63997489999997,"y":1.6499209999999493},{"x":2.63997489999997,"y":-1.6500734000001103},{"x":-2.6399748999998565,"y":-1.6500734000001103},{"x":-2.6399748999998565,"y":1.6499209999999493}]} />
      </footprint>}
      cadModel={{
        objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C5210950.obj?uuid=d22e3bcdfaad434983a53027722b5a0e",
        stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C5210950.step?uuid=d22e3bcdfaad434983a53027722b5a0e",
        pcbRotationOffset: 0,
        modelOriginPosition: { x: 0.034848799999963376, y: 0.00007619999996677507, z: -0.301 },
      }}
      {...restProps}
    />
  )
}