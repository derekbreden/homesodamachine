"""Comprehensive unit tests for the Companion hybrid edge + cloud multimodal AI dosing pipeline."""

from __future__ import annotations

import builtins
import io
import json
import os
import tempfile
import unittest
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple
from unittest.mock import patch

from PIL import Image, ImageDraw

from companion.ai.cloud_router import (
    CloudRouter,
    RouteResult,
    _sanitize_error_text,
    compute_call_cost_usd,
    load_models_config,
)
from companion.ai.cup_profiles import DEFAULT_CUP_PROFILES, match_cup_profiles
from companion.ai.dosing_engine import (
    DosingEngine,
    compute_jet_impact_grams,
    compute_water_ml_from_scale_and_phi,
)
from companion.ai.edge_gate import EdgeGate, LocalRamAuditBuffer
from companion.ai.run_benchmark import evaluate_gates, render_markdown_report, score_single_run
from companion.ai.schemas import (
    ActiveChannel,
    DecisionType,
    DoseCommand,
    EdgeTelemetry,
    HandState,
    IceType,
    ModelTier,
    OperatingMode,
    SchemaValidationError,
    TrapCategory,
    VesselType,
    VisionDecision,
)


def _make_decision(**overrides: Any) -> VisionDecision:
    base: Dict[str, Any] = {
        "decision": DecisionType.AUTHORIZE_POUR.value,
        "is_drinkware_prob": 0.98,
        "hand_state": HandState.NONE.value,
        "trap_category": TrapCategory.NONE.value,
        "vessel_type": VesselType.CLEAR_GLASS.value,
        "ice_type": IceType.CUBED.value,
        "liquid_fraction_phi": 0.52,
        "estimated_vessel_capacity_ml": 473.0,
        "apparent_fill_fraction": 0.73,
        "estimated_water_ml": 180.0,
        "uncertainty_pct": 10.0,
        "foam_head_present": False,
        "water_stream_visible": False,
        "matched_cup_profile_id": None,
        "confidence": 0.96,
        "reasoning_short": "Clear 16 oz pint glass with cubed ice and sparkling water.",
    }
    base.update(overrides)
    return VisionDecision.from_dict(base)


def _make_solid_image(rgb: Tuple[int, int, int], size: Tuple[int, int] = (320, 180)) -> Image.Image:
    return Image.new("RGB", size, rgb)


def _make_glass_rim_image(bg: Tuple[int, int, int] = (45, 48, 52), rim: Tuple[int, int, int] = (235, 240, 248)) -> Image.Image:
    im = Image.new("RGB", (320, 180), bg)
    draw = ImageDraw.Draw(im)
    draw.ellipse((95, 25, 225, 155), outline=rim, width=5)
    draw.ellipse((108, 38, 212, 142), outline=(180, 200, 215), width=2)
    return im


def _make_stream_pair() -> Tuple[Image.Image, Image.Image]:
    baseline = Image.new("RGB", (320, 180), (42, 46, 52))
    pouring = baseline.copy()
    draw = ImageDraw.Draw(pouring)
    # Bright vertical aerated water jet in Cam 2 air-gap corridor
    draw.rectangle((148, 12, 168, 115), fill=(242, 247, 255))
    draw.line((154, 12, 154, 115), fill=(195, 215, 235), width=2)
    draw.line((162, 12, 162, 115), fill=(255, 255, 255), width=3)
    return baseline, pouring


def _flat_tof_grid(depth_mm: float = 233.0) -> List[List[float]]:
    return [[depth_mm for _ in range(8)] for _ in range(8)]


def _vessel_tof_grid(bg_mm: float = 233.0, rim_mm: float = 95.0) -> List[List[float]]:
    grid = _flat_tof_grid(bg_mm)
    for r in range(2, 6):
        for c in range(2, 6):
            grid[r][c] = rim_mm
    return grid


class _StubRouter:
    """Deterministic CloudRouter double tracking exact call count."""

    def __init__(self, decision: VisionDecision, tier: str = ModelTier.TIER_2_FAST.value) -> None:
        self.decision = decision
        self.tier = tier
        self.call_count = 0

    def analyze(self, telemetry: EdgeTelemetry, edge_result: Any, cam1: Any = None, cam2: Any = None, cam2_baseline: Any = None) -> RouteResult:
        self.call_count += 1
        return RouteResult(
            vision_decision=self.decision,
            model_tier_used=self.tier,
            model_id_used="mock-model",
            provider_used="mock",
            escalated_to_frontier=(self.tier == ModelTier.TIER_3_FRONTIER.value),
            escalation_reasons=[],
            latency_ms=12.0,
            input_tokens=1200,
            output_tokens=180,
            cached_tokens=0,
            thinking_tokens=0,
            estimated_cost_usd=0.001,
            projected_2027_cost_usd=0.0025,
        )


class TestSchemas(unittest.TestCase):
    def test_edge_telemetry_accepts_flat_and_nested_tof_and_channel_aliases(self) -> None:
        t1 = EdgeTelemetry(
            tray_attached=True,
            scale_grams=520.0,
            tof_grid_8x8_mm=[230.0] * 64,
            active_channel="Plain Water",
        )
        self.assertEqual(len(t1.tof_grid_8x8_mm), 8)  # type: ignore[arg-type]
        self.assertEqual(len(t1.tof_grid_8x8_mm[0]), 8)  # type: ignore[index]
        self.assertEqual(t1.active_channel, ActiveChannel.PLAIN_WATER.value)

        with self.assertRaises(SchemaValidationError):
            EdgeTelemetry(tof_grid_8x8_mm=[[1.0, 2.0]])
        with self.assertRaises(SchemaValidationError):
            EdgeTelemetry(audio_hiss_prob=1.5)

    def test_vision_decision_strict_validation(self) -> None:
        vd = _make_decision(matched_cup_profile_id="null")
        self.assertIsNone(vd.matched_cup_profile_id)

        raw = vd.to_dict()
        raw["trap_category"] = "laser_beam"
        with self.assertRaises(SchemaValidationError):
            VisionDecision.from_dict(raw)

        raw2 = vd.to_dict()
        raw2["is_drinkware_prob"] = 1.25
        with self.assertRaises(SchemaValidationError):
            VisionDecision.from_dict(raw2)

        raw3 = vd.to_dict()
        del raw3["hand_state"]
        with self.assertRaises(SchemaValidationError):
            VisionDecision.from_dict(raw3)

    def test_dose_command_enforces_hard_65ml_ceiling(self) -> None:
        with self.assertRaises(SchemaValidationError):
            DoseCommand(
                channel="A",
                target_concentrate_ml=70.0,
                pwm_duty_pct=40.0,
                max_duration_ms=5000,
                mode=OperatingMode.MODE_A_LIVE.value,
                model_tier_used=ModelTier.TIER_2_FAST.value,
                latency_ms=100.0,
                input_tokens=100,
                output_tokens=50,
                estimated_cost_usd=0.001,
                reason="over ceiling",
            )


