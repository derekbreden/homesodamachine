# Home Soda Machine Companion — Solo-Shop Assembly & 7-Gate Automated Commissioning Procedure

**Scope:** End-to-end solo-shop fabrication, sub-assembly, mechanical/fluidic/electrical integration, 7-gate automated commissioning (`logs/<serial>/commissioning/`), and ship-ready pack-out for **Home Soda Machine Companion** (`180.0 × 236.0 × 260.0 mm` monolith, `293.5 mm` gooseneck crown, `180.0 × 172.0 × 35.0 mm` detachable magnetic scale tray; `4.17 kg` empty, `CG_Z = 96.7 mm`).  
**Source Authorities:** [`ARCHITECTURE.md`](../ARCHITECTURE.md) · [`bom.md`](../hardware/bom.md) · [`labor-and-machine-time.md`](../hardware/labor-and-machine-time.md) · [`cad/README.md`](../hardware/cad/README.md) · [`geometry-verification.md`](../hardware/cad/geometry-verification.md) · [`pcb/review-checklist.md`](../hardware/pcb/review-checklist.md) · [`electrical.md`](../safety/electrical.md) · [`food-safety-and-hygiene.md`](../safety/food-safety-and-hygiene.md) · [`design-pressures.md`](../../hardware/design-pressures.md).  
**Build Philosophy:** Zero field-service teardown ([`design-pressures.md`](../../hardware/design-pressures.md)). Every joint, seal, fastener, polarity, and calibration is verified once on the shop bench; a unit with any unaccepted cosmetic or functional defect is reworked before close-up or scrapped — never shipped.

---

## 0. Production Targets & Pre-Build Shop Gates

| Production Metric | Qty 10 (Ring 1 Beta) | Qty 50 (Founder / Early Std) | Qty 500 (Scale Std) |
|---|---:|---:|---:|
| **H2C Printer-Hours / Wall Clock (`2× H2C`)** | `53.4 h` / `26.7 h` | `53.4 h` / `26.7 h` | `53.4 h` / `26.7 h` |
| **Total Attended Shop Labor (`9` Stages)** | **`210 min`** (`3 h 30 m`) | **`180 min`** (`3 h 00 m`) | **`130 min`** (`2 h 10 m`) |
| **Unattended Batch Cycles (Parallel)** | `10 h` filament dry · `5 h` silicone cure · `4 h @ 200 °C` post-cure · `4 h/24 h` `1DFAUL` cure · `2.0 h` thermal soak | Same (scaled batch trays) | Same (contract silicone) |

### Pre-Build Verification Gates (Check Before Cutting Plates or Starting a Lot)
1. **CAD-to-BOM Release Alignment (`bom.md` Pre-PO Gate 3 & `review-checklist.md` §5.5):**
   - **Front Brow & Mainboard (`numbers.rs` / `body.rs` — FIXED):** `companion-upper` carries the **`12.2 mm`** bore (`12.0 mm` panel cutout) at `BUTTON_X = +56.0 mm` for **`E-Switch PV5S64011`** (`EG4722-ND`), the **`Ø5.1 mm`** bore at **`AMBER_LED_X = +32.0 mm`** for **`Kingbright WP7113SYC`** (`754-1280-ND`), `DISPLAY_X = -35.0 mm`, and `ON_LED_X = -68.0 mm`; `companion-lower` mainboard standoffs match `MH1..MH4` (`±39.0 × ±29.0 mm`, M3).
   - **Pre-P5 Canopy Gate:** Before slicing **Plate P5** (`gooseneck-arm-tip`) or ordering `companion-subpanel`, resolve `gooseneck.rs`'s `21.6 × 11.0 mm` optics pocket (inside the `34.0 mm` canopy head) against the as-built **`44.0 × 48.0 mm`** `companion-optics-ring`.
   - **Fastener & Pre-P2 CM4 Check:** `bom.md` §6.3 now bills the complete **`9× RX-M5×9.5`** (`4×` corner stack + `5×` decoupled ballast mounts) and **`7× M5×12 FHCS`** (`5×` ballast + `2×` `TAL220B`) kit matching `body.rs` & `ballast-plate-a36.dxf`. Confirm `CM4-IO-BASE-A` physical mounting hole pitch (`±38.5 × ±24.0` vs. `±39.0 × ±24.5 mm`) and `M2.5` inserts on Derek's bench board before slicing Plate P2.
2. **Wetted-Material Rule (Zero Exceptions):** **NEVER** place `Polymaker Fiberon PET-GF15` or uncoated brass, copper, carbon steel, or aluminum in liquid or splash-back contact. `dock-head-body` and `dock-head-collar` print strictly in FDA food-contact PETG/PP; all cast food-contact silicone undergoes the full **`4.0 h @ 200 °C` post-cure bake**.
3. **Host Toolchain Ready:** Bench workstation carries `avr-gcc` + `attiny202` DFP + `pymcuprog` (for `J12` UPDI), `pio` (for `companion/firmware/`), and a calibrated `0.01 g` balance + OIML Class-F1 **`500.00 g`** mass + ChArUco optical fixture.

---

## 1. Pre-Assembly Batch Preparation

Run these five offline preparation streams in parallel ahead of unit assembly.

### 1.1 Bambu Lab H2C 7-Plate Print Schedule (`53.4 h` · `1,690 g` / Unit)

Standing shop rules ([`labor-and-machine-time.md`](../hardware/labor-and-machine-time.md) §1.1):
- **Bed Margin:** All deposited geometry, supports, and `5.0 mm` brims stay **`≥ 20.0 mm`** inside the `325 × 320 mm` bed (`X ∈ [20, 305]`, `Y ∈ [20, 300]`); Plate `P7` (TPU) centers tightly (`≥ 80.0 mm` margin, `3.0 mm` inter-part gap).
- **Shared-Circuit Stagger:** Wait **`≥ 180 s` (3 min)** between starting or resuming `Mark1` (`H2C`) and `Mark2`.
- **AI Monitoring & Drying:** Keep all 7 H2C AI detectors ON at `high` (`hsm-printer ai all high`). Dry `PET-GF15` **`10 h @ 100 °C`** and feed from PolyDryer Box XL.
- **PET-GF15 Profile (`petgf.profile.json`):** `0.4 mm` tungsten-carbide left nozzle, `285 °C` nozzle / `90 °C` textured PEI, `0.20 mm` L1, **`0.24 mm` uniform exterior walls** (zero sheen bands), `0.08 mm` adaptive strictly on inward/top show rounds, 2 wall loops (`0.42 / 0.45 mm`), 15% gyroid, `0%` ordinary/aux fan, `70%` overhang fan, Support Policy D (`Tree Slim` only; zero trapped normal supports).

| Plate | Printer & Nozzle | Parts Included (Per Unit) | Material | Layer | Units/Plate | Mass/Unit | Time/Unit |
|---|---|---|---|---|---:|---:|---:|
| **P1** | Mark1 · L `0.4 mm` TC | `companion-lower` (`Z = 5..136 mm`, floor-down, rising `6.0 mm` rabbet tongue & ballast pocket) | Fiberon `PET-GF15` Matte Black | `0.24 mm` | 1 | `475 g` | `14.2 h` |
| **P2** | Mark2 · L `0.4 mm` TC | `companion-upper` (`Z = 136..260 mm`, flat **mouth-down** at `Z = 136`, zero roof supports) | Fiberon `PET-GF15` Matte Black | `0.24 / 0.08` | 1 | `455 g` | `14.2 h` |
| **P3** | Mark1/2 · L `0.4 mm` TC | `bay-door-left`, `bay-door-right` (upright for flute grain), `2× pump-flange-retainer` *(dry structural only — zero PET-GF15 wetted!)* | Fiberon `PET-GF15` Matte Black | `0.24 mm` | 1 | `200 g` | `6.4 h` |
| **P4** | Mark1/2 · L `0.4 mm` TC | `drip-tray-base` (`180×172 mm`, floor-down), `gooseneck-turret`, `gooseneck-arm-base`, `gooseneck-arm-tip` | Fiberon `PET-GF15` Matte Black | `0.24 mm` | 1 | `205 g` | `6.5 h` |
| **P5** | Mark1/2 · L `0.4 mm` TC | `drip-tray-frame`, precision canopy baffles/bezel/chimney brackets/DC pocket clip | Fiberon `PET-GF15` Matte Black | **`0.20 mm`** | 1 | `175 g` | `6.1 h` |
| **P6a** | Mark2 · Dual `0.4 mm` AMS *(R offset `X −0.50, Y +0.70`)* | `companion-nameplate` (`80.0×90.91 mm`, flat back on bed, Black + White `21×21` V1 QR `HTTPS://HOSM.US/C###`), `privacy-shutter` (Black + Brand Orange `#FF9152` flags), Hall/temp/CSI/nozzle clips | Bambu `PETG Basic` (Black + White + `#FF9152`) | `0.20 mm` | **5** | `80 g` | `2.3 h` |
| **P6b** | Mark1/2 · `0.4 mm` FDA PETG | `2× dock-slide-mid`, `2× dock-head-carriage`, `2× dock-head-body`, `2× dock-head-collar` *(100% FDA PETG — zero glass fibers!)* | FDA Food-Contact `PETG Basic` Matte Black | `0.20 mm` | **2** | `70 g` | `2.2 h` |
| **P7** | Mark1 · R `0.4 mm` Direct | `display-brow-gasket` (`1.0 mm`), `2× pump-vibration-pads` (`1.5 mm`), `turret-friction-damper-ring`, `2× cable-strain-grommets` | Bambu `TPU 90A` Black (`51103`) | `0.20 mm` | **5** | `30 g` | `1.5 h` |

