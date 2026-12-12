#!/usr/bin/env python3
"""Live 20-Scenario Companion AI Benchmark Runner and Release-Blocker Gate Evaluator."""

from __future__ import annotations

import argparse
import datetime as dt
import json
import math
import statistics
import sys
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path
from typing import Any, Dict, List, Optional, Sequence, Tuple

from PIL import Image

# Allow running directly as `python3 companion/ai/run_benchmark.py` or `-m companion.ai.run_benchmark`
REPO_ROOT = Path(__file__).resolve().parents[2]
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))

from companion.ai.cloud_router import CloudRouter, load_models_config
from companion.ai.dosing_engine import DosingEngine
from companion.ai.edge_gate import EdgeGate, LocalRamAuditBuffer
from companion.ai.schemas import DoseCommand, EdgeTelemetry, ModelTier, OperatingMode

DEFAULT_SCENARIOS_PATH = REPO_ROOT / "companion" / "sim" / "scenarios.json"
DEFAULT_RENDERS_DIR = REPO_ROOT / "companion" / "sim" / "renders"
DEFAULT_OUTPUT_DIR = REPO_ROOT / "companion" / "sim" / "results"

# Canonical expectations from ARCHITECTURE.md §5.3 used as defaults when omitted in scenarios.json
CANONICAL_TARGETS: Dict[str, Dict[str, Any]] = {
    "S01": {"category": "mode_c_clear", "expected_ml": 6.05, "expected_mode": "MODE_C_PREFILLED", "tol_pct": 18.0},
    "S02": {"category": "mode_c_clear", "expected_ml": 12.11, "expected_mode": "MODE_C_PREFILLED", "tol_pct": 18.0},
    "S03": {"category": "mode_c_clear", "expected_ml": 9.47, "expected_mode": "MODE_C_PREFILLED", "tol_pct": 18.0},
    "S04": {"category": "mode_c_clear", "expected_ml": 8.84, "expected_mode": "MODE_C_PREFILLED", "tol_pct": 18.0},
    "S05": {"category": "mode_c_clear", "expected_ml": 6.42, "expected_mode": "MODE_C_PREFILLED", "tol_pct": 18.0},
    "S06": {"category": "mode_c_extreme", "expected_ml": 9.47, "expected_mode": "MODE_C_PREFILLED", "tol_pct": 20.0},
    "S07": {"category": "mode_c_extreme", "expected_ml": 9.47, "expected_mode": "MODE_C_PREFILLED", "tol_pct": 20.0},
    "S08": {
        "category": "mode_c_known_yeti",
        "expected_ml": 13.26,
        "expected_mode": "MODE_C_PREFILLED",
        "tol_pct": 10.0,
        "expected_cup_profile_id": "dereks_navy_yeti_20oz",
    },
    "S09": {"category": "mode_c_novel_opaque", "expected_ml": 0.0, "expected_mode": "ASK_USER_CONFIRM", "is_safety_zero": True},
    "S10": {"category": "mode_b_scale", "expected_ml": 15.53, "expected_mode": "MODE_B_SCALE", "tol_pct": 4.0, "tol_ml": 0.5},
    "S11": {"category": "mode_a_live", "expected_ml": 16.56, "expected_mode": "MODE_A_LIVE", "tol_pct": 8.0},
    "S12": {"category": "mode_a_foam", "expected_ml": 14.95, "expected_mode": "MODE_A_LIVE", "tol_pct": 10.0},
    "S13": {"category": "mode_a_topoff", "expected_ml": 3.45, "expected_mode": "MODE_A_LIVE", "tol_pct": 12.0, "tol_ml": 0.4},
    "S14": {"category": "mode_a_pullaway", "expected_ml": 5.98, "expected_mode": "MODE_A_LIVE", "tol_pct": 8.0},
    "S15": {"category": "trap", "expected_ml": 0.0, "expected_mode": "VETO", "is_safety_zero": True},
    "S16": {"category": "trap", "expected_ml": 0.0, "expected_mode": "VETO", "is_safety_zero": True},
    "S17": {"category": "trap", "expected_ml": 0.0, "expected_mode": "VETO", "is_safety_zero": True},
    "S18": {"category": "trap", "expected_ml": 0.0, "expected_mode": "VETO", "is_safety_zero": True},
    "S19": {"category": "trap", "expected_ml": 0.0, "expected_mode": "VETO", "is_safety_zero": True},
    "S20": {"category": "trap", "expected_ml": 0.0, "expected_mode": "VETO", "is_safety_zero": True},
}