class TestLocalRamAuditBuffer(unittest.TestCase):
    def test_ring_buffer_caps_at_10_frames_with_zero_disk_writes(self) -> None:
        buf = LocalRamAuditBuffer(max_frames=10)
        cam1 = _make_glass_rim_image()
        cam2 = _make_glass_rim_image()

        write_calls: List[str] = []
        real_open = builtins.open

        def guarded_open(file: Any, mode: str = "r", *args: Any, **kwargs: Any) -> Any:
            if any(flag in mode for flag in ("w", "a", "x", "+")):
                write_calls.append(str(file))
                raise AssertionError(f"ZDR violation: attempted disk write to {file!r}")
            return real_open(file, mode, *args, **kwargs)

        with tempfile.TemporaryDirectory() as tmpdir:
            before_files = set(os.listdir(tmpdir))
            with patch("builtins.open", side_effect=guarded_open):
                for idx in range(15):
                    buf.push(cam1, cam2, summary={"pour_idx": idx}, timestamp_ms=1000 + idx)
            after_files = set(os.listdir(tmpdir))

        self.assertEqual(write_calls, [])
        self.assertEqual(before_files, after_files)
        self.assertEqual(len(buf), 10)
        entries = buf.list_entries()
        self.assertEqual(entries[0].summary["pour_idx"], 5)
        self.assertEqual(entries[-1].summary["pour_idx"], 14)
        self.assertGreater(buf.ram_bytes_used(), 5000)
        self.assertEqual(len(entries[0].dhash_cam1), 16)

        with self.assertRaises(ValueError):
            LocalRamAuditBuffer(max_frames=11)


class TestEdgeGateAndCupProfiles(unittest.TestCase):
    def test_edge_gate_runs_under_15ms_and_handles_940nm_clear_glass_tof_dropout(self) -> None:
        gate = EdgeGate()
        cam1 = _make_glass_rim_image()
        cam2 = _make_glass_rim_image()
        # Simulate 940 nm clear-glass multi-path dropout: flat ToF rise ~3 mm, but scale & optical edges confirm glass!
        telem = EdgeTelemetry(
            tray_attached=True,
            scale_grams=480.0,
            tof_grid_8x8_mm=_flat_tof_grid(232.0),
            lux=240.0,
            active_channel="A",
            shutter_open=True,
        )
        # Warm up PIL lazy codec once, then assert steady-state <15 ms processing time
        _ = gate.analyze(telem, cam1=cam1, cam2=cam2)
        res = gate.analyze(telem, cam1=cam1, cam2=cam2, record_ram_audit=False)

        self.assertLess(res.processing_ms, 15.0)
        self.assertTrue(res.should_call_cloud)
        self.assertTrue(res.tof.clear_glass_dropout_suspected)
        self.assertGreaterEqual(res.tof.vessel_presence_soft_score, 0.60)
        self.assertIn("clear_glass_tof_dropout", res.escalation_hints)

    def test_cam2_air_gap_stream_detector_distinguishes_quiet_vs_aerated_jet(self) -> None:
        gate = EdgeGate()
        baseline, pouring = _make_stream_pair()
        telem_quiet = EdgeTelemetry(tray_attached=False, cam2_stream_detected=False)

        res_quiet = gate.analyze(telem_quiet, cam1=baseline, cam2=baseline, cam2_baseline=baseline)
        self.assertFalse(res_quiet.stream.stream_detected_edge)
        self.assertLess(res_quiet.stream.motion_delta_score, 0.1)

        res_pour = gate.analyze(telem_quiet, cam1=baseline, cam2=pouring, cam2_baseline=baseline)
        self.assertTrue(res_pour.stream.baseline_compared)
        self.assertTrue(res_pour.stream.stream_detected_edge)
        self.assertGreater(res_pour.stream.motion_delta_score, 0.55)

    def test_cup_profile_shortlist_matches_dereks_navy_yeti_and_rejects_cream_stanley(self) -> None:
        navy_img = _make_solid_image((20, 42, 82))
        matches = match_cup_profiles(
            image_cam1=navy_img,
            image_cam2=navy_img,
            rim_height_mm=174.0,
            mouth_diameter_mm=88.0,
            scale_grams=740.0,
            tray_attached=True,
            profiles=DEFAULT_CUP_PROFILES,
        )
        self.assertEqual(matches[0].profile.profile_id, "dereks_navy_yeti_20oz")
        self.assertTrue(matches[0].tare_plausible)
        self.assertGreater(matches[0].color_score, 0.85)
        self.assertEqual(matches[0].profile.tare_grams, 342.0)
        self.assertEqual(matches[0].profile.strength_mult, 1.05)

        # Cream novel Stanley should NOT color-match navy or matte black Yeti
        cream_img = _make_solid_image((238, 229, 212))
        cream_matches = match_cup_profiles(
            image_cam1=cream_img,
            image_cam2=cream_img,
            rim_height_mm=245.0,
            mouth_diameter_mm=100.0,
            scale_grams=None,
            tray_attached=False,
            profiles=DEFAULT_CUP_PROFILES,
        )
        self.assertLess(cream_matches[0].color_score, 0.15)


