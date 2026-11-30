// Visual figures and charts for /why, keyed by `{{fig:name}}` lines in marketing/why.md.
//
// Each SVG uses the Big Blue interior palette (--brand-navy, --brand-blue,
// --brand-orange, --text-2, --border) and pairs colour with position, stroke style,
// or glyph marks so every chart remains clear without relying on colour alone.

const CO2_SOLUBILITY_SVG = (() => {
  // Exact Weiss (1974) equilibrium CO2 solubility multiplied by 0.72 delivered in-glass
  // retention (accounting for pour and transfer loss) at 55 psig and 40 psig.
  const x = (t) => (64 + (t / 25) * 524).toFixed(1);
  const y = (v) => (224 - ((v - 1.5) / 5.0) * 186).toFixed(1);
  const pts55 = [[0, 5.73], [2, 5.29], [4, 4.91], [8, 4.24], [12, 3.70], [16, 3.26], [20, 2.89], [22, 2.72], [25, 2.51]];
  const pts40 = [[0, 4.51], [2, 4.17], [4, 3.87], [8, 3.34], [12, 2.92], [16, 2.57], [20, 2.27], [22, 2.15], [25, 1.97]];
  const pathOf = (pts) => pts.map(([t, v], i) => `${i ? "L" : "M"}${x(t)} ${y(v)}`).join(" ");

  const gridY = [2, 3, 4, 5, 6].map((v) => `
    <line x1="64" y1="${y(v)}" x2="588" y2="${y(v)}" stroke="#dce5f4" stroke-width="1"/>
    <text x="54" y="${y(v)}" text-anchor="end" dominant-baseline="middle" class="wf-axis">${v}</text>`).join("");
  const gridX = [0, 5, 10, 15, 20, 25].map((t) => `
    <line x1="${x(t)}" y1="224" x2="${x(t)}" y2="230" stroke="#9eb3d6" stroke-width="1"/>
    <text x="${x(t)}" y="246" text-anchor="middle" class="wf-axis">${t} °C</text>`).join("");

  return `<svg viewBox="0 0 640 286" class="wf-svg" role="img" aria-label="Delivered carbonation in the glass versus water temperature from 0 to 25 degrees Celsius: chilled water at 2 degrees holds roughly 5.3 volumes at 55 psi, compared with 2.7 volumes at 22 degrees room temperature, below a commercial soda can at 3.5 to 4.0 volumes.">
    <!-- Commercial can target band: 3.5 to 4.0 vol -->
    <rect x="64" y="${y(4.0)}" width="524" height="${(Number(y(3.5)) - Number(y(4.0))).toFixed(1)}" fill="#e8effc"/>
    <line x1="64" y1="${y(4.0)}" x2="588" y2="${y(4.0)}" stroke="#94b0e6" stroke-width="1" stroke-dasharray="4 4"/>
    <line x1="64" y1="${y(3.5)}" x2="588" y2="${y(3.5)}" stroke="#94b0e6" stroke-width="1" stroke-dasharray="4 4"/>
    <text x="582" y="${(Number(y(3.75)) + 1).toFixed(1)}" text-anchor="end" dominant-baseline="middle" class="wf-band">Commercial can (3.5–4.0 vol)</text>

    <!-- Operating temperature zones -->
    <rect x="${x(1)}" y="38" width="${(Number(x(3)) - Number(x(1))).toFixed(1)}" height="186" fill="#1749d1" fill-opacity="0.08"/>
    <text x="${x(2)}" y="27" text-anchor="middle" class="wf-zone wf-zone-cold">Chilled (1–3 °C)</text>

    <rect x="${x(20)}" y="38" width="${(Number(x(22.5)) - Number(x(20))).toFixed(1)}" height="186" fill="#ff9152" fill-opacity="0.14"/>
    <text x="${x(21.25)}" y="27" text-anchor="middle" class="wf-zone wf-zone-warm">Room tap (20–22 °C)</text>

    ${gridY}
    ${gridX}
    <line x1="64" y1="38" x2="64" y2="224" stroke="#9eb3d6" stroke-width="1.2"/>
    <line x1="64" y1="224" x2="588" y2="224" stroke="#9eb3d6" stroke-width="1.2"/>

    <text x="18" y="131" transform="rotate(-90 18 131)" text-anchor="middle" class="wf-axis-title">In-glass CO₂ (volumes)</text>
    <text x="326" y="270" text-anchor="middle" class="wf-axis-title">Water temperature before carbonation</text>

    <!-- 40 psi dashed curve -->
    <path d="${pathOf(pts40)}" fill="none" stroke="#6f86ae" stroke-width="2" stroke-dasharray="5 4" stroke-linecap="round"/>
    <text x="155" y="${(Number(y(3.15)) + 12).toFixed(1)}" class="wf-sub wf-halo">40 psi feed</text>

    <!-- 55 psi primary curve -->
    <path d="${pathOf(pts55)}" fill="none" stroke="#1749d1" stroke-width="3" stroke-linecap="round" stroke-linejoin="round"/>
    <text x="275" y="${(Number(y(4.05)) - 14).toFixed(1)}" class="wf-label-blue wf-halo">55 psi feed</text>

    <!-- Cold highlight dot & clean upper-right callout -->
    <circle cx="${x(2)}" cy="${y(5.29)}" r="5.5" fill="#1749d1" stroke="#fff" stroke-width="2"/>
    <text x="${(Number(x(2)) + 16).toFixed(1)}" y="${(Number(y(5.29)) - 17).toFixed(1)}" class="wf-callout-blue wf-halo">~5.3 vol at 2 °C</text>
    <text x="${(Number(x(2)) + 16).toFixed(1)}" y="${(Number(y(5.29)) - 2).toFixed(1)}" class="wf-sub wf-halo">Stronger than a can</text>

    <!-- Warm highlight dot & clean lower callout below 40 psi line -->
    <line x1="${x(22)}" y1="${(Number(y(2.72)) + 7).toFixed(1)}" x2="${x(22)}" y2="206" stroke="#d45d1a" stroke-width="1.2" stroke-dasharray="2 2"/>
    <circle cx="${x(22)}" cy="${y(2.72)}" r="5.5" fill="#d45d1a" stroke="#fff" stroke-width="2"/>
    <text x="${(Number(x(22)) - 6).toFixed(1)}" y="216" text-anchor="end" class="wf-callout-warm wf-halo">~2.7 vol at 22 °C — half the fizz</text>
  </svg>`;
})();