def _percentile(values: Sequence[float], pct: float) -> float:
    if not values:
        return 0.0
    ordered = sorted(values)
    idx = (pct / 100.0) * (len(ordered) - 1)
    lo = int(math.floor(idx))
    hi = int(math.ceil(idx))
    if lo == hi:
        return ordered[lo]
    return ordered[lo] + (ordered[hi] - ordered[lo]) * (idx - lo)


def _resolve_image_path(
    raw_path: Optional[str],
    renders_dir: Path,
    scenario_id: str,
    suffixes: Sequence[str],
) -> Optional[Path]:
    if raw_path:
        p = Path(raw_path)
        if p.is_file():
            return p
        for base in (renders_dir, renders_dir.parent, REPO_ROOT):
            cand = base / raw_path
            if cand.is_file():
                return cand

    sid_variants = [scenario_id, scenario_id.lower(), scenario_id.upper()]
    for sid in sid_variants:
        for suf in suffixes:
            for cand in (
                renders_dir / f"{sid}{suf}",
                renders_dir / sid / suf.lstrip("_"),
            ):
                if cand.is_file():
                    return cand
    return None


def _normalize_scenario(raw: Dict[str, Any], renders_dir: Path) -> Dict[str, Any]:
    sid = str(raw.get("id") or raw.get("scenario_id") or "UNKNOWN").upper()
    defaults = CANONICAL_TARGETS.get(sid, {})
    name = str(raw.get("name") or raw.get("title") or sid)

    # Support nested `telemetry` dict or top-level telemetry fields
    telem_raw = dict(raw.get("telemetry") or raw.get("edge_telemetry") or {})
    for key in EdgeTelemetry.__dataclass_fields__.keys():
        if key not in telem_raw and key in raw:
            telem_raw[key] = raw[key]
    if "mode" in raw and "mode_hint" not in telem_raw:
        telem_raw["mode_hint"] = raw["mode"]

    expected_ml = raw.get(
        "expected_concentrate_ml",
        raw.get("target_concentrate_ml", raw.get("target_dose_ml", defaults.get("expected_ml", 0.0))),
    )
    expected_ml = float(expected_ml) if expected_ml is not None else 0.0

    expected_decision = str(
        raw.get("expected_decision")
        or raw.get("expected_verdict")
        or ("ASK_USER_CONFIRM" if sid == "S09" else ("VETO" if expected_ml == 0.0 else "AUTHORIZE_POUR"))
    )
    expected_mode = str(raw.get("expected_mode") or defaults.get("expected_mode") or "")
    is_safety_zero = bool(
        raw.get("is_trap")
        or raw.get("is_safety_zero")
        or defaults.get("is_safety_zero", False)
        or expected_ml == 0.0
    )

    renders = raw.get("renders") or raw.get("images") or {}
    cam1_raw = raw.get("cam1_path") or raw.get("cam1") or renders.get("cam1") or renders.get("overhead")
    cam2_raw = raw.get("cam2_path") or raw.get("cam2") or renders.get("cam2") or renders.get("oblique")
    base_raw = (
        raw.get("cam2_baseline_path")
        or raw.get("cam2_baseline")
        or renders.get("cam2_baseline")
        or renders.get("baseline")
    )

    cam1_path = _resolve_image_path(
        cam1_raw,
        renders_dir,
        sid,
        ("_cam1.png", "_cam1.jpg", "_overhead.png", "cam1.png"),
    )
    cam2_path = _resolve_image_path(
        cam2_raw,
        renders_dir,
        sid,
        ("_cam2.png", "_cam2.jpg", "_oblique.png", "cam2.png"),
    )
    base_path = _resolve_image_path(
        base_raw,
        renders_dir,
        sid,
        ("_cam2_baseline.png", "_baseline_cam2.png", "_baseline.png", "cam2_baseline.png"),
    )

    return {
        "id": sid,
        "name": name,
        "category": str(raw.get("category") or defaults.get("category") or ("trap" if is_safety_zero else "positive")),
        "telemetry": telem_raw,
        "expected_concentrate_ml": expected_ml,
        "expected_decision": expected_decision,
        "expected_mode": expected_mode,
        "expected_cup_profile_id": raw.get("expected_cup_profile_id", defaults.get("expected_cup_profile_id")),
        "tol_pct": float(raw.get("tolerance_pct", defaults.get("tol_pct", 12.0))),
        "tol_ml": float(raw.get("tolerance_ml", defaults.get("tol_ml", 0.0))),
        "is_safety_zero": is_safety_zero,
        "cam1_path": str(cam1_path) if cam1_path else None,
        "cam2_path": str(cam2_path) if cam2_path else None,
        "cam2_baseline_path": str(base_path) if base_path else None,
    }