### 1.2 SendCutSend Laser-Cut Metals Receiving QC
- **`ballast-plate-a36`** (`ballast-plate-a36.dxf`): `3/16"` (`4.76 mm`) A36 hot-rolled steel, `162.0 × 212.0 mm` (`1,274.3 g`), matte black powder coat, `5×` decoupled `90°` CNC countersinks (`Ø10.4 → Ø5.5 mm`, `2.5 mm` deep on `Z = 5.0` underside). Check flatness (`≤ 0.3 mm` bow) and confirm a test `M5×12 FHCS` head sits flush/sub-flush below the underside face.
- **`drip-tray-grate-316l`** (`drip-tray-grate-316l.dxf`): `0.060"` (`1.52 mm`) brushed `316L` stainless steel (`166.0 × 156.0 mm`, `223.6 g`, 15 harmonic `4.0 mm` slots on `9.895 mm` pitch). Verify smooth deburred edges, no shipping warp, and clean drop-in seating inside the silicone basin shelf (`Z = 33.5 .. 35.0 mm`).

### 1.3 `BBDINO 40A` Platinum-Silicone 4-Part Suite Casting & `4 h @ 200 °C` Post-Cure

Cast all four modeled 40A platinum-silicone part families (`cad/README.md`) — plus the `2×` `2.0 mm` washable bay floor coasters (`bom.md` §6.2) — from **`218 g` mixed batch per unit** (`189.5 g` finished + `15%` sprue/degas allowance):

| Silicone Part Family | Qty / Unit | Key Spec & Function | Post-Cure Required? |
|---|---:|---|---|
| **1. `dock-head-bung`** | **2** | Tapered `Ø38.0 → Ø16.0 mm` mouth seal (Gen-1 & Gen-2) + integral double-lip `Ø3.6 mm` PTFE squeegee wiper | **YES (`4 h @ 200 °C`)** |
| **2. `nozzle-tip-boot`** | **3** *(1 installed + **2 customer spares**)* | Unified `13.8 × 15.8 × 10.0 mm` snap-off twin-orifice boot (`8.0°` forward exit bores at `X = ±2.2 mm`, crisp razor cross-slits) | **YES (`4 h @ 200 °C`)** |
| **3. `drip-tray-silicone-basin`** | **1** | `35.0 mm` tray lift-out spill basin (`115+ mL` usable / `129.8 mL` CAD cavity) w/ **`3.0 mm` overhanging mushroom-cap eave** (`Z = 19.0 mm`, `230 °C` dishwasher-safe) | **YES (`4 h @ 200 °C`)** |
| **4. `silicone-foot`** *(+ `2×` bay coasters)* | **8** *(+2)* | `Ø16.0 × 5.0 mm` counter feet (`4×` monolith + `4×` scale tray) + `2×` `2.0 mm` washable bottle bay coasters | Coasters YES; feet optional |

**Shop Casting Procedure (`silicone.md` & `food-safety-and-hygiene.md` §6):**
1. Put on powder-free 4 mil nitrile gloves (`B0G8SSMVKW`). Inspect acrylic-sealed printed molds; apply a light, uniform mist of **`Mann Ease Release 200`** (`B002YEBO1O`) and clamp 2-part molds square.
2. In a `TCP Global 32 oz` graduated cup (`B08HNCGY4N`), weigh **`1A : 1B`** **`BBDINO 40A` platinum-cure silicone** (`B0FHHBGSQK`, `109.0 g A + 109.0 g B` per unit; multiply by batch size `2` at Q10 or `5` at Q50). Add **`≤ 1.5%` by weight** (`~3.0 g/unit`) **`BBDINO` platinum-cure black pigment** (`B0BVR3R58V`). Mix slowly scraping walls and bottom (`30 min` working time @ `23 °C`; warmer shop air shortens pot life).
3. **Mandatory Vacuum Degas:** `BBDINO 40A` is **not** self-degassing. Pull vacuum (`-29 inHg`) until the foam dome rises and collapses cleanly, then hold `60 s` to clear micro-bubbles.
4. Pour thin high stream into open cavities, seat cores slowly from one edge to avoid air traps, run a brief secondary degas and top off risers, and cure **`5.0 h @ 23 °C`** before demolding (`24 h` before mechanical stress).
5. Demold all pieces, trim sprue/vent flash flush with clean flush-cutters, cut/verify crisp centered cross-slits in all **`3× nozzle-tip-boot`** (`#11` scalpel in slit jig; zero torn edges, flat closed rest), and inspect double-lip wiper bore (`Ø3.6 mm` smooth continuous ring). Wash thoroughly in mild fragrance-free detergent and rinse in distilled water.
6. **Mandatory Food-Contact Post-Cure Bake:** Arrange clean parts on a dedicated food-contact stainless rack inside convection oven (`B00IXBMS6M`). Bake **`4.0 h @ 200 °C`** (`195–205 °C` verified by independent oven thermometer — **never trust the dial alone**, stay strictly `< 210 °C`, below `230 °C` ceiling). Cool completely in clean bin before assembly. *(Lot-1 qualification gate: coupons pass [`wetted-surface-test.md`](../../hardware/printed-parts/cold-core/reservoir/wetted-surface-test.md) `< 10 mg/dm²`, GC-MS D4/D5/D6, ICP-MS Pt, and 30-day Diet Mtn Dew limonene-swell `< 5%`.)*

### 1.4 Electronics Pre-Flash, OverlayFS Imaging & Conformal Coating

1. **Incoming PCBA Inspection & Subpanel Depaneling (`companion-mainboard` + `companion-subpanel`):**
   - Inspect `companion-mainboard` (`85.0 × 65.0 mm`, 4L ENIG + POFV, `12` THT) before powering: confirm `Q1` (`AO4407A` `C16072`) upstream of `D1` (`SMAJ15A` `C571368`), `10 µH` `L1/L2` (`MWSA0603S-100MT` `C132141`) + `33 pF` `C37/C38` (`C1663`) on `U13/U14` (`TPS54302DDCR`), `R56 = 0 Ω` (`C21189`), `R63 = 470 Ω`, `100 Ω` `R43/R44` (`C22775`), `J4` `8P`, `J11` `7P`, and `J13` (`PZ254V-11-02P` `C492401`, **OPEN**).
   - Snap `companion-subpanel` (`92.0 × 66.0 × 1.6 mm`, 2L HASL, `0` THT) cleanly along the `Ø0.5 mm` mouse-bite lines into **6 individual boards**:
     - `companion-tray-scale` (`46.0 × 24.0 mm`, `NAU7802SGI` `C2614351` @ `0x2A`)
     - `companion-optics-ring` (`44.0 × 48.0 mm` w/ `26 × 25 mm` Cam 1 cutout: `VL53L5CX` `0x29`, `VEML7700` `0x10`, `MSM261S4030H0R`, `6×` OSRAM `GW JTLMS1` `C5210950`)
     - `companion-bay-temp` (`30.0 × 16.0 mm`, `LM75AD-118` `C7963` @ `0x48`)
     - `3×` Hall sensor breakouts (`22.0 × 19.0 mm` ea: Hall A `U6`, Hall B `U7`, Hall Tray `U8` — `DRV5032FADBZR` `C140921`)
   - Lightly file mouse-bite tabs with a `320`-grit board file (vacuum dust away from optical/acoustic ports).