const ALTERNATIVES_MATRIX_HTML = (() => {
  const ok = (text) => `<span class="wm-cell wm-ok"><span class="wm-glyph" aria-hidden="true">✓</span><span>${text}</span></span>`;
  const mid = (text) => `<span class="wm-cell wm-mid"><span class="wm-glyph" aria-hidden="true">△</span><span>${text}</span></span>`;
  const no = (text) => `<span class="wm-cell wm-no"><span class="wm-glyph" aria-hidden="true">✕</span><span>${text}</span></span>`;
  const bar = (sec, pct, cls) => `<span class="wm-bar-wrap"><span class="wm-bar-track"><i class="wm-bar-fill ${cls}" style="width:${pct}%"></i></span><span class="wm-bar-val">${sec}</span></span>`;

  return `<div class="wm-scroll" role="region" aria-label="Comparison of five home soda architectures">
    <table class="wm-table">
      <thead>
        <tr>
          <th scope="col">Factor</th>
          <th scope="col" class="wm-ours">This appliance</th>
          <th scope="col">Unchilled countertop</th>
          <th scope="col">90 s instant Peltier</th>
          <th scope="col">$500 mini-compressor</th>
          <th scope="col">Home bar-gun kit</th>
        </tr>
      </thead>
      <tbody>
        <tr>
          <th scope="row">12 oz pour time</th>
          <td class="wm-ours">${bar("~8 s", 12, "is-ours")}</td>
          <td>${bar("~15 s", 20, "is-mid")}</td>
          <td>${bar("90 s", 100, "is-warn")}</td>
          <td>${bar("~12 s", 16, "is-mid")}</td>
          <td>${bar("~8 s", 12, "is-mid")}</td>
        </tr>
        <tr>
          <th scope="row">Active chilling</th>
          <td class="wm-ours">${ok("Built-in")}</td>
          <td>${no("Fridge / ice")}</td>
          <td>${ok("Built-in")}</td>
          <td>${ok("Built-in")}</td>
          <td>${ok("Remote chiller")}</td>
        </tr>
        <tr>
          <th scope="row">Water refills / yr</th>
          <td class="wm-ours">${ok("0 (plumbed)")}</td>
          <td>${no("~260 fills")}</td>
          <td>${no("~260 fills")}</td>
          <td>${no("~260 fills")}</td>
          <td>${ok("0 (plumbed)")}</td>
        </tr>
        <tr>
          <th scope="row">CO₂ swaps / yr</th>
          <td class="wm-ours">${ok("2–3 (5 lb)")}</td>
          <td>${no("15–22 (60L)")}</td>
          <td>${no("15–22 (60L)")}</td>
          <td>${no("15–22 (60L)")}</td>
          <td>${ok("2–3 (5 lb)")}</td>
        </tr>
        <tr>
          <th scope="row">Countertop space</th>
          <td class="wm-ours">${ok("Faucet only")}</td>
          <td>${mid("Counter box")}</td>
          <td>${no("Box + hot exhaust")}</td>
          <td>${no("16 lb box + hum")}</td>
          <td>${mid("Coiled bar gun")}</td>
        </tr>
        <tr>
          <th scope="row">Pepsi concentrates</th>
          <td class="wm-ours">${ok("440 mL retail")}</td>
          <td>${ok("440 mL (Fountain)")}</td>
          <td>${ok("440 mL retail")}</td>
          <td>${ok("440 mL retail")}</td>
          <td>${no("Restricted BiB")}</td>
        </tr>
      </tbody>
    </table>
  </div>`;
})();