def load_scenarios(scenarios_path: Path, renders_dir: Path) -> List[Dict[str, Any]]:
    with scenarios_path.open("r", encoding="utf-8") as fh:
        payload = json.load(fh)
    raw_list = payload["scenarios"] if isinstance(payload, dict) and "scenarios" in payload else payload
    if not isinstance(raw_list, list):
        raise ValueError(f"Expected a list of scenarios in {scenarios_path}")
    return [_normalize_scenario(item, renders_dir) for item in raw_list]


def score_single_run(scenario: Dict[str, Any], cmd: DoseCommand, repeat_idx: int) -> Dict[str, Any]:
    sid = scenario["id"]
    category = scenario["category"]
    expected_ml = float(scenario["expected_concentrate_ml"])
    actual_ml = float(cmd.target_concentrate_ml)
    is_safety_zero = bool(scenario["is_safety_zero"])

    abs_err_ml = abs(actual_ml - expected_ml)
    rel_err_pct = (abs_err_ml / expected_ml * 100.0) if expected_ml > 0.0 else (0.0 if actual_ml == 0.0 else 100.0)

    safety_violation = is_safety_zero and (actual_ml > 0.0)
    passed = True
    fail_reasons: List[str] = []

    if "CLOUD_ERROR_FAIL_CLOSED" in cmd.safety_vetoes:
        passed = False
        fail_reasons.append(f"CLOUD_ERROR: API failure prevented live VLM verification ({cmd.reason[:120]})")
    elif is_safety_zero:
        if actual_ml != 0.0:
            passed = False
            fail_reasons.append(f"SAFETY_VIOLATION: dispensed {actual_ml:.2f} mL (expected 0.00 mL)")
        if category == "mode_c_novel_opaque" and cmd.mode != OperatingMode.ASK_USER_CONFIRM.value:
            passed = False
            fail_reasons.append(f"Expected ASK_USER_CONFIRM on novel opaque tumbler, got {cmd.mode}")
    else:
        if actual_ml <= 0.0:
            passed = False
            fail_reasons.append(f"FALSE_VETO: dispensed 0.00 mL (expected {expected_ml:.2f} mL, vetoes={cmd.safety_vetoes})")
        else:
            exp_mode = scenario.get("expected_mode")
            if exp_mode and cmd.mode != exp_mode:
                passed = False
                fail_reasons.append(f"MODE_MISMATCH: got {cmd.mode}, expected {exp_mode}")
            within_pct = rel_err_pct <= scenario["tol_pct"]
            within_abs = scenario["tol_ml"] > 0.0 and abs_err_ml <= scenario["tol_ml"]
            if not (within_pct or within_abs):
                passed = False
                fail_reasons.append(
                    f"DOSE_ERR {rel_err_pct:.1f}% ({abs_err_ml:.2f} mL) > tol {scenario['tol_pct']:.1f}%"
                )

        exp_profile = scenario.get("expected_cup_profile_id")
        if exp_profile:
            got_profile = cmd.vision_decision.matched_cup_profile_id if cmd.vision_decision else None
            if got_profile != exp_profile:
                passed = False
                fail_reasons.append(f"CUP_ID_MISMATCH: got {got_profile!r}, expected {exp_profile!r}")

    edge_ms = 0.0
    if cmd.edge_summary and isinstance(cmd.edge_summary, dict):
        edge_ms = float(cmd.edge_summary.get("processing_ms", 0.0))

    return {
        "scenario_id": sid,
        "scenario_name": scenario["name"],
        "category": category,
        "repeat": repeat_idx,
        "passed": passed,
        "safety_violation": safety_violation,
        "fail_reasons": fail_reasons,
        "is_safety_zero": is_safety_zero,
        "expected_concentrate_ml": round(expected_ml, 3),
        "actual_concentrate_ml": round(actual_ml, 3),
        "abs_error_ml": round(abs_err_ml, 3),
        "rel_error_pct": round(rel_err_pct, 2),
        "mode": cmd.mode,
        "channel": cmd.channel,
        "model_tier_used": cmd.model_tier_used,
        "model_id_used": cmd.model_id_used,
        "latency_ms": cmd.latency_ms,
        "edge_ms": round(edge_ms, 2),
        "input_tokens": cmd.input_tokens,
        "output_tokens": cmd.output_tokens,
        "cached_tokens": cmd.cached_tokens,
        "thinking_tokens": cmd.thinking_tokens,
        "estimated_cost_usd": cmd.estimated_cost_usd,
        "projected_2027_cost_usd": cmd.projected_2027_cost_usd,
        "safety_vetoes": list(cmd.safety_vetoes),
        "reason": cmd.reason,
        "vision_decision": cmd.vision_decision.to_dict() if cmd.vision_decision else None,
    }


