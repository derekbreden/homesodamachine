# Home Soda Machine Companion

![Home Soda Machine Companion beside Touch-Flo](sim/hero/hero-sinkside-kitchen.png)

A plug-in, zero-plumbing countertop optical flavor-dosing appliance that dispenses real PepsiCo/SodaStream concentrate — Diet Mountain Dew, Diet Pepsi, Pepsi Zero Sugar — into any cold sparkling water source. Park it beside a Lillium, Brio, Grohe Blue, Quooker, or Zip tap (**Sink-Side Mode**, drip tray detached) or snap on the `35.0 mm` magnetic gravimetric scale tray (**Countertop Scale Mode**) to pour from any chilled sparkling carafe or bottle.

- **Free Offline Forever (`$0/mo`):** The matte-black IP65 front pushbutton (`Flavor A · Plain Water · Flavor B` + hold-to-pour), Bluetooth/LAN iOS app, and **Countertop Scale Mode (`grams × 1/19`)** run locally on the `ESP32-S3` forever — even with Wi-Fi off and the physical privacy shutter closed (`5V_CM4 = 0.00 V`).
- **Magic (`$15/mo` or `$150/yr`):** Hands-free dual-camera vision beside any sparkling tap, foam-immune Mode A co-dispensing, ice-void estimation, enrolled tumbler memory, `0 B` cloud zero-data-retention, and 3-Year Full Replacement Coverage.
- **Same Industrial Craft as the Flagship:** `180.0 × 236.0 × 260.0 mm` Matte Black `PET-GF15` monolith (`164` vertical flutes @ `4.9476 mm` pitch, `Z_SEAM = 136.0 mm`, `4.76 mm` A36 steel ballast, `Ø27.0 mm` telescoping swivel gooseneck, zero `120 VAC` on the counter, zero solenoids, zero `PET-GF15` in liquid contact).

| Countertop Scale Mode | 25° Upright Bottle Swap | Internal Cutaway | Optical Privacy Ray-Cone |
| :---: | :---: | :---: | :---: |
| [![Standalone Countertop Mode](sim/hero/hero-standalone-counter.png)](sim/hero/hero-standalone-counter.png) | [![25° Upright Bottle Swap](sim/hero/hero-bottle-swap.png)](sim/hero/hero-bottle-swap.png) | [![Internal Cutaway Studio Render](sim/hero/hero-cutaway-studio.png)](sim/hero/hero-cutaway-studio.png) | [![Optical Privacy Ray-Cone Diagram](brand/companion-privacy-cone.png)](brand/companion-privacy-cone.png) |

---

## Verification Scorecard

Every gate below is executed directly against the checked-in sources and artifacts:

| Domain | Executed Verification Gate | Verified Result |
|---|---|---|
| **Native Rust CAD** | `companion-cad` (`HSM_VERIFY_SWEEPS=1`), all-pairs `hsm overlap`, STL/GLB topology, DXF closure, `hsm ray`, `hsm render` | **PASS** — **`500/500`** all-pairs overlaps (`0` rigid overlaps), `4/4` continuous kinematic sweeps (`0.0000 mm³`), **`23/23`** STLs & **`25/25`** GLBs watertight, `2/2` SendCutSend DXFs closed, `4/4` 360° baffle ray-casts (`0` escaping rays), `15/15` GPU renders ([`geometry-verification.md`](hardware/cad/geometry-verification.md)) |
| **Custom PCBAs** | `gerber-check --netlist --min-clearance-mm 0.14 --min-drill-mm 0.2` + `render-board.ts` fab scorecard | **PASS** — **`19/19`** (`companion-mainboard` 4L ENIG+POFV, `0.1501 mm` clearance, `418/418` paste) & **`18/18`** (`companion-subpanel` 2L Economic, `0.1657 mm` clearance, `185/185` paste) EXIT `0`, `0` shorts/`0` opens, **`13/13`** repo fab gates on both boards ([`review-checklist.md`](hardware/pcb/review-checklist.md)) |
| **Hardware Watchdog** | `make -C companion/hardware/pcb/attiny202-watchdog clean test` (`clang -std=c11 -Wall -Wextra -Werror -pedantic`) | **PASS** — **`7/7`** host suites PASS (`0` warnings) at `5.0 MHz` SOA clock, `190.6 µs` co-prime tick, `50.0 ms` boot-idle interlock, `6.50 s` (`≤ 93 mL`) hard pump cutoff ([`attiny202-watchdog/`](hardware/pcb/attiny202-watchdog/)) |
| **Tier-0 Firmware** | `(cd companion/firmware && pio test -e native)` (`-std=c++11 -Wall -Wextra -Wpedantic -Werror`) | **PASS** — **`41/41`** native unit & 30-day kitchen soak tests PASS; BLE Nordic UART Service (`6E400001-...`) + HDLC/CRC-16 parity; root `platformio.ini` untouched ([`firmware/README.md`](firmware/README.md)) |
| **AI Pipeline Logic** | `video-python -m unittest companion/ai/tests/test_ai_pipeline.py` | **PASS** — **`25/25`** unit tests PASS (code-level safety vetoes, `Plain Water` bypass, `0 B` ZDR volatile RAM ring buffer, cup fingerprinting, `900 ms` failover) ([`ai/README.md`](ai/README.md)) |
| **Live Vision Benchmark** | `80` live multimodal runs (`60` Gemini + `20` OpenAI) across `20` photorealistic Modal L40S Cycles scenarios (`S01–S20`) | **PASS** — **`0.0%` FPR (`0/28`)** across all traps & novel opaque tumblers, edge reflex `p99 ≤ 5.82 ms`, **`$0.00312/pour`** Gemini & **`$0.00991–$0.01402/pour`** OpenAI ([`benchmark_report.md`](sim/results/benchmark_report.md)) |
| **iOS 27.1+ App** | Swift 6 compile+run (`CompanionChecks.swift`) + `arm64-apple-ios27.2-simulator` `-typecheck` + Guideline 3.1.3(f) audit | **PASS** — **`94/94`** Swift 6 checks PASS (standard & `-default-isolation MainActor`), `0` simulator typecheck errors/warnings, **`0` Guideline 3.1.3(f) violations** ([`ios/README.md`](ios/README.md)) |
| **Web Studio** | Zero-bundler Three.js showcase (`companion/web/server.mjs`) asset & browser verification | **PASS** — **`0`** console/image errors, `19/19` live assets & `7/7` doc routes verified across desktop and mobile ([`web/`](web/)) |
| **BOM & Economics** | `python3 companion/business/verify_economics.py` + independent `Decimal` sum of [`bom.md`](hardware/bom.md) | **PASS** — **`$0.00` variance** across all 7 BOM sections (`$635.44` Qty 10 / `$495.46` Qty 50 / `$363.36` Qty 500; cost-down lever `$618.58 / $484.21 / $363.36`) ([`unit-economics.md`](business/unit-economics.md)) |

### Open Pre-Cut / Pre-PO Physical Hardware Gates

All digital, electrical, firmware, AI, and economic gates pass. Complete these four physical bench items before cutting Plates P2/P5 or placing Pilot Qty-10 POs:

1. **Plate P5 / `companion-optics-ring` Envelope Decision:** Reconcile `gooseneck.rs`'s `21.6 × 11.0 mm` canopy pocket (inside the `34.0 mm` head) against the as-built `44.0 × 48.0 mm` `companion-optics-ring` PCB (widen canopy head vs. shrink/split the optics PCB before ordering `companion-subpanel` or slicing Plate P5).
2. **Plate P2 / `CM4-IO-BASE-A` Physical Hole Check:** Caliper the physical `CM4-IO-BASE-A` M2.5 mounting hole pattern (`±38.5 × ±24.0` vs. `±39.0 × ±24.5 mm`) and swap 4 of the `RX-M3` / `M3×8` allocations to `4× M2.5` inserts + screws before slicing Plate P2. *(Mainboard `MH1..MH4` `(±39.0, ±29.0)` M3 standoffs, `PV5S64011` `12.2 mm` bore, and `WP7113SYC` `Ø5.1 mm` bore at `X = +32.0` are already updated in CAD.)*
3. **Real Bambu Studio H2C Slice & Load-Cell Choice:** Run one live H2C slice of Plates P1–P5 to lock exact final `PET-GF15` kg/hours, and confirm whether to keep `TAL220B` (`80 mm`) or shift the tray boss `5.0 mm` for Digi-Key `Adafruit 4541` (`-$12.86` @ Q10 / `-$11.25` @ Q50).
4. **Unit-1 Bench Qualification:** Physical Gen-1/Gen-2 bottle caliper check, `wetted-surface-test.md` (`< 10 mg/dm²`, GC-MS D4/D5/D6, ICP-MS Pt, 30-day Diet Mtn Dew / `60 °Bx` soak), `24 V` / reverse-polarity / `16 oz` splash / wet-fork bench proof, and 7-gate factory commissioning.

---

## What's Where

| Path | Contents |
|---|---|
| [`ARCHITECTURE.md`](ARCHITECTURE.md) | Canonical locked system architecture across mechanical, fluidics, optics, power, safety watchdog, AI modes, iOS, web, and economics |
| [`DESIGN_DECISIONS.md`](DESIGN_DECISIONS.md) | 11 adversarial design decisions (`DD-01`–`DD-11`) recording what was locked, what was killed, and the exact math/physics behind each |
| [`hardware/bom.md`](hardware/bom.md) | Live-verified Qty 10 / Qty 50 / Qty 500 delivered BOM (`$635.44 / $495.46 / $363.36`) with real stocked MPNs/SKUs and cost-down levers |
| [`hardware/labor-and-machine-time.md`](hardware/labor-and-machine-time.md) | Bambu Lab H2C 8-plate print plan (`53.4 h`, zero wetted `PET-GF15`), `213 units/yr` capacity proof, and 9-stage attended labor schedule |
| [`hardware/cad/`](hardware/cad/README.md) | Native Rust CAD (`hsm-kernel`): `21` fabricable parts (`23` STLs, `25` GLBs, `2` DXFs), `4` assembled scenes, `15` GPU renders, and [`geometry-verification.md`](hardware/cad/geometry-verification.md) |
| [`hardware/pcb/`](hardware/pcb/review-checklist.md) | Custom `tscircuit` [`companion-mainboard/`](hardware/pcb/companion-mainboard/) (4L) & [`companion-subpanel/`](hardware/pcb/companion-subpanel/) (2L 6-board panel), [`attiny202-watchdog/`](hardware/pcb/attiny202-watchdog/) frozen C watchdog, and [`review-checklist.md`](hardware/pcb/review-checklist.md) |
| [`firmware/`](firmware/README.md) | Standalone PlatformIO ESP32-S3 + `1.47"` display firmware, pure C++11 policy library (`lib/companion_policy/`), BLE NUS + HDLC codec, and `41/41` native unit & 30-day soak tests |
| [`ai/`](ai/README.md) | Hybrid CM4 edge gate + hot-swappable multi-provider cloud vision router (`Gemini`, `OpenAI`, `Anthropic`), cup fingerprinting, code-level safety dosing engine, and `25/25` unit tests |
| [`sim/`](sim/results/benchmark_report.md) | Photorealistic Modal Blender 5.1.2 L40S Cycles [`20`-scenario benchmark](sim/scenarios.json) (`44` renders + `4` hero renders), [`benchmark_report.md`](sim/results/benchmark_report.md), and raw [`results.json`](sim/results/results.json) |
| [`ios/`](ios/README.md) | Standalone Swift 6 / iOS 27.1+ Liquid Glass package (`CompanionCore`, `CompanionViews`, `94/94` checks), [`EXPERIENCE_COMPANION.md`](ios/EXPERIENCE_COMPANION.md), and XcodeGen integration map |
| [`safety/`](safety/fmea.md) | [`electrical.md`](safety/electrical.md) (Class-II SELV, `0.000 V` pogo, `ATtiny202`), [`food-safety-and-hygiene.md`](safety/food-safety-and-hygiene.md) (Arrhenius, benzoate, wetted schedule), [`privacy.md`](safety/privacy.md) (ray-cone trig, triple-lock `0 B` ZDR), and 25-row [`fmea.md`](safety/fmea.md) |
| [`lifecycle/`](lifecycle/assembly-and-commissioning.md) | Solo-shop [`assembly-and-commissioning.md`](lifecycle/assembly-and-commissioning.md) (verbatim `J1–J13` harnesses & 7-gate protocol), [`unboxing-and-setup.md`](lifecycle/unboxing-and-setup.md), and [`cleaning-and-care.md`](lifecycle/cleaning-and-care.md) |
| [`brand/`](brand/README.md) | Big Blue tokens, [`companion-nameplate.svg`](brand/companion-nameplate.svg), [`companion-display-147-states.svg`](brand/companion-display-147-states.svg), [`companion-privacy-cone.svg`](brand/companion-privacy-cone.svg), [`companion-quickstart-card.svg`](brand/companion-quickstart-card.svg), and `2×` PNGs |
| [`business/`](business/unit-economics.md) | Open-book [`unit-economics.md`](business/unit-economics.md), executable [`verify_economics.py`](business/verify_economics.py), [`positioning-and-gtm.md`](business/positioning-and-gtm.md), and 30-second [`launch-video.md`](business/launch-video.md) script |
| [`web/`](web/index.html) | Zero-bundler Big Blue Three.js interactive showcase ([`server.mjs`](web/server.mjs), [`index.html`](web/index.html), [`app.js`](web/app.js), [`styles.css`](web/styles.css)) + verified screenshots |