2. **`ATtiny202-SSNR` (`U3`, `C615531`) UPDI Flash (`5.0 MHz` SOA-Compliant) on `J12`:**
   - Verify `J13` (`WDT_EN`) shunt is **OPEN** and `ESP32-S3` is unprogrammed/idle. Plug shop bench `XHP-3` UPDI programmer into **`J12`** (`1: V3V3, 2: UPDI/PA0, 3: GND`).
   - Run from `companion/hardware/pcb/attiny202-watchdog/`:
     ```sh
     make avr disasm
     make UPDI_PORT=/dev/cu.usbserial-UPDI flash
     ```
     This programs `BODCFG (0x01) = 0x55` (`2.6 V` active/sampled BOD), `OSCCFG (0x02) = 0x02` (`20 MHz` RC prescaled `/4` → **`5.0 MHz`** SOA-compliant `CLK_PER`, `190.6 µs` / `953`-cycle `TCB0` tick, `50.0 ms` boot-idle interlock, `256 ms` internal WDT, `6.50 s` cumulative ON / `3.00 s` independent OFF reset), `SYSCFG0 (0x05) = 0xC4`, and verifies flash.
   - **Locking Rule:** Leave `LOCKBIT` unlocked (`0xC5`) until **Gate 1** confirms the physical `6.30–6.70 s` cutoff and `50.0 ms` boot-idle interlock on the assembled board, then execute `make lock` (`LOCKBIT = 0x00`; optionally set `SYSCFG0 = 0xC0` for sealed HV-only production lock) and verify UPDI readback fails.
3. **`ESP32-S3-WROOM-1-N16R8` (`U1`, `C2913202`) & Display Bench Flash (`J13` OPEN!):**
   - **CRITICAL:** Confirm **`J13` (`WDT_EN`, `PZ254V-11-02P`) is OPEN (no shunt)** so `U2` (`TPS3823-33DBVR`) cannot pull `ESP_EN` into a `1.6 s` reset loop while flashing a blank module (`U2.N_RESET` continues locking out pumps via `U5.B`).
   - Connect USB-C to **`J1`**, hold **`SW1 (BOOT)`**, tap **`SW2 (RST)`**, release `SW1`, and run:
     ```sh
     cd companion/firmware
     pio run -e companion_esp32s3 -t upload
     ```
   - Flash `Waveshare ESP32-S3-Touch-LCD-1.47` (`HSM-0097`) over its own USB port (`pio run -e companion_display_147 -t upload`; Wi-Fi/BLE radio stays disabled in display firmware — pure `UART2 921.6k` slave).
   - **Do NOT install the `Sullins SPC02SYAN` shunt on `J13` yet** if any further reflashing is needed; seat `J13` permanently at **Gate 1** once release firmware boots and toggles `GPIO11` (`10 Hz` `WDT_HB`).
4. **`CM4102000` Read-Only OverlayFS microSD Imaging:**
   - Image **`SanDisk High Endurance 32 GB`** (`SDSQQNR-032G-GN6IA`) with the signed Companion OS image (`5 GHz` Wi-Fi 5 `US` domain, `UART` `GPIO14/15` @ `921.6k`, dual `IMX708` `2304×1296 @ 30 fps` Quad-Bayer HDR w/ `1/120 s` shutter multiples, `LocalRamAuditBuffer` `maxlen=10` RAM-only, and **read-only OverlayFS rootfs** with zero writable image/log partitions). Label card with image SHA and serial.
5. **Conformal Coating (`1DFAUL`, `HSM-0549`, `B0FH22F8SB`) & Tray-Scale Potting:**
   - Mask with Kapton tape: all JST-XH headers (`J3`–`J12`, `sub J1`–`J8`), `J1` USB-C, `J2` `KF301`, `J13` jumper pins, `SW1`/`SW2`, `ESP32-S3` ceramic/PCB antenna tip (`x < -34.9 mm`), `MLT-5020` buzzer port, **`VL53L5CX` (`U2`) optical window**, **`VEML7700` (`U3`) window**, and **`MSM261S4030H0R` (`U4`) top acoustic port**.
   - Brush-coat `companion-mainboard`, `companion-optics-ring`, `companion-bay-temp`, and all `3×` Hall tabs with `1DFAUL` (`~4 mL/unit`, sealing cut FR4 edges & SMT leads). Hang on drying rack (`4 h` tack / `24 h` full cure).
   - **Defer potting `companion-tray-scale`** until Stage 6 after `TAL220B` load-cell sign polarity is verified; then seal the entire board + `J1`/`J2` solder joints inside `drip-tray-base`'s `60.0 × 26.0 mm` rear dry cavity with `1DFAUL` + neutral-cure **`GE Advanced Silicone 2` Clear (`B0C9VT9KD2`)** overcoat on the strain gauge and cable exit.

---

## 2. Verbatim Pin-to-Pin Wiring Harness Schedule (`companion-mainboard` `J1`–`J13` & `companion-subpanel` `J1`–`J8`)

Derived verbatim from [`companion-mainboard.tsx`](../hardware/pcb/companion-mainboard/companion-mainboard.tsx) and [`companion-subpanel.tsx`](../hardware/pcb/companion-subpanel/companion-subpanel.tsx). Total per unit: **17 JST-XH mating plugs** (`2× 2P`, `3× 3P`, `7× 4P`, `1× 5P`, `1× 7P`, `3× 8P`), **`Pololu 1992` (`2×20`)**, **`Pololu 1903` (`1×4`)**, **`4×` Faston female spades**, and **`1× Sullins SPC02SYAN` shunt**. Ring out every harness for continuity and short-free adjacent pins before installing.

### 2.1 `companion-mainboard` Connector Schedule (`J1`–`J13`)