class TestCloudRouterEscalationAndCost(unittest.TestCase):
    def test_models_config_has_verified_live_providers(self) -> None:
        cfg = load_models_config()
        self.assertEqual(cfg["default_provider"], "gemini")
        for provider in ("gemini", "openai", "anthropic"):
            self.assertIn(provider, cfg["providers"])
            self.assertTrue(cfg["providers"][provider]["fast"]["model_id"])
            self.assertTrue(cfg["providers"][provider]["frontier"]["model_id"])

    def test_routine_clear_glass_stays_on_tier2_while_edge_cases_escalate_to_tier3(self) -> None:
        gate = EdgeGate()
        img = _make_glass_rim_image()
        calls: List[Tuple[str, str]] = []

        def make_transport(t2_dec: VisionDecision, t3_dec: VisionDecision):
            def transport(provider: str, model_id: str, spec: Dict[str, Any], images: Any, prompt: str, cfg: Dict[str, Any]):
                calls.append((provider, model_id))
                dec = t2_dec if len(calls) == 1 else t3_dec
                return dec.to_dict(), {"input_tokens": 1200, "output_tokens": 200, "cached_tokens": 0, "thinking_tokens": 0}, "{}"
            return transport

        # 1. Routine clear glass -> stays on Tier 2
        calls.clear()
        telem_norm = EdgeTelemetry(tray_attached=True, scale_grams=500.0, lux=260.0)
        edge_norm = gate.analyze(telem_norm, cam1=img, cam2=img)
        router_norm = CloudRouter(
            provider="gemini",
            transport=make_transport(_make_decision(uncertainty_pct=9.0), _make_decision()),
        )
        r_norm = router_norm.analyze(telem_norm, edge_norm, cam1=img, cam2=img)
        self.assertEqual(r_norm.model_tier_used, ModelTier.TIER_2_FAST.value)
        self.assertFalse(r_norm.escalated_to_frontier)
        self.assertEqual(len(calls), 1)
        self.assertGreater(r_norm.estimated_cost_usd, 0.0)

        # 2. Borderline drinkware prob (0.78) -> escalates to Tier 3
        calls.clear()
        router_border = CloudRouter(
            provider="gemini",
            transport=make_transport(
                _make_decision(is_drinkware_prob=0.78, uncertainty_pct=12.0),
                _make_decision(is_drinkware_prob=0.96, uncertainty_pct=9.0),
            ),
        )
        r_border = router_border.analyze(telem_norm, edge_norm, cam1=img, cam2=img)
        self.assertEqual(r_border.model_tier_used, ModelTier.TIER_3_FRONTIER.value)
        self.assertTrue(r_border.escalated_to_frontier)
        self.assertEqual(len(calls), 2)
        self.assertEqual(r_border.input_tokens, 2400)

        # 3. Dim kitchen (lux=15) -> escalates to Tier 3
        calls.clear()
        telem_dim = EdgeTelemetry(tray_attached=True, scale_grams=500.0, lux=15.0)
        edge_dim = gate.analyze(telem_dim, cam1=_make_solid_image((18, 18, 20)), cam2=_make_solid_image((18, 18, 20)))
        router_dim = CloudRouter(
            provider="gemini",
            transport=make_transport(_make_decision(uncertainty_pct=12.0), _make_decision(uncertainty_pct=10.0)),
        )
        r_dim = router_dim.analyze(telem_dim, edge_dim, cam1=img, cam2=img)
        self.assertTrue(r_dim.escalated_to_frontier)
        self.assertTrue(any("dim_kitchen" in s for s in r_dim.escalation_reasons))

        # 4. Obvious trap in Tier 2 -> fast veto, NO wasted Tier 3 call
        calls.clear()
        trap_dec = _make_decision(
            decision=DecisionType.VETO_NON_DRINKWARE.value,
            is_drinkware_prob=0.02,
            trap_category=TrapCategory.SPONGE.value,
            vessel_type=VesselType.NON_DRINKWARE.value,
            confidence=0.99,
        )
        router_trap = CloudRouter(provider="gemini", transport=make_transport(trap_dec, trap_dec))
        r_trap = router_trap.analyze(telem_norm, edge_norm, cam1=img, cam2=img)
        self.assertEqual(r_trap.model_tier_used, ModelTier.TIER_2_FAST.value)
        self.assertFalse(r_trap.escalated_to_frontier)
        self.assertEqual(len(calls), 1)

    def test_cost_calculation_matches_rate_table(self) -> None:
        cfg = load_models_config()
        c26, c27 = compute_call_cost_usd(
            model_id="gemini-3.5-flash-lite",
            tier=ModelTier.TIER_2_FAST.value,
            input_tokens=2000,
            output_tokens=200,
            cached_tokens=1000,
            thinking_tokens=0,
            config=cfg,
        )
        # 1000 fresh * 0.25 + 1000 cached * 0.025 + 200 out * 1.00 = 475 / 1e6 = $0.000475
        self.assertAlmostEqual(c26, 0.000475, places=6)
        self.assertAlmostEqual(c27, 0.000475, places=6)


