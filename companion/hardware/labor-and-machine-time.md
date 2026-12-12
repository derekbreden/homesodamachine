# Home Soda Machine Companion — Print-Plate Plan, Machine Time & Solo-Shop Labor

**Applies To:** Home Soda Machine Companion (`180.0 × 236.0 × 260.0 mm` monolith + `35.0 mm` magnetic scale tray + `Ø27.0 mm` telescoping swivel gooseneck; [`companion/ARCHITECTURE.md`](../ARCHITECTURE.md))  
**Shop Fleet & Standards:** **2× Bambu Lab H2C** (`Mark1` / `H2C` + `Mark2`, `325 × 320 × 320 mm` usable bed), measured H2C rates from [`hardware/ledger/machine-time.md`](../../hardware/ledger/machine-time.md) (`31.2 h/kg` PET-GF15 exterior @ `0.4 mm TC`, `0.24 mm` layers), plate rules from [`hardware/printed-parts/AGENTS.md`](../../hardware/printed-parts/AGENTS.md) & [`tools/bambu-printers.md`](../../tools/bambu-printers.md), and attended labor conventions from [`hardware/ledger/labor.md`](../../hardware/ledger/labor.md).

---

## Executive Summary

| Production Metric | Qty 10 (Ring 1 Beta) | Qty 50 (Founder / Early Std) | Qty 500 (Scale Std) | Flagship HSM Reference (`machine-time.md` / `labor.md`) |
|---|---:|---:|---:|---:|
| **Total Filament / Unit** | `1,690 g` (`1.690 kg`) | `1,690 g` (`1.690 kg`) | `1,690 g` (`1.690 kg`) | `6,512 g` (`3.9×` more) |
| **Total H2C Printer-Hours / Unit** | **`53.4 h`** | **`53.4 h`** | **`53.4 h`** | `192.9 h` (`3.6×` more) |
| **Wall-Clock Print Time (2× H2C)** | **`26.7 h`** | **`26.7 h`** | **`26.7 h`** | `96.4 h` |
| **Annual Unit Ceiling — 2× H2C @ 65% Duty** | **`213 units/yr`** | **`213 units/yr`** | **`213 units/yr`** | `59 units/yr` (`3.6×` gain) |
| **Annual Unit Ceiling — 3× H2C @ 65% Duty** | **`320 units/yr`** | **`320 units/yr`** | **`320 units/yr`** | `89 units/yr` |
| **Attended Shop Labor / Unit** | **`210 min` (`3 h 30 m`)** | **`180 min` (`3 h 00 m`)** | **`130 min` (`2 h 10 m`)** | `717 min` (`11 h 57 m`) |
| **Hourly Rate & Labor Cost / Unit** | `$100/hr` → **`$350.00`** | `$100/hr` → **`$300.00`** | `$45/hr` tech → **`$97.50`** | `$100/hr` → `$1,195.00` |

**Zero-Bottleneck Structural Advantage:** Companion eliminates all five slow/hazardous flagship fabrication stages (316L NPT hand-tapping, handheld laser welding, 180 PSI hydro testing, R-600a brazing/charging, and pour-in-place PU foam), cutting attended labor by **71–75%** and lifting 2-printer annual shop capacity from **`59`** to **`213 units/yr`** (**`3.6×`**).

---

## 1. Bambu Lab H2C / Mark2 Print-Plate Plan

### 1.1 Standing Shop & Slicer Rules (Non-Negotiable)