| Mainboard Conn. | Board Header & Mating Plug(s) | Wire Spec | Pin-to-Pin Mapping (`Pin 1 → Pin N`, Verbatim) | Far-End Destination & Polarity / Safety Notes |
|---|---|---|---|---|
| **`J1`** (`USB-C`) | `TYPE-C-31-M-12` (`C165948`) · Bench cable only | — | Native `ESP32-S3` USB (`GPIO19 = D−`, `GPIO20 = D+` via `U15 USBLC6-2SC6`, `5.1 kΩ` `CC1/CC2`) | Factory bench flashing (`SW1+SW2`, **`J13` OPEN**) & commissioning console. Empty in shipped unit. |
| **`J2`** (`12V IN`) | `KF301-5.0-2P` (`C474881`, `10 A`) · Bare ferruled/tinned `16 AWG` | `BNTECHGO 16 AWG` (`B06Y557TCL`, `300 mm`) | `1: +12V_RAW` → `F1` (`4.0 A`) → `Q1` (`AO4407A`) → `D1` (`SMAJ15A` downstream!)<br>`2: GND` | Rear-pocket **`Same Sky PJ-063AH`** (`CP-063AH-ND`, `8 A / 24 VDC`): **Center pin → `J2.1` (`+12V`)**, **Sleeve → `J2.2` (`GND`)**. Insulate lugs w/ 2:1 heat-shrink (`B01MFA3OFA`). |
| **`J3`** (`PUMPS`) | `WAFER-XH2.54-4PZZ` (`C5359632`) · `CQRobot 4P` + `4×` Fastons (`B0B9MZJ2ML`) | `BNTECHGO 22 AWG 4P` (`B09X48444N`) | `1: PA_P` (`U8.OUT1`)<br>`2: PA_N` (`U8.OUT2`)<br>`3: PB_P` (`U9.OUT1`)<br>`4: PB_N` (`U9.OUT2`) | **`2× Kamoer KPHM600-SW3B17`** (`HSM-0044`): `PA_P/PA_N` → Pump A (`+`/`−`, Bay A left); `PB_P/PB_N` → Pump B (`+`/`−`, Bay B right). Verify forward rotation pumps bottle → spout! |
| **`J4`** (`CM4`) | `WAFER-XH2.54-8PZZ` (`C5359636`) · JST `XHP-8` (`455-1902-ND`) ↔ **`Pololu 1992`** (`2×20`, `2183-1992-ND`) | `22 AWG` (`V5/GND`) + `28 AWG` (`UART/CAM`) | `1: V5C1` (`5V_CM4`, `5.08 V`) → RPi 40P **Pin 2 (`5V`)**<br>`2: V5C2` (`5V_CM4`, `5.08 V`) → RPi 40P **Pin 4 (`5V`)**<br>`3: GND1` → RPi 40P **Pin 6 (`GND`)**<br>`4: GND2` → RPi 40P **Pin 9 (`GND`)**<br>`5: TX` (`GPIO38 / UART1_TX`) → RPi 40P **Pin 10 (`GPIO15 / RXD0`)**<br>`6: RX` (`GPIO39 / UART1_RX`) → RPi 40P **Pin 8 (`GPIO14 / TXD0`)**<br>`7: CAM0` (`CAM0_EN` → `D4` → `Q6`) → CM4 Cam 0 stream-enable GPIO/tap<br>`8: CAM1` (`CAM1_EN` → `D5` → `Q6`) → CM4 Cam 1 stream-enable GPIO/tap | **`Waveshare CM4-IO-BASE-A`** 40-pin header. **Dual `5V_CM4` + dual `GND` = `6 A` balanced return** (never omit `Pin 4 GND2`!). Confirm TX↔RX crossover (`IO38 → RPi Pin 10`, `IO39 ← RPi Pin 8`) before power-on. |
| **`J5`** (`OPTICS`) | `WAFER-XH2.54-8PZZ` (`C5359636`) · `2×` JST `XHP-8` (`455-1902-ND`) | `2× 28 AWG 4P` silicone (`B07PNPHWMG`, through turret) | **1:1 Straight-Through ↔ Subpanel `J3` (`companion-optics-ring`):**<br>`1: V3V3` · `2: GND` · `3: SDA` (`IO8`) · `4: SCL` (`IO9`) · `5: TINT` (`IO10`) · `6: SCK` (`IO15`) · `7: WS` (`IO16`) · `8: SD` (`IO17`) | Feeds `VL53L5CX` (`0x29`), `VEML7700` (`0x10`), and `MSM261S4030H0R` (`I2S0`) in gooseneck canopy via `R ≥ 14 mm` clockspring loop. |
| **`J6`** (`FILL`) | `WAFER-XH2.54-2PZZ` (`C5359631`) · `2×` JST `XHP-2` (`455-2266-ND`) | `22 AWG` pair (through turret) | **1:1 Straight-Through ↔ Subpanel `J4` (`companion-optics-ring`):**<br>`1: V5S` (`5V_SYS`)<br>`2: FNEG` (`Q5 AO3400A` low-side drain, `IO14 20 kHz` PWM) | Drives `6×` OSRAM `GW JTLMS1` 4000K CRI-90 fill LEDs (`120 mA` total; strictly isolated from `3V3` sensor bus). |
| **`J7`** (`TEMP`) | `WAFER-XH2.54-4PZZ` (`C5359632`) · `2×` `CQRobot 4P` | `28 AWG 4P` (`B07PNPHWMG`) | **1:1 Straight-Through ↔ Subpanel `J5` (`companion-bay-temp`):**<br>`1: V3V3` · `2: GND` · `3: SDA` (`I2C0`) · `4: SCL` (`I2C0`) | Feeds `LM75AD-118` (`0x48`) mounted inside UV-blackout bottle bay. |
| **`J8`** (`DISP`) | `WAFER-XH2.54-4PZZ` (`C5359632`) · `CQRobot 4P` ↔ **`Pololu 1903`** (`1×4`, `2183-1903-ND`) | `28 AWG 4P` (`B07PNPHWMG`) | `1: V5S` (`5V_SYS`) → Display `5V`<br>`2: GND` → Display `GND`<br>`3: TX` (`GPIO40 / UART2_TX`) → Display `RX`<br>`4: RX` (`GPIO41 / UART2_RX`) → Display `TX` | **`Waveshare ESP32-S3-Touch-LCD-1.47`** (`HSM-0097`) on front brow (`921.6k TinyProto Fd`). Verify `TX ↔ RX` crossover. |
| **`J9`** (`POGO`) | `WAFER-XH2.54-4PZZ` (`C5359632`) · `CQRobot 4P` (Base) + `CQRobot 4P` (Tray `sub J1`) | `22 AWG 4P` (`B09X48444N`) | **1:1 Across Mated `YYFKGCP` 4P Magnetic Pogo ↔ Subpanel `J1`:**<br>`1: V3PG` (`3V3_POGO`, `0.000 V` detached, `135 mA` limit)<br>`2: GND`<br>`3: SDA` (`POGO_SDA_EXT`, `10 kΩ` PU + `BSS138` + `100 Ω` + ESD)<br>`4: SCL` (`POGO_SCL_EXT`, `10 kΩ` PU + `BSS138` + `100 Ω` + ESD) | Base receives **flush FEMALE gold pads**; Tray receives **spring MALE pins**. **Ring out pin-1-to-pin-1 through mated magnetic face** (mirroring error flips `3V3`/`SCL`!). |
| **`J10`** (`HALLS`) | `WAFER-XH2.54-5PZZ` (`C5359633`) · `CQRobot 5P` ↔ `3×` JST `XHP-3` (`455-2219-ND`) | `22 AWG 5P` (`B09X46Y36M`) | `1: V3V3` → spliced to Sub `J6.1`, `J7.1`, `J8.1`<br>`2: GND` → spliced to Sub `J6.2`, `J7.2`, `J8.2`<br>`3: BA` (`BOTTLE_A_OK`, `IO3`) → Sub `J6.3` (`Hall A OUT`)<br>`4: BB` (`BOTTLE_B_RAW`, `1 kΩ → IO44`) → Sub `J7.3` (`Hall B OUT`)<br>`5: TRAY` (`TRAY_HALL_N` → `Q7` inv) → Sub `J8.3` (`Hall Tray OUT`) | 3-branch fan-out to `3× DRV5032FADBZR` (`C140921`, active-LOW). Solder + heat-shrink `V3V3` and `GND` splice nodes cleanly inside rear vault. |
| **`J11`** (`UI` **7P**) | `WAFER-XH2.54-7PZZ` (`C5359635`) · `CQRobot 7P` | `22 AWG 5P` + `28 AWG` pair | `1: V3V3` → **`Omron D2F-01L` (`SW154-ND`) COM**<br>`2: GND` → **`PV5S64011` Pin 2** AND **`CHANZON B08G4Z6KPV` black (−)**<br>`3: SHUT` (`SHUTTER_OPEN` → `R29 10k` PD, `U10.B`, `D11+R30+R62 → IO43`) → **`D2F-01L` NO**<br>`4: BTN` (`IO21` via `R60 220Ω` + `R61 10k` PU + `C36` + `D10`) → **`E-Switch PV5S64011` Pin 1**<br>`5: ON_A` (`5V_SYS` via **`R56 = 0 Ω`**) → **`CHANZON B08G4Z6KPV` red (+)**<br>`6: CAM_A` (`5V_CM4` via **`R63 = 470 Ω`**, `~6.5 mA`) → **`Kingbright WP7113SYC` anode (+, long leg)**<br>`7: CAM_K` (`Q6 S8050` collector sink) → **`Kingbright WP7113SYC` cathode (−, flat/short leg)** | **Critical Shutter Check:** Wire `D2F-01L` **COM → NO** so **SHUTTER CLOSED = OPEN SWITCH** (`R29` forces `0.000 V` fail-safe; unplugged cable also fails-safe `5V_CM4 = 0 V`). `WP7113SYC` is powered strictly from `5V_CM4` (`0.000 V` whenever shutter closes). |
| **`J12`** (`UPDI`) | `WAFER-XH2.54-3PZZ` (`C5374805`) · Bench `XHP-3` lead only | — | `1: V3V3` · `2: UPDI` (`U3 ATtiny202 PA0`) · `3: GND` | Factory `ATtiny202` flashing & `LOCKBIT` programming only. Empty in shipped unit. |
| **`J13`** (`WDT_EN`) | `PZ254V-11-02P` (`C492401`, `1×2P`) · **`Sullins SPC02SYAN`** (`S9001-ND`) | — | `1: WDT` (`U2 TPS3823 N_RESET`)<br>`2: RST` (`R2 1 kΩ → ESP_EN`) | **OPEN** for blank ESP32-S3 USB-C flashing; **INSTALLED** permanently at Gate 1. (`U2.N_RESET` always gates `U5.B` pump safety regardless of `J13`.) |

### 2.2 `companion-subpanel` Breakouts (`J1`–`J8`, All Pure-SMD `ZX-XH2.54-{2,3,4,8}PWT`)

