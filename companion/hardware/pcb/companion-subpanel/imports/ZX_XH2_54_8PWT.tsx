import type { ChipProps } from "@tscircuit/props"

const pinLabels = {
  pin1: ["pin1"],
  pin2: ["pin2"],
  pin3: ["pin3"],
  pin4: ["pin4"],
  pin5: ["pin5"],
  pin6: ["pin6"],
  pin7: ["pin7"],
  pin8: ["pin8"],
  pin9: ["pin9"],
  pin10: ["pin10"]
} as const

export const ZX_XH2_54_8PWT = (props: ChipProps<typeof pinLabels>) => {
  return (
    <chip
      pinLabels={pinLabels}
      supplierPartNumbers={{
  "jlcpcb": [
    "C7429677"
  ]
}}
      manufacturerPartNumber="ZX-XH2.54-8PWT"
      footprint={<footprint>
        <smtpad portHints={["pin1"]} pcbX="-8.750046mm" pcbY="3.700018mm" width="1.499997mm" height="3.499993mm" shape="rect" />
<smtpad portHints={["pin2"]} pcbX="-6.249924mm" pcbY="3.700018mm" width="1.499997mm" height="3.499993mm" shape="rect" />
<smtpad portHints={["pin3"]} pcbX="-3.750056mm" pcbY="3.700018mm" width="1.499997mm" height="3.499993mm" shape="rect" />
<smtpad portHints={["pin4"]} pcbX="-1.249934mm" pcbY="3.700018mm" width="1.499997mm" height="3.499993mm" shape="rect" />
<smtpad portHints={["pin5"]} pcbX="1.249934mm" pcbY="3.700018mm" width="1.499997mm" height="3.499993mm" shape="rect" />
<smtpad portHints={["pin6"]} pcbX="3.750056mm" pcbY="3.700018mm" width="1.499997mm" height="3.499993mm" shape="rect" />
<smtpad portHints={["pin7"]} pcbX="6.249924mm" pcbY="3.700018mm" width="1.499997mm" height="3.499993mm" shape="rect" />
<smtpad portHints={["pin8"]} pcbX="8.750046mm" pcbY="3.700018mm" width="1.499997mm" height="3.499993mm" shape="rect" />
<smtpad portHints={["pin9"]} pcbX="11.729974mm" pcbY="-3.700018mm" width="1.499997mm" height="3.499993mm" shape="rect" />
<smtpad portHints={["pin10"]} pcbX="-11.729974mm" pcbY="-3.700018mm" width="1.499997mm" height="3.499993mm" shape="rect" />
<silkscreenpath route={[{"x":10.748772000000145,"y":-5.466994399999976},{"x":-10.749559399999953,"y":-5.466994399999976}]} />
<silkscreenpath route={[{"x":-11.684050799999795,"y":3.6829999999999927},{"x":-11.684050799999795,"y":1.6510000000000673},{"x":-12.573050799999919,"y":1.6510000000000673},{"x":-12.573050799999919,"y":-1.7386299999999437}]} />
<silkscreenpath route={[{"x":11.68389840000009,"y":3.6829999999999927},{"x":11.68389840000009,"y":1.6510000000000673},{"x":12.572898400000213,"y":1.6510000000000673},{"x":12.572898400000213,"y":-1.7386046000000306}]} />
<silkscreenpath route={[{"x":9.731070199999976,"y":3.6829999999999927},{"x":11.68389840000009,"y":3.6829999999999927}]} />
<silkscreenpath route={[{"x":7.2310752000000775,"y":3.6829999999999927},{"x":7.768793200000118,"y":3.6829999999999927}]} />
<silkscreenpath route={[{"x":4.731080199999951,"y":3.6829999999999927},{"x":5.268798199999992,"y":3.6829999999999927}]} />
<silkscreenpath route={[{"x":2.2310852000000523,"y":3.6829999999999927},{"x":2.768803200000093,"y":3.6829999999999927}]} />
<silkscreenpath route={[{"x":-0.26890979999984665,"y":3.6829999999999927},{"x":0.2688082000001941,"y":3.6829999999999927}]} />
<silkscreenpath route={[{"x":-2.768904799999973,"y":3.6829999999999927},{"x":-2.231186799999932,"y":3.6829999999999927}]} />
<silkscreenpath route={[{"x":-5.268899799999872,"y":3.6829999999999927},{"x":-4.731181799999945,"y":3.6829999999999927}]} />
<silkscreenpath route={[{"x":-7.768920199999911,"y":3.6829999999999927},{"x":-7.231176799999844,"y":3.6829999999999927}]} />
<silkscreenpath route={[{"x":-11.684050799999795,"y":3.6829999999999927},{"x":-9.73117179999997,"y":3.6829999999999927}]} />
<silkscreencircle pcbX="-10.287mm" pcbY="4.572mm" radius="0.179578mm" />
<courtyardoutline outline={[{"x":-12.750051199999916,"y":5.700014499999952},{"x":12.749898799999983,"y":5.700014499999952},{"x":12.749898799999983,"y":-5.700014499999952},{"x":-12.750051199999916,"y":-5.700014499999952},{"x":-12.750051199999916,"y":5.700014499999952}]} />
      </footprint>}
      cadModel={{
        objUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C7429677.obj?uuid=e57858386bc3432caddff4b317eaa432",
        stepUrl: "https://modelcdn.tscircuit.com/easyeda_models/assets/C7429677.step?uuid=e57858386bc3432caddff4b317eaa432",
        pcbRotationOffset: 0,
        modelOriginPosition: { x: 0.00007619999973940139, y: -0.000012700000070253736, z: -0.4 },
      }}
      {...props}
    />
  )
}