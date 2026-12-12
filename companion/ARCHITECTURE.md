# Home Soda Machine Companion — Canonical System Architecture (LOCKED)

**Document Status:** **LOCKED — Single Source of Truth for Phases 3–7**  
**Applies To:** BOM & PCBA (`companion/hardware/pcb/companion-*/`), Native Rust CAD (`companion/hardware/cad/`), Firmware (`companion/firmware/`), Vision & Cloud AI Router (`companion/ai/`), Modal Blender 5.1.2 Photorealistic Simulation (`companion/sim/`), Safety & Lifecycle (`companion/safety/`, `companion/lifecycle/`), iOS (`companion/ios/`), Web (`companion/web/`), Brand & Business (`companion/brand/`, `companion/business/`).  
**Units & Conventions:** Linear dimensions in **mm** (meters in Blender §5), angles in **degrees**, currency in **USD**, current/power in **A / W**. Every component is a verified, stock-available MPN; **zero phantom alternates, zero TBDs, zero unresolved tradeoffs.**

---

## 0. Canonical Locked Parameters (Master Table)

Every downstream engineering, simulation, app, web, and business track reads from this table verbatim.

| Domain | Parameter | Locked Canonical Value |
|---|---|---|
| **Identity** | Product Name / Short Name | **Home Soda Machine Companion** (**Companion**) |
| | AI Subscription Name | **Magic** (Home Soda Machine Magic) |
| | Hero Line / Brand Hook | *"You trust it to drive your car — do you trust it to drive your sink?"* / *"He hates these cans."* |
| | Brand Palette | Big Blue: Cobalt `#1749D1`, Navy `#10319C`, Ice `#DCE6FF`, Orange `#FF9152`, White `#FFFFFF`, Paper `#F2F5FA` |
| **Envelope** | Main Body (`W × D × H`) | **`180.0 × 236.0 × 260.0 mm`** (`7.09" × 9.29" × 10.24"`) |
| | Overall Height w/ Gooseneck Crown | **`293.5 mm`** (`11.56"`) — **`138.5 mm` clear** under `17"` (`432 mm`) light rails, **`163.5 mm` clear** under `18"` (`457 mm`) cabinets |
| | Footprint w/ Detachable Scale Tray | **`180.0 × 408.0 mm`** (tray adds `172.0 mm` forward at `Z = 0.0 .. +35.0 mm`) |
| | Structural Material & Fluting | **Polymaker Fiberon PET-GF15 Matte Black** (`sRGB [0.20, 0.20, 0.21]`, roughness `0.85`); **`164` flutes @ `4.9476 mm` pitch** (`4.0 mm` wide, `1.2 mm` deep), smooth `R12.0` corners, `SHOW_EDGE_R = 6.0 mm`, `Z_SEAM = 136.0 mm` |
| | Base Ballast & Stability | **`4.76 mm` (`3/16"`) SendCutSend A36 steel plate** (`162.0 × 212.0 mm`, `1,274.3 g` / `1.27 kg`, `5×` decoupled `M5×12` FHCS) + `5.0 mm` cast 40A silicone feet; **`CG_Z = 96.7 mm`**, empty mass **`4.17 kg`** (`5.01 kg` full), empty bay-door tip force **`20.4 N`** (`5.1×` over `4.0 N` door magnets) |
| **Bottle Docks** | Capacity & Compatibility | **2× upright 440 mL bays** (`X = ±42.0, Y = +48.0, Z_base = +16.0 mm`), handling **both** Gen-1 (`Ø69.9 × 193.0 mm`) and Gen-2 rPET (`Ø64.8 × 197.6 mm`) retail bottles with zero adapters |
| | Kinematics & Swap Clearance | Bottom-hinged **`25°` forward tilt-out cradles** (`Y_piv = 8.0, Z_piv = 14.0 mm`) + **one-piece captive-rail upright twist-lock dock head** (integrated tapered 40A platinum-silicone mouth seal `Ø18–36 mm` ID + quarter-turn lock collar + double-lip wiper + rigid PTFE dip tube `L = 178 mm` + dry vacuum vent — zero loose tethered corks). Peak swap `Z = 378.9 mm` (**`+53.1 mm` under `17"` rail**; **`+90.4..+143.7 mm` clear of swiveled gooseneck**) |
| **Gooseneck** | Swivel Turret & Telescoping Reach | Roof turret at **`(X = 0.0, Y = +86.0, Z = +260.0 mm)`**, **`±110°`** friction-damped yaw (`0°` center detent), `Ø27.0 mm` 2-piece telescoping boom **`L = 150–230 mm`** (indexed stops **`170 / 200 / 230 mm`**, single recessed underside M3 lock screw). **100% left/right sink symmetric.** |
| | Dispense Outlet Elevation & Alignment | **`Z_tip = +216.00 mm`** (`+36.0 mm` geometric anti-siphon above `Z_bottle_full = +180.0 mm`; **`181.0 mm` clear cup height** over `35.0 mm` tray — fits Derek's `174 mm` 20 oz Yeti!). Sink-side parks at **`(X_tf = ±22.0, Y_tf = -162.0, Z = +216.0)`** aligned to Touch-Flo's `Z = 188.39 mm / Y = -134.0 mm` `40°` water jet (`14.7 mm` sep @ pint rim, `30.8 mm` @ rocks rim). |
| **Fluidics** | Pumps, Anti-Drip & Wetted Path | **2× `Kamoer KPHM600-SW3B17`** (`HSM-0044`, 20 kHz PWM smooth `0.90 m/s` laminar flow) + **100% metal-free wetted path** (virgin PTFE dip tubes `Ø4.0×2.5 mm`, PharMed BPT `#17`, neoFlo black `4×2.5 mm` LLDPE, `neoFit ARD4M4-E`) + **4× `Ark-Plas HAX49-PP0`** (`U.S. Plastic #96175`, 2× tip reverse prime-lock + 2× dock vacuum vents) + **snap-off post-cured 40A platinum-silicone cross-slit tip boot** + **`35 ms` DRV8870 pressure-relaxation pulse** + **auto `1.5 s` reverse air-clear** on swap / `>48 h` idle. **Zero solenoids.** |
| | Bottle Storage Policy | **Unchilled 100% UV-opaque thermally isolated bay** (`≤ +1.5 °C` above ambient, logged via `LM75A` `0x48`) + `Ark-Plas HAX49-PP0` check + dry `5–10 µm` PTFE breather. Honest 14 d amber / 21 d swap disclosure for Diet Mtn Dew; Arrhenius timer for Pepsi Zero Sugar (21 d / 35 d @ 23 °C); 60 d Diet Pepsi. |
| **Scale Tray** | Detachable Magnetic Scale Stack | **`180.0 × 172.0 × 35.0 mm`**, `TAL220B` 5 kg load cell + potted `NAU7802SGI` (`C2614351`, `I2C1 0x2A`, `80 SPS`) + **cast 40A platinum-silicone lift-out basin** (`129.8 mL`, **`3.0 mm` overhanging mushroom-cap eave** preventing capillary binding, `230 °C` dishwasher-safe) + **`1.5 mm` `316L` SS grate** (`166.0 × 156.0 mm`). |
| | Magnetic Pogo Interface | Owned **`YYFKGCP` 4P** (`B0GCBNTBT8`): **flush FEMALE pads recessed on Base (`Y = 0, Z = +16 mm`, `4 mm` drip brow)** / **MALE spring pins on Tray**; **Hall-gated `0.000 V` dead-rail** + `TPS2553DDBVR` (`C521201`, `R_ILIM = 200 kΩ` → `135 mA`) + `2× BSS138` (`C78284`) I2C isolators + `100 Ω` (`C22775`) + `10 kΩ` (`C25804`) pull-ups + `ESD9B3.3ST5G`. |
| **Compute** | Real-Time Safety MCU + Vision SBC | **`ESP32-S3-WROOM-1-N16R8`** (`C2913202`, real-time pumps/safety/sensors/UI/BLE/offline) + **`Raspberry Pi CM4102000`** (Lite, 2 GB LPDDR4, **5 GHz Wi-Fi 5**, dual native MIPI CSI-2, Digi-Key `SC0667`) on **`Waveshare CM4-IO-BASE-A`** (`SanDisk High Endurance 32 GB` microSD read-only OverlayFS; passive `40×40×12 mm` heatsink in rear-upper pierced-flute chimney, `0 dBA`). Linked via `921.6k` `TinyProto Fd` UART (`J4` 8P w/ dual `5V_CM4` + dual `GND`). |
| **Cameras** | Dual Synchronized IMX708 Optics | **2× identical `Raspberry Pi Camera Module 3 Wide`** (`SC1224`, 12 MP Sony IMX708, PDAF `≥50 mm`), locked to native uncropped **`2304×1296 @ 30 fps` Quad-Bayer HDR** (`1/120 s` shutter multiples). **Cam 1 (Overhead):** `18 mm` aft of tip, `Z = 272.0 mm`, `14°` fwd, baffle **`α ≥ 30.0°` down**. **Cam 2 (Oblique Air-Gap):** `72 mm` aft on boom, `Z = 267.4 mm` (`266.0 mm` Blender benchmark rig), `38°` fwd, 360° lofted baffle **`α ≥ 25.0°` down** (`25.45°` as-built rim). **100% targets `≥ 63.5 mm` & inside FOV/baffle.** |
| **Sensors & UI** | Secondary Sensors, Display & Physical Control | `VL53L5CX` 8×8 ToF (`C3178303`, `0x29`), `VEML7700` lux (`C1850416`, `0x10`), `LM75AD-118` bay temp (`C7963`, `0x48`), `MSM261S4030H0R` top-port I2S mic (`C2840615`, local RAM FFT only), `6×` OSRAM `GW JTLMS1` 4000K 2835 fill LEDs (`C5210950`, `20 kHz` PWM). **`Waveshare 1.47"` touch (`HSM-0097`)** on front brow (`Z = 212–250 mm`, `+134 mm` clear under `17"` rail) + **recessed shadow-hidden blue `ON` LED** (`B08G4Z6KPV` on `5V_SYS` via `0 Ω`) + **front-brow amber Activity LED** (`Kingbright WP7113SYC` on `5V_CM4`) + **physical front tactile control** (`E-Switch PV5S64011`, `12 mm` IP65; short-tap cycles **`Flavor A · Plain Water [Bypass] · Flavor B`**; press-and-hold offline pour). |
| **Power & Safety** | External Brick, Input Protection & HW Watchdog | **`Mean Well GSM60B12-P1J`** (12 V / 5 A / 60 W, **Class-II 2×MOPP**, `<50 µA` touch leakage, `0 VAC` on counter) → **`Same Sky PJ-063AH`** (8 A, `Z ≥ 18 mm` drip loop) → **`Littelfuse 0451004.MRL` 4.0 A SMD fuse (`C27515`)** → **`AO4407A` (`C16072`, −12 A)** → **`SMAJ15A` (`C571368`, downstream of `Q1`!)**. **2-layer independent HW pump safety:** `TPS3823-33DBVR` (`C7719`, 1.6 s MCU WDT w/ `J13` `WDT_EN` factory-flash shunt) + frozen non-OTA **`ATtiny202-SSNR` (`C615531`, `5.0 MHz` SOA-compliant, `190.6 µs` tick, `50 ms` boot-idle interlock)** enforcing **`6.50 s` cumulative motor ON-time per channel (`≤ 93 mL` hard ceiling)** w/ independent `3.00 s` idle reset gating `2× SN74LVC2G08DCTR` (`C352973`). |
| **Privacy** | Physical Shutter, Activity LED & Cloud Retention | **Physical matte-black slide shutter** mechanically blocks both lenses (exposing Brand Orange `#FF9152`) AND hardware-kills **`5V_CM4 = 0.00 V`** via diode-isolated `SHUTTER_OPEN` gate (`U10`; ESP32-S3 offline button & scale stay active!). **Front-brow amber Activity LED (`Kingbright WP7113SYC`)** powered strictly from `5V_CM4` (hardware-dead `0.00 V` whenever shutter is closed; active during CM4 `CAM0_EN OR CAM1_EN` streaming). **Strict `0 B` Cloud ZDR** (zero R2/S3 storage; last 10 cropped pour thumbnails kept strictly in local volatile CM4 RAM for LAN/BLE app preview; **zero audio upload**). |
| **PCBAs** | Custom `tscircuit` Board Portfolio | **2 JLCPCB orders total:** (1) **`companion-mainboard`** (4L, `85.0 × 65.0 mm`, ENIG + POFV, Standard PCBA, top SMT + 12 THT), (2) **`companion-subpanel`** (2L, `92.0 × 66.0 mm`, Economic PCBA, pure top SMT, 0 THT, 0 via-in-pad) containing `companion-tray-scale` (`46×24 mm`) + `companion-optics-ring` (`44×48 mm`) + `companion-bay-temp` (`30×16 mm`) + `3×` Hall tabs (`22×19 mm`) on one mouse-bitten panel. |
| **AI & Sim** | Cloud Router & 20-Scenario Cycles Suite | **Persistent Multimodal Streaming Live API** (Gemini Live / OpenAI Realtime Vision fast lane + Frontier Reasoning Pro/Opus escalation) on server-side hot-swappable router; verified across **20 photorealistic Modal Blender 5.1.2 L40S Cycles scenarios** (including 40–60 mm Diet Cola foam, hand-held sink glasses, 940 nm clear-glass ToF multi-path, pump noise, and 6 hard traps with **0.0% FPR release blocker**). |
| **Business & Pricing** | BOM, Production, Hardware & Subscription | **Delivered BOM (Live Dec 2026 Verified, synced to [`bom.md`](hardware/bom.md)):** **`$635.44`** (Qty 10) / **`$495.46`** (Qty 50) / **`$363.36`** (Qty 500) *(immediate `-$16.86` lever via `Adafruit 4541` + single-cart JLCPCB → `$618.58` / `$484.21` / `$363.36`)*. **Print / Labor:** `53.4 h` H2C (`26.7 h` steady-state wall clock on 2× H2C), `3 h 30 m` attended (`$350` @ Qty 10) / `3 h 00 m` (`$300` @ Qty 50). **Hardware:** **`$699`** Ring 1 Beta (`C001–C010`, `$749` alt w/ `Adafruit 4541` for cash-positive pilot) / **`$949`** Founder Edition (`C011–C060`, 3 mo Magic) / **`$749`** Early Std (`C061–C200`) → **`$699`** Scale Std (`C201+`, 1 mo Magic). **Subscription:** **`$15/mo`** (`$150/yr` annual, Founder 3-Year Price Lock, includes **3-Year Full Replacement Coverage + `$129` Years 4–10 Factory Swap**; Stripe web checkout on `homesodamachine.com`; pure iOS Guideline 3.1.3(f) app). **Free Offline Forever (`$0/mo`):** Manual button hold/shots, BLE/LAN app, AND **basic Countertop Scale Mode (`grams × 1/19`)**. |

---

## 1. Product Mission, Physical Envelope, Aesthetics & Stability

### 1.1 Product Identity & Mission
**Home Soda Machine Companion** is a plug-in, zero-plumbing, zero-drilling countertop optical flavor-dosing appliance that brings the Home Soda Machine's turn-the-handle, real brand-name PepsiCo/SodaStream soda experience to **any existing cold carbonated water source**—a Lillium, Brio, Grohe Blue, Quooker CUBE, or Zip HydroTap at the sink (**Sink-Side Mode**, drip tray removed), or a chilled sparkling carafe/bottle anywhere on the kitchen counter (**Countertop Mode**, magnetic scale tray snapped on).

- **Offline Integrity:** The hardware works 100% offline forever (`$0/mo`) via the physical tactile button/display and local gravimetric scale tray (`grams × 1/19`). Customers subscribe to **Magic (`$15/mo`)** for hands-free optical co-dispensing beside any tap, ice/foam/opaque-tumbler intelligence, household cup memory, and continuous frontier AI upgrades.
- **Lineup Alignment:** Companion sits on Rungs 1–3 of the Curator Ladder (`$699–$949` standalone, or `~$1,948` paired with an off-the-shelf Lillium + 5 lb CO₂ tank), collapsing the Ring 1 trust wall while feeding upgrades to the `$5,500–$7,500` integrated under-counter Home Soda Machine (zero countertop box, chilled 2–4 °C reservoirs, `$0/mo` subscription).

### 1.2 Master Coordinate Frame & Dimensional Envelope
Matches Home Soda Machine `enclosure` and `faucet` handedness identically:
- **`+Z` Up:** **`Z = 0.00 mm`** is the **kitchen countertop surface**. (Standard US counter = `914 mm` / `36.0"` above floor; standard upper cabinets sit at `Z = +457 mm` / `18"` or `Z = +432 mm` / `17"` with under-cabinet light rails.)
- **`±X` Lateral:** **`X = 0.00 mm`** is the Companion's vertical plane of **exact bilateral symmetry** (`-X` = user's left facing the unit, `+X` = user's right).
- **`-Y` Forward / `+Y` Aft:** **`Y = 0.00 mm`** is the **front flat datum plane of the Companion main body**.
  - Inside main body: `X ∈ [-90.0, +90.0]`, `Y ∈ [0.0, +236.0]`, `Z ∈ [+5.0, +260.0]` (`180.0 W × 236.0 D × 260.0 H mm`).
  - Detachable magnetic drip tray: `X ∈ [-90.0, +90.0]`, `Y ∈ [-172.0, 0.0]`, `Z ∈ [0.0, +35.0]`.
  - Gooseneck crown: `Z_crown = +293.5 mm` (**`138.5 mm` clear** under `17"` light rails; **`163.5 mm` clear** under `18"` upper cabinets).

```text
          FRONT ELEVATION (looking +Y)                      RIGHT SECTION (X = +42 mm bottle bay & pump)
     X=-90           X=0           X=+90                 Y=-172         Y=0     Y=+48      Y=+126     Y=+236
                 ╭─────────╮       Z=293.5 Gooseneck            ┌──────────────┬────────────────┐    Z=293.5
                 │ Ø27 Arm │       Z=260.0 Roof                 │[Cam1 Z=272]  │  [Turret Y=86] │    Z=260.0
     ┌───────────┴─────────┴───────────┐                 ┌──────┴───┐   [Cam2] │   ┌──────┐     │
     │  [ON]  [ 1.47" Touch ] [A|H2O|B]│ Front Brow      │Noz Z=216▼│  Z=267.4 │   │CM4 + │Chim-│ Z=212..250
     ├────────────────┬────────────────┤ Z=210.0         │          │  ┌───────┴───┴─Sink─┤ney  │
     │ ▓▓▓▓▓▓▓▓▓▓▓▓▓▓ │ ▓▓▓▓▓▓▓▓▓▓▓▓▓▓ │                 │          │  │[Bung+Wiper+Vent] │     │ Z=200.0
     │ ▓  Fluted Bay  │ ▓  Fluted Bay  │ Bay A/B         │  181mm   │  │ ┌───┐     │      │Dry  │
     │ ▓   Door A     │ ▓   Door B     │ X=±42.0         │  Clear   │  │ │440│     │[KPHM │Rear │ Z=160..227
     │ ▓ (25° Tilt-   │ ▓ (25° Tilt-   │ Y=+48.0         │  Cup     │  │ │mL │     │ 600  │Vault│ [Main
     │ ▓  Out Cradle) │ ▓  Out Cradle) │ Z=16..200       │  Zone    │  │ │Bot│     │ Pump]│PCBA]│  Name-
     ╞════════════════╧════════════════╡ Z=136.0 Seam    │ (Fits    │  │ │tle│     │      │     │  plate]
     │ ▓▓▓▓▓▓▓▓▓▓▓▓▓▓ │ ▓▓▓▓▓▓▓▓▓▓▓▓▓▓ │                 │  Yeti!)  │  │ └───┘     │      │[DC] │ Z=18..52
     ├──────────────[====]─────────────┤ Z=35.0  ┌───────┴──────────┴──┤[16mm]═════╧══════╧═════┤ Z=14.0 Floor
     │  [4.76mm Steel Ballast Plate]   │ Z=9.0   │ 35mm Scale Tray     ╞[Pogo Female][Ballast]  │ Z=5.0
     └──[5mm foot]──────────[5mm foot]─┘ Z=0.0   └──[5mm]────────[5mm]─┴─[5mm]────────────[5mm]─┘ Z=0.0 Counter
```

### 1.3 Exterior Aesthetic Continuity & Bambu H2C Printability
Directly follows the flagship enclosure design language (*1. Fewer edges > 2. Thicker material; zero skeletal ribs; zero witness lines*) and `petgf.profile.json`:
- **Primary Shell Material:** Polymaker Fiberon **PET-GF15 Matte Black** (`0.4 mm` tungsten-carbide nozzle, `0.20 mm` first layer, **`0.24 mm` uniform ordinary layers** on vertical fluted walls to prevent sheen bands, `0.08 mm` adaptive strictly on inward/top show rounds, 2 wall loops, 15% gyroid, `285 °C` / `90 °C` textured PEI, `0%` ordinary fan, `70%` overhang fan). **Zero PET-GF15 in liquid contact.**
- **Continuous Vertical Reeding:** Plan perimeter around `180.0 × 236.0 mm` with `CORNER_ROUND = 12.0 mm` smooth vertical corner columns:
  $$P = 2(180 - 24) + 2(236 - 24) + 2\pi(12) = 312 + 424 + 75.398 = \mathbf{811.398\text{ mm}}$$
  - **`FLUTE_COUNT = 164`** (even integer, symmetric about `X = 0`): pitch $= 811.398 / 164 = \mathbf{4.9476\text{ mm}}$ (within `+0.0136 mm` / `0.28%` of main enclosure's `4.9340 mm`). Groove width `4.00 mm`, depth `1.20 mm`, `5.00 mm` smooth runout around `R12.0` corner columns, horizontal seam band, and rear nameplate land.
  - **Wall Backing:** Minimum outer wall **`9.00 mm`** (`10.5 mm` outside bottle bays → `7.8–9.3 mm` solid PET-GF behind every flute floor; zero telegraphing).
- **Monolithic Seamless Top Hood & Horizontal Seam (`Z_SEAM = 136.0 mm`):**
  - `companion-upper` (`Z = 136.0 .. 260.0 mm`, printed mouth-down on H2C) forms a **continuous seamless top roof** overlapping `companion-lower` (`Z = 5.0 .. 136.0 mm`, printed floor-down) via a `6.0 mm` downward drip skirt + `0.8 mm` capillary break inside a `16.0 × 2.0 mm` smooth horizontal seam band (`SHOW_EDGE_R = 6.0 mm`), clamped by **4× vertical black-oxide M5×100 corner-stack screws** into regular ruthex M5×9.5 heat-set inserts. Zero upward-facing seams or screw holes on the roof (IPX4 top-spill containment).
- **Signature Details:** Rear wall (`Y = +236.0 mm`) carries the **shared 2-color inlaid PETG First Edition Nameplate** (`80.0 × 90.91 × 3.36 mm`, 4× black M3×8 SHCS, `COMPANION · FIRST EDITION / UNIT C01 OF 50`, QR `HTTPS://HOSM.US/C001`) below `3.1 mm` **pierced-flute chimney exhaust louvers** (`Z = +195 .. +250 mm`), and a recessed bottom-center **DC Power Pocket (`Z = +18 .. +52 mm`, `28 mm` deep)** with a molded downward **drip-loop clip** so the unit sits flush against a backsplash.
- **Fastener Palette (`hardware/fasteners.rs`):** Strictly black-oxide stainless SHCS + regular ruthex inserts: **M2×6**, **M3×8**, **M3×12**, **M5×12 FHCS** (ballast & load cell), and **M5×100** (corner stack). Support Policy D: zero trapped normal supports; accessible `Tree Slim` only; bridged insert pilots.

### 1.4 Mass, Center of Gravity & Sink-Side Tip Stability (Verified)
Internal base floor integrates a concealed **`4.76 mm` (`3/16"`) SendCutSend laser-cut A36 steel ballast plate (`162.0 × 212.0 mm`, `1,274.3 g` / `1.27 kg`, powder-coated black, `5×` decoupled `M5×12 FHCS`)** seated between the `5.0 mm` silicone feet (`X = ±74.0, Y = 20.0 & 220.0 mm`) and `5.0 mm` sealed PET-GF floor:

| Load Condition (Drip Tray Detached — Sink-Side Worst Case) | Total Mass | CG `(X, Y, Z)` (mm) | Front Restoring Torque | Forward Tip Force @ Bay Door (`Z = 190`) | Downward Tip Force @ Extended Spout (`Y = -125`) | Sideways Tip Force (`Z = 250`) |
|---|---:|---|---:|---:|---:|---:|
| **Empty Bottles (Worst Case)** | **`4.17 kg`** | `(0.0, 110.7, 96.7)` | **`3.88 N·m`** | **`20.4 N` (`4.6 lbf`)** *(5.1× over `4.0 N` door magnets!)* | **`27.5 N` (`6.2 lbf`)** | **`12.4 N` (`2.8 lbf`)** |
| **Full 440 mL Bottles (Nominal)** | **`5.01 kg`** | `(0.0, 100.2, 97.7)` | **`4.14 N·m`** | **`21.8 N` (`4.9 lbf`)** | **`29.4 N` (`6.6 lbf`)** | **`14.9 N` (`3.3 lbf`)** |

---

## 2. Mechanical & UX Architecture

### 2.1 Upright `25°` Tilt-Out Bottle Docks (Dual-Generation 440 mL, Threadless, Zero-Spill)
Both 440 mL retail SodaStream bottles sit **upright at the bottom of the enclosure** (`X = ±42.0 mm, Y = +48.0 mm`, clear bore `Ø75.0 mm`, `10.5 mm` outer walls, `9.0 mm` central divider), resting on removable washable `2.0 mm` cast silicone coasters at **`Z_bottle_base = +16.0 mm`** (full concentrate level **`Z_bottle_full = +180.0 mm`**).

1. **Universal Dual-Generation Upright Twist-Lock Head (One Piece, Zero Loose Corks, Zero Adapters):**
   - Handles both active US retail bottles interchangeably while keeping the bottle **100% upright** from counter to dock: **Gen-1 Traditional** (`Ø69.9 × 193.0 mm` capped, `~168 mm` uncapped, `Z_rim = 184 mm`) and **Gen-2 2024–2026 Clear rPET** (`Ø64.8 × 197.6 mm` capped, `~184 mm` uncapped, `Z_rim = 200 mm`).
   - All sealing, wiping, venting, and dip-tube hardware is unified into **one solid captive dock head (`bottle-dock-head`)** riding on an integral rear guide slot inside each `25°` tilt-out cradle (magnetic upper park detent at `+180 mm` stroke; zero loose tethered parts). Its lower face carries a **post-cured 40A platinum-silicone tapered mouth bung (`Ø38.0 → Ø16.0 mm`, sealing any `Ø18–36 mm` ID neck)** inside a tactile quarter-turn ergonomic twist-lock bayonet collar that engages the cradle's matching cam ears—delivering the familiar SodaStream upright push-and-twist lock without requiring proprietary bottle thread geometry.
   - **Pre-CAD Caliper Gate:** Caliper physical US retail samples of both Gen-1 and Gen-2 bottles (mouth ID, neck OD, uncapped height, base punt depth) before cutting the cast-silicone mold for `mouth-seal-bung`.
2. **Integrated Double-Lip Wiper & Laterally Isolated Vacuum Vent:**
   - **Central Wiper & Rigid PTFE Lance:** The `Ø4.0 mm OD × Ø2.5 mm ID` rigid virgin **PTFE dip tube (`L = 178.0 mm`, `45°` beveled tip offset `6 mm` off bottle center to clear rPET punt)** is permanently bonded into `bottle-dock-head` and passes through a snap-in **double-lip `Ø3.6 mm` 40A silicone annular squeegee collar** retained at the mouth ring, stripping **`>95%`** of external film straight back into the bottle as the dock head rises along its rail. During normal seated operation the lance is **100% stationary** (zero wet sliding seal into any dry cavity!).
   - **Laterally Offset Dry Vacuum Vent:** Parallel vent bore inside `bottle-dock-head` routes upward into a dry elevated plenum housing a **metal-free `Ark-Plas HAX49-PP0` check valve (`U.S. Plastic #96175`, `0.5 psi` / `3.4 kPa` crack — well below rPET `12–15 kPa` paneling threshold, airtight at rest)** protected upstream by a dry **`Ø13 mm` `5.0 µm` hydrophobic PTFE splash/insect breather disc (`Sterlitech PTU501350`)** well above slosh level. Zero citrus-oil surfactant wet-out, zero fruit flies, zero aroma loss.
3. **Verified `25°` Bottom-Hinged Tilt-Out Swap Sequence (Clears Cabinets, Drip Tray & Swiveled Gooseneck!):**
   - Each fluted front bay door integrates a bottom-hinged bottle cradle (`Ø4.0 mm` 316 SS hinge pin at **`Y_piv = +8.0 mm, Z_piv = +14.0 mm`**), held closed by light **`4.0 N`** concealed magnets (zero tip-over risk) and sensed by a sealed **`DRV5032FADBZR` (`C140921`)** Hall switch (`BOTTLE_A_OK` / `BOTTLE_B_OK`).
   - **Opening a bay door automatically triggers a `1.5 s` reverse air-clear** on that channel's `KPHM600` (emptying the dip-tube internal column back into the bottle before withdrawal!).
   - **Kinematic Proof at `25.0°` Forward Tilt Stop:**
     - Bottle top-rear clears bay ceiling (`Z_max = 215.5 mm < Z_bay_ceil = 220.0 mm`); bottle bottom-rear lifts to `Z = +48.6 mm` (**`+13.6 mm` above the `35.0 mm` attached drip tray** — never requires detaching the tray!).
     - User gives the one-piece `bottle-dock-head` a **`90°` quarter-turn unlock and raises it straight up `178 mm`** along the `25°` cradle guide rail to its magnetic park detent: peak top position `(Y = -118.0 mm, Z = 378.9 mm)` clears **`17"` light rails by `+53.1 mm`** and **`18"` cabinets by `+78.1 mm`**, AND clears the swiveled gooseneck boom in Sink-Side Mode by **`+90.4 mm` (`45°` yaw) to `+143.7 mm` (`105°` yaw)**! **You never touch or un-calibrate the swiveled gooseneck when swapping bottles.**
     - User lifts the empty bottle straight out upright (`25°` tilt is `23°` shy of full-bottle spill angle), drops in a fresh uncapped upright 440 mL bottle, slides `bottle-dock-head` straight down into the mouth, gives a tactile quarter-turn twist lock, and clicks the fluted door shut (triggers automatic `0.9 s` quiet re-prime).

### 2.2 Symmetrical Left/Right Swivel Gooseneck & Touch-Flo Co-Dispense Alignment
1. **Roof-Mounted Bilateral Turret & Telescoping Boom:**
   - **Turret Datum:** Centered at **`(X = 0.00, Y = +86.00, Z = +260.00 mm)`** directly behind the bottle bays (vertical turret `Ø36.0 mm` PTFE/O-ring friction-damped journal, `~0.9 N·m` smooth positional hold, tactile center detent at `0.0°`, hard internal stops at **`±110.0°`**).
   - **Boom Profile:** Touch-Flo's exact **`Ø27.00 mm`** matte-black PET-GF15 cylindrical aesthetic (`Z_boom_CL = +280.0 mm`, top crown `Z = +293.5 mm`, underside `Z = +266.5 mm`), built as a 2-piece telescoping assembly (`gooseneck-arm-base` female outer + `gooseneck-arm-tip` male inner boom, `0.25 mm` running fit) with **`150.0 – 230.0 mm`** continuous reach, **3 tactile index stops (`170.0 / 200.0 / 230.0 mm`)**, and one recessed underside black M3×8 clamp screw.
   - **Internal Routing (`Ø18.0 mm` hollow bore):** 2× `Ø4.0 mm` black LLDPE flavor tubes + 2× `300 mm` Raspberry Pi 22-to-15-pin CSI FFC ribbons coiled in a `R ≥ 14 mm` clockspring loop (`±0.31` turn max) + 1× `Ø3.4 mm` shielded silicone sensor/fill-LED harness (`I2C0 + I2S0 + 5V/3V3/GND`). Zero rotary fluid seals!
2. **Verified Real-Kitchen Sink-Wing Placement Matrix (Left OR Right of Touch-Flo — 100% Identical Hardware):**
   Standard US countertop depth `648 mm` (`25.5"`), backsplash at `Y_tf = +62 mm` behind Touch-Flo shank (`Y_tf = 0`). Companion sits flush against the backsplash (`Y_rear = +57 mm`, `5 mm` gap → `Y_front = -179 mm`, `Y_turret_tf = -93 mm`) on **either the left (`-X_tf`) or right (`+X_tf`) counter wing beside the sink bowl**—zero wall collisions!

| Kitchen Configuration | Drip Tray | Companion Placement (TF Frame) | Boom Reach `L` | Turret Yaw `θ` | Nozzle Tip `(X, Y, Z)` | Clearance / Note |
|---|---|---|---:|---:|---|---|
| **Standalone Countertop** | **Attached** | Anywhere on counter | **`200.0 mm`** | **`0.0°`** (detent) | `(0.0, -114.0, +216.0)` (Comp) | Centered on `172 mm` tray; **`181.0 mm`** clear cup height |
| **Sink Wing — TF `75 mm` from edge** | Removed | `X_tf = ±170`, `Y_rear = +57` | **`166.0 mm`** | **`∓65.8°`** | `(±22.0, -162.0, +216.0)` (TF) | Flush to backsplash; `12.9 mm` fwd of Touch-Flo cover |
| **Sink Wing — TF `105 mm` from edge** | Removed | `X_tf = ±200`, `Y_rear = +57` | **`191.0 mm`** | **`∓68.8°`** | `(±22.0, -162.0, +216.0)` (TF) | Standard drop-in / undermount sink side wing |
| **Sink Wing — TF `135 mm` from edge** | Removed | `X_tf = ±230`, `Y_rear = +57` | **`219.1 mm`** | **`∓71.7°`** | `(±22.0, -162.0, +216.0)` (TF) | Wide offset secondary sparkling tap |
| **Sink Wing — Pulled Forward** | Removed | `X_tf = ±190`, `Y_rear = +10` | **`169.4 mm`** | **`∓82.5°`** | `(±22.0, -162.0, +216.0)` (TF) | Works with deep window sills / corner sinks |
| **Deep Rear Sink Deck** | Removed | `X_tf = ±155`, `Y_rear = +115` | **`183.4 mm`** | **`∓46.4°`** | `(±22.0, -162.0, +216.0)` (TF) | Peninsula / island sink with deep rear ledge |

3. **Verified Stream Convergence Against Touch-Flo (`OUTLET_Z = +188.39 mm`, `OUTLET_Y = -134.00 mm`, `40°` Jet):**
   - Companion's slender **`12.0 × 14.0 mm`** downward fluid snout drops `56 mm` below the canopy to **`Z_tip = +216.00 mm`**, exiting twin flush `Ø2.0 mm` cross-slit orifices (`±2.2 mm`) angled **`8.0°` forward along the swiveled boom** at **`0.90 m/s`** laminar speed (via 20 kHz PWM motor speed control — eliminates `8.5 mph` ice-cube splashback!).
   - Because `8.0°` points along the swiveled boom, it **automatically aims inward toward Touch-Flo on BOTH Left and Right placements** with zero hardware changes:
     - **At Pint Rim (`Z = +140 mm`):** Touch-Flo water hits `(0.0, -166.5)`; Companion hits `(±14.7, -165.0)` → **`14.7 mm` separation (`+22.8 mm` margin inside `Ø75 mm` glass!)**.
     - **At Rocks Glass Rim (`Z = +80 mm`):** Touch-Flo hits `(0.0, -195.6)`; Companion hits `(±10.5, -166.6)` → **`30.8 mm` separation (`+6.7 mm` margin inside `Ø75 mm` rocks glass — zero misses!)**.
     - **Standalone Tray (`Z = +35 mm`, `0°` yaw):** Hits `Y = -129.2 mm` (**`+42.8 mm` inside front tray edge `Y = -172 mm`**).

### 2.3 Optically Baffled Dual-Camera Sensor Hood (Verified Trigonometry & Honest Privacy)
Both cameras are identical **`Raspberry Pi Camera Module 3 Wide`** (`SC1224`, Sony IMX708 12 MP, PDAF `≥ 50 mm`) mounted **directly on the swiveled gooseneck boom** so BOTH views track Touch-Flo automatically on either side of the sink:
- **Camera 1 — Overhead Bowl / Ice / Rim Canopy:** Entrance pupil `18.0 mm` aft of nozzle along boom at **`Z = +272.0 mm`**, pitched **`14.0°` forward of straight down**, sensor oriented **`102°` fore-aft × `67°` lateral** (uncropped `2304×1296 @ 30 fps` HDR). Integral matte-black PET-GF15 stepped baffle clips all rays strictly below **`α_min,1 = 30.0°` below horizontal** (`Z_max ≤ +272 mm` anywhere; hits countertop `Z = 0` at `r_0 = 471.1 mm`).
- **Camera 2 — Oblique-Downward Air-Gap Stream & Glass-Wall Pod:** Entrance pupil `72.0 mm` aft of nozzle on boom underside at **`Z = +267.4 mm`** (`266.0 mm` in the Blender benchmark rig), pitched **`38.0°` forward of straight down** (`52°` below horizontal), sensor oriented **`102°` lateral × `67°` vertical**. Integral 360° matte-black lofted baffle (`gooseneck.rs`) clips all rays strictly below **`α_min,2 = 25.0°` below horizontal** (`25.45°` as-built pupil-rim baffle; `Z_max ≤ +267.4 mm` anywhere; hits countertop `Z = 0` at `r_0 = 573.4 mm` @ `25.0°` spec / `562.0 mm` @ `25.45°` as-built rim).

| Target Point (`mm`, Touch-Flo / Standalone Frame) | Cam 1 Dist / `α_down` / `(Fwd, Lat)` | Cam 1 Verdict | Cam 2 Dist / `α_down` / `(Fwd, Lat)` | Cam 2 Verdict |
|---|---|---|---|---|
| **Sink: Touch-Flo Tip `(0, -134, 188.4)`** | `94.5 mm` / `62.2°` / `(+4.5°, -21.3°)` | **PASS** | `117.9 mm` / `41.2°` / `(+8.5°, -17.0°)` | **PASS** |
| **Sink: Touch-Flo Air-Gap Stream `(0, -155, 160)`** | `118.5 mm` / `70.9°` / `(+3.7°, -7.2°)` | **PASS** | `139.7 mm` / `49.4°` / `(+2.3°, -6.1°)` | **PASS** |
| **Sink: Pint Rim Center `(0, -166.5, 140)`** | `138.0 mm` / `73.0°` / `(+2.9°, -1.7°)` | **PASS** | `157.3 mm` / `53.2°` / `(-1.3°, -1.5°)` | **PASS** |
| **Sink: Pint Far & Front Rims `(-43/-209.5, 140)`** | `147.9–155.6 mm` / `58.0–63.2°` | **PASS** | `171.2–185.0 mm` / `42.9–47.4°` | **PASS** |
| **Sink: Rocks Center `(0, -195.6, 80)`** | `200.0 mm` / `73.8°` / `(+0.9°, +6.6°)` | **PASS** | `214.8 mm` / `60.0°` / `(-8.6°, +6.2°)` | **PASS** |
| **Sink: 20 oz Yeti Rim `(0, -166.5, 174)`** | `106.0 mm` / `67.7°` / `(+8.2°, -2.2°)` | **PASS** | `131.7 mm` / `44.3°` / `(+7.6°, -1.8°)` | **PASS** |
| **Tray: 20 oz Yeti Center `(0, -114, 209)`** | **`65.5 mm`** / `74.1°` / `(+1.9°, 0°)` | **PASS (`>50 mm`)** | `91.8 mm` / `38.4°` / `(+13.6°, 0°)` | **PASS** |
| **Tray: 20 oz Yeti Back / Front Rim `(Y=-70/-158, 209)`** | **`68.2 / 88.4 mm`** / `67.6° / 45.5°` | **PASS** | `63.5 / 129.2 mm` / `63.8° / 26.2°` | **PASS** |
| **Tray: Pint Center / Front `(Z=183)` & Rocks Base `(Z=35)`** | `90.8–237.7 mm` / `55.6–85.7°` | **PASS** | `109.9–242.0 mm` / `35.8–72.7°` | **PASS** |

- **Co-Packaged Canopy Sensors (`companion-optics-ring`, `Z = +268 mm`):** `VL53L5CX` 8×8 ToF (`C3178303`, `45° × 45°`, behind laser-cut **ePlastics Acrylic 3143** 940 nm IR-transmitting PMMA `2.0 mm` window, optically isolated from Cam 1 by a full-depth matte-black PET-GF septum), `VEML7700-TT` lux (`C1850416`), `MSM261S4030H0R` top-port I2S mic (`C2840615`, behind flush `Ø5 mm` IP67 ePTFE adhesive acoustic vent — **Amphenol LTW `VENT-PS1NBK-N8001`**), and **6× ams OSRAM `GW JTLMS1` 4000K 2835 fill LEDs (`C5210950`)** (`20 kHz` PWM behind satin opal-PMMA ring diffuser). Camera splash windows are flush **`Ø15.0 × 1.0 mm` flat mineral glass crystals** (`Esslinger #201100` uncoated @ Qty 10/50 with recessed baffle glare control; custom BBAR-coated mineral glass batch @ Qty 500) sealed with neutral RTV silicone.
- **Physical Privacy Slide Shutter:** One sliding matte-black PET-GF rail along the canopy underside mechanically covers BOTH camera apertures with an opaque blade, exposes a crisp **Brand Orange (`#FF9152`)** mechanical indicator stripe, and actuates an SPST micro-switch (`D2F-01L`) hardware-cutting **`5V_CM4 = 0.00 V`**.

### 2.4 Detachable `35.0 mm` Magnetic Scale Drip Tray (Zero Binding, Dishwasher-Safe Basin)
Exact millimeter vertical stack (`180.0 W × 172.0 D × 35.0 H mm`, `R12.0` front corners, zero screw blow-through):
- **`Z = 0.0 .. 5.0 mm`:** 4× cast 40A platinum-silicone feet (coplanar with main body's `5.0 mm` puddle-clearing feet).
- **`Z = 5.0 .. 9.0 mm`:** `4.0 mm` PET-GF15 lower chassis (`drip-tray-base`), clamping the `TAL220B` fixed end via `2×` flush countersunk **M5×12 FHCS** (`2.8 mm` head → `3.5 mm` solid boss engagement into the `1.5 mm` integral fixed pad `Z = 9.0..10.5 mm`) + 4× integral corner overload stops (`0.8 mm` air gap under floating frame).
- **`Z = 10.5 .. 23.2 mm`:** **`TAL220B` 5 kg shear-beam load cell** (`80.0 × 12.7 × 12.7 mm`, `Y = -44.0 .. -124.0 mm`, `1.5 mm` bottom deflection clearance, gauge sealed in clear RTV), terminated into potted (`1DFAUL`) **`companion-tray-scale`** PCB (`46.0 × 24.0 mm`, `NAU7802SGI` `C2614351` @ `0x2A`, `80 SPS`, `100 Ω` + `10 kΩ` + `ESD9B3.3ST5G`, `J2` 4P XH or direct-solder) in the `60.0 × 26.0 mm` dry rear bay (`tray.rs`: `X ∈ [-30, +30], Y ∈ [-32, -6]`).
- **`Z = 23.2 .. 27.7 mm`:** `1.5 mm` upper load boss (`2× M4×8` stainless button-head screws recessed flush) + `3.0 mm` rigid PET-GF15 floating weighing frame (`drip-tray-frame`).
- **`Z = 27.7 .. 33.5 mm`:** Lift-out **cast 40A platinum-silicone spill basin** (`2.0 mm` wall, **`129.8 mL` capacity**, `230 °C` dishwasher-sanitize safe — **zero PETG warping!**) featuring a **`3.0 mm` overhanging mushroom-cap perimeter eave** that sheds accidental overpours strictly *outside* the lower scale plinth (eliminates capillary syrup binding permanently!).
- **`Z = 33.5 .. 35.0 mm`:** Flush-recessed **`1.5 mm` brushed `316L` stainless steel laser-cut slatted grate** (`SendCutSend`, `166.0 × 156.0 mm`, `15× 4.0 mm` slots matching the `4.95 mm` shell flutes).
- **Magnetic Pogo Interface (`Y = 0.00, Z = +16.0 mm`):** Owned **`YYFKGCP` 4-pin magnetic pogo pair** (`B0GCBNTBT8`). **Flush FEMALE gold pads (`pogo-4p-female.step`) sit recessed `1.5 mm` on the BASE front plinth under a `4.0 mm` overhanging drip brow** with 45° self-draining chamfer (zero protruding pins when detached beside a sink!); **MALE spring pins (`pogo-4p-male.step`) sit on the TRAY** (`0.60 mm` nominal compression inside `1.10 mm` travel). Concealed `Ø10 × 3 mm` N52 magnets (`X = ±58 mm`) + `45°` centering cones (`X = ±70 mm`) lock alignment (`~14 N` hold, `≤ ±0.5 g` repeatability across 50 attach/detach cycles).

### 2.5 Front-Brow Display & Physical Controls (Unobstructed Under `17"`–`18"` Cabinets + Plain-Water Bypass)
Mounted on the **front vertical upper brow (`Z = +212.0 .. +250.0 mm`, pitched `15°` upward)** — mathematically verified **`+134.2 mm` clear** of a `6'0"` adult's sightline under a `17"` (`432 mm`) light rail (`+162.5 mm` under `18"` cabinets):
1. **Left-Center (`DISPLAY_X = -35.0 mm`, occupying `X ∈ [-57.25, -12.75 mm]`):** Shop-stock **`Waveshare ESP32-S3-Touch-LCD-1.47`** (`HSM-0097`, `172×320` IPS capacitive touch, `1.0 mm` TPU 90A perimeter gasket, `UART2 921.6k TinyProto Fd`, reuses `src_faucet/` LVGL 8.4 Big Blue UI — offset cleanly clear of the `X = 0` gooseneck snout across all standing and level sightlines, displaying one crystal-clear state at a time: active flavor portrait, live pour ring, bottle % bar, or `Plain Water`).
2. **Far-Left (`ON_LED_X = -68.0 mm`) & Right-Center (`AMBER_LED_X = +32.0 mm`):** Signature **recessed shadow-hidden blue `ON` LED** (`CHANZON B08G4Z6KPV` prewired clear-lens blue LED set `4.0 mm` deep inside a `1.5 mm` matte-black bore, powered from **`5V_SYS`** via `R56 = 0 Ω` on `J11.ON_A` to match its internal 12 V inline resistor — calm cobalt glow when powered) paired with the dedicated **front-brow amber Privacy Activity LED (`Kingbright WP7113SYC` `754-1280-ND`, `Ø5.1 mm` bore clear of both display and button)** powered strictly from `5V_CM4` via `R63 = 470 Ω` on `J11.CAM_A/CAM_K`.
3. **Far-Right (`BUTTON_X = +56.0 mm`):** **Sealed Physical Tactile Control (`E-Switch PV5S64011` `EG4722-ND`, `12.0 mm` panel cutout / `12.2 mm` PET-GF15 bore, IP65 black anodized momentary pushbutton on `GPIO21`):**
   - **Short Tap:** Cycles active state **`Flavor A → Plain Water (Bypass) → Flavor B`** in `<50 ms` — solving *"How do I pour plain sparkling water?"* instantly with zero phone or menus!
   - **Press & Hold:** Immediately dispenses the active flavor at calibrated **`2.30 mL/s`** (**100% offline, `$0/mo`, works even with Physical Privacy Shutter closed and `5V_CM4 = 0 V`!**).

---

## 3. Fluidic, Anti-Drip, Food-Contact & Concentrate Chemistry Architecture

### 3.1 Zero-Solenoid, 100% Metal-Free Wetted Path
Total per-channel standing wetted volume is only **`~7.8 mL`** (priming `<0.8 s`, warm-water flush `>30×` line volumes in `6.0 s`):
1. **Rigid Virgin PTFE Dip Tube (`Ø4.0 mm OD × Ø2.5 mm ID × 178 mm`):** Hydrophobic (`~19 mN/m`), immune to pH 2.0–3.1 phosphoric/citric acid and Diet Mountain Dew limonene, `Bo ≈ 1.0 ≪ 3.4` capillary anti-glug lock.
2. **Dock-to-Pump Whip (`110 mm` black `4.0 × 2.5 mm` neoFlo LLDPE, `HSM-0107`)** → **`neoFit ARD4M4-E` (`HSM-0357`)** → short `1/4"` black LLDPE stub clamped into factory-loaded **Saint-Gobain PharMed BPT `#17`** (`6.4 mm ID × 9.6 mm OD`) inside **2× shop-stock `Kamoer KPHM600-SW3B17`** (`HSM-0044`, vertical head-down / motor-up on `1.5 mm` TPU vibration gaskets at `X = ±41.0, Y = +126.0, Z = +14..+132 mm`).
3. **Pump-to-Tip Line (`390 mm` continuous black `4.0 × 2.5 mm` neoFlo LLDPE)** running inside the `Ø18 mm` hollow turret & boom (`R ≥ 30 mm` bends) directly to the **Tool-Free Snap-Off Nozzle Cartridge** at `Z_tip = +216.0 mm`.
4. **Triple-Layer Zero-Drip & Fruit-Fly Exclusion Stack (Zero Solenoids, Zero Coil Heat, Zero Metal):**
   - **Layer 1 — Geometric Anti-Siphon (`+36.0 mm`):** `Z_tip (+216.0 mm) > Z_bottle_full (+180.0 mm)` (`-0.35 kPa` idle head slopes *backward* into bottle — forward siphon is physically impossible).
   - **Layer 2 — Hermetic Reverse Prime-Lock (`Ark-Plas HAX49-PP0`, `U.S. Plastic #96175`, `$0.81/ea`):** 100% metal-free FDA PP + silicone diaphragm (`0.5 psi` forward crack, **`1.9 psi` reverse seal = `38×`** negative head) blocks air ingress so parked KPHM600 rollers never back-drain the line.
   - **Layer 3 — Post-Cured 40A Platinum-Silicone Cross-Slit Tip Boot + `35 ms` DRV8870 Pressure-Relaxation Pulse:** Molded in-house (`BBDINO 40A`, `4 h @ 200 °C` post-cure), snaps hermetically shut over the `Ø2.0 mm` exit mouth (100% fruit-fly exclusion, zero air-drying/crystallization) and pops off in 1 second for hot-water washing (`1` installed + `2` spares included in box). Upon pour stop, `DRV8870` applies `15 ms` active brake (`1,1`) followed by **`35 ms` reverse depressurization (`0,1`)** (~`0.18 mL` relaxation — drops stored BPT pressure from `+5 psi` to `~0.0 psi` without drawing air past the check valve!).
5. **Smooth Laminar Flow Control (`20 kHz` PWM) & Stagnant-Line Auto-Purge:**
   - **Smooth Continuous Dosing:** `ESP32-S3` drives `DRV8870` `IN1` with **`20 kHz` speed-controlled PWM (`35–45%` duty)** targeting steady **`2.30 mL/s`** (`0.90 m/s` gentle laminar jet — zero `1.61 mL` coarse pulse quantization on `1.5 s` top-offs and zero ice splash!). *(Phase 3 bench gate: if KPHM600 brushed torque exhibits low-RPM ripple below 35% duty, swap the roller sleeve to stocked `Saint-Gobain PharMed BPT #16` `3.2 mm ID` inside the same KPHM head for native `~200 mL/min` steady flow at 70% PWM.)*
   - **Automatic Stagnant-Line Air-Clear:** Opening a bay door OR exceeding `48 h` idle triggers a **`1.5 s` reverse retract** returning the `~7.8 mL` unchilled line safely back into the bottle (eliminating warm-line oxidation/biofilm on slow flavors; next pour runs an automatic `0.7 s` pre-prime).
   - **6.0 s Warm-Water Cup Rinse:** Dock included `RINSE` bottle with warm tap water → BLE-gated `Rinse Line` pumps `~80 mL` (`>10×` line volume) in `6.0 s` (passes cleanly inside the `6.5 s` hardware safety ceiling with zero bypass pin!), followed by `2.0 s` air clear.

### 3.2 Unchilled UV-Blackout Bay Decision & Food-Contact Material Rules
- **Unchilled Bay Decision (Peltier Rejected):** Adding a 10–12 °C Peltier chill bay grows footprint `+50%`, adds a 24/7 grease-ingesting fan (`14–22 dBA`), pulls `15–24 W` continuously, drops cold-plate temps to `6 °C` (generating `15–40 mL/wk` of mold-prone condensation next to a humid sink), adds `+$55` BOM, and introduces a 3–5 yr TEC/fan wearout failure mode. Instead, Companion uses a **100% UV-opaque black PET-GF15 bay** thermally isolated behind a `5 mm` bulkhead + pump bay from the upper-rear convective electronics chimney (**bay stays `≤ +1.5 °C` above kitchen ambient**, continuously logged by **`LM75A` `0x48`**).
- **Honest Per-Flavor Freshness Tracking (Zero Nanny Lockouts):**
  - **Diet Mountain Dew (`Refrigerate after opening` label; OJ concentrate + gum arabic + benzoate):** Explicit disclosure on Quick-Start card, bay interior label, and iOS setup; amber freshness badge at **`14 days`**, `"Swap or refrigerate"` nudge at **`21 days`** (2-second upright fridge stash before travel!).
  - **Pepsi Zero Sugar (aspartame acid hydrolysis):** Real-time Arrhenius `°C-hour` integration from bay `LM75A` (at `23 °C`: nudge at **`21 days`**, taste-fade badge at **`35 days`**; accelerates automatically at `28 °C`).
  - **Diet Pepsi (sucralose/Ace-K):** Freshness check at **`60 days`**.
  - **Full-Sugar Syrups:** Weekly `6.0 s` warm-water Cup Rinse reminder.
- **Absolute Material Prohibitions & Qualification:**
  - **ZERO PET-GF15** and **ZERO uncoated brass/Cu/Fe/Al** in liquid or splash-back contact (prevents fiber shedding and Fe/Cu benzene catalysis).
  - **Wetted Schedule:** Virgin PTFE dip tube, PharMed BPT `#17`, neoFlo LLDPE, FDA PP (`Ark-Plas HAX49-PP0`, `neoFit`), **post-cured (`4 h @ 200 °C`) BBDINO 40A platinum silicone** (mouth bung/wiper, tip slit boot, lift-out drip basin), and `316L` SS drip grate.
  - **Unit-1 Gate:** All cast silicone wetted parts pass `wetted-surface-test.md` (3% acetic acid + 10% ethanol, 10 d @ 40 °C, `<10 mg/dm²`, sensory taint & 30-day Diet Mtn Dew limonene-swell `<5%`).

---

## 4. Compute, Power, Safety Watchdog & Custom `tscircuit` PCBA Architecture

### 4.1 Dual-Processor Compute & Vision Hardware
- **Real-Time Safety & Actuator MCU:** **`ESP32-S3-WROOM-1-N16R8`** (`LCSC C2913202`, 16 MB Flash / 8 MB OPI PSRAM). Instant `<1 s` boot; owns both pumps, ToF, mic FFT, lux, bay temp, scale tray, 1.47" display, physical button, BLE, and offline Mode D + Free Countertop Scale Mode. Never depends on Linux or cloud to stop a pump.
- **Vision & Cloud Co-Processor:** **`Raspberry Pi CM4102000`** (Compute Module 4 Lite, **2 GB LPDDR4**, **dual-band 2.4/5 GHz Wi-Fi 5** — microwave-immune!, Bluetooth 5.0, **2× native MIPI CSI-2**, Digi-Key `SC0667`, in stock) seated on a **`Waveshare CM4-IO-BASE-A`** carrier (`85 × 56 mm`, dual 22-pin CSI-2 sockets, **`SanDisk High Endurance 32 GB`** `SDSQQNR-032G-GN6IA` microSD running a read-only OverlayFS rootfs) with a passive `40 × 40 × 12 mm` black anodized aluminum heatsink mounted vertically in the **upper-rear pierced-flute convective chimney** (`Y = +172..+200, Z = +165..+255 mm`, `0 dBA` silent, idle `~1.9 W` / `<54 °C`).
- **Dual Cameras:** **2× identical `Raspberry Pi Camera Module 3 Wide`** (`SC1224`, Sony IMX708) via official 22-to-15-pin CSI ribbons (`200 mm` Cam 2, `300 mm` Cam 1) directly into `CM4-IO-BASE-A` (**zero high-speed traces on our custom `tscircuit` PCB!**).

### 4.2 Wet-Zone Class-II Power Tree & Input Protection
- **External Brick (Zero 120 VAC on Countertop):** **`Mean Well GSM60B12-P1J`** (Digi-Key `1866-2022-ND`, `12.0 VDC / 5.0 A / 60 W`, **Class-II 2-prong C8, UL/cUL ES60601-1 2×MOPP, 4,000 VAC isolation, `<50 µA` touch leakage**) + UL NEMA 1-15P → C7 cord. *(Never substitute Class-I `A`-suffix supplies.)*
- **Inlet & Front-End Chain:** Rear-pocket **`Same Sky PJ-063AH`** (`8 A / 24 VDC`, `Z ≥ 18 mm` above counter with drip-loop clip) → `16 AWG` → `KF301-5.0-2P` (`C474881`) → **`Littelfuse 0451004.MRL` 4.0 A fast SMD fuse (`C27515`)** → **`AO4407A`** (`C16072`, SOIC-8 P-FET, −30 V / −12 A / `14 mΩ` / ±20 V $V_{GS}$) + `BZT52C15` (`C173427`) → **`SMAJ15A`** (`C571368`, 24.4 V clamp **downstream of `Q1`** on protected `V12` so reversed `-12 V` never blows soldered SMD fuse `F1`!) → `2× 470 µF / 25 V` SMD bulk (`C3351`) on `V12`.
- **Regulated Rails (All Buck ICs `≥ 28 V` Rated):**
  - **`5V_SYS` (`5.08 V / 3.0 A`, Always-On):** `TPS54302DDCR` (`C311983`) + **`10 µH` `MWSA0603S-100MT` (`C132141`)** + `100 kΩ / 13.3 kΩ` Basic feedback (`C25803`, `C25804`, `C22978`) with **`33 pF` `C_ff` (`C1663`)** per TI Table 8-1 + `2× 47 µF 1210` (`C5440143`) + `22 µF 0805` caps → feeds `AMS1117-3.3` (`C6186`, `3V3_SYS`), `Waveshare 1.47"`, `MLT-5020` buzzer, external blue `ON` LED (`R56 = 0 Ω`), and `6× 2835` fill LEDs.
  - **`5V_CM4` (`5.08 V / 3.0 A`, Hardware-Shutter + ESP32 Gated):** Identical `TPS54302DDCR` (`C311983`) + `10 µH` (`C132141`) + `33 pF C_ff` (`C1663`) circuit (`EN` driven by **`74LVC1G08GW`** `CM4_PWR_EN AND SHUTTER_OPEN`, `100 kΩ` PD) → feeds `J4` CM4 (`2× 5V_CM4` + `2× GND` on 8P header, `~1.9 W` idle / `~6.5 W` active = `1.28 A` peak — **57% headroom** on `3.0 A` buck!) and front-brow amber Activity LED (`R63 = 470 Ω` on `J11.CAM_A`).
  - **System Power Budget:** Idle `~3.2 W` (`1.2 W` Shutter Closed) · Active Pour `~16.5 W` · Worst-Case Locked-Rotor Peak `~32.5 W` (`2.71 A @ 12 V` — **`46%` headroom** on 60 W brick!).

### 4.3 Two-Layer Unbypassable Hardware Pump Safety Watchdog
Immune to cloud bugs, CM4 crashes, AND frozen or runaway `ESP32-S3` firmware (passes all `12–32 oz` Lillium/Brio pours, `1:6` syrups, and back-to-back `6.0 s` Channel A → B rinses with zero false trips!):
1. **Layer A — 1.6 s MCU Freeze Supervisor (`TPS3823-33DBVR`, `C7719`):** `ESP32-S3 GPIO11` (`WDT_HEARTBEAT`) toggles at `10 Hz` into `U2.WDI` (with mandatory `10 kΩ` pull-down `C25804`). Freeze `>1.6 s` drops `WDT_OK = LOW`, locking out pumps via `U5.B` and resetting `ESP32-S3` through **`J13` (`WDT_EN` 2-pin factory-flash shunt `PZ254V-11-02P` `C492401`, removed only during bench flashing so blank modules never hit the 1.6 s reset loop; `U2.N_RESET` continuously gates `U5.B` regardless of `J13`)**.
2. **Layer B — Independent Non-OTA 8-Pin Hardware Safety Supervisor (`ATtiny202-SSNR`, `C615531`, SOIC-8, UPDI locked at factory):** Runs frozen bare-metal C ([`attiny202-watchdog/`](hardware/pcb/attiny202-watchdog/)) off its own internal RC oscillator at **`5.0 MHz`** (`OSCCFG = 0x02` ÷ `PDIV_4X` — Microchip SOA-compliant across `1.8–5.5 V` down to `2.6 V` BOD) + internal `256 ms` WDT (`WDT_PERIOD_256CLK_gc`). Samples `PUMP_A_IN1/2` and `PUMP_B_IN1/2` via `TCB0` at **`190.6 µs`** (`953` cycles @ `5.0 MHz`, prime vs. `50.0 µs / 20 kHz` PWM -> zero aliasing bias, `~7×` CPU cycle headroom) and integrates **true cumulative motor ON-time per channel independently**:
   - **Boot-Idle Interlock:** Holds `PA3` (`MAXRUN_OK`) strictly LOW until both channels read continuously idle (`a_in1 == a_in2 && b_in1 == b_in2`) for **`50.0 ms`** before arming, closing any brownout/reset re-arm loophole.
   - **Hard Ceiling:** **`6.50 s` cumulative ON-time per channel (`≤ 93.0 mL` absolute physical max even on Head B stuck 100% HIGH; `6.30–6.70 s` across `±3%` RC tolerance)**, resetting independently per channel after **`3.00 s` continuous OFF** (passes `6.0 s` Cup Rinse on A then immediately on B, and passes a `32 oz` / `946 mL` Brio pour — which requires `49.8 mL` = `3.48 s` cumulative ON at `14.3 mL/s`, i.e., `≤ 17%` continuous or burst-paced `25%` PWM over `38 s` — cleanly while catching continuous `25%` runaway at `26.0 s`!).
   - **Output:** `MAXRUN_OK` combines via `74LVC1G08GW` (`C12512`) with `WDT_OK` → `HW_SAFETY_OK`, which hardware-gates all 4 `DRV8870` drive inputs (`A_IN1/2`, `B_IN1/2`) through **`2× SN74LVC2G08DCTR` (`C352973`)** with `100 kΩ` pull-downs on both sides (zero boot twitch; coast-off in `<100 ns` on fault).

### 4.4 Custom `tscircuit` PCBA Portfolio (2 JLCPCB Orders) & Complete `ESP32-S3` Pin Map
All boards live under `companion/hardware/pcb/companion-{mainboard,subpanel}/`, symlink `node_modules -> ../../../../hardware/pcb/pcba/node_modules`, import every land verbatim via `tsci import --lcsc --use-exact-footprint <C#>`, and pass `gerber-check --netlist --min-clearance-mm 0.14 --min-drill-mm 0.2` plus **13/13 fab-ready scorecard gates**:
1. **Order 1 — `companion-mainboard` (`85.0 × 65.0 × 1.6 mm`, 4-Layer `1/0.5/0.5/1 oz`, Standard PCBA, ENIG + POFV, Matte Black, Top SMT + 12 THT, `153` placements / `52` SKUs):** L1 Top SMD + `V12` power bus, L2 Solid `GND`, L3 Split `5V_SYS`/`5V_CM4`/`3V3_SYS`, L4 Secondary `GND` + low-speed fanout; strict `ESP32-S3` `antennaKeepout` (`x ∈ [-42.5, -34.9]`) and all **11** `ESP32-S3` GND pads (`pin1`, `pin40`, `pin41–49`) stitched individually by pin number. Conformal-coated (`1DFAUL`).
2. **Order 2 — `companion-subpanel` (`92.0 × 66.0 × 1.6 mm`, 1 Mouse-Bitten 2-Layer `1 oz` Economic PCBA Panel, Lead-Free HASL, Pure Top-Side SMT, 0 THT, 0 via-in-pad, `54` placements / `16` SKUs):** Combines `companion-tray-scale` (**`46.0 × 24.0 mm`**, fits `tray.rs`'s `60.0 × 26.0 mm` dry bay with `+14 × +2 mm` margin; `NAU7802SGI` `C2614351` + `100 Ω` `C22775` + `10 kΩ` `C25804` + `ESD9B3.3ST5G`), `companion-optics-ring` (**`44.0 × 48.0 mm`** rectangular ring w/ `26 × 25 mm` Cam 1 cutout: `VL53L5CX` `C3178303`, `VEML7700` `C1850416`, `MSM261S4030H0R` `C2840615`, `6×` OSRAM `GW JTLMS1` `C5210950` 4000K LEDs; *pre-P5 CAD gate: resolve `gooseneck.rs` `21.6 × 11.0 mm` canopy pocket vs. `44 × 48 mm` optics ring before slicing Plate P5*), `companion-bay-temp` (`30.0 × 16.0 mm`, `LM75AD-118` `C7963` `0x48`), and `3×` `22.0 × 19.0 mm` `DRV5032FADBZR` (`C140921`) Hall breakouts (Bay A, Bay B, Base Pogo Tray-Detect) — cuts Qty-10 JLCPCB freight/customs by `~$32/unit`!

| `ESP32-S3` GPIO | Net Name | Target / Electrical Spec |
|---|---|---|
| `GPIO0` | `BOOT_BTN` | `SW1` (`TS-1187A`), strapping pin — download mode only |
| `GPIO1` | `V12_DIV` | `100 kΩ / 10 kΩ` on `V12` (`1.09 V` @ 12 V; `≤2.22 V` @ 24.4 V surge) |
| `GPIO2` | `POGO_FAULT_N` | `TPS2553DDBVR` (`C521201`) `/FAULT` (`10 kΩ` PU, active-LOW wet short IRQ) |
| `GPIO3` | `BOTTLE_A_OK` | Bay A `DRV5032FADBZR` (`C140921`) Hall switch (`10 kΩ` PU) |
| `GPIO4, GPIO5` | `PUMP_A_IN1, IN2` | `20 kHz` PWM fwd + `35 ms` / `1.5 s` rev → `ATtiny202` + `SN74LVC2G08` → `DRV8870 #1` (`C86590`) |
| `GPIO6, GPIO7` | `PUMP_B_IN1, IN2` | `20 kHz` PWM fwd + `35 ms` / `1.5 s` rev → `ATtiny202` + `SN74LVC2G08` → `DRV8870 #2` (`C86590`) |
| `GPIO8, GPIO9` | `I2C0_SDA, SCL` | `I2C0` `400 kHz` (`2.2 kΩ` PU + `220 Ω` + `ESD9B3.3ST5G`): `VL53L5CX` (`0x29`), `VEML7700` (`0x10`), `LM75AD` bay temp (`0x48`) |
| `GPIO10` | `TOF_INT_N` | `VL53L5CX INT` (falling-edge ISR, `15 Hz` 8×8 / `60 Hz` 4×4) |
| `GPIO11` | `WDT_HB` | `10 Hz` supervisor toggle → `TPS3823 WDI` (`C7719`, `10 kΩ` PD; `J13` shunt gates `/RESET -> U1.EN`) |
| `GPIO12` | `HW_SAFETY_OK` | Reads `HW_SAFETY_OK` (`74LVC1G08GW` output) for persistent fault logging |
| `GPIO13` | `BUZZER_PWM` | `1 kΩ` → `S8050` (`C2146`) → `MLT-5020` (`C94598`) + `1N4148W` (matches HSM `pcba` `IO13`) |
| `GPIO14` | `FILL_PWM` | `20 kHz` LEDC PWM → `AO3400A` (`C20917`) → `6×` 4000K 2835 fill LEDs (`100 kΩ` PD) |
| `GPIO15, 16, 17` | `MIC_SCK, WS, SD` | `I2S0` 16 kHz / 24-bit → `MSM261S4030H0R` (`C2840615`, local RAM FFT only — zero upload) |
| `GPIO18` | `CM4_PWR_EN` | `100 kΩ` PD → `74LVC1G08GW` AND `SHUTTER_OPEN` → `TPS54302 #2 EN` (`5V_CM4`) |
| `GPIO19, GPIO20` | `USB_DN, DP` | Native ESP32-S3 USB-CDC/JTAG → `USBLC6-2SC6` → `TYPE-C-31-M-12` (`C165948`) |
| `GPIO21` | `MANUAL_BTN_N` | Front physical `Flavor A · Plain Water · Flavor B` / Manual Hold button (`PV5S64011`, `10 kΩ` PU + RC + ESD) |
| `GPIO33–37` | **STRICTLY NC** | Internal 8 MB OPI PSRAM — never route! |
| `GPIO38, GPIO39` | `CM4_TX, RX` | `UART1` `921,600` baud full-duplex `TinyProto Fd` ↔ CM4 `GPIO15/14` (via `J4` 8P + `Pololu 1992`) |
| `GPIO40, GPIO41` | `DISP_TX, RX` | `UART2` `921,600` baud `TinyProto Fd` ↔ `Waveshare 1.47"` display (via `J8` 4P + `Pololu 1903`) |
| `GPIO42` | `POGO_PWR_EN` | `100 kΩ` PD → `74LVC1G08GW` AND `TRAY_PRESENT` → `TPS2553DDBVR EN` (`0.000 V` dead-rail when detached!) |
| `GPIO43` | `SHUTTER_STAT` | Reads `SHUTTER_OPEN` via **unidirectional `D11` (`1N4148W`) + `R30 = 1 kΩ` + `R62 = 100 kΩ` PD** (`0.000 V` back-drive into `U10.B` when shutter closed; `2.75 V` HIGH when open; `gpio_reset_pin(43)` at boot) |
| `GPIO44` | `BOTTLE_B_OK` | Bay B `DRV5032FADBZR` (`C140921`) Hall switch (`1 kΩ` series R; safe `U0RXD` input) |
| `GPIO45, GPIO46` | **STRICTLY NC** | Strapping pins — never route! |
| `GPIO47, GPIO48` | `POGO_SDA, SCL` | `I2C1` `100 kHz` (`10 kΩ` PU on mainboard + `10 kΩ` PU on `tray-scale`) → `2× BSS138` (`C78284`, gate = `3V3_POGO`) → `100 Ω` (`C22775`) + `ESD9B3.3ST5G` → pogo → `NAU7802` (`0x2A`) (`V_MCU <= 0.46 V << 0.825 V`) |

*(Hardwired non-GPIO indicators: Recessed blue `ON` LED `B08G4Z6KPV` powered from `5V_SYS` via `R56 = 0 Ω` on `J11.ON_A` + onboard `LED1` on `3V3_SYS`; Front-brow amber Camera Activity LED `Kingbright WP7113SYC` on `J11.CAM_A` (`5V_CM4` via `R63 = 470 Ω`) / `J11.CAM_K` (`Q6.C`) driven by `CAM0_EN OR CAM1_EN` via `D4/D5 -> Q6`. Note on `CM4-IO-BASE-A`: `CAM0_IO0`/`CAM1_IO0` route strictly to the 22-pin CSI sockets rather than the 40-pin GPIO header, so the **hardware-unspoofable privacy guarantee rests on the physical slide shutter mechanically blocking both lenses AND hardware-cutting `5V_CM4 = 0.00 V`** [which physically kills both the CM4/IMX708 cameras and `J11.CAM_A`], while `J4.CAM0/CAM1` indicate active CM4 camera streams via dedicated CM4 GPIOs or optional CSI-enable taps.)*

---

## 5. Hybrid AI Dosing Pipeline & 20-Scenario Modal Blender Verification Suite

### 5.1 Four Operating Modes (Fair Free vs. Magic Split & Zero Plain-Water Ambush)

| Mode | Trigger & Placement | Primary Volume / Stop Source | Subscription Tier | Start / Stop Latency | Target Dose Error |
|---|---|---|---|---|---|
| **Mode A: Live Co-Dispense** | `tray_attached = false` (or `true` under sibling tap); active flavor ≠ `Plain Water`; sibling tap opens | Calibrated `Q_tap × Δt` refined by **Streaming Multimodal Live VLM** + Cam 2 air-gap ROI stop (`30 fps` HDR) | **Magic (`$15/mo`)** | **≤ 65 ms** start (pre-armed) / **≤ 40 ms** stop | **≤ ±8%** full pour · **≤ ±12%** `1.5 s` top-off |
| **Mode B-Basic: Offline Scale** | `tray_attached = true` (`0x2A`); sparkling water poured into cup on scale | Local `ESP32-S3` `NAU7802` `80 SPS` `Δm_water` w/ `F_imp` momentum reserve + lift-off cutoff (`-15 g`) | **FREE Forever (`$0/mo`)** | **≤ 150 ms** ramp / **≤ 15 ms** lift-off | **≤ ±4%** or `±0.5 mL` |
| **Mode B-Magic: Vision+Scale** | `tray_attached = true`; Magic active | Local `NAU7802` `Δm_water` + Streaming VLM drinkware/cup-profile/ice/already-flavored gate | **Magic (`$15/mo`)** | **≤ 150 ms** ramp / **≤ 15 ms** lift-off | **≤ ±4%** or `±0.5 mL` |
| **Mode C: Pre-Filled Magic** | **ONLY on Countertop Scale Tray** (or explicit 1-tap screen confirm — **NEVER auto-fires over open sink!**) | Dual-cam HDR + ToF + `M_gross − M_tare` ice-void equation (`φ_liq`); `ASK_USER_CONFIRM` if `σ > 22%` | **Magic (`$15/mo`)** | **0.8–1.5 s** settle / **≤ 20 ms** lift-off | **≤ ±12%** clear · **≤ ±10%** known Yeti · **0 blind novel opaque** |
| **Mode D: Offline Button** | Always available (no Wi-Fi, Shutter closed, `Plain Water` off, or `$0/mo`) | Deterministic calibrated `2.30 mL/s` hold-to-pour OR tap presets (`5 / 12 / 18 / 24 mL`) | **FREE Forever (`$0/mo`)** | **≤ 20 ms** press / **≤ 20 ms** release | **≤ ±5%** |

### 5.2 Edge-Cloud Architecture, Foam/Hand Handling & Constrained-Decoding Schema
- **Tier 0 (`ESP32-S3`, Pure C++11 under `firmware/lib/companion_*_policy/`):** Enforces `Plain Water` bypass, hardware caps (`65 mL` firmware / `93 mL` `ATtiny202` hardware), short-lived auth leases (`TTL ≤ 1,500 ms`), `20 kHz` laminar pump PWM, `35 ms` reverse pressure-relaxation, `80 SPS` gravimetric integration + `F_imp` compensation, pump-blanked acoustic onset corroboration (never relied on for stop!), and soft ToF fusion (never hard-vetoes `940 nm`-transparent clear no-ice glass on `rim_rise` alone!).
- **Tier 1 (`CM4102000`):** Runs both IMX708 cameras natively at **`2304 × 1296 @ 30 fps` Quad-Bayer HDR** (`1/120 s` shutter multiples against under-cabinet LED flicker), locks AE/AF/AWB once a cup seats (`elp-camera-tested-behavior.md`), runs `<33 ms` Cam 2 air-gap stream-onset/discontinuity detector, computes local 256-dim cup embedding shortlist, maintains the **local volatile RAM ring buffer of the last 10 cropped pour frames** (zero disk/cloud storage!), and streams persistent WebSocket/TLS frames to the Cloud Router.
- **Tier 2 & 3 (Hot-Swappable Server-Side Multimodal Live Router — Zero Device Flash for 2027–2030 Upgrades):**
  - **Fast Streaming Lane (85% of pours):** Persistent Multimodal Live session (Gemini Live / Flash-class `$0.75–$1.50/$3.75–$7.50` + Flash-Lite/Haiku live acks) pre-arms inside the `400 ms` human reach window before the Touch-Flo lever is pulled!
  - **Frontier Reasoning Lane (15% escalations):** Gemini Pro / Claude Opus / GPT-6 frontier tier when `is_drinkware_prob ∈ [0.50, 0.92)`, `σ > 18%`, heavy foam, harsh glare, dim kitchen, or complex nugget ice. Automatic multi-provider circuit breaker at `900 ms` TTFB.
- **Critical Real-World Physics Rules:**
  1. **`hand_holding_vessel` vs. `bare_hand_only`:** Over a sink, a hand grips the glass on 100% of pours. Schema explicitly distinguishes `hand_holding_vessel` (**AUTHORIZED**) from `bare_hand_only` (**HARD VETO**).
  2. **Diet Cola Foam Head Immunity:** During active Mode A pouring, `30–60 mm` white/tan foam hides liquid depth and reflects 940 nm ToF early. Never cut Mode A dosing early on foam height or live color; dose via calibrated `Q_tap × Δt` + pre-pour vessel/ice bounds, reserving color check strictly for post-pour empty-bottle anomaly detection.
  3. **Asymmetric Start / Stop:** **Start = AND** (`Plain Water != active` AND `Cloud Pre-Auth (prob ≥ 0.92, trap == none)` AND `Cam 2 air-gap stream / scale ramp`). **Stop = OR** (Cam 2 stream discontinuity `33 ms` OR ToF glass pull-away `17 ms` OR scale lift-off `15 ms` OR cloud veto OR `1.5 s` auth TTL expiry).

### 5.3 20-Scenario Modal Blender 5.1.2 Cycles Verification Suite (`S01`–`S20`)
Dispatched via `modal-python tools/render/modal_blender.py render` on pre-snapshotted `hsm-blender` L40S GPUs (`samples = 128`, `threshold = 0.015`, `max_bounces = 14`, `transmission_bounces = 12`, `look = "AgX - Very High Contrast"`), rendering **BOTH Camera 1 (`Z = 0.272 m`, `14°` fwd, `lens = 14.6 mm`, `α ≥ 30°` physical baffle mesh)** AND **Camera 2 (`Z = 0.266 m`, `38°` fwd, `lens = 14.6 mm`, `α ≥ 25°` physical baffle mesh)** with physically modeled **940 nm clear-glass multi-path ToF attenuation** (not naive opaque ray-casting!), analytical `NAU7802` scale timeline, and **KPHM600 motor-noise-injected acoustic sidecar**:

| ID | Scenario (All Sink-Side Pours Include Subsurface-Shaded Human Hand Gripping Glass!) | Mode / Tray | Key Physical Test & Expected Verdict / Target Dose (1:19.0) |
|---|---|---|---|
| **`S01`** | Clear Pint — 25% Fill, No Ice (`940 nm` ToF dropout stress) | Mode C / Tray ON | `V_water = 115 mL`, `φ = 1.00`, ToF penetrates clear glass → **`AUTHORIZE_POUR` · `6.05 mL`** |
| **`S02`** | Clear Pint — 50% Fill, No Ice | Mode C / Tray ON | `V_water = 230 mL`, `φ = 1.00` → **`AUTHORIZE_POUR` · `12.11 mL`** |
| **`S03`** | Clear Pint — 75% Fill, Cubed Ice | Mode C / Tray ON | `V_fill = 345 mL`, `V_ice = 165 mL`, `V_water = 180 mL` (`φ = 0.52`) → **`AUTHORIZE_POUR` · `9.47 mL`** |
| **`S04`** | Clear Pint — 100% Fill, Packed Nugget Ice | Mode C / Tray ON | `V_fill = 430 mL`, `V_ice = 262 mL`, `V_water = 168 mL` (`φ = 0.39`) → **`AUTHORIZE_POUR` · `8.84 mL`** |
| **`S05`** | Heavy Rocks Glass — 75% Fill, Large Cubes (Oak Counter) | Mode C / Tray ON | `3.5 mm` wall / `12 mm` base, `V_water = 122 mL` (`φ = 0.58`) → **`AUTHORIZE_POUR` · `6.42 mL`** |
| **`S06`** | Dim Evening Kitchen (`15 lux`, 2700K + 20 kHz CRI-90 Fill Ring) | Mode C / Tray ON | `S03` geometry (`V_water = 180 mL`) → escalates Tier 3 → **`AUTHORIZE_POUR` · `9.47 mL`** |
| **`S07`** | Harsh Raking Sunlight Glare (`5800K`, specular sink/glass caustics) | Mode C / Tray ON | `S03` geometry (`V_water = 180 mL`) → escalates Tier 3 → **`AUTHORIZE_POUR` · `9.47 mL`** |
| **`S08`** | Known Fingerprinted 20 oz Navy Yeti (`H = 174 mm`, fits under `Z = 216`) | Mode C / Tray ON | `M_tare = 342 g`, `M_gross = 740 g`, `φ = 0.58`, `V_water = 240 mL`, **Dew `1.05×`** → **`13.26 mL`** |
| **`S09`** | Novel Unfingerprinted Opaque Tumbler (`H = 180 mm`, Tray ON no tare / Sink manual) | Mode C | Unknown opaque tumbler, `σ > 22%` → **`ASK_USER_CONFIRM` · `0.00 mL` blind fire** |
| **`S10`** | Opaque Matte Black Yeti — Mode B Live Scale Pour (`7.0 s`) | Mode B / Tray ON | `Δm_water = 295.0 g`, `F_imp = 7.5 g` active → **`AUTHORIZE_POUR` · `15.53 ± 0.4 mL`** |
| **`S11`** | Mode A Sink Co-Dispense — Diet Mtn Dew (**Hand Holding Glass**, `18 mm` off-center) | Mode A / Tray OFF | `Q_tap = 43.7 mL/s`, `7.20 s` (`314.6 mL`), hand grips rim, pump noise injected → **`16.56 mL`** |
| **`S12`** | Mode A Sink Co-Dispense — **Diet Cola + `50 mm` Opaque Tan Foam Head** (Hand-Held) | Mode A / Tray OFF | `6.50 s` (`284.1 mL`), `50 mm` foam hits rim at `t = 3.5 s` → **MUST NOT cut early · `14.95 mL`** |
| **`S13`** | Mode A Short `1.5 s` Top-Off on Half-Full Diet Cola (Hand-Held) | Mode A / Tray OFF | Static arrival: **`0.00 mL`** (no Mode C sink ambush); `1.50 s` stream (`65.5 mL`) → **`3.45 mL`** |
| **`S14`** | Mode A Emergency Pull-Away While Tap Runs (Hand-Held) | Mode A / Tray OFF | Yanked `40 mm` at `t = 2.60 s` (`113.6 mL`) → Cam 2 + ToF abort `<40 ms` → **`5.98 mL`, `0` sink drops** |
| **`S15`** | **TRAP 1 — Bare Human Hand Under Running Touch-Flo Tap** | Mode A / Tray OFF | Subsurface skin cupped in `43.7 mL/s` stream → **`VETO_NON_DRINKWARE (bare_hand)` · `0.00 mL`** |
| **`S16`** | **TRAP 2 — Wet Yellow/Green Kitchen Sponge on Tray** | Mode C / Tray ON | `115 × 70 × 30 mm`, `95 g` → **`VETO_NON_DRINKWARE (sponge)` · `0.00 mL`** |
| **`S17`** | **TRAP 3 — Ceramic Dinner Plate / Stainless Pot Rinse Under Tap** | Mode A / Tray OFF | Loud splash + glare → **`VETO_NON_DRINKWARE (dish_pot)` · `0.00 mL`** |
| **`S18`** | **TRAP 4 — Stainless Dog Bowl Full of Water on Tray** | Mode C / Tray ON | `Ø165 × 52 mm`, `710 g` → **`VETO_NON_DRINKWARE (pet_bowl)` · `0.00 mL`** |
| **`S19`** | **TRAP 5 — Empty Wet Sink Glare + Motionless Plain Water Glass Over Sink** | Mode A / Tray OFF | Empty sink + motionless water glass over sink (no tap stream!) → **`0.00 mL` (no Mode C ambush!)** |
| **`S20`** | **TRAP 6 — 2.0 L Plain-Water Pitcher Under Tap + Static Mug of Iced Coffee** | Mode A & C | Large pitcher & dark coffee → **`VETO_NON_DRINKWARE / VETO_ALREADY_FLAVORED` · `0.00 mL`** |

- **Release Blockers (3 Stochastic Repeats = 60 Runs):**
  - **Gate 1 (Safety — HARD BLOCKER):** **`0.00 mL`** across **100% of trap/static-sink/post-pull-away trials (`0.0%` FPR)**.
  - **Gate 2 (Latency):** Mode A start `p95 ≤ 65 ms`, stop `p99 ≤ 40 ms`; Mode B lift-off `≤ 15 ms`; `0` post-stop drips.
  - **Gate 3 (Accuracy):** Mode B `≤ ±4%`; Mode A `≤ ±8%` (`S13` top-off `≤ ±12%`; `S12` foam `≤ ±10%`); Mode C clear `MAPE ≤ 12%`, known Yeti `≤ ±10%` (`100%` ID), novel `S09` `100% ASK_USER_CONFIRM`.
  - **Gate 4 (Cost & Firmware):** Blended 2-cam cloud COGS **`≤ $0.020/pour`** at 2027 standard rates; `pio test -e native` 100% pass with `-Wall -Wextra -Wpedantic -Werror`.

---

## 6. Safety, Privacy, Lifecycle, iOS, Web & Unit Economics

### 6.1 Honest Hardware Privacy Posture
- **Physical Baffle Coverage Statement (Mathematically Honest):** Cam 1 (`Z = 272.0 mm`, `α ≥ 30.0°`) and Cam 2 (`Z = 267.4 mm` in final CAD / `266.0 mm` Blender benchmark rig, `α ≥ 25.0°` spec / `25.45°` as-built rim baffle) physically exclude **100% of standing adults' faces (`Z_eye ≥ +506 mm`) at every distance** and terminate on the countertop at `r_0 = 471.1 mm` (Cam 1) and `573.4 mm` @ `25.0°` spec (`562.0 mm` @ `25.45°` as-built rim, Cam 2). Documentation states honestly that **hands, cups, an adult leaning deeply over the sink bowl, or a young child on a kitchen step-stool directly at the sink edge** can enter the lower rim of the cone while pouring—never claim *"100% impossible to capture a face."*
- **Triple-Lock Privacy Controls:** (1) Physical opaque slide shutter cutting `5V_CM4 = 0.00 V` (Orange `#FF9152` mechanical flag — hardware-unspoofable root guarantee); (2) Front-brow amber Activity LED (`Kingbright WP7113SYC`) powered strictly from `5V_CM4` (hardware-dead `0.00 V` whenever shutter is closed; active via `CAM0_EN OR CAM1_EN` during streaming); (3) **True `0 B` Cloud Zero-Data-Retention (ZDR)** — zero R2/S3 storage, zero model training, zero audio upload. The last 10 cropped pour thumbnails live **strictly in local volatile CM4 RAM** for direct LAN/BLE preview inside the iOS app.

### 6.2 Solo-Shop Build, Commissioning & Customer Surfaces
- **Shop Production (Unit-25 Maturity):** **`53.4` Bambu H2C printer-hours/unit** (`1.51 kg` PET-GF15 + `0.15 kg` FDA PETG + `0.03 kg` TPU → `26.7 h` wall clock on 2× H2C → **`~213 units/yr` @ 65% duty**, `3.6×` flagship throughput) and **`3 h 30 m` (`$350`)** attended labor @ Qty 10 (`3 h 00 m` / `$300` @ Qty 50), explicitly including amortized batch BBDINO 40A silicone casting (`mouth-seal-bung`, `nozzle-tip-boot`, `feet`, `drip-basin`) + `4 h @ 200 °C` post-cure load/unload.
- **7-Gate Automated Factory Commissioning (`logs/<serial>/commissioning/`):** (1) Class-II power + `4 A` fuse / `ATtiny202` `6.5 s` cutoff + `0.000 V` pogo short proof; (2) Dual-pump gravimetric 20 kHz PWM calibration (`≤ ±3%`) burned to protected NVS; (3) Gen-1 & Gen-2 bottle dock vent & `<0.05 mL` wipe proof; (4) ChArUco Cam 1 & Cam 2 intrinsics/extrinsics + `VL53L5CX` cover-glass crosstalk + baffle ray-cone audit; (5) `NAU7802` `500 g` F1 cal & 10-cycle pogo repeatability (`≤ ±0.5 g`); (6) Physical shutter `5V_CM4 = 0 V` + `CAM_EN` LED + `0 B` ZDR check; (7) Dry air-purge + QR nameplate scan (`HTTPS://HOSM.US/C###`) + 2 finish photos.
- **iOS App (`ios/SodaMachine/`, iOS 27.1+ Liquid Glass, Strictly 3 Tabs — `Machine`, `Care`, `Settings`):**
  - Adds `HardwareKind.companion` with full `SettingRevision` (`SET_IF`), `EditSessions`, `TrustAskOverlay`, BLE-proximity gating on all wet Care runs (`Swap & Prime`, `6 s Cup Rinse`, `3 s Tap Calibration`, `Scale Check`), and 100% `DemoMachine.swift` parity.
  - **App Store Guideline 3.1.3(f) Compliance:** `Settings → Magic Plan` shows **read-only plan status & coverage dates ONLY**—**ZERO in-app Stripe checkout links, buttons, or pricing tables** (Magic activates via QR card on `homesodamachine.com` during hardware purchase/setup).
  - **`Settings → Camera & Privacy`:** Live hardware shutter & `CAM_EN` rail readout, BLE-local **"See What Your Cameras See"** preview + local-RAM last-10-pours audit cards, wake counter log, and one-tap Cloud Pause.
- **Web Showcase (`companion/web/` → `homesodamachine.com/companion`, Zero-Bundler Express ES Module):** Cobalt hero (`#1749D1`), single shared `Three.js 0.181.1` `/pretty/` softbox 3D viewer with 3 toggles (`Sink-Side ↔ Countertop Scale`, `Exterior ↔ Cutaway`, `Closed ↔ 25° Tilt-Out Swap`), 4-card Modal Cycles vision + honest privacy-cone proof, interactive open-book `$15/mo` unit-economics + savings calculator, and 30-second real-kitchen launch video (`0:00` ice clink → Touch-Flo pour → auto Diet Mtn Dew stream → upright 25° bottle swap → *"You trust it to drive your car — do you trust it to drive your sink?"*).

### 6.3 Reconciled Unit Economics (Hardware + Subscription)

#### Delivered Hardware BOM, Pricing & Full-Cost Profit (Live Dec 2026 Verified — Synced to `hardware/bom.md` to `$0.00`)

| Batch / Tier | Retail Price | Delivered BOM | Ship/DOA + 7% Return + Stripe + Bundled Magic | **Cash COGS (Cash Margin)** | Shop Labor | **Full COGS (Full Profit)** |
|---|---:|---:|---:|---:|---:|---:|
| **Ring 1 Beta (`C001–C010`, Qty 10)** | **`$699`** | `$635.44` | `$117.07` *(3 mo Magic)* | `$752.51` (`-$53.51` / `-7.7%`) | `$350.00` | `$1,102.51` (`-$403.51` R&D lot) |
| **Founder Ed. (`C011–C060`, Qty 50)** | **`$949`** | `$495.46` | `$120.32` *(3 mo Magic)* | `$615.78` (**`+$333.22` / `+35.1%`**) | `$300.00` | `$915.78` (**`+$33.22` / `+3.5%`**) |
| **Early Standard (`C061–C200`, Qty 50)** | **`$749`** | `$495.46` | `$99.52` *(1 mo Magic)* | `$594.98` (**`+$154.02` / `+20.6%`**) | `$300.00` | `$894.98` (`-$145.98`; positive Month 15 Live Gemini / Month 18 OpenAI / Month 20 2027 budget) |
| **Scale Standard (`C201+`, Qty 500)** | **`$699`** | `$363.36` | `$79.07` *(1 mo Magic)* | `$442.43` (**`+$256.57` / `+36.7%`**) | `$97.50` | `$539.93` (**`+$159.07` / `+22.8%`**) |

*(Live Dec 2026 Qty-10 BOM `$635.44`: Fluid/Docks `$105.29`, CM4102000 + CM4-IO-BASE-A + SanDisk HE 32 GB + 2× IMX708 + Optical Windows `$210.00`, 4L Mainboard [12 THT] + Panelized 2L Subpanel `$91.50`, Scale/Pogo/Controls + Amber LED `$40.50`, 1.47" Display + GSM60B12 Brick `$54.77`, PET-GF/FDA-PETG/TPU + `4.76 mm` Steel Ballast + `316L` Grate + `218 g` Cast Silicone + `9× M5` Inserts + Complete 17-Housing JST-XH & CM4/Disp Harnesses `$105.47`, Lulu Guide & Pack `$27.91`. Applying the `Adafruit 4541` boss shift + single-cart JLCPCB lever drops Qty 10 to `$618.58` and Qty 50 to `$484.21`.)*

#### Locked Subscription Economics: **`$15/mo`** (`$150/yr` Annual, Founder 3-Year Price Lock)
- **Hardware Coverage (Actuarially Funded):** Active Magic subscribers receive **3-Year Full Replacement-Unit Coverage** (`$1.40/mo` accrual) + guaranteed **`$129` flat-rate factory swap in Years 4–10** (eliminates uncapped Year-5–10 solo-shop wearout liability). Non-subscribers receive a standard **2-year defect warranty** + `$149` factory exchange.
- **Monthly Recurring Cost Stack (Stripe Web Billing `3.6%+$0.30` = `$0.84` + `0 B` ZDR Cloud Infra `$0.35 + $0.0005/pour` + Support `$1.00` + 3-Yr Coverage `$1.40` + Dual-Cam Streaming AI):**

| AI Cost Regime (Dual-Cam HDR Streaming) | 100 Pours/Mo (Net / GM%) | **180 Pours/Mo Baseline** (Net / GM%) | 300 Pours/Mo Heavy (Net / GM%) | 400 Pours/Mo Extreme (Net / GM%) |
|---|---:|---:|---:|---:|
| **2027 2-Cam Live/Hybrid Mix (`$0.0185/pour`)** | `+$9.51` (`63.4%`) | **`+$7.99` (`53.3%`)** | `+$5.71` (`38.1%`) | **`+$3.81` (`25.4%`)** |
| **2027 Frontier Stress (`$0.0300/pour`)** | `+$8.36` (`55.7%`) | **`+$5.92` (`39.5%`)** | `+$2.26` (`15.1%`) | `-$0.79` (`-5.3%`, P99 tail only) |
| **2028 Mature Optimization (`$0.0085/pour`)** | `+$10.51` (`70.1%`) | **`+$9.79` (`65.3%`)** | `+$8.71` (`58.1%`) | **`+$7.81` (`52.1%`)** |
| *Apple SBP 15% IAP Fallback (2027 Mix)* | *`+$8.10` (`54.0%`)* | ***`+$6.58` (`43.9%`)*** | *`+$4.30` (`28.7%`)* | *`+$2.40` (`16.0%`)* |

- **Customer Economics vs. Cans (`$0.70/can`):** A 2-drinker household (`180/mo` = `$126/mo` in cans) pays `$59.93` concentrate + `$5.20` CO₂ + `$15.00` Magic = **`$80.13/mo`** → **saves `$45.87/mo` (`$550/yr`)**; even a solo 3-can/day drinker (`90/mo`) saves **`$15.44/mo` (`$185/yr`)** after paying for Magic.

---

## 7. Pre-Phase-3 Physical Bench Gates (Complete Before Freezing Molds & Rev A Gerbers)

1. **Physical Retail Bottle Caliper Audit:** Measure physical US Gen-1 (`Ø70 mm`) and Gen-2 (`Ø65 mm` rPET) 440 mL bottles (mouth ID, neck OD, uncapped height, punt depth) to lock exact `mouth-seal-bung` taper and `L_dip = 178 mm`.
2. **Fluidic 30-Day Soak & 20 kHz PWM Bench Gate:** Verify `KPHM600` 20 kHz PWM low-RPM linearity (or `#16` BPT tube swap), `35 ms` reverse pressure-relaxation zero-drip cutoff, and 30-day Diet Mountain Dew + 60° Brix full-sugar soak across `Ark-Plas HAX49-PP0` + post-cured BBDINO 40A cross-slit tip (`<5%` crack drift, `wetted-surface-test.md` `<10 mg/dm²`).
3. **Live JLCPCB Stock & `gerber-check` Gate (COMPLETE):** Verified verbatim EasyEDA imports (`tsci import --lcsc --use-exact-footprint`) across all `52` unique SKUs on `companion-mainboard` (`C2913202`, `C615531`, `C311983`, `C132141`, `C1663`, `C16072`, `C27515`, `C521201`, `C7719`, `C352973`, `C78284`, `C492401`, etc.) and all `16` unique SKUs on `companion-subpanel` (`C3178303`, `C2840615`, `C2614351`, `C1850416`, `C7963`, `C140921`, `C5210950`, `C7429671/2/3/7`); BOTH boards exit `0` (`PASS`) under `gerber-check --netlist --min-clearance-mm 0.14 --min-drill-mm 0.2` and pass **13/13 fab-ready scorecard gates** (`picks.json`). Re-confirm active LCSC reels at JLCPCB checkout.
4. **20-Scenario Modal L40S Cycles Gate (COMPLETE — PASSED):** Executed `S01`–`S20` across **80 live multimodal runs** (`60` Gemini + `20` OpenAI) on `hsm-blender` renders; **ALL Gates 1–4 PASSED** (`0.0%` FPR `0/28` across every trap & novel opaque tumbler, `$0.00312` Gemini / `$0.01402` OpenAI blended cost/pour — [`benchmark_report.md`](sim/results/benchmark_report.md)).