---

## Quick-Run Commands

Run from the repository root (`/Users/derekbredensteiner/Developer/homesodamachine`):

```sh
# 1. Launch the interactive Big Blue Three.js web studio (http://127.0.0.1:4189)
node companion/web/server.mjs --port 4189

# 2. Rebuild all native Rust CAD parts, DXFs, GLBs, and run continuous kinematic sweeps
tools/run -- env PATH="/opt/homebrew/opt/rustup/bin:$PATH" HSM_VERIFY_SWEEPS=1 \
  cargo run --release --locked -j2 --manifest-path tools/hsm/Cargo.toml \
  -p hsm-sandbox --example companion-cad -- companion/hardware/cad/out

# 3. Run all 41 PlatformIO native C++11 firmware unit & 30-day soak tests
(cd companion/firmware && pio test -e native)

# 4. Run independent Gerber & netlist verification on both PCBAs + ATtiny202 watchdog tests
gerber-check companion/hardware/pcb/companion-mainboard/out/companion-mainboard.gerbers.zip \
  --netlist companion/hardware/pcb/companion-mainboard/out/companion-mainboard.circuit.json \
  --min-clearance-mm 0.14 --min-drill-mm 0.2
gerber-check companion/hardware/pcb/companion-subpanel/out/companion-subpanel.gerbers.zip \
  --netlist companion/hardware/pcb/companion-subpanel/out/companion-subpanel.circuit.json \
  --min-clearance-mm 0.14 --min-drill-mm 0.2
make -C companion/hardware/pcb/attiny202-watchdog clean test && make -C companion/hardware/pcb/attiny202-watchdog clean

# 5. Run offline AI unit tests (25/25) or live 20-scenario dual-provider Cycles benchmark
video-python -m unittest companion/ai/tests/test_ai_pipeline.py
lockbox run -e gemini -- video-python companion/ai/run_benchmark.py --repeats 3

# 6. Run Swift 6 iOS core parity checks (94/94)
swiftc -swift-version 6 \
  companion/ios/Sources/CompanionCore/*.swift \
  companion/ios/Tests/CompanionChecks.swift \
  -o /tmp/CompanionChecks && /tmp/CompanionChecks

# 7. Run executable unit-economics & BOM reconciliation audit ($0.00 precision)
python3 companion/business/verify_economics.py
```