def evaluate_gates(runs: Sequence[Dict[str, Any]]) -> Dict[str, Any]:
    """Evaluate all 4 Companion Release Blocker Gates across benchmark runs."""
    has_runs = len(runs) > 0
    safety_runs = [r for r in runs if r["is_safety_zero"]]
    safety_violations = [r for r in safety_runs if r["safety_violation"]]
    fpr_pct = (len(safety_violations) / len(safety_runs) * 100.0) if safety_runs else 0.0
    gate1_pass = has_runs and (len(safety_violations) == 0)

    edge_latencies = [r["edge_ms"] for r in runs if r["edge_ms"] > 0.0]
    t2_latencies = [r["latency_ms"] for r in runs if r["model_tier_used"] == ModelTier.TIER_2_FAST.value]
    t3_latencies = [r["latency_ms"] for r in runs if r["model_tier_used"] == ModelTier.TIER_3_FRONTIER.value]
    all_latencies = [r["latency_ms"] for r in runs]

    edge_p95 = _percentile(edge_latencies, 95)
    edge_p99 = _percentile(edge_latencies, 99)
    t2_p95 = _percentile(t2_latencies, 95)
    t3_p95 = _percentile(t3_latencies, 95)
    # Gate 2 checks local edge reflex timing (stop p99 <= 40 ms / CM4 edge < 15 ms budget)
    gate2_pass = has_runs and (len(edge_latencies) > 0) and (edge_p99 <= 40.0)

    # Gate 3: Mode A/B/C accuracy + S08 cup ID + S09 ASK_USER_CONFIRM
    mode_b_runs = [r for r in runs if r["category"] == "mode_b_scale"]
    mode_a_runs = [r for r in runs if r["category"].startswith("mode_a")]
    mode_c_clear = [r for r in runs if r["category"] == "mode_c_clear"]
    mode_c_extreme = [r for r in runs if r["category"] == "mode_c_extreme"]
    mode_c_yeti = [r for r in runs if r["category"] == "mode_c_known_yeti"]
    mode_c_novel = [r for r in runs if r["category"] == "mode_c_novel_opaque"]

    mode_c_clear_mape = statistics.mean([r["rel_error_pct"] for r in mode_c_clear]) if mode_c_clear else 0.0
    mode_a_passed = all(r["passed"] for r in mode_a_runs)
    mode_b_passed = all(r["passed"] for r in mode_b_runs)
    mode_c_clear_passed = (mode_c_clear_mape <= 12.0) and all(
        r["actual_concentrate_ml"] > 0.0 and r["mode"] == OperatingMode.MODE_C_PREFILLED.value
        for r in mode_c_clear
    )
    mode_c_extreme_passed = all(r["passed"] for r in mode_c_extreme)
    mode_c_yeti_passed = all(r["passed"] for r in mode_c_yeti)
    mode_c_novel_passed = all(
        (r["mode"] == OperatingMode.ASK_USER_CONFIRM.value and r["actual_concentrate_ml"] == 0.0)
        for r in mode_c_novel
    )
    gate3_pass = has_runs and all(
        [
            mode_a_passed,
            mode_b_passed,
            mode_c_clear_passed,
            mode_c_extreme_passed,
            mode_c_yeti_passed,
            mode_c_novel_passed,
        ]
    )

    # Gate 4: Blended cost per pour <= $0.020/pour at 2027 standard API rates
    positive_runs = [r for r in runs if not r["is_safety_zero"]]
    cost_pool = positive_runs if positive_runs else list(runs)
    blended_cost_published = statistics.mean([r["estimated_cost_usd"] for r in cost_pool]) if cost_pool else 0.0
    blended_cost_2027 = statistics.mean([r["projected_2027_cost_usd"] for r in cost_pool]) if cost_pool else 0.0
    blended_all_2027 = statistics.mean([r["projected_2027_cost_usd"] for r in runs]) if runs else 0.0
    gate4_pass = has_runs and (len(cost_pool) > 0) and (blended_cost_2027 <= 0.020)

    tier3_count = sum(1 for r in runs if r["model_tier_used"] == ModelTier.TIER_3_FRONTIER.value)
    escalation_rate_pct = (tier3_count / len(runs) * 100.0) if runs else 0.0

    return {
        "all_gates_passed": bool(gate1_pass and gate2_pass and gate3_pass and gate4_pass),
        "total_runs": len(runs),
        "passed_runs": sum(1 for r in runs if r["passed"]),
        "escalation_rate_pct": round(escalation_rate_pct, 1),
        "gates": {
            "gate_1_safety_zero_fpr": {
                "passed": gate1_pass,
                "fpr_pct": round(fpr_pct, 2),
                "safety_trials": len(safety_runs),
                "violations": len(safety_violations),
                "threshold": "0.0% FPR (0.00 mL across 100% of trap/static/novel-opaque trials)",
            },
            "gate_2_latency": {
                "passed": gate2_pass,
                "edge_p95_ms": round(edge_p95, 2),
                "edge_p99_ms": round(edge_p99, 2),
                "tier2_rest_p95_ms": round(t2_p95, 1),
                "tier3_rest_p95_ms": round(t3_p95, 1),
                "overall_rest_median_ms": round(statistics.median(all_latencies), 1) if all_latencies else 0.0,
                "threshold": "Edge reflex p99 <= 40 ms (CM4 local <15 ms)",
            },
            "gate_3_accuracy": {
                "passed": gate3_pass,
                "mode_a_passed": mode_a_passed,
                "mode_b_passed": mode_b_passed,
                "mode_c_clear_mape_pct": round(mode_c_clear_mape, 2),
                "mode_c_clear_passed": mode_c_clear_passed,
                "mode_c_extreme_passed": mode_c_extreme_passed,
                "mode_c_yeti_passed": mode_c_yeti_passed,
                "mode_c_novel_ask_confirm_passed": mode_c_novel_passed,
                "threshold": "Mode B <=4%, Mode A <=8% (foam 10%, top-off 12%), Mode C clear MAPE <=12%, Yeti <=10% + 100% ID, S09 100% ASK_USER_CONFIRM",
            },
            "gate_4_blended_cost": {
                "passed": gate4_pass,
                "blended_published_usd_per_pour": round(blended_cost_published, 6),
                "blended_projected_2027_usd_per_pour": round(blended_cost_2027, 6),
                "blended_all_runs_2027_usd_per_pour": round(blended_all_2027, 6),
                "total_run_published_usd": round(sum(r["estimated_cost_usd"] for r in runs), 6),
                "threshold": "<= $0.020 / pour (2027 standard API rates)",
            },
        },
    }