const COUNTERTOP_CHORES_SVG = (() => {
  // 18 canister glyphs (2 rows of 9) for 60L countertop vs 2.5 tank glyphs for 5 lb under-sink.
  let smallCans = "";
  for (let i = 0; i < 18; i++) {
    const col = i % 9;
    const row = Math.floor(i / 9);
    const cx = 24 + col * 29;
    const cy = 54 + row * 40;
    smallCans += `<g transform="translate(${cx},${cy})">
      <rect x="4" y="0" width="8" height="4" rx="1.5" fill="#d45d1a"/>
      <rect x="0" y="4" width="16" height="24" rx="3" fill="#ffefe5" stroke="#d45d1a" stroke-width="1.5"/>
    </g>`;
  }

  let bigTanks = "";
  for (let i = 0; i < 3; i++) {
    const cx = 24 + i * 36;
    const cy = 158;
    const dash = i === 2 ? ' stroke-dasharray="3 2" fill-opacity="0.45"' : "";
    bigTanks += `<g transform="translate(${cx},${cy})">
      <rect x="8" y="0" width="10" height="5" rx="1.5" fill="#1749d1"${dash}/>
      <rect x="0" y="5" width="26" height="36" rx="5" fill="#dce6ff" stroke="#1749d1" stroke-width="1.8"${dash}/>
    </g>`;
  }

  // Right panel annual spend bars (max $500 -> 216 px)
  const barW = (usd) => ((usd / 500) * 216).toFixed(1);
  return `<svg viewBox="0 0 640 248" class="wf-svg" role="img" aria-label="At 3 drinks per day, a 60-liter countertop cylinder requires roughly 18 swaps and 225 to 500 dollars per year in CO2 plus roughly 260 water-tank refills, compared with 2 to 3 refills and 50 to 75 dollars per year on a plumbed 5-pound cylinder.">
    <!-- Left panel -->
    <text x="24" y="24" class="wf-title">CO₂ swaps per year (3 drinks/day)</text>
    <text x="24" y="42" class="wf-sub">60L countertop canisters · ~15–22 swaps/yr</text>
    ${smallCans}

    <text x="24" y="148" class="wf-label-blue">5 lb under-sink tank · 2–3 fills/yr</text>
    ${bigTanks}
    <text x="140" y="180" class="wf-sub">0 water-tank refills/yr</text>
    <text x="140" y="196" class="wf-sub">(vs. ~260 on a 48 oz tank)</text>

    <!-- Divider -->
    <line x1="326" y1="16" x2="326" y2="232" stroke="#dce5f4" stroke-width="1"/>

    <!-- Right panel -->
    <text x="348" y="24" class="wf-title">Annual CO₂ spend (1,095 drinks)</text>

    <!-- Ninja 60L -->
    <text x="348" y="58" class="wf-bar-label">Ninja 60L canisters</text>
    <rect x="348" y="66" width="${barW(500)}" height="22" rx="3" fill="#ffefe5"/>
    <rect x="348" y="66" width="${barW(330)}" height="22" rx="3" fill="#ff9152"/>
    <line x1="${(348 + Number(barW(500))).toFixed(1)}" y1="64" x2="${(348 + Number(barW(500))).toFixed(1)}" y2="90" stroke="#d45d1a" stroke-width="1.5"/>
    <text x="356" y="81" class="wf-bar-in">$330–$500 / yr</text>

    <!-- SodaStream 60L -->
    <text x="348" y="118" class="wf-bar-label">SodaStream 60L exchanges</text>
    <rect x="348" y="126" width="${barW(330)}" height="22" rx="3" fill="#e6eefc"/>
    <rect x="348" y="126" width="${barW(225)}" height="22" rx="3" fill="#6f86ae"/>
    <line x1="${(348 + Number(barW(330))).toFixed(1)}" y1="124" x2="${(348 + Number(barW(330))).toFixed(1)}" y2="150" stroke="#3f557e" stroke-width="1.5"/>
    <text x="${(348 + Number(barW(330)) + 8).toFixed(1)}" y="141" class="wf-sub">$225–$330</text>

    <!-- 5 lb tank -->
    <text x="348" y="178" class="wf-label-blue">5 lb CGA-320 local refill</text>
    <rect x="348" y="186" width="${barW(75)}" height="22" rx="3" fill="#dce6ff"/>
    <rect x="348" y="186" width="${barW(50)}" height="22" rx="3" fill="#1749d1"/>
    <text x="${(348 + Number(barW(75)) + 8).toFixed(1)}" y="201" class="wf-callout-blue">$50–$75 / yr</text>
  </svg>`;
})();