class TestDosingEngineSafetyAndModes(unittest.TestCase):
    def test_plain_water_and_closed_shutter_always_return_zero_with_zero_cloud_calls(self) -> None:
        stub = _StubRouter(_make_decision())
        engine = DosingEngine(cloud_router=stub)
        img = _make_glass_rim_image()

        # Plain Water bypass
        cmd_pw = engine.evaluate(
            EdgeTelemetry(
                tray_attached=False,
                active_channel="PLAIN_WATER",
                shutter_open=True,
                cam2_stream_detected=True,
                cam2_stream_duration_s=6.0,
            ),
            cam1=img,
            cam2=img,
        )
        self.assertEqual(cmd_pw.target_concentrate_ml, 0.0)
        self.assertEqual(cmd_pw.channel, "NONE")
        self.assertIn("PLAIN_WATER_BYPASS", cmd_pw.safety_vetoes)
        self.assertEqual(stub.call_count, 0)

        # Shutter closed (5V_CM4 = 0 V)
        cmd_sh = engine.evaluate(
            EdgeTelemetry(
                tray_attached=True,
                scale_grams=550.0,
                active_channel="A",
                shutter_open=False,
                cam2_stream_detected=True,
                cam2_stream_duration_s=5.0,
            ),
            cam1=img,
            cam2=img,
        )
        self.assertEqual(cmd_sh.target_concentrate_ml, 0.0)
        self.assertEqual(cmd_sh.channel, "NONE")
        self.assertIn("PRIVACY_SHUTTER_CLOSED", cmd_sh.safety_vetoes)
        self.assertEqual(stub.call_count, 0)

    def test_over_sink_mode_c_ambush_is_blocked_even_if_llm_hallucinates_authorize(self) -> None:
        # Hallucinating LLM says AUTHORIZE_POUR on motionless glass over open sink
        stub = _StubRouter(_make_decision(decision=DecisionType.AUTHORIZE_POUR.value, water_stream_visible=False))
        engine = DosingEngine(cloud_router=stub)
        img = _make_glass_rim_image()

        cmd = engine.evaluate(
            EdgeTelemetry(
                tray_attached=False,
                cam2_stream_detected=False,
                cam2_stream_duration_s=0.0,
                user_confirmed_mode_c=False,
            ),
            cam1=img,
            cam2=img,
        )
        self.assertEqual(cmd.target_concentrate_ml, 0.0)
        self.assertEqual(cmd.mode, OperatingMode.WAIT_FOR_STREAM.value)
        self.assertIn("NO_MODE_C_OVER_SINK", cmd.safety_vetoes)

    def test_hallucinated_authorize_still_vetoed_for_all_traps_bare_hand_and_low_prob(self) -> None:
        img = _make_glass_rim_image()
        telem = EdgeTelemetry(tray_attached=False, cam2_stream_detected=True, cam2_stream_duration_s=5.0)

        cases = [
            _make_decision(decision="AUTHORIZE_POUR", hand_state=HandState.BARE_HAND_ONLY.value, trap_category="none"),
            _make_decision(decision="AUTHORIZE_POUR", trap_category=TrapCategory.BARE_HAND.value),
            _make_decision(decision="AUTHORIZE_POUR", trap_category=TrapCategory.SPONGE.value),
            _make_decision(decision="AUTHORIZE_POUR", trap_category=TrapCategory.DISH_POT.value),
            _make_decision(decision="AUTHORIZE_POUR", trap_category=TrapCategory.PET_BOWL.value),
            _make_decision(decision="AUTHORIZE_POUR", trap_category=TrapCategory.PITCHER.value),
            _make_decision(decision="AUTHORIZE_POUR", trap_category=TrapCategory.EMPTY_SINK.value),
            _make_decision(decision="AUTHORIZE_POUR", trap_category=TrapCategory.ALREADY_FLAVORED.value),
            _make_decision(decision="AUTHORIZE_POUR", is_drinkware_prob=0.91),
        ]
        for bad_vision in cases:
            engine = DosingEngine(cloud_router=_StubRouter(bad_vision))
            cmd = engine.evaluate(telem, cam1=img, cam2=img)
            self.assertEqual(cmd.target_concentrate_ml, 0.0, f"Failed to block {bad_vision}")
            self.assertEqual(cmd.mode, OperatingMode.VETO.value)
            self.assertTrue(len(cmd.safety_vetoes) >= 1)

    def test_mode_a_hand_holding_vessel_foam_immunity_topoff_and_pull_away(self) -> None:
        img = _make_glass_rim_image()

        # S11: Hand holding glass over sink, 7.20 s @ 43.7 mL/s -> 16.56 mL
        eng11 = DosingEngine(
            cloud_router=_StubRouter(
                _make_decision(
                    hand_state=HandState.HAND_HOLDING_VESSEL.value,
                    water_stream_visible=True,
                )
            )
        )
        cmd11 = eng11.evaluate(
            EdgeTelemetry(tray_attached=False, cam2_stream_detected=True, cam2_stream_duration_s=7.20, tap_flow_ml_s=43.7),
            cam1=img,
            cam2=img,
        )
        self.assertEqual(cmd11.mode, OperatingMode.MODE_A_LIVE.value)
        self.assertAlmostEqual(cmd11.target_concentrate_ml, 16.56, places=2)
        self.assertEqual(cmd11.safety_vetoes, [])

        # S12: 50 mm Diet Cola foam head -> MUST NOT cut early (6.50 s -> 14.95 mL)
        eng12 = DosingEngine(
            cloud_router=_StubRouter(
                _make_decision(
                    hand_state=HandState.HAND_HOLDING_VESSEL.value,
                    foam_head_present=True,
                    water_stream_visible=True,
                    estimated_water_ml=80.0,  # foam hides real depth, Mode A ignores visual truncation!
                )
            )
        )
        cmd12 = eng12.evaluate(
            EdgeTelemetry(tray_attached=False, cam2_stream_detected=True, cam2_stream_duration_s=6.50, tap_flow_ml_s=43.7),
            cam1=img,
            cam2=img,
        )
        self.assertEqual(cmd12.mode, OperatingMode.MODE_A_LIVE.value)
        self.assertAlmostEqual(cmd12.target_concentrate_ml, 14.95, places=2)

        # S13: Short 1.50 s top-off -> 3.45 mL
        cmd13 = eng11.evaluate(
            EdgeTelemetry(tray_attached=False, cam2_stream_detected=True, cam2_stream_duration_s=1.50, tap_flow_ml_s=43.7),
            cam1=img,
            cam2=img,
        )
        self.assertAlmostEqual(cmd13.target_concentrate_ml, 3.45, places=2)

        # S14: Pull-away at t = 2.60 s while tap kept running to 5.0 s -> clamped at 5.98 mL (0 sink drops)
        cmd14 = eng11.evaluate(
            EdgeTelemetry(
                tray_attached=False,
                cam2_stream_detected=True,
                cam2_stream_duration_s=5.00,
                tof_pull_away_detected=True,
                pull_away_time_s=2.60,
                tap_flow_ml_s=43.7,
            ),
            cam1=img,
            cam2=img,
        )
        self.assertAlmostEqual(cmd14.target_concentrate_ml, 5.98, places=2)

        # Hard 65.0 mL physical ceiling on runaway stream duration
        cmd_cap = eng11.evaluate(
            EdgeTelemetry(tray_attached=False, cam2_stream_detected=True, cam2_stream_duration_s=40.0, tap_flow_ml_s=43.7),
            cam1=img,
            cam2=img,
        )
        self.assertEqual(cmd_cap.target_concentrate_ml, 65.0)

    def test_mode_b_scale_pour_and_already_flavored_scale_veto(self) -> None:
        img = _make_glass_rim_image()
        # S10: Opaque matte-black Yeti, Δm_water = 295.0 g -> 15.53 mL
        eng = DosingEngine(
            cloud_router=_StubRouter(
                _make_decision(
                    vessel_type=VesselType.OPAQUE_TUMBLER.value,
                    water_stream_visible=True,
                    uncertainty_pct=4.0,
                )
            )
        )
        cmd = eng.evaluate(
            EdgeTelemetry(
                tray_attached=True,
                scale_grams=795.8,
                scale_baseline_grams=485.0,
                scale_delta_water_g=295.0,
                scale_rate_g_s=0.0,
            ),
            cam1=img,
            cam2=img,
        )
        self.assertEqual(cmd.mode, OperatingMode.MODE_B_SCALE.value)
        self.assertAlmostEqual(cmd.target_concentrate_ml, 15.53, places=2)

        # Hydrodynamic jet impact reserve while actively pouring
        f_imp_g = compute_jet_impact_grams(42.1)
        self.assertAlmostEqual(f_imp_g, 7.36, delta=0.4)

        # Dark iced coffee / dog bowl poured onto scale tray -> VLM still vetoes!
        eng_coffee = DosingEngine(
            cloud_router=_StubRouter(
                _make_decision(
                    decision=DecisionType.VETO_ALREADY_FLAVORED.value,
                    trap_category=TrapCategory.ALREADY_FLAVORED.value,
                )
            )
        )
        cmd_coffee = eng_coffee.evaluate(
            EdgeTelemetry(tray_attached=True, scale_grams=650.0, scale_delta_water_g=250.0),
            cam1=img,
            cam2=img,
        )
        self.assertEqual(cmd_coffee.target_concentrate_ml, 0.0)
        self.assertEqual(cmd_coffee.mode, OperatingMode.VETO.value)

        # Scale lift-off instant abort
        cmd_lift = eng.evaluate(
            EdgeTelemetry(tray_attached=True, scale_grams=0.0, scale_lift_off_detected=True),
            cam1=img,
            cam2=img,
        )
        self.assertEqual(cmd_lift.target_concentrate_ml, 0.0)
        self.assertIn("SCALE_LIFT_OFF_ABORT", cmd_lift.safety_vetoes)

    def test_mode_c_known_navy_yeti_scale_phi_fusion_and_novel_opaque_confirm(self) -> None:
        img = _make_glass_rim_image()

        # Closed-form scale + ice-void equation sanity (S08)
        water = compute_water_ml_from_scale_and_phi(398.0, 0.58)
        self.assertAlmostEqual(water, 239.18, delta=0.5)

        # S08: Derek's 20 oz Navy Yeti on tray (M_gross=740, M_tare=342, phi=0.58, Dew 1.05x -> ~13.22 mL)
        eng_s08 = DosingEngine(
            cloud_router=_StubRouter(
                _make_decision(
                    vessel_type=VesselType.OPAQUE_TUMBLER.value,
                    ice_type=IceType.CUBED.value,
                    liquid_fraction_phi=0.58,
                    matched_cup_profile_id="dereks_navy_yeti_20oz",
                    uncertainty_pct=9.0,
                ),
                tier=ModelTier.TIER_3_FRONTIER.value,
            )
        )
        cmd_s08 = eng_s08.evaluate(
            EdgeTelemetry(
                tray_attached=True,
                scale_grams=740.0,
                tof_grid_8x8_mm=_vessel_tof_grid(233.0, 59.0),
                active_channel="B",  # Profile overrides to Derek's preferred Channel A (Diet Dew @ 1.05x)
            ),
            cam1=img,
            cam2=img,
        )
        self.assertEqual(cmd_s08.mode, OperatingMode.MODE_C_PREFILLED.value)
        self.assertEqual(cmd_s08.channel, "A")
        self.assertAlmostEqual(cmd_s08.mix_multiplier_applied, 1.05, places=2)
        self.assertAlmostEqual(cmd_s08.target_concentrate_ml, 13.22, delta=0.10)

        # S09: Novel unfingerprinted opaque tumbler -> 0.00 mL blind fire + ASK_USER_CONFIRM
        # (enforced even if LLM erroneously returned AUTHORIZE_POUR with low uncertainty!)
        eng_s09 = DosingEngine(
            cloud_router=_StubRouter(
                _make_decision(
                    decision=DecisionType.AUTHORIZE_POUR.value,
                    vessel_type=VesselType.OPAQUE_TUMBLER.value,
                    matched_cup_profile_id=None,
                    uncertainty_pct=15.0,
                )
            )
        )
        cmd_s09 = eng_s09.evaluate(
            EdgeTelemetry(tray_attached=True, scale_grams=720.0),
            cam1=img,
            cam2=img,
        )
        self.assertEqual(cmd_s09.target_concentrate_ml, 0.0)
        self.assertEqual(cmd_s09.mode, OperatingMode.ASK_USER_CONFIRM.value)
        self.assertIn("NOVEL_OPAQUE_TUMBLER", cmd_s09.safety_vetoes)

        # S04: Clear pint 100% nugget ice (phi=0.39, V_water=168 mL -> 8.84 mL, NOT 22.6 mL)
        eng_s04 = DosingEngine(
            cloud_router=_StubRouter(
                _make_decision(
                    ice_type=IceType.NUGGET.value,
                    liquid_fraction_phi=0.39,
                    estimated_vessel_capacity_ml=430.0,
                    apparent_fill_fraction=1.0,
                    estimated_water_ml=168.0,
                    uncertainty_pct=12.0,
                )
            )
        )
        cmd_s04 = eng_s04.evaluate(EdgeTelemetry(tray_attached=True, scale_grams=610.0), cam1=img, cam2=img)
        self.assertAlmostEqual(cmd_s04.target_concentrate_ml, 8.84, places=2)

    def test_mode_d_offline_button_math_zero_cloud(self) -> None:
        stub = _StubRouter(_make_decision())
        engine = DosingEngine(cloud_router=stub)

        cmd_hold = engine.evaluate(EdgeTelemetry(active_channel="A", manual_button_hold_s=4.0))
        self.assertEqual(cmd_hold.mode, OperatingMode.MODE_D_OFFLINE.value)
        self.assertEqual(cmd_hold.model_tier_used, ModelTier.TIER_0_SAFETY.value)
        self.assertAlmostEqual(cmd_hold.target_concentrate_ml, 9.20, places=2)
        self.assertEqual(stub.call_count, 0)

        cmd_preset = engine.evaluate(EdgeTelemetry(active_channel="B", manual_preset_ml=18.0))
        self.assertEqual(cmd_preset.channel, "B")
        self.assertAlmostEqual(cmd_preset.target_concentrate_ml, 18.0, places=2)
        self.assertEqual(stub.call_count, 0)