- **Bed Placement Margin Rule ([`tools/bambu-printers.md`](../../tools/bambu-printers.md#placement-on-unseasoned-plates)):** Every deposited model, support, and `5.0 mm` brim bead MUST stay **≥ 20.0 mm inside the `325.0 × 320.0 mm` usable bed boundary** → effective production bounding box **`≤ 285.0 × 280.0 mm`** (`X ∈ [20, 305]`, `Y ∈ [20, 300]`). Small TPU plates center tightly to **≥ 80.0 mm** edge margin with `3.0 mm` inter-object spacing to minimize travel stringing/ooze.
- **Shared-Circuit Startup Stagger ([`tools/bambu-printers.md`](../../tools/bambu-printers.md#shared-circuit-startup-spacing)):** `Mark1` (`H2C`) and `Mark2` share a 15/20 A shop circuit. Wait **≥ 180 seconds (3 min)** after one printer accepts a job or recovery resume before launching the second printer.
- **AI Camera Monitoring:** Keep all 7 H2C AI detectors (`spaghetti`, `clump`, `airprint`, `pileup`, `first_layer`, `buildplate_marker`, `plate_offset`) **ON at `high` sensitivity** (`hsm-printer ai all high`).
- **PET-GF15 Recipe ([`petgf.profile.json`](../../hardware/printed-parts/petgf.profile.json)):** Dried `10 h @ 100 °C` and fed from PolyDryer Box XL; `0.4 mm` tungsten-carbide left nozzle; `285 °C` nozzle / `90 °C` textured PEI; `0.20 mm` first layer, **`0.24 mm` uniform ordinary layers** on all vertical fluted exterior surfaces (zero horizontal sheen bands!), `0.08 mm` adaptive strictly on top/inward show rounds; 2 wall loops (`0.42 mm` outer + `0.45 mm` inner); 15% gyroid infill; `18 mm³/s` max volumetric flow; localized cooling (`0%` ordinary & aux fan, `70%` overhang/bridge fan at `50%` unsupported threshold); **Support Policy D** (`Tree (auto)` exterior / `Tree Slim` cavities — zero trapped normal supports).
- **Dual-Nozzle PETG Alignment:** Plate P6 runs on `Mark2` using recorded right-nozzle registration (`X −0.50 mm, Y +0.70 mm` per `mark2-registration.json`) for crisp 2-color QR nameplate inlay (`0.72 mm` embedded / `0.48 mm` proud).

### 1.2 Master 7-Plate Schedule (Every Printable Part Accounted For)

All filament masses include `~11%` `Tree Slim` support/brim allowance (matching `hardware/ledger/machine-time.md`'s measured `enclosure-front-top` ratio) and match [`bom.md`](bom.md) §6.1 to the exact gram.

| Plate ID | Printer / Nozzle | Parts Included (Per Unit) | Filament & Color | Layer Height | Units / Plate | Full-Bead Footprint `X × Y × Z` (mm) | Bed Margin `X / Y` (mm) | Mass / Unit (g) | Hours / Plate | Hours / Unit | Effective Rate (h/kg) |
|---|---|---|---|---|---:|---|---:|---:|---:|---:|---:|
| **P1** | Mark1 (`H2C`) · Left `0.4 mm` TC | **`companion-lower`** (`Z = 5..136 mm`, fluted lower monolith w/ pump cradles, dry rear vault & base ballast pocket; printed floor-down) | Polymaker Fiberon **PET-GF15** Matte Black | `0.24 mm` (`0.20 mm` L1) | 1 | `190.0 × 246.0 × 131.0` | **`67.5 / 37.0`** *(PASS)* | `475` | `14.2 h` | **`14.2 h`** | `29.9` |
| **P2** | Mark2 · Left `0.4 mm` TC | **`companion-upper`** (`Z = 136..260 mm`, monolithic seamless top hood w/ pierced rear chimney louvers & front brow; printed **mouth-down** at `Z_SEAM = 136`, zero roof supports) | Polymaker Fiberon **PET-GF15** Matte Black | `0.24 mm` (`0.20` L1; `0.08` top rounds) | 1 | `190.0 × 246.0 × 124.0` | **`67.5 / 37.0`** *(PASS)* | `455` | `14.2 h` | **`14.2 h`** | `31.2` |
| **P3** | Mark1 or Mark2 · Left `0.4 mm` TC | **Bottle Bay Doors & Pump Retainers (4 pcs):** `2× bay-door-cradle` (printed upright so 14 front flutes match shell grain), `2× pump-flange-retainer` *(dry structural only — zero wetted dock parts on PET-GF15!)* | Polymaker Fiberon **PET-GF15** Matte Black | `0.24 mm` (`0.20 mm` L1) | 1 | `246.0 × 238.0 × 188.0` | **`39.5 / 41.0`** *(PASS)* | `200` | `6.4 h` | **`6.4 h`** | `32.0` |
| **P4** | Mark1 or Mark2 · Left `0.4 mm` TC | **Scale Tray Base & Gooseneck Boom (5 pcs):** `drip-tray-base` (`180×172 mm`, floor-down), `gooseneck-arm-base` (`Ø27×145`), `gooseneck-arm-tip` (`Ø24×135`), `turret-journal-housing`, `boom-lock-collar` | Polymaker Fiberon **PET-GF15** Matte Black | `0.24 mm` (`0.20 mm` L1) | 1 | `275.0 × 240.0 × 145.0` | **`25.0 / 40.0`** *(PASS)* | `205` | `6.5 h` | **`6.5 h`** | `31.7` |
| **P5** | Mark1 or Mark2 · Left `0.4 mm` TC | **Floating Tray Frame & Precision Optics (6 pcs):** `drip-tray-frame` (`176×168 mm`), `optics-canopy-hood` (Cam 1 `α≥30°` stepped baffle + Cam 2 `α≥25°` visor + ToF septum + drop snout), `display-brow-bezel`, `cm4-chimney-carrier`, `rear-dc-pocket-clip` | Polymaker Fiberon **PET-GF15** Matte Black | **`0.20 mm`** *(tight optics/slide fits)* | 1 | `274.0 × 224.0 × 62.0` | **`25.5 / 48.0`** *(PASS)* | `175` | `6.1 h` | **`6.1 h`** | `34.9` |
| **P6a** | Mark2 · Dual `0.4 mm` (AMS 2 Pro) | **Serialized Nameplate, Shutter & Internal Clips (8 pcs/unit × 5 units):** `companion-nameplate` (`80×90.9 mm`, flat back on bed, black+white inlaid QR `HTTPS://HOSM.US/C###`), `privacy-shutter` (Black + Brand Orange `#FF9152`), `2× hall-tab-brackets`, `bay-temp-clip`, `2× csi-clockspring-guides`, `nozzle-cartridge-retainer` | Bambu **PETG Basic** (Black + White + Brand Orange) | `0.20 mm` *(dual-nozzle)* | **5** | `268.0 × 256.0 × 22.0` | **`28.5 / 32.0`** *(PASS)* | `80` | `11.5 h` | **`2.3 h`** | `28.8` |
| **P6b** | Mark1 or Mark2 · `0.4 mm` (Dedicated FDA PETG) | **Food-Contact Bottle Dock Heads & Telescoping Rails (8 pcs/unit × 2 units):** `2× dock-head-body`, `2× dock-head-collar`, `2× dock-slide-mid`, `2× dock-head-carriage` *(zero glass-fiber PET-GF15 in liquid or splash-back contact!)* | FDA Food-Contact **PETG Basic** Matte Black | `0.20 mm` | **2** | `238.0 × 214.0 × 24.0` | **`43.5 / 53.0`** *(PASS)* | `70` | `4.4 h` | **`2.2 h`** | `31.4` |
| **P7** | Mark1 · Right `0.4 mm` (Direct Feed Assist) | **Gaskets & Isolators (6 pcs/unit × 5 units):** `display-brow-gasket` (`1.0 mm`), `2× pump-vibration-pads` (`1.5 mm`), `turret-friction-damper-ring`, `2× cable-strain-grommets` (`3.0 mm` inter-part gap) | Bambu **TPU 90A** Black (`51103`) | `0.20 mm` *(100% solid)* | **5** | `158.0 × 152.0 × 14.0` | **`83.5 / 84.0`** *(PASS ≥80)* | `30` | `7.5 h` | **`1.5 h`** | `50.0` |
| **TOTAL** | **2× Bambu Lab H2C** | **35 printed parts / unit** across 5 dedicated + 3 batched plates | `1,510 g` PET-GF15 + `150 g` PETG + `30 g` TPU | `0.20 / 0.24 mm` | — | Max `275 × 256 × 188` | **Min `25.0 mm`** *(≥20 rule)* | **`1,690 g`** | — | **`53.4 h`** | `31.6` avg |

*(Pre-production slicer calibration note: `cad/README.md` solid volumes for `companion-lower` (`1,571.5 cm³`) + `companion-upper` (`1,256.7 cm³`) suggest `~1,415 g` at 35% solid-volume ratio vs. the `930 g` pre-CAD budget above. Run one live Bambu Studio H2C slice of Plates P1–P5 with `petgf.profile.json` 2-wall / 15% gyroid settings to lock exact final spool kg and print hours before committing Qty-10/Qty-50 filament POs.)*

### 1.3 Two-Printer Interleaved Dispatch Schedule (5-Unit Batch = `26.7 h/unit` Wall Clock)

Running `Mark1` and `Mark2` in parallel (respecting the `≥3 min` shared-circuit startup stagger):
- **Single-Unit Dedicated Plates:** `P1` (`14.2 h`) + `P2` (`14.2 h`) + `P3` (`6.4 h`) + `P4` (`6.5 h`) + `P5` (`6.1 h`) = `47.4 h`, plus batched `P6a` (`11.5 h / 5 = 2.3 h/unit`) + `P6b` (`4.4 h / 2 = 2.2 h/unit`) + `P7` (`7.5 h / 5 = 1.5 h/unit`) = **`53.4 h` total printer-hours/unit**.
- **5-Unit Batch Exact Load-Balanced Queue (`267.0 h / 2 = 133.5 h` wall clock = `26.7 h/unit`):**
  - **Mark1 (`H2C`, `134.1 h`):** `5× P1` (`71.0 h`) + `3× P3` (`19.2 h`) + `2× P4` (`13.0 h`) + `2× P5` (`12.2 h`) + `1.5× P6b` (`6.6 h`) + `1× P7` TPU 5-unit batch (`7.5 h`) + `~4.6 h` slack / spare parts (`129.5 h` core print time).
  - **Mark2 (`137.5 h` core):** `5× P2` (`71.0 h`) + `2× P3` (`12.8 h`) + `3× P4` (`19.5 h`) + `3× P5` (`18.3 h`) + `1× P6b` (`4.4 h`) + `1× P6a` PETG 5-unit batch (`11.5 h`) → **`137.5 h` max wall clock (`27.5 h/unit` exact batch / `26.7 h/unit` steady-state continuous queue)**, or `~8.5` calendar days at `65%` realistic solo-shop duty.

---

## 2. Unattended Machine Time, Bottleneck Proof & Annual Shop Ceiling

Mirroring [`hardware/ledger/machine-time.md`](../../hardware/ledger/machine-time.md), equipment occupancy is **never costed as labor** and **shares zero rows** with §3.

| Unattended Equipment Process | Machine / Fixture | Batch Capacity | Unattended Hours / Run | Occupied Hours / Unit | Units/Yr @ 100% | Units/Yr @ 65% Duty | Status |
|---|---|---:|---:|---:|---:|---:|---|
| **FDM Printing (`P1–P7`)** | **2× Bambu Lab H2C (`Mark1` + `Mark2`)** | 2 printers parallel | `53.4 h` printer (`26.7 h` wall) | **`26.7 h` wall** | `328` | **`213`** | **Shop Bottleneck** |
| **PET-GF15 Spool Drying** | PolyDryer Box XL / Drying Oven (`100 °C`) | `3 kg` spool (`~1.9` units) | `10.0 h` | `5.3 h` *(parallel)* | `1,653` | `1,074` | Parallel |
| **BBDINO 40A Room-Temp Cure to Demold** | Printed Mold Sets (`5` cavities/unit, `23 °C`) | 2 sets (Q10) / 5 sets (Q50) | **`5.0 h`** (`silicone.md`) | `2.5 h` (Q10) / `1.0 h` (Q50) | `3,504` | `2,278` | Parallel |
| **BBDINO 40A Food-Contact Post-Cure Bake** | Convection Oven (`B00IXBMS6M`, **`200 °C`**) | 4 complete unit kits / tray | **`4.0 h`** | `1.0 h` | `8,760` | `5,694` | Parallel |
| **Conformal Coat (`1DFAUL`) & RTV Cure** | Overnight Drying Rack (`23 °C`) | 10 units / rack | `4.0 h` tack / `24.0 h` full | `2.4 h` | `3,650` | `2,373` | Parallel |
| **7-Gate Automated Bench Soak & Thermal Check** | Companion Commissioning Bench | 1 unit / station | `2.0 h` | `2.0 h` | `4,380` | `2,847` | Parallel |

- **Annual Throughput Math (Verified):**
  - **2× H2C @ 100% duty:** `8,760 h/yr ÷ 26.7 h/unit = 328.1 units/yr`.
  - **2× H2C @ 65% realistic solo-shop duty** (plate turns, filament swaps, failed prints, maintenance, overnight unattended gaps — exact `machine-time.md` factor): `328.1 × 0.65 =` **`213.3 units/yr` (~213 units/yr)** — **`3.6×`** the flagship Home Soda Machine's `59 units/yr` ceiling.
  - **3× H2C @ 65% duty (First Capex Upgrade, `~$2,573`):** `8,760 ÷ (53.4 / 3) × 0.65 =` **`319.9 units/yr` (~320 units/yr)**.
- **Cold-Start End-to-End Turnaround (One Unit):** `26.7 h` printing (silicone casting/post-cure + bench harnesses run in parallel) + `3.5 h` assembly/plumbing/commissioning + `2.0 h` burn-in + `0.3 h` pack = **`32.5 h` (`1.35 days`)** vs. flagship's `124.4 h` (`5.2 days`).

---

## 3. Solo-Shop Attended Labor Breakdown (Qty 10 / Qty 50 / Qty 500)

**Benchmark & Conventions (Matching [`hardware/ledger/labor.md`](../../hardware/ledger/labor.md)):**
- Counts **attended human minutes ONLY** at **Unit-25 practiced maturity** (jigs built, cut lists & maps ready, tools staged). Unattended print hours, `5.0 h` silicone cure, `4.0 h @ 200 °C` oven bake, and `2.0 h` soak stay strictly in §2.
- Every stage lands cleanly on `labor.md`'s `5 m` estimation grid (`5m · 10m · 15m · 20m · 25m · 30m · 35m`).
- **Labor Rates:** **`$100/hr`** solo founder rate at **Qty 10** and **Qty 50** (exact `labor.md` convention); **`$45/hr`** dedicated local shop technician rate at **Qty 500** (supported by outsourced pre-crimped harness kits and contract compression-molded FDA silicone parts).

### 3.1 Summary Table Across Production Volumes

| Build Stage | Attended Scope & Scaling Drivers | Qty 10 (Min) | Qty 50 (Min) | Qty 500 (Min) | Qty 10 `$` (`$100/h`) | Qty 50 `$` (`$100/h`) | Qty 500 `$` (`$45/h`) |
|---|---|---:|---:|---:|---:|---:|---:|
| **1. Print Turns & Support Cleanup** | 5 single-unit + 2 batched plate turns, `Tree Slim`/brim removal, flute show-face check, 3-min stagger | `25 m` | `20 m` | `15 m` | `$41.67` | `$33.33` | `$11.25` |
| **2. Silicone Casting, Demold & `4 h @ 200 °C` Bake Load/Unload** | Release & clamp 5 molds, weigh/pigment/degas `218 g` BBDINO 40A (`189.5 g` finished), vacuum-pour, demold/slit-trim, oven load/unload *(Q10: batch of 2; Q50: batch of 5; Q500: outsourced molded silicone QC only)* | `25 m` | `15 m` | `5 m` | `$41.67` | `$25.00` | `$3.75` |
| **3. Inserts, Magnets, Hinge Pins & Ballast** | Press `41×` heat-sets (`4× M1.4`, `4× M2`, `24× M3` [verify `4× M2.5` for CM4], `9× M5`), seat `12×` magnets & `2×` hinge pins, bolt `4.76 mm` steel ballast (`5× M5×12 FHCS`) + feet | `20 m` | `15 m` | `10 m` | `$33.33` | `$25.00` | `$7.50` |
| **4. Bench Harnesses & Pogo Soldering** | Cut/strip/crimp/ring-out `J_PWR`, `J_PUMPS` (Fastons), `J_CM4`, `J_DISP`, `J_OPT_A/B`, `J_BTL` + solder base/tray `YYFKGCP` pogos *(Q500: drop-in pre-crimped harness kit)* | `25 m` | `20 m` | `10 m` | `$41.67` | `$33.33` | `$7.50` |
| **5. Fluidics, Pumps & Bottle Docks** | Cut `2× 178 mm` PTFE lances, assemble `2×` upright twist-lock dock heads (`HAX49-PP0` + `5 µm` disc + bung/wiper), mount `2× KPHM600` on TPU pads + `4× ARD4M4-E` + LLDPE boom lines + tip checks/boots | `25 m` | `20 m` | `15 m` | `$41.67` | `$33.33` | `$11.25` |
| **6. Compute, Optics, PCBAs & Scale Tray** | Depanel `companion-subpanel`, `1DFAUL` conformal coat, flash/lock `ATtiny202` UPDI, mount `CM4102000` + heatsink + microSD, RTV-seal Esslinger & `3143` windows + `VENT-PS1NBK`, route CSI ribbons, mount shutter/`D2F-01L`, solder/pot `TAL220B` & build `35 mm` tray | `35 m` | `35 m` | `25 m` | `$58.33` | `$58.33` | `$18.75` |
| **7. Final Close-Up & Mechanical Sweep** | Mount `Waveshare 1.47"` + `PV5S64011` + blue LED in front brow, close `upper`/`lower` (`4× M5×100`), verify `±110°` turret, `170/200/230` boom & `25°` tilt swap, fit `316L` grate | `15 m` | `15 m` | `10 m` | `$25.00` | `$25.00` | `$7.50` |
| **8. 7-Gate Automated Commissioning** | Flash ESP32-S3/display/CM4, verify `ATtiny202` `6.5 s` cutoff & `0.000 V` pogo short, 20 kHz PWM gravimetric pump cal (`≤±3%`), Gen-1/2 dock wipe check, ChArUco Cam 1/2 + ToF crosstalk + baffle check, `500 g` scale & 10-cycle pogo check, shutter `5V_CM4 = 0 V` + `0 B` ZDR | `25 m` | `25 m` | `25 m` | `$41.67` | `$41.67` | `$18.75` |
| **9. Finishing, QR Scan & Packing** | Dry air-purge, clean flutes/glass, mount & scan QR nameplate (`HTTPS://HOSM.US/C###`), capture 2 finish photos, pack `Uline S-4160` w/ foam, brick, cord, rinse bottle, spare boot & Lulu guide, weigh/label | `15 m` | `15 m` | `15 m` | `$25.00` | `$25.00` | `$11.25` |
| **TOTAL ATTENDED LABOR** | | **`210 m`** *(3 h 30 m)* | **`180 m`** *(3 h 00 m)* | **`130 m`** *(2 h 10 m)* | **`$350.00`** | **`$300.00`** | **`$97.50`** |

*(Individual stage dollar cells are displayed rounded to `$0.01`; grand totals are computed directly from exact total minutes: `210 / 60 × $100 = $350.00`, `180 / 60 × $100 = $300.00`, `130 / 60 × $45 = $97.50` — eliminating ±`$0.01` third-of-an-hour rounding drift.)*

---

### 3.2 Detailed Step-by-Step Operation Schedule (Including Silicone Casting & Post-Cure Amortization)

#### Stage 1 — Print Turns & Support Cleanup (`25 m` Q10 / `20 m` Q50 / `15 m` Q500)
| Sub-Operation | Run / Batch Amortization | Q10 | Q50 | Q500 |
|---|---|---:|---:|---:|
| Pull & reset Plates `P1–P5` (`5` single-unit plates: flex PEI, release, clean, verify AI monitors, respect 3-min Mark1/Mark2 stagger) | `3 m` turn × 5 plates (Q10); streamlined rack swap (Q50/Q500) | `15 m` | `12 m` | `9 m` |
| Pull & sort batched Plates `P6` (PETG, 5/plate) & `P7` (TPU, 5/plate) | `3 m` setup ÷ 5 units + `30 s`/unit sort | `2 m` | `2 m` | `1 m` |
| Strip `Tree Slim` supports & `5 mm` brims; inspect `164` vertical flutes, `Z_SEAM` drip skirt & baffle faces | Per unit | `8 m` | `6 m` | `5 m` |

#### Stage 2 — Cast BBDINO 40A Platinum Silicone, Demold & `4 h @ 200 °C` Post-Cure (`25 m` Q10 / `15 m` Q50 / `5 m` Q500)
Five molded silicone families per unit (`2× mouth-seal-bung`, `2× bay-coaster`, `3× nozzle-tip-boot` [1 installed + 2 spares], `1× 129.8 mL drip-basin`, `8× counter-feet` = `189.5 g` finished / `218 g` mixed). **The `5.0 h` room-temp cure and `4.0 h @ 200 °C` oven bake are unattended machine time (§2).**

| Sub-Operation | Batch Amortization (`Q10`: 2 mold sets/pour · `Q50`: 5 mold sets/pour · `Q500`: contract compression-molded) | Q10 | Q50 | Q500 |
|---|---|---:|---:|---:|
| Spray `Mann Ease Release 200`, inspect cavity acrylic seal, clamp 5 mold pairs | `6 m` batch prep + `2 m`/set (`Q10` ÷2 = `5 m`; `Q50` ÷5 = `3 m`) | `5 m` | `3 m` | `0 m` |
| Weigh `1A:1B` BBDINO 40A (`218 g/unit`), add `≤1.5%` black pigment, mix & vacuum-degas until collapse | `10 m` batch mix/degas (`Q10` ÷2 = `5 m`; `Q50` ÷5 = `2 m`) | `5 m` | `2 m` | `0 m` |
| Pour open cavities, seat cores, quick secondary degas & top-up, rack for `5.0 h` cure | `4 m` setup + `2 m`/set (`Q10`: `4 m`; `Q50`: `3 m`) | `4 m` | `3 m` | `0 m` |
| Demold all 16 silicone pieces, trim sprue/vent flash flush, cut/verify crisp cross-slit on `3× tip-slit-boot` & inspect wiper lips | Per unit handwork (doesn't shrink as fast as batch pours) | `6 m` | `4 m` | `0 m` |
| **Post-cure bake (`4.0 h @ 200 °C`) — load oven trays, verify probe temp `<210 °C`, unload & cool** | `4 m` batch load/unload (`Q10` ÷2 = `2 m`; `Q50` ÷4 = `1 m`) | `2 m` | `1 m` | `0 m` |
| Clean/maintain acrylic-sealed printed mold faces & wipe vacuum chamber *(Q500: incoming durometer/slit QC on contract-molded parts)* | `6 m` batch cleanup (`Q10` ÷2 = `3 m`; `Q50` ÷5 = `2 m`) | `3 m` | `2 m` | `5 m` |

#### Stage 3 — Heat-Set Inserts, Magnets, Hinge Pins & Steel Ballast (`20 m` Q10 / `15 m` Q50 / `10 m` Q500)
| Sub-Operation | Notes | Q10 | Q50 | Q500 |
|---|---|---:|---:|---:|
| Press `41×` heat-set inserts (`4× M1.4`, `4× M2`, `24× M3` [verify `4× M2.5` for CM4], `9× M5`) using FX-888D + T18 tips | `~14 s`/insert practiced (`labor.md` rate) + tip swap | `10 m` | `8 m` | `5 m` |
| Press/bond `12×` N52 magnets (polarity-checked w/ master gauge: 4× tray, 4× doors, 2× rail park, 2× Hall targets) + seat `2× Ø4×25 mm` hinge pins | Zero polarity flips allowed — tray & doors checked against master jig | `5 m` | `4 m` | `3 m` |
| Bolt `4.76 mm` SendCutSend A36 ballast plate (`5× M5×12 FHCS`) + press-fit `4×` cast silicone feet into `companion-lower` | Flush-check base flatness on granite surface plate | `5 m` | `3 m` | `2 m` |

#### Stage 4 — Bench Wire Harnesses & Pogo Soldering (`25 m` Q10 / `20 m` Q50 / `10 m` Q500)
| Sub-Operation | Notes | Q10 | Q50 | Q500 |
|---|---|---:|---:|---:|
| Make `J_PWR` (`16 AWG` soldered to `PJ-063AH` + heat shrink), `J_PUMPS` (`22 AWG 4P` XH + `4×` Faston spades) & `J_CM4_PWR/IO` | Continuity + polarity check before install | `10 m` | `8 m` | `3 m` |
| Make gooseneck looms (`J_DISP` `28 AWG 4P` + `Pololu 1903`, `J_OPT` `8P` + `J_FILL` `2P`) & `J_BTL/UI` (`J10` `5P` -> 3× `XHP-3` Hall + `J11` `7P` -> `PV5S64011` + `D2F-01L` + `CHANZON` blue LED + `Kingbright WP7113SYC` amber LED) | All 17 JST-XH housings (`2P/3P/4P/5P/7P/8P`) + `Pololu 1992/1903` crimped; Q500 uses pre-crimped harness kit | `10 m` | `8 m` | `4 m` |
| Solder `J_POGO` leads to Base recessed FEMALE `YYFKGCP` & Tray MALE `YYFKGCP`, heat-shrink tails, ring out all 4 pins | Fasten w/ `4× Kozelo M1.4×8` (`1.3 mm` Wiha driver) | `5 m` | `4 m` | `3 m` |

#### Stage 5 — Fluidics, Kamoer Pumps & Upright Tilt-Out Bottle Docks (`25 m` Q10 / `20 m` Q50 / `15 m` Q500)
| Sub-Operation | Notes | Q10 | Q50 | Q500 |
|---|---|---:|---:|---:|
| Cut & 45°-bevel `2× 178 mm` PTFE dip tubes; assemble `2×` upright `bottle-dock-head` units (bond dip tube, seat `HAX49-PP0` vent + `PTU501350` `5 µm` disc, snap in silicone bung/wiper & twist-lock collar) | Verify `90°` quarter-turn bayonet & magnetic rail park detent on both cradles | `10 m` | `8 m` | `6 m` |
| Mount `2× KPHM600` vertically on `1.5 mm` TPU pads (`8× M3×12`), replace factory barbs w/ `4× neoFit ARD4M4-E` + `1/4"` LLDPE clamp stubs & `4 mm` whips | Verify pump head clamp tightness & zero tube pinch | `10 m` | `8 m` | `6 m` |
| Thread `2× 390 mm` black `4 mm` LLDPE lines through `Ø18 mm` turret/boom clockspring, seat `2×` tip `HAX49-PP0` checks & snap on `2×` cross-slit tip boots | Verify `±110°` yaw sweep with zero kink (`R ≥ 30 mm`) | `5 m` | `4 m` | `3 m` |

#### Stage 6 — Compute, Cameras, Optics, PCBAs & Scale Tray (`35 m` Q10 / `35 m` Q50 / `25 m` Q500)
| Sub-Operation | Notes | Q10 | Q50 | Q500 |
|---|---|---:|---:|---:|
| Depanel `companion-subpanel` mouse bites, mask connectors/sensors, brush `1DFAUL` conformal coat (`mainboard`, `tray-scale`, `optics-ring`), flash & lock `ATtiny202` UPDI watchdog fuse | Verify `6.5 s` fuse lock before mounting | `8 m` | `8 m` | `5 m` |
| Assemble `CM4102000` + `CM4-HEATSINK` + pre-imaged `32 GB` microSD onto `CM4-IO-BASE-A`; mount `mainboard` + CM4 stack into rear chimney (`8× M3×8`) | Plug `J_CM4_PWR`, `J_CM4_IO`, `J_PUMPS`, `J_PWR` | `7 m` | `7 m` | `5 m` |
| RTV-bond `2×` Esslinger mineral glass windows, `3143` IR PMMA window & opal diffuser into canopy; seat `VENT-PS1NBK-N8001`; mount `2× SC1224` (`4× M2×6`), `optics-ring`, privacy shutter blade & `D2F-01L` switch; route `SC1128/SC1129` CSI ribbons through turret | Optical baffle cleanliness & shutter travel check (exposes `#FF9152` flag cleanly) | `12 m` | `12 m` | `9 m` |
| Terminate `TAL220B` 4-wire bridge into `companion-tray-scale` (`46.0 × 24.0 mm` PCB in `60 × 26 mm` dry bay; `J2` 4P XH plug or direct-solder), overcoat gauge w/ RTV, mount load cell (`2× M5×12 FHCS` + `2× M4×8 BHCS`), seat MALE pogo + `4×` cast feet + lift-out silicone basin | Verify `0.8 mm` overload-stop gap & free floating frame (zero binding) | `8 m` | `8 m` | `6 m` |

#### Stage 7 — Final Close-Up & Mechanical Sweep (`15 m` Q10 / `15 m` Q50 / `10 m` Q500)
| Sub-Operation | Notes | Q10 | Q50 | Q500 |
|---|---|---:|---:|---:|
| Seat `Waveshare 1.47"` on `1.0 mm` TPU gasket (`X = -35.0 mm`), install `PV5S64011` button (`X = +56.0 mm`), recessed blue `ON` LED (`X = -68.0 mm`) & external front-brow amber `Kingbright WP7113SYC` `CAM_EN` LED (`X = +32.0 mm`) wired to `J11.CAM_A/CAM_K`; plug `J4`–`J11` | Leave `J13` (`WDT_EN`) shunt **OPEN** until Stage 8 ESP32-S3 flashing completes | `7 m` | `7 m` | `5 m` |
| Lower `companion-upper` onto `companion-lower` (`6 mm` drip skirt), torque `4× M5×100` corner rods; mount bay doors on hinge pins; test `±110°` yaw, `170/200/230 mm` boom lock & `25°` tilt swap; drop in `316L` grate | Confirm flush `Z_SEAM = 136 mm` reveal & `181 mm` Yeti clearance | `8 m` | `8 m` | `5 m` |

#### Stage 8 — 7-Gate Automated Factory Commissioning (`25 m` Across All Volumes — Zero Quality Shortcuts)
All outputs archive automatically to `logs/<serial>/commissioning/`.

| Commissioning Gate | Attended Verification | Time |
|---|---|---:|
| **Gate 1 — Flash, Watchdog & Wet-Pogo Safety** | Connect `GSM60B12-P1J`; verify `5V_SYS/3V3_SYS`; flash release ESP32-S3 firmware via USB-C (`SW1+SW2`, **`J13` shunt OPEN**), then **seat `Sullins SPC02SYAN` shunt on `J13` (`WDT_EN`)** and verify `TPS3823` reset recovery, `ATtiny202` `5.0 MHz` `6.50 s` hard pump cutoff + `50 ms` boot-idle gate, and `0.000 V` Base FEMALE pogo rail + `TPS2553 /FAULT` recovery on deliberate short | `4 m` |
| **Gate 2 — Dual-Pump Gravimetric Calibration** | Flash release ESP32-S3 + 1.47" firmware; run automated distilled-water `20 kHz` PWM sweep (`2.30 mL/s` target, `≤±3%`), `35 ms` reverse pressure-relaxation zero-drip test & burn calibration constants to protected NVS | `6 m` |
| **Gate 3 — Dual-Gen Bottle Dock & Wiper Proof** | Test seat/unlock/vent/wipe with physical Gen-1 (`Ø70`) and Gen-2 rPET (`Ø65`) test bottles (`<0.05 mL` wipe residue, `1.5 s` air-clear on door open) | `3 m` |
| **Gate 4 — Dual-Cam ChArUco, ToF & Baffle Audit** | Capture ChArUco board on Cam 1 & Cam 2 (`2304×1296` HDR, verify sharpness `≥63.5 mm`), run ST `VL53L5CX` cover-glass crosstalk cal, verify upper baffle cutoff angles (`α ≥ 30° / 25°`) | `5 m` |
| **Gate 5 — Scale Tray & Pogo Repeatability** | Calibrate `NAU7802` w/ Class-F1 `500.0 g` weight; run 10× magnetic attach/detach cycles asserting `≤±0.5 g` repeatability and instant `0x2A` attach/detach detection | `4 m` |
| **Gate 6 — Privacy Shutter & `0 B` ZDR Proof** | Slide shutter closed → assert `5V_CM4 = 0.00 V`, amber `CAM_EN` LED OFF, offline button & scale still working; open → assert `CAM_EN` LED lights strictly during active stream & zero cloud object writes | `3 m` |

*(Gate 7 dry air-purge & nameplate scan execute at the start of Stage 9 right after the `2.0 h` unattended thermal soak.)*

#### Stage 9 — Finishing, QR Scan & Packing (`15 m` Across All Volumes)
| Sub-Operation | Notes | Q10 | Q50 | Q500 |
|---|---|---:|---:|---:|
| Run automated dry air-purge (zero liquid ships), wipe show flutes & glass w/ cleanroom wipe, bolt serialized rear QR nameplate (`4× M3×8`), scan QR (`HTTPS://HOSM.US/C###`) & capture 2 finish photos | Archive photos to `logs/<serial>/finish/` | `7 m` | `7 m` | `7 m` |
| Bag detached tray, `GSM60B12` brick + `Q348` cord, `RINSE` bottle, spare cross-slit tip boot & microfiber cloth; pack w/ Lulu Quick-Start Guide into `Uline S-4160` + EPE foam; weigh & print shipping label | Verify complete pack-list checklist before sealing carton | `8 m` | `8 m` | `8 m` |