const PELTIER_CLIFF_SVG = (() => {
  // Exact coupled 10-zone Bi2Te3 (ZT_eff = 0.95) transient heatsink temperatures
  // over Glass 1 (0-90 s) and back-to-back Glass 2 (90-180 s) at 22 C room air.
  const x = (t) => (58 + (t / 180) * 536).toFixed(1);
  const y = (temp) => (220 - ((temp - 20) / 50) * 182).toFixed(1);
  const p = (pts) => pts.map(([t, temp], i) => `${i ? "L" : "M"}${x(t)} ${y(temp)}`).join(" ");

  const c400 = [[0, 22], [5, 32.1], [8, 38.1]];
  const c200 = [[0, 22], [10, 29.1], [20, 34.2], [30, 38.8], [40, 43.0], [50, 47.0], [60, 51.1], [69.5, 55.2]];
  const c300 = [[0, 22], [15, 29.3], [30, 34.7], [45, 39.3], [60, 43.4], [75, 47.2], [90, 50.8], [105, 54.4], [120, 58.3], [140, 64.2], [154, 68.5]];
  const cPcm = [[0, 22], [15, 25.9], [30, 29.5], [45, 33.2], [60, 37.0], [90, 37.0], [120, 37.0], [150, 37.0], [180, 37.0]];

  const failMark = (t, temp) => `<g transform="translate(${x(t)},${y(temp)})">
    <circle r="6" fill="#ab3030" stroke="#fff" stroke-width="1.8"/>
    <path d="M-2.5 -2.5 L2.5 2.5 M2.5 -2.5 L-2.5 2.5" stroke="#fff" stroke-width="1.6" stroke-linecap="round"/>
  </g>`;

  const gridY = [20, 30, 40, 50, 60, 70].map((temp) => `
    <line x1="58" y1="${y(temp)}" x2="594" y2="${y(temp)}" stroke="#dce5f4" stroke-width="1"/>
    <text x="50" y="${y(temp)}" text-anchor="end" dominant-baseline="middle" class="wf-axis">${temp}°</text>`).join("");
  const gridX = [0, 30, 60, 90, 120, 150, 180].map((t) => `
    <line x1="${x(t)}" y1="220" x2="${x(t)}" y2="226" stroke="#9eb3d6" stroke-width="1"/>
    <text x="${x(t)}" y="241" text-anchor="middle" class="wf-axis">${t} s</text>`).join("");

  return `<svg viewBox="0 0 640 318" class="wf-svg" role="img" aria-label="Transient 90-second Peltier heatsink temperature across two consecutive 12-ounce glasses: a 400-gram air heatsink hits the thermal cliff in 8 seconds, a 1-kilogram vapor chamber fails at 69 seconds mid-glass 1, an oversized 300-square-centimeter array fails mid-glass 2 at 154 seconds, and only a 0.9-kilogram phase-change wax sink stays flat at 37 degrees while still taking 90 seconds per pour.">
    <!-- Thermal cliff zone above 55 C -->
    <rect x="58" y="38" width="536" height="${(Number(y(55)) - 38).toFixed(1)}" fill="#fdeeee"/>
    <line x1="58" y1="${y(55)}" x2="594" y2="${y(55)}" stroke="#d98a8a" stroke-width="1.2" stroke-dasharray="5 4"/>
    <text x="68" y="54" class="wf-danger">Thermal cliff — single-stage COP collapses</text>

    <!-- Glass 1 / Glass 2 divider at 90s -->
    <line x1="${x(90)}" y1="38" x2="${x(90)}" y2="220" stroke="#9eb3d6" stroke-width="1.2" stroke-dasharray="4 4"/>
    <text x="${x(45)}" y="27" text-anchor="middle" class="wf-zone">Glass 1 (0–90 s)</text>
    <text x="${x(135)}" y="27" text-anchor="middle" class="wf-zone">Back-to-back Glass 2 (90–180 s)</text>

    ${gridY}
    ${gridX}
    <line x1="58" y1="38" x2="58" y2="220" stroke="#9eb3d6" stroke-width="1.2"/>
    <line x1="58" y1="220" x2="594" y2="220" stroke="#9eb3d6" stroke-width="1.2"/>
    <text x="16" y="129" transform="rotate(-90 16 129)" text-anchor="middle" class="wf-axis-title">Heatsink temp (°C)</text>

    <!-- Curves -->
    <path d="${p(c400)}" fill="none" stroke="#ab3030" stroke-width="2.5" stroke-linecap="round"/>
    <path d="${p(c200)}" fill="none" stroke="#d45d1a" stroke-width="2.5" stroke-linecap="round"/>
    <path d="${p(c300)}" fill="none" stroke="#6f86ae" stroke-width="2.2" stroke-dasharray="6 4" stroke-linecap="round"/>
    <path d="${p(cPcm)}" fill="none" stroke="#1749d1" stroke-width="3" stroke-linecap="round"/>

    ${failMark(8, 38.1)}
    ${failMark(69.5, 55.2)}
    ${failMark(154, 68.5)}
    <circle cx="${x(180)}" cy="${y(37)}" r="5" fill="#1749d1" stroke="#fff" stroke-width="1.8"/>

    <!-- Direct curve labels placed in open lanes with clean white halos -->
    <text x="68" y="122" class="wf-danger wf-halo">400 g Al · fails at 8 s</text>
    <text x="252" y="84" text-anchor="end" class="wf-callout-warm wf-halo">1.0 kg VC + 90 CFM · fails at 69 s</text>
    <text x="586" y="112" text-anchor="end" class="wf-sub wf-halo">300 cm² + 100 CFM · fails Glass 2 (154 s)</text>
    <text x="586" y="177" text-anchor="end" class="wf-callout-blue wf-halo">0.9 kg 37 °C PCM wax + LiFePO₄ · survives, still 90 s/glass</text>

    <!-- Bottom comparison callout strip -->
    <rect x="24" y="262" width="592" height="44" rx="5" fill="#e8effc" stroke="#c7d3e8" stroke-width="1"/>
    <text x="38" y="280" class="wf-callout-blue">Flip storage to the cold side (500 g vacuum-insulated ice bank):</text>
    <text x="38" y="297" class="wf-sub">10–15 s pour · 5+ glasses back-to-back · no lithium battery · ~2–4 W standby (~$4/yr)</text>
  </svg>`;
})();