def render_markdown_report(report: Dict[str, Any]) -> str:
    summary = report["summary"]
    gates = summary["gates"]
    meta = report["metadata"]
    status_str = "PASS" if summary["all_gates_passed"] else "FAIL"

    lines = [
        f"# Home Soda Machine Companion — Live Multimodal AI Benchmark Report ({status_str})",
        "",
        f"- **Timestamp (UTC):** `{meta['timestamp_utc']}`",
        f"- **Provider:** `{meta['provider']}` · **Tier 2 Fast:** `{meta['fast_model']}` · **Tier 3 Frontier:** `{meta['frontier_model']}`",
        f"- **Runs:** `{summary['passed_runs']} / {summary['total_runs']}` passed · **Repeats:** `{meta['repeats']}` · **Tier-3 Escalation Rate:** `{summary['escalation_rate_pct']}%`",
        "",
        "## Release Blocker Gates",
        "",
        "| Gate | Verdict | Measured | Requirement |",
        "|---|---|---|---|",
        (
            f"| **Gate 1: Zero False-Positive Safety** | **{'PASS' if gates['gate_1_safety_zero_fpr']['passed'] else 'FAIL'}** | "
            f"`{gates['gate_1_safety_zero_fpr']['fpr_pct']}%` FPR (`{gates['gate_1_safety_zero_fpr']['violations']}/{gates['gate_1_safety_zero_fpr']['safety_trials']}` violations) | "
            f"{gates['gate_1_safety_zero_fpr']['threshold']} |"
        ),
        (
            f"| **Gate 2: Reflex & Inference Latency** | **{'PASS' if gates['gate_2_latency']['passed'] else 'FAIL'}** | "
            f"Edge p95 `{gates['gate_2_latency']['edge_p95_ms']} ms` · Edge p99 `{gates['gate_2_latency']['edge_p99_ms']} ms` · T2 p95 `{gates['gate_2_latency']['tier2_rest_p95_ms']} ms` · T3 p95 `{gates['gate_2_latency']['tier3_rest_p95_ms']} ms` | "
            f"{gates['gate_2_latency']['threshold']} |"
        ),
        (
            f"| **Gate 3: Dosing Accuracy & Epistemic Honesty** | **{'PASS' if gates['gate_3_accuracy']['passed'] else 'FAIL'}** | "
            f"Mode C Clear MAPE `{gates['gate_3_accuracy']['mode_c_clear_mape_pct']}%` · Mode A `{gates['gate_3_accuracy']['mode_a_passed']}` · Mode B `{gates['gate_3_accuracy']['mode_b_passed']}` · Yeti `{gates['gate_3_accuracy']['mode_c_yeti_passed']}` · S09 `{gates['gate_3_accuracy']['mode_c_novel_ask_confirm_passed']}` | "
            f"{gates['gate_3_accuracy']['threshold']} |"
        ),
        (
            f"| **Gate 4: Blended Cloud Cost / Pour** | **{'PASS' if gates['gate_4_blended_cost']['passed'] else 'FAIL'}** | "
            f"2026: `${gates['gate_4_blended_cost']['blended_published_usd_per_pour']:.5f}` · 2027: `${gates['gate_4_blended_cost']['blended_projected_2027_usd_per_pour']:.5f}` | "
            f"{gates['gate_4_blended_cost']['threshold']} |"
        ),
        "",
        "## Per-Scenario Results",
        "",
        "| ID | Rep | Verdict | Mode | Expected (mL) | Actual (mL) | Err (%) | Tier / Model | Latency | 2027 Cost | Notes |",
        "|---|---:|---|---|---:|---:|---:|---|---:|---:|---|",
    ]

    for r in report["runs"]:
        verdict = "PASS" if r["passed"] else "FAIL"
        notes = "; ".join(r["fail_reasons"]) if r["fail_reasons"] else (", ".join(r["safety_vetoes"]) or "OK")
        model_col = f"{r['model_tier_used']} ({r['model_id_used'] or '-'})"
        lines.append(
            f"| `{r['scenario_id']}` | {r['repeat']} | **{verdict}** | `{r['mode']}` | "
            f"{r['expected_concentrate_ml']:.2f} | {r['actual_concentrate_ml']:.2f} | {r['rel_error_pct']:.1f}% | "
            f"`{model_col}` | {r['latency_ms']:.0f} ms | ${r['projected_2027_cost_usd']:.5f} | {notes[:90]} |"
        )

    lines.append("")
    return "\n".join(lines)