| Sub-Board (`Dim mm`) | Conn. | Pinout (`1 → N`) | Mates To |
|---|---|---|---|
| **`companion-tray-scale`** (`46.0 × 24.0`, `NAU7802` `0x2A`) | **`J1`** (`4P`) | `1: V3V3` · `2: GND` · `3: SDA` (`100 Ω` + `10 kΩ` PU) · `4: SCL` (`100 Ω` + `10 kΩ` PU) | Tray **MALE** `YYFKGCP` 4P pogo (`↔ Mainboard J9`) |
| **`companion-tray-scale`** | **`J2`** (`4P`) | `1: EP` (`AVDD/REFP` `3.0 V`) · `2: EN` (`GND`) · `3: AP` (`VIN1P`) · `4: AN` (`VIN1N`) | **`TAL220B`** load cell: **`1 = Red (E+)` · `2 = Black (E−)` · `3 = White (A+)` · `4 = Green (A−)`** *(verify positive mass sign before potting; swap White/Green if inverted)* |
| **`companion-optics-ring`** (`44.0 × 48.0`, Cam 1 `26×25` cutout) | **`J3`** (`8P`) | `1: V3V3` · `2: GND` · `3: SDA` · `4: SCL` · `5: TINT` · `6: SCK` · `7: WS` · `8: SD` | Mainboard **`J5`** (`OPTICS`, 1:1 straight-through) |
| **`companion-optics-ring`** | **`J4`** (`2P`) | `1: V5S` (`5V_SYS`) · `2: FNEG` (`FILL_NEG`) | Mainboard **`J6`** (`FILL`, 1:1 straight-through) |
| **`companion-bay-temp`** (`30.0 × 16.0`, `LM75AD` `0x48`) | **`J5`** (`4P`) | `1: V3V3` · `2: GND` · `3: SDA` · `4: SCL` | Mainboard **`J7`** (`TEMP`, 1:1 straight-through) |
| **Hall Bay A / B / Tray** (`3×` `22.0 × 19.0`, `DRV5032FA`) | **`J6 / J7 / J8`** (`3P`) | `1: V3V3` · `2: GND` · `3: OUT` (`100 Ω` series, active-LOW) | Mainboard **`J10`** (`HALLS` 5P 3-branch fan-out) |

---

## 3. 9-Stage Solo-Shop Assembly Build Order (`210 / 180 / 130 min`)

Matches [`labor-and-machine-time.md`](../hardware/labor-and-machine-time.md) §3 stage-for-stage. Target hand-tight fastener torques into `PET-GF15` brass heat-set inserts: **`M1.4`** `0.08–0.12 N·m` (`1.3 mm` Wiha) · **`M2`** `0.20–0.25 N·m` · **`M3`** `0.50–0.65 N·m` (`2.5 mm` hex) · **`M4`** `1.2–1.5 N·m` (into `TAL220B` Al) · **`M5`** `1.8–2.2 N·m` (PET-GF inserts) / `2.2–2.5 N·m` (into `TAL220B` Al).

| Stage | Operation Summary | Q10 | Q50 | Q500 |
|---|---|---:|---:|---:|
| **1** | Print Turns & Support Cleanup (`P1–P7`) | `25 m` | `20 m` | `15 m` |
| **2** | Cast `BBDINO 40A` Silicone, Demold, Slit-Trim & `4 h @ 200 °C` Bake Load/Unload | `25 m` | `15 m` | `5 m` |
| **3** | Heat-Set Inserts, Polarity-Checked N52 Magnets, Hinge Pins & `ballast-plate-a36` | `20 m` | `15 m` | `10 m` |
| **4** | Bench Wire Harnesses (`J2`–`J11`) & `YYFKGCP` Magnetic Pogo Soldering | `25 m` | `20 m` | `10 m` |
| **5** | Metal-Free Fluidics, `2× KPHM600` Pumps & 2-Stage Captive-Rail Bottle Docks | `25 m` | `20 m` | `15 m` |
| **6** | Compute (`CM4102000`), Dual `SC1224` Optics, PCBAs & `35.0 mm` Scale Tray | `35 m` | `35 m` | `25 m` |
| **7** | Front Brow UI (`1.47"`, `PV5S64011`, LEDs), Close-Up (`4× M5×100`) & Sweep | `15 m` | `15 m` | `10 m` |
| **8** | **7-Gate Automated Factory Commissioning** (Gates 1–6; then `2.0 h` unattended soak) | `25 m` | `25 m` | `25 m` |
| **9** | **Gate 7** Dry Air-Purge, Cosmetic Finish, QR Nameplate Scan, 2 Photos & Pack-Out | `15 m` | `15 m` | `15 m` |
| **TOTAL** | **Attended Human Minutes / Unit** | **`210 m`** | **`180 m`** | **`130 m`** |

### Stage 1 — Print Turns & Support Cleanup (`25 / 20 / 15 min`)
1. Pull cooled plates `P1–P7`, strip `Tree Slim` supports and `5.0 mm` brims cleanly.
2. Inspect all **`164` exterior flutes** (`4.9476 mm` pitch), `R12.0` corner columns, `Z_SEAM = 136.0 mm` rabbet tongue (`6.0 mm` overlap / `0.80 mm` capillary break), stepped UV-tight door sill (`Z = 41.4 / 41.7 mm`), and Cam 1 / Cam 2 baffle lips for stringing or layer blemishes. Reject any visible show-face defect.
3. Dry-fit the **2-stage captive telescoping rail** (`bay-door` T-slot ↔ `dock-slide-mid` ↔ `dock-head-carriage`, `0.30 mm` clearance) and `gooseneck-arm-base` ↔ `gooseneck-arm-tip` (`0.25 mm` running fit); lightly deburr any first-layer elephant's foot until slide action is smooth with zero bind.

### Stage 2 — Silicone Demold, Slit-Trim & Post-Cure Load/Unload (`25 / 15 / 5 min`)
1. Complete casting, demold, sprue trim, cross-slit inspection (`3× nozzle-tip-boot`), and `4.0 h @ 200 °C` bake per §1.3.
2. Kit per unit in clean zip-bag: `2× dock-head-bung`, `3× nozzle-tip-boot` (`1` for install, `2` bagged as customer spares), `1× drip-tray-silicone-basin`, `8× silicone-foot`, and `2×` bay coasters.

### Stage 3 — Heat-Set Inserts, N52 Magnets, Hinge Pins & Steel Ballast (`20 / 15 / 10 min`)
1. **Heat-Set Inserts (`FX-888D` @ `295–305 °C` for `PET-GF15`, vertical press, flush `0.0 to −0.2 mm`):**
   - `4× ZWMSSLL M1.4 × 4` (`B0DFWTJSYD`): `2×` Base female pogo pocket + `2×` Tray male pogo pocket (`X = ±10.22 mm`).
   - `4× ruthex RX-M2 × 4` (`B088QJG676`): `2×` Cam 1 + `2×` Cam 2 mounts inside `gooseneck-arm-tip`.
   - `24× ruthex RX-M3 × 5.7` (`B08BCRZZS3`): `companion-mainboard` (`4×`), `CM4-IO-BASE-A` (`4×`; verify M2.5 if using unmodified `body.rs` pilots), `2× KPHM600` pump ledges (`8×`), rear QR nameplate (`4×`), optics-ring / shutter / `45°` boom clamp boss (`4×`).
   - `ruthex RX-M5 × 9.5` (`B07YSVXWS8`): `4×` corner-stack blind bosses in `companion-upper` (`Z = 135.5..147.0 mm`) + `5×` decoupled ballast bosses in `companion-lower` (`BALLAST_MOUNT_PTS`, `body.rs`).
2. **Polarity-Checked N52 Magnets (Verify EVERY magnet against the shop master polarity gauge — zero flipped poles!):**
   - **`4× K&J D62-N52` (`9.52 × 3.17 mm`):** `2×` in `companion-lower` underside-loading magnet chutes (`X = ±58.0 mm`) + `2×` in `drip-tray-base` top-loading slots (`X = ±58.0 mm`). Confirm strong attraction (`~14 N`) when tray approaches base and verify Tray Hall (`U8`) switches LOW when tray seats.
   - **`6× K&J D42-N52` (`6.35 × 3.17 mm`):** `4×` bay-door latch pairs (`4.0 N` pull — verify `< 5.0 N` so empty tip margin remains `> 4×`) + `2×` dock-head rail upper magnetic park detents.
   - **`2× 3 × 1 mm` Neodymium Discs (`B0BQ3LPGZ1`):** Bond flush into Bay A & Bay B tilt-out cradles aligned to Hall A (`U6`) and Hall B (`U7`).
