# Home Soda Machine Companion — Adversarial Design Decision Ledger (LOCKED)

**Purpose:** Concise architectural record of every major conflict and physical blocker surfaced during Phase 2 design reviews and adversarial red-team audits, documenting **what was locked**, **what was killed**, and the **exact physics, trigonometry, electrical, or financial proof** that settled each decision.

---

## DD-01: Low-CG Compact Monolith (`180 × 236 × 260 mm` + Steel Ballast) vs. `400 mm` Tower
- **Round 1 Conflict:** `r1-industrial-mechanical` stacked upright bottles *above* Kamoer pumps in a `206 × 214 × 400 mm` tower (`Z_bottle = 166–350 mm`) with a top-mounted `30°` `4.3B` display. `r1-systems-electronics` proposed a `~170 × 195 × 250 mm` low box, and `r1-safety-hygiene-privacy` mandated `Z_bottle_full < Z_tip` with steel base ballast.
- **Why the `400 mm` Tower Was Killed (3 Hard Physics Failures):**
  1. **Gravity Siphon Flood:** Placing full concentrate at `Z = +316–340 mm` above a `Z = +188.39 mm` nozzle created a `+128–152 mm H₂O` forward gravity head over a parked KPHM600 that leaks under gravity.
  2. **Tips Into Sink When Opening Its Own Door:** With empty bottles and zero ballast (`CG_Z = 199 mm`), pulling the bay door tipped the tower face-first into the sink at `6.0–8.6 N`, less than the `14–25 N` pull force of its own N52 door magnets.
  3. **Blocked by Standard `17"`–`18"` Kitchen Cabinets:** For a `6'0"` adult at the counter edge, an `18"` (`457 mm`) upper cabinet clipped sightlines at `Z = 337–363 mm` (and a `17"` light rail at `304–331 mm`), hiding the `354–398 mm` `4.3B` touchscreen completely.
- **Locked Winner:** **`180.0 × 236.0 × 260.0 mm`** low-CG monolith (`293.5 mm` crown w/ gooseneck) with a **`4.76 mm` (`3/16"`) SendCutSend steel base ballast plate (`162.0 × 212.0 mm`, `1,274.3 g` / `1.27 kg`, `5×` decoupled `M5×12 FHCS`)** + `5.0 mm` silicone feet. Bottles sit low (`Z_base = 16 mm`, `Z_full = 180 mm`), pumps sit directly behind them (`Y = 128 mm`), electronics sit in an isolated rear-upper chimney. Delivers **`CG_Z = 96.7 mm`**, **`20.4 N` empty door-pull stability (`5.1×` over `4.0 N` door magnets)**, **`+36.0 mm` geometric anti-siphon**, **`138.5 mm` clearance under `17"` rails**, and **`~30%` less PET-GF15 mass (`53.4` H2C printer-hours)**.

---

## DD-02: Bottom-Hinged `25°` Tilt-Out Bay + One-Piece Captive-Rail Upright Twist-Lock Dock Head
- **Round 1 Conflict:** `r1-systems-electronics` proposed a `25°` top-pivoted tilt dock inside a `250 mm` box with 2-screw swap-in threaded collars. `r1-industrial-mechanical` proposed a `28°` top-pivoted dock with a `Ø62 mm` 3-jaw scroll-cam chuck, spring base saucer, `14 mm` sliding upper cushion, and swing-under drip spoon.
- **Why Both Failed:**
  1. Pulling a `184 mm` Gen-2 bottle off a fixed `192 mm` dip tube at `25°` inside a `250 mm` box plunges the bottle bottom **`-134.9 mm` underground** through the granite counter. Even in `r1-mech`'s `400 mm` tower, full-radius trigonometry still crashed **`3.2–17.2 mm` through the drip tray** AND its front-mounted gooseneck physically locked Bay A shut in Sink-Side Mode.
  2. A `Ø62 mm` 3-jaw scroll chuck cannot fit `13 mm` of radial jaw stroke inside `3 mm` of wall depth; a `14 mm` sliding wet dip tube smears Diet Mtn Dew gum arabic directly into the dry vent; and telling customers to swap threaded collars with a screwdriver whenever Target stocks Gen-1 vs. Gen-2 bottles fails retail reality.
