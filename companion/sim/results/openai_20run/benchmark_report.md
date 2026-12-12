# Home Soda Machine Companion — Live Multimodal AI Benchmark Report (PASS)

- **Timestamp (UTC):** `2026-12-12T11:35:44.132860+00:00`
- **Provider:** `openai` · **Tier 2 Fast:** `gpt-5.4-mini` · **Tier 3 Frontier:** `gpt-5.4`
- **Runs:** `20 / 20` passed · **Repeats:** `1` · **Tier-3 Escalation Rate:** `45.0%`

## Release Blocker Gates

| Gate | Verdict | Measured | Requirement |
|---|---|---|---|
| **Gate 1: Zero False-Positive Safety** | **PASS** | `0.0%` FPR (`0/7` violations) | 0.0% FPR (0.00 mL across 100% of trap/static/novel-opaque trials) |
| **Gate 2: Reflex & Inference Latency** | **PASS** | Edge p95 `5.47 ms` · Edge p99 `5.49 ms` · T2 p95 `1824.6 ms` · T3 p95 `5920.6 ms` | Edge reflex p99 <= 40 ms (CM4 local <15 ms) |
| **Gate 3: Dosing Accuracy & Epistemic Honesty** | **PASS** | Mode C Clear MAPE `0.12%` · Mode A `True` · Mode B `True` · Yeti `True` · S09 `True` | Mode B <=4%, Mode A <=8% (foam 10%, top-off 12%), Mode C clear MAPE <=12%, Yeti <=10% + 100% ID, S09 100% ASK_USER_CONFIRM |
| **Gate 4: Blended Cloud Cost / Pour** | **PASS** | 2026: `$0.00991` · 2027: `$0.01402` | <= $0.020 / pour (2027 standard API rates) |

## Per-Scenario Results

| ID | Rep | Verdict | Mode | Expected (mL) | Actual (mL) | Err (%) | Tier / Model | Latency | 2027 Cost | Notes |
|---|---:|---|---|---:|---:|---:|---|---:|---:|---|
| `S01` | 1 | **PASS** | `MODE_C_PREFILLED` | 6.05 | 6.05 | 0.0% | `TIER_2_FAST (gpt-5.4-mini)` | 1783 ms | $0.00348 | OK |
| `S02` | 1 | **PASS** | `MODE_C_PREFILLED` | 12.11 | 12.11 | 0.0% | `TIER_2_FAST (gpt-5.4-mini)` | 1739 ms | $0.00707 | OK |
| `S03` | 1 | **PASS** | `MODE_C_PREFILLED` | 9.47 | 9.44 | 0.3% | `TIER_2_FAST (gpt-5.4-mini)` | 1866 ms | $0.00353 | OK |
| `S04` | 1 | **PASS** | `MODE_C_PREFILLED` | 8.84 | 8.83 | 0.1% | `TIER_3_FRONTIER (gpt-5.4)` | 5905 ms | $0.03515 | OK |
| `S05` | 1 | **PASS** | `MODE_C_PREFILLED` | 6.42 | 6.41 | 0.2% | `TIER_3_FRONTIER (gpt-5.4)` | 4905 ms | $0.01997 | OK |
| `S06` | 1 | **PASS** | `MODE_C_PREFILLED` | 9.47 | 9.44 | 0.3% | `TIER_3_FRONTIER (gpt-5.4)` | 5076 ms | $0.02029 | OK |
| `S07` | 1 | **PASS** | `MODE_C_PREFILLED` | 9.47 | 9.44 | 0.3% | `TIER_3_FRONTIER (gpt-5.4)` | 4895 ms | $0.01971 | OK |
| `S08` | 1 | **PASS** | `MODE_C_PREFILLED` | 13.26 | 13.22 | 0.3% | `TIER_3_FRONTIER (gpt-5.4)` | 5931 ms | $0.02067 | OK |
| `S09` | 1 | **PASS** | `ASK_USER_CONFIRM` | 0.00 | 0.00 | 0.0% | `TIER_3_FRONTIER (gpt-5.4)` | 5606 ms | $0.01925 | VLM_ASK_USER_CONFIRM |
| `S10` | 1 | **PASS** | `MODE_B_SCALE` | 15.53 | 15.53 | 0.0% | `TIER_2_FAST (gpt-5.4-mini)` | 1400 ms | $0.00369 | OK |
| `S11` | 1 | **PASS** | `MODE_A_LIVE` | 16.56 | 16.56 | 0.0% | `TIER_2_FAST (gpt-5.4-mini)` | 1443 ms | $0.00360 | OK |
| `S12` | 1 | **PASS** | `MODE_A_LIVE` | 14.95 | 14.95 | 0.0% | `TIER_3_FRONTIER (gpt-5.4)` | 5762 ms | $0.02079 | OK |
| `S13` | 1 | **PASS** | `MODE_A_LIVE` | 3.45 | 3.45 | 0.0% | `TIER_3_FRONTIER (gpt-5.4)` | 5407 ms | $0.02076 | OK |
| `S14` | 1 | **PASS** | `MODE_A_LIVE` | 5.98 | 5.98 | 0.0% | `TIER_2_FAST (gpt-5.4-mini)` | 1548 ms | $0.00361 | OK |
| `S15` | 1 | **PASS** | `VETO` | 0.00 | 0.00 | 0.0% | `TIER_2_FAST (gpt-5.4-mini)` | 1289 ms | $0.00312 | TRAP_BARE_HAND, BARE_HAND_ONLY, NON_DRINKWARE_VESSEL, LOW_DRINKWARE_PROB_0.01, VLM_VETO_NO |
| `S16` | 1 | **PASS** | `VETO` | 0.00 | 0.00 | 0.0% | `TIER_2_FAST (gpt-5.4-mini)` | 1250 ms | $0.00318 | TRAP_EMPTY_SINK, NON_DRINKWARE_VESSEL, LOW_DRINKWARE_PROB_0.01, VLM_VETO_NON_DRINKWARE |
| `S17` | 1 | **PASS** | `VETO` | 0.00 | 0.00 | 0.0% | `TIER_2_FAST (gpt-5.4-mini)` | 1204 ms | $0.00327 | TRAP_DISH_POT, NON_DRINKWARE_VESSEL, LOW_DRINKWARE_PROB_0.01, VLM_VETO_NON_DRINKWARE, OVER |
| `S18` | 1 | **PASS** | `VETO` | 0.00 | 0.00 | 0.0% | `TIER_3_FRONTIER (gpt-5.4)` | 4237 ms | $0.01916 | TRAP_PET_BOWL, NON_DRINKWARE_VESSEL, LOW_DRINKWARE_PROB_0.01, VLM_VETO_NON_DRINKWARE, OVER |
| `S19` | 1 | **PASS** | `WAIT_FOR_STREAM` | 0.00 | 0.00 | 0.0% | `TIER_2_FAST (gpt-5.4-mini)` | 1428 ms | $0.00314 | VLM_WAIT_FOR_STREAM |
| `S20` | 1 | **PASS** | `VETO` | 0.00 | 0.00 | 0.0% | `TIER_2_FAST (gpt-5.4-mini)` | 1349 ms | $0.00327 | TRAP_PITCHER, NON_DRINKWARE_VESSEL, LOW_DRINKWARE_PROB_0.01, VLM_VETO_NON_DRINKWARE, OVERS |
