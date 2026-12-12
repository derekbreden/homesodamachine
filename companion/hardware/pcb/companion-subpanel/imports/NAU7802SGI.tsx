import type { ChipProps } from "@tscircuit/props"

const pinLabels = {
  pin1: ["REFP"],
  pin2: ["VIN1N"],
  pin3: ["VIN1P"],
  pin4: ["VIN2N"],
  pin5: ["VIN2P"],
  pin6: ["VBG"],
  pin7: ["REFN"],
  pin8: ["AVSS"],
  pin9: ["DVSS"],
  pin10: ["XIN"],
  pin11: ["XOUT"],
  pin12: ["DRDY"],
  pin13: ["SCLK"],
  pin14: ["SDIO"],
  pin15: ["DVDD"],
  pin16: ["AVDD","LDO"]
} as const

export const NAU7802SGI = (props: ChipProps<typeof pinLabels>) => {
  return (
    <chip
      pinLabels={pinLabels}
      supplierPartNumbers={{
  "jlcpcb": [
    "C2614351"
  ]
}}
      manufacturerPartNumber="NAU7802SGI"
      footprint={<footprint>
        <smtpad portHints={["pin1"]} pcbX="-4.445mm" pcbY="-2.769108mm" width="0.5739892mm" height="2.0379944mm" radius="0.2869946mm" shape="pill" />
<smtpad portHints={["pin2"]} pcbX="-3.175mm" pcbY="-2.769108mm" width="0.5739892mm" height="2.0379944mm" radius="0.2869946mm" shape="pill" />
<smtpad portHints={["pin3"]} pcbX="-1.905mm" pcbY="-2.769108mm" width="0.5739892mm" height="2.0379944mm" radius="0.2869946mm" shape="pill" />
<smtpad portHints={["pin4"]} pcbX="-0.635mm" pcbY="-2.769108mm" width="0.5739892mm" height="2.0379944mm" radius="0.2869946mm" shape="pill" />
<smtpad portHints={["pin5"]} pcbX="0.635mm" pcbY="-2.769108mm" width="0.5739892mm" height="2.0379944mm" radius="0.2869946mm" shape="pill" />
<smtpad portHints={["pin6"]} pcbX="1.905mm" pcbY="-2.769108mm" width="0.5739892mm" height="2.0379944mm" radius="0.2869946mm" shape="pill" />
<smtpad portHints={["pin7"]} pcbX="3.175mm" pcbY="-2.769108mm" width="0.5739892mm" height="2.0379944mm" radius="0.2869946mm" shape="pill" />
<smtpad portHints={["pin8"]} pcbX="4.445mm" pcbY="-2.769108mm" width="0.5739892mm" height="2.0379944mm" radius="0.2869946mm" shape="pill" />
<smtpad portHints={["pin16"]} pcbX="-4.445mm" pcbY="2.769108mm" width="0.5739892mm" height="2.0379944mm" radius="0.2869946mm" shape="pill" />
<smtpad portHints={["pin15"]} pcbX="-3.175mm" pcbY="2.769108mm" width="0.5739892mm" height="2.0379944mm" radius="0.2869946mm" shape="pill" />
<smtpad portHints={["pin14"]} pcbX="-1.905mm" pcbY="2.769108mm" width="0.5739892mm" height="2.0379944mm" radius="0.2869946mm" shape="pill" />
<smtpad portHints={["pin13"]} pcbX="-0.635mm" pcbY="2.769108mm" width="0.5739892mm" height="2.0379944mm" radius="0.2869946mm" shape="pill" />
<smtpad portHints={["pin12"]} pcbX="0.635mm" pcbY="2.769108mm" width="0.5739892mm" height="2.0379944mm" radius="0.2869946mm" shape="pill" />
<smtpad portHints={["pin11"]} pcbX="1.905mm" pcbY="2.769108mm" width="0.5739892mm" height="2.0379944mm" radius="0.2869946mm" shape="pill" />
<smtpad portHints={["pin10"]} pcbX="3.175mm" pcbY="2.769108mm" width="0.5739892mm" height="2.0379944mm" radius="0.2869946mm" shape="pill" />
<smtpad portHints={["pin9"]} pcbX="4.445mm" pcbY="2.769108mm" width="0.5739892mm" height="2.0379944mm" radius="0.2869946mm" shape="pill" />
<silkscreenpath route={[{"x":-5.025999599999977,"y":-1.5214091999999937},{"x":-5.026202800000078,"y":1.5214092000001074},{"x":5.0262027999999646,"y":1.5214092000001074},{"x":5.0262027999999646,"y":-1.5214091999999937},{"x":-5.026202800000078,"y":-1.5214091999999937}]} />
<silkscreencircle pcbX="-4.445mm" pcbY="-0.769112mm" radius="0.150114mm" />
<silkscreencircle pcbX="-5.184394mm" pcbY="-2.769108mm" radius="0.150114mm" />
<courtyardoutline outline={[{"x":-5.19997740000008,"y":4.038105200000018},{"x":5.200002799999993,"y":4.038105200000018},{"x":5.200002799999993,"y":-4.0381051999999045},{"x":-5.19997740000008,"y":-4.0381051999999045},{"x":-5.19997740000008,"y":4.038105200000018}]} />
      </footprint>}
      cadModel={{
        objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C2614351.obj?uuid=4032c2dd225248d78b434b8d8cc76e9d",
        stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C2614351.step?uuid=4032c2dd225248d78b434b8d8cc76e9d",
        pcbRotationOffset: 0,
        modelOriginPosition: { x: -0.000012699999842880061, y: 0, z: -0.8625 },
      }}
      {...props}
    />
  )
}