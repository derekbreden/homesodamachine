# Home Soda Machine Companion — Hybrid Edge + Cloud Multimodal AI Service (`companion/ai/`)

Executable Python vision, edge-fusion, adaptive cloud-routing, and safety-interlock dosing service implementing [ARCHITECTURE.md](../ARCHITECTURE.md) (§5, §6.1, §6.3) and [DESIGN_DECISIONS.md](../DESIGN_DECISIONS.md) (`DD-04`, `DD-10`).

## Architecture & Module Map

| File | Responsibility |
|---|---|
| `schemas.py` | Strict typed dataclasses & constrained JSON schemas (`EdgeTelemetry`, `VisionDecision`, `DoseCommand`, `VISION_DECISION_GEMINI_SCHEMA`, `VISION_DECISION_JSON_SCHEMA`). |
| `cup_profiles.py` | Household enrolled cup catalog (`dereks_navy_yeti_20oz`: `342 g` tare, Diet Mountain Dew `1.05×`; `matte_black_yeti_20oz`: `345 g` tare) + local perceptual/color/metric shortlist matcher. |
| `edge_gate.py` | Tier 1 CM4 deterministic pre-processor (`<15 ms`): Cam 2 air-gap ROI stream/motion detector, soft `VL53L5CX` 8×8 ToF fusion (immune to `940 nm` clear-glass attenuation), lighting/glare detector, and volatile RAM-only `LocalRamAuditBuffer`. |
| `models.json` | Hot-swappable provider-agnostic routing registry (`gemini`, `openai`, `anthropic`), escalation thresholds, and 2026 published + 2027 projected token rate tables. |
| `cloud_router.py` | Live stdlib-HTTP multimodal client (zero exotic SDKs, zero hardcoded secrets) uniting Tier 2 Fast Streaming Lane and automatic Tier 3 Frontier Reasoning escalation with multi-provider failover. |
| `dosing_engine.py` | End-to-end dosing orchestrator enforcing all non-negotiable Tier 0 safety interlocks in code (even if an LLM hallucinates) plus Mode A/B/C/D volumetric and gravimetric math. |
| `run_benchmark.py` | Live CLI runner executing all 20 Blender Cycles scenarios (`companion/sim/scenarios.json` + `renders/`), verifying Gates 1–4, and writing `results.json` + `benchmark_report.md`. |
| `tests/test_ai_pipeline.py` | Offline unit test suite (`unittest`) verifying all safety invariants, ZDR RAM ring buffer, edge detectors, cup matching, escalation, and Mode A/B/C/D physics. |

## Strict `0 B` Cloud Zero-Data-Retention (ZDR) Guarantees

- **Closed Privacy Shutter (`shutter_open = False`):** Cuts `5V_CM4 = 0.0 V`; `EdgeGate` and `DosingEngine` immediately return `0.00 mL` (`PRIVACY_SHUTTER_CLOSED`) with **zero cloud calls**.
- **Volatile Local RAM Ring Buffer (`LocalRamAuditBuffer`):** Retains at most `10` cropped JPEG pour thumbnails strictly in Python RAM (`deque(maxlen=10)`). Zero disk writes, zero temp files, zero cloud object storage, and zero audio upload.
- **Hard Code-Level Safety Interlocks:** `DosingEngine` enforces `0.00 mL` in deterministic Python regardless of LLM output whenever:
  - `active_channel == "PLAIN_WATER"` (zero cloud calls),
  - `shutter_open == False` (zero cloud calls),
  - `tray_attached == False` and no active stream and not user-confirmed (zero over-sink Mode C ambush),
  - `trap_category != "none"`, `hand_state == "bare_hand_only"`, `vessel_type == "non_drinkware"`, or `is_drinkware_prob < 0.92`,
  - Mode C encounters an unfingerprinted opaque tumbler or `uncertainty_pct > 22%` (`ASK_USER_CONFIRM`, `0.00 mL` blind fire),
  - Single-pour hardware ceiling exceeds `65.0 mL`.

## Model Routing (`models.json`)

All model IDs in `models.json` were verified live against Derek's lockbox keys on `2026-12-12`:

| Provider | Tier 2 Fast Lane | Tier 3 Frontier Escalation | Env Key (`lockbox`) |
|---|---|---|---|
| **Gemini** *(default)* | `gemini-3.5-flash-lite` | `gemini-3.1-flash-lite` (`thinking_budget: 512`) | `lockbox run -e gemini` |
| **OpenAI** | `gpt-5.4-mini` | `gpt-5.4` | `lockbox run -e openai` |
| **Anthropic** | `claude-haiku-5-5` | `claude-sonnet-5-5` | `lockbox run -e anthropic` |

Automatic Tier 2 → Tier 3 escalation triggers on:
- `0.50 <= is_drinkware_prob < 0.92`
- `uncertainty_pct > 18%`
- `lux < 30` or dark frame luminance (`dim_lighting`)
- `harsh_glare` (clipped specular highlights)
- `foam_head_present`
- Opaque tumbler disambiguation (outside live Mode B scale pour)
- Dense `nugget` or `crushed` ice void-fraction estimation

## CLI Usage

Run offline unit tests (works under both `video-python` and system `python3`):

```sh
video-python -m unittest discover -s companion/ai/tests -v
```

Run the live 20-scenario Phase 6 benchmark via `lockbox` (zero hardcoded keys):

```sh
# Default Gemini fast + frontier routing (3 repeats = 60 runs for full release gate)
lockbox run -e gemini -- video-python companion/ai/run_benchmark.py --repeats 3

# Override provider or models on the fly
lockbox run -e gemini -- video-python companion/ai/run_benchmark.py \
  --provider gemini --fast-model gemini-3.5-flash-lite --frontier-model gemini-3.1-flash-lite

lockbox run -e openai -- video-python companion/ai/run_benchmark.py --provider openai
lockbox run -e anthropic -- video-python companion/ai/run_benchmark.py --provider anthropic

# Dry-run scenario discovery without cloud API calls
video-python companion/ai/run_benchmark.py --dry-run
```

Outputs are written to `companion/sim/results/results.json` and `companion/sim/results/benchmark_report.md`.