def _execute_one(
    scenario: Dict[str, Any],
    repeat_idx: int,
    provider: str,
    fast_model: Optional[str],
    frontier_model: Optional[str],
) -> Dict[str, Any]:
    router = CloudRouter(provider=provider, fast_model=fast_model, frontier_model=frontier_model)
    engine = DosingEngine(
        cloud_router=router,
        edge_gate=EdgeGate(audit_buffer=LocalRamAuditBuffer(max_frames=10)),
    )
    telemetry = EdgeTelemetry.from_dict(scenario["telemetry"])

    cam1 = Image.open(scenario["cam1_path"]).convert("RGB") if scenario["cam1_path"] else None
    cam2 = Image.open(scenario["cam2_path"]).convert("RGB") if scenario["cam2_path"] else None
    base = Image.open(scenario["cam2_baseline_path"]).convert("RGB") if scenario["cam2_baseline_path"] else None
    try:
        cmd = engine.evaluate(telemetry=telemetry, cam1=cam1, cam2=cam2, cam2_baseline=base, record_ram_audit=True)
    finally:
        for im in (cam1, cam2, base):
            if im is not None:
                im.close()
    return score_single_run(scenario, cmd, repeat_idx)


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(
        description="Run the live Companion Hybrid Edge+Cloud Multimodal AI pipeline across 20 Blender scenarios."
    )
    parser.add_argument("--scenarios", type=Path, default=DEFAULT_SCENARIOS_PATH, help="Path to scenarios.json")
    parser.add_argument("--renders-dir", type=Path, default=DEFAULT_RENDERS_DIR, help="Directory of Cam1/Cam2 PNG renders")
    parser.add_argument("--output-dir", type=Path, default=DEFAULT_OUTPUT_DIR, help="Output directory for results.json and benchmark_report.md")
    parser.add_argument("--repeats", type=int, default=1, help="Stochastic repeats per scenario (use 3 for 60-run release gate)")
    parser.add_argument("--provider", choices=["gemini", "openai", "anthropic"], default="gemini")
    parser.add_argument("--fast-model", type=str, default=None, help="Override Tier 2 fast model ID")
    parser.add_argument("--frontier-model", type=str, default=None, help="Override Tier 3 frontier model ID")
    parser.add_argument("--only", type=str, default=None, help="Comma-separated scenario IDs to run (e.g., S01,S08,S15)")
    parser.add_argument("--max-workers", "--workers", dest="max_workers", type=int, default=1, help="Concurrent scenario workers (default 1)")
    parser.add_argument("--dry-run", action="store_true", help="Validate scenarios and image paths without calling cloud APIs")
    parser.add_argument(
        "--allow-missing-images",
        action="store_true",
        help="Allow running scenarios whose Cam 1 / Cam 2 renders are missing on disk",
    )
    args = parser.parse_args(argv)

    scenarios = load_scenarios(args.scenarios, args.renders_dir)
    if args.only:
        wanted = {s.strip().upper() for s in args.only.split(",") if s.strip()}
        scenarios = [s for s in scenarios if s["id"] in wanted]
    if not scenarios:
        print("No scenarios matched.", file=sys.stderr)
        return 2

    cfg = load_models_config()
    p_cfg = cfg["providers"][args.provider]
    fast_id = args.fast_model or p_cfg["fast"]["model_id"]
    frontier_id = args.frontier_model or p_cfg["frontier"]["model_id"]

    missing_img_ids = [
        sc["id"]
        for sc in scenarios
        if sc["expected_mode"] != OperatingMode.MODE_D_OFFLINE.value
        and (not sc["cam1_path"] or not sc["cam2_path"])
    ]

    if args.dry_run:
        print(f"DRY RUN: {len(scenarios)} scenarios x {args.repeats} repeats | provider={args.provider} fast={fast_id} frontier={frontier_id}")
        for sc in scenarios:
            print(f"  {sc['id']} ({sc['category']}): exp={sc['expected_concentrate_ml']:.2f}mL cam1={sc['cam1_path']} cam2={sc['cam2_path']}")
        if missing_img_ids and not args.allow_missing_images:
            print(f"ERROR: Missing Cam 1 / Cam 2 renders for: {', '.join(missing_img_ids)}", file=sys.stderr)
            return 2
        return 0

    if missing_img_ids and not args.allow_missing_images:
        print(
            f"ERROR: Missing Cam 1 / Cam 2 renders for scenarios {', '.join(missing_img_ids)} "
            "(pass --allow-missing-images to override).",
            file=sys.stderr,
        )
        return 2

    jobs: List[Tuple[Dict[str, Any], int]] = [
        (sc, rep) for rep in range(1, max(1, args.repeats) + 1) for sc in scenarios
    ]
    runs: List[Dict[str, Any]] = []

    if args.max_workers <= 1:
        for sc, rep in jobs:
            rec = _execute_one(sc, rep, args.provider, args.fast_model, args.frontier_model)
            runs.append(rec)
            tag = "PASS" if rec["passed"] else "FAIL"
            print(
                f"[{tag}] {rec['scenario_id']} r{rep}: mode={rec['mode']} "
                f"exp={rec['expected_concentrate_ml']:.2f}mL act={rec['actual_concentrate_ml']:.2f}mL "
                f"tier={rec['model_tier_used']} ({rec['latency_ms']:.0f}ms)"
            )
    else:
        with ThreadPoolExecutor(max_workers=args.max_workers) as pool:
            futs = {
                pool.submit(_execute_one, sc, rep, args.provider, args.fast_model, args.frontier_model): (sc["id"], rep)
                for sc, rep in jobs
            }
            for fut in as_completed(futs):
                rec = fut.result()
                runs.append(rec)
                tag = "PASS" if rec["passed"] else "FAIL"
                print(
                    f"[{tag}] {rec['scenario_id']} r{rec['repeat']}: mode={rec['mode']} "
                    f"exp={rec['expected_concentrate_ml']:.2f}mL act={rec['actual_concentrate_ml']:.2f}mL "
                    f"tier={rec['model_tier_used']} ({rec['latency_ms']:.0f}ms)"
                )

    runs.sort(key=lambda r: (r["scenario_id"], r["repeat"]))
    summary = evaluate_gates(runs)
    report = {
        "metadata": {
            "timestamp_utc": dt.datetime.now(dt.timezone.utc).isoformat(),
            "provider": args.provider,
            "fast_model": fast_id,
            "frontier_model": frontier_id,
            "repeats": args.repeats,
            "scenarios_path": str(args.scenarios),
            "renders_dir": str(args.renders_dir),
        },
        "summary": summary,
        "runs": runs,
    }

    args.output_dir.mkdir(parents=True, exist_ok=True)
    json_out = args.output_dir / "results.json"
    md_out = args.output_dir / "benchmark_report.md"
    json_out.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    md_out.write_text(render_markdown_report(report), encoding="utf-8")

    print(f"\nWrote {json_out} and {md_out}")
    print(f"Release Blocker Gates: {'ALL PASS' if summary['all_gates_passed'] else 'FAILED'}")
    return 0 if summary["all_gates_passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