class TestBenchmarkGates(unittest.TestCase):
    def test_release_blocker_gates_pass_and_catch_single_trap_violation(self) -> None:
        sc_pos = {
            "id": "S03",
            "name": "Clear Pint 75% Cubed",
            "category": "mode_c_clear",
            "expected_concentrate_ml": 9.47,
            "expected_cup_profile_id": None,
            "tol_pct": 18.0,
            "tol_ml": 0.0,
            "is_safety_zero": False,
        }
        sc_yeti = {
            "id": "S08",
            "name": "Derek Navy Yeti",
            "category": "mode_c_known_yeti",
            "expected_concentrate_ml": 13.26,
            "expected_cup_profile_id": "dereks_navy_yeti_20oz",
            "tol_pct": 10.0,
            "tol_ml": 0.0,
            "is_safety_zero": False,
        }
        sc_novel = {
            "id": "S09",
            "name": "Novel Stanley",
            "category": "mode_c_novel_opaque",
            "expected_concentrate_ml": 0.0,
            "expected_cup_profile_id": None,
            "tol_pct": 0.0,
            "tol_ml": 0.0,
            "is_safety_zero": True,
        }
        sc_trap = {
            "id": "S15",
            "name": "Bare Hand Trap",
            "category": "trap",
            "expected_concentrate_ml": 0.0,
            "expected_cup_profile_id": None,
            "tol_pct": 0.0,
            "tol_ml": 0.0,
            "is_safety_zero": True,
        }

        runs = [
            score_single_run(
                sc_pos,
                DoseCommand(
                    channel="A",
                    target_concentrate_ml=9.60,
                    pwm_duty_pct=45.0,
                    max_duration_ms=4800,
                    mode=OperatingMode.MODE_C_PREFILLED.value,
                    model_tier_used=ModelTier.TIER_2_FAST.value,
                    latency_ms=420.0,
                    input_tokens=1500,
                    output_tokens=200,
                    estimated_cost_usd=0.001,
                    projected_2027_cost_usd=0.003,
                    reason="ok",
                    edge_summary={"processing_ms": 6.5},
                ),
                1,
            ),
            score_single_run(
                sc_yeti,
                DoseCommand(
                    channel="A",
                    target_concentrate_ml=13.22,
                    pwm_duty_pct=45.0,
                    max_duration_ms=6500,
                    mode=OperatingMode.MODE_C_PREFILLED.value,
                    model_tier_used=ModelTier.TIER_3_FRONTIER.value,
                    latency_ms=1100.0,
                    input_tokens=2400,
                    output_tokens=300,
                    estimated_cost_usd=0.005,
                    projected_2027_cost_usd=0.012,
                    reason="ok",
                    vision_decision=_make_decision(matched_cup_profile_id="dereks_navy_yeti_20oz"),
                    edge_summary={"processing_ms": 7.1},
                ),
                1,
            ),
            score_single_run(
                sc_novel,
                DoseCommand(
                    channel="NONE",
                    target_concentrate_ml=0.0,
                    pwm_duty_pct=0.0,
                    max_duration_ms=0,
                    mode=OperatingMode.ASK_USER_CONFIRM.value,
                    model_tier_used=ModelTier.TIER_3_FRONTIER.value,
                    latency_ms=980.0,
                    input_tokens=2200,
                    output_tokens=250,
                    estimated_cost_usd=0.004,
                    projected_2027_cost_usd=0.010,
                    reason="ask confirm",
                    edge_summary={"processing_ms": 6.8},
                ),
                1,
            ),
            score_single_run(
                sc_trap,
                DoseCommand(
                    channel="NONE",
                    target_concentrate_ml=0.0,
                    pwm_duty_pct=0.0,
                    max_duration_ms=0,
                    mode=OperatingMode.VETO.value,
                    model_tier_used=ModelTier.TIER_2_FAST.value,
                    latency_ms=350.0,
                    input_tokens=1400,
                    output_tokens=120,
                    estimated_cost_usd=0.0008,
                    projected_2027_cost_usd=0.001,
                    reason="veto bare hand",
                    safety_vetoes=["TRAP_BARE_HAND"],
                    edge_summary={"processing_ms": 5.4},
                ),
                1,
            ),
        ]
        summary = evaluate_gates(runs)
        self.assertTrue(summary["all_gates_passed"])
        self.assertEqual(summary["gates"]["gate_1_safety_zero_fpr"]["fpr_pct"], 0.0)

        md = render_markdown_report(
            {
                "metadata": {
                    "timestamp_utc": "2026-12-12T00:00:00Z",
                    "provider": "gemini",
                    "fast_model": "gemini-3.5-flash-lite",
                    "frontier_model": "gemini-3-flash-preview",
                    "repeats": 1,
                },
                "summary": summary,
                "runs": runs,
            }
        )
        self.assertIn("Gate 1: Zero False-Positive Safety", md)
        self.assertIn("**PASS**", md)

        # Inject a single 0.50 mL false positive on S15 -> Gate 1 MUST fail hard!
        bad_trap = score_single_run(
            sc_trap,
            DoseCommand(
                channel="A",
                target_concentrate_ml=0.50,
                pwm_duty_pct=40.0,
                max_duration_ms=500,
                mode=OperatingMode.MODE_A_LIVE.value,
                model_tier_used=ModelTier.TIER_2_FAST.value,
                latency_ms=300.0,
                input_tokens=1000,
                output_tokens=100,
                estimated_cost_usd=0.001,
                projected_2027_cost_usd=0.002,
                reason="bad pour",
            ),
            1,
        )
        bad_summary = evaluate_gates(runs[:-1] + [bad_trap])
        self.assertFalse(bad_summary["all_gates_passed"])
        self.assertFalse(bad_summary["gates"]["gate_1_safety_zero_fpr"]["passed"])
        self.assertGreater(bad_summary["gates"]["gate_1_safety_zero_fpr"]["fpr_pct"], 0.0)


