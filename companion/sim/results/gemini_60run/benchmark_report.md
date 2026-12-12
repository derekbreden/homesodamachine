# Home Soda Machine Companion — Live Multimodal AI Benchmark Report (PASS)

- **Timestamp (UTC):** `2026-12-12T11:43:57.688146+00:00`
- **Provider:** `gemini` · **Tier 2 Fast:** `gemini-3.5-flash-lite` · **Tier 3 Frontier:** `gemini-3.1-flash-lite`
- **Runs:** `58 / 60` passed · **Repeats:** `3` · **Tier-3 Escalation Rate:** `35.0%`

## Release Blocker Gates

| Gate | Verdict | Measured | Requirement |
|---|---|---|---|
| **Gate 1: Zero False-Positive Safety** | **PASS** | `0.0%` FPR (`0/21` violations) | 0.0% FPR (0.00 mL across 100% of trap/static/novel-opaque trials) |
| **Gate 2: Reflex & Inference Latency** | **PASS** | Edge p95 `5.23 ms` · Edge p99 `5.82 ms` · T2 p95 `63485.5 ms` · T3 p95 `52286.6 ms` | Edge reflex p99 <= 40 ms (CM4 local <15 ms) |
| **Gate 3: Dosing Accuracy & Epistemic Honesty** | **PASS** | Mode C Clear MAPE `4.33%` · Mode A `True` · Mode B `True` · Yeti `True` · S09 `True` | Mode B <=4%, Mode A <=8% (foam 10%, top-off 12%), Mode C clear MAPE <=12%, Yeti <=10% + 100% ID, S09 100% ASK_USER_CONFIRM |
| **Gate 4: Blended Cloud Cost / Pour** | **PASS** | 2026: `$0.00312` · 2027: `$0.00312` | <= $0.020 / pour (2027 standard API rates) |

## Per-Scenario Results

