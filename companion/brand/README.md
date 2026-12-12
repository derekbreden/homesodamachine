# Home Soda Machine Companion — Brand & Visual Identity Extension

Extends the Home Soda Machine **Big Blue** identity ([`brand/README.md`](../../brand/README.md), [`brand/palette.json`](../../brand/palette.json), [`brand/mark.svg`](../../brand/mark.svg)) across Companion's physical enclosure, rear nameplate, front-brow `1.47"` display, technical documentation, iOS companion app, and unboxing print collateral.

Companion is a countertop optical flavor-dosing sibling to the under-counter flagship. It uses the parent faucet-and-drop mark without modification, pairs Big Blue digital/print surfaces with Matte Black `PET-GF15` industrial hardware, and encodes privacy and safety states through unspoofable physical color and dedicated hardware LEDs.

---

## Color Tokens

### Core Big Blue Palette (`brand/palette.json` + Web Surfaces)

| Token | Hex | sRGB / Linear | Role |
| --- | --- | --- | --- |
| **Cobalt** | `#1749D1` | `[0.090, 0.286, 0.820]` | App icon, web hero ground, active `1.47"` display ground, primary diagram curves |
| **Navy** | `#10319C` | `[0.063, 0.192, 0.612]` | Primary editorial ink, recessed UI pills/cards, `Plain Water (Bypass)` display ground |
| **Ice** | `#DCE6FF` | `[0.863, 0.902, 1.000]` | Faucet mark on cobalt, secondary display labels, subtle icon fills |
| **Orange** | `#FF9152` | `[1.000, 0.569, 0.322]` | Faucet drop, physical privacy shutter flag, live pour ring, primary CTA / confirm button |
| **White** | `#FFFFFF` | `[1.000, 1.000, 1.000]` | High-contrast display headlines, diagram cards, reverse artwork |
| **Paper** | `#F2F5FA` | `[0.949, 0.961, 0.980]` | Editorial light ground, print card tint, web detail bands |

### Display & Technical Figure Semantic Tokens

Shared with [`firmware/src_faucet/main.cpp`](../../firmware/src_faucet/main.cpp), [`companion/firmware/src/display_147_ui.cpp`](../firmware/src/display_147_ui.cpp), and [`web/lib/why-figures.js`](../../web/lib/why-figures.js):

| Token | Hex | Role |
| --- | --- | --- |
| **Ink** | `#153383` | High-contrast text on Ice (`#DCE6FF`) and Brand Orange (`#FF9152`) surfaces |
| **Card On** | `#315FDB` | Active/selected control tile on Cobalt ground |
| **Good / Ready** | `#37C98B` | Healthy bottle level bar, air-cleared & primed confirmation |
| **Warn / Amber** | `#F0A83C` | 14-day Diet Mtn Dew & Arrhenius freshness nudge, active-streaming amber indicator |
| **Track / Off** | `#6287E0` | Inactive progress bar tracks and dimmed ratio bounds |
| **Editorial Slate** | `#455B83` / `#526790` | Technical figure annotations, axes, and tabular captions |
| **Rule / Grid** | `#C7D3E8` / `#DCE5F4` | Diagram card borders, hairlines, and millimeter reference grids |

---

## Mechanical, Material & Hardware LED Semantics

Industrial hardware stays visually quiet on a kitchen counter so only intentional state cues read at a glance:

| Physical Element | Spec / Color | Hardware Behavior & Semantic Rule |
| --- | --- | --- |
| **Exterior Shell & Gooseneck** | **Matte Black PET-GF15 `#333336`** (`sRGB [0.20, 0.20, 0.21]`, roughness `0.85`) | `164` continuous vertical flutes (`4.9476 mm` pitch, `4.0 mm` wide × `1.2 mm` deep), smooth `R12.0` corner columns, `SHOW_EDGE_R = 6.0 mm`, `Z_SEAM = 136.0 mm`, `Ø27.0 mm` telescoping boom, stepped camera baffles. **Zero PET-GF15 in liquid contact.** |
| **Rear First Edition Nameplate** | **PETG Black `#1C1E21`** + **Inlaid PETG White `#DEDEDB`** | `80.0 × 90.91 × 3.36 mm` (`R5.0` corners), `0.72 mm` inlay depth, `0.48 mm` proud relief, 4× black-oxide M3×8 SHCS (`Ø6.2 mm` counterbores). Exact sibling to [`hardware/printed-parts/enclosure/nameplate/`](../../hardware/printed-parts/enclosure/nameplate/README.md). |
| **Drip Grate & Silicone Basin** | **Brushed 316L SS `#B8BDC4`** + **Cast 40A Platinum Silicone `#2B2C2F`** | Flush `1.5 mm` laser-cut slatted grate (`166.0 × 156.0 mm`, `15× 4.0 mm` slots aligned to shell flutes) over a `129.8 mL` dishwasher-safe (`230 °C`) silicone basin with `3.0 mm` overhanging mushroom-cap eave. |
| **Power `ON` Indicator** | **Recessed Shadow-Hidden Cobalt Blue `#1749D1`** | Clear-lens blue LED (`CHANZON B08G4Z6KPV`) recessed `4.0 mm` inside a `1.5 mm` matte-black bore on the left front brow (`ON_LED_X = -68.0 mm`), hardwired to **`5V_SYS` via `R56 = 0 Ω` (`J11.ON_A`)**. Zero colored plastic visible when unpowered; calm cobalt glow when powered. |
| **Physical Privacy Shutter Flag** | **Brand Orange `#FF9152`** (high-visibility mechanical stripe) | Matte-black PETG slide rail (`20.0 mm` travel) on canopy underside mechanically occludes both IMX708 apertures AND opens an SPST switch that hardware-cuts `5V_CM4 = 0.0 V`. Exposed Orange stripe confirms cameras are physically dead from across the room while ESP32-S3 offline button and scale stay active. |
| **Camera Activity LED** | **Unspoofable Amber `#F0A83C` (`590 nm`)** | Front-brow `Kingbright WP7113SYC` (`AMBER_LED_X = +32.0 mm`, `Ø5.1 mm` bore), hardware-wired to `5V_CM4` (`R63 = 470 Ω`, `J11.CAM_A/CAM_K`) and driven by `CM4` `CAM0_EN OR CAM1_EN` via dual `1N4148W` + `S8050`. Strictly **OFF at idle**, illuminated **only** while an IMX708 sensor is actively streaming, and dead-off (`0.00 V`) when the shutter cuts `5V_CM4`. |
| **Front Tactile Pushbutton** | **Matte Black IP65 (`E-Switch PV5S64011`, `BUTTON_X = +56.0 mm`)** | Unlit matte-black cap matching shell (`EG4722-ND`, `12.0 mm` panel cutout / `12.2 mm` bore). Short tap cycles `Flavor A → Plain Water (Bypass) → Flavor B` (`<50 ms`); press-and-hold dispenses active flavor offline (`2.30 mL/s`, `$0/mo`). |

---

## Typography

| Surface | Typeface & Weights | Sizing & Rules |
| --- | --- | --- |
| **Industrial Nameplate (Title)** | **Georgia Bold** (vector-outlined paths) | Two-line centered `"Home Soda"` / `"Machine"` (`10.0 mm` em on `88 × 100` master artboard → `9.09 mm` em on `80.0 × 90.91 mm` plate). Reuses exact glyph geometry from [`wordmark.svg`](../../hardware/printed-parts/enclosure/nameplate/wordmark.svg). |
| **Industrial Nameplate (Edition & Serial)** | **Helvetica Neue Medium** (vector-outlined paths) | Uppercase, `3.5 mm` em (`3.18 mm` scaled), `+0.12 mm` tracking (`COMPANION · FIRST EDITION` / `UNIT C01 OF 50`). |
| **Web, Technical Diagrams & Print Cards** | **Montserrat** (`400 / 500 / 600 / 700`) | Fallback stack: `"Montserrat", "Avenir Next", -apple-system, BlinkMacSystemFont, "Helvetica Neue", sans-serif`. Use tabular numerals for millimeter dimensions, volumes, and unit economics. |
| **iOS App (`ios/SodaMachine/`)** | **SF Pro** (`SF Pro Display` / `SF Pro Text`) | Native iOS 27.1+ Liquid Glass HIG, strictly 3 tabs (`Machine`, `Care`, `Settings`), tabular figures on live telemetry and bottle counts. |
| **`Waveshare 1.47"` Display (`172 × 320 px`)** | **SF Pro** (design reference) / **LVGL Montserrat** (`14 / 16 / 28 px` in firmware) | One crystal-clear state fills the glass at a time; minimum `12 px` horizontal inset (`148 px` max text width); no multi-widget dashboards. |

