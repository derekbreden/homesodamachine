# Home Soda Machine Companion — Open-Book Unit Economics

**Model Authority:** Every figure in this dossier is computed and reconciled to `$0.01` (`Decimal`, `ROUND_HALF_UP`) by [`verify_economics.py`](verify_economics.py) (`EXIT 0`).  
**Primary Sources:**
- **Measured / Live-Verified Inputs:** Delivered BOM from [`companion/hardware/bom.md`](../hardware/bom.md) (Dec 12, 2026 live vendor/stock audit); H2C print hours and attended build minutes from [`companion/hardware/labor-and-machine-time.md`](../hardware/labor-and-machine-time.md); live 80-run multimodal inference costs and `0.0%` FPR safety proof from [`companion/sim/results/benchmark_report.md`](../sim/results/benchmark_report.md) (Dec 12, 2026).
- **Locked Policy & Model Assumptions:** Pricing tiers, non-BOM cash reserves, 3-Year Replacement Coverage actuarial accrual, and free offline boundary from [`companion/ARCHITECTURE.md`](../ARCHITECTURE.md) (§0, §6.3) and [`companion/DESIGN_DECISIONS.md`](../DESIGN_DECISIONS.md) (`DD-11`).

---

## Executive Summary — What the Numbers Prove

1. **Hardware Stands on Its Own Feet:** Even under December 2026 LPDDR4/NAND market pricing (**`$635.44`** Qty 10 / **`$495.46`** Qty 50 / **`$363.36`** Qty 500) and honest solo-shop attended labor (`3 h 30 m` / `$350.00` @ Qty 10; `3 h 00 m` / `$300.00` @ Qty 50; `2 h 10 m` / `$97.50` @ Qty 500), **Founder Edition (`$949` @ Qty 50)** is immediately cash-positive (**`+$333.22` / `+35.1%`**) and full-cost profitable (**`+$33.22` / `+3.5%`** after paying Derek's full `$100/hr` shop rate), and **Scale Standard (`$699` @ Qty 500)** delivers **`+$256.57` (`+36.7%`)** cash margin and **`+$159.07` (`+22.8%`)** full-cost profit with **zero injection-mold tooling assumed**.
2. **Immediate `-$16.86` Cost-Down Lever Ready Before Pilot POs:** Shifting `drip-tray-base`'s load-cell boss `5.0 mm` for Digi-Key **`Adafruit 4541`** (`-$12.86` @ Qty 10 / `-$11.25` @ Qty 50) plus checking out `companion-mainboard` and `companion-subpanel` in **one combined JLCPCB cart (`-$4.00` @ Qty 10)** lowers delivered BOM to **`$618.58` / `$484.21` / `$363.36`**, lifting Founder Edition full profit to **`+$44.47` (`+4.7%`)** and flipping Ring 1 Beta cash-positive (**`+$11.90` / `+1.6%`** after incremental Stripe fee) at `$749`.
3. **Breakthrough Live Phase 6A Inference Finding:** Across **80 real live multimodal runs** on December 12, 2026 (`60` Gemini + `20` OpenAI, `0` cloud errors, **`0.0%` FPR (`0 / 28`)** across every safety trap and novel opaque tumbler), actual measured cloud AI inference costs are dramatically below our conservative `$0.01850/pour` 2027 planning budget:
   - **Live Measured Gemini 2026 (`$0.00312/pour`):** **`$0.56/mo`** @ `180 pours/mo` → **`+$10.76/mo` net profit (`71.7%` gross margin)** on `$15/mo` Magic (`+$9.96/mo` / `66.4%` even at `400 pours/mo`!).
   - **Live Measured OpenAI 2026/27 (`$0.01402/pour` 2027-proj; `$0.00991/pour` 2026-pub):** **`$2.52/mo`** @ `180 pours/mo` → **`+$8.80/mo` net profit (`58.7%` gross margin)** (`+$9.54/mo` / `63.6%` at 2026 published rates).
   - Both live providers validate Derek's core subscription thesis on Day 1: keep the customer price static at **`$15/mo`** (`$150/yr` annual, Founder 3-Year Price Lock), route to continuously improving frontier models server-side, and let token economics expand margin organically.
4. **Customers Stay Net Cash-Ahead vs. Cans from Day One:** At Target's `$0.70/can` (`$8.39` 12-pack), a 2-drinker household pouring 6 glasses/day (`180/mo` = `$126.00/mo` in cans) pays `$59.93` concentrate + `$5.20` CO₂ + `$15.00` Magic = **`$80.13/mo`**, saving **`$45.87/mo` (`$550.44/yr`)** — or **`$48.37/mo` (`$580.44/yr`)** on `$150/yr` annual Magic. Even a solo 3-can/day drinker (`90/mo`) saves **`$15.44/mo` (`$185.28/yr`)** after paying for Magic.

---

## 1. Delivered Hardware BOM & Immediate Cost-Down Lever

All seven BOM subtotals come verbatim from [`companion/hardware/bom.md`](../hardware/bom.md) (live-verified stock and pricing, Dec 12, 2026) and sum to `$0.00` variance in `verify_economics.py`. Qty 10 includes `7.25%` Nebraska sales tax and small-lot inbound shipping; Qty 50 assumes a production resale certificate (`0%` input tax) and distributor quantity breaks; Qty 500 uses OEM tray pricing while remaining 100% 3D-printed on Bambu Lab H2C printers.

| BOM Section / Cost-Down Lever | Qty 10 (Ring 1) | Qty 50 (FE / Early Std) | Qty 500 (Scale Std) | Primary Cost Drivers |
|---|---:|---:|---:|---|
| 1. Fluidics & Bottle Docks | `$105.29` | `$80.54` | `$53.11` | `2× KPHM600` (`$84.98 / $64 / $41`), `4× Ark-Plas HAX49-PP0`, PTFE lances, `RINSE` bottle |
| 2. Compute, Cameras & Optics | `$210.00` | `$185.49` | `$157.75` | `CM4102000` (`$67.03` live Dec 2026), `CM4-IO-BASE-A`, `SanDisk HE 32 GB`, `2× SC1224` IMX708 |
| 3. Custom PCBAs (2 JLCPCB Orders) | `$91.50` | `$49.50` | `$28.50` | 4L ENIG+POFV `companion-mainboard` (12 THT) + 2L Economic `companion-subpanel` (6 boards/panel) |
| 4. Scale Tray, Pogo & UI Controls | `$40.50` | `$33.98` | `$18.21` | `TAL220B` 5 kg load cell (`$17.10`), `YYFKGCP` 4P pogo, `PV5S64011`, `D2F-01L`, `WP7113SYC` amber LED |
| 5. Display & Class-II Power | `$54.77` | `$47.41` | `$37.87` | `Waveshare 1.47"` touch (`$25.73`), `Mean Well GSM60B12-P1J` Class-II 2×MOPP brick, `PJ-063AH` |
| 6. Printed Parts, Metals, Silicone & Fasteners | `$105.47` | `$82.54` | `$58.62` | `1.51 kg` PET-GF15 + `0.15 kg` FDA PETG, `4.76 mm` A36 ballast, `316L` grate, `218 g` BBDINO 40A silicone, `9× M5` inserts + 17 JST-XH harnesses |
| 7. Packaging, Quick-Start Print & Consumables | `$27.91` | `$16.00` | `$9.30` | Lulu 9×7 Quick-Start Guide, Uline `S-4160` carton + EPE foam, `1DFAUL` conformal coat, RTV |
| **LIVE VERIFIED DELIVERED BOM** | **`$635.44`** | **`$495.46`** | **`$363.36`** | **Synced to `bom.md` & `ARCHITECTURE.md` §6.3 (`$0.00` variance)** |
| *Lever A: `Adafruit 4541` Load Cell (5 mm boss shift)* | *`-$12.86`* | *`-$11.25`* | *`$0.00`* | Digi-Key `1528-4541-ND` (`$3.95`, 75 mm) replacing SparkFun `TAL220B` (`$15.50`, 80 mm) |
| *Lever B: Combined Single-Cart JLCPCB Checkout* | *`-$4.00`* | *`$0.00`* | *`$0.00`* | Consolidating `mainboard` + `subpanel` eliminates duplicate FedEx DDP disbursement fee |
| **COST-DOWN DELIVERED BOM** | **`$618.58`** | **`$484.21`** | **`$363.36`** | **Total immediate reduction: `-$16.86` (Q10) / `-$11.25` (Q50)** |

---

## 2. Solo-Shop Production Capacity & Attended Labor

From [`companion/hardware/labor-and-machine-time.md`](../hardware/labor-and-machine-time.md), Companion eliminates all five slow flagship fabrication bottlenecks (316L NPT tapping, handheld laser welding, 180 PSI hydro testing, R-600a brazing/charging, and PU foam pouring), lifting solo-shop capacity by **`3.6×`** on the exact same two Bambu Lab H2C printers:

| Production Metric | Qty 10 (Ring 1) | Qty 50 (FE / Early Std) | Qty 500 (Scale Std) | Flagship HSM Reference |
|---|---:|---:|---:|---:|
| Total Filament / Unit (`1,510 g` PET-GF15 + `150 g` FDA PETG + `30 g` TPU) | `1,690 g` | `1,690 g` | `1,690 g` | `6,512 g` (`3.9×`) |
| H2C Printer-Hours / Unit (`P1–P7`, 35 printed parts) | **`53.4 h`** | **`53.4 h`** | **`53.4 h`** | `192.9 h` (`3.6×`) |
| Wall-Clock Print Time (2× H2C Steady-State) | **`26.7 h`** | **`26.7 h`** | **`26.7 h`** | `96.4 h` |
| Annual Unit Ceiling — **2× H2C @ 65% Duty** *(100%)* | **`213 / yr`** *(328)* | **`213 / yr`** *(328)* | **`213 / yr`** *(328)* | `59 / yr` |
| Annual Unit Ceiling — **3× H2C @ 65% Duty** | **`320 / yr`** | **`320 / yr`** | **`320 / yr`** | `89 / yr` |
| Attended Shop Labor (Incl. BBDINO Silicone Casting & 7-Gate Commissioning) | **`210 min`** (`3 h 30 m`) | **`180 min`** (`3 h 00 m`) | **`130 min`** (`2 h 10 m`) | `717 min` (`11 h 57 m`) |
| Labor Hourly Rate & Imputed Cost / Unit | `$100/h` → **`$350.00`** | `$100/h` → **`$300.00`** | `$45/h` → **`$97.50`** | `$100/h` → `$1,195.00` |

*(Unattended cures — `5.0 h` BBDINO 40A demold cure, `4.0 h @ 200 °C` post-cure bake, overnight `1DFAUL` conformal cure, and `2.0 h` burn-in soak — run in parallel and are never double-counted as labor.)*

---

## 3. Hardware Unit Economics & Payback Across All Four Tiers

### 3.1 Live Dec 2026 Verified BOM (`$635.44 / $495.46 / $363.36`)

Non-BOM Cash COGS includes every cash outflow required to deliver and stand behind the unit: outbound UPS/FedEx + DOA allowance (`$49 / $45 / $37`), a **`7%` 30-day D2C return/refurb reserve** (`$25 / $25 / $14`), **Stripe card processing (`2.9% + $0.30`)**, and a conservative **`$7.50/mo` bundled Magic fulfillment reserve** (`$22.50` for 3 months on Ring 1 & Founder; `$7.50` for 1 month on Standard).

| Tier | Retail Price | Live BOM | Non-BOM Cash | **Cash COGS** | **Cash Margin (`$` / `%`)** | Shop Labor | **Full COGS** | **Full Profit (`$` / `%`)** |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| **Ring 1 Beta (`C001–C010`, Qty 10)** | **`$699.00`** | `$635.44` | `$117.07` | `$752.51` | `-$53.51` (`-7.7%`) | `$350.00` | `$1,102.51` | `-$403.51` (`-57.7%`) |
| **Founder Edition (`C011–C060`, Qty 50)** | **`$949.00`** | `$495.46` | `$120.32` | `$615.78` | **`+$333.22` (`+35.1%`)** | `$300.00` | `$915.78` | **`+$33.22` (`+3.5%`)** |
| **Early Standard (`C061–C200`, Qty 50)** | **`$749.00`** | `$495.46` | `$99.52` | `$594.98` | **`+$154.02` (`+20.6%`)** | `$300.00` | `$894.98` | `-$145.98` (`-19.5%`) |
| **Scale Standard (`C201+`, Qty 500)** | **`$699.00`** | `$363.36` | `$79.07` | `$442.43` | **`+$256.57` (`+36.7%`)** | `$97.50` | `$539.93` | **`+$159.07` (`+22.8%`)** |

#### Non-BOM Cash Breakdown & Subscription Payback Month (`180 pours/mo` @ `$15/mo` Stripe)

Paid billing begins after the bundled Magic months conclude (Month 4 for Ring 1 / Founder; Month 2 for Standard). Payback month counts from customer delivery (`Day 0` = profitable before subscription billing even starts):

| Tier | Ship/DOA | 7% Return | Stripe HW | Bundled Magic | Non-BOM Sum | Cash Payback (Gemini) | Full Payback (Gemini `$10.76/m`) | Full Payback (OpenAI `$8.80/m`) | Full Payback (2027 Budget `$7.99/m`) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| **Ring 1 Beta (`C001–C010`)** | `$49.00` | `$25.00` | `$20.57` | `$22.50` *(3 mo)* | `$117.07` | **Month 8** | Month 41 | Month 49 | Month 54 |
| **Founder Edition (`C011–C060`)** | `$45.00` | `$25.00` | `$27.82` | `$22.50` *(3 mo)* | `$120.32` | **Day 0** | **Day 0** | **Day 0** | **Day 0** |
| **Early Standard (`C061–C200`)** | `$45.00` | `$25.00` | `$22.02` | `$7.50` *(1 mo)* | `$99.52` | **Day 0** | **Month 15** | **Month 18** | **Month 20** |
| **Scale Standard (`C201+`)** | `$37.00` | `$14.00` | `$20.57` | `$7.50` *(1 mo)* | `$79.07` | **Day 0** | **Day 0** | **Day 0** | **Day 0** |

> **Audit Reconciliation Note (`Early Standard` Payback & Bundled Magic Upside):**
> - Under the live Dec 2026 `$495.46` BOM (`-$145.98` imputed labor gap after `+$154.02` Day-0 cash margin), Early Standard full-cost payback is **Month 15** on Live Gemini, **Month 18** on Live OpenAI, and **Month 20** on the Conservative 2027 Budget — returning to **Month 14** on Live Gemini once the `-$11.25` `Adafruit 4541` boss shift is applied (Table 3.2).
> - Because the non-Stripe fulfillment cost of a bundled Magic month under Live Gemini (`$0.44` infra + `$1.00` support + `$1.40` coverage + `$0.56` AI = **`$3.40/mo`**) is `$4.10/mo` below the conservative `$7.50/mo` bundled reserve, actual cash margins on live Gemini are **`+$12.30` higher** on 3-month bundles (narrowing Ring 1's true cash gap to `-$41.21` at `$699` on base BOM, or `-$24.35` with cost-down levers).

### 3.2 Immediate Cost-Down Lever Sensitivity (`Adafruit 4541` + Single-Cart JLCPCB)

Applying Lever A (`-$12.86` Q10 / `-$11.25` Q50) and Lever B (`-$4.00` Q10) before placing pilot POs:

| Tier (Cost-Down BOM) | Retail Price | CD BOM | Cash COGS | **Cash Margin (`$` / `%`)** | Full COGS | **Full Profit (`$` / `%`)** | Full Payback (Gemini) | Full Payback (2027) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| **Ring 1 Beta (`$699`, Qty 10)** | `$699.00` | `$618.58` | `$735.65` | `-$36.65` (`-5.2%`) | `$1,085.65` | `-$386.65` (`-55.3%`) | Month 39 | Month 52 |
| **Ring 1 Beta (`$749` Alt, Qty 10)** | `$749.00` | `$618.58` | `$737.10` | **`+$11.90` (`+1.6%`)** | `$1,087.10` | `-$338.10` (`-45.1%`) | Month 35 | Month 46 |
| **Founder Edition (`$949`, Qty 50)** | `$949.00` | `$484.21` | `$604.53` | **`+$344.47` (`+36.3%`)** | `$904.53` | **`+$44.47` (`+4.7%`)** | **Day 0** | **Day 0** |
| **Early Standard (`$749`, Qty 50)** | `$749.00` | `$484.21` | `$583.73` | **`+$165.27` (`+22.1%`)** | `$883.73` | `-$134.73` (`-18.0%`) | **Month 14** | **Month 18** |
| **Scale Standard (`$699`, Qty 500)** | `$699.00` | `$363.36` | `$442.43` | **`+$256.57` (`+36.7%`)** | `$539.93` | **`+$159.07` (`+22.8%`)** | **Day 0** | **Day 0** |

*(Note on Ring 1 `$749` Alt: raising retail by `+$50.00` incurs `+$1.45` in incremental Stripe processing [`2.9% × $50`], yielding `+$11.90` exact cash margin. Ring 1 Beta is strictly a 10-unit field-learning lot — total cash outlay across all 10 units at `$699` is only `$535.10` on base BOM or `$366.50` with the cost-down lever.)*

---

## 4. Magic Subscription Economics — Live Phase 6A Receipts vs. Conservative Budgets

### 4.1 The Phase 6A Live Multimodal Breakthrough

On December 12, 2026, our dual-provider production router ran **80 live multimodal vision evaluations** against photorealistic Modal Blender 5.1.2 Cycles dual-camera renders across all 20 scenarios (`S01–S20`, including `50 mm` Diet Cola foam heads, hand-held sink glasses, `15 lux` dim kitchens, `4200 lux` glare, clear-glass `940 nm` ToF dropouts, enrolled Navy Yeti, novel terracotta tumbler, and 6 hard non-drinkware traps — [`benchmark_report.md`](../sim/results/benchmark_report.md)):

- **Zero Safety Violations Across Both Providers:** **`0.0%` FPR (`0 / 28`)** — `0 / 21` on Gemini (`60` runs, `3` stochastic repeats × `20` scenarios) and `0 / 7` on OpenAI (`20` runs).
- **Live Measured Gemini Cost (`gemini-3.5-flash-lite` Fast + `gemini-3.1-flash-lite` 512-think Frontier @ 35% escalation):** **`$0.00312 / positive pour`** (identical on 2026 published and 2027 projected rates; `$0.00286 / run` including traps) — **`5.9×` cheaper** than our conservative `$0.01850/pour` 2027 planning budget and **`6.4×` below** the `$0.020/pour` Gate 4 ceiling!
- **Live Measured OpenAI Cost (`gpt-5.4-mini` Fast + `gpt-5.4` Frontier @ 45% escalation, `20 / 20` pass, `0.12%` Mode C clear MAPE):** **`$0.00991 / positive pour`** at Dec 2026 published rates and **`$0.01402 / positive pour`** under 2027 projected rates — **`24%` cheaper** than our conservative `$0.01850/pour` planning budget even while routing 45% of benchmark scenarios to full flagship `gpt-5.4`!

This proves with live API receipts — not spreadsheets — that a **static `$15/mo` subscription** generates SaaS-grade margins (`58.7%–71.7%` at 180 pours/mo) today while preserving massive headroom to upgrade models automatically across 2027–2030.

### 4.2 Monthly Magic (`$15.00/mo`) — Stripe Web Checkout (`homesodamachine.com`)

Recurring cost stack per active subscriber-month:
- **Stripe Billing (Web Checkout):** `3.6% + $0.30` (`2.9%` card + `0.7%` Billing) = **`$0.84/mo`**.
- **0 B ZDR Cloud Relay, Telemetry & Push:** **`$0.35 + $0.0005/pour`** (`$0.40` @ 100p · **`$0.44`** @ 180p · `$0.50` @ 300p · `$0.55` @ 400p — zero R2/S3 image storage!).
- **Fleet Support & Quality Monitoring:** **`$1.00/mo`**.
- **3-Year Full Replacement Coverage Reserve:** **`$1.40/mo`** (Section 5).
- **Dual-Cam Multimodal AI Inference:** `cost_per_pour × pours/mo` (rounded to `$0.01`).

| Inference Regime *(Measured vs. Modeled)* | AI Cost @ 180p | 100 Pours/Mo (Net / GM%) | **180 Pours/Mo Baseline** (Net / GM%) | 300 Pours/Mo Heavy (Net / GM%) | 400 Pours/Mo Extreme (Net / GM%) |
|---|---:|---:|---:|---:|---:|
| **Live Measured Gemini 2026 (`$0.00312/p`)** *(Measured)* | **`$0.56`** | `+$11.05` (`73.7%`) | **`+$10.76` (`71.7%`)** | `+$10.32` (`68.8%`) | **`+$9.96` (`66.4%`)** |
| **Live Measured OpenAI 2026/27 (`$0.01402/p`)** *(Measured, 2027 rate)* | **`$2.52`** | `+$9.96` (`66.4%`) | **`+$8.80` (`58.7%`)** | `+$7.05` (`47.0%`) | **`+$5.60` (`37.3%`)** |
| **Conservative 2027 Budget (`$0.01850/p`)** *(Model Baseline)* | `$3.33` | `+$9.51` (`63.4%`) | **`+$7.99` (`53.3%`)** | `+$5.71` (`38.1%`) | **`+$3.81` (`25.4%`)** |
| **Frontier Stress (`$0.03000/p`)** *(Model Stress)* | `$5.40` | `+$8.36` (`55.7%`) | **`+$5.92` (`39.5%`)** | `+$2.26` (`15.1%`) | `-$0.79` (`-5.3%`, P99 tail) |
| *Live Measured OpenAI 2026 Pub (`$0.00991/p`, Ref)* | *`$1.78`* | *`+$10.37` (`69.1%`)* | ***`+$9.54` (`63.6%`)*** | *`+$8.29` (`55.3%`)* | *`+$7.25` (`48.3%`)* |
| *2028 Mature Optimization (`$0.00850/p`, `ARCHITECTURE.md` Ref)* | *`$1.53`* | *`+$10.51` (`70.1%`)* | ***`+$9.79` (`65.3%`)*** | *`+$8.71` (`58.1%`)* | *`+$7.81` (`52.1%`)* |

#### Exact Monthly Cost Stack at 180 Pours/Mo (`$15.00/mo` Stripe Web Checkout)

| Regime | Revenue | Stripe Fee | 0 B Infra | Support | 3-Yr Coverage | AI (180p) | **Total Cost** | **Net Profit** | **Gross Margin** |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| **Live Measured Gemini 2026** | `$15.00` | `$0.84` | `$0.44` | `$1.00` | `$1.40` | **`$0.56`** | **`$4.24`** | **`+$10.76`** | **`71.7%`** |
| **Live Measured OpenAI 2026/27** | `$15.00` | `$0.84` | `$0.44` | `$1.00` | `$1.40` | **`$2.52`** | **`$6.20`** | **`+$8.80`** | **`58.7%`** |
| **Conservative 2027 Budget** | `$15.00` | `$0.84` | `$0.44` | `$1.00` | `$1.40` | `$3.33` | `$7.01` | `+$7.99` | `53.3%` |
| **Frontier Stress** | `$15.00` | `$0.84` | `$0.44` | `$1.00` | `$1.40` | `$5.40` | `$9.08` | `+$5.92` | `39.5%` |

### 4.3 Annual Magic (`$150.00/yr` = `$12.50/mo` Effective, Two Months Free)

Annual billing cuts Stripe fees from `$0.84/mo` to **`$0.48/mo`** (`($150 × 3.6% + $0.30) ÷ 12`), reduces churn, and pulls `$150` cash forward while staying strongly profitable across all realistic usage bands:

| Inference Regime | Stripe Fee/Mo | 100 Pours/Mo (Net / GM%) | **180 Pours/Mo Baseline** (Net / GM%) | 300 Pours/Mo Heavy (Net / GM%) | 400 Pours/Mo Extreme (Net / GM%) |
|---|---:|---:|---:|---:|---:|
| **Live Measured Gemini 2026 (`$0.00312/p`)** | `$0.48` | `+$8.91` (`71.3%`) | **`+$8.62` (`69.0%`)** | `+$8.18` (`65.4%`) | **`+$7.82` (`62.6%`)** |
| **Live Measured OpenAI 2026/27 (`$0.01402/p`)** | `$0.48` | `+$7.82` (`62.6%`) | **`+$6.66` (`53.3%`)** | `+$4.91` (`39.3%`) | **`+$3.46` (`27.7%`)** |
| **Conservative 2027 Budget (`$0.01850/p`)** | `$0.48` | `+$7.37` (`59.0%`) | **`+$5.85` (`46.8%`)** | `+$3.57` (`28.6%`) | **`+$1.67` (`13.4%`)** |
| **Frontier Stress (`$0.03000/p`)** | `$0.48` | `+$6.22` (`49.8%`) | **`+$3.78` (`30.2%`)** | `+$0.12` (`1.0%`) | `-$2.93` (`-23.4%`) |

### 4.4 Payment Rail Sensitivity — Apple Small Business Program (`15%` IAP) & Guideline 3.1.3(f)

Per `DD-11`, the iOS app strictly complies with **App Store Guideline 3.1.3(f)** (pure hardware companion: `Settings → Magic Plan` shows read-only plan status and coverage dates only — **zero in-app Stripe links, checkout buttons, or pricing tables**). Customers activate Magic on `homesodamachine.com/companion/activate` via the physical Quick-Start QR card during hardware unboxing/checkout, saving **`$1.41/sub/mo`** (`$16.92/yr`) vs. Apple's 15% Small Business Program IAP (`$2.25/mo` vs. `$0.84/mo` Stripe on `$15/mo`).

Even in the fallback case where Apple IAP (`15%` SBP) is offered optionally in-app, Magic remains solidly profitable across every measured and budgeted regime up to `400 pours/mo`:

| Plan & Inference Regime (Apple SBP 15% IAP) | IAP Fee/Mo | Delta vs. Stripe | 100 Pours/Mo | **180 Pours/Mo Baseline** | 300 Pours/Mo | 400 Pours/Mo |
|---|---:|---:|---:|---:|---:|---:|
| `$15/mo` Apple 15% · **Live Measured Gemini** | `$2.25` | `-$1.41` | `+$9.64` (`64.3%`) | **`+$9.35` (`62.3%`)** | `+$8.91` (`59.4%`) | `+$8.55` (`57.0%`) |
| `$15/mo` Apple 15% · **Live Measured OpenAI** | `$2.25` | `-$1.41` | `+$8.55` (`57.0%`) | **`+$7.39` (`49.3%`)** | `+$5.64` (`37.6%`) | `+$4.19` (`27.9%`) |
| `$15/mo` Apple 15% · **Conservative 2027 Budget** | `$2.25` | `-$1.41` | `+$8.10` (`54.0%`) | **`+$6.58` (`43.9%`)** | `+$4.30` (`28.7%`) | `+$2.40` (`16.0%`) |
| `$15/mo` Apple 15% · **Frontier Stress** | `$2.25` | `-$1.41` | `+$6.95` (`46.3%`) | **`+$4.51` (`30.1%`)** | `+$0.85` (`5.7%`) | `-$2.20` (`-14.7%`) |
| `$150/yr` Apple 15% · **Live Measured Gemini** | `$1.88` | `-$1.40` | `+$7.51` (`60.1%`) | **`+$7.22` (`57.8%`)** | `+$6.78` (`54.2%`) | `+$6.42` (`51.4%`) |
| `$150/yr` Apple 15% · **Live Measured OpenAI** | `$1.88` | `-$1.40` | `+$6.42` (`51.4%`) | **`+$5.26` (`42.1%`)** | `+$3.51` (`28.1%`) | `+$2.06` (`16.5%`) |
| `$150/yr` Apple 15% · **Conservative 2027 Budget** | `$1.88` | `-$1.40` | `+$5.97` (`47.8%`) | **`+$4.45` (`35.6%`)** | `+$2.17` (`17.4%`) | `+$0.27` (`2.2%`) |
| `$150/yr` Apple 15% · **Frontier Stress** | `$1.88` | `-$1.40` | `+$4.82` (`38.6%`) | **`+$2.38` (`19.0%`)** | `-$1.28` (`-10.2%`) | `-$4.33` (`-34.6%`) |

---

## 5. Hardware Coverage Reserve (`$1.40/mo`) & Fair Free-vs.-Magic Boundary

### 5.1 Why `DD-11` Replaced "10-Year Unlimited Free Swap" & "Price-Locked Forever"

Per [`DESIGN_DECISIONS.md`](../DESIGN_DECISIONS.md) (`DD-11`), a solo-built hardware business cannot carry uncapped Year-4–10 brushed-motor wearout liability or legally irreversible forever price locks inside a `$15/mo` subscription:

| Coverage Policy | Annual Incidence | Unit Cost Basis | Annual Cost | Monthly Reserve | Operational & Risk Boundary |
|---|---:|---:|---:|---:|---|
| **Locked: 3-Year Replacement Coverage (Active Magic)** | **`5.25%/yr`** *(4% Y1 · 5.25% Y2 · 6.5% Y3)* | `$320.00` *(labor-incl. swap)* | `$16.80/yr` | **`$1.40/mo`** | Fully funded inside `$15/mo`; zero customer disassembly ever |
| **Years 4–10 Active Subscriber Factory Swap** | On demand | **`$129.00` customer fee** | `~$145.00` refurb COGS* | Self-funding | *Reuses PET-GF chassis/CM4/optics; refreshes Kamoer pumps + silicone |
| **Non-Subscriber (Offline Forever)** | 2-yr defect | **`$149.00` Yr 3+ swap** | Covered in DOA reserve | `$0.00/mo` | Standard 2-year manufacturing defect warranty + flat-rate exchange |
| *Rejected R1: Uncapped 10-Yr Free Swap* | *`12.00%/yr`* | *`$320.00`* | *`$38.40/yr`* | *`$3.20/mo`* | *Retired: caused Year-5 solo-shop swap backlog & negative 400p stress* |

**Founder Price Lock Term:** Founder Edition units (`C011–C060`) receive a **Founder 3-Year Price Lock (`$15/mo` / `$150/yr`)** while continuously active — clear, honored without caveats, and bounded against decade-long macro inflation.

### 5.2 The Integrity Line — Free Offline Forever (`$0/mo`) vs. Magic (`$15/mo`)

We never brick customer-owned hardware and never paywall local load-cell arithmetic (`DD-11`):

| Capability | Free Offline Forever (`$0/mo`) | Magic (`$15/mo` or `$150/yr`) |
|---|---|---|
| Physical front tactile button (`PV5S64011`): tap cycles `Flavor A · Plain Water · Flavor B`; hold dispenses (`2.30 mL/s`) | **Included forever** *(even w/ Privacy Shutter closed!)* | Included |
| Local BLE / LAN iOS app: flavor portraits, ratio trim, bottle tracking, Prime, `6 s` Cup Rinse, camera preview | **Included forever** | Included |
| **Mode B-Basic: Countertop Scale Auto-Dose (`grams × 1/19` on attached `35 mm` scale tray)** | **Included forever** | Enhanced with vision + cup/ice intelligence |
| **Mode A: Hands-Free Sink-Side Vision Co-Dispense** beside Lillium, Brio, Grohe, Quooker, or Zip taps | — | **Core Magic** |
| **Mode C: Pre-Filled Glass Magic** (ice-void estimation, foam immunity, enrolled Yeti/tumbler memory, `0.0%` FPR safety traps) | — | **Core Magic** |
| **Continuous Server-Side Frontier AI Upgrades** (2026 → 2030 vision models, zero device swap) | — | **Core Magic** |
| **Hardware Coverage** | 2-yr defect warranty + `$149` factory swap | **3-Year Full Replacement Coverage + `$129` Years 4–10 swap** |

---

## 6. Customer Savings vs. Cans & Hardware Payback

Anchored to [`marketing/target-market.md`](../../marketing/target-market.md) (`$8.39` per Target 12-pack = **`$0.70/can`**; PepsiCo 440 mL concentrate **`$7.99`** for `24` servings = `$0.3329/glass`; 5 lb CO₂ refill `~$25` across `~865` servings = `$5.20/mo` @ 180 pours):

| Household Drinking Load | Retail Cans Spend | Concentrate | CO₂ | Total w/ `$15` Magic | **Net Savings (`$15/mo`)** | **Net Savings (`$150/yr`)** | **Savings Offline (`$0/mo`)** |
|---|---:|---:|---:|---:|---:|---:|---:|
| **Solo Drinker — 3/day (`90/mo`)** | `$63.00/mo` (`$756.00/yr`) | `$29.96` | `$2.60` | `$47.56/mo` | **`+$15.44/mo` (`+$185.28/yr`)** | **`+$17.94/mo` (`+$215.28/yr`)** | `+$30.44/mo` |
| **2-Drinker Household — 6/day (`180/mo`)** | `$126.00/mo` (`$1,512.00/yr`) | `$59.93` | `$5.20` | `$80.13/mo` | **`+$45.87/mo` (`+$550.44/yr`)** | **`+$48.37/mo` (`+$580.44/yr`)** | `+$60.87/mo` |

#### Customer Hardware Payback vs. Cans (6/Day Household)

| Customer Purchase Path | Upfront Outlay | Payback w/ `$15/mo` Magic (`$45.87/mo`) | Payback w/ `$150/yr` Magic (`$48.37/mo`) |
|---|---:|---:|---:|
| Existing Sparkling Tap + Companion **Scale Standard (`$699`)** | `$699.00` | **`15.2 mo` (`1.3 yr`)** | **`14.5 mo` (`1.2 yr`)** |
| Existing Sparkling Tap + Companion **Early Standard (`$749`)** | `$749.00` | **`16.3 mo` (`1.4 yr`)** | **`15.5 mo` (`1.3 yr`)** |
| Existing Sparkling Tap + Companion **Founder Edition (`$949`)** | `$949.00` | **`20.7 mo` (`1.7 yr`)** | **`19.6 mo` (`1.6 yr`)** |
| **"Skip the `$7,500` Box" Turnkey:** Lillium (`$1,129`) + 5 lb CO₂ (`$120`) + **Scale Std (`$699`)** | **`$1,948.00`** | **`42.5 mo` (`3.5 yr`)** | **`40.3 mo` (`3.4 yr`)** |
| **"Skip the `$7,500` Box" Turnkey:** Lillium (`$1,129`) + 5 lb CO₂ (`$120`) + **Early Std (`$749`)** | **`$1,998.00`** | **`43.6 mo` (`3.6 yr`)** | **`41.3 mo` (`3.4 yr`)** |
| **"Skip the `$7,500` Box" Turnkey:** Lillium (`$1,129`) + 5 lb CO₂ (`$120`) + **Founder (`$949`)** | **`$2,198.00`** | **`47.9 mo` (`4.0 yr`)** | **`45.4 mo` (`3.8 yr`)** |

---

## 7. 3-Year Unit LTV & Solo-Founder Independence Milestone

### 7.1 Conservative 3-Year Net LTV per Unit (`95%` Yr 1 / `85%` Yr 2 / `75%` Yr 3 Retention, `180 pours/mo`)

Includes Day-0 **full-cost hardware profit** (after `$350 / $300 / $97.50` labor) plus expected paid Magic gross profit over 36 months (`27.75` expected paid months after 3 bundled months; `29.65` after 1 bundled month):

| Hardware Tier (Live Verified BOM) | Day-0 Full Profit | 3-Yr LTV (Live Gemini) | 3-Yr LTV (Live OpenAI) | 3-Yr LTV (2027 Budget) | 3-Yr LTV (Frontier Stress) |
|---|---:|---:|---:|---:|---:|
| **Ring 1 Beta (`$699`, Qty 10 R&D lot)** | `-$403.51` | `-$104.92` | `-$159.31` | `-$181.79` | `-$239.23` |
| **Founder Edition (`$949`, Qty 50)** | **`+$33.22`** | **`+$331.81`** | **`+$277.42`** | **`+$254.94`** | **`+$197.50`** |
| **Early Standard (`$749`, Qty 50)** | `-$145.98` | **`+$173.05`** | **`+$114.94`** | **`+$90.92`** | **`+$29.55`** |
| **Scale Standard (`$699`, Qty 500)** | **`+$159.07`** | **`+$478.10`** | **`+$419.99`** | **`+$395.97`** | **`+$334.60`** |

### 7.2 Breaking the 2-Printer Income Ceiling (`$150,000/yr` Recurring Gross Profit)

Per [`marketing/target-market.md`](../../marketing/target-market.md), the "great outcome" is reaching enough recurring margin to match Derek's `~$150,000/yr` day-job income without anxiety. Hardware sales alone are capped by Bambu H2C printer hours (`59/yr` flagship; `213/yr` Companion on 2× H2C; `320/yr` on 3× H2C). Recurring Magic gross profit decouples income from monthly shop hours:

| Inference Regime (`180 pours/mo`, `$15/mo` Stripe) | Net GP / Sub / Mo | Net GP / Sub / Yr | Active Subs for `$150K/yr` GP | Monthly Recurring Revenue | Annual Recurring Revenue |
|---|---:|---:|---:|---:|---:|
| **Live Measured Gemini 2026 (`$0.00312/p`)** | **`$10.76`** | **`$129.12`** | **`1,162 subs`** | `$17,430.00` | `$209,160.00` |
| **Live Measured OpenAI 2026/27 (`$0.01402/p`)** | **`$8.80`** | **`$105.60`** | **`1,421 subs`** | `$21,315.00` | `$255,780.00` |
| **Conservative 2027 Budget (`$0.01850/p`)** | `$7.99` | `$95.88` | `1,565 subs` | `$23,475.00` | `$281,700.00` |
| **Frontier Stress (`$0.03000/p`)** | `$5.92` | `$71.04` | `2,112 subs` | `$31,680.00` | `$380,160.00` |

With live Gemini economics (`$10.76/sub/mo`), **1,162 active Companions** — roughly 3.6 years of output on 3× H2C printers (or 18 months on a 6-printer garage cell) — generate **`$150,000/yr` in recurring gross profit** on top of positive Day-0 hardware cash margin (`+$256.57/unit` at Scale Standard).