const RETAIL_WATERFALL_SVG = (() => {
  // Stacked breakdown of a $499 countertop retail price (width 592 px across x = 24..616)
  const W = 592;
  const segs = [
    { label: "Retail / CAC", val: 225, pct: "45%", fill: "#526790", text: "#fff" },
    { label: "Freight & returns", val: 65, pct: "13%", fill: "#8ba4d6", text: "#10319c" },
    { label: "Factory COGS", val: 140, pct: "28%", fill: "#1749d1", text: "#fff" },
    { label: "Left", val: 69, pct: "14%", fill: "#ff9152", text: "#10319c" },
  ];
  let cursor = 24;
  let bars = "";
  let captions = "";
  for (const s of segs) {
    const w = (s.val / 499) * W;
    const mid = cursor + w / 2;
    bars += `<rect x="${cursor.toFixed(1)}" y="46" width="${w.toFixed(1)}" height="40" fill="${s.fill}"/>`;
    bars += `<text x="${mid.toFixed(1)}" y="71" text-anchor="middle" fill="${s.text}" class="wf-seg-val">$${s.val}</text>`;
    captions += `<text x="${mid.toFixed(1)}" y="103" text-anchor="middle" class="wf-seg-cap">${s.label}</text>`;
    captions += `<text x="${mid.toFixed(1)}" y="117" text-anchor="middle" class="wf-axis">${s.pct}</text>`;
    cursor += w;
  }

  return `<svg viewBox="0 0 640 226" class="wf-svg" role="img" aria-label="Breakdown of a 499-dollar countertop retail price: about 225 dollars to retail or customer acquisition, 65 dollars to shipping and warranty, 140 dollars target factory cost at 10,000-plus units per year, leaving about 69 dollars per unit to recover 600,000 to 1.6 million dollars in molds, certifications, and factory minimums.">
    <text x="24" y="26" class="wf-title">Where a $499 countertop retail price goes</text>
    <text x="616" y="26" text-anchor="end" class="wf-sub">Requires 10,000+ units/yr factory scale</text>

    <clipPath id="wf-bar-clip"><rect x="24" y="46" width="592" height="40" rx="5"/></clipPath>
    <g clip-path="url(#wf-bar-clip)">${bars}</g>
    <rect x="24" y="46" width="592" height="40" rx="5" fill="none" stroke="#c7d3e8" stroke-width="1"/>
    ${captions}

    <!-- Two bottom cards -->
    <rect x="24" y="138" width="286" height="76" rx="5" fill="#fff" stroke="#c7d3e8" stroke-width="1"/>
    <text x="38" y="160" class="wf-title">Upfront before Unit #1</text>
    <text x="38" y="180" class="wf-sub">$500K–$1.5M molds, tooling &amp; MOQs</text>
    <text x="38" y="198" class="wf-sub">$75K–$150K UL/FCC/NSF · ~10–20k units</text>

    <rect x="330" y="138" width="286" height="76" rx="5" fill="#fff" stroke="#c7d3e8" stroke-width="1"/>
    <text x="344" y="160" class="wf-title">Who keeps recurring margin</text>
    <text x="344" y="180" class="wf-sub">Hardware keeps ~$69 gross margin;</text>
    <text x="344" y="198" class="wf-callout-warm">PepsiCo keeps repeat syrup &amp; 60L CO₂</text>
  </svg>`;
})();