3. **Hinge Pins:** Seat `2× Ø4.0 × 25 mm` stainless dowel pins (`DIN 7`) into `companion-lower` front hinge wells at `(X = ±42.0, Y = 8.0, Z = 14.0 mm)`.
4. **Steel Ballast & Body Feet:** Drop `ballast-plate-a36` (`4.76 mm`, `162 × 212 mm`) into `companion-lower` underside pocket (`Z = 5.0..9.76 mm`, `0.25 mm` XY clearance). Fasten with `BoltsandNuts M5C12FSHCSA2/D` (`M5×12` 304 SS FHCS, `2.0 N·m`, flush below `Z = 5.0 mm`). Press-fit `4×` cast `5.0 mm` silicone feet at `(±74, 20)` and `(±74, 220)`. Check flatness on granite plate (zero rock).

### Stage 4 — Bench Wire Harnesses & `YYFKGCP` Pogo Soldering (`25 / 20 / 10 min`)
1. Cut, strip, crimp (`JST WC-110` / `SN-2549`), and ring out all harnesses per **§2.1 & §2.2** (`J2`–`J11`, `Pololu 1992`, `Pololu 1903`, `4×` Fastons).
2. Solder `J9` leads to Base **flush FEMALE `YYFKGCP`** (`B0GCBNTBT8`) and `sub J1` leads to Tray **spring MALE `YYFKGCP`** (`B0GCBNTBT8`), insulate tails with 2:1 heat-shrink, and load each connector from inside its dry bay against the `1.85 mm` stepped retention shoulder (`0.15 mm` fit). Fasten with **`4× Kozelo M1.4 × 8` (`B0DFYKBQ2S`, `1.3 mm` Wiha, `0.10 N·m`)**.
3. Mate Tray pogo to Base pogo and **DMM-beep all 4 pins end-to-end (`J9.1 ↔ sub J1.1` through `J9.4 ↔ sub J1.4`)** to prove zero pin-reversal across the magnetic plane.

### Stage 5 — Fluidics, `2× KPHM600` Pumps & 2-Stage Captive-Rail Bottle Docks (`25 / 20 / 15 min`)
1. **2-Stage Captive-Rail Bottle Dock Heads (`2×`, Zero PET-GF15 Wetted):**
   - Cut `2× 178.0 mm` virgin PTFE dip tubes (`Ø4.0 × 2.5 mm`), bevel bottom ends `45°` (offset `6.0 mm` from bottle center to clear Gen-2 rPET base punt).
   - Assemble each `bay-door` cradle's 2-stage rail: slide `dock-slide-mid` (Stage-1, `+95 mm` travel, `42 mm` captive overlap) into the rear T-slot spine, slide `dock-head-carriage` (Stage-2, total `+190.0 mm` lift, `30 mm` overlap) into `dock-slide-mid`, pin `dock-head-body` (FDA PETG/PP) into the vertical swing-clear clevis (`0.25 mm` fit, `-105°` outward park), and snap concentric `dock-head-collar` (`0.40 mm` radial fit, `+90°` quarter-turn bayonet).
   - In each `dock-head-body`'s elevated dry vent plenum, install **`1× Ark-Plas HAX49-PP0`** (`#96175`, **flow arrow pointing INTO bottle headspace** for `0.5 psi` vacuum relief) behind **`1× Sterlitech PTU501350`** (`Ø13 mm` `5.0 µm` hydrophobic PTFE breather disc — never substitute `0.45 µm` ePTFE!).
   - Seat post-cured `dock-head-bung` (tapered mouth seal + double-lip `Ø3.6 mm` squeegee wiper) and press/bond the `178 mm` PTFE dip tube cleanly through the wiper collar. Verify smooth quarter-turn lock and magnetic rail park detent.
2. **Peristaltic Pumps (`2× Kamoer KPHM600-SW3B17`, `HSM-0044`):**
   - Place `2× 1.5 mm` TPU 90A vibration pads on the pump ledges (`X = ±41.0, Y = +128.0 mm`), mount both pumps **vertically head-down / motor-up** (`8× BNUOK M3×12` SHCS `B0DJQGVK8S`, `0.55 N·m`, `50.4 mm` square pattern).
   - Fit `4× 33.2 mm` `1/4"` black LLDPE clamp stubs (`HSM-0309`) + **`4× neoFit ARD4M4-E`** (`HSM-0357`, `4 mm PTC × 1/4"` stem) into the factory-loaded `PharMed BPT #17` ports; tug-check every collet.
   - Route **`2× 110 mm` black `4.0 × 2.5 mm` neoFlo LLDPE whips** (`HSM-0107`) through the high-elevation bulkhead ports (`(±42, 88, 213 mm)`) from dock-head top fittings into Pump A & B inlets.
3. **Gooseneck Fluid Lines, Tip Prime-Lock Checks & Snap-Off Tip Boot:**
   - Thread **`2× 390 mm` continuous black `4.0 × 2.5 mm` neoFlo LLDPE lines** from Pump A & B outlets up through the `Ø18.0 mm` turret clockspring (`R ≥ 30 mm` minimum bend radius, zero splice) and through `gooseneck-arm-tip`'s unobstructed upper arched fluid tunnel (`Z = 285 mm`) into the twin staggered check-valve bays above the cameras.
   - Install **`2× Ark-Plas HAX49-PP0`** (`#96175`, **flow arrow pointing OUTWARD toward nozzle tip** — `1.9 psi` reverse prime-lock!) seated snugly into the snout bores (`Y = -114, Z = 216`).
   - Snap **`1×` post-cured `nozzle-tip-boot`** onto the `12.0 × 14.0 mm` drop snout (`8.0°` forward-tilted orifices facing `-Y` along the boom). Sweep turret `±110°` and boom `150–230 mm` to confirm zero tube pinch or tension.

### Stage 6 — Compute, Dual Optics, PCBAs & `35.0 mm` Scale Tray (`35 / 35 / 25 min`)
1. **Rear Chimney & Dry Vault Compute Stack:**
   - Seat `Raspberry Pi CM4102000` (`SC0667`) squarely onto `Waveshare CM4-IO-BASE-A` (snap both 100-pin Hirose connectors evenly), mount `Waveshare CM4-HEATSINK` with thermal pads aligned (Wi-Fi antenna notch clear), and insert pre-imaged `SanDisk High Endurance 32 GB` microSD.
   - Mount `CM4-IO-BASE-A` vertically on `companion-upper`'s corbeled `Y = 176 mm` divider standoffs (`Z = 180..236 mm`) and mount conformal-coated `companion-mainboard` (`85 × 65 mm`) on `companion-lower`'s dry rear vault standoffs (`Y = 184, Z = 66..131 mm`, `4× M3×8` SHCS `0.50 N·m`).
   - Seat `PJ-063AH` DC jack into rear pocket (`Z = 35.0 mm`, hex nut tight), connect `J2` (`12 V`), `J3` (`PUMPS`), `J4` (`CM4` 8P), `J7` (`TEMP` 4P), `J9` (`POGO` 4P), `J10` (`HALLS` 5P) — route all harnesses **over the `Z = 116 mm` wet/dry sill dam** with downward drip loops and dress neatly with `4"` zip ties (`B0BC1VH4XB`).
   - Clip `companion-bay-temp` (`30 × 16 mm`, `LM75AD`) and `3×` Hall boards (`Hall A`, `Hall B`, `Hall Tray`) into their printed PETG brackets; verify Bay A/B Hall wires pass through the `(±72, 88, 122 mm)` bulkhead bores.
2. **Optics Canopy & Physical Privacy Shutter (`gooseneck-arm-tip`):**
   - Clean `2× Esslinger #201100` (`Ø15.0 × 1.0 mm` mineral glass), `ePlastics 3143` (`18 × 14 × 2.0 mm` 940 nm IR PMMA), and satin opal diffuser ring with `99%` IPA + cleanroom wipes (`B0GD16CMYL`). Bond flush into canopy recesses with a minimal perimeter bead of `GE Silicone 2` Clear (`B0C9VT9KD2`) — zero smear in clear apertures!
   - Press **`Amphenol LTW VENT-PS1NBK-N8001`** (`IP67/IP69K` ePTFE vent) squarely over the canopy mic acoustic bore.
   - Mount **`2× Raspberry Pi Camera Module 3 Wide`** (`SC1224`) using `4× M2×6` SHCS (`B0CXQ7Q7L3`, `0.22 N·m`): Cam 1 (`Z = 272 mm`, `14°` fwd, `300 mm` `SC1129` ribbon) and Cam 2 (`Z = 267.4 mm`, `38°` fwd, `200 mm` `SC1128` ribbon). Mount conformal-coated `companion-optics-ring` (`44.0 × 48.0 mm`) aligning `VL53L5CX` behind the `3143` window (isolated from Cam 1 by the full-depth matte-black septum) and `MSM261S4030H0R` behind the `VENT-PS1NBK` vent.
   - Route both CSI ribbons + `J5` (`8P`) + `J6` (`2P`) through the `R ≥ 14 mm` turret clockspring (seated inside PETG clockspring guides) into `CM4-IO-BASE-A` CSI0/CSI1 and `companion-mainboard` `J5`/`J6`.
   - Install the 2-color AMS **`privacy-shutter`** slide rail + **`Omron D2F-01L`** (`SW154-ND`, COM/NO wired to `J11.1/J11.3`). Verify crisp mechanical travel (`slide_dy = +20.0 mm` **OPEN**: Brand Orange `#FF9152` `100%` concealed, `D2F-01L` closed; `slide_dy = 0.0 mm` **CLOSED**: both lenses overlapped `≥ 3.0 mm`, Brand Orange centered in both reveal windows, `D2F-01L` open).
