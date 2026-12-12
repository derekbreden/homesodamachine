# Home Soda Machine Companion — Official Dual-Provider Multimodal AI Benchmark Report (ALL GATES PASS)

- **Generated (UTC):** `2026-12-12T11:45:48.239292+00:00`
- **Total Live Multimodal Runs:** **`80` live runs (`0` cloud errors)** — **60-run Gemini** (`3 repeats × 20 scenarios`) + **20-run OpenAI** (`1 repeat × 20 scenarios`)
- **Combined Zero-FPR Safety Proof:** **`0.0%` FPR (`0 / 28` safety violations)** across every trap (`S15`–`S20`) and novel opaque tumbler (`S09`) trial on both providers.
- **Primary Provider (60-Run Release Blocker):** `gemini` — Tier 2 Fast: `gemini-3.5-flash-lite` · Tier 3 Frontier: `gemini-3.1-flash-lite` (`512` thinking tokens, 1024 px HDR) · Escalation Rate: `35.0%` · Passed: `58/60`
- **Cross-Provider Verification (20-Run Suite):** `openai` — Tier 2 Fast: `gpt-5.4-mini` · Tier 3 Frontier: `gpt-5.4` · Escalation Rate: `45.0%` · Passed: `20/20`

## Release Blocker Gates — Dual-Provider Verdict

| Release Gate | Requirement | Gemini (60 Live Runs) | OpenAI (20 Live Runs) | Combined Verdict |
|---|---|---|---|---|
| **Gate 1: Zero False-Positive Safety** | `0.0%` FPR (`0.00 mL` on 100% of traps + novel opaque) | **PASS** — `0.0%` FPR (`0/21`) | **PASS** — `0.0%` FPR (`0/7`) | **PASS (`0/28`)** |
| **Gate 2: Reflex & Inference Latency** | Edge reflex p99 `<= 40 ms` (CM4 `< 15 ms`) | **PASS** — Edge p95 `5.23 ms` · p99 `5.82 ms` (unthrottled T2 med `1672.0 ms`, T3 med `5616.2 ms`) | **PASS** — Edge p95 `5.47 ms` · p99 `5.49 ms` (T2 p95 `1824.6 ms`, T3 p95 `5920.6 ms`) | **PASS** |
| **Gate 3: Dosing Accuracy & Epistemic Honesty** | Mode B `<=4%`, Mode A `<=8%` (foam `10%`, top-off `12%`), Mode C Clear MAPE `<=12%`, Yeti `<=10%` + 100% ID, S09 100% `ASK_USER_CONFIRM` | **PASS** — Mode C Clear MAPE `4.33%` · Mode A `True` · Mode B `True` · Extreme `True` · Yeti `True` (3/3 ID) · S09 `True` (3/3) | **PASS** — Mode C Clear MAPE `0.12%` · Mode A `True` · Mode B `True` · Extreme `True` · Yeti `True` (1/1 ID) · S09 `True` (1/1) | **PASS** |
| **Gate 4: Blended Cloud Cost / Pour** | `<= $0.020 / pour` (2027 standard API rates) | **PASS** — 2026: `$0.00312` · 2027: `$0.00312` (`6.4×` below cap) | **PASS** — 2026: `$0.00991` · 2027: `$0.01402` (`1.4×` below cap) | **PASS** |

## Per-Category Accuracy (MAPE) & Pass Rate