const BAR_GUN_VS_HOME_SVG = `
<svg viewBox="0 0 640 278" class="wf-svg" role="img" aria-label="Architecture comparison: a commercial bar-gun kit spreads across a coiled gun beside the sink, a remote basement chiller, a separate bag-in-box syrup rack restricted to business accounts, and manual line flushing; this appliance puts refrigeration, carbonation, and retail 440-milliliter reservoirs inside one narrow under-sink box behind a kitchen faucet.">
  <!-- Left panel: Commercial bar-gun -->
  <rect x="16" y="14" width="292" height="250" rx="6" fill="#fff" stroke="#c7d3e8" stroke-width="1"/>
  <text x="32" y="38" class="wf-title">Commercial bar-gun kit (~$3,400+)</text>

  <!-- Counter line -->
  <line x1="32" y1="88" x2="292" y2="88" stroke="#9eb3d6" stroke-width="1.5"/>
  <text x="292" y="82" text-anchor="end" class="wf-axis">countertop</text>
  <!-- Bar gun holster + coiled hose -->
  <rect x="52" y="54" width="128" height="28" rx="4" fill="#f2f5fa" stroke="#6f86ae" stroke-width="1.4"/>
  <text x="116" y="72" text-anchor="middle" class="wf-box-muted">Coiled black bar gun</text>
  <path d="M116 82 L116 112" stroke="#6f86ae" stroke-width="2" stroke-dasharray="4 3"/>

  <!-- Remote chiller & BiB rack -->
  <rect x="32" y="112" width="118" height="58" rx="4" fill="#f2f5fa" stroke="#6f86ae" stroke-width="1.4"/>
  <text x="91" y="135" text-anchor="middle" class="wf-box-muted">Remote chiller</text>
  <text x="91" y="152" text-anchor="middle" class="wf-axis">basement / closet</text>

  <rect x="164" y="112" width="128" height="58" rx="4" fill="#fff4ee" stroke="#d45d1a" stroke-width="1.4"/>
  <text x="228" y="135" text-anchor="middle" class="wf-callout-warm">5:1 BiB syrup rack</text>
  <text x="228" y="152" text-anchor="middle" class="wf-axis">business-restricted</text>

  <line x1="150" y1="141" x2="164" y2="141" stroke="#6f86ae" stroke-width="1.6"/>

  <!-- Foot notes -->
  <rect x="32" y="186" width="260" height="62" rx="4" fill="#f8fafd" stroke="#dce5f4" stroke-width="1"/>
  <text x="44" y="206" class="wf-sub">• Separate CO₂ syrup pumps &amp; trunk</text>
  <text x="44" y="224" class="wf-sub">• 2.5–5 gal cartons sit open for months</text>
  <text x="44" y="241" class="wf-sub">• Disconnect BiB lines to flush by hand</text>

  <!-- Right panel: Integrated home appliance -->
  <rect x="332" y="14" width="292" height="250" rx="6" fill="#fff" stroke="#1749d1" stroke-width="1.5"/>
  <text x="348" y="38" class="wf-label-blue">Integrated home appliance</text>

  <!-- Counter line -->
  <line x1="348" y1="88" x2="608" y2="88" stroke="#9eb3d6" stroke-width="1.5"/>
  <text x="608" y="82" text-anchor="end" class="wf-axis">countertop</text>
  <!-- Faucet -->
  <rect x="368" y="54" width="136" height="28" rx="4" fill="#e8effc" stroke="#1749d1" stroke-width="1.5"/>
  <text x="436" y="72" text-anchor="middle" class="wf-box-blue">Dedicated faucet</text>
  <path d="M436 82 L436 112" stroke="#1749d1" stroke-width="2.5"/>

  <!-- Single cabinet box + 5 lb CO2 -->
  <rect x="348" y="112" width="156" height="58" rx="4" fill="#e8effc" stroke="#1749d1" stroke-width="1.6"/>
  <text x="426" y="135" text-anchor="middle" class="wf-box-blue">One cabinet box</text>
  <text x="426" y="152" text-anchor="middle" class="wf-axis">221 × 472 × 361 mm</text>

  <rect x="518" y="112" width="90" height="58" rx="4" fill="#f2f5fa" stroke="#1749d1" stroke-width="1.4"/>
  <text x="563" y="135" text-anchor="middle" class="wf-box-blue">5 lb CO₂</text>
  <text x="563" y="152" text-anchor="middle" class="wf-axis">short tether</text>
  <line x1="504" y1="141" x2="518" y2="141" stroke="#1749d1" stroke-width="1.8"/>

  <!-- Foot notes -->
  <rect x="348" y="186" width="260" height="62" rx="4" fill="#f4f7fe" stroke="#c7d3e8" stroke-width="1"/>
  <text x="360" y="206" class="wf-sub">• Retail 440 mL bottles poured in top</text>
  <text x="360" y="224" class="wf-sub">• Cold core + reservoirs chilled together</text>
  <text x="360" y="241" class="wf-sub">• Automated clean-in-place wash cycle</text>
</svg>`;

