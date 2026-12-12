import type { ChipProps } from "@tscircuit/props"

const pinLabels = {
  pin1: ["N_RESET"],
  pin2: ["GND"],
  pin3: ["N_MR"],
  pin4: ["WDI"],
  pin5: ["VDD"]
} as const

const pinAttributes = {
  pin2: {requiresGround: true},
  pin5: {requiresPower: true}
} as const

export const TPS3823_33DBVR = (props: ChipProps<typeof pinLabels>) => {
  return (
    <chip
      pinLabels={pinLabels}
      pinAttributes={pinAttributes}
      supplierPartNumbers={{
  "jlcpcb": [
    "C7719"
  ]
}}
      manufacturerPartNumber="TPS3823-33DBVR"
      footprint={<footprint>
        <smtpad portHints={["pin1"]} pcbX="-0.94996mm" pcbY="-1.15817015mm" width="0.4899914mm" height="1.1569954mm" shape="rect" />
<smtpad portHints={["pin2"]} pcbX="0mm" pcbY="-1.15817015mm" width="0.4899914mm" height="1.1569954mm" shape="rect" />
<smtpad portHints={["pin3"]} pcbX="0.94996mm" pcbY="-1.15817015mm" width="0.4899914mm" height="1.1569954mm" shape="rect" />
<smtpad portHints={["pin4"]} pcbX="0.94996mm" pcbY="1.14916585mm" width="0.4899914mm" height="1.175004mm" shape="rect" />
<smtpad portHints={["pin5"]} pcbX="-0.94996mm" pcbY="1.14916585mm" width="0.4899914mm" height="1.175004mm" shape="rect" />
<silkscreenpath route={[{"x":-1.5262098000000606,"y":-0.8557069500000125},{"x":-1.5262098000000606,"y":0.8467026499999974}]} />
<silkscreenpath route={[{"x":1.5262097999998332,"y":-0.8557069500000125},{"x":1.5262097999998332,"y":0.8467026499999974}]} />
<silkscreenpath route={[{"x":0.4764023999998699,"y":0.8467026499999974},{"x":-0.4764023999999836,"y":0.8467026499999974}]} />
<silkscreencircle pcbX="-1.651mm" pcbY="-1.14750215mm" radius="0.150114mm" />
<courtyardoutline outline={[{"x":-1.6999843999999484,"y":1.9866678500000035},{"x":1.7000097999999753,"y":1.9866678500000035},{"x":1.7000097999999753,"y":-1.9866678499998898},{"x":-1.6999843999999484,"y":-1.9866678499998898},{"x":-1.6999843999999484,"y":1.9866678500000035}]} />
      </footprint>}
      cadModel={{
        objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C7719.obj?uuid=460193f9bf2d42e58cf3c2f675b07dc6",
        stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C7719.step?uuid=460193f9bf2d42e58cf3c2f675b07dc6",
        pcbRotationOffset: 90,
        modelOriginPosition: { x: 0.004489450000050965, y: 0.000012700000070253736, z: -0.049083 },
      }}
      {...props}
    />
  )
}