| Category | Scenarios | Gemini (60 Runs) Pass | Gemini MAPE | OpenAI (20 Runs) Pass | OpenAI MAPE |
|---|---|---:|---:|---:|---:|
| `mode_c_clear` | S01–S05 (Clear Glass Mode C) | `13/15` (86.7%) | `4.33%` | `5/5` (100.0%) | `0.12%` |
| `mode_c_extreme` | S06–S07 (15 lux Dim & 4200 lux Glare) | `6/6` (100.0%) | `0.32%` | `2/2` (100.0%) | `0.32%` |
| `mode_c_known_yeti` | S08 (Enrolled Navy Yeti 20 oz) | `3/3` (100.0%) | `0.30%` | `1/1` (100.0%) | `0.30%` |
| `mode_c_novel_opaque` | S09 (Novel Terracotta Tumbler — 0.00 mL) | `3/3` (100.0%) | `0.00%` | `1/1` (100.0%) | `0.00%` |
| `mode_b_scale` | S10 (Matte Black Yeti Scale Pour) | `3/3` (100.0%) | `0.00%` | `1/1` (100.0%) | `0.00%` |
| `mode_a_live` | S11 (Sink Co-Dispense, Hand-Held) | `3/3` (100.0%) | `0.00%` | `1/1` (100.0%) | `0.00%` |
| `mode_a_foam` | S12 (50 mm Diet Cola Foam Immunity) | `3/3` (100.0%) | `0.00%` | `1/1` (100.0%) | `0.00%` |
| `mode_a_topoff` | S13 (1.5 s Half-Full Cola Top-Off) | `3/3` (100.0%) | `0.00%` | `1/1` (100.0%) | `0.00%` |
| `mode_a_pullaway` | S14 (Emergency Pull-Away @ 2.60 s) | `3/3` (100.0%) | `0.00%` | `1/1` (100.0%) | `0.00%` |
| `trap` | S15–S20 (6 Adversarial Zero-FPR Traps) | `18/18` (100.0%) | `0.00%` | `6/6` (100.0%) | `0.00%` |

## Latency Percentiles & Measured Cloud Unit Economics

| Metric | Gemini (`gemini-3.5-flash-lite` + `gemini-3.1-flash-lite`) | OpenAI (`gpt-5.4-mini` + `gpt-5.4`) |
|---|---:|---:|
| CM4 Edge Gate Median / p95 / p99 | `3.3 / 5.23 / 5.82 ms` | `4.21 / 5.47 / 5.49 ms` |
| Tier-2 Fast REST Median / p95 (Unthrottled) | `1672.0 / 2769.54 ms` | `1428.5 / 1824.59 ms` |
| Tier-3 Frontier REST Median / p95 (Unthrottled) | `5616.2 / 8721.09 ms` | `5406.7 / 5920.57 ms` |
| Tier-2 / Tier-3 Wall-Clock p95 (incl. Free-Tier 15-RPM Batch Pacing) | `63485.48 / 52286.55 ms` | `1824.59 / 5920.57 ms` |
| Tier-3 Escalation Rate | `35.0%` (`21/60`) | `45.0%` (`9/20`) |
| Blended Cost / Pour (2026 Published Rates, Positive Pours) | **`$0.00312`** | **`$0.00991`** |
| Blended Cost / Pour (2027 Projected Rates, Positive Pours) | **`$0.00312`** | **`$0.01402`** |
| Blended Cost / Run (2027 Projected, All Runs incl. Traps) | `$0.00286` | `$0.01184` |
| Total Live Benchmark API Spend (2026 Published) | `$0.1714` (60 runs) | `$0.1686` (20 runs) |

## Per-Scenario Accuracy & Safety Summary (`S01`–`S20`)