---

## Naming, Voice & Disclosure Standards

- **Product Name:** **Home Soda Machine Companion** (short form: **Companion**).
- **AI Subscription Name:** **Magic** (*Home Soda Machine Magic*, `$15/mo` or `$150/yr`).
- **Hero Lines:** *"You trust it to drive your car — do you trust it to drive your sink?"* and *"He hates these cans."*
- **Honest Engineering Posture:**
  - **Privacy:** State exact ray-cone boundaries (`Cam 1 Z = 272.0 mm, α ≥ 30.0°`, `Cam 2 Z = 267.4 mm, α ≥ 25.0°` spec / `25.45°` as-built rim). Standing adults' faces (`Z_eye ≥ 506 mm`) are physically excluded at every distance, while hands, cups, an adult leaning deeply over the sink bowl, or a child on a step-stool at the sink edge can enter the lower cone rim. Never claim *"100% impossible to capture a face."*
  - **Unchilled Bay & Freshness:** Disclose clearly on the Quick-Start card, bay label, and iOS setup that the UV-opaque bay is unchilled (`≤ +1.5 °C` above ambient) and that **Diet Mountain Dew** carries a `"Refrigerate after opening"` label (14-day amber reminder, 21-day swap nudge, or 2-second upright fridge stash).
  - **Free Offline Forever (`$0/mo`):** Always pair Magic subscription messaging with the permanent offline capability (physical button hold/shots, BLE/LAN app, and Countertop Scale Mode `grams × 1/19`).

---

## Production Assets & Visual QA

Every vector master has a high-resolution PNG preview verified with `visual-proof`:

| Asset | Vector Source | Rendered Preview | Specification |
| --- | --- | --- | --- |
| **Rear First Edition Nameplate** | [`companion-nameplate.svg`](companion-nameplate.svg) | [`companion-nameplate.png`](companion-nameplate.png) | `80.0 × 90.91 mm`, 2-color PETG inlay (`#1C1E21` / `#DEDEDB`), Georgia Bold + Helvetica Neue Medium vector outlines, faucet mark, Version-1 M scannable QR (`HTTPS://HOSM.US/C001`), 4× M3 corner counterbores. |
| **`1.47"` Display 6-State Sheet** | [`companion-display-147-states.svg`](companion-display-147-states.svg) | [`companion-display-147-states.png`](companion-display-147-states.png) | Exact 1:1 `172 × 320 px` Big Blue IPS screen sheet across all 6 core operating states (`Flavor A`, `Plain Water Bypass`, `Pouring 12.4 mL`, `Privacy Closed`, `Bottle A Swap`, `Confirm Glass? S09`). |
| **Optical Privacy Ray-Cone Diagram** | [`companion-privacy-cone.svg`](companion-privacy-cone.svg) | [`companion-privacy-cone.png`](companion-privacy-cone.png) | True-scale millimeter side elevation (`/why` Big Blue editorial style) proving `Cam 1` (`Z = 272.0 mm, α ≥ 30.0°`) and `Cam 2` (`Z = 267.4 mm, α ≥ 25.0°`) relative to counter (`Z = 0`), sink bowl, `17"` cabinet rail (`Z = 432 mm`), standing `5'4"–6'0"` eye line (`Z_eye ≥ 506 mm`), and honest lower-cone sink-edge boundary. |
| **Two-Sided Quick-Start & Privacy Card** | [`companion-quickstart-card.svg`](companion-quickstart-card.svg) | [`companion-quickstart-card.png`](companion-quickstart-card.png) | Two-sided heavy cardstock (`5.5" × 7.5"` panels, Front + Back): 5-minute Sink-Side/Countertop setup, `25°` upright bottle swap diagram, Diet Mtn Dew refrigeration disclosure, scannable QR (`HTTPS://HOMESODAMACHINE.COM/COMPANION/ACTIVATE`), and Free Offline vs. Magic summary. |
| **Visual QA Proof Sheets** | — | [`qa/contact.png`](qa/contact.png), [`qa/squint.png`](qa/squint.png), [`qa/thumb150.png`](qa/thumb150.png) | Generated via `visual-proof sheet companion/brand/*.png -o companion/brand/qa` and inspected alongside every individual PNG. |