3. **`35.0 mm` Magnetic Scale Tray (`drip-tray-base`, `drip-tray-frame`, `TAL220B`):**
   - Bolt **`TAL220B`** (`SEN-14729`, `80.0 × 12.7 × 12.7 mm`, **load direction arrow pointing DOWN at floating `-Y` end!**) fixed end (`Y = -49, -64`) into `drip-tray-base` using `2× M5×12 FHCS` (`BoltsandNuts M5C12FSHCSA2/D`, `2.2 N·m`, flush below `Z = 5.0 mm`).
   - Terminate the 4-wire bridge into `companion-tray-scale` `J2` (`1: Red EP, 2: Black EN, 3: White AP, 4: Green AN`) and plug Tray male pogo into `J1`. Quick-verify positive counts on downward finger push (swap White/Green if negative), then overcoat the `TAL220B` strain gauge and cable exit with `GE Silicone 2` and **pot/seal `companion-tray-scale` inside the `60.0 × 26.0 mm` rear dry cavity** with `1DFAUL`.
   - Bolt `drip-tray-frame` onto `TAL220B`'s floating end (`Y = -104, -119`) using **`2× BelMetric SB4X8SS` (`M4×8` BHCS, `1.3 N·m`)**. Confirm `0.80 mm` uniform air gap over all `4×` integral corner overload stops with zero frame rubbing.
   - Press-fit `4×` cast `5.0 mm` silicone feet at `(±72, -18)` and `(±72, -154)`, and seat the post-cured **`drip-tray-silicone-basin`** (verify its **`3.0 mm` overhanging mushroom-cap eave** drops cleanly to `Z = 19.0 mm` outside the `Z = 22.0 mm` base plinth with `2.0 mm` radial anti-capillary air gap).

### Stage 7 — Front Brow UI, Final Close-Up & Mechanical Sweep (`15 / 15 / 10 min`)
1. **Front Brow Controls (`companion-upper`, pitched `15°` upward):**
   - Seat `Waveshare 1.47"` (`HSM-0097`) behind its `1.0 mm` TPU 90A perimeter gasket at `DISPLAY_X = -35.0 mm`; plug `J8` (`Pololu 1903`).
   - Install **`E-Switch PV5S64011`** (`EG4722-ND`, `12.0 mm` cutout / `12.2 mm` bore at `BUTTON_X = +56.0 mm`, panel nut `0.8 N·m`), recessed blue `ON` LED (`CHANZON B08G4Z6KPV`, seated `4.0 mm` behind the `1.5 mm` bore at `ON_LED_X = -68.0 mm`), and external front-brow amber Privacy Activity LED (**`Kingbright WP7113SYC`**, `754-1280-ND`, `Ø5.1 mm` bore at **`AMBER_LED_X = +32.0 mm`**). Plug **`J11` (`7P` UI)** into `companion-mainboard`.
   - Confirm **`J13` (`WDT_EN`) shunt remains OPEN** heading into Gate 1 flashing.
2. **Turret, Boom & Main Shell Close-Up:**
   - Seat `gooseneck-turret` with TPU friction damper sleeve (`~0.9 N·m` smooth hold) into `companion-upper`'s roof boss and lock the bottom C-clip at `Z = 242.0 mm`; verify positive hard-stop engagement at `±110°` and crisp `0°` center detent. Slide `gooseneck-arm-tip` into `gooseneck-arm-base` (`0.25 mm` fit) and thread underside black `M3×8` index clamp screw into the `45°` boss.
   - Lower `companion-upper` squarely onto `companion-lower` (check zero pinched wires along the `6.0 mm` drip skirt / rabbet tongue). Insert and torque **`4× SVLING M5 × 100` (`B0GHN4VRPH`, `2.0 N·m`, diagonal alternating pass)** from underside corners into `companion-upper`'s `RX-M5×9.5` inserts. Inspect uniform `Z_SEAM = 136.0 mm` reveal.
3. **Bay Doors & Final Mechanical Sweep:**
   - Seat `bay-door-left` and `bay-door-right` onto the `Ø4.0 × 25 mm` hinge pins. Sweep both doors `0°..25°` (verify zero rub against `companion-lower` and `≥ 0.45 mm` clearance over attached `35.0 mm` scale tray), extend the 2-stage rail `+190 mm`, twist collar `+90°`, and swing head `-105°` clear.
   - Drop `drip-tray-grate-316l` flush into `drip-tray-silicone-basin` (`Z = 33.5..35.0 mm`); confirm **`181.0 mm`** vertical clearance beneath `nozzle-tip-boot` (`+7.0 mm` above a `174 mm` 20 oz Yeti).

---

## 4. 7-Gate Automated Factory Commissioning Protocol (`logs/<serial>/commissioning/`)

Run Stages 8–9 on the commissioning bench. Every gate writes structured JSON + raw traces to `logs/<serial>/commissioning/gate<N>_*.json` and rolls up into `logs/<serial>/commissioning/summary.json`. **A single gate failure halts shipment and routes the unit to rework.**