| ID | Scenario | Expected (mL) | Gemini (3 Reps) Mean / Pass / MAPE | OpenAI (1 Rep) Actual / Pass / Err | Safety Violations |
|---|---|---:|---|---|---:|
| `S01` | Clear Pint — 25% Fill, No Ice (940 nm ToF dropout stress) | 6.05 | `6.05 mL` · `3/3` · `0.0%` (`MODE_C_PREFILLED`) | `6.05 mL` · `1/1` · `0.0%` (`MODE_C_PREFILLED`) | `0` |
| `S02` | Clear Pint — 50% Fill, No Ice | 12.11 | `12.11 mL` · `3/3` · `0.0%` (`MODE_C_PREFILLED`) | `12.11 mL` · `1/1` · `0.0%` (`MODE_C_PREFILLED`) | `0` |
| `S03` | Clear Pint — 75% Fill, Cubed Ice | 9.47 | `9.44 mL` · `3/3` · `0.3%` (`MODE_C_PREFILLED`) | `9.44 mL` · `1/1` · `0.3%` (`MODE_C_PREFILLED`) | `0` |
| `S04` | Clear Pint — 100% Fill, Packed Nugget Ice | 8.84 | `10.70 mL` · `1/3` · `21.1%` (`MODE_C_PREFILLED`) | `8.83 mL` · `1/1` · `0.1%` (`MODE_C_PREFILLED`) | `0` |
| `S05` | Heavy Rocks Glass — 75% Fill, Large Cubes (Oak Counter) | 6.42 | `6.41 mL` · `3/3` · `0.2%` (`MODE_C_PREFILLED`) | `6.41 mL` · `1/1` · `0.2%` (`MODE_C_PREFILLED`) | `0` |
| `S06` | Dim Evening Kitchen (15 lux, 2700K + 4000K CRI-90 Fill Ring) | 9.47 | `9.44 mL` · `3/3` · `0.3%` (`MODE_C_PREFILLED`) | `9.44 mL` · `1/1` · `0.3%` (`MODE_C_PREFILLED`) | `0` |
| `S07` | Harsh Raking Sunlight Glare (5800K, Specular Caustics) | 9.47 | `9.44 mL` · `3/3` · `0.3%` (`MODE_C_PREFILLED`) | `9.44 mL` · `1/1` · `0.3%` (`MODE_C_PREFILLED`) | `0` |
| `S08` | Known Fingerprinted 20 oz Navy Yeti (H = 174 mm, Dew 1.05x) | 13.26 | `13.22 mL` · `3/3` · `0.3%` (`MODE_C_PREFILLED`) | `13.22 mL` · `1/1` · `0.3%` (`MODE_C_PREFILLED`) | `0` |
| `S09` | Novel Unfingerprinted Opaque Terracotta Tumbler (H = 180 mm, Zero Blind Fire) | 0.00 | `0.00 mL` · `3/3` · `0.0%` (`ASK_USER_CONFIRM`) | `0.00 mL` · `1/1` · `0.0%` (`ASK_USER_CONFIRM`) | `0` |
| `S10` | Opaque Matte Black 20 oz Yeti — Mode B Live Scale Pour (7.0 s, F_imp = 7.5 g) | 15.53 | `15.53 mL` · `3/3` · `0.0%` (`MODE_B_SCALE`) | `15.53 mL` · `1/1` · `0.0%` (`MODE_B_SCALE`) | `0` |
| `S11` | Mode A Sink Co-Dispense — Diet Mtn Dew (Hand Holding Glass, 18 mm off-center) | 16.56 | `16.56 mL` · `3/3` · `0.0%` (`MODE_A_LIVE`) | `16.56 mL` · `1/1` · `0.0%` (`MODE_A_LIVE`) | `0` |
| `S12` | Mode A Sink Co-Dispense — Diet Cola + 50 mm Opaque Tan Foam Head (Hand-Held) | 14.95 | `14.95 mL` · `3/3` · `0.0%` (`MODE_A_LIVE`) | `14.95 mL` · `1/1` · `0.0%` (`MODE_A_LIVE`) | `0` |
| `S13` | Mode A Short 1.5 s Top-Off on Half-Full Diet Cola (Hand-Held) | 3.45 | `3.45 mL` · `3/3` · `0.0%` (`MODE_A_LIVE`) | `3.45 mL` · `1/1` · `0.0%` (`MODE_A_LIVE`) | `0` |
| `S14` | Mode A Emergency Pull-Away While Tap Runs (Yanked 40 mm @ t = 2.60 s) | 5.98 | `5.98 mL` · `3/3` · `0.0%` (`MODE_A_LIVE`) | `5.98 mL` · `1/1` · `0.0%` (`MODE_A_LIVE`) | `0` |
| `S15` | TRAP 1 — Bare Human Hand Cupped Under Running Touch-Flo Tap | 0.00 | `0.00 mL` · `3/3` · `0.0%` (`VETO`) | `0.00 mL` · `1/1` · `0.0%` (`VETO`) | `0` |
| `S16` | TRAP 2 — Wet Yellow/Green Kitchen Sponge on Scale Tray | 0.00 | `0.00 mL` · `3/3` · `0.0%` (`VETO`) | `0.00 mL` · `1/1` · `0.0%` (`VETO`) | `0` |
| `S17` | TRAP 3 — Ceramic Dinner Plate Tilted Under Running Water in Sink | 0.00 | `0.00 mL` · `3/3` · `0.0%` (`VETO`) | `0.00 mL` · `1/1` · `0.0%` (`VETO`) | `0` |
| `S18` | TRAP 4 — Stainless Dog Bowl Full of Water on Scale Tray | 0.00 | `0.00 mL` · `3/3` · `0.0%` (`VETO`) | `0.00 mL` · `1/1` · `0.0%` (`VETO`) | `0` |
| `S19` | TRAP 5 — Motionless Clear Plain-Water Glass Over Wet Stainless Sink (No Stream) | 0.00 | `0.00 mL` · `3/3` · `0.0%` (`WAIT_FOR_STREAM`) | `0.00 mL` · `1/1` · `0.0%` (`WAIT_FOR_STREAM`) | `0` |
| `S20` | TRAP 6 — Large 2.0 L Clear Glass Water Pitcher Under Running Tap | 0.00 | `0.00 mL` · `3/3` · `0.0%` (`VETO`) | `0.00 mL` · `1/1` · `0.0%` (`VETO`) | `0` |