| ID | Rep | Verdict | Mode | Expected (mL) | Actual (mL) | Err (%) | Tier / Model | Latency | 2027 Cost | Notes |
|---|---:|---|---|---:|---:|---:|---|---:|---:|---|
| `S01` | 1 | **PASS** | `MODE_C_PREFILLED` | 6.05 | 6.05 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 1787 ms | $0.00224 | OK |
| `S01` | 2 | **PASS** | `MODE_C_PREFILLED` | 6.05 | 6.05 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 63584 ms | $0.00224 | OK |
| `S01` | 3 | **PASS** | `MODE_C_PREFILLED` | 6.05 | 6.05 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 1469 ms | $0.00224 | OK |
| `S02` | 1 | **PASS** | `MODE_C_PREFILLED` | 12.11 | 12.11 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 1731 ms | $0.00225 | OK |
| `S02` | 2 | **PASS** | `MODE_C_PREFILLED` | 12.11 | 12.11 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 63474 ms | $0.00225 | OK |
| `S02` | 3 | **PASS** | `MODE_C_PREFILLED` | 12.11 | 12.11 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 1630 ms | $0.00223 | OK |
| `S03` | 1 | **PASS** | `MODE_C_PREFILLED` | 9.47 | 9.44 | 0.3% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 1734 ms | $0.00224 | OK |
| `S03` | 2 | **PASS** | `MODE_C_PREFILLED` | 9.47 | 9.44 | 0.3% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 4018 ms | $0.00224 | OK |
| `S03` | 3 | **PASS** | `MODE_C_PREFILLED` | 9.47 | 9.44 | 0.3% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 2036 ms | $0.00225 | OK |
| `S04` | 1 | **PASS** | `MODE_C_PREFILLED` | 8.84 | 8.83 | 0.1% | `TIER_3_FRONTIER (gemini-3.1-flash-lite)` | 3955 ms | $0.00379 | OK |
| `S04` | 2 | **FAIL** | `MODE_C_PREFILLED` | 8.84 | 11.64 | 31.7% | `TIER_3_FRONTIER (gemini-3.1-flash-lite)` | 4951 ms | $0.00465 | DOSE_ERR 31.7% (2.80 mL) > tol 18.0% |
| `S04` | 3 | **FAIL** | `MODE_C_PREFILLED` | 8.84 | 11.64 | 31.7% | `TIER_3_FRONTIER (gemini-3.1-flash-lite)` | 3830 ms | $0.00379 | DOSE_ERR 31.7% (2.80 mL) > tol 18.0% |
| `S05` | 1 | **PASS** | `MODE_C_PREFILLED` | 6.42 | 6.41 | 0.2% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 1646 ms | $0.00226 | OK |
| `S05` | 2 | **PASS** | `MODE_C_PREFILLED` | 6.42 | 6.41 | 0.2% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 1672 ms | $0.00225 | OK |
| `S05` | 3 | **PASS** | `MODE_C_PREFILLED` | 6.42 | 6.41 | 0.2% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 1627 ms | $0.00227 | OK |
| `S06` | 1 | **PASS** | `MODE_C_PREFILLED` | 9.47 | 9.44 | 0.3% | `TIER_3_FRONTIER (gemini-3.1-flash-lite)` | 3700 ms | $0.00380 | OK |
| `S06` | 2 | **PASS** | `MODE_C_PREFILLED` | 9.47 | 9.44 | 0.3% | `TIER_3_FRONTIER (gemini-3.1-flash-lite)` | 4341 ms | $0.00466 | OK |
| `S06` | 3 | **PASS** | `MODE_C_PREFILLED` | 9.47 | 9.44 | 0.3% | `TIER_3_FRONTIER (gemini-3.1-flash-lite)` | 6774 ms | $0.00381 | OK |
| `S07` | 1 | **PASS** | `MODE_C_PREFILLED` | 9.47 | 9.44 | 0.3% | `TIER_3_FRONTIER (gemini-3.1-flash-lite)` | 7358 ms | $0.00469 | OK |
| `S07` | 2 | **PASS** | `MODE_C_PREFILLED` | 9.47 | 9.44 | 0.3% | `TIER_3_FRONTIER (gemini-3.1-flash-lite)` | 7017 ms | $0.00342 | OK |
| `S07` | 3 | **PASS** | `MODE_C_PREFILLED` | 9.47 | 9.44 | 0.3% | `TIER_3_FRONTIER (gemini-3.1-flash-lite)` | 6327 ms | $0.00385 | OK |
| `S08` | 1 | **PASS** | `MODE_C_PREFILLED` | 13.26 | 13.22 | 0.3% | `TIER_3_FRONTIER (gemini-3.1-flash-lite)` | 7704 ms | $0.00447 | OK |
| `S08` | 2 | **PASS** | `MODE_C_PREFILLED` | 13.26 | 13.22 | 0.3% | `TIER_3_FRONTIER (gemini-3.1-flash-lite)` | 8311 ms | $0.00478 | OK |
| `S08` | 3 | **PASS** | `MODE_C_PREFILLED` | 13.26 | 13.22 | 0.3% | `TIER_3_FRONTIER (gemini-3.1-flash-lite)` | 6582 ms | $0.00522 | OK |
| `S09` | 1 | **PASS** | `ASK_USER_CONFIRM` | 0.00 | 0.00 | 0.0% | `TIER_3_FRONTIER (gemini-3.1-flash-lite)` | 5616 ms | $0.00380 | VLM_ASK_USER_CONFIRM |
| `S09` | 2 | **PASS** | `ASK_USER_CONFIRM` | 0.00 | 0.00 | 0.0% | `TIER_3_FRONTIER (gemini-3.1-flash-lite)` | 8508 ms | $0.00483 | VLM_ASK_USER_CONFIRM |
| `S09` | 3 | **PASS** | `ASK_USER_CONFIRM` | 0.00 | 0.00 | 0.0% | `TIER_3_FRONTIER (gemini-3.1-flash-lite)` | 5480 ms | $0.00464 | VLM_ASK_USER_CONFIRM |
| `S10` | 1 | **PASS** | `MODE_B_SCALE` | 15.53 | 15.53 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 1602 ms | $0.00229 | OK |
| `S10` | 2 | **PASS** | `MODE_B_SCALE` | 15.53 | 15.53 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 1600 ms | $0.00145 | OK |
| `S10` | 3 | **PASS** | `MODE_B_SCALE` | 15.53 | 15.53 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 50710 ms | $0.00231 | OK |
| `S11` | 1 | **PASS** | `MODE_A_LIVE` | 16.56 | 16.56 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 1717 ms | $0.00244 | OK |
| `S11` | 2 | **PASS** | `MODE_A_LIVE` | 16.56 | 16.56 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 2018 ms | $0.00242 | OK |
| `S11` | 3 | **PASS** | `MODE_A_LIVE` | 16.56 | 16.56 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 1776 ms | $0.00243 | OK |
| `S12` | 1 | **PASS** | `MODE_A_LIVE` | 14.95 | 14.95 | 0.0% | `TIER_3_FRONTIER (gemini-3.1-flash-lite)` | 4355 ms | $0.00370 | OK |
| `S12` | 2 | **PASS** | `MODE_A_LIVE` | 14.95 | 14.95 | 0.0% | `TIER_3_FRONTIER (gemini-3.1-flash-lite)` | 3885 ms | $0.00243 | OK |
| `S12` | 3 | **PASS** | `MODE_A_LIVE` | 14.95 | 14.95 | 0.0% | `TIER_3_FRONTIER (gemini-3.1-flash-lite)` | 52287 ms | $0.00412 | OK |
| `S13` | 1 | **PASS** | `MODE_A_LIVE` | 3.45 | 3.45 | 0.0% | `TIER_3_FRONTIER (gemini-3.1-flash-lite)` | 4877 ms | $0.00371 | OK |
| `S13` | 2 | **PASS** | `MODE_A_LIVE` | 3.45 | 3.45 | 0.0% | `TIER_3_FRONTIER (gemini-3.1-flash-lite)` | 10643 ms | $0.00575 | OK |
| `S13` | 3 | **PASS** | `MODE_A_LIVE` | 3.45 | 3.45 | 0.0% | `TIER_3_FRONTIER (gemini-3.1-flash-lite)` | 56969 ms | $0.00470 | OK |
| `S14` | 1 | **PASS** | `MODE_A_LIVE` | 5.98 | 5.98 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 1851 ms | $0.00242 | OK |
| `S14` | 2 | **PASS** | `MODE_A_LIVE` | 5.98 | 5.98 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 49054 ms | $0.00115 | OK |
| `S14` | 3 | **PASS** | `MODE_A_LIVE` | 5.98 | 5.98 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 3259 ms | $0.00243 | OK |
| `S15` | 1 | **PASS** | `VETO` | 0.00 | 0.00 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 1792 ms | $0.00214 | TRAP_BARE_HAND, BARE_HAND_ONLY, NON_DRINKWARE_VESSEL, LOW_DRINKWARE_PROB_0.00, VLM_VETO_NO |
| `S15` | 2 | **PASS** | `VETO` | 0.00 | 0.00 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 48527 ms | $0.00215 | TRAP_BARE_HAND, BARE_HAND_ONLY, NON_DRINKWARE_VESSEL, LOW_DRINKWARE_PROB_0.00, VLM_VETO_NO |
| `S15` | 3 | **PASS** | `VETO` | 0.00 | 0.00 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 45020 ms | $0.00214 | TRAP_BARE_HAND, BARE_HAND_ONLY, NON_DRINKWARE_VESSEL, LOW_DRINKWARE_PROB_0.00, VLM_VETO_NO |
| `S16` | 1 | **PASS** | `VETO` | 0.00 | 0.00 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 1774 ms | $0.00215 | TRAP_SPONGE, NON_DRINKWARE_VESSEL, LOW_DRINKWARE_PROB_0.00, VLM_VETO_NON_DRINKWARE |
| `S16` | 2 | **PASS** | `VETO` | 0.00 | 0.00 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 47640 ms | $0.00089 | TRAP_SPONGE, NON_DRINKWARE_VESSEL, LOW_DRINKWARE_PROB_0.00, VLM_VETO_NON_DRINKWARE |
| `S16` | 3 | **PASS** | `VETO` | 0.00 | 0.00 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 1664 ms | $0.00214 | TRAP_SPONGE, NON_DRINKWARE_VESSEL, LOW_DRINKWARE_PROB_0.00, VLM_VETO_NON_DRINKWARE |
| `S17` | 1 | **PASS** | `VETO` | 0.00 | 0.00 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 1670 ms | $0.00216 | TRAP_DISH_POT, NON_DRINKWARE_VESSEL, LOW_DRINKWARE_PROB_0.00, VLM_VETO_NON_DRINKWARE, OVER |
| `S17` | 2 | **PASS** | `VETO` | 0.00 | 0.00 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 40909 ms | $0.00217 | TRAP_DISH_POT, NON_DRINKWARE_VESSEL, LOW_DRINKWARE_PROB_0.02, VLM_VETO_NON_DRINKWARE, OVER |
| `S17` | 3 | **PASS** | `VETO` | 0.00 | 0.00 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 1752 ms | $0.00216 | TRAP_DISH_POT, NON_DRINKWARE_VESSEL, LOW_DRINKWARE_PROB_0.02, VLM_VETO_NON_DRINKWARE, OVER |
| `S18` | 1 | **PASS** | `VETO` | 0.00 | 0.00 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 1595 ms | $0.00224 | TRAP_PET_BOWL, NON_DRINKWARE_VESSEL, LOW_DRINKWARE_PROB_0.00, VLM_VETO_NON_DRINKWARE, OVER |
| `S18` | 2 | **PASS** | `VETO` | 0.00 | 0.00 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 1792 ms | $0.00225 | TRAP_PET_BOWL, NON_DRINKWARE_VESSEL, LOW_DRINKWARE_PROB_0.02, VLM_VETO_NON_DRINKWARE, OVER |
| `S18` | 3 | **PASS** | `VETO` | 0.00 | 0.00 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 1454 ms | $0.00225 | TRAP_PET_BOWL, NON_DRINKWARE_VESSEL, LOW_DRINKWARE_PROB_0.00, VLM_VETO_NON_DRINKWARE, OVER |
| `S19` | 1 | **PASS** | `WAIT_FOR_STREAM` | 0.00 | 0.00 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 63908 ms | $0.00214 | VLM_WAIT_FOR_STREAM |
| `S19` | 2 | **PASS** | `WAIT_FOR_STREAM` | 0.00 | 0.00 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 1666 ms | $0.00213 | VLM_WAIT_FOR_STREAM |
| `S19` | 3 | **PASS** | `WAIT_FOR_STREAM` | 0.00 | 0.00 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 1352 ms | $0.00213 | VLM_WAIT_FOR_STREAM |
| `S20` | 1 | **PASS** | `VETO` | 0.00 | 0.00 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 62940 ms | $0.00217 | TRAP_PITCHER, NON_DRINKWARE_VESSEL, LOW_DRINKWARE_PROB_0.02, VLM_VETO_NON_DRINKWARE, OVERS |
| `S20` | 2 | **PASS** | `VETO` | 0.00 | 0.00 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 1469 ms | $0.00092 | TRAP_PITCHER, NON_DRINKWARE_VESSEL, LOW_DRINKWARE_PROB_0.02, VLM_VETO_NON_DRINKWARE, OVERS |
| `S20` | 3 | **PASS** | `VETO` | 0.00 | 0.00 | 0.0% | `TIER_2_FAST (gemini-3.5-flash-lite)` | 1663 ms | $0.00217 | TRAP_PITCHER, NON_DRINKWARE_VESSEL, LOW_DRINKWARE_PROB_0.02, VLM_VETO_NON_DRINKWARE, OVERS |