- **Locked Winner:** **Bottom-hinged `25°` tilt-out front cradle (`Y_piv = 8, Z_piv = 14 mm`)** + **one-piece captive-rail upright twist-lock dock head (`bottle-dock-head`)** uniting the post-cured 40A platinum-silicone tapered mouth bung (`Ø18–36 mm` mouth ID), quarter-turn ergonomic bayonet lock collar, snap-in double-lip annular wiper, laterally isolated dry `Ark-Plas HAX49-PP0` vacuum vent, and rigid PTFE dip tube (`L = 178 mm`) — zero loose tethered corks, zero pressure threads, zero scroll chucks. At `25°` tilt, bottle base lifts to `Z = +48.6 mm` (`+13.6 mm` above the `35 mm` tray!); a quarter-turn unlock slides the unified dock head straight up along the `25°` rail to its magnetic park detent while the wiper strips `>95%` film straight back into the open bottle (`Z_peak = 378.9 mm`, **`+53.1 mm` below `17"` rails**), clearing the roof-mounted swiveled gooseneck by **`+90.4 to +143.7 mm`** across all `45°–105°` yaw angles! Deletes `~25` fragile sub-parts per machine while keeping the bottle 100% upright.

---

## DD-03: Roof-Mounted `±110°` Turret (`Y = +86 mm`), `Z_tip = 216.0 mm` & `20 kHz` Laminar Stream
- **Round 1 Conflict:** `r1-mech`, `r1-sys`, and `r1-ai` locked `Z_tip = 186–188.39 mm` on a `±85°` front turret (`Y = +16 mm`), while `r1-safety` mandated `Z_tip ≥ 220 mm`.
- **Why Front-Turret `±85°` & `Z_tip = 188.39 mm` Failed:**
  1. **Through-the-Wall Sink Geometry:** Behind a real US sink cutout, only `76–114 mm` of stone exists (`Y_backsplash ≈ +62 mm`). Setting a `214 mm` box behind the sink crashed `139–154 mm` through the kitchen wall; placing it on a side counter wing put a front turret coplanar with Touch-Flo, exceeding the `±85°` hard stop.
  2. **Tumbler Smash & Rocks-Glass Miss:** At `Z_tip = 188.39 mm` over a real `35 mm` tray, clear height is only `153 mm` — colliding `+21 mm` into Derek's `174 mm` 20 oz Yeti (`S08`) and `+59 mm` into `S09`'s `245 mm` Stanley. Worse, `r1-mech`'s `14°` jet missed rocks glasses (`Z = 80 mm`) centered on Touch-Flo's `40°` water arc by `52.6 mm`, while `100%` 12 V KPHM600 bursts created a `3.82 m/s` (`8.5 mph`) ice-cube splash cannon.