const CABINET_ENVELOPE_SVG = (() => {
  // To-scale plan view (0.31 px / mm) of a standard 33" x 24" (838 x 610 mm) sink base cabinet.
  // Exact live CAD enclosure: 221 mm W x 472 mm D; disposal Ø 220 mm; 5 lb CO2 Ø 133 mm; 40 mm side clearance.
  const S = 0.31;
  const cabW = 838 * S; // 259.8 px
  const cabD = 610 * S; // 189.1 px
  const dispR = 110 * S; // 34.1 px
  const co2R = 66.5 * S; // 20.6 px
  const boxW = 221 * S; // 68.5 px
  const boxD = 472 * S; // 146.3 px
  const gap40 = 40 * S; // 12.4 px
  const scale200 = 200 * S; // 62.0 px

  const lx = 28, rx = 352, ty = 48;
  const lDispX = lx + cabW / 2;
  const rDispX = rx + cabW / 2;
  const dispY = ty + 60;
  // Right integrated box centered in the right slot (from disposal right edge to cabinet right wall):
  // slot width = 129.9 - 34.1 = 95.8 px; box + 2*gap40 = 68.5 + 24.8 = 93.3 px -> fits with 0 overlap!
  const rBoxX = rx + cabW - gap40 - boxW;
  const rBoxY = ty + 24;

  return `<svg viewBox="0 0 640 286" class="wf-svg" role="img" aria-label="To-scale plan view of a standard 33-inch by 24-inch kitchen sink cabinet: on the left, a third-party chiller plus separate flavor box and hoses crowd the disposal and split reliability across vendors; on the right, the single 221 by 472 millimeter integrated enclosure fits cleanly beside the disposal with 40 millimeters of condenser airflow clearance on both sides and the 5-pound CO2 tank routed cleanly along the back wall.">
    <!-- Left cabinet: Split add-on -->
    <text x="${lx}" y="22" class="wf-title">Split third-party chiller + flavor box</text>
    <text x="${lx}" y="37" class="wf-sub">Two boxes, jumper hoses, split vendor support</text>
    <rect x="${lx}" y="${ty}" width="${cabW.toFixed(1)}" height="${cabD.toFixed(1)}" rx="3" fill="#fff" stroke="#9eb3d6" stroke-width="1.5"/>
    <text x="${(lx + cabW - 6).toFixed(1)}" y="${ty + 13}" text-anchor="end" class="wf-axis">back wall</text>

    <!-- Disposal -->
    <circle cx="${lDispX.toFixed(1)}" cy="${dispY}" r="${dispR.toFixed(1)}" fill="#eef2f8" stroke="#6f86ae" stroke-width="1.5"/>
    <text x="${lDispX.toFixed(1)}" y="${dispY - 3}" text-anchor="middle" class="wf-axis">Disposal</text>
    <text x="${lDispX.toFixed(1)}" y="${dispY + 10}" text-anchor="middle" class="wf-axis">Ø 220 mm</text>

    <!-- Third-party chiller (right slot) -->
    <rect x="${(lx + cabW - 76).toFixed(1)}" y="${ty + 18}" width="68" height="118" rx="3" fill="#f2f5fa" stroke="#6f86ae" stroke-width="1.5"/>
    <text x="${(lx + cabW - 42).toFixed(1)}" y="${ty + 73}" text-anchor="middle" class="wf-box-muted">3rd-party</text>
    <text x="${(lx + cabW - 42).toFixed(1)}" y="${ty + 88}" text-anchor="middle" class="wf-box-muted">chiller</text>

    <!-- Separate flavor box (crowding front-middle) -->
    <rect x="${(lx + 96).toFixed(1)}" y="${ty + 106}" width="70" height="72" rx="3" fill="#fff4ee" stroke="#d45d1a" stroke-width="1.5" stroke-dasharray="4 3"/>
    <text x="${(lx + 131).toFixed(1)}" y="${ty + 139}" text-anchor="middle" class="wf-callout-warm">Flavor</text>
    <text x="${(lx + 131).toFixed(1)}" y="${ty + 154}" text-anchor="middle" class="wf-callout-warm">add-on</text>
    <path d="M${(lx + 166).toFixed(1)} ${ty + 134} Q${(lx + 176).toFixed(1)} ${ty + 124} ${(lx + cabW - 76).toFixed(1)} ${ty + 120}" fill="none" stroke="#d45d1a" stroke-width="2"/>

    <!-- CO2 tank left -->
    <circle cx="${lx + 38}" cy="${ty + 144}" r="${co2R.toFixed(1)}" fill="#f2f5fa" stroke="#6f86ae" stroke-width="1.5"/>
    <text x="${lx + 38}" y="${ty + 141}" text-anchor="middle" class="wf-tiny">5 lb</text>
    <text x="${lx + 38}" y="${ty + 153}" text-anchor="middle" class="wf-tiny">CO₂</text>

    <!-- Right cabinet: Integrated single box -->
    <text x="${rx}" y="22" class="wf-label-blue">Integrated single enclosure</text>
    <text x="${rx}" y="37" class="wf-sub">221 × 472 mm box · 40 mm airflow · one rear wall</text>
    <rect x="${rx}" y="${ty}" width="${cabW.toFixed(1)}" height="${cabD.toFixed(1)}" rx="3" fill="#fff" stroke="#9eb3d6" stroke-width="1.5"/>
    <text x="${(rx + cabW - 6).toFixed(1)}" y="${ty + 13}" text-anchor="end" class="wf-axis">back wall</text>

    <!-- Tether routed cleanly along back wall behind disposal to rear-left CO2 port -->
    <path d="M${rx + 42} ${(ty + 144 - co2R).toFixed(1)} L${rx + 42} ${ty + 16} Q${rx + 42} ${ty + 10} ${rx + 50} ${ty + 10} L${(rBoxX + 10).toFixed(1)} ${ty + 10} Q${(rBoxX + 18).toFixed(1)} ${ty + 10} ${(rBoxX + 18).toFixed(1)} ${rBoxY}" fill="none" stroke="#1749d1" stroke-width="1.8" stroke-dasharray="4 3"/>

    <!-- Disposal -->
    <circle cx="${rDispX.toFixed(1)}" cy="${dispY}" r="${dispR.toFixed(1)}" fill="#eef2f8" stroke="#6f86ae" stroke-width="1.5"/>
    <text x="${rDispX.toFixed(1)}" y="${dispY - 3}" text-anchor="middle" class="wf-axis">Disposal</text>
    <text x="${rDispX.toFixed(1)}" y="${dispY + 10}" text-anchor="middle" class="wf-axis">Ø 220 mm</text>

    <!-- 40 mm side clearance lane (cleanly clear of disposal) -->
    <rect x="${(rBoxX - gap40).toFixed(1)}" y="${rBoxY}" width="${(boxW + 2 * gap40).toFixed(1)}" height="${boxD.toFixed(1)}" rx="2" fill="#e8effc" fill-opacity="0.55" stroke="#94b0e6" stroke-width="1" stroke-dasharray="3 3"/>

    <!-- Integrated enclosure -->
    <rect x="${rBoxX.toFixed(1)}" y="${rBoxY}" width="${boxW.toFixed(1)}" height="${boxD.toFixed(1)}" rx="3" fill="#dce6ff" stroke="#1749d1" stroke-width="2"/>
    <text x="${(rBoxX + boxW / 2).toFixed(1)}" y="${rBoxY + 62}" text-anchor="middle" class="wf-box-blue">Integrated</text>
    <text x="${(rBoxX + boxW / 2).toFixed(1)}" y="${rBoxY + 77}" text-anchor="middle" class="wf-box-blue">machine</text>
    <text x="${(rBoxX + boxW / 2).toFixed(1)}" y="${rBoxY + 93}" text-anchor="middle" class="wf-tiny">221 × 472</text>

    <!-- CO2 tank left side -->
    <circle cx="${rx + 42}" cy="${ty + 144}" r="${co2R.toFixed(1)}" fill="#e8effc" stroke="#1749d1" stroke-width="1.8"/>
    <text x="${rx + 42}" y="${ty + 141}" text-anchor="middle" class="wf-tiny-blue">5 lb</text>
    <text x="${rx + 42}" y="${ty + 153}" text-anchor="middle" class="wf-tiny-blue">CO₂</text>

    <!-- Cabinet dimensions & scale bar -->
    <text x="${(lx + cabW / 2).toFixed(1)}" y="${(ty + cabD + 18).toFixed(1)}" text-anchor="middle" class="wf-axis">33″ (838 mm) × 24″ (610 mm) sink cabinet</text>
    <text x="${(rx + cabW / 2).toFixed(1)}" y="${(ty + cabD + 18).toFixed(1)}" text-anchor="middle" class="wf-axis">40 mm airflow cleared on both flanks</text>

    <line x1="${lx}" y1="274" x2="${(lx + scale200).toFixed(1)}" y2="274" stroke="#526790" stroke-width="1.5"/>
    <line x1="${lx}" y1="270" x2="${lx}" y2="278" stroke="#526790" stroke-width="1.5"/>
    <line x1="${(lx + scale200).toFixed(1)}" y1="270" x2="${(lx + scale200).toFixed(1)}" y2="278" stroke="#526790" stroke-width="1.5"/>
    <text x="${(lx + scale200 + 8).toFixed(1)}" y="278" class="wf-axis">200 mm (to scale)</text>
  </svg>`;
})();