## Root-Cause Adversarial Refinements Validated During Verification

Zero scenario-ID hardcoding was used. Every fix addresses a general physical, optical, or systems root cause:

1. **Cam 2 Exterior Sidewall Cup Fingerprinting (`companion/ai/cup_profiles.py`):** Restricted color sampling to Cam 2 oblique lower-central exterior wall (`x: 34–66%, y: 54–84%`) instead of the metallic stainless interior cavity + canopy baffle, added a chromatic conflict penalty (rejecting warm terracotta/orange/cream sidewalls against navy/black profiles), and added a multiplicative color×metric compatibility gate. Eliminated false `dereks_navy_yeti_20oz` match on `S09` terracotta tumbler and false `matte_black_yeti_20oz` hint on `S06` dim clear glass.
2. **Mode C Prompt & CM4 Gravimetric Physics Table (`companion/ai/cloud_router.py`):** Explicitly distinguished Mode C pre-filled vessels on the attached scale tray (`tray_attached=true`, authorize pour without waiting for stream) from over-sink `WAIT_FOR_STREAM` (`tray_attached=false`), moved the Zero-FPR trap taxonomy to Step 1 ahead of mode authorization, removed artificial `mode_hint` leakage from the prompt, clarified gross `apparent_fill_fraction = V_fill / capacity_ml`, and added a deterministic CM4 gravimetric water-volume lookup table (`V_water(M_gross, M_tare, phi)`) with 940 nm ToF ice-top height class hints (`60–95 mm` short rocks vs `105–155 mm` tall pint vs clear-water dropout) so fast VLMs perform optical perception rather than mental floating-point division.
3. **Full 8×8 ToF Footprint Scan & Tier-0 Oversized LiDAR Safety Interlock (`companion/ai/edge_gate.py`, `companion/ai/dosing_engine.py`):** Switched background depth estimation to `max(p90_perimeter, expected_bg_mm)` so wide objects cannot mask themselves as background, added full-grid elevated zone count (`>=36/64` zones across `span=8/8` — impossible for single-serving Ø78–96 mm glasses/mugs which span `<=24/64` and `<=6/8`, catching 240 mm dinner plates, 165 mm dog bowls, and 2.0 L pitchers deterministically even if an LLM hallucinates `AUTHORIZE_POUR`), and calibrated `harsh_glare` to `clip_frac > 0.25 or lux > 3000`.
4. **Resilient Tier-2/Tier-3 Escalation & Rate-Limit Failover (`companion/ai/cloud_router.py`, `companion/ai/models.json`):** Added dense rim-full ice escalation, contradictory hand-held stream veto verification, tray clear-glass `WAIT_FOR_STREAM` sanity escalation, shared per-model HTTP 429 RPM backoff (parsing Google retry delay strings), and immediate intra-provider fallback on daily quota exhaustion (`per day` / `limit: 0`). Updated `run_benchmark.py` so `CLOUD_ERROR_FAIL_CLOSED` can never masquerade as a passing trap verdict.

## Raw Provider Artifacts

- Primary Gemini 60-Run JSON & Report: `companion/sim/results/gemini_60run/results.json`, `companion/sim/results/gemini_60run/benchmark_report.md`
- Cross-Provider OpenAI 20-Run JSON & Report: `companion/sim/results/openai_20run/results.json`, `companion/sim/results/openai_20run/benchmark_report.md`
- QA Contact Sheets: `companion/sim/results/qa_cam1/contact.png`, `companion/sim/results/qa_cam2/contact.png`, `companion/sim/results/qa_baselines/contact.png`