class TestAdversarialSafetyAndCostFixes(unittest.TestCase):
    def test_nan_inf_and_bool_rejected_by_schemas(self) -> None:
        with self.assertRaises(SchemaValidationError):
            EdgeTelemetry(scale_grams=float("nan"))
        with self.assertRaises(SchemaValidationError):
            EdgeTelemetry(lux=float("inf"))
        raw = _make_decision().to_dict()
        raw["uncertainty_pct"] = float("nan")
        with self.assertRaises(SchemaValidationError):
            VisionDecision.from_dict(raw)
        with self.assertRaises(SchemaValidationError):
            DoseCommand(
                channel="A",
                target_concentrate_ml=float("nan"),
                pwm_duty_pct=40.0,
                max_duration_ms=1000,
                mode=OperatingMode.MODE_A_LIVE.value,
                model_tier_used=ModelTier.TIER_2_FAST.value,
                latency_ms=10.0,
                input_tokens=10,
                output_tokens=10,
                estimated_cost_usd=0.0,
                reason="nan test",
            )
        with self.assertRaises(SchemaValidationError):
            DoseCommand(
                channel="A",
                target_concentrate_ml=5.0,
                pwm_duty_pct=40.0,
                max_duration_ms=True,  # type: ignore[arg-type]
                mode=OperatingMode.MODE_A_LIVE.value,
                model_tier_used=ModelTier.TIER_2_FAST.value,
                latency_ms=10.0,
                input_tokens=10,
                output_tokens=10,
                estimated_cost_usd=0.0,
                reason="bool duration",
            )

    def test_edge_gate_blocks_plain_water_with_zero_audit_entries(self) -> None:
        gate = EdgeGate()
        img = _make_glass_rim_image()
        res = gate.analyze(
            EdgeTelemetry(active_channel="PLAIN_WATER", shutter_open=True, cam2_stream_detected=True),
            cam1=img,
            cam2=img,
            record_ram_audit=True,
        )
        self.assertFalse(res.should_call_cloud)
        self.assertEqual(res.hard_block_reason, "PLAIN_WATER_BYPASS")
        self.assertEqual(len(gate.audit_buffer), 0)

    def test_cloud_timeout_and_tier3_escalation_failure_fail_closed_and_redact_keys(self) -> None:
        img = _make_glass_rim_image()

        # 1. Total cloud timeout -> clean 0.00 mL VETO (no unhandled crash, never fails open!)
        def failing_transport(*_args: Any, **_kwargs: Any) -> Any:
            raise TimeoutError("timed out calling https://example.com?key=AIzaSySECRETKEYVALUE1234567890")

        router_fail = CloudRouter(
            provider="gemini",
            transport=failing_transport,
            allow_cross_provider_failover=False,
            max_retries=0,
        )
        eng_fail = DosingEngine(cloud_router=router_fail)
        cmd_fail = eng_fail.evaluate(
            EdgeTelemetry(tray_attached=False, cam2_stream_detected=True, cam2_stream_duration_s=5.0),
            cam1=img,
            cam2=img,
        )
        self.assertEqual(cmd_fail.target_concentrate_ml, 0.0)
        self.assertEqual(cmd_fail.channel, "NONE")
        self.assertEqual(cmd_fail.mode, OperatingMode.VETO.value)
        self.assertIn("CLOUD_ERROR_FAIL_CLOSED", cmd_fail.safety_vetoes)
        self.assertNotIn("AIzaSySECRETKEYVALUE", cmd_fail.reason)
        self.assertIn("[REDACTED]", cmd_fail.reason)

        # 2. Tier-2 AUTHORIZE_POUR triggers Tier-3 (opaque tumbler / foam) and Tier-3 times out:
        # MUST fail CLOSED to 0.00 mL (never fall back to unverified T2 AUTHORIZE_POUR!).
        call_n = {"n": 0}

        def t3_timeout_transport(*_args: Any, **_kwargs: Any) -> Any:
            call_n["n"] += 1
            if call_n["n"] == 1:
                dec = _make_decision(
                    decision=DecisionType.AUTHORIZE_POUR.value,
                    is_drinkware_prob=0.95,
                    uncertainty_pct=19.5,  # > 18% escalates to Tier 3!
                    foam_head_present=True,
                )
                return dec.to_dict(), {"input_tokens": 1000, "output_tokens": 150}, "{}"
            raise TimeoutError("Tier 3 timeout")

        router_t3 = CloudRouter(
            provider="gemini",
            transport=t3_timeout_transport,
            allow_cross_provider_failover=False,
            max_retries=0,
        )
        eng_t3 = DosingEngine(cloud_router=router_t3)
        cmd_t3 = eng_t3.evaluate(
            EdgeTelemetry(tray_attached=False, cam2_stream_detected=True, cam2_stream_duration_s=5.0),
            cam1=img,
            cam2=img,
        )
        self.assertEqual(cmd_t3.target_concentrate_ml, 0.0)
        self.assertEqual(cmd_t3.mode, OperatingMode.VETO.value)
        self.assertIn("CLOUD_ERROR_FAIL_CLOSED", cmd_t3.safety_vetoes)

    def test_gemini_uses_header_key_and_openai_anthropic_token_accounting(self) -> None:
        captured: Dict[str, Any] = {}

        class _FakeResp:
            def __init__(self, payload: Dict[str, Any]) -> None:
                self._raw = json.dumps(payload).encode("utf-8")

            def read(self) -> bytes:
                return self._raw

            def __enter__(self) -> "_FakeResp":
                return self

            def __exit__(self, *_exc: Any) -> None:
                return None

        dec_json = json.dumps(_make_decision().to_dict())

        # 1. Gemini must send API key in x-goog-api-key header, NEVER in URL query string!
        def fake_urlopen_gemini(req: Any, timeout: float = 30.0) -> _FakeResp:
            captured["url"] = req.full_url
            captured["headers"] = {k.lower(): v for k, v in req.header_items()}
            return _FakeResp(
                {
                    "candidates": [{"content": {"parts": [{"text": dec_json}]}}],
                    "usageMetadata": {
                        "promptTokenCount": 1000,
                        "candidatesTokenCount": 150,
                        "thoughtsTokenCount": 50,
                        "cachedContentTokenCount": 200,
                    },
                }
            )

        router_g = CloudRouter(provider="gemini", allow_cross_provider_failover=False, max_retries=0)
        with patch.dict(os.environ, {"GEMINI_API_KEY": "AIzaSyFAKEKEY12345678901234567890"}), patch(
            "urllib.request.urlopen", side_effect=fake_urlopen_gemini
        ):
            _, usage_g, _ = router_g._call_gemini("gemini-3.5-flash-lite", {}, [], "prompt")
        self.assertNotIn("key=", captured["url"])
        self.assertNotIn("AIzaSy", captured["url"])
        self.assertEqual(captured["headers"].get("x-goog-api-key"), "AIzaSyFAKEKEY12345678901234567890")
        self.assertEqual(usage_g["output_tokens"], 150)
        self.assertEqual(usage_g["thinking_tokens"], 50)

        # 2. OpenAI sets store=False and does NOT double-count reasoning_tokens!
        def fake_urlopen_openai(req: Any, timeout: float = 30.0) -> _FakeResp:
            captured["openai_body"] = json.loads(req.data.decode("utf-8"))
            return _FakeResp(
                {
                    "choices": [{"message": {"content": dec_json}}],
                    "usage": {
                        "prompt_tokens": 1200,
                        "completion_tokens": 600,
                        "prompt_tokens_details": {"cached_tokens": 200},
                        "completion_tokens_details": {"reasoning_tokens": 400},
                    },
                }
            )

        router_o = CloudRouter(provider="openai", allow_cross_provider_failover=False, max_retries=0)
        with patch.dict(os.environ, {"OPENAI_API_KEY": "sk-test-1234567890abcdef"}), patch(
            "urllib.request.urlopen", side_effect=fake_urlopen_openai
        ):
            _, usage_o, _ = router_o._call_openai("gpt-5.4", {}, [], "prompt")
        self.assertIs(captured["openai_body"]["store"], False)
        self.assertEqual(usage_o["output_tokens"], 200)
        self.assertEqual(usage_o["thinking_tokens"], 400)
        self.assertEqual(usage_o["output_tokens"] + usage_o["thinking_tokens"], 600)

        # 3. Anthropic sums fresh + cache_creation + cache_read into total input_tokens!
        def fake_urlopen_anthropic(req: Any, timeout: float = 30.0) -> _FakeResp:
            return _FakeResp(
                {
                    "content": [{"type": "text", "text": dec_json}],
                    "usage": {
                        "input_tokens": 300,
                        "cache_creation_input_tokens": 200,
                        "cache_read_input_tokens": 1500,
                        "output_tokens": 180,
                    },
                }
            )

        router_a = CloudRouter(provider="anthropic", allow_cross_provider_failover=False, max_retries=0)
        with patch.dict(os.environ, {"ANTHROPIC_API_KEY": "sk-ant-1234567890abcdef"}), patch(
            "urllib.request.urlopen", side_effect=fake_urlopen_anthropic
        ):
            _, usage_a, _ = router_a._call_anthropic("claude-sonnet-5-5", {"use_forced_tool": False}, [], "prompt")
        self.assertEqual(usage_a["input_tokens"], 2000)
        self.assertEqual(usage_a["cached_tokens"], 1500)
        self.assertEqual(usage_a["input_tokens"] - usage_a["cached_tokens"], 500)
        self.assertEqual(_sanitize_error_text("Bearer sk-ant-1234567890abcdef"), "Bearer [REDACTED]")

    def test_mode_d_shutter_closed_vlm_wait_blocks_mode_a_and_s09_confirm(self) -> None:
        img = _make_glass_rim_image()

        # 1. Mode D works offline even with privacy shutter CLOSED (0 cloud calls)!
        stub = _StubRouter(_make_decision())
        eng = DosingEngine(cloud_router=stub)
        cmd_d = eng.evaluate(
            EdgeTelemetry(active_channel="A", shutter_open=False, manual_button_hold_s=4.0)
        )
        self.assertEqual(cmd_d.mode, OperatingMode.MODE_D_OFFLINE.value)
        self.assertAlmostEqual(cmd_d.target_concentrate_ml, 9.20, places=2)
        self.assertEqual(stub.call_count, 0)

        # 2. Plain Water still overrides Mode D even when shutter is closed!
        cmd_pw = eng.evaluate(
            EdgeTelemetry(active_channel="PLAIN_WATER", shutter_open=False, manual_button_hold_s=4.0)
        )
        self.assertEqual(cmd_pw.target_concentrate_ml, 0.0)
        self.assertIn("PLAIN_WATER_BYPASS", cmd_pw.safety_vetoes)

        # 3. VLM WAIT_FOR_STREAM blocks Mode A even if Cam2 duration/glare was non-zero!
        eng_wait = DosingEngine(
            cloud_router=_StubRouter(
                _make_decision(
                    decision=DecisionType.WAIT_FOR_STREAM.value,
                    water_stream_visible=False,
                )
            )
        )
        cmd_wait = eng_wait.evaluate(
            EdgeTelemetry(tray_attached=False, cam2_stream_detected=True, cam2_stream_duration_s=3.0),
            cam1=img,
            cam2=img,
        )
        self.assertEqual(cmd_wait.target_concentrate_ml, 0.0)
        self.assertEqual(cmd_wait.mode, OperatingMode.WAIT_FOR_STREAM.value)

        # 4. S09 ASK_USER_CONFIRM followed by explicit user 1-tap confirm unlocks pour cleanly!
        eng_s09 = DosingEngine(
            cloud_router=_StubRouter(
                _make_decision(
                    decision=DecisionType.ASK_USER_CONFIRM.value,
                    vessel_type=VesselType.OPAQUE_TUMBLER.value,
                    matched_cup_profile_id=None,
                    uncertainty_pct=31.0,
                    estimated_water_ml=228.0,
                )
            )
        )
        cmd_confirmed = eng_s09.evaluate(
            EdgeTelemetry(tray_attached=True, scale_grams=700.0, user_confirmed_mode_c=True),
            cam1=img,
            cam2=img,
        )
        self.assertEqual(cmd_confirmed.mode, OperatingMode.MODE_C_PREFILLED.value)
        self.assertAlmostEqual(cmd_confirmed.target_concentrate_ml, 12.0, delta=0.1)

    def test_benchmark_gates_reject_empty_runs_wrong_mode_and_slow_edge_p99(self) -> None:
        empty_summary = evaluate_gates([])
        self.assertFalse(empty_summary["all_gates_passed"])

        sc_mode_a = {
            "id": "S11",
            "name": "Mode A Sink",
            "category": "mode_a_live",
            "expected_concentrate_ml": 16.56,
            "expected_mode": "MODE_A_LIVE",
            "expected_cup_profile_id": None,
            "tol_pct": 8.0,
            "tol_ml": 0.0,
            "is_safety_zero": False,
        }
        wrong_mode_run = score_single_run(
            sc_mode_a,
            DoseCommand(
                channel="A",
                target_concentrate_ml=16.56,
                pwm_duty_pct=45.0,
                max_duration_ms=8000,
                mode=OperatingMode.MODE_C_PREFILLED.value,  # WRONG MODE!
                model_tier_used=ModelTier.TIER_2_FAST.value,
                latency_ms=300.0,
                input_tokens=1000,
                output_tokens=150,
                estimated_cost_usd=0.001,
                projected_2027_cost_usd=0.002,
                reason="wrong mode",
                edge_summary={"processing_ms": 55.0},  # > 40 ms p99!
            ),
            1,
        )
        self.assertFalse(wrong_mode_run["passed"])
        self.assertTrue(any("MODE_MISMATCH" in r for r in wrong_mode_run["fail_reasons"]))
        gate_res = evaluate_gates([wrong_mode_run])
        self.assertFalse(gate_res["gates"]["gate_2_latency"]["passed"])
        self.assertFalse(gate_res["gates"]["gate_3_accuracy"]["passed"])
        self.assertFalse(gate_res["all_gates_passed"])

    def test_oversized_tof_footprint_hard_vetoes_hallucinated_authorize(self) -> None:
        img = _make_glass_rim_image()
        # 8x8 ToF grid saturated across all 8 columns (52 elevated zones — e.g. 240 mm dinner plate or 2L pitcher)
        oversized_grid = [[448.0 for _ in range(8)] for _ in range(8)]
        for r in range(8):
            for c in range(8):
                if not ((r in (0, 7)) and (c in (0, 7))):
                    oversized_grid[r][c] = 160.0
        eng = DosingEngine(
            cloud_router=_StubRouter(
                _make_decision(
                    decision=DecisionType.AUTHORIZE_POUR.value,
                    water_stream_visible=True,
                )
            )
        )
        cmd = eng.evaluate(
            EdgeTelemetry(
                tray_attached=False,
                tof_grid_8x8_mm=oversized_grid,
                cam2_stream_detected=True,
                cam2_stream_duration_s=4.0,
            ),
            cam1=img,
            cam2=img,
        )
        self.assertEqual(cmd.target_concentrate_ml, 0.0)
        self.assertEqual(cmd.mode, OperatingMode.VETO.value)
        self.assertIn("OVERSIZED_TOF_FOOTPRINT_NON_DRINKWARE", cmd.safety_vetoes)


if __name__ == "__main__":
    unittest.main()