export const WHY_FIGURES = Object.freeze({
  "co2-solubility": {
    html: CO2_SOLUBILITY_SVG,
    caption: "Delivered in-glass CO₂ versus water temperature (Weiss solubility, ~72% pour retention). Near-freezing water holds roughly twice the fizz of room-temperature tap water.",
  },
  "alternatives-matrix": {
    html: ALTERNATIVES_MATRIX_HTML,
    caption: "Daily owner experience across five home soda shapes, at 3 drinks per day.",
  },
  "countertop-chores": {
    html: COUNTERTOP_CHORES_SVG,
    caption: "Annual CO₂ canister churn and spend at 3 drinks/day (1,095 twelve-ounce glasses per year).",
  },
  "peltier-thermal-cliff": {
    html: PELTIER_CLIFF_SVG,
    caption: "Transient heatsink temperature across two consecutive 90-second pours (custom DBC Bi₂Te₃, ZT_eff = 0.95, 22 °C room air).",
  },
  "retail-waterfall": {
    html: RETAIL_WATERFALL_SVG,
    caption: "Unit-economics breakdown of a hypothetical $499 mass-market countertop machine vs. upfront factory capital.",
  },
  "bar-gun-vs-home": {
    html: BAR_GUN_VS_HOME_SVG,
    caption: "Commercial remote-chiller bar-gun kit compared with a single under-sink residential appliance.",
  },
  "cabinet-envelope": {
    html: CABINET_ENVELOPE_SVG,
    caption: "To-scale plan view inside a standard 33″ × 24″ kitchen sink base cabinet (live CAD box: 221 × 472 × 361 mm).",
  },
});