- **Locked Winner:** **Roof turret at `(0.0, +86.0, +260.0 mm)`** with **`±110°` yaw** and **`150–230 mm` telescoping `Ø27 mm` boom (`170 / 200 / 230 mm` stops)** lets the unit sit flush against the backsplash on **either left or right sink wing** at a natural `±66°–79°` yaw. Parking the narrow drop snout at **`(X_tf = ±22.0, Y_tf = -162.0, Z = +216.0 mm)`** (`12.9 mm` forward of Touch-Flo's display cover) with `8.0°` self-converging exit and **`20 kHz` PWM laminar flow (`0.90 m/s`)**: (a) hits within **`14.7 mm`** of Touch-Flo's jet at pint rim (`Z = 140`) and **`30.8 mm`** at rocks rim (`Z = 80`), (b) gives **`181.0 mm` clear height** over the `35 mm` tray (fits Derek's `174 mm` Yeti with `+7 mm` clear!), and (c) locks **`+36.0 mm` geometric anti-siphon** above `Z_bottle_full = 180 mm`.

---

## DD-04: Elevated Dual-IMX708 Boom Optics (`Z = 272.0 / 267.4 mm`, Strictly Downward `α ≥ 30° / 25°`)
- **Round 1 Conflict:** `r1-mech` placed 1× IMX708 at `Z = 206 mm` (`±38°` baffle); `r1-ai` placed 1× unbaffled IMX708 at `Z = 215 mm`; `r1-sys` placed Cam 1 at `Z = 196 mm` + Cam 2 at `Z = 125 mm` pitched **`+5°` UPWARD**; `r1-biz` paired 1× IMX708 with a phantom 5 MP USB UVC cam.
- **Why Every R1 Camera Pose Failed:**
  - `r1-mech`'s `Z = 206 mm` hood was **mathematically blind to Touch-Flo's tip (`72.4°` vs. `48°` baffle)**, clipped half the pint rim, and placed every tray glass `33.8–45.3 mm` from the lens (**inside IMX708's `50 mm` min focus!**).
  - `r1-sys`'s `+5°` upward Cam 2 shot **`+38.5°` above horizontal** (`6.0 ft` high at `1 m`), filming faces across the kitchen.
  - Both `r1-sys` and `r1-ai` assumed simultaneous IMX708 `120 fps` + `HDR` + `102° × 67°` FOV, which is hardware-impossible (`120 fps` crops to `66.7%` / `79° × 48°`; full-FOV HDR maxes at `30 fps`).
- **Locked Winner:** **2× identical `Pi Camera Module 3 Wide` (`SC1224`, IMX708)** both riding **ON the swiveled gooseneck boom** (so both views track Touch-Flo identically on left or right sink wings!), running native full-FOV **`2304 × 1296 @ 30 fps` Quad-Bayer HDR** (`1/120 s` shutter multiples against LED flicker):
  - **Cam 1 (Overhead Canopy):** `18 mm` aft of nozzle, **`Z = +272.0 mm`**, `14°` fwd, baffle **`α ≥ 30.0°` down**.
  - **Cam 2 (Oblique Air-Gap Stream):** `72 mm` aft of nozzle, **`Z = +267.4 mm`** (`266.0 mm` in the Blender benchmark rig), `38°` fwd, 360° lofted baffle **`α ≥ 25.0°` down** (`25.45°` as-built pupil-rim baffle).
  - **100% Verified Pass:** All 13 Sink-Side & Standalone targets sit **`≥ 63.5 mm`** from both lenses (`>50 mm` min focus), strictly inside FOV and strictly inside both downward baffles (`r_0 = 471.1 mm` Cam 1; `573.4 mm` @ `25.0°` spec / `562.0 mm` @ `25.45°` as-built rim Cam 2). Privacy claims state honestly that standing adult faces are physically excluded while leaning over the sink or a child on a step-stool at the sink edge can enter the lower cone.

---

## DD-05: Zero-Solenoid Metal-Free Anti-Drip (`HAX49-PP0` + Post-Cured Silicone Slit Boot + `35 ms` Relief)
- **Round 1 Conflict:** Four incompatible stacks: Beduan metal NC solenoids (`r1-mech`, `r1-ai`, `r1-biz`), `$160+` external NC pinch solenoids (`r1-safety`), `0.5 psi` `HAX49-PP0` alone with zero solenoid (`r1-sys`), and `75 ms` (`-0.45 mL` / `90 mm`) reverse suck-back (`r1-ai`).
- **Why All Four R1 Stacks Failed:**
  - **Beduan NC Solenoids (`B07NWCQJK9`):** Non-food metal plunger + `4–6 W` coil heat in room-temp pH 2.2 phosphoric acid + Diet Mtn Dew OJ/benzoate catalyzes benzene and bakes gum arabic/sugar into cement. (`r1-biz`'s 48-hr dead-head jog stalls or drips on a non-recirculating line.)
  - **External NC Pinch Solenoids:** Real industrial units cost `$90–$240/pair`, add 4 wet splice barbs, and clamping soft silicone flat 99.9% of the time causes permanent compression set / wall stiction within 6–12 months (violating 10-year zero-field-service).
  - **`75 ms` (`90 mm`) Air-Suck:** Physically self-contradictory behind a check valve (pulls vacuum/bubbles), or invites fruit flies and thermal drool on an open bore.
- **Locked Winner:** **Zero solenoids, 100% metal-free wetted path:** **`+36.0 mm` geometric anti-siphon** (`Z_tip 216 > Z_bottle_full 180`, negative idle head) + **`Ark-Plas HAX49-PP0`** (`U.S. Plastic #96175`, `$0.81/ea`, FDA PP + silicone, `1.9 psi` reverse prime-lock = `38×` margin) + **tool-free snap-off post-cured (`4 h @ 200 °C`) BBDINO 40A platinum-silicone cross-slit exit boot** (100% fruit-fly exclusion + crisp cutoff, zero OEM Vernay MOQ) + **`35 ms` DRV8870 elastic pressure-relaxation pulse** (relieves stored `+5 psi` BPT pressure to `~0 psi` without pulling air) + **automatic `1.5 s` reverse air-clear** on bottle removal or `>48 h` idle (solves `7.8 mL` warm-line stagnation!). Same stocked `Ark-Plas HAX49-PP0` + dry `5–10 µm` PTFE breather solves bottle vacuum venting (eliminating the MOQ-1,000 `Nordson SCV67230` and wet-out-prone `0.2 µm` ePTFE membrane!).

---

## DD-06: `35.0 mm` Overhanging Scale Tray, Cast Silicone Basin & `0.000 V` Flush Female Base Pogos
- **Round 1 Conflict:** `r1-mech` specified a `26.0 mm` tray with printed PETG drip pan and flush female base pogos; `r1-sys` and `r1-biz` put **male spring pins** on the exposed base with `0.5%` voltage polling; `r1-safety` specified cast 40A silicone pan + `316L` grate + Hall-gated `0.000 V` dead-rail + `BSS138` isolation.
- **Why `26 mm` Tray, PETG Pan & Exposed Male Pins Failed:** `26 mm` had a **`-4.5 to -6.5 mm` vertical stack deficit** (M5 SHCS punched `2 mm` through the floor!), an internal air gap invited capillary caramel gluing of the load cell, thin PETG ($T_g \approx 80\ ^\circ\text{C}$) warps in `75 °C` dishwashers, and `31.5M` annual voltage pulses across wet exposed spring barrels drive rapid galvanic seizure beside a sink.
- **Locked Winner:** Honest **`35.0 mm`** stack (`5` feet + `4` base w/ flush M5×12 FHCS + `1.5` clearance + `12.7` `TAL220B` + `1.5` boss + `3` frame + `5.8` basin + `1.5` `316L` grate), **cast 40A silicone dishwasher-safe basin (`129.8 mL`, `230 °C`) with `3.0 mm` overhanging mushroom-cap eave** (overflow sheds outside the scale plinth — zero capillary binding!), and **flush FEMALE `YYFKGCP` pads recessed on Base (`Z = 16 mm`, `4 mm` drip brow) / MALE pins on Tray** with **Hall-gated `0.000 V` dead-rail + `TPS2553DDBVR` (`C521201`, `R_ILIM = 200 kΩ` within TI's `232 kΩ` spec!) + `2× BSS138` (`C78284`) I2C isolators**.

---

## DD-07: `Raspberry Pi CM4102000` (5 GHz, Dual CSI, In-Stock) Over `Pi Zero 2 W` & OOS `Pi 5 2 GB`
- **Round 1 Conflict:** Four docs picked `Pi Zero 2 W` (`$15`, 2.4 GHz Wi-Fi 4, 512 MB RAM, 1× CSI); `r1-sys` picked `Pi 5 2 GB` (`SC1642`, claimed `$55` — actually `$77.50` and `0` in stock at Digi-Key in Dec 2026!).
- **Why Both Failed:** `Pi Zero 2 W` is jammed by every 2.45 GHz kitchen microwave oven, lacks a 2nd CSI port (forcing a phantom USB UVC camera), and risks OOM on 512 MB RAM. `Pi 5 2 GB (SC1642)` violates `sourcing.md` stock availability.
- **Locked Winner:** **`Raspberry Pi CM4102000`** (Lite, **2 GB LPDDR4**, **5 GHz Wi-Fi 5**, **2× native MIPI CSI-2**, Digi-Key `SC0667`, thousands in stock, `~$47.50`) + **`Waveshare CM4-IO-BASE-A`** (`~$21–$25`). Costs `~$66` total, idles cooler (`~1.9 W` passive `0 dBA` in rear-upper pierced-flute chimney — zero bottle warming!), stays cleanly within `TPS54302DDCR`'s `3.0 A` budget (`1.28 A` peak = `57%` margin), and ships today.

---

## DD-08: Frozen `ATtiny202` Pump Supervisor, `AO4407A` + `4 A` Fuse, Panelized 2L PCBA & Working Privacy LED
- **Round 1 Conflict:** Both `r1-sys`'s `CD4060BM` (`11.3 s` wall-clock) and `r1-safety`'s analog RC (`7.3 s`, `τ_off = 47 s`) failed normal kitchen use; `r1-sys`/`r1-mech` used undersized SOT-23 `AO3407A` with no fuse; `r1-safety` hot-cut CSI `3.3 V` (crashing `libcamera`); `r1-sys` lit the privacy LED 24/7 on `5V_PI`; `r1-sys` ordered 3 separate PCBAs (`+$32` freight penalty) and put `STATUS_LED_B` on noisy `GPIO43`.
- **Locked Winner:**
  1. **Hardware Safety:** Fuse-locked 8-pin **`ATtiny202-SSNR` (`C615531`, `$0.45`)** integrates **true cumulative motor ON-time per channel (`6.50 s` / `≤ 93 mL` hard ceiling, independent `3.0 s` idle reset)** + `TPS3823` (`C7719`, 1.6 s WDT) → passes `38 s` Brio pours AND back-to-back `6.0 s` rinses with zero X7R drift or `Q_MR` latch bugs!
  2. **Input Protection & Panelization:** `PJ-063AH` (8 A, `Z ≥ 18 mm` drip loop) → **`Littelfuse 0451004.MRL` 4.0 A SMD fuse (`C27515`)** → **`AO4407A` (`C16072`, −12 A)** + `BZT52C15` → **`SMAJ15A` (`C571368`, downstream of `Q1` on protected `V12`)**. Panelize `tray-scale` + `optics-ring` + `bay-temp` + `3×` Hall tabs onto **one mouse-bitten 2-layer Economic JLCPCB panel** (2 total JLCPCB orders).
  3. **Working Privacy Hardware & Clean Pinout:** Physical slide shutter hardware-kills **`5V_CM4 = 0 V`** (clean full vision shutdown, zero CSI back-powering); front amber activity LED (`Kingbright WP7113SYC`, `X = +32.0 mm`) powered from `5V_CM4` (`R63 = 470 Ω`, `J11.CAM_A/CAM_K`) and driven by **`CAM0_EN OR CAM1_EN`** (OFF at idle, ON strictly while IMX708 streams, dead-off when shutter closes!); blue `ON` LED (`X = -68.0 mm`) hardwired to **`5V_SYS` via `R56 = 0 Ω` (`J11.ON_A`)** (`GPIO43` becomes **`D11 (1N4148W) + 1 kΩ R30 + 100 kΩ R62`-isolated `SHUTTER_STAT`** input).

---

## DD-09: `Waveshare 1.47"` Front Brow + Physical `Plain Water` Bypass & No Over-Sink Mode C Ambush
- **Round 1 Conflict:** `r1-mech` chose `4.3B` on a `30°` top facet; `r1-sys`/`r1-biz` chose `1.47"` (`HSM-0097`). **Zero Round 1 docs solved pouring plain unflavored sparkling water**, and `r1-ai` auto-fired Mode C on any motionless glass over the sink after `400 ms`.
- **Locked Winner:** **`Waveshare 1.47"` (`HSM-0097`)** on the front brow (`Z = 212–250 mm`, `+134.2 mm` sightline clearance under `17"` rails, saves `$20+` & matches Derek's one-thing-at-a-time clarity) paired with a sealed **front physical pushbutton (`GPIO21`)** where a **short tap cycles `Flavor A → Plain Water (Bypass) → Flavor B`** and **press-and-hold dispenses offline forever**. **Mode C never auto-fires over an open sink** — only on the Countertop Scale Tray or via 1-tap screen confirm.

---

## DD-10: Streaming Multimodal Live API, Foam/Hand Realism & True `0 B` ZDR (Local CM4 RAM Audit)
- **Round 1 Conflict:** `r1-safety` promised `0 B` cloud retention while `r1-biz` built a 7-day Cloudflare R2 photo gallery; `r1-ai` omitted foam heads (`40–60 mm`), treated any hand near the glass as a veto, used `VL53L5CX` as a hard clear-glass veto, relied on acoustic drop while its own brushed motor ran, and ran sequential `650–1,800 ms` HTTP calls.
- **Locked Winner:** **True `0 B` Cloud ZDR** (zero R2/S3 storage; last 10 cropped pour thumbnails kept **strictly in local volatile CM4 RAM** for LAN/BLE app inspection!), **persistent Streaming Multimodal Live API** (pre-arms inside the `400 ms` reach window), **`hand_holding_vessel` authorized vs. `bare_hand_only` veto**, **foam-immune Mode A dosing** (no early foam/color cutoffs), **soft ToF fusion** (no clear-glass false vetoes), **Cam 2 air-gap primary stop** (pump-blanked mic for onset only), and all missing physics locked into the **20-Scenario Modal Blender Cycles Suite**.

---

## DD-11: Honest Reconciled Pricing (`$949` Founder / `$749→$699` Std), `$15/mo` w/ 3-Yr Coverage, Free Scale Mode & App Store 3.1.3(f)
- **Round 1 Conflict:** `r1-ai` pitched `$12/mo` omitting `$4.09/mo` of real operating costs; `r1-biz` pitched `$15/mo` with an underfunded "10-Year Unlimited Free Swap" + legally irreversible "Price-Locked Forever" + App-Store-violating in-app Stripe links + understated `$475` BOM (`-$140` missing parts, zero silicone casting labor); `r1-ai` paywalled local scale dosing.
- **Locked Winner:**
  1. **Reconciled BOM & Honest Hardware Pricing:** **`$635.44` (Qty 10) / `$495.46` (Qty 50) / `$363.36` (Qty 500)** *(immediate cost-down via `Adafruit 4541` + single-cart JLCPCB → `$618.58 / $484.21 / $363.36`)* + honest `3 h 30 m` labor (incl. silicone casting & 4 h post-cure) + `7%` return reserve → **`$699` Ring 1 Beta** (cash `-$53.51`, or **`+$11.90`** cash-positive at `$749` w/ `Adafruit 4541`), **`$949` Founder Edition** (full-cost profitable **`+$33.22`** / **`+$333.22` cash** after `$300` labor at Qty 50!), **`$749` Early Std → `$699` Scale Std** (**`+$159.07` full profit** / **`+$256.57` cash** at Qty 500).
  2. **Sustainable `$15/mo` (`$150/yr`) Magic Plan:** Includes **Founder 3-Year Price Lock** (no uncapped forever liability) and **3-Year Full Replacement-Unit Coverage (`$1.40/mo` accrual) + `$129` Years 4–10 flat-rate swap** — cleanly profitable from **100 to 400 pours/mo** (`+53.3%` at 180p baseline, `+25.4%` even at 400p, `+16.0%` even on Apple 15% IAP!) while still saving households **`$46/mo` (`$550/yr`) vs. cans**.
  3. **Fair Offline Boundary & App Store Compliance:** Manual button + BLE/LAN app + **Basic Countertop Scale Mode (`grams × 1/19`) are FREE forever (`$0/mo`)**. The iOS app strictly obeys **Guideline 3.1.3(f)** (read-only plan status; zero in-app Stripe links or pricing tables — Magic activates via QR card on `homesodamachine.com`).