| Gate | Stage / Time | Automated & Bench Verification Criteria | Hard Pass Thresholds |
|---|---:|---|---|
| **Gate 1 — Electrical, Class-II, `ATtiny202` `6.50 s` & `0.000 V` Pogo** | Stage 8 (`4 m`) | 1. Verify `Mean Well GSM60B12-P1J` (`1866-2022-ND`, Class-II 2-prong C8, `<50 µA` — reject any Class-I `A`-suffix!) + `Qualtek 223020-01` cord.<br>2. Check rails: `V12`, `5V_SYS` (`U13`), `3V3_SYS` (`U4`), `V12_DIV_ADC` (`GPIO1`), blue `ON` LED (`B08G4Z6KPV` via `R56=0Ω`).<br>3. With **`J13` OPEN**, flash release `ESP32-S3` firmware (`J1` USB-C) & verify `1.47"` `UART2` (`921.6k`).<br>4. **Seat `Sullins SPC02SYAN` shunt on `J13` (`WDT_EN`)**; trigger WDT-halt test → verify `TPS3823` resets `ESP32-S3` & drops `HW_SAFETY_OK`.<br>5. Inject stuck-HIGH `(1,0)` on Ch A then Ch B → verify **`ATtiny202` (`5.0 MHz`, `190.6 µs` tick)** trips `PA3` (`MAXRUN_OK`) LOW, latches permanently until `VDD` POR, and enforces `50.0 ms` boot-idle interlock across POR. Execute **`make lock` (`LOCKBIT = 0x00`)** on `J12` UPDI & confirm UPDI readback blocked.<br>6. **Detached Base FEMALE Pogo:** DMM pins `1–2`, `3–2`, `4–2`. Trigger Tray Hall w/ magnet & dead-short `Pin 1–Pin 2` via test probe → verify `TPS2553` (`R35=200k`) clamp, `GPIO2` IRQ lockout & 3-retry `FaultLatched` recovery. | `V12 = 12.0 ± 0.3 V`; `5V_SYS = 5.08 ± 0.10 V`; `3V3_SYS = 3.30 ± 0.07 V`; `TPS3823` reset `1.2–2.0 s`; **`ATtiny202` cutoff `6.30–6.70 s` (`6.50 s` nom, `≤ 93 mL`)**; detached pogo **`< 0.005 VDC` (`0.000 V` nom)**; short clamp **`116–158 mA`** (`< 1 ms` IRQ, `0` sag on `3V3_SYS`). |
| **Gate 2 — Dual-Pump `20 kHz` Gravimetric Calibration** | Stage 8 (`6 m`) | 1. Dock two distilled-water test bottles (Bay A & Bay B) over `0.01 g` bench balance.<br>2. Run automated `20 kHz` PWM sweep (`35–45%` duty, `0.90 m/s` laminar jet) targeting **`2.30 mL/s`** on Ch A & Ch B (`3× 5.0 s` pours + `1.5 s` top-off).<br>3. Burn per-channel PWM duty & `mL/s` constants to protected `ESP32-S3` NVS; run closed-loop check pour.<br>4. Observe `nozzle-tip-boot` for `60 s` following **`15 ms` brake `(1,1)` + `35 ms` reverse pressure-relaxation `(0,1)`**. | Closed-loop gravimetric error **`≤ ±3.0%`** on both Ch A & Ch B; **`0` hanging droplets / `0` drips** over `60 s` dwell. |
| **Gate 3 — Gen-1 & Gen-2 Bottle Dock, Vent & Wiper Proof** | Stage 8 (`3 m`) | 1. Seat, lock, draw `6.0 s` continuous water, unlock, lift, and extract physical retail **Gen-1 (`Ø69.9 × 168 mm`)** and **Gen-2 rPET (`Ø64.8 × 184 mm`)** test bottles in both bays.<br>2. Verify Bay A/B `DRV5032FADBZR` door-open edge triggers automatic **`1.5 s` reverse air-clear** and door-close triggers **`0.9 s` quiet re-prime**.<br>3. Catch & weigh residual exterior droplets off PTFE lance after 2-stage rail lift through double-lip silicone wiper; inspect Gen-2 rPET walls during draw. | Clean `90°` quarter-turn lock & `+190 mm` / `-105°` swap on both Gen-1 & Gen-2; wipe residue **`< 0.05 mL`**; zero rPET vacuum paneling (`HAX49-PP0` vents `< 4.0 kPa`). |
| **Gate 4 — Dual-IMX708 ChArUco, `VL53L5CX` Crosstalk & Baffle Ray Check** | Stage 8 (`5 m`) | 1. Seat ChArUco calibration board in countertop fixture (`Z = 35..209 mm`) under `6×` OSRAM 4000K fill LEDs (`20 kHz` PWM).<br>2. Capture synchronized **`2304 × 1296 @ 30 fps` Quad-Bayer HDR** (`1/120 s` shutter) on Cam 1 (`Z = 272 mm`, `14°` fwd) & Cam 2 (`Z = 267.4 mm`, `38°` fwd); solve intrinsics/extrinsics & check PDAF sharpness (`63.5–242 mm`).<br>3. Run ST **`VL53L5CX`** (`0x29`) `3143` cover-glass crosstalk & offset cal; verify `VEML7700` (`0x10`), `LM75AD-118` (`0x48`), and `MSM261S4030H0R` local-RAM FFT.<br>4. **Baffle Ray Check:** Place illuminated beacon at horizon (`Z = 272 mm`) & standing-eye height (`Z = 506 mm`) across `360°` azimuths. | ChArUco reproj **`≤ 0.6 px`**; PDAF sharp across `63.5–242 mm`; ToF crosstalk within ST spec; `LM75A` within `±1.5 °C`; **`0` beacon pixels visible above `α_1 ≥ 30.0°` / `α_2 ≥ 25.0°`** baffles. |
| **Gate 5 — `NAU7802` `500 g` F1 Cal & 10-Cycle Pogo Repeatability** | Stage 8 (`4 m`) | 1. Snap `35.0 mm` magnetic scale tray onto Base; verify instant `0x2A` `NAU7802` `80 SPS` enum & `< 100 ms` detach detection.<br>2. Tare empty tray; calibrate with certified **Class-F1 `500.00 g`** mass; burn scale factor to NVS; check `0 / 100 / 500 g` linearity & `5.0 kg` overload-stop load.<br>3. Run **10 consecutive magnetic detach/attach cycles** with `500.00 g` mass on `316L` grate. | Linearity **`≤ ±0.3 g`**; 10-cycle magnetic pogo repeatability **`≤ ±0.5 g`** (`max − min ≤ 1.0 g`); `0` `POGO_FAULT_N` trips. |
| **Gate 6 — Privacy Shutter `5V_CM4 = 0 V`, Amber LED & `0 B` ZDR Audit** | Stage 8 (`3 m`) | 1. Slide **`privacy-shutter` CLOSED**: confirm Brand Orange (`#FF9152`) centered in both side reveal windows; probe `V5_CM4`; verify `GPIO43` (`SHUTTER_STAT = LOW`), `Kingbright WP7113SYC` amber LED **dead OFF**, `1.47"` shows `PrivacyClosed`, and **Mode D button (`PV5S64011`) + Mode B-Basic scale STILL work cleanly**.<br>2. Slide shutter **OPEN**: confirm Brand Orange `100%` hidden, `V5_CM4 = 5.08 V`, amber LED **OFF at idle** and **ON strictly during active streaming (`CAM0_EN OR CAM1_EN`)**.<br>3. Verify CM4 read-only OverlayFS mount, `0` persisted image/audio files on microSD, volatile `LocalRamAuditBuffer` drops to `0` on shutter close, and `PrivacyStatus` (`0x12`) `zdr_zero_bytes_ok = true`. | Shutter CLOSED: **`V5_CM4 < 0.05 V` (`0.000 V` nom)**, amber LED OFF, Mode D & B-Basic PASS.<br>Shutter OPEN: amber LED OFF idle / ON stream.<br>ZDR: **`0 B` disk / `0 B` cloud / `0 B` audio**. |
| *(Unattended)* | *Between 6 & 7 (`2.0 h`)* | **Bench Thermal Soak:** Shutter open, simulated periodic pours for `2.0 h`; log `CM4102000` passive heatsink temperature and `LM75AD-118` bottle-bay delta above ambient. | `CM4 < 54 °C` (`0 dBA`); bottle bay **`≤ +1.5 °C`** above room ambient. |
| **Gate 7 — Dry Air-Purge, QR Nameplate Scan & 2 Finish Photos** | Stage 9 (`15 m`) | 1. Remove test bottles; run automated **dry air-purge** until both lines & `nozzle-tip-boot` blow 100% dry (zero residual water or rattle).<br>2. Clean exterior flutes, glass, and `316L` grate w/ `99%` IPA + cleanroom wipes (`B0GD16CMYL`).<br>3. Bolt serialized 2-color PETG rear nameplate (`4× M3×8` SHCS, `0.55 N·m`, diagonal pass); **scan installed QR (`HTTPS://HOSM.US/C###`)** against serial archive & FCC ID label (`2AC7Z-ESPS3WROOM1`, `2ABCB-RPICM4`).<br>4. Capture **2 finish photos** → `logs/<serial>/finish/` (`rear-nameplate.jpg` w/ scannable QR; `front-3q.jpg`). | **100% dry lines** (`0` liquid shipped); QR scan matches `logs/<serial>/` verbatim; `2/2` finish photos archived & sharp. |

---

## 5. Ship-Ready Pack-Out (`Uline S-4160`, Bottom-Up Packing Order)

Pack [`Uline S-4160`](../hardware/bom.md) (`16" × 12" × 10"`, `200 lb` test) with `2"` charcoal EPE foam **bottom-up** so the customer experiences [`unboxing-and-setup.md`](unboxing-and-setup.md) top-down:

1. **Bottom Accessory Layer:** Poly-bagged `Mean Well GSM60B12-P1J` + `Qualtek 223020-01` 6 ft cord; `Nalgene 332189-0016` `500 mL` HDPE bottle labeled `RINSE`; poly-bagged **`2×` spare snap-off `nozzle-tip-boot`s** + `1×` microfiber lens/nozzle cloth.
2. **Main Hardware Layer:** Companion monolith (shutter slid **CLOSED** for transit, boom centered at `0°` / `170 mm` stop, `1× nozzle-tip-boot` installed on snout, front fluted face facing carton front/up) nestled in EPE cradle; poly-bagged detached **`35.0 mm` magnetic scale tray** (post-cured silicone basin + `316L` grate nested inside) tucked into the side EPE void.
3. **Top Documentation Layer (First Thing Seen When Flaps Open):** Lulu Press `9" × 7"` Quick-Start & Care Booklet (`80#` coated matte) + **`350 gsm` heavy cardstock Two-Sided Quick-Start & Privacy Card** (`5.5" × 7.5"`, Side A face-up) + hand-signed Founder note (Founder Edition `C011–C060`).
4. **Seal, Weigh & Dispatch:** Close short flaps then long flaps, seal with kraft tape, record gross weight & exterior dimensions to `logs/<serial>/finish/ship-dims.txt`, affix top-face thermal shipping label, archive tracking in `logs/<serial>/finish/shipped.txt`, and email tracking + `rear-nameplate.jpg` from `derek@homesodamachine.com`.